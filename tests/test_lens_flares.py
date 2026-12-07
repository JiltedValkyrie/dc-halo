"""Lens flares of placed non-dynamic lights (her parity order 2026-10-30; OpenCE rasterizer_lights.c :532-644, :923-1190).

Text pins of src/level.c draw_lens_flares: campaign gameplay only (never a cutscene: x10 stays as it was), not with PARTICLES off, a fixed nearest-first cap, four vertices a flare.
The runtime maths and the .dyl section are tested in tests/test_dynlight.py (FlareTest)."""
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


def body(name):
    i = LEVEL.index(name)
    return LEVEL[i:LEVEL.index("\n}\n", i)]


class LensFlareDraw(unittest.TestCase):
    def test_gates(self):
        fn = body("static void draw_lens_flares(void) {")
        head = fn[:fn.index("uint16_t pick[")]
        for gate in ("!campaign_mode", "!walk_mode", "cinema_mode", "matfx_tier() <= 0", "!dyn_set.flare_count", "verts_left <= 24"):
            self.assertIn(gate, head)

    def test_cap_and_cost(self):
        self.assertIn("#define LENS_FLARE_FRAME_MAX 8", LEVEL)
        fn = body("static void draw_lens_flares(void) {")
        self.assertIn("pick_d[far] <= dd", fn)                      # nearest first: the farthest is replaced
        self.assertEqual(fn.count("emit_glow_quad("), 2)            # one four vertex quad a flare; the second is the alert lamp's white core (#253), only on a riding flare:
        self.assertIn("f->scale_fn == 2 && verts_left > 8) {", fn)  # such a flare takes 8 vertices, and the core is drawn only while more than 8 are left (inside the cap guard)
        self.assertNotIn("vlight_halo", fn)                         # not the 13 vertex halo
        self.assertIn("f->far_fade > 0.0f ? f->far_fade : LENS_FLARE_REACH", fn)   # the lens far fade is the reach

    def test_called_in_the_translucent_pass_after_the_vehicle_lights(self):
        i = LEVEL.index("FX_TIMED(2, draw_vehicle_lights())")
        self.assertLess(i, LEVEL.index("FX_TIMED(2, draw_lens_flares())"))
        self.assertLess(LEVEL.index("FX_TIMED(2, draw_lens_flares())"), LEVEL.index("FX_TIMED(2, draw_plasma_floor())"))   # before the plasma floor (the sentinel beams moved before the particle pool)

    def test_opence_law_is_used(self):
        fn = body("static void draw_lens_flares(void) {")
        for call in ("dynlight_flare_eval(", "dynlight_flare_brightness(", "dynlight_flare_cone("):
            self.assertIn(call, fn)
        self.assertIn("f->refl_flags & 2u", fn)                     # radius not scaled by distance


if __name__ == "__main__":
    unittest.main()


class X10UnchangedInCinema(unittest.TestCase):
    """Her order 2026-10-30: a10's baked scenes (x10) match b10 apart from the 512 revert and card_far. Each gameplay-only look is gated by cinema_mode."""

    def test_world_ladder_and_reflection_rungs(self):
        self.assertIn("ms = mat_zs && !cinema_mode && c->material < counts[0]", LEVEL)
        self.assertIn("cinema_mode ? ENV_Z_BIAS : BSP_REFLECT_Z_BIAS", LEVEL)
        self.assertIn("cinema_mode ? ENV_Z_BIAS : BSP_GLASS_Z_BIAS", LEVEL)

    def test_holo_glow_and_fill_budget(self):
        self.assertIn("draw_holo_screen = (draw_unlit && !cinema_mode && shader_is_holo(m, shader)) || viewer_holo;", LEVEL)   # cinema keeps b10 (the viewer is not a cutscene)
        self.assertIn("cinema_mode ? 3.0e38f : FX_FILL_SCREENS", LEVEL)

    def test_cinema_bsps_export_no_flare_rows(self):
        import sys
        sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "assets"))
        import export_dynamic_lights as edl
        self.assertEqual(edl.NO_FLARE_BSPS, {"x10hangar", "a10_space"})
