#!/usr/bin/env python3
"""Split a staged single-disc folder into the two release discs' folders (docs/MAPS.md "Two discs").

  python tools/stage_discs.py [SRC] [DEST]       SRC default assets_build/disc (build_a10.py + build_map.py --stage), DEST default assets_build/discs

DEST/disc1 and DEST/disc2 each get the root files of SRC (the menu: music.dat, scene.bin, logo.argb, ...: both discs boot the same menu and the title music
and the DREAMCAST MAGIC files are in both roots) and the map folders of that disc (src/map.c / build_map.MAPS: a10 a30 a50 b30 b40 = 1, c10 c20 c40 d20 d40 = 2). Disc 1 also gets ffmaw, the Maw's FIREFIGHT-only files
(build_map.stage_firefight_host: FIREFIGHT's Flood host there, no campaign data; FIREFIGHT is a Halo: DCE departure), when SRC has d40.
It copies, never moves, and refuses a DEST disc folder that already exists (delete it yourself, or pick another DEST): nothing is overwritten.
Then, per disc:
  make disc DISC_ASSETS=<DEST>/disc1 CDI_OUT=<DC_OUT>/halo-dce-disc1.cdi        (and disc2; tools/build-game.ps1 -MakeArgs disc,DISC_ASSETS=...,CDI_OUT=...)
The single dev image (DISC_ASSETS=assets_build/disc) holds every map and never asks for a disc: the prompt decides by the map folder (src/disc_prompt.c)."""
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import build_map  # noqa: E402


def stage(src, dest):
    src, dest = Path(src), Path(dest)
    if not (src / "a10" / "map.bin").exists():
        raise ValueError(f"{src} is not a staged disc folder (no a10/map.bin)")
    made = {}
    for disc in (1, 2):
        target = dest / f"disc{disc}"
        if target.exists():
            raise ValueError(f"{target} exists: nothing is overwritten")
    for disc in (1, 2):
        target = dest / f"disc{disc}"
        target.mkdir(parents=True)
        files = 0
        for f in sorted(src.iterdir()):
            if f.is_file():
                shutil.copy2(f, target / f.name)
                files += 1
            elif f.name in build_map.MAPS and build_map.MAPS[f.name] == disc:
                shutil.copytree(f, target / f.name)
                files += sum(1 for _ in (target / f.name).rglob("*") if _.is_file())
        if disc == 1:   # FIREFIGHT's Flood host: ffc40 when src has c40 (69 ARENA A4), else ffmaw
            folder, _ = build_map.stage_firefight_disc1(target, src)
            if folder:
                files += sum(1 for _ in (target / folder).rglob("*") if _.is_file())
        made[disc] = files
    return made


def main(argv):
    src = Path(argv[0]) if argv else ROOT / "assets_build" / "disc"
    dest = Path(argv[1]) if len(argv) > 1 else ROOT / "assets_build" / "discs"
    made = stage(src, dest)
    print(f"stage_discs: disc1 {made[1]} files, disc2 {made[2]} files -> {dest}")


if __name__ == "__main__":
    main(sys.argv[1:])
