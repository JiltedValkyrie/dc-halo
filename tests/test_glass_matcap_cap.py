"""#189 GLASS_MATCAP_CAP (Gouache SHIP 2026-11-14): the model glass matcap pass (env_mode 5) caps its vertex colour at 0.5 so an oblique pane's highlight is light grey,
not white over the 25 % veil. The sphere map pass (env_mode 4), every chrome pass and the screen panes (F78 / F82) are untouched; head on nothing changes."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8").replace("\r\n", "\n")
ENV = (ROOT / "src" / "env_reflect.h").read_text(encoding="utf-8").replace("\r\n", "\n")

# a10 glass records (convert_models, sphere tag 69 'cubemap dark gray'): perpendicular rgb + alpha, parallel rgb + alpha; the sphere's 0xB2 probe mean x MATCAP_GAIN 2
WARTHOG = ((1.0, 1.0, 1.0, 0.5), (1.0, 1.0, 1.0, 1.0))
PELICAN = ((0.24, 0.21, 0.35, 0.5), (1.0, 1.0, 1.0, 1.0))
MEAN2 = (0.808, 0.778, 0.946)
CAP = 0.5


def sat(x):
    return min(max(x, 0.0), 1.0)


def glass_colour(rec, cos_back):   # src/env_reflect.h glass_colour
    perp, para = rec
    f = max(cos_back, 0.0) ** 2
    a = sat(para[3] + (perp[3] - para[3]) * f)
    return [sat(para[k] + (perp[k] - para[k]) * f) * a for k in range(3)]


def vertex(rec, cos_back, capped):   # glass_vertices: rgb x glass_mean (keep 1), then the cap
    o = [c * m for c, m in zip(glass_colour(rec, cos_back), MEAN2)]
    return [min(v, CAP) for v in o] if capped else o


class GlassMatcapCap(unittest.TestCase):
    def body(self, signature):
        start = LEVEL.index(signature)
        depth, i = 0, LEVEL.index("{", start)
        while True:
            depth += {"{": 1, "}": -1}.get(LEVEL[i], 0)
            i += 1
            if depth == 0:
                return LEVEL[start:i]

    def test_the_cap_and_where_it_applies(self):
        self.assertIn("#define GLASS_MATCAP_CAP 0.5f", LEVEL)
        body = self.body("static __attribute__((noinline)) void glass_vertices(")
        self.assertIn("int sphere, int capped) {", body)
        self.assertIn("if (capped) { o[5] = shz_fminf(o[5], GLASS_MATCAP_CAP); o[6] = shz_fminf(o[6], GLASS_MATCAP_CAP); o[7] = shz_fminf(o[7], GLASS_MATCAP_CAP); }", body)
        self.assertLess(body.index("o[5] = rgb[0] * glass_mean[0] * keep;"), body.index("if (capped)"))   # after the colour, before the dark test and the pack
        self.assertLess(body.index("if (capped)"), body.index("if (!(o[5] + o[6] + o[7] > 0.004f))"))
        self.assertEqual(LEVEL.count("glass_vertices(m, src, vertex_count,"), 1)
        self.assertIn("glass_vertices(m, src, vertex_count, env_mode == 4, env_mode == 5 && !screen_feather);", LEVEL)   # matcap only, never a screen pane
        for other in ("static void matcap_vertices(", "static void env_vertices(", "static void ring_vertices("):   # chrome passes: no cap
            if other in LEVEL:
                self.assertNotIn("GLASS_MATCAP_CAP", self.body(other))

    def test_glass_colour_is_the_one_modelled(self):
        self.assertIn("float f = c * c;", ENV)
        self.assertIn("float a = shz_saturatef(shz_lerpf(g->para[3], g->perp[3], f));", ENV)
        self.assertIn("rgb[k] = shz_saturatef(shz_lerpf(g->para[k], g->perp[k], f)) * a;", ENV)

    def test_peak_at_most_the_cap(self):
        for rec in (WARTHOG, PELICAN):
            for c in [i / 20.0 for i in range(21)]:
                self.assertLessEqual(max(vertex(rec, c, True)), CAP)
        self.assertGreater(max(vertex(WARTHOG, 0.0, False)), 0.9)   # uncapped grazing: up to 0.95 (the blob)

    def test_head_on_unchanged(self):
        for rec in (WARTHOG, PELICAN):
            self.assertEqual(vertex(rec, 1.0, True), vertex(rec, 1.0, False))   # Warthog 0.40-0.47, Pelican 0.08-0.17: under the cap

    def test_sphere_pass_untouched(self):
        self.assertEqual(vertex(WARTHOG, 0.0, False), [c * m for c, m in zip(glass_colour(WARTHOG, 0.0), MEAN2)])


if __name__ == "__main__":
    unittest.main()
