#!/usr/bin/env python3
r"""MULTIPLAYER Halo 2 weapon sounds (#530): the "h2-weapon-audio" step of a multiplayer map that hosts a Halo 2 arena.

  python tools/assets/mp_h2_sounds.py --map hangemhigh [--plan]     (build_map.steps: after "h2-ambience", before "sfx")

The Battle Rifle's sounds come from the maintainer's own Halo 2 disc (tools/assets/h2map.py, the arena's map), are mixed down to mono, resampled to 11,025 Hz and
encoded as AICA ADPCM like every sound effect. Each map that hosts a Halo 2 arena gets one block (name below) with every BSP of the map in its area list, so
the sound-effect plan (tools/assets/sfx_areas.py) counts the clips in the AICA total of each area and steps its quality down before anything fails. A map
without a Halo 2 arena writes nothing (any stale file of an earlier bake is removed).

Which sounds, and why only these (a sound is baked only when the game has a place to play it; the first person graph's own sound events decide which
Halo 2 sound plays where: reload empty and reload full both play battle_rifle_reload_half at their first frame, ready plays battle_rifle_ready):
  fire_burst                      the fire sound of the gun's firing effect (weapons.bin trigger effect 0), 4 permutations, each kept for FIRE_TAIL seconds
  battle_rifle_reload_half        first person reload sound, slots WFP_RELOAD_EMPTY and WFP_RELOAD_FULL, whole
  battle_rifle_ready              first person ready sound, slot WFP_READY, cut to the ready clip's length plus SOUND_TAIL
Left out, no slot plays them: battle_rifle_reload (the graph lists it and no event plays it), drop and drop soft (a gun's fall on a surface), ammo (pick up of
ammunition), dryfire (an empty trigger pull; the Dreamcast gun keeps the pistol's click), the melee strike (the graph plays it on the melee clips; the melee
record names no sound of its own yet), the flashlight. They are listed in UNPLAYED so the report can say what they would cost.

Output (assets_build/<map>/): h2wpn/clips.dat (the clips back to back), sfx/play_blocks_h2wpn.json (read by sfx_areas.py with the other play blocks),
h2wpn/h2wpn.json (the report). The tags are synthetic sfx tags TAG_BASE + n, far above any real snd! index and apart from the other synthetic bases (h2snd
0x4F560000, vehicle_audio 0x4F570000, mp_deathvox 0x4D440000); sound_tags() gives weapons.bin the ids."""
import json
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

TAG_BASE = 0x4D570000
BLOCK = "h2_br"                  # sfx_areas.BLOCK_NAME: [a-z0-9_]{1,15}
RATE = 11025
SOUND_TAIL = 0.2                 # a sound longer than its clip keeps the clip's length plus this (h2_weapon.SOUND_TAIL_SECONDS)
FIRE_TAIL = 1.5                  # h2_weapon.FIRE_TAIL_SECONDS
FADE = 0.02                      # seconds of fade at a cut, so a cut sound does not click
FP_FPS = 30.0
SOUND_DIR = "sound\\weapons\\battle_rifle\\"
# slots: weapons.bin weapon record places ("fire" = the trigger's firing effect, "fp:<n>" = fp_sound[n], src/weapon.h WFP_*); keep: None whole, "fire" or a clip's frame count
SOUNDS = (
    dict(name="fire_burst", slots=("fire",), keep="fire"),
    dict(name="battle_rifle_reload_half", slots=("fp:0", "fp:1"), keep=None),
    dict(name="battle_rifle_ready", slots=("fp:3",), keep=19),
)
UNPLAYED = ("battle_rifle_reload", "battle_rifle_drop", "battle_rifle_drop_soft", "battle_rifle_ammo", "dryfire", "br_melee_strike_1", "flashlight")
ENC_CHANNELS = {0: 1, 1: 2}


def tag_of(name: str) -> int:
    return TAG_BASE + [s["name"] for s in SOUNDS].index(name)


def sound_tags() -> dict:
    """what weapons.bin needs (mp_h2_weapons.tags_for): the fire sound tag and the first person sound slots"""
    out = {"fire_sound": None, "fp_sounds": {}}
    for s in SOUNDS:
        t = tag_of(s["name"])
        for slot in s["slots"]:
            if slot == "fire":
                out["fire_sound"] = t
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


def bake_sound(mp, s: dict, tmp: Path) -> list:
    """one sound -> [dict(data, size, rate, samples)] one per permutation"""
    import numpy as np
    import ambient_bank as ab
    import h2snd
    rate, enc, comp, perms = h2snd.read_leaf(mp, SOUND_DIR + s["name"])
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
        out.append(dict(data=data, size=len(data), rate=RATE, samples=len(pcm), seconds=round(len(pcm) / RATE, 3), label=label))
    return out


def arena_map_of(host: str):
    """the Halo 2 map file of the first arena this host map carries, None without one"""
    import h2map
    import mp_maps
    arenas = [a for a, h in mp_maps.MP_H2_HOSTED.items() if h == host]
    for arena in arenas:
        path = h2map.find_map(arena + ".map")
        if path is not None:
            return arena, path
    return None


def play_blocks(clips: dict, bsps: list, clips_file: str) -> tuple:
    """-> (sfx_areas play block json, clips.dat bytes); an entry is one permutation (tag, file, offset, size, rate, channels, samples)"""
    entries, data, at = [], bytearray(), 0
    for name, perms in clips.items():
        for p in perms:
            entries.append(dict(tag=tag_of(name), file=clips_file, offset=at, size=p["size"], rate=p["rate"], channels=1, samples=p["samples"]))
            data += p["data"]
            at += p["size"]
    return {"blocks": [dict(name=BLOCK, bsps=sorted(bsps), entries=entries)]}, bytes(data)


def aica_bytes(clips: dict) -> int:
    aligned = lambda n: (n + 31) // 32 * 32   # sfx_areas pads every entry to 32 bytes
    return sum(aligned(p["size"]) for perms in clips.values() for p in perms)


def export(name: str, plan_only: bool = False):
    import halotags as ht
    import h2map
    map_dir = ht.ROOT / "assets_build" / name
    stale = [map_dir / "sfx" / "play_blocks_h2wpn.json", map_dir / "h2wpn" / "clips.dat", map_dir / "h2wpn" / "h2wpn.json"]
    found = arena_map_of(name)
    if found is None:
        for f in stale:
            f.unlink(missing_ok=True)
        print(f"mp_h2_sounds {name}: no Halo 2 arena or no extracted map: no Halo 2 weapon sounds")
        return None
    arena, path = found
    mp = h2map.H2Map(path)
    clips = {}
    with tempfile.TemporaryDirectory() as t:
        for s in SOUNDS:
            clips[s["name"]] = bake_sound(mp, s, Path(t))
    m = ht.load_map(name)
    scn = m.find("scnr")[0].node
    bsps = [b["structure bsp"].path.split("\\")[-1] for b in scn["structure bsps"]]
    blocks, data = play_blocks(clips, bsps, "h2wpn/clips.dat")
    report = dict(map=name, arena=arena, block=BLOCK, bytes=len(data), aica_bytes_per_bsp=aica_bytes(clips), bsps=bsps,
                  sounds={n: dict(perms=len(p), bytes=sum(x["size"] for x in p), seconds=[x["seconds"] for x in p]) for n, p in clips.items()},
                  unplayed=list(UNPLAYED))
    if not plan_only:
        (map_dir / "h2wpn").mkdir(parents=True, exist_ok=True)
        (map_dir / "sfx").mkdir(parents=True, exist_ok=True)
        (map_dir / "h2wpn" / "clips.dat").write_bytes(data)
        (map_dir / "sfx" / "play_blocks_h2wpn.json").write_text(json.dumps(blocks, indent=1), encoding="utf-8")
        (map_dir / "h2wpn" / "h2wpn.json").write_text(json.dumps(report, indent=1), encoding="utf-8")
    for n, r in report["sounds"].items():
        print(f"mp_h2_sounds {name}: {n:28} {r['perms']} perms {r['bytes']:6} B  {r['seconds']} s")
    print(f"mp_h2_sounds {name}: {len(data) / 1024:.1f} KB of AICA in each of {', '.join(bsps)} ({'planned only' if plan_only else 'written'})")
    return report


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    name = argv[argv.index("--map") + 1]
    export(name, plan_only="--plan" in argv)
    return 0


if __name__ == "__main__":
    sys.exit(main())
