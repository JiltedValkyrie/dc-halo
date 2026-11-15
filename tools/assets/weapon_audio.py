"""Bake the held plasma pistol's authored charge loop into one resident AICA block, and (#363) the scripted sfx loops of the map module's
SCRIPT_SFX_LOOPS into the resident block "scrloop" (OpenCE game_sound.c:758 scripted_looping_sound_start; src/level.c script_loop_update).

OpenCE objects.c attachments_new, weapons.c weapon_export_function_values (primary
charged), sound_manager.c update_channel_for_looping_sound. Start remains the existing
weapons.bin charge_sound. Uses ambient_bank's mono ADPCM conversion and loop seam.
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


def bake(name, tag, out_file):
    cfg = ht.config()
    ffmpeg = cfg.get("FFMPEG") or shutil.which("ffmpeg")
    encoder = Path(cfg["KOS_BASE"]) / "utils/wav2adpcm/wav2adpcm.exe"
    if not encoder.exists():
        encoder = encoder.with_suffix("")
    hm = HaloMap(XIso(cfg["HALO_XISO"]).read_file(f"maps/{name}.map"))
    sound = next(s for s in hm.sounds() if s["index"] == tag)
    with tempfile.TemporaryDirectory(prefix="halowpn_") as tmp:
        baked = ab.bake_loop(sound, ffmpeg, encoder, Path(tmp), hm.data)
    if not baked:
        raise ValueError(f"{name}: loop {tag} has no playable source")
    out_file.write_bytes(baked["data"])
    return dict(tag=tag, file=f"sfx/{out_file.name}", size=len(baked["data"]), rate=baked["rate"], channels=1, samples=baked["samples"], loop=True)


def build(name):
    base = ab.ROOT / "assets_build" / name
    out = base / "sfx"
    out.mkdir(parents=True, exist_ok=True)
    m = ht.load_map(name)
    tag = charge_loop(m)
    blocks = []
    if tag is not None:
        entry = bake(name, tag, out / "weapon_charge.bin")
        blocks = [dict(name="wpncharge", bsps=None, entries=[entry])]
        print(f"{name}: charge loop {entry['size']} bytes, {entry['rate']} Hz")
    scripted = script_loops(m, name, tag)
    if len(scripted) > 1:   # src/level.c keeps one scripted sfx loop; one PC-side file (tools/assets/build_map.py SFX_PC_ONLY)
        raise ValueError(f"{name}: {len(scripted)} scripted sfx loops, the runtime keeps one")
    if scripted:
        entry = bake(name, scripted[0], out / "script_loop.bin")
        blocks.append(dict(name="scrloop", bsps=None, entries=[entry]))
        print(f"{name}: scripted loop {scripted[0]}: {entry['size']} bytes, {entry['rate']} Hz")
    (out / "play_blocks_weapon.json").write_text(json.dumps(dict(blocks=blocks), indent=1))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--map", default="a10")
    build(parser.parse_args().map)
