#!/usr/bin/env python3
"""MULTIPLAYER bitmaps step (F15.c team colours, Option B): convert_bitmaps.py for a multiplayer map with the third person armour base map untinted
(mp_cc.patch_bitmaps: the match colour comes from the vertex mask at run time, level.c cc_colour_prepare).

  python tools/assets/mp_bitmaps.py --map bloodgulch [convert_bitmaps.py arguments]    (build_map.steps: the MP maps' "bitmaps" step)

A separate module, as mp_anims.py: convert_bitmaps.py is a gallery input (verify_build_inputs GALLERY_SOURCES) and stays byte-untouched; the campaign maps
never run this step."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_bitmaps  # noqa: E402
import mp_cc  # noqa: E402


def main(argv):
    undo = mp_cc.patch_bitmaps(convert_bitmaps)
    try:
        convert_bitmaps.main(argv)
    finally:
        undo()


if __name__ == "__main__":
    main(sys.argv[1:])
