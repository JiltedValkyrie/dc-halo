"""Stage the gallery-only test disc (make gallery, docs/BUILD.md "Gallery-only test image").

Copies, from the staged disc tree (DISC_ASSETS, normally assets_build/disc), exactly the files DREAMCAST MAGIC opens when main.c boots straight
into it (HALO_GALLERY_ONLY): the menu font, the menu sounds, the viewer's music, gallery.pak with its shadow proxies and the Halo 2 sky, and the four
files of one map the viewer opens under every gallery.pak entry for its backdrops (level.c gallery_disc_maps, gallery_open_map, gallery_sky_scan,
space_backdrop_load: a10's map.bin, tagindex.bin, bitmaps.pak, models.pak). Nothing of a campaign, FIREFIGHT, the title scene or the credits.

Real copies, never links. The stage folder is this script's own output: a file in it that is not on the list stops the build (mkdcdisc packs the
whole folder), nothing is deleted.

    python tools/stage_gallery.py <disc assets> <stage dir>
"""
from __future__ import annotations

import shutil
import sys
from pathlib import Path

# (path on the disc, required): the viewer works without an optional file (no sound effect, one music track fewer, no Halo 2 sky).
GALLERY_FILES = (
    ("fonts.pak", True),                 # main.c font_load: the viewer's text
    ("music.dat", True),                 # audio.c track 0, the title music the viewer keeps playing
    ("gallery.pak", True),               # level.c gallery_pak_open: every catalog entry, its maps and animations
    ("gallery_shadow_proxy.pak", False),  # level.c shadow proxies of the gallery.pak entries
    ("gallery_h2sky.bin", False),        # HALO 2: OLD MOMBASA backdrop (after the unlock)
    ("gallery_night.dcm", False),        # audio.c tracks 1..5: MORE > MUSIC
    ("gallery_opening.dcm", False),
    ("gallery_long.dcm", False),
    ("gallery_ending.dcm", False),
    ("gallery_h2theme.dcm", False),
    ("cursor.pcm", False),               # audio.c menu sounds
    ("forward.pcm", False),
    ("back.pcm", False),
    ("a10/map.bin", True),               # gallery_sky_scan, map_data_load: the a10 SPACE backdrop
    ("a10/tagindex.bin", True),          # gallery_open_map
    ("a10/bitmaps.pak", True),           # gallery_open_map: the backdrop's bitmaps
    ("a10/models.pak", True),            # gallery_disc_maps (the disc's maps), space_backdrop_load's sky meshes
)


def stage(src: Path, dst: Path) -> list[str]:
    want = {name for name, _ in GALLERY_FILES}
    dst.mkdir(parents=True, exist_ok=True)
    extra = sorted(p.relative_to(dst).as_posix() for p in dst.rglob("*") if p.is_file() and p.relative_to(dst).as_posix() not in want)
    if extra:
        raise SystemExit(f"stage_gallery: {dst} holds files that are not the gallery's ({', '.join(extra[:5])}); move them out first")
    staged = []
    for name, required in GALLERY_FILES:
        s = src / name
        if not s.is_file():
            if required:
                raise SystemExit(f"stage_gallery: {s} is missing (required)")
            print(f"stage_gallery: {name} not in {src}, left out")
            continue
        d = dst / name
        d.parent.mkdir(parents=True, exist_ok=True)
        if not d.is_file() or d.stat().st_size != s.stat().st_size or d.stat().st_mtime < s.stat().st_mtime:
            shutil.copy2(s, d)
        staged.append(name)
    total = sum((dst / n).stat().st_size for n in staged)
    print(f"stage_gallery: {len(staged)} files, {total / 1048576:.1f} MB in {dst}")
    for n in staged:
        print(f"  {n} {(dst / n).stat().st_size}")
    return staged


def main(argv: list[str]) -> int:
    if len(argv) != 3:
        print(__doc__)
        return 2
    stage(Path(argv[1]), Path(argv[2]))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
