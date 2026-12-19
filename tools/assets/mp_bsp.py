#!/usr/bin/env python3
"""MULTIPLAYER bsp step: convert_bsp.py with the maps in mp_cut.CUTS made lighter.

  python tools/assets/mp_bsp.py --map damnation [convert_bsp.py arguments]

A separate module, as mp_models.py: the campaign maps never run it and convert_bsp.py
stays as it is."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_bsp  # noqa: E402
import mp_cut  # noqa: E402

if __name__ == "__main__":
    mp_cut.patch_bsp(convert_bsp)
    mp_cut.flatten_detail(convert_bsp, sys.argv[sys.argv.index("--map") + 1])
    convert_bsp.main(sys.argv[1:])
