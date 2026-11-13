"""#308 the glow source's 3 x 3 tent (pvr_fx.c smooth_grid): host test. The function is cut out of the source by its markers, compiled with the host compiler, and checked against a per-channel
reference tent on RGB565 (floor averages, the same as the SWAR): a flat grid stays flat, a single lit cell spreads 1 2 1 / 2 4 2 / 1 2 1 over 16 within the rounding of two floor steps, no channel
bleeds into another, and the edge cells replicate themselves."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

DRIVER = r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uint32_t __attribute__((may_alias)) shz_alias_uint32_t;   /* SH4ZAM's shz_cdefs.h type, for the host */
#define SH4DER_GLOW_GRID_X 80
#define SH4DER_GLOW_GRID_Y 60
#include "smooth_block.h"
static uint16_t g[80 * 60];
static int chan(uint16_t c, int k) { return k == 0 ? (c >> 11) & 31 : k == 1 ? (c >> 5) & 63 : c & 31; }
int main(void) {
    /* flat grid */
    for (int i = 0; i < 80 * 60; i++) g[i] = 0x8410;
    smooth_grid(g);
    for (int i = 0; i < 80 * 60; i++) if (g[i] != 0x8410) { printf("FLAT %d %04x\n", i, g[i]); return 1; }
    /* one lit cell, each channel alone: the spread against the reference */
    for (int k = 0; k < 3; k++) {
        const int mx = k == 1 ? 63 : 31, sh = k == 0 ? 11 : k == 1 ? 5 : 0;
        memset(g, 0, sizeof(g));
        g[30 * 80 + 40] = (uint16_t)(mx << sh);
        smooth_grid(g);
        static const int w[3][3] = { { 1, 2, 1 }, { 2, 4, 2 }, { 1, 2, 1 } };
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++) {
                const uint16_t c = g[(30 + dy) * 80 + 40 + dx];
                const int want = mx * w[dy + 1][dx + 1] / 16, got = chan(c, k);
                if (got < want - 3 || got > want + 1) { printf("SPREAD k%d dx%d dy%d got %d want %d\n", k, dx, dy, got, want); return 1; }
                for (int o = 0; o < 3; o++) if (o != k && chan(c, o)) { printf("BLEED k%d into %d\n", k, o); return 1; }
            }
        for (int i = 0; i < 80 * 60; i++) {
            const int y = i / 80, x = i % 80;
            if ((y < 29 || y > 31 || x < 39 || x > 41) && g[i]) { printf("FAR %d\n", i); return 1; }
        }
    }
    /* the corner replicates itself: a lit corner cell keeps 9/16 + of its value (2 floor steps) */
    memset(g, 0, sizeof(g));
    g[0] = 0xffff;
    smooth_grid(g);
    if (chan(g[0], 1) < 63 * 9 / 16 - 3) { printf("CORNER %d\n", chan(g[0], 1)); return 1; }
    printf("OK\n");
    return 0;
}
"""


class SmoothGrid(unittest.TestCase):
    def test_tent_on_rgb565(self):
        src = (ROOT / "src/pvr_fx.c").read_text(encoding="utf8")
        a = src.index("#ifndef SH4DER_FX_SMOOTH")
        b = src.index("void sh4der_fx_set_box(")
        block = src[a:b]
        self.assertIn("void smooth_grid(uint16_t *g) {", block)
        tmp = Path(tempfile.mkdtemp(prefix="smooth308_"))
        try:
            (tmp / "smooth_block.h").write_text(block, encoding="utf8")
            (tmp / "drv.c").write_text(DRIVER, encoding="utf8")
            cc = shutil.which("gcc") or "gcc"
            subprocess.run([cc, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", str(tmp / "drv.c"), "-o", str(tmp / "drv.exe")], check=True, capture_output=True)
            out = subprocess.run([str(tmp / "drv.exe")], capture_output=True, text=True, check=True).stdout
            self.assertEqual(out.strip(), "OK", out)
        finally:
            shutil.rmtree(tmp, ignore_errors=True)

    def test_it_runs_after_the_unfeed_and_before_the_upload(self):
        src = (ROOT / "src/pvr_fx.c").read_text(encoding="utf8")
        i = src.index("smooth_grid(grid);")
        self.assertLess(src.index("sh4der_glow_unfeed(grid"), i)
        self.assertLess(src.index("sh4der_frame_degain(grid"), i)
        self.assertLess(i, src.index("sh4der_glow_upload(&s->bloom, grid);"))
        self.assertIn("#define SH4DER_FX_SMOOTH 1", src)


if __name__ == "__main__":
    unittest.main()
