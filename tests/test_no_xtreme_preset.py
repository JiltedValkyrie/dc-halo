"""The quality presets are Performance, Balanced and Fidelity. The old fourth preset must not come back.

The names of the option values (OBJECT DETAIL, PARTICLES, DRAW DISTANCE and so on) are not presets and stay.
Run: python -m unittest tests.test_no_xtreme_preset"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE_BAN = re.compile(r"VIDEO_PRESET_XTREME|\bxtreme preset|\bXTREME preset", re.IGNORECASE)
DOC_BAN = re.compile(r"\bXtreme\b")
PLAYER_DOCS = ("docs/GAME_GUIDE.md", "docs/CONTROLS.md")


class NoFourthPreset(unittest.TestCase):
    def test_source_has_no_fourth_preset(self):
        hits = []
        for path in sorted((ROOT / "src").rglob("*.[ch]")):
            text = path.read_text(encoding="utf-8", errors="replace")
            for number, line in enumerate(text.splitlines(), 1):
                if SOURCE_BAN.search(line):
                    hits.append(f"{path.relative_to(ROOT)}:{number}")
        self.assertEqual(hits, [], "the Xtreme preset is retired")

    def test_player_pages_do_not_name_it(self):
        hits = []
        for name in PLAYER_DOCS:
            text = (ROOT / name).read_text(encoding="utf-8", errors="replace")
            for number, line in enumerate(text.splitlines(), 1):
                if DOC_BAN.search(line):
                    hits.append(f"{name}:{number}")
        self.assertEqual(hits, [], "the Xtreme preset is retired")

    def test_three_presets(self):
        header = (ROOT / "src/menu.h").read_text(encoding="utf-8", errors="replace")
        self.assertRegex(header, r"#define VIDEO_PRESETS 3\b")


if __name__ == "__main__":
    unittest.main()
