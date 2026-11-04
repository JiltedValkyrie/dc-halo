"""MULTIPLAYER far tier without cross-quads (her 2026-11-04 order, Lead ruling): the MP bake gives trees and plants the XFAR cut, the campaign is byte for byte what it was.
Host test, no bake: the gates only."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_models as cm  # noqa: E402
import xfar  # noqa: E402

MODELS = ("scenery\\trees\\tree_desert_dead\\tree_desert_dead", "scenery\\trees\\tree_desert_whitebark\\tree_desert_whitebark", "scenery\\plants\\plant_broadleaf_short\\plant_broadleaf_short",
          "scenery\\trees\\tree_pine\\tree_pine", "scenery\\plants\\plant_broadleaf_tall\\plant_broadleaf_tall", "scenery\\trees\\tree_pine_snowsmall\\tree_pine_snowsmall",
          "scenery\\trees\\tree_pine_snow\\tree_pine_snow")
OWN_LOD = ("scenery\\trees\\tree_leafy\\tree_leafy", "scenery\\trees\\tree_leafy_medium\\tree_leafy_medium", "scenery\\trees\\tree_leafy_sapling\\tree_leafy_sapling")
ROCK = "scenery\\rocks\\boulder_large_grey\\boulder_large_grey"


class MpXfarTrees(unittest.TestCase):
    def tearDown(self):
        cm.XFAR_MP_TREES = False

    def test_campaign_default_gives_no_row(self):
        self.assertFalse(cm.XFAR_MP_TREES)
        for p in MODELS + OWN_LOD + ("scenery\\trees\\tree_pine_tall\\tree_pine_tall", "levels\\c10\\scenery\\c10_bigplant"):
            self.assertFalse(cm.xfar_mp_tree(p), p)

    def test_mp_flag_takes_the_seven_and_not_the_own_lod_models(self):
        cm.XFAR_MP_TREES = True
        for p in MODELS:
            self.assertTrue(cm.xfar_mp_tree(p), p)
        for p in OWN_LOD:
            self.assertFalse(cm.xfar_mp_tree(p), p)
        self.assertFalse(cm.xfar_mp_tree(ROCK))   # rocks keep the hand cut path
        self.assertFalse(cm.xfar_mp_tree("vehicles\\warthog\\warthog"))

    def test_organic_gate_untouched(self):
        cm.XFAR_MP_TREES = True
        self.assertTrue(cm.arena_organic(ROCK))
        self.assertFalse(cm.arena_organic(MODELS[3]))   # OUTPOST's arena tier still excludes trees

    def test_no_cards_writes_nothing(self):
        models = [{"tag": 1, "name": MODELS[0], "prop_lod": {"near_tris": 352}}, {"tag": 2, "name": MODELS[2], "prop_lod": {"near_tris": 392}}]
        self.assertEqual(len(xfar.trees_of(models)), 2)                 # campaign: cards
        self.assertEqual(xfar.trees_of(models, rocks=False), xfar.trees_of(models))
        self.assertEqual(xfar.trees_of(models, True, False), [])        # --no-cards

    def test_mp_models_sets_and_clears_the_flag(self):
        src = (ROOT / "tools" / "assets" / "mp_models.py").read_text(encoding="utf-8")
        self.assertIn("XFAR_MP_TREES = True", src)
        self.assertIn("XFAR_MP_TREES = False", src)

    def test_small_tree_gets_a_size_zero_row(self):
        src = (ROOT / "tools" / "assets" / "convert_models.py").read_text(encoding="utf-8")
        self.assertEqual(src.count('xfar_rows.append((t.index, b"", zlib.crc32(blob)))'), 1)   # level.c xfar_self: a size 0 models_x.pak row, own mesh to XFAR_WU
        rows = cm.write_tier_pak([(5, b"", 1), (9, b"DCMD" + bytes(92), 2)])
        back = {t: len(b) for t, b, _ in cm.read_tier_pak(rows)}
        self.assertEqual(back, {5: 0, 9: 96})

    def test_build_map_passes_no_cards_for_mp_only(self):
        src = (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8")
        self.assertEqual(src.count('"--no-rock-cards", "--no-cards"'), 1)
        self.assertIn("if name in mp_maps.MP_MAPS", src)


if __name__ == "__main__":
    unittest.main()
