"""OBJECT SHADOWS names and help texts (user 2026-10-22): the WORLD SERIES credit John Brooks asked for stands in the menu help text and the README row."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CREDIT = "Used with permission by John Brooks"


class CreditTests(unittest.TestCase):
    def test_world_series_credit_in_menu_and_readme(self):
        menu_draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        start = menu_draw.index("case VROW_OBJECT_SHADOWS:")
        row = menu_draw[start:menu_draw.index("break;", menu_draw.index("snprintf(value, cap", start))]
        notes = [line for line in row.splitlines() if "front-row seats" in line]
        self.assertTrue(notes, "the WORLD SERIES help text")
        for line in notes:
            self.assertIn(CREDIT, line)
        readme = (ROOT / "README.md").read_text(encoding="utf-8")
        shadows = next(line for line in readme.splitlines() if line.startswith("| Object shadows | off,"))
        self.assertIn(CREDIT, shadows)

    def test_value_names(self):
        menu_draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        for name in ("ITALIAN", "FAIRY", "FOGGY HILL", "HEDGEHOG (LOW)", "HEDGEHOG (MED)", "HEDGEHOG (HIGH)", "WORLD SERIES"):
            self.assertIn(f'"{name}"', menu_draw)


if __name__ == "__main__":
    unittest.main()
