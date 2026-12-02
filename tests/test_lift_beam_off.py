"""DEBUG TOOLS HIDE GRAV LIFT (her request 2026-10-30, debug only): the a50 grav lift is OpenCE decoration (no carry test, docs/archive/campaign/CAMPAIGN_RUNTIME.md), drawn here as the BSP's
purple `grav lift energy` material plus draw_lift_halos. The tool skips both; a session-only bit in the dev image's TOOLS tab, never saved, no preset touches it."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
rd = lambda n: (ROOT / "src" / n).read_text(encoding="utf-8", errors="replace")  # noqa: E731
LEVEL, MENU_C, MENU_H, DRAW, SETTINGS = rd("level.c"), rd("menu.c"), rd("menu.h"), rd("menu_draw.c"), rd("settings.c")


class LiftBeamOff(unittest.TestCase):
    def test_the_bit_and_row_exist(self):
        self.assertIn("MENU_DBG_LIFT_OFF = 2048u", MENU_H)
        self.assertIn("MENU_DBG_ALL = 65535u", MENU_H)
        self.assertIn("VROW_TOOL_LIFT", MENU_H)
        self.assertIn("{ VROW_TOOL_LIFT, MENU_DBG_LIFT_OFF }", MENU_C)
        self.assertIn("VROW_TOOL_VIS, VROW_TOOL_LIFT, VROW_TOOL_GIVE_SHIELD, VROW_TOOL_GIVE_CAMO, VROW_TOOL_THEATRE, VROW_TOOL_LOOK_DIAG, VROW_TOOL_DIRECT_FX }", MENU_C)
        self.assertIn("{ 9, 3 + PVR_FX_CAMERA_N, 5, 6, 4 + PVR_FX_EFFECTS_N, 9 + XF_INFO_N, 11, 11, 11, 9, 6, PVR_FX_TAB_COUNTS 2 }", MENU_C)   # DISPLAY 8 -> 9: TEXTURE FILTER (#477, 35f05f27)   # AI 7 -> 9: AI FAST COLL (1a128a4b), AI HENS EYES (a0f7fda6)   # SKULLS 2: GRUNT + ALL SKULLS (#473, 3c77c4f9)   # INFO 9 (#265)   # DISPLAY 9 -> 8, EFFECTS +1 (the FILTER row moved, her order 2026-11-13); RENDER 11: the flashlight rows (F-FLASH-TUNE) and the two lamp rows (F-LIGHT-MODES)   # DISPLAY 9 and CAMERA 3 since #307 (DISPLAY was 10 since HUD SIZE, #234); TOOLS has 11 rows now (index 8) and the 7 after it is the AI tab (9972dcbf: the BSP CHUNKS row; it was 6); DISPLAY 9 since VIDEO FILTER (#155); COMPARE 9 since KEEP ACROSS BSP (F142); DISTANCE 5 since F-BUMP-REMOVE
        self.assertIn('*label = "HIDE GRAV LIFT";', DRAW)

    def test_never_saved(self):
        self.assertEqual(2, SETTINGS.count("MENU_DBG_LIFT_OFF"))   # excluded when writing and when reading, like GODMODE / FREEZE AI / SHOW HIDDEN WALLS

    def test_both_draws_are_skipped(self):
        self.assertIn("if (CPERF_OFF(CP_LIGHTS) || (dbg_bits & MENU_DBG_LIFT_OFF)) return;", LEVEL)   # draw_lift_halos
        self.assertIn("(dbg_bits & MENU_DBG_LIFT_OFF) && materials[c->material].shader == lift_beam_shader", LEVEL)
        self.assertEqual(2, LEVEL.count(r'"levels\\a50\\shaders\\grav lift energy"'))   # resolved at both BSP loaders

    def test_the_tool_is_release_gated_and_off_by_default(self):
        self.assertIn("m->video.debug_bits = menu_dev_image ? m->video.debug_bits & MENU_DBG_ALL : 0u;", MENU_C)   # a release image never has it


if __name__ == "__main__":
    unittest.main()
