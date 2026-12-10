"""FIREFIGHT's CARNAGE REPORT (src/firefight_report.h, the hooks in level.c / gameplay.c / main.c, docs/archive/firefight/FIREFIGHT.md). A Halo: DCE DEPARTURE, not OpenCE: OpenCE's
counterpart is the multiplayer postgame carnage report (source/game/game_engine.c:2724). The screen is flat quads and text: no bitmap. Run: python tests/test_firefight_report.py"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "assets_build" / "menu" / "fonts.pak"
CC = shutil.which(os.environ.get("CC", "gcc")) or shutil.which("cc")


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


@unittest.skipUnless(CC and PACK.exists(), "needs a compiler and assets_build/menu/fonts.pak")
class Host(unittest.TestCase):
    def test_counters_and_screen(self):
        with tempfile.TemporaryDirectory() as t:
            exe = Path(t) / "t.exe"
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/firefight_report_test.c"),
                            str(ROOT / "src/menu_widgets.c"), str(ROOT / "src/lang.c"), str(ROOT / "src/font.c"), str(ROOT / "src/controls.c"), "-o", str(exe), "-lm"], check=True)
            out = subprocess.run([str(exe), str(PACK)], capture_output=True, text=True)
        self.assertEqual((out.returncode, out.stdout.strip()), (0, "firefight_report_test: ok"), out.stdout)


class Pins(unittest.TestCase):
    def test_no_texture_no_bitmap(self):
        header = read("src/firefight_report.h")
        for word in ("bitmap", "texture", "pvr_", "fopen", "malloc"):
            self.assertNotIn(word, re.sub(r"/\*.*?\*/", "", header, flags=re.S), word)   # outside the comments: quads and text only
        self.assertIn("mw_sink_t", header)

    def test_docs_say_it(self):
        readme, controls = read("docs/GAME_GUIDE.md"), read("docs/CONTROLS.md")
        texts = [readme, controls] + ([read("docs/archive/ui/MENU_LAYOUT.md")] if (ROOT / "docs/archive/ui/MENU_LAYOUT.md").exists() else [])
        for text in texts:
            self.assertIn("CARNAGE REPORT", text)
        for word in ("RUN SUMMARY", "HEADSHOTS", "MULTIKILLS", "BEST CHAIN", "ACCURACY", "DAMAGE TAKEN", "FAVOURITE"):
            self.assertIn(word, readme, word)
        for secret in ("Itagaki", "jiggle", "Halo 2 Chief"):
            self.assertNotIn(secret, readme)


if __name__ == "__main__":
    unittest.main()
