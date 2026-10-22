"""Bake the held plasma pistol's authored charge loop into one resident AICA block.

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


def build(name):
    base = ab.ROOT / "assets_build" / name
    out = base / "sfx"
    out.mkdir(parents=True, exist_ok=True)
    tag = charge_loop(ht.load_map(name))
    blocks = []
    if tag is not None:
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
            raise ValueError(f"{name}: charge loop has no playable source")
        (out / "weapon_charge.bin").write_bytes(baked["data"])
        blocks = [dict(name="wpncharge", bsps=None, entries=[dict(
            tag=tag, file="sfx/weapon_charge.bin", size=len(baked["data"]),
            rate=baked["rate"], channels=1, samples=baked["samples"], loop=True)])]
        print(f"{name}: charge loop {len(baked['data'])} bytes, {baked['rate']} Hz")
    (out / "play_blocks_weapon.json").write_text(json.dumps(dict(blocks=blocks), indent=1))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--map", default="a10")
    build(parser.parse_args().map)
