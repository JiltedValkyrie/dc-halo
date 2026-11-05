"""OUTPOST / FIREFIGHT arena tier (docs/archive/graphics/PROP_REDUCTIONS.md "Arena far tier"): organic props only, models_a.pak, never the campaign's models.pak.
Tested on the converter's constants and text and on level.c's wiring; the numbers come from a conversion (convert_models.py --map X)."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_models as cm  # noqa: E402

LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")


class ArenaFarTierTests(unittest.TestCase):
    def test_constants_and_organic_rule(self):
        self.assertEqual(cm.ARENA_FAR_TRIS, 100)
        self.assertEqual(cm.ARENA_PAK, "models_a.pak")
        self.assertFalse(cm.arena_organic("scenery\\trees\\tree_leafy\\tree_leafy"))   # trees: her hand cuts, not QEM
        self.assertTrue(cm.arena_organic("scenery\\rocks\\boulder_snow_large\\boulder_snow_large"))
        self.assertTrue(cm.arena_organic("levels\\c40\\scenery\\c40_snowbush_dark\\c40_snowbush_dark"))
        for hard in ("scenery\\c_uplink\\c_uplink", "scenery\\c_field_generator\\c_field_generator", "vehicles\\warthog\\warthog",
                     "characters\\marine\\marine"):
            self.assertFalse(cm.arena_organic(hard), hard)
        self.assertFalse(cm.ARENA_BLOB)   # a module import never leaves the arena switch on

    def test_models_pak_is_not_touched_by_the_arena_blob(self):
        text = (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf-8")
        self.assertIn("arena_cut = (ARENA_BLOB or XFAR_BLOB) and prop and (arena_organic(tag.path) or (XFAR_BLOB and xfar_mp_tree(tag.path))) and model_total > (XFAR_MESH_MIN_TRIS if XFAR_BLOB else ARENA_FAR_TRIS)", text)
        self.assertIn("rows.append((t.index, len(blobs), len(blob)))", text)   # models.pak's row is the plain blob
        self.assertIn("(out / ARENA_PAK).write_bytes(write_tier_pak(arena_rows))", text)
        self.assertIn('"--no-arena-far" not in argv', text)

    def test_runtime_is_firefight_only_and_optional(self):
        opener = LEVEL[LEVEL.index("static void arena_pak_open(void) {"):]
        opener = opener[:opener.index("\n}\n")]
        self.assertIn("if (!firefight_mode) return;", opener)
        self.assertIn("if (!f) return;", opener)   # absent pak: the models.pak blobs, never a load failure
        self.assertIn("ka = arena_pak && !base", LEVEL)   # the fallback (base 1) skips it
        self.assertIn("static int ff_lowest_tier(const placement_t *pl) {", LEVEL)
        self.assertIn("ff_lowest_tier(pl))", LEVEL)
        self.assertIn("MODEL_TIER_PAK_ARENA", (ROOT / "src/model_tier.h").read_text(encoding="utf-8"))

    def test_a_hand_cut_arena_obj_is_the_trees_tier(self):
        """Her tree cuts (2026-10-26): import/3d/<map>/<category>/<name>/<name>_arena.obj replaces the parts it names in models_a.pak only."""
        import import_3d as i3
        self.assertEqual(i3.model_arena_file("b30", "scenery/tree_leafy_doublewide").name, "tree_leafy_doublewide_arena.obj")
        text = (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf-8")
        self.assertIn("i3.model_overrides(m, t, names, name, arena=True)", text)
        self.assertIn("OVERRIDE.update(arena_ov)", text)
        self.assertIn("OVERRIDE.update(saved_override)", text)   # models.pak's own overrides are put back

    def test_lowest_tier_beats_an_editor_high_and_the_counters_are_verbose_only(self):
        self.assertIn("|| ff_lowest_tier(pl),", LEVEL)   # placement_lod_in_t.exempt: an editor PLOD_HIGH cannot turn FAR back into NEAR in a run
        self.assertIn("const int ffp = show_stats == 2 && firefight_mode", LEVEL)
        self.assertIn("if (show_stats == 2 && !translucent && firefight_mode && far_scenery(pl)", LEVEL)
        text = (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf-8")
        self.assertIn("FAR_OVERRIDE.clear()   # the vehicles' far hand cuts never reach a prop's arena blob", text)
        self.assertIn("FAR_OVERRIDE.update(saved_far)", text)

    def test_staged_with_the_other_paks(self):
        text = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        self.assertIn('"models_a.pak"', text[text.index("def stage_a10_disc("):text.index("def main(")], "stage_a10_disc")
        for f in ("tools/assets/build_map.py", "tools/disc_sort.py"):
            self.assertIn('"models_a.pak"', (ROOT / f).read_text(encoding="utf-8"), f)


if __name__ == "__main__":
    unittest.main()
