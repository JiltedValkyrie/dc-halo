"""vehicle_unload / vehicle_scripting_find_available_seats match the script's seat text against the LOWERED seat label without lowering the text (units.c :4941, :5291)."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_campaign as cc  # noqa: E402


class Stub:
    owner = "t"

    class map:
        SEAT_LABELS = {"warthog": ("W-driver", "W-passenger", "W-gunner")}

    def vehicle_arg(self, datum):
        return 1, "warthog"


class SeatTextCase(unittest.TestCase):
    def test_lower_case_text_matches(self):
        self.assertEqual(cc.Compiler.seat_mask(Stub(), 0, "w-gunner"), 4)
        self.assertEqual(cc.Compiler.seat_mask(Stub(), 0, "w-"), 7)
        self.assertEqual(cc.Compiler.seat_mask(Stub(), 0, ""), 7)

    def test_a_capital_in_the_text_matches_nothing(self):
        with self.assertRaises(ValueError):
            cc.Compiler.seat_mask(Stub(), 0, "W-gunner")


if __name__ == "__main__":
    unittest.main()
