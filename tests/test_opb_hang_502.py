"""#502: her b34 guest hung on a PVR OPB overflow (AA 2X, MP); the host played on with its guest gone and no row."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class OpbHang502(unittest.TestCase):
    def test_once_row_mp_only(self):
        ta = (ROOT / "src/ta_watch.c").read_text(encoding="utf-8")
        i = ta.index("#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER")
        self.assertLess(i, ta.index("if (opb_count == 1u) dbgio_printf(\"TA OPB out of memory"))

    def test_overflow_block_mp_aa_only(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertNotIn("opb_overflow_count = 7", level)   # AA 2X removed (her order 2026-12-05): no AA bins, no extra block
        self.assertEqual(level.count(".opb_overflow_count = 6,"), 1)   # level_pvr only (level_pvr_fsaa gone)

    def test_host_guests_silent_row(self):
        play = (ROOT / "src/net_play.h").read_text(encoding="utf-8")
        self.assertIn(r'printf("NET %c guests silent %u s: rx %lu\n"', play)
        self.assertIn("p->started = 1; p->t_row = now; p->quiet_since = now;", play)


if __name__ == "__main__":
    unittest.main()
