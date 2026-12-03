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

    def test_vignette_on_by_default(self):
        menu = read("src/menu.c")
        self.assertEqual(menu.count("m->video.fx_vig = 1; m->video.fx_grain = 1;"), 2)   # video_defaults and video_restore; GRAIN ON too (her order 2026-11-15)
        self.assertNotIn("m->video.fx_vig = m->video.fx_grain = 0;", menu)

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
        self.assertIn("m->video.fx_vig = data[SETTINGS_SIZE_FX] >> 2 & 1;", s)   # a stored value is read as stored


class Vignette(unittest.TestCase):
    def test_mesh_b(self):   # Cortana vig_mock B: rings 0.60 / 0.80 / 1.00, the rim; multipliers 1.00 / 0.843 / 0.598, corner 0.55 (CLASSIC's falloff: smoothstep 0.60 .. 1.10, 0.45)
        c = read("src/pvr_fx.c")
        self.assertIn("static const float vig_pvr_ring[VIG_PVR_RINGS - 1] = { 0.60f, 0.80f, 1.00f };", c)
        self.assertIn("#define VIG_PVR_RINGS 4", c)
        self.assertIn("vig_pvr.spokes = 16;", c)
        lens = read("third_party/sh4der-core/include/sh4der_lens.h")
        inner, outer, k = (float(re.search(r"#define SH4DER_LENS_VIG_%s\s+([0-9.]+)f" % n, lens).group(1)) for n in ("INNER", "OUTER", "STRENGTH"))

        def m(r):
            t = min(max((r - inner) / (outer - inner), 0.0), 1.0)
            return 1.0 - k * t * t * (3.0 - 2.0 * t)
        self.assertEqual([round(m(r), 3) for r in (0.60, 0.80, 1.00, 1.5)], [1.0, 0.842, 0.597, 0.55])
        self.assertEqual((4 - 1) * 2 * (16 + 1), 102)   # vertices a frame (CLASSIC: 9 bands x 66 = 594)

    def test_draw_and_row(self):
        c = read("src/pvr_fx.c")
        self.assertIn("if (row_vig && vig_classic) {", c)
        self.assertIn("else if (row_vig) { if (!vig_pvr_set) { vig_pvr_set = (uint8_t)vig_pvr_setup(w, h);", c)
        self.assertIn("} if (vig_pvr_set) vig_pvr_draw(fade); }", c)   # #496: the vignette eases in with the glow (FX_FADE_S), its VIGNETTE on row PARITYTEST only
        self.assertIn("lens_ok = lens_tried = vig_set = vig_pvr_set = 0;", c)   # rebuilt after a PVR start
        self.assertIn("c.blend.src = PVR_BLEND_DESTCOLOR;", c[c.index("static int vig_pvr_setup("):])   # multiply, as CLASSIC
        self.assertIn("sh4der_fx_set_vig_classic(menu_dev_image && menu_vig_classic);", read("src/level.c"))   # the release draws PVR
        menu = read("src/menu.c")
        self.assertIn("menu_vig_classic = 0; }   /* #293, #333: likewise */", menu)   # never saved: a release image resets it
        self.assertNotIn("vig_classic", read("src/settings.c"))
        self.assertIn('lang_snprintf(value, cap, "< %s >", menu_vig_classic ? "CLASSIC" : "PVR");', read("src/menu_draw.c"))


if __name__ == "__main__":
    unittest.main()
