"""Screen panes (src/level.c screen_feather_part, user boot 2026-10-21): the band split of a pane triangle and the seeded flicker, compiled and run on
the host, and their wiring in draw_regions / draw_part / load_model."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")


def function(name):
    return re.search(rf"^static [^\n(]*\b{name}\([^\n]*\)\s*\{{[^\n]*\n.*?^\}}", LEVEL, re.S | re.M).group()


def define(name):
    return re.search(rf"^#define {name} .*$", LEVEL, re.M).group()


FIXTURE = r'''
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#define XF_STRIDE 8
static float fx_time;
'''

MAIN = r'''
static int near(float a, float b) { return fabsf(a - b) < 1e-4f; }
int main(void) {
    /* a triangle across u = 0.5: both sides keep the crossing points, every attribute interpolated */
    sf_poly_t tri = { .n = 3 }, lo, hi;
    float s[3][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 0.0f, 1.0f } };
    for (int k = 0; k < 3; k++) {
        for (int a = 0; a < XF_STRIDE; a++) tri.v[k].a[a] = s[k][0] * 10.0f + a;   /* x = 10 u */
        tri.v[k].s[0] = s[k][0]; tri.v[k].s[1] = s[k][1];
    }
    sf_split(&tri, 0, 0.5f, &lo, &hi);
    assert(lo.n == 4 && hi.n == 3);
    for (int k = 0; k < lo.n; k++) assert(lo.v[k].s[0] <= 0.5f + 1e-6f && near(lo.v[k].a[0], lo.v[k].s[0] * 10.0f));
    for (int k = 0; k < hi.n; k++) assert(hi.v[k].s[0] >= 0.5f - 1e-6f && near(hi.v[k].a[5], hi.v[k].s[0] * 10.0f + 5.0f));
    sf_split(&tri, 1, -1.0f, &lo, &hi);   /* the line misses: all on one side */
    assert(lo.n == 0 && hi.n == 3);

    /* the flicker: around 1, never under 0.3, and two seeds do not move together */
    int differ = 0;
    for (int i = 0; i < 600; i++) {
        fx_time = i * 0.05f;
        float a = screen_flicker(1), b = screen_flicker(2);
        assert(a >= 0.3f && a < 1.45f && b >= 0.3f && b < 1.45f);
        differ += fabsf(a - b) > 0.05f;
    }
    assert(differ > 100);
    return 0;
}
'''


class ScreenFeatherTests(unittest.TestCase):
    def test_split_and_flicker_c(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        types = re.search(r"^typedef struct \{ float a\[XF_STRIDE\], s\[2\]; \} sf_vert_t;.*?\n^typedef struct \{ sf_vert_t v\[10\]; int n; \} sf_poly_t;", LEVEL, re.S | re.M).group()
        source = FIXTURE + types + "\n" + function("sf_split") + "\n" + function("screen_flicker") + "\n" + MAIN
        with tempfile.TemporaryDirectory() as folder:
            c, exe = Path(folder) / "screen.c", Path(folder) / "screen.exe"
            c.write_text(source)
            subprocess.run([cc, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(c), "-o", str(exe), "-lm"], check=True)
            subprocess.run([str(exe)], check=True)

    def test_wiring(self):
        self.assertIn("0.085f", define("SCREEN_FEATHER_BAND"))   # 7-10% of the pane (the user's ask)
        self.assertIn("0.1f", define("SCREEN_FEATHER_FLOOR"))    # 10% inside: every screen pane but one
        self.assertEqual("#define SCREEN_GLASS_INSIDE 0.6f", define("SCREEN_GLASS_INSIDE"))   # #255 F-BRIDGE-GLASS (her order 2026-11-10; Gouache's pick, Lead's ruling): 60% inside, the a10 bridge main screen only
        self.assertIn('#define SCREEN_GLASS_OPEN_SHADER "levels\\\\a10\\\\shaders\\\\monitor huge"', LEVEL)   # scoped by the shader's tag name (Senior's review): not fb_monitor, not any other pane
        self.assertIn("return name && !strcmp(name, SCREEN_GLASS_OPEN_SHADER);", function("shader_screen_open"))
        self.assertIn("screen_inside = (m->screen_open >> shader & 1u) ? SCREEN_GLASS_INSIDE : SCREEN_FEATHER_FLOOR;", LEVEL)
        self.assertEqual(LEVEL.count("SCREEN_GLASS_INSIDE :"), 1)   # one place picks it
        inside = re.findall(r"shz_lerpf\(\s*(\w+),\s*1\.0f,\s*1\.0f - shz_saturatef\(e\)\)", function("screen_feather_part"))
        self.assertEqual(inside, ["screen_inside"])   # the only inside level of the pane (tint, diffuse and reflection all read it)
        load = function("load_model")
        self.assertIn("if (i < 32 && shader_screen_name(m, i)) m->screen_glass |= 1u << i;", load)
        regions = function("draw_regions")
        self.assertIn("if (screen) screen_flick = screen_flicker(draw_seed);", regions)
        self.assertIn("screen_feather = screen ? 2 : 0;", regions)   # the tint pass: multiply toward white inside
        self.assertIn("kind == 2 || screen ?", regions)                # the diffuse pass is additive on a pane
        part = LEVEL[LEVEL.index("void draw_part(const model_t *m, const uint8_t *part, int use_nrm, int cull, const pvr_poly_hdr_t *receiver_header) {"):]
        self.assertIn("screen_feather_part(src, idx, index_count, vertex_count, us, vs_, cull);", part[:part.index("\n}\n")])
        self.assertIn("draw_seed = placement_order[k].i;", function("draw_models"))


if __name__ == "__main__":
    unittest.main()
