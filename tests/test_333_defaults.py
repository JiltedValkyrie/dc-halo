"""#333 (her b6 orders 2026-11-13): the new video defaults and the PVR vignette (Gouache's B: 16 spokes x 3 bands, 102 vertices; CLASSIC 594 on a DEBUG row).
Source pins; the vignette mesh is rebuilt here from the library's falloff (sh4der_lens.h) and compared with Cortana's numbers."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


def presets():
    menu = read("src/menu.c")
    rows = menu[menu.index("const video_preset_t video_presets[VIDEO_PRESETS] = {"):]
    return re.findall(r"\{ (?:VIDEO_RES_DEFAULT|0), .*? \},", rows[:rows.index("};")], re.S)


class Presets(unittest.TestCase):
    def test_performance(self):   # DRAW DISTANCE DYNAMIC (STRONG), OBJECT DETAIL DYNAMIC (her rule 2026-11-15: DYNAMIC (STRONG) is gone from the menu), DETAIL DISTANCE 27 m
        perf = presets()[0]
        self.assertTrue(perf.startswith("{ VIDEO_RES_DEFAULT, VIDEO_DRAW_DYNAMIC_STRONG, VIDEO_OBJECT_DYNAMIC, 0, 1, VIDEO_DETAIL_DISTANCE_PERFORMANCE, 0,"), perf[:120])
        self.assertIn("PVR_FX_PRESET(0)", perf)   # BLOOM / GODRAYS OFF, VIGNETTE / GRAIN held OFF (#311)
        self.assertIn("#define VIDEO_DETAIL_DISTANCE_PERFORMANCE 3", read("src/menu.h"))
        self.assertIn("0.0f, 3.0f, 6.0f, 9.0f,", read("src/menu.c"))   # index 3 = 9 wu = 27 m (3 m a wu)

    def test_balanced_quiet(self):   # BLOOM and GODRAYS OFF, VIGNETTE free
        rows = presets()
        self.assertIn("PVR_FX_PRESET_QUIET", rows[1])
        self.assertIn("#define PVR_FX_PRESET_QUIET , 0, 0, 0", read("src/menu.h"))
        self.assertIn("PVR_FX_PRESET_FIDELITY", rows[2])   # her spec 2026-11-20: FIDELITY is a preset again (GODRAYS, NORMAL MAPS, DIFFRACTION ON; BLOOM ON as before)
        self.assertIn("PVR_FX_PRESET_FIDELITY", rows[3])   # the XTREME row (old saves only) keeps the same columns

    def test_vignette_removed(self):   # #511 (her order 2026-12-05): VIGNETTE and GRAIN gone, defaults 0 (tests/test_video_grade.py NoLensPass)
        menu = read("src/menu.c")
        self.assertNotIn("m->video.fx_vig = 1;", menu)
        self.assertEqual(menu.count("m->video.fx_vig = m->video.fx_grain = 0;"), 2)

    def test_old_saves_keep_their_values(self):   # a save keeps what it stored: settings_unpack's steps read the rows before #333 (settings_test.c: an old Performance reads CUSTOM, kept)
        menu = read("src/menu.c")
        self.assertIn("static const video_preset_t video_presets_v43[VIDEO_PRESETS] = {", menu)
        old = menu[menu.index("static const video_preset_t video_presets_v43[VIDEO_PRESETS] = {"):]
        old = old[:old.index("};")]
        self.assertIn("{ VIDEO_RES_DEFAULT, VIDEO_DRAW_PERFORMANCE, VIDEO_OBJECT_PERFORMANCE, 0, 1, 1, 0,", old)
        self.assertIn("VIDEO_CUT_DEFAULT, 1, 1, 1 PVR_FX_PRESET(1) },", old)
        self.assertIn("const video_preset_t *p = &video_preset_rows[i];", menu)
        self.assertIn("const video_preset_t *p = &video_preset_rows[preset];", menu)
        s = read("src/settings.c")
        self.assertIn("#define video_presets video_preset_rows", s)
        self.assertIn("    video_presets_saved(1);   /* #333", s)
        self.assertIn("    video_preset_rows = rows_in_force;\n    if (!lighting_marked) video_lighting_from_preset(&m->video);", s)
        self.assertIn("const int on = video_preset_of(&m->video) != VIDEO_PRESET_PERFORMANCE;", s)   # a save without the FX byte: as before
        self.assertNotIn("m->video.fx_vig = data[", s)   # #511: a stored VIGNETTE / GRAIN is ignored (forced 0)


class Vignette(unittest.TestCase):
    def test_gone(self):   # #511: the PVR mesh (102 verts a frame) and CLASSIC are removed with the row
        c = read("src/pvr_fx.c")
        for gone in ("vig_pvr", "vig_classic", "row_vig"):
            self.assertNotIn(gone, c)
        self.assertNotIn("vig_classic", read("src/menu.c") + read("src/menu_draw.c") + read("src/level.c") + read("src/settings.c"))

if __name__ == "__main__":
    unittest.main()
