#!/usr/bin/env python3
"""F-MP-DISC-TAIL stage check. A KOS read ending in the last 31 B of a sector can hang (src/discio.c), so a staged file of that shape must be read through the guard.

usage: check_disc_tail.py STAGE_DIR
Exit 1 if a file ends within 32 B of a sector end and its name is not on GUARDED."""
import sys
from pathlib import Path

SECTOR = 2048
GUARDED = {
    "models.pak": "loader, discio_route.h",
    "sfx_index.bin": "sfx_init opens it with disc_fopen in a match",
}
GUARDED_SUFFIXES = {".dcn": "loader, discio_route.h"}


def exposed(stage):
    for path in sorted(Path(stage).rglob("*")):
        if path.is_file() and path.stat().st_size % SECTOR > SECTOR - 32:
            yield path


def is_guarded(path):
    return path.name in GUARDED or path.suffix in GUARDED_SUFFIXES


def main(argv):
    if len(argv) != 2 or not Path(argv[1]).is_dir():
        print(__doc__)
        return 2
    bad = [p for p in exposed(argv[1]) if not is_guarded(p)]
    for p in bad:
        print(f"F-MP-DISC-TAIL: {p} ends {SECTOR - p.stat().st_size % SECTOR} B short of a sector and no guarded reader is listed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
