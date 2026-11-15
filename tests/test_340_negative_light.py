"""#340 (her 'rainbow lighting' on the first person gun, in play and paused): pack_rgb (src/bsp_xform.h) clamps a vertex colour at 1 only, so a lit colour below 0 wraps
into the bytes above it. The gun's lamp fill (level.c lamp_fill_object) could subtract: a live light's value is brightness x (1 - d^2 / r^2) and the reach test adds the
gun's radius, so just outside the light the value is negative. The fix: that fill skips such a light, and build_ctx floors the lighting it hands the lit loops at 0."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")


def body(text, head):
    start = text.index(head)
    depth = 0
    for i in range(text.index("{", start), len(text)):
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        if not depth:
            return text[start:i + 1]
    raise AssertionError(head)


class NegativeLight(unittest.TestCase):
    def test_the_reach_formula_goes_negative_outside_the_radius(self):   # dynlight.c dynlight_reach_for's two lines, in numbers: why the guard is needed
        reach = (ROOT / "src/dynlight.c").read_text(encoding="utf-8")
        fn = body(reach, "int dynlight_reach_for(")
        self.assertIn("if (!(distance < radius + l->radius)) continue;", fn)
        self.assertIn("const float value = l->brightness * (1.0f - distance * distance * l->inv_r2);", fn)
        gun, light, d = 0.25, 2.0, 2.2   # the gun's radius, a 2 wu light, the eye 0.2 wu outside it
        self.assertLess(d, gun + light)                       # reached
        self.assertLess(1.0 - d * d / (light * light), 0.0)   # and negative

    def test_the_gun_fill_skips_a_light_that_would_subtract(self):
        fill = body(LEVEL, "static void lamp_fill_object(const float c[3], float r, objlight_lighting_t *L) {")
        guard = "if (intensity[s] <= 0.0f) { neglit_fill(fl, c, lamp_fill_k * shz_divf(intensity[s], fl->brightness), L); continue; }"
        self.assertIn(guard, fill)
        self.assertLess(fill.index(guard), fill.index("const float w = lamp_fill_k * shz_divf(intensity[s], fl->brightness);"))

    def test_build_ctx_floors_the_lighting_at_zero(self):
        ctx = body(LEVEL, "static void build_ctx(const model_t *m")
        for need in ("draw_ctx.amb[i] = shz_fmaxf(L->ambient[i] * k * ax, 0.0f);", "draw_ctx.c0[i] = shz_fmaxf(L->light0_color[i] * k * l0x[i], 0.0f);",
                     "draw_ctx.c1[i] = shz_fmaxf(L->light1_color[i] * k * l1x, 0.0f);", "neglit_note(m, L);"):
            self.assertIn(need, ctx)

    def test_the_other_fills_were_guarded_already(self):
        self.assertIn("const float w = lamp_fill_k * shz_saturatef(1.0f - shz_vec3_dot(to, to) * d->inv_r2);", body(LEVEL, "static void dyn_object_prepare("))
        self.assertGreaterEqual(LEVEL.count("if (a <= 0.0f) continue;"), 3)   # the lamp, muzzle and sword folds

    def test_the_rows_are_verbose_only_and_capped(self):
        self.assertIn("#define NEGLIT_MAX 8", LEVEL)
        self.assertIn("#define neglit_note(m, L) ((void)0)", LEVEL)                     # a release image: nothing
        self.assertIn("#define neglit_fill(fl, c, weight, L) ((void)0)", LEVEL)
        note = body(LEVEL, "static void neglit_note(const model_t *m, const objlight_lighting_t *L) {")
        self.assertIn("if (!serial_verbose || neglit_n >= NEGLIT_MAX) return;", note)
        self.assertIn("if (neglit_seen[k] == m) return;", note)                         # once a model a load
        self.assertIn("if (!serial_verbose || neglit_fill_said) return;", body(LEVEL, "static void neglit_fill("))
        self.assertIn("neglit_n = 0; neglit_fill_said = 0; }", LEVEL)                    # a new load starts the rows again (wdiag_reset)
        self.assertEqual(len(re.findall(r'printf\("NEGLIT ', LEVEL)), 2)


if __name__ == "__main__":
    unittest.main()
