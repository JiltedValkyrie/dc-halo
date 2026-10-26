"""The README stays short (the user, 2026-10-26): what the project is, how to build it, the map editor, legal, credits. Feature and settings detail lives in the menus and docs/GAME_GUIDE.md."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class ReadmeShort(unittest.TestCase):
    def test_length_and_sections(self):
        text = (ROOT / "README.md").read_text(encoding="utf-8")
        self.assertLess(len(text.splitlines()), 100)
        heads = re.findall(r"^## (.+)$", text, re.M)
        self.assertEqual(heads, ["Build", "Launcher", "dce-map-editor", "Legal", "Credits and third-party code", "Approach"])

    def test_no_menu_detail_in_readme(self):
        text = (ROOT / "README.md").read_text(encoding="utf-8")
        words = re.compile(r"(?i)\b(triangles?|tris|vertex|vertices|wu|QUALITY|FIREFIGHT|DISCOGRAPHY)\b")
        self.assertEqual(words.findall(text), [])

    def test_relative_links_exist(self):
        text = (ROOT / "README.md").read_text(encoding="utf-8")
        for target in re.findall(r"\]\((?!https?:)([^)#]+)", text):
            self.assertTrue((ROOT / target).exists(), target)
        guide = (ROOT / "docs/GAME_GUIDE.md").read_text(encoding="utf-8")
        for target in re.findall(r"\]\((?!https?:)([^)#]+)", guide):
            self.assertTrue((ROOT / "docs" / target).resolve().exists(), "GAME_GUIDE link " + target)


if __name__ == "__main__":
    unittest.main()
