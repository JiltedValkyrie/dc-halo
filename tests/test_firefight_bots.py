"""The FIREFIGHT bots' data (src/firefight_bots.h) against the bible (docs/archive/firefight/FIREFIGHT_BOTS.md) and the pages that show it. Run: python tests/test_firefight_bots.py"""
import os
import re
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

    def test_the_bible_says_what_the_header_says(self):
        if not (ROOT / "docs/archive/firefight/FIREFIGHT_BOTS.md").exists():
            self.skipTest("docs/archive is git-ignored")
        bible = read("docs/archive/firefight/FIREFIGHT_BOTS.md")
        rows = [l.split("|") for l in self.out.stdout.splitlines() if re.match(r"^\d\|", l)]
        self.assertEqual(len(rows), 3)
        for _, name, full, age, colour in rows:
            self.assertIn(f"**{name} ({full}).**", bible, name)
            self.assertIn(full, bible)
            self.assertIn(f"| {age} |", bible)
            self.assertIn(f"bot {rows.index([_, name, full, age, colour]) + 2}, {colour}", bible)
        self.assertNotIn("Soren", bible)
        self.assertNotIn("ronoun", bible)   # no pronouns field (her ruling 2026-10-24): the genders are in the backstory text
        self.assertNotIn("she / her", bible)
        self.assertNotIn("he / him", bible)


class Pages(unittest.TestCase):
    def test_the_codex_reads_the_table(self):
        draw = read("src/menu_draw.c")
        for needle in ("ffb_people[i].name", "ffb_people[i].argb", "who->backstory", "who->namesake", "menu_codex_max_scroll = "):
            self.assertIn(needle, draw, needle)
        menu = read("src/menu.c")
        self.assertIn("m->page = PAGE_FF_CODEX;", menu)
        self.assertIn("MENU_FF_ROW_CODEX", read("src/menu.h"))

    def test_docs_mention_the_codex(self):
        for doc in ("docs/GAME_GUIDE.md", "docs/CONTROLS.md", "docs/archive/ui/MENU_LAYOUT.md"):
            if (ROOT / doc).exists():
                self.assertIn("CODEX", read(doc), doc)
        for secret in ("Itagaki", "jiggle", "Halo 2 Chief"):
            self.assertNotIn(secret, read("docs/GAME_GUIDE.md"))

    def test_sources_are_cited(self):
        if not (ROOT / "docs/archive/firefight/FIREFIGHT_BOTS.md").exists():
            self.skipTest("docs/archive is git-ignored")
        bible = read("docs/archive/firefight/FIREFIGHT_BOTS.md")
        self.assertGreaterEqual(len(re.findall(r"\]\(https://", bible)), 5)   # 1-2 sources per namesake: 5 since 5d9c7817 (Scholar dropped the REEF Yidinji sentence and its link, a clan-held story wrongly paraphrased); 6 before
        for word in ("**REEF.**", "**KILN.**", "**QUILL.**", "Source quality"):
            self.assertIn(word, bible)


if __name__ == "__main__":
    unittest.main()
