#!/usr/bin/env python3
"""What the Japanese pause paks cost: for each group of pages (tools/assets/ja_pause_paks.py), the glyphs of each font row, the pak's bytes and the VRAM it takes while paused.

  python tools/assets/ja_settings_paks.py

Reads tools/assets/ja_pause_pages.json, makes each pak in memory and prints one line each. The limits are the pause's: 40 KB of VRAM (menu_sink_hud.c DOSSIER_VRAM_MAX) and 48 KB of RAM
(DOSSIER_PAK_RAM).
"""
import struct
import sys
from pathlib import Path

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "tools" / "assets")]
import convert_fonts as cf  # noqa: E402

VRAM_MAX = 40 * 1024
PAK_RAM = 48 * 1024


def vram_of(blobs):
    """The bytes the three atlases take in VRAM: 256 texels wide, 4 bits, the height padded up to a power of two (src/menu_sink_hud.c)."""
    total = 0
    for b in blobs:
        h, p = struct.unpack_from("<H", b, 10)[0], 8
        while p < h:
            p *= 2
        total += 256 * p // 2
    return total


def main():
    print(f"{'pak':9} {'title':>9} {'text':>9} {'small':>9} {'bytes':>7} {'VRAM':>7}")
    for name in cf.JA_PAUSE_OUTS:
        blobs, glyphs, ascii_counts = cf.build_ja_pause_pak(name=name)
        size, vram = sum(len(b) for b in blobs) + 8 + 36, vram_of(blobs)
        cells = [f"{g}+{a}" for g, a in zip(glyphs, ascii_counts)]
        print(f"{name:9} {cells[0]:>9} {cells[1]:>9} {cells[2]:>9} {size:7} {vram:7}{'  OVER' if vram > VRAM_MAX or size > PAK_RAM else ''}")


if __name__ == "__main__":
    main()
