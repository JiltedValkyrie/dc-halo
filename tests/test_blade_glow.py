"""The Halo 2 energy sword's glow record (tools/assets/h2_blade_glow.py), read the way
src/blade_glow.c reads it: header fields, block sizes, 32 B alignment of the sheets, and sane
tables. Skips without zanzibar.map (DCE_H2_MAPS or export/h2/maps)."""
import struct
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))

HEAD = 64
POINT = 48
TABLE = 16 * 4
SYSTEM = 4 * TABLE * 4 + TABLE * 4   # four f32 tables and one u32 colour table
RECTS = 2 * 4 * 16
SHEETS = 2 * 64 * 64 // 2


class GlowRecord(unittest.TestCase):
    def test_record_reads_as_the_game_reads_it(self):
        import h2map
        import h2_blade_glow as bg
        import h2_weapon_model as wm
        path = h2map.find_map("zanzibar.map")
        if path is None:
            self.skipTest("zanzibar.map not extracted (DCE_H2_MAPS or export/h2/maps)")
        with h2map.H2Map(path) as m:
            blob = bg.glow_record(m, wm.WEAPONS["energy_sword"]["model"])["blob"]
        magic, version, side, ages, rands, edge, charge = struct.unpack_from("<4s6H", blob, 0)
        self.assertEqual((magic, version, side, ages, rands), (b"BGLW", 1, 64, 16, 4))
        self.assertTrue(edge and charge and edge + charge <= 32)
        rates = struct.unpack_from("<10f", blob, 20)
        self.assertTrue(all(0.0 < r < 100.0 for r in (rates[0], rates[3])))
        self.assertTrue(0.0 <= rates[8] <= 1.0 and 0.0 < rates[9] <= 1.0)
        body = (edge + charge) * POINT + 2 * SYSTEM + RECTS
        body += -body % 32
        self.assertEqual(len(blob), HEAD + body + SHEETS)
        at = HEAD + (edge + charge) * POINT
        for s in range(2):
            tables = np.frombuffer(blob, "<f4", 4 * TABLE, at + s * SYSTEM)
            self.assertTrue(np.isfinite(tables).all())
            alpha = tables[TABLE:2 * TABLE]
            self.assertTrue(((alpha >= 0.0) & (alpha <= 1.0)).all())
        rects = np.frombuffer(blob, "<f4", RECTS // 4, at + 2 * SYSTEM)
        self.assertTrue(((rects >= 0.0) & (rects <= 1.0)).all())


if __name__ == "__main__":
    unittest.main()
