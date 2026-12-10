"""The FIREFIGHT bots' data (src/firefight_bots.h) through its host test (tests/firefight_bots_test.c) and the pages that show it. Run: python tests/test_firefight_bots.py"""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc")) or shutil.which("cc")


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


@unittest.skipUnless(CC, "no C compiler")
class Data(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with tempfile.TemporaryDirectory() as t:
            exe = Path(t) / "t.exe"
            subprocess.run([CC, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/firefight_bots_test.c"), "-o", str(exe)], check=True)
            cls.out = subprocess.run([str(exe)], capture_output=True, text=True)

    def test_the_c_checks(self):
        self.assertEqual(self.out.returncode, 0, self.out.stdout)
        self.assertIn("firefight_bots_test: ok", self.out.stdout)


class Pages(unittest.TestCase):
    def test_the_codex_reads_the_table(self):
        draw = read("src/menu_draw.c")
        for needle in ("ffb_people[i].name", "ffb_people[i].argb", "who->backstory", "who->namesake", "menu_codex_max_scroll = "):
            self.assertIn(needle, draw, needle)
        menu = read("src/menu.c")
        self.assertIn("m->page = PAGE_FF_CODEX;", menu)
        self.assertIn("MENU_FF_ROW_CODEX", read("src/menu.h"))


if __name__ == "__main__":
    unittest.main()
