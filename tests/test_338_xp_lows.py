"""#338 (the crossplay security re-review, all LOW): the limits written where the code is, the stale mp.mk comment fixed, and the disc list emitters refuse a path the
Makefile's word-split list would break."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "net"))
import mp_exec_image   # noqa: E402
import prepare_crossplay_ca   # noqa: E402
import prepare_crossplay_pins   # noqa: E402
import stage_directory_config   # noqa: E402


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))


class Lows(unittest.TestCase):
    def test_the_limits_are_written_at_the_code(self):
        self.assertIn("#338: keyed by the invite's token alone", read("src/net/xp_tunnel.c"))
        self.assertIn("#338: blocking, it cannot be cut off at the budget", read("src/net/crossplay_fetch.c"))
        self.assertIn("#338: the entropy is the VMU ratchet", read("src/net/directory_runtime.c"))

    def test_the_pins_comment_says_they_are_in_the_repository(self):
        mk = read("mk/mp.mk")
        self.assertNotIn("(XPPINS.CFG on a crossplay disc): deployment identity, never in the repository.", mk)
        self.assertIn("The official rows ARE in the repository (config/xppins.cfg", mk)
        self.assertTrue((ROOT / "config" / "xppins.cfg").is_file())

    def test_a_disc_path_with_a_space_is_refused(self):
        for tool in (mp_exec_image, prepare_crossplay_ca, prepare_crossplay_pins, stage_directory_config):
            self.assertEqual(tool.disc_words(["-f", "crossplay/XPPINS.CFG"]), "-f crossplay/XPPINS.CFG")
            for bad in (["-f", "my folder/X.BIN"], ["-f", ""], ["-f", "a\tb"]):
                with self.assertRaises(ValueError):
                    tool.disc_words(bad)


if __name__ == "__main__":
    unittest.main()
