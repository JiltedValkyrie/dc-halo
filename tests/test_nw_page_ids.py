"""Every `#define PAGE_x ((menu_page_t)(PAGE_DEBUG + N))` in src/menu.h has its own N.
Two lanes each took + 14 (PAGE_FILTER_ASK, #212, and PAGE_MP_SETUP, PR #222): ONLINE SETUP then ran the TV FILTER question's code."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class PageIds(unittest.TestCase):
    def test_page_offsets_are_unique(self):
        text = (ROOT / "src/menu.h").read_text(encoding="utf8")
        seen = {}
        for name, n in re.findall(r"#define\s+(PAGE_\w+)\s+\(\(menu_page_t\)\(PAGE_DEBUG\s*\+\s*(\d+)\)\)", text):
            self.assertNotIn(n, seen, f"{name} and {seen.get(n)} are both PAGE_DEBUG + {n}")
            seen[n] = name
        self.assertGreater(len(seen), 10)


if __name__ == "__main__":
    unittest.main()
