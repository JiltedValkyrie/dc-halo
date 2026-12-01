"""#354 (her order 2026-11-14): in a match and in FIREFIGHT the EFFECTS rows and the CAMERA tab's BRIGHTNESS, CONTRAST, VIGNETTE, GRAIN and EYE ADAPT are dim, inert, show the saved value and carry one note
(MENU_FX_OFF_NOTE, Gouache's text); FIELD OF VIEW and the light rows stay live; level.c video_live forces the same list and video_grade_draw skips."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))


def body(text, head):
    at = text[text.index(head):]
    return at[:at.index("\n}\n")]


class CameraMenu(unittest.TestCase):
    def setUp(self):
        self.menu, self.draw, self.level = read("src/menu.c"), read("src/menu_draw.c"), read("src/level.c")
        self.rows = body(self.menu, "int menu_fx_row_forced(int row) {")

    def test_one_note_in_one_place(self):
        self.assertEqual(self.draw.count('#define MENU_FX_OFF_NOTE "Not used in MULTIPLAYER and FIREFIGHT."'), 1)   # menu_draw.c: the lang extractor reads its literals
        self.assertNotIn("MENU_FX_OFF_NOTE", read("src/menu.h"))
        self.assertEqual(len(re.findall(r'"Not used in MULTIPLAYER and FIREFIGHT[.]"', self.draw + self.menu + self.level)), 1)   # only the define
        self.assertGreaterEqual(self.draw.count("MENU_FX_OFF_NOTE"), 3)   # the define, the VIDEO page and the MP DREAMCAST page

    def test_forced_rows(self):
        for row in ("PARTICLES", "VEHICLE_PARTICLES", "SHADER_WATER", "FILTER", "EYE_ADAPT", "BRIGHTNESS", "CONTRAST", "BLOOM_ON", "GODRAYS_ON", "FX_VIG", "FX_GRAIN"):
            self.assertIn("VROW_" + row, self.rows)
        self.assertIn("VROW_OBJECT_SHADOWS", self.rows)   # b27: a match and FIREFIGHT always draw the foot cones (video_live), so the row is dim there (her rule 2026-11-30)
        for row in ("CAMPAIGN_FOV", "OBJECT_LIGHTING", "WEAPON_SHAKE"):
            self.assertNotIn("VROW_" + row, self.rows)

    def test_inert_dim_and_saved_value(self):
        self.assertIn("if (menu_fx_row_forced(video_tab_rows[m->video_tab][*row])) return MENU_SILENT;", self.menu)
        page = body(self.draw, "static void page_video(page_t *p, const menu_t *m) {")
        self.assertIn("const int fx_off = menu_fx_row_forced(row_id);", page)
        self.assertIn("const int locked = dbg_off || fx_off ||", page)
        self.assertNotIn('"OFF"); note = MENU_FX_OFF_NOTE', page)   # the saved value stays shown, not OFF

    def test_gate_covers_the_camera_rows(self):
        gate = body(self.level, "static const video_t *video_live(video_t *dst, const video_t *src) {")
        self.assertIn("dst->grade_brightness = dst->grade_contrast = 0;", gate)
        self.assertNotIn("campaign_fov", gate)
        self.assertIn("if (!pause_menu || DCE_MULTIPLAYER || firefight_mode) return;", body(self.level, "static void video_grade_draw(void) {"))

    def test_flag_follows_the_firefight_run(self):
        self.assertRegex(self.level, r"menu_match_fx_off = 1;[^\n]*\n    firefight_mode = 1;")
        self.assertIn("menu_match_fx_off = 0;\n    firefight_mode = 0;", self.level)

    def test_docs(self):
        self.assertIn("(#354)", read("docs/GAME_GUIDE.md"))
        self.assertIn("(#354)", read("docs/CONTROLS.md"))


if __name__ == "__main__":
    unittest.main()
