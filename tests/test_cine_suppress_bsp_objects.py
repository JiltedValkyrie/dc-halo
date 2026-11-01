"""OVERNIGHT_QUEUE item 6 (FEATURE_GAPS F87): `cinematic_suppress_bsp_object_creation` (OpenCE hs/hs.c:10239, cinematics.c:228, objects/object_types.c:1170). d40's x70 finale (both variants) calls it
with true: the BSPs the scene loads place none of their scenario objects. The baked scene carries a flag; the runtime draws only the scene's own cast (the rows past the .pl's static ones).
The flag reaches the game with a d40 cinematics rebake; an old pak simply has no bit."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
HEADER = (ROOT / "src" / "cinematic.h").read_text(encoding="utf-8")
CINE_C = (ROOT / "src" / "cinematic.c").read_text(encoding="utf-8")
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
BUILD = (ROOT / "tools" / "assets" / "build_cinematics.py").read_text(encoding="utf-8")
D40 = (ROOT / "tools" / "assets" / "campaign_maps" / "d40.py").read_text(encoding="utf-8")


class SuppressBspObjects(unittest.TestCase):
    def test_the_flag_bit_is_free_and_the_same_in_the_header_and_the_compiler(self):
        self.assertIn("#define CINEMATIC_SCENE_NO_BSP_OBJECTS 0x200u", HEADER)
        self.assertIn("SCENE_NO_BSP_OBJECTS = 0x200", BUILD)
        # the scene's bsp word: bits 0..7 the BSP, 8 locked, 9 this flag, 12..15 merged scene, 16..31 lock tick
        self.assertEqual(0x200 & (0xff | 0x100 | 0xf000 | 0xffff0000), 0)

    def test_the_compiler_sets_it_from_the_scene_option(self):
        import build_cinematics as bc
        report = {"merged_scene": None, "lock_tick": 0}
        plain = bc.scene_word(7, {"skippable": True}, report)
        flagged = bc.scene_word(7, {"skippable": True, "suppress_bsp_objects": True}, report)
        self.assertEqual(plain, 7)
        self.assertEqual(flagged, 7 | 0x200)                                  # bit 9, nothing else moves
        self.assertEqual(bc.scene_word(7, {"suppress_bsp_objects": True}, report), 7 | 0x100 | 0x200)   # locked (not skippable) keeps its own bit
        self.assertEqual(bc.scene_word(7, {"suppress_bsp_objects": True}, {"merged_scene": 2, "lock_tick": 9}), 7 | 0x100 | 0x200 | 3 << 12 | 9 << 16)

    def test_only_the_x70_scenes_ask_for_it(self):
        scenes = D40[D40.index("CINEMATIC_SCENES = ("):D40.index("# the threads x70's scripts wake")]
        flagged = re.findall(r'\("([a-z0-9_]+)", "([a-z0-9_]+)", \{[^}]*"suppress_bsp_objects": True', scenes)
        self.assertEqual(flagged, [("x70", "x70_finale"), ("x70_legendary", "x70_finale")])
        self.assertEqual(scenes.count("suppress_bsp_objects"), 2)

    def test_the_runtime_reads_it_per_scene_and_skips_only_the_static_rows(self):
        self.assertIn("int cinematic_scene_suppresses_bsp_objects(unsigned scene);", HEADER)
        self.assertIn("(scenes[scene].bsp & CINEMATIC_SCENE_NO_BSP_OBJECTS) != 0", CINE_C)
        self.assertIn("cine_suppress_bsp_objects=cinematic_scene_suppresses_bsp_objects(scene);", LEVEL)
        self.assertIn("if(cinema_mode && cine_suppress_bsp_objects && k < static_placement_count) continue;", LEVEL)
        start = LEVEL.index("if(cinematic_start(scene)<0)")
        self.assertLess(start, LEVEL.index("cine_suppress_bsp_objects=cinematic_scene_suppresses_bsp_objects(scene);"))

    def test_the_census_row_is_no_longer_missing(self):
        table = (ROOT / "tools" / "assets" / "cinematic_table.py").read_text(encoding="utf-8")
        self.assertIn('"cinematic_suppress_bsp_object_creation": ("HYPOTHESIS", "CODED, baked in window 4 (d40 cinematics.bin), boot pending', table)


if __name__ == "__main__":
    unittest.main()
