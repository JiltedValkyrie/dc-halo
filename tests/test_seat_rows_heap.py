"""F120 (b14 a30: the player in the Warthog not drawn): vehicle_seats_setup copied the Chief's DCVS seat rows into a 1 KB stack buffer and returned without a word when the blob
was larger; a30's is 1100 B (8 rows x (48 + 72 ext) + the 16 B sound trailer), so no seat was ever drawable. The rows are now read on the heap at their own size and parsed by
anim_rider_find, as vehicle_rider_rows_setup does."""
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))
from test_a10_trim_survival import rows  # noqa: E402

LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
MAPS = ("a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40", "a10")


class SeatRowsHeap(unittest.TestCase):
    def body(self):
        at = LEVEL.index("static void vehicle_seats_setup(void) {")
        return LEVEL[at:LEVEL.index("\n}\n", at)]

    def test_no_fixed_buffer_and_the_shared_parser(self):
        b = self.body()
        self.assertNotIn("rows[1024]", b)
        self.assertIn("!(rows = malloc(size))", b)
        self.assertIn("anim_rider_find(rows, size, seat->label, &r)", b)
        self.assertIn("free(rows);", b)
        self.assertIn("VEHICLE SEATS: no seat rows", b)   # never silent again

    def test_every_built_maps_seat_rows_fit_the_heap_cap(self):
        seen = 0
        for m in MAPS:
            p = ROOT / "assets_build" / m / "anims.pak"
            if not p.is_file():
                continue
            b, r = rows(p)
            for k, (off, size) in r.items():
                if k & 0xF0000000 == 0x20000000 and b[off:off + 4] == b"DCVS" and struct.unpack_from("<H", b, off + 6)[0] == 1:
                    self.assertLessEqual(size, 16384, f"{m} {k:#x}")
                    seen += 1
        if not seen:
            self.skipTest("no built maps")


if __name__ == "__main__":
    unittest.main()
