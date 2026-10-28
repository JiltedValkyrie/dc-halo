"""OUTPOST callsign rules: tools/assets/outpost_lists/outpost.json (the author's list) and src/outpost_callsigns.h (generated from it, tools/assets/outpost_lists.py).
Halo: DCE DEPARTURE, not OpenCE. The C side is pinned by tests/outpost_save_test.c (the classes, the labels, the randomiser)."""
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import outpost_lists as ol  # noqa: E402


class CallsignLists(unittest.TestCase):
    def test_the_header_is_the_list(self):
        self.assertEqual(ol.main(["--check"]), 0, "run: python tools/assets/outpost_lists.py")

    def test_the_list_has_every_category(self):
        lists = ol.load()
        for name in ("neutral", "impressive", "really", "inappropriate", "banned", "reserved"):
            self.assertIn(name, lists)
        self.assertEqual(lists["neutral"], [])

    def test_reserved_holds_the_story_names_and_losr(self):
        reserved = ol.load()["reserved"]
        for name in ("REEF", "KILN", "QUILL", "CHIEF", "LOSR"):
            self.assertIn(name, reserved)
        self.assertEqual(len(reserved), len(set(reserved)), "no duplicates")

    def test_every_entry_is_a_callsign(self):
        for name, words in ol.load().items():
            for w in words:
                self.assertRegex(w, r"^[A-Z0-9]{1,8}$", f"{name}: {w}")

    def test_hyphens_are_dropped_on_both_sides(self):
        self.assertEqual(ol.norm("sg-1"), "SG1")
        self.assertIn("SG1", ol.load()["impressive"])

    def test_a_bad_entry_is_refused(self):
        with tempfile.TemporaryDirectory() as tmp:
            bad = Path(tmp) / "bad_outpost.json"
            bad.write_text('"user_tags" = {\n    "banned" = [\n        "NO GOOD!",\n    ]\n}\n', encoding="utf-8")
            with self.assertRaises(ol.ListError):
                ol.load(bad)


if __name__ == "__main__":
    unittest.main()
