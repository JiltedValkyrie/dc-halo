"""F-SHADOW-ROUTE-B B0 (Parity, 2026-11-30): the ocean grid block across a campaign BSP swap. unload_assets frees og_buf; level_pvr_start (the only reset of og_state) does not run on a swap, so
og_prepare must take the block again (or stop the ocean), never leave og_state 1 over a NULL grid. Host run: the REAL og_buf_get / og_buf_free text and the REAL guard line of og_prepare are cut out of
src/level.c and compiled around a fake allocator: load, draw, swap, draw (the block back), and the same with an allocator that refuses (no ocean, no write through NULL)."""
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")


def cut(start, end):
    i = LEVEL.index(start)
    return LEVEL[i:LEVEL.index(end, i) + len(end)]


HARNESS = r"""
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "@@ROOT@@/src/ocean_water.h"
static int refuse;
static void *fake_memalign(size_t a, size_t n) { (void)a; return refuse ? NULL : malloc(n); }
#define memalign fake_memalign
@@DECLS@@
@@FUNCS@@
/* og_prepare's first lines, the real text, the rest of it stubbed (the env bake): */
static int og_prepare(void) {
    @@GUARD@@
    if (og_state) return og_state == 1;
    og_state = 1;
    return 1;
}
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %d: %s\n", __LINE__, #c); fails++; } } while (0)
int main(void) {
    CHECK(og_buf_get() == 1);                 /* load_assets: the block at the load */
    CHECK(og_prepare() == 1 && og_grid && og_screen);   /* first draw */
    og_grid[0].x = 1.0f; og_screen[0].ok = 1;
    og_buf_free();                            /* the swap: unload_assets, og_state stays 1 */
    CHECK(og_state == 1 && og_grid == NULL);
    CHECK(og_buf_get() == 1);                 /* the next BSP's load takes it again */
    CHECK(og_prepare() == 1 && og_grid && og_screen);
    og_buf_free();                            /* a swap whose load could not take it: the guard takes it, or stops the ocean */
    CHECK(og_prepare() == 1 && og_grid && og_screen);
    og_buf_free(); refuse = 1;
    CHECK(og_prepare() == 0 && og_state == 2 && og_grid == NULL);   /* memalign refuses: no ocean, never a write through NULL */
    CHECK(og_prepare() == 0);
    CHECK(((OG_BUF_BYTES + 31u) & ~31u) == 48864u);   /* the block: 48,840 B of data, 32 B rounded */
    printf("og_buf_swap: %d failures\n", fails);
    return fails ? 1 : 0;
}
"""


class Swap(unittest.TestCase):
    def test_the_block_survives_a_bsp_swap(self):
        funcs = cut("static int og_buf_get(void) {", "static void og_buf_free(void) { free(og_buf); og_buf = NULL; og_grid = NULL; og_screen = NULL; }")
        m = re.search(r"static int og_prepare\(void\) \{\n(    if \(og_state == 1 && !og_grid[^\n]*)\n", LEVEL)
        self.assertIsNotNone(m, "the swap guard line of og_prepare is gone")
        guard = re.sub(r"/\*.*", "", m.group(1)).strip()
        decls = "static int og_state;\n" + cut("typedef struct { float x, y, z; uint8_t ok; } og_scr_t;", "static og_scr_t *og_screen;")   # the real typedef, sizes and statics
        with tempfile.TemporaryDirectory() as d:
            src = Path(d) / "t.c"
            src.write_text(HARNESS.replace("@@ROOT@@", ROOT.as_posix()).replace("@@DECLS@@", decls).replace("@@FUNCS@@", funcs).replace("@@GUARD@@", guard), encoding="utf-8")
            exe = Path(d) / "t.exe"
            c = subprocess.run(["gcc", "-std=gnu11", "-O1", "-Wall", "-Werror", str(src), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(c.returncode, 0, c.stderr)
            r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
            self.assertEqual(r.returncode, 0, r.stdout)

    def test_the_four_ocean_maps_take_the_block_at_the_load(self):
        self.assertIn("if (og_map_kind()) og_buf_get();", LEVEL)
        load = LEVEL.index("static int load_assets(const char *name) {")
        self.assertLess(load, LEVEL.index("if (og_map_kind()) og_buf_get();"))
        self.assertLess(LEVEL.index("if (og_map_kind()) og_buf_get();"), LEVEL.index("fopen(path, \"rb\");", load))   # before the BSP block


if __name__ == "__main__":
    unittest.main()
