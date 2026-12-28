#!/usr/bin/env python3
"""F-MP-DISC-TAIL stage check. A KOS read ending in the last 31 B of a sector can hang (src/discio.c), so a staged file of that shape must be read through the guard.

usage: check_disc_tail.py STAGE_DIR
Exit 1 if a file ends within 32 B of a sector end and its name is not on GUARDED."""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SECTOR = 2048
GUARDED = {
    "models.pak": "loader, discio_route.h",
    "sfx_index.bin": "sfx_init opens it with disc_fopen in a match",
}
GUARDED_SUFFIXES = {".dcn": "loader, discio_route.h"}
# #424 follow-up: guarded BY READER. Each entry names the source files that read the file; main() checks them every run (a reader that stops using the guard fails the stage).
GUARDED["pvp_manifest.bin"] = "opence_content_kos.c and net_manifest_io.h open it with disc_fopen / disc_fread (the native admission reads its 16 B head; net_manifest_verify reads the whole file)"
GUARDED["tagindex.bin"] = "assets.c asset_tagindex_open (aim_tags.c, the level load): discio_route.h makes its fopen / fread disc_fopen / disc_fread; the MP join digest (opence_content_kos.c file_digest) reads it through disc_fopen / disc_fread directly"
GUARDED_SUFFIXES[".dcc"] = "collision.c coll_load: discio_route.h makes its fopen disc_fopen"
GUARDED_SUFFIXES[".dcb"] = "level.c load_bsp (and the FIREFIGHT arena probe): discio_route.h makes its fopen disc_fopen"
GUARDED["tags.pak"] = "assets.c asset_pak_open: discio_route.h makes its fopen disc_fopen"
GUARDED["spartan_f.bin"] = "level.c mp_female_load: discio_route.h makes its fopen disc_fopen"
GUARDED["ambient.bin"] = "ambient.c ambient_load: discio_route.h makes its fopen disc_fopen"
GUARDED_SUFFIXES[".dco"] = "level.c load_bsp: discio_route.h makes its fopen disc_fopen"
GUARDED_PATTERNS = (("mpnav*.bin", "level.c mp_level_read: discio_route.h makes its fopen disc_fopen"),
                    ("lang_*.bin", "lang.c (menu / HUD / level tables): discio_route.h makes its fopen disc_fopen"),
                    ("ja_*.pak", "font.c read_pak / font_pak_size (the Japanese pause page fonts, lang.c lang_pause_pak): discio_route.h makes its fopen disc_fopen"))
READERS = {   # the files that must keep reading through the guard: "route" = includes discio_route.h, "direct" = calls disc_fopen and has no bare fopen
    "src/ambient.c": "route",
    "src/assets.c": "route",
    "src/collision.c": "route",
    "src/font.c": "route",
    "src/lang.c": "route",
    "src/level.c": "route",
    "src/net/opence_content_kos.c": "direct",
    "src/net_manifest_io.h": "direct",
}


def exposed(stage):
    for path in sorted(Path(stage).rglob("*")):
        if path.is_file() and path.stat().st_size % SECTOR > SECTOR - 32:
            yield path


def is_guarded(path):
    return path.name in GUARDED or path.suffix in GUARDED_SUFFIXES or any(path.match(pat) for pat, _ in GUARDED_PATTERNS)


def reader_problems(root=ROOT):
    """The listed readers still go through the discio guard: a 'route' file includes discio_route.h (its fopen is disc_fopen); a 'direct' one calls disc_fopen and no bare fopen."""
    bad = []
    for rel, how in READERS.items():
        text = (Path(root) / rel).read_text(encoding="utf-8", errors="replace")
        if how == "route" and '#include "discio_route.h"' not in text:
            bad.append(f"{rel} no longer includes discio_route.h: its files are read unguarded")
        if how == "direct" and ("disc_fopen(" not in text or re.search(r"(?<![\w_])fopen\(", text)):
            bad.append(f"{rel} must open files with disc_fopen only")
    return bad


def main(argv):
    if len(argv) != 2 or not Path(argv[1]).is_dir():
        print(__doc__)
        return 2
    for line in reader_problems():
        print("F-MP-DISC-TAIL: " + line)
    bad = [p for p in exposed(argv[1]) if not is_guarded(p)]
    for p in bad:
        print(f"F-MP-DISC-TAIL: {p} ends {SECTOR - p.stat().st_size % SECTOR} B short of a sector and no guarded reader is listed")
    return 1 if bad or reader_problems() else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
