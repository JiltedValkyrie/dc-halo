"""The rarely heard permutation cut (her ruling 2026-10-30, docs/archive/audio/AUDIO.md, docs/AUDIO_PERM_CUTS.md): tools/assets/sfx_areas.py cut_permutations keeps the first
PERM_CUT_MAPS[map] permutations of the impact / detonation / weapon fire sounds on the tight maps and never drops a whole sound or another class."""
import importlib.util
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("sfx_areas", ROOT / "tools" / "assets" / "sfx_areas.py")
sa = importlib.util.module_from_spec(spec)
spec.loader.exec_module(sa)


def rows(tag, cls, n):
    return [dict(tag=tag, cls=cls, perm=f"p{i}", size=1000 + i, sound=f"s{tag}") for i in range(n)]


class PermCuts(unittest.TestCase):
    def test_only_the_listed_maps_and_classes(self):
        self.assertEqual(sa.PERM_CUT_MAPS, {"a30": 3, "b40": 3, "c40": 3})
        self.assertEqual(set(sa.PERM_CUT_CLASSES), {0, 1, 4, 13, 14, 15})
        for keep_out in (19, 26, 32, 33, 39, 44, 45, 46, 47, 50):   # dialogue, device, music, ambience, first person damage, scripted, game event (HUD)
            self.assertNotIn(keep_out, sa.PERM_CUT_CLASSES)

    def test_keeps_every_sound_and_its_first_permutations(self):
        by_tag = {1: rows(1, 0, 7), 2: rows(2, 4, 2), 3: rows(3, 19, 9), 4: rows(4, 14, 3)}
        cuts = sa.cut_permutations("a30", by_tag)
        self.assertEqual(sorted(by_tag), [1, 2, 3, 4])                       # no sound is removed
        self.assertEqual([r["perm"] for r in by_tag[1]], ["p0", "p1", "p2"])  # the first three, OpenCE's order
        self.assertEqual(len(by_tag[2]), 2)                                   # two or fewer: untouched
        self.assertEqual(len(by_tag[3]), 9)                                   # unit dialog: never
        self.assertEqual(len(by_tag[4]), 3)
        self.assertEqual([(c["tag"], c["dropped"], c["bytes"]) for c in cuts], [(1, 4, 1003 + 1004 + 1005 + 1006)])

    def test_other_maps_are_untouched(self):
        by_tag = {1: rows(1, 0, 7)}
        self.assertEqual(sa.cut_permutations("c10", by_tag), [])
        self.assertEqual(len(by_tag[1]), 7)


if __name__ == "__main__":
    unittest.main()
