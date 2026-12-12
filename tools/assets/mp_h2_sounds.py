#!/usr/bin/env python3
r"""MULTIPLAYER Halo 2 weapon sounds (#530): the "h2-weapon-audio" step of a multiplayer map that hosts a Halo 2 arena.

  python tools/assets/mp_h2_sounds.py --map hangemhigh [--plan]     (build_map.steps: after "h2-ambience", before "sfx")

The sounds of every gun in mp_h2_guns.GUNS come from the maintainer's own Halo 2 disc (tools/assets/h2map.py, the arena's map), are mixed down to mono, resampled to
11,025 Hz and encoded as AICA ADPCM like every sound effect.

Which sounds: each gun's row in mp_h2_guns.GUNS lists them with the weapons.bin place each one plays from. A sound is baked only when the game has a place to play it (the
first person graph's own sound events decide which Halo 2 sound plays where: for the Battle Rifle reload empty and reload full both play battle_rifle_reload_half at their
first frame, ready plays battle_rifle_ready). What the data names and no slot plays stays out and is listed under `unplayed`, so the report can say what it would cost.
`python tools/assets/h2_weapon_sounds.py <weapon path>` lists every sound a gun's tags reference, where, and which of them the table covers.

Each gun gets its own block (its `block` name), attached only to the Halo 2 maps (areas) that place the gun: the sound-effect plan (tools/assets/sfx_areas.py) counts its clips
in the AICA total of those areas and steps their quality down before anything fails, and the engine does not load the gun's kind anywhere else (level.c mp_h2_kinds_skipped).
A map without a Halo 2 arena writes nothing (any stale file of an earlier bake is removed).

Output (assets_build/<map>/): h2wpn/<gun>.dat (a gun's clips back to back), sfx/play_blocks_h2wpn.json (read by sfx_areas.py with the other play blocks), h2wpn/h2wpn.json
(the report). The tags are synthetic sfx tags TAG_BASE + 0x100 * the gun's index + n, far above any real snd! index and apart from the other synthetic bases (h2snd
0x4F560000, vehicle_audio 0x4F570000, mp_deathvox 0x4D440000); sound_tags(gun) gives weapons.bin the ids."""
import json
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import mp_h2_guns as guns  # noqa: E402

TAG_BASE = 0x4D570000
RATE = 11025
SOUND_TAIL = 0.2                 # a sound longer than its clip keeps the clip's length plus this (h2_weapon.SOUND_TAIL_SECONDS)
FIRE_TAIL = 1.5                  # h2_weapon.FIRE_TAIL_SECONDS
FADE = 0.02                      # seconds of fade at a cut, so a cut sound does not click
FP_FPS = 30.0
ENC_CHANNELS = {0: 1, 1: 2}
MAX_PERMS = 2                    # #530: a Halo 2 gun sound keeps 2 variations, like the CE weapon sounds in a match (src/level.c MP_WEAPON_PERMS)
SLOT_KEYS = {"fire": "fire_sound", "empty": "empty_sound", "pickup": "pickup_sound", "melee": "melee_sound", "drop": "drop_sound", "drop_soft": "drop_soft_sound", "fire_charged": "fire_charged_sound"}


VEHICLE_GUN_BASE = 0xF0          # vehicle guns' sound rows, past every hand gun's (guns.GUNS)
# A Halo 2 vehicle gun's sounds (mp_banshee.VEHICLES key -> its row): played by the arenas whose
# fire_sound rule is "h2" there (mp_banshee.VEHICLES fire_sound). The fire sound's path is read
# from the gun's tag (mp_banshee.VEHICLES gun; h2_vehicle.gun_fire_sound, its firing effect).
VEHICLE_GUN_SOUNDS = {
    "h_turret_ap": dict(key="h_turret_ap", block="h2_tur", sound_dir="", unplayed=(),
                        sounds=[dict(name="fire", path=None, keep="fire", slots=["fire"])]),
}


def vehicle_sound_tag(key: str, name: str = "fire") -> int:
    """the synthetic sfx tag of one sound of a Halo 2 vehicle gun"""
    row = list(VEHICLE_GUN_SOUNDS).index(key)
    names = [s["name"] for s in VEHICLE_GUN_SOUNDS[key]["sounds"]]
    return TAG_BASE + guns.SOUND_TAG_STRIDE * (VEHICLE_GUN_BASE + row) + names.index(name)


def vehicle_gun_arenas(key: str, host: str) -> list:
    """the arenas of `host` that play the vehicle gun's own Halo 2 sounds"""
    import mp_banshee
    rule = mp_banshee.VEHICLES[key]["fire_sound"]
    placing = [a for a, vs in mp_banshee.ARENAS.items() if key in vs]
    return [a for a in guns.arenas_of(host) if a in placing and rule.get(a) == "h2"]


def gun_sounds(mp, key: str) -> list:
    """the vehicle gun's sounds with the fire sound's path read from its tag"""
    import h2_vehicle
    import mp_banshee
    fire = h2_vehicle.gun_fire_sound(mp, mp_banshee.VEHICLES[key]["gun"])
    return [dict(s, path=fire) if s["name"] == "fire" else s
            for s in VEHICLE_GUN_SOUNDS[key]["sounds"]]


def vehicle_blocks(name: str, tmp: Path, map_dir: Path, plan_only: bool) -> tuple:
    """(play blocks, {file key: clips bytes}, report) of the Halo 2 vehicle guns `name` carries"""
    import h2map
    blocks, files, report = [], {}, {}
    for key, g in VEHICLE_GUN_SOUNDS.items():
        areas = vehicle_gun_arenas(key, name)
        if not areas:
            if not plan_only:   # a stale file of an earlier bake, as the hand guns' loop does
                (map_dir / "h2wpn" / (key + ".dat")).unlink(missing_ok=True)
            continue
        mp = h2map.H2Map(h2map.find_map(areas[0] + ".map"))
        sounds = gun_sounds(mp, key)
        clips = {s["name"]: bake_sound(mp, g, s, tmp) for s in sounds}
        entries, data = [], bytearray()
        for sound, perms in clips.items():
            for p in perms:
                entries.append(dict(tag=vehicle_sound_tag(key, sound), file=f"h2wpn/{key}.dat",
                                    offset=len(data), size=p["size"], rate=p["rate"],
                                    channels=1, samples=p["samples"]))
                data += p["data"]
        blocks.append(dict(name=g["block"], bsps=sorted(areas), entries=entries))
        files[key] = bytes(data)
        report[key] = dict(block=g["block"], bytes=len(data), areas=sorted(areas),
                           aica_bytes_per_area=aica_bytes(clips),
                           paths={s["name"]: s["path"] for s in sounds})
        print(f"mp_h2_sounds {name}: {key}: {len(data) / 1024:.1f} KB of AICA in each of "
              f"{', '.join(sorted(areas))}")
    return blocks, files, report


def tag_of(g: dict, name: str) -> int:
    return TAG_BASE + guns.SOUND_TAG_STRIDE * guns.index(g) + [s["name"] for s in g["sounds"]].index(name)


def sound_tags(g: dict) -> dict:
    """what weapons.bin needs of one gun (mp_h2_weapons.tags_for): its fire, empty, pickup, melee and drop sound tags and the first person sound slots"""
    out = {"fire_sound": None, "fp_sounds": {}}
    for s in g["sounds"]:
        t = tag_of(g, s["name"])
        for slot in s["slots"]:
            if slot in SLOT_KEYS:
                out[SLOT_KEYS[slot]] = t
            else:
                out["fp_sounds"][int(slot.split(":")[1])] = t
    return out


def keep_seconds(s: dict, total: float) -> float:
    if s["keep"] is None:
        return total
    seconds = FIRE_TAIL if s["keep"] == "fire" else s["keep"] / FP_FPS + SOUND_TAIL
    return min(total, seconds)


def cut(raw: bytes, rate: int, channels: int, seconds: float) -> bytes:
    """Xbox ADPCM bytes cut to whole blocks (36 bytes a channel, 64 samples) covering `seconds`"""
    block = 36 * channels
    blocks = min(len(raw) // block, -(-int(seconds * rate) // 64))
    return raw[:blocks * block]


def bake_sound(mp, g: dict, s: dict, tmp: Path) -> list:
    """one sound -> [dict(data, size, rate, samples)] one per permutation"""
    import numpy as np
    import ambient_bank as ab
    import h2snd
    rate, enc, comp, perms = h2snd.read_leaf(mp, s.get("path") or g["sound_dir"] + s["name"])
    if rate is None or comp != h2snd.XBOX_ADPCM or enc not in ENC_CHANNELS:
        raise ValueError(f"{s['name']}: encoding {enc} compression {comp} rate {rate} (expected mono or stereo Xbox ADPCM)")
    ch = ENC_CHANNELS[enc]
    ffmpeg, wav2adpcm = h2snd.ffmpeg_path(), h2snd.kos_wav2adpcm()
    out = []
    for i, (label, raw) in enumerate(perms):
        total = len(raw) // (36 * ch) * 64 / rate
        seconds = keep_seconds(s, total)
        pcm = ab.decode_chain([cut(raw, rate, ch, seconds)], 1, rate, ch, ffmpeg, RATE, tmp, f"{s['name']}_{i}")
        if seconds < total:   # a cut tail fades out instead of clicking
            n = min(len(pcm), int(FADE * RATE))
            pcm = pcm.astype(np.float64)
            pcm[len(pcm) - n:] *= np.linspace(1.0, 0.0, n)
            pcm = np.round(pcm).astype("<i2")
        data = ab.adpcm(pcm, RATE, wav2adpcm, tmp, f"{s['name']}_{i}")
        out.append(dict(data=data, size=len(data), rate=RATE, samples=len(pcm), seconds=round(len(pcm) / RATE, 3), label=label, pcm=pcm))
    picked = most_different(out)
    return [{k: v for k, v in out[i].items() if k != "pcm"} for i in picked]


def spectrum(pcm) -> "np.ndarray":
    """loudness in 16 frequency bands of the whole clip, normalised (a sound's colour, for most_different)"""
    import numpy as np
    mag = np.abs(np.fft.rfft(pcm.astype(np.float64), 4096))
    bands = np.array([b.sum() for b in np.array_split(mag, 16)])
    return bands / max(bands.sum(), 1e-9)


def most_different(perms: list) -> list:
    """#530: the indices of the MAX_PERMS variations kept, in their original order: the pair whose band spectra and lengths differ most (a tie keeps the earlier pair)"""
    import numpy as np
    if len(perms) <= MAX_PERMS:
        return list(range(len(perms)))
    spec = [spectrum(p["pcm"]) for p in perms]
    longest = max(p["seconds"] for p in perms) or 1.0
    best, pair = -1.0, (0, 1)
    for i in range(len(perms)):
        for j in range(i + 1, len(perms)):
            d = float(np.abs(spec[i] - spec[j]).sum()) + abs(perms[i]["seconds"] - perms[j]["seconds"]) / longest
            if d > best:
                best, pair = d, (i, j)
    return list(pair)


def play_block(g: dict, clips: dict, areas: list, clips_file: str) -> tuple:
    """-> (sfx_areas play block, clips bytes) of one gun; an entry is one permutation (tag, file, offset, size, rate, channels, samples)"""
    entries, data, at = [], bytearray(), 0
    for name, perms in clips.items():
        for p in perms:
            entries.append(dict(tag=tag_of(g, name), file=clips_file, offset=at, size=p["size"], rate=p["rate"], channels=1, samples=p["samples"]))
            data += p["data"]
            at += p["size"]
    return dict(name=g["block"], bsps=sorted(areas), entries=entries), bytes(data)


def aica_bytes(clips: dict) -> int:
    aligned = lambda n: (n + 31) // 32 * 32   # sfx_areas pads every entry to 32 bytes
    return sum(aligned(p["size"]) for perms in clips.values() for p in perms)


def export(name: str, plan_only: bool = False):
    import halotags as ht
    import h2map
    guns.check()
    map_dir = ht.ROOT / "assets_build" / name
    stale = [map_dir / "sfx" / "play_blocks_h2wpn.json", map_dir / "h2wpn" / "h2wpn.json",
             map_dir / "h2wpn" / "clips.dat",
             *(map_dir / "h2wpn" / (g["key"] + ".dat") for g in guns.GUNS),
             *(map_dir / "h2wpn" / (k + ".dat") for k in VEHICLE_GUN_SOUNDS)]
    arenas = guns.arenas_of(name)
    if not arenas:
        for f in stale:
            f.unlink(missing_ok=True)
        print(f"mp_h2_sounds {name}: no Halo 2 arena or no extracted map: no Halo 2 weapon sounds")
        return None
    blocks, files, report = [], {}, dict(map=name, arenas=arenas, guns={})
    for g in guns.GUNS:
        areas = guns.arenas_placing(g, name)
        if not areas:
            print(f"mp_h2_sounds {name}: {g['key']}: no arena of this map places it, no sounds")
            if not plan_only:
                (map_dir / "h2wpn" / (g["key"] + ".dat")).unlink(missing_ok=True)   # a stale file of an earlier bake
            continue
        mp = h2map.H2Map(h2map.find_map(areas[0] + ".map"))   # the sound files are the same on every Halo 2 map
        clips = {}
        with tempfile.TemporaryDirectory() as t:
            for s in g["sounds"]:
                clips[s["name"]] = bake_sound(mp, g, s, Path(t))
        block, data = play_block(g, clips, areas, f"h2wpn/{g['key']}.dat")
        blocks.append(block)
        files[g["key"]] = data
        sounds = {n: dict(perms=len(p), bytes=sum(x["size"] for x in p), seconds=[x["seconds"] for x in p]) for n, p in clips.items()}
        report["guns"][g["key"]] = dict(block=g["block"], bytes=len(data), aica_bytes_per_area=aica_bytes(clips), areas=sorted(areas), sounds=sounds, unplayed=list(g["unplayed"]))
        for n, r in sounds.items():
            print(f"mp_h2_sounds {name}: {g['key']}: {n:28} {r['perms']} perms {r['bytes']:6} B  {r['seconds']} s")
        print(f"mp_h2_sounds {name}: {g['key']}: {len(data) / 1024:.1f} KB of AICA in each of {', '.join(sorted(areas))} ({'planned only' if plan_only else 'written'})")
    with tempfile.TemporaryDirectory() as t:
        vblocks, vfiles, vreport = vehicle_blocks(name, Path(t), map_dir, plan_only)
    blocks += vblocks
    files.update(vfiles)
    report["vehicle_guns"] = vreport
    if not plan_only:
        (map_dir / "h2wpn").mkdir(parents=True, exist_ok=True)
        (map_dir / "sfx").mkdir(parents=True, exist_ok=True)
        for key, data in files.items():
            (map_dir / "h2wpn" / (key + ".dat")).write_bytes(data)
        (map_dir / "h2wpn" / "clips.dat").unlink(missing_ok=True)   # the one file of the single-gun bake
        (map_dir / "sfx" / "play_blocks_h2wpn.json").write_text(json.dumps({"blocks": blocks}, indent=1), encoding="utf-8")
        (map_dir / "h2wpn" / "h2wpn.json").write_text(json.dumps(report, indent=1), encoding="utf-8")
    return report


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    name = argv[argv.index("--map") + 1]
    export(name, plan_only="--plan" in argv)
    return 0


if __name__ == "__main__":
    sys.exit(main())
