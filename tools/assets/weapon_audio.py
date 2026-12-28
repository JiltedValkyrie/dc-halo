"""Bake the held plasma pistol's authored charge loop into one resident AICA block, and (#363) the scripted sfx loops of the map module's
SCRIPT_SFX_LOOPS into the resident block "scrloop" (OpenCE game_sound.c:758 scripted_looping_sound_start; src/level.c script_loop_update).

OpenCE objects.c attachments_new, weapons.c weapon_export_function_values (primary
charged), sound_manager.c update_channel_for_looping_sound. Start remains the existing
weapons.bin charge_sound. Uses ambient_bank's mono ADPCM conversion and loop seam.

#473 (F-SKULLBASHER): the CAMPAIGN packs also get the play block "boomskull": import/sounds/boom-skull.mp3 as one resident one-shot (11025 Hz mono AICA ADPCM,
no loop), played 0.2 s after the skull frag grenade's blast (src/level.c). It is not a retail tag: BOOM_TAG is a synthetic tag past every tagindex row (the Dreamcast
sfx index keys entries by u32 tag, src/sfx.c find_tag). The multiplayer packs never carry it (no skulls there).
"""
import argparse
import json
from pathlib import Path
import shutil
import tempfile

import ambient_bank as ab
import campaign_maps
import halotags as ht
from halomap import HaloMap
from xiso import XIso


BOOM_SKULL = ab.ROOT / "import" / "sounds" / "boom-skull.mp3"
BOOM_RATE = 11025
BOOM_BLOCK = "boomskull"
BOOM_TAG = 0xFFFF0473   # src/level.c BOOM_SKULL_TAG (the issue number in the low half): no tagindex row reaches it
BOOM_MAPS = frozenset({"a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"})   # build_map.CAMPAIGN (tests/test_weapon_audio_boom.py pins both)
FLAME_FIRE_BLOCK, FLAME_PILOT_BLOCK = "wpnflame", "wpnpilot"
FLAME_FIRE_RATE, FLAME_FIRE_SECONDS = 11025, 4.0   # 100% of FT_active energy is <= 5.5 kHz; 4.0s exceeds overheat (~3.6s) at 21.5 KB
FLAME_PILOT_RATE = 8000                            # FT_idle DC-centered at 8 kHz: 18.3 dB AC SNR, 0.999 spec corr, 15.3 KB


def flame_loops(m):
    """Halo CE Retail PC Flamethrower looping sound attachments: (fire_ft loop tag, light_ft loop tag)."""
    fire_tag = pilot_tag = None
    for weapon in m.find("weap"):
        if weapon.path.lower() != r"weapons\flamethrower\flamethrower":
            continue
        for att in weapon.node["attachments"]:
            dep = att["type"]
            if not dep or dep.cls != "lsnd":
                continue
            p = dep.path.lower()
            if p == r"sound\sfx\weapons\flamethrower\fire_ft":
                for track in dep.tag.node["tracks"]:
                    if track["loop"]:
                        fire_tag = track["loop"].tag.index
                        break
            elif p == r"sound\sfx\weapons\flamethrower\light_ft":
                for track in dep.tag.node["tracks"]:
                    if track["loop"]:
                        pilot_tag = track["loop"].tag.index
                        break
    return fire_tag, pilot_tag


def charge_loop(m):
    for weapon in m.find("weap"):
        if weapon.path != r"weapons\plasma pistol\plasma pistol":
            continue
        for att in weapon.node["attachments"]:
            dep = att["type"]
            if dep and dep.cls == "lsnd" and dep.path == r"sound\sfx\weapons\plasma rifle\charging":
                for track in dep.tag.node["tracks"]:
                    if track["loop"]:
                        return track["loop"].tag.index
    return None


def script_loops(m, name, charge):
    """#363: the loop snd! tags of the map module's SCRIPT_SFX_LOOPS lsnd (first track), without the charge loop (already the wpncharge block)."""
    try:
        names = {n.lower() for n in getattr(campaign_maps.load(name), "SCRIPT_SFX_LOOPS", ())}
    except (ImportError, ValueError, KeyError):
        return []
    tags = []
    for lsnd in m.find("lsnd"):
        if lsnd.path.lower() in names:
            loop = lsnd.node["tracks"][0]["loop"] if lsnd.node["tracks"] else None
            if loop is None:
                raise ValueError(f"{name}: scripted loop {lsnd.path} has no loop track")
            if loop.tag.index != charge:
                tags.append(loop.tag.index)
    return tags


def bake(name, tag, out_file, max_rate=None, max_seconds=None, align_zero=False):
    cfg = ht.config()
    ffmpeg = cfg.get("FFMPEG") or shutil.which("ffmpeg")
    encoder = Path(cfg["KOS_BASE"]) / "utils/wav2adpcm/wav2adpcm.exe"
    if not encoder.exists():
        encoder = encoder.with_suffix("")
    import pc_map
    if name in pc_map.PC_MP_MAPS:
        hm = HaloMap.from_pc(pc_map.resolve_pc_maps_dir() / f"{name}.map")
    else:
        hm = HaloMap(XIso(cfg["HALO_XISO"]).read_file(f"maps/{name}.map"))
    sound = next(s for s in hm.sounds() if s["index"] == tag)
    with tempfile.TemporaryDirectory(prefix="halowpn_") as tmp:
        baked = ab.bake_loop(sound, ffmpeg, encoder, Path(tmp), hm, max_rate=max_rate, align_zero=align_zero, max_seconds=max_seconds)
    if not baked:
        raise ValueError(f"{name}: loop {tag} has no playable source")
    out_file.write_bytes(baked["data"])
    return dict(tag=tag, file=f"sfx/{out_file.name}", size=len(baked["data"]), rate=baked["rate"], channels=1, samples=baked["samples"], loop=True)


def bake_boom_skull(out_file):
    """boom-skull.mp3 -> headerless AICA ADPCM at BOOM_RATE, mono (ffmpeg decode + mix down + resample, KOS wav2adpcm) -> the play block entry."""
    import subprocess
    import numpy as np
    if not BOOM_SKULL.is_file():
        raise ValueError(f"{BOOM_SKULL.name} is missing from import/sounds/ (F-SKULLBASHER: the campaign packs carry it)")
    cfg = ht.config()
    ffmpeg = cfg.get("FFMPEG") or shutil.which("ffmpeg")
    encoder = Path(cfg["KOS_BASE"]) / "utils/wav2adpcm/wav2adpcm.exe"
    if not encoder.exists():
        encoder = encoder.with_suffix("")
    pcm = np.frombuffer(subprocess.run([ffmpeg, "-v", "error", "-y", "-i", str(BOOM_SKULL), "-ar", str(BOOM_RATE), "-ac", "1", "-f", "s16le", "-"],
                                       check=True, capture_output=True).stdout, "<i2")
    if not len(pcm):
        raise ValueError(f"{BOOM_SKULL.name}: ffmpeg decoded no samples")
    with tempfile.TemporaryDirectory(prefix="halowpn_") as tmp:
        data = ab.adpcm(pcm, BOOM_RATE, encoder, Path(tmp), "boom")
    out_file.write_bytes(data)
    return dict(tag=BOOM_TAG, file=f"sfx/{out_file.name}", size=len(data), rate=BOOM_RATE, channels=1, samples=2 * len(data), loop=False)


def build(name):
    import pc_map
    is_pc = name in pc_map.PC_MP_MAPS
    base = ab.ROOT / "assets_build" / name
    out = base / "sfx"
    out.mkdir(parents=True, exist_ok=True)
    m = ht.load_map(name)
    tag = charge_loop(m)
    blocks = []
    if tag is not None:
        entry = bake(name, tag, out / "weapon_charge.bin", align_zero=is_pc)
        blocks = [dict(name="wpncharge", bsps=None, entries=[entry])]
        print(f"{name}: charge loop {entry['size']} bytes, {entry['rate']} Hz")
    if is_pc:
        fire_tag, pilot_tag = flame_loops(m)
        if fire_tag is not None:
            entry = bake(name, fire_tag, out / "weapon_flame.bin", max_rate=FLAME_FIRE_RATE, max_seconds=FLAME_FIRE_SECONDS, align_zero=True)
            blocks.append(dict(name=FLAME_FIRE_BLOCK, bsps=None, entries=[entry]))
            print(f"{name}: flame fire loop {entry['size']} bytes, {entry['rate']} Hz")
        if pilot_tag is not None:
            entry = bake(name, pilot_tag, out / "weapon_pilot.bin", max_rate=FLAME_PILOT_RATE, align_zero=True)
            blocks.append(dict(name=FLAME_PILOT_BLOCK, bsps=None, entries=[entry]))
            print(f"{name}: flame pilot loop {entry['size']} bytes, {entry['rate']} Hz")
    scripted = script_loops(m, name, tag)
    if len(scripted) > 1:   # src/level.c keeps one scripted sfx loop; one PC-side file (tools/assets/build_map.py SFX_PC_ONLY)
        raise ValueError(f"{name}: {len(scripted)} scripted sfx loops, the runtime keeps one")
    if scripted:
        entry = bake(name, scripted[0], out / "script_loop.bin")
        blocks.append(dict(name="scrloop", bsps=None, entries=[entry]))
        print(f"{name}: scripted loop {scripted[0]}: {entry['size']} bytes, {entry['rate']} Hz")
    if name in BOOM_MAPS:   # campaign packs only (#473)
        entry = bake_boom_skull(out / "boom_skull.bin")
        blocks.append(dict(name=BOOM_BLOCK, bsps=None, entries=[entry]))
        print(f"{name}: boom skull {entry['size']} bytes, {entry['rate']} Hz")
    (out / "play_blocks_weapon.json").write_text(json.dumps(dict(blocks=blocks), indent=1))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--map", default="a10")
    build(parser.parse_args().map)
