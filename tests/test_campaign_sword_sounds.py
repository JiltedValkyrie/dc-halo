"""The Halo 2 sword's sound file for the campaign (tools/assets/campaign_sword_sounds.py) and the
weapons.bin Halo 2 row that names the Halo CE sounds standing in until the clips are loaded.
The game side (src/sfx.c RAM clips, host test tests/sfx_test.c) reads the same layout."""
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))

import campaign_sword_sounds as css  # noqa: E402
import mp_h2_weapons as mw  # noqa: E402

ALIGN = 32


class SoundFile(unittest.TestCase):
    ROWS = [dict(tag=0x4D570000 + i, rate=11025, size=size, data=bytes([0xA0 + i]) * size)
            for i, size in enumerate((7872, 7120, 4601))]

    def test_clips_start_on_the_32_byte_grid_and_read_back(self):
        data = css.pack(self.ROWS)
        self.assertEqual(data[:4], css.MAGIC)
        self.assertEqual(struct.unpack_from("<I", data, 4)[0], len(self.ROWS))
        for i, row in enumerate(self.ROWS):
            tag, rate, size, offset = struct.unpack_from("<4I", data, 8 + 16 * i)
            self.assertEqual((tag, rate, size), (row["tag"], row["rate"], row["size"]))
            self.assertEqual(offset % ALIGN, 0)
            self.assertEqual(data[offset:offset + size], row["data"])
            self.assertEqual(data[offset + size:(offset + size + ALIGN - 1) // ALIGN * ALIGN],
                             bytes(-size % ALIGN))
        self.assertEqual(len(data) % ALIGN, 0)


class FallbackRow(unittest.TestCase):
    def test_the_row_names_the_kind_that_stands_in(self):
        row = mw.h2_row(4, 0, 0, dict(ce_fallback=4, drop_sound=7, drop_soft_sound=8))
        self.assertEqual(struct.unpack(mw.H2_ROW, row), (4, 0, 0, 4, 7, 8))

    def test_no_kind_is_zero(self):
        self.assertEqual(struct.unpack(mw.H2_ROW, mw.h2_row(1, 3, 5, {}))[3], 0)


if __name__ == "__main__":
    unittest.main()
