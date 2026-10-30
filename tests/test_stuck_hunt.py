"""The STUCK hunt (level.c stuck_watch_*; VERBOSE only, serial lines): source pins. The behaviour needs a boot."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class Pins(unittest.TestCase):
    def test_hooks_are_verbose_only_and_wired(self):
        text = (ROOT / "src/level.c").read_text(encoding="utf-8")
        for name in ("stuck_watch_player", "stuck_watch_actors", "stuck_watch_doors", "stuck_watch_placements", "stuck_oxy_log", "stuck_list_near"):
            self.assertIn("static void %s(" % name, text)
        block = text.split("/* ---- STUCK hunt")[1].split("static void apply_scripted_objects(void) {")[0]
        self.assertGreaterEqual(block.count("if (show_stats < 2"), 5, "every watcher returns unless DEBUG INFO is VERBOSE or more")
        self.assertIn("stuck_watch_player(before,feet,piece_move,piece_dt,crouch);", text)   # player_walk_bip walks a long frame in 30 Hz pieces; the log is per piece
        self.assertIn("    stuck_watch_actors();", text)
        self.assertIn("stuck_watch_doors();", text)
        self.assertIn("stuck_watch_placements();", text)


if __name__ == "__main__":
    unittest.main()
