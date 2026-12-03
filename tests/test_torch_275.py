"""#275 TORCH: the flashlight's beam is SH4DER-CORE's near add (flashlight.h), its edge is a screen carve and boost drawn by level.c torch_draw in the
campaign only, before EYE ADAPT. Source pins (no compile): the call sites, the guard, the link, the reach constants."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf8")


class TorchPins(unittest.TestCase):
    def test_torch_centre_and_radii_are_not_scaled_twice(self):   # #306: scr_cx, scr_sx, rscale_x carry fsaa_x already (video_setup_target); AA 2X put the torch at the right edge, twice as wide as tall
        level = read("src/level.c")
        i = level.index("static void torch_draw(void) {")
        body = level[i:level.index("\n}\n", i)]
        self.assertNotIn("* fsaa_x", body)
        self.assertIn("sh4der_torch_radii(scr_sx, scr_sy,", body)
        self.assertIn("sh4der_torch_boost_mesh_core(torch_v, scr_cx, scr_cy,", body)
        self.assertNotIn("(640.0f * rscale_x + 2.0f * scr_off) * fsaa_x", level)   # EYE ADAPT's quad had the same double width
        self.assertIn("rscale_x = rscale * fsaa_x;", level)   # the premise: the scale already holds fsaa_x
        self.assertIn("scr_mid = 320.0f * rscale_x + scr_off;", level)

    def test_torch_centre_is_100_percent_at_the_release_strength(self):   # her order 2026-11-21: the hot centre was x1.5 (strength 0.85 over the library's 0.425, clamped), now x1.0
        level = read("src/level.c")
        i = level.index("static void torch_draw(void) {")
        body = level[i:level.index("\n}\n", i)]
        self.assertIn("const float kb = shz_clampf(k * flashlight_look.strength * (1.0f / FLASHLIGHT_STRENGTH), 0.0f, 1.5f);", body)
        self.assertNotIn("SH4DER_TORCH_NEAR_K", body)

    def test_flashlight_term_is_the_near_add(self):
        head = read("src/flashlight.h")
        self.assertIn('#include "sh4der_torch.h"', head)
        self.assertIn("sh4der_torch_near_at(shz_mag_sqr3f(x, y, z), f->power, flashlight_look.strength, flashlight_look.inv_r2)", head)
        self.assertNotIn("shz_divf_fsrra(z * z, d2)", head)   # the cone is gone from the term
        self.assertIn("DEPARTURE", head)
        self.assertIn("#275", head)

    def test_reach_is_the_near_add_reach(self):
        head = read("src/flashlight.h")
        self.assertIn("#define FLASHLIGHT_RADIUS 6.0f", head)   # SPOT C (6.0 of #295, back on 2026-11-30; 5.0 between, #455): the game's reach; the library keeps its own default
        tor = read("third_party/sh4der-core/include/sh4der_torch.h")
        self.assertIn("#define SH4DER_TORCH_NEAR_WU     7.0f", tor)
        self.assertIn("#define FLASHLIGHT_SPOT_REACH 5.0f", head)

    def test_blob_keeps_five_units(self):
        text = read("src/level.c")
        self.assertIn("cam[k] + aim_fwd[k] * FLASHLIGHT_SPOT_REACH", text)
        self.assertIn("d[2] >= FLASHLIGHT_SPOT_REACH", text)
        self.assertNotIn("cam[k] + aim_fwd[k] * FLASHLIGHT_RADIUS", text)
        self.assertNotIn("d[2] >= FLASHLIGHT_RADIUS", text)

    def test_torch_draw_before_expo_in_campaign_only(self):
        text = read("src/level.c")
        self.assertEqual(text.count("static void torch_draw(void) {"), 1)
        self.assertEqual(text.count("torch_draw();"), 1)
        guard_start = text.index("#if !DCE_MULTIPLAYER\n/* #275 TORCH")
        guard_end = text.index("#endif", text.index("static void torch_draw(void) {"))
        self.assertLess(guard_start, text.index("static void torch_draw(void) {"))
        self.assertLess(text.index("static void torch_draw(void) {"), guard_end)
        call = text.index("    torch_draw();")
        self.assertIn("#if !DCE_MULTIPLAYER\n    torch_draw();", text)
        self.assertLess(call, text.index("    lh_frame_end();   /* #217"))
        self.assertLess(text.index("    lh_frame_end();   /* #217"), text.index("    profile_overlay_draw();"))   # under the HUD (ng_refused_line left with (A))

    def test_torch_draw_uses_the_library_and_no_serial(self):
        text = read("src/level.c")
        body = text[text.index("static void torch_draw(void) {"):]
        body = body[:body.index("\n}\n") + 3]
        for name in ("sh4der_torch_headers(", "sh4der_torch_radii(", "sh4der_torch_tan_of_cos2(", "sh4der_torch_carve_mesh_to(", "sh4der_torch_umax(", "sh4der_torch_boost_mesh_core(", "sh4der_torch_dark_range(flash.lum_avg, lo, hi)",
                     "sh4der_torch_draw("):
            self.assertIn(name, body)
        self.assertEqual(body.count("printf"), 1)   # no serial row per frame: one row a load (#293), behind torch_said and FULL serial
        self.assertIn("if (serial_verbose && !torch_said) { torch_said = 1; printf(", body)
        self.assertNotIn("look", body.lower().replace("flashlight_look", ""))   # no LOOK code in the release path
        self.assertIn("static sh4der_torch_vert_t torch_v[SH4DER_TORCH_VERTS];", body)

    def test_makefile_links_the_torch_for_the_campaign(self):
        mk = read("Makefile")
        self.assertIn("OBJS    += build/sh4der_core.o build/sh4der_blade.o build/sh4der_holo.o build/sh4der_bloom.o build/sh4der_torch.o", mk)
        mp = read("mk/mp.mk")
        self.assertNotIn("sh4der_torch", mp)   # the match ELF: no torch object, no reference

    def test_multiplayer_has_no_torch_reference(self):
        text = read("src/level.c")
        for name in ("sh4der_torch_headers(", "sh4der_torch_draw(", "sh4der_torch_carve_mesh(", "sh4der_torch_boost_mesh("):
            for m in re.finditer(re.escape(name), text):
                head = text[:m.start()]
                self.assertTrue(head.rfind("#if !DCE_MULTIPLAYER") > head.rfind("#endif"), name)


if __name__ == "__main__":
    unittest.main()
