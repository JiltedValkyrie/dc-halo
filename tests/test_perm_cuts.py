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

    def test_heavy_fire_and_detonation_keep_their_two_smallest(self):   # R4 (AUDIO_TIERS.md): every campaign map, tags of 20 KB or more
        big = lambda tag, cls, sizes: [dict(tag=tag, cls=cls, perm=f"p{i}", size=s, sound=f"s{tag}") for i, s in enumerate(sizes)]
        by_tag = {1: big(1, 4, [9000, 7000, 8000, 6000]), 2: big(2, 1, [5000, 5000, 5000]), 3: big(3, 4, [12000, 11000]), 4: big(4, 0, [9000] * 4),
                  5: big(5, 1, [30000, 10000, 20000])}
        cuts = sa.cut_permutations("c10", by_tag)
        self.assertEqual([r["perm"] for r in by_tag[1]], ["p1", "p3"])     # 30 KB: the two smallest, in OpenCE's order
        self.assertEqual(len(by_tag[2]), 3)                                  # 15 KB: under the line
        self.assertEqual(len(by_tag[3]), 2)                                  # two already
        self.assertEqual(len(by_tag[4]), 4)                                  # projectile impact: not a heavy class (c10 has no map cut)
        self.assertEqual([r["perm"] for r in by_tag[5]], ["p1", "p2"])
        self.assertEqual({c["tag"]: (c["kept"], c["dropped"], c["bytes"]) for c in cuts}, {1: (2, 2, 17000), 5: (2, 1, 30000)})
        by_tag = {1: big(1, 4, [9000, 7000, 8000, 6000])}
        self.assertEqual(sa.cut_permutations("ff_landfall", by_tag), [])   # not a campaign map
        self.assertEqual(len(by_tag[1]), 4)
        by_tag = {1: big(1, 4, [9000, 7000, 8000, 6000, 5000])}
        cuts = sa.cut_permutations("a30", by_tag)                            # the map cut (first 3) then R4 (2 smallest of those)
        self.assertEqual([r["perm"] for r in by_tag[1]], ["p1", "p2"])
        self.assertEqual((cuts[0]["kept"], cuts[0]["dropped"]), (2, 3))

    def test_other_maps_are_untouched(self):
        by_tag = {1: rows(1, 0, 7)}
        self.assertEqual(sa.cut_permutations("c10", by_tag), [])
        self.assertEqual(len(by_tag[1]), 7)


if __name__ == "__main__":
    unittest.main()
