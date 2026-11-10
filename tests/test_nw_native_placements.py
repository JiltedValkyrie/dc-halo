"""A native match draws every object the host made: the placement list is sized for it (lamb2k 60c82c6d).

level.c has no host harness, so this pins the source: the extra placements exist only in the POC block (the baseline side of the #if stays
empty, so the campaign and the non-native builds are unchanged) and only for a native match (mp_mode == 3), before the arrays are allocated."""
import re
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src/level.c").read_text(encoding="utf-8")
WORLD = (Path(__file__).resolve().parents[1] / "src/net/opence_world.h").read_text(encoding="utf-8")


class NativePlacements(unittest.TestCase):
    def block(self):
        start = LEVEL.index("placement_capacity = pcount + CINEMATIC_MAX_ACTORS")
        end = LEVEL.index("placements = calloc(placement_capacity, sizeof(placement_t));")
        return LEVEL[start:end]

    def test_native_match_adds_one_placement_per_world_object(self):
        b = self.block()
        self.assertIn("#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */", b)
        self.assertIn("if (mp_mode == 3) placement_capacity += OPENCE_WORLD_OBJECTS;", b)
        self.assertRegex(b, r"#else /\* POC-ONLY BASELINE \*/\n#endif /\* POC-ONLY END \*/")   # the baseline side stays empty
        self.assertEqual(b.count("placement_capacity +="), 1)

    def test_the_budget_is_known_before_any_array_is_sized_from_it(self):
        first = LEVEL.index("placements = calloc(placement_capacity")
        self.assertLess(LEVEL.index("placement_capacity += OPENCE_WORLD_OBJECTS"), first)

    def test_world_object_count_is_the_one_the_list_follows(self):
        self.assertRegex(WORLD, r"#define OPENCE_WORLD_OBJECTS 128u")

    def test_the_native_item_range_still_reserves_its_eight_spare_slots(self):
        self.assertIn("placement_capacity-8", LEVEL)
        self.assertRegex(LEVEL, r"placement_capacity<=static_placement_count\+8")


if __name__ == "__main__":
    unittest.main()
