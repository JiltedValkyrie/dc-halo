"""F-WATER-ALPHA-POP: a clipped water or surf triangle keeps its vertex alpha; every other chunk clips its 8 floats as before."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")


def fn(name):
    return re.search(r"^static [^\n]*\b" + name + r"\([^\n]*\) \{.*?^\}", LEVEL, re.S | re.M).group(0)


HARNESS = r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stddef.h>
#include "sh4der_guard.h"   /* the real SH4ZAM and the zero-area test of clip_emit's fan (the RT audit, 2026-11-18); the stubs of shz_* this harness had are the library now */
#define XF_STRIDE 8
#define XF_CLIP_STRIDE 9
#define GUARD 2.0f
static float near_z = 0.0625f, frustum_x = 1.0f, frustum_y = 0.75f;
static unsigned prof_clip_emit;
static uint32_t xf_argb[3];
static int clip_floats = XF_STRIDE;
static float seen[64][XF_CLIP_STRIDE]; static int seen_n; static int seen_floats;
static void emit(const float *a, const float *b, const float *c) {
    const float *v[3] = { a, b, c };
    seen_floats = clip_floats;
    for (int i = 0; i < 3; i++) memcpy(seen[seen_n++], v[i], (size_t)clip_floats * sizeof(float));
}
CLIP_SIDE
CLIP_EMIT
CLIP_ALPHA
int main(void) {
    /* behind the near plane: a at z -1 alpha 100, b and c at z 3 alpha 200: every new corner is on a..b or a..c; b and c off the x axis: three points on a line are a zero-area fan the guard (clip_emit) drops */
    float a[8] = { 0, 0, -1, 0, 0, 1, 1, 1 }, b[8] = { -0.1f, 0.3f, 3, 0, 0, 1, 1, 1 }, c[8] = { 0.1f, 0.3f, 3, 0, 0, 1, 1, 1 };
    xf_argb[0] = 100u << 24; xf_argb[1] = 200u << 24; xf_argb[2] = 200u << 24;
    clip_emit_alpha(a, b, c, 0, 1, 2);
    if (!seen_n || seen_floats != XF_CLIP_STRIDE || clip_floats != XF_STRIDE) return 1;
    const float t = (near_z + 1.0f) / 4.0f, want = 100.0f + 100.0f * t;
    for (int i = 0; i < seen_n; i++) {
        const float expect = seen[i][2] == near_z ? want : 200.0f;
        if (fabsf(seen[i][8] - expect) > 0.01f) { printf("alpha %f, want %f\n", seen[i][8], expect); return 2; }
    }
    /* past the guard band: the side planes carry the alpha too */
    float d[8] = { 0, 0, 1, 0, 0, 1, 1, 1 }, e[8] = { 40, 0, 1, 0, 0, 1, 1, 1 }, f[8] = { 0, 1, 1, 0, 0, 1, 1, 1 };
    seen_n = 0;
    clip_emit_alpha(d, e, f, 0, 1, 2);
    for (int i = 0; i < seen_n; i++) if (seen[i][8] < 100.0f || seen[i][8] > 200.0f) return 3;
    /* every other chunk: 8 floats */
    seen_n = 0;
    clip_emit(a, b, c);
    if (!seen_n || seen_floats != XF_STRIDE) return 4;
    puts("ok");
    return 0;
}
"""


class WaterClipAlpha(unittest.TestCase):
    def test_clipped_triangle_keeps_vertex_alpha(self):
        cc = shutil.which(os.environ.get("CC", "gcc")) or "C:/msys64/mingw64/bin/gcc.exe"
        if not Path(cc).exists():
            self.skipTest("no gcc")
        source = HARNESS.replace("CLIP_SIDE", fn("clip_side")).replace("CLIP_EMIT", fn("clip_emit")).replace("CLIP_ALPHA", fn("clip_emit_alpha"))
        env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", ""))
        with tempfile.TemporaryDirectory() as d:
            c, exe = Path(d) / "t.c", Path(d) / "t.exe"
            c.write_text(source, encoding="utf-8")
            subprocess.run([cc, "-std=c11", "-w", "-I", str(ROOT / "third_party/sh4der-core/include"), "-I", str(ROOT / "third_party/sh4dow-dc/include"), "-I", str(ROOT / "third_party/sh4zam/include"), str(c), "-o", str(exe), "-lm"], check=True, env=env)
            result = subprocess.run([str(exe)], capture_output=True, text=True, env=env)
            self.assertEqual(result.returncode, 0, result.stdout)

    def test_wiring(self):
        self.assertIn("xf_clip_alpha = !(kind == 4 || glass_tint_on) && (wrow || srow);", LEVEL)
        self.assertIn("out->argb = clip_floats == XF_CLIP_STRIDE ? pack_rgb((uint32_t)(v[i][8] + 0.5f) << 24", LEVEL)
        self.assertEqual(LEVEL.count("if (xf_clip_alpha && !detail_mode)"), 2)   # the strip path and the list path


if __name__ == "__main__":
    unittest.main()
