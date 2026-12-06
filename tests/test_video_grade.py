"""#510 (her order 2026-12-05, "no pass at all"): VIDEO BRIGHTNESS / CONTRAST are removed. No menu row, always neutral 0 / 0, a saved value is ignored, and no grade
code runs or draws anywhere (menu, campaign, FIREFIGHT, MP, cutscenes): level.c has no video_grade_draw and no sh4der_look / video_grade include. HALOCFG bytes 361-362
stay in the layout and are written neutral (step 0 + 10)."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(p):
    return (ROOT / p).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class NoGradePass(unittest.TestCase):
    def test_draw_path_unreachable(self):
        for f in sorted((ROOT / "src").glob("*.c")):
            t = read(f.relative_to(ROOT))
            self.assertNotIn("video_grade_draw", t, f.name)            # no grade layer function, no per-frame call
            self.assertNotIn("sh4der_look_solve", t, f.name)           # no grade solve (palette / layer work)
            self.assertNotIn("GRADE_Z", t, f.name)
            self.assertIsNone(re.search(r'#include "video_grade\.h"', t) if f.name != "settings.c" else None, f.name)   # settings.c keeps VIDEO_GRADE_RANGE for the neutral byte
        lv = read("src/level.c")
        self.assertNotIn('#include "sh4der_look.h"', lv)
        self.assertIn('printf("VIDEO preset=%s res=%dx%d AA=%s draw=%s grade=off\\n"', lv)   # the once-per-load row says it

    def test_no_rows(self):
        menu, draw = read("src/menu.c"), read("src/menu_draw.c")
        self.assertNotIn("case VROW_BRIGHTNESS", draw)
        self.assertNotIn("case VROW_CONTRAST", draw)
        self.assertEqual(menu.count("case VROW_BRIGHTNESS"), 1)   # only the -Wswitch break: nothing to step
        self.assertIn("case VROW_BRIGHTNESS: case VROW_CONTRAST: break;", menu)
        rows = menu[menu.index("const video_row_id_t video_tab_rows"):]
        self.assertNotIn("VROW_BRIGHTNESS", rows[:rows.index("};")])
        self.assertEqual(menu.count("{ VROW_CAMPAIGN_FOV },"), 1)                  # CAMERA, the match ELF's table
        self.assertEqual(menu.count("{ VROW_CAMPAIGN_FOV PVR_FX_CAMERA_ROWS },"), 1)   # the campaign ELF's (PVR_FX_CAMERA_ROWS is empty since #511)
        self.assertEqual(menu.count("= { 8, 1 + PVR_FX_CAMERA_N,"), 2)   # CAMERA counts one row (FIELD OF VIEW) in both tables; DISPLAY 8 (ANTI-ALIASING gone)
        self.assertIn("#define PVR_FX_CAMERA_N 0", menu)
        self.assertNotIn('*label = "BRIGHTNESS"', draw)
        self.assertNotIn('*label = "CONTRAST"', draw)

    def test_always_neutral(self):
        menu, st = read("src/menu.c"), read("src/settings.c")
        self.assertIn("m->video.grade_brightness = m->video.grade_contrast = 0;   /* #510: BRIGHTNESS / CONTRAST removed", menu)   # menu_init
        self.assertIn("m->video.grade_brightness = m->video.grade_contrast = 0;   /* #510: a saved BRIGHTNESS / CONTRAST never comes back */", menu)   # menu_sanitize
        self.assertIn("pending.grade_brightness = pending.grade_contrast = 0;", menu)   # RESTORE ALL DEFAULTS
        self.assertNotIn("VIDEO_GRADE_BRIGHTNESS_DEFAULT", menu + st)
        self.assertIn("m->video.grade_brightness = m->video.grade_contrast = 0;   /* #510 (her order 2026-12-05)", st)   # a saved 60 is ignored
        self.assertIn("out[SETTINGS_SIZE_GRADE] = out[SETTINGS_SIZE_GRADE + 1] = (uint8_t)VIDEO_GRADE_RANGE;", st)    # written neutral, layout kept
        self.assertIn("#define SETTINGS_SIZE_GRADE 361", read("src/settings.h"))



class NoLensPass(unittest.TestCase):   # #511 (her order 2026-12-05): VIGNETTE and GRAIN removed, no draw path in any mode
    def test_unreachable(self):
        for f in sorted((ROOT / "src").glob("*.c")):
            t = f.read_text(encoding="utf-8", errors="replace")
            for gone in ("sh4der_lens", "vig_pvr", "set_vig_classic", "sh4der_fx_set_lens", "menu_vig_classic", "row_vig", "row_grain"):
                self.assertNotIn(gone, t, (f.name, gone))
        self.assertNotIn("sh4der_lens.o", read("Makefile"))
        self.assertNotIn("sh4der_lens.o", read("mk/mp.mk"))

    def test_no_rows_and_forced_off(self):
        menu, draw = read("src/menu.c"), read("src/menu_draw.c")
        self.assertNotIn('*label = "VIGNETTE"', draw)
        self.assertNotIn('*label = "GRAIN"', draw)
        self.assertIn("#define PVR_FX_CAMERA_ROWS   /*", menu)
        self.assertEqual(menu.count("m->video.fx_vig = m->video.fx_grain = 0;"), 2)   # defaults and RESTORE ALL
        self.assertIn("v->fx_vig = v->fx_grain = 0;", menu)   # sanitize
        s = read("src/settings.c")
        self.assertIn("m->video.fx_vig = m->video.fx_grain = 0;   /* #511", s)   # a saved ON is ignored
        self.assertNotIn("m->video.fx_vig = data[", s)
        self.assertIn("0 << 2 | 0 << 3 |", s)   # the writer writes 0


if __name__ == "__main__":
    unittest.main()
