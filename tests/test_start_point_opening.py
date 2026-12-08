"""F-START-POINT-OPENING phase 1: a START POINT past the beginning runs the map's opening with its presentation dropped, and start 0 is untouched."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "assets_build"
CC = shutil.which(os.environ.get("CC", "gcc"))
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")


class Source(unittest.TestCase):
    def test_only_past_the_beginning_of_a_compiled_map(self):
        self.assertIn("opening_quiet=(uint8_t)(start_section>0 && map_current()!=MAP_A10);", LEVEL)
        self.assertIn("if(loaded) opening_quiet=0;", LEVEL)


@unittest.skipUnless(CC, "no host compiler")
class Maps(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = Path(cls.tmp.name) / "playthrough.exe"
        subprocess.run([CC, "-std=c99", "-fasm", "-O2", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/campaign_playthrough_test.c"),
                        str(ROOT / "src/campaign.c"), str(ROOT / "src/autosave.c"), "-lm", "-o", str(cls.exe)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_opening_ends_in_the_chosen_bsp(self):
        for name in ("a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"):
            with self.subTest(name):
                if not (BUILD / name / "campaign" / (name + ".dccp")).exists():
                    self.skipTest("package not built")
                out = subprocess.run([str(self.exe), str(BUILD), name], capture_output=True, text=True, env=dict(os.environ, PLAYTHROUGH_QUIET="1", PLAYTHROUGH_NO_OPENING="1")).stdout
                m = re.search(r"quiet \w+ over (\d) ticks (\d+) bsp_same (\d) status (\d+) end_rows (\d+)", out)
                self.assertTrue(m, out)
                self.assertEqual(("1", "1", "0"), (m[1], m[3], m[5]), out)
                self.assertLess(int(m[2]), 4000, out)


if __name__ == "__main__":
    unittest.main()
