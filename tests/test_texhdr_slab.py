"""F-BITMAP-HDR-LAZY (#35, Parity's 11-07 asks): src/level.c's header slab, the real gpu_texture typedef and TEXHDR block compiled on the host. (1) rows copied to a
bigger array (the H2 arena / gallery realloc) read the same header bytes through GPU_TEXTURE_HDR: a row holds an index, the slab never moves; (2) an unassigned row reads
zero bytes, never NULL; (3) the gallery's entry change gives its cut rows' slots back, so 50 entry visits take no more slots than one; (4) a released row keeps its slot."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")

PROGRAM = r"""
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { uint32_t w[8]; } __attribute__((aligned(32))) pvr_poly_hdr_t;
typedef uint32_t pvr_ptr_t;   /* the SH4's 4 B pointer: level.c's _Static_assert pins gpu_texture at 64 B and the field offsets for it */
typedef struct { uint32_t w[8]; } pvr_poly_cxt_t;   /* only named by a prototype in the block */
typedef int pvr_list_t;
typedef struct { uint32_t tag; } pak_texture;
#define DCE_MULTIPLAYER 0
#include "tex_dedup.h"   /* gpu_texture carries a tex_share_t since upload once (5db13719) */
#include "dce_mem.h"   /* the cut block copies through dce_memcpy / dce_memset */
@BLOCK@
static void fill(texhdr_work_t *w, uint32_t seed) {
    uint32_t *p = (uint32_t *)&w->op;
    for (size_t i = 0; i < 6 * sizeof(pvr_poly_hdr_t) / 4; i++) p[i] = seed * 2654435761u + (uint32_t)i;
}
static int same(const gpu_texture *t, const texhdr_work_t *w) {
    return !memcmp(GPU_TEXTURE_HDR(t, op), &w->op, 32) && !memcmp(GPU_TEXTURE_HDR(t, tr), &w->tr, 32) && !memcmp(GPU_TEXTURE_HDR(t, add), &w->add, 32)
        && !memcmp(GPU_TEXTURE_HDR(t, add_full), &w->add_full, 32) && !memcmp(GPU_TEXTURE_HDR(t, detail_mul2), &w->detail_mul2, 32)
        && !memcmp(GPU_TEXTURE_HDR(t, detail_mul), &w->detail_mul, 32);
}
static int zero(const gpu_texture *t) {
    static const uint8_t z[32];
    const pvr_poly_hdr_t *h[6] = { GPU_TEXTURE_HDR(t, op), GPU_TEXTURE_HDR(t, tr), GPU_TEXTURE_HDR(t, add), GPU_TEXTURE_HDR(t, add_full), GPU_TEXTURE_HDR(t, detail_mul2), GPU_TEXTURE_HDR(t, detail_mul) };
    for (int i = 0; i < 6; i++) if (!h[i] || memcmp(h[i], z, 32)) return 0;
    return 1;
}
int main(void) {
    enum { N = 200, BASE = 40, TAIL = 70 };
    gpu_texture *rows = calloc(N, sizeof(*rows));
    static texhdr_work_t w[N];
    int bad = 0;
    for (int i = 0; i < N; i++) {
        if (!zero(&rows[i])) bad |= 1;
        if (i % 3 == 2) continue;   /* every third row never uploads */
        fill(&w[i], (uint32_t)i + 1u);
        if (!texhdr_store(&rows[i], &w[i])) bad |= 2;
    }
    gpu_texture *big = calloc(N * 2, sizeof(*big));   /* the realloc: rows move, slots do not */
    memcpy(big, rows, N * sizeof(*rows));
    memset(rows, 0x5A, N * sizeof(*rows)); free(rows); rows = big;
    for (int i = 0; i < N; i++) if (i % 3 == 2 ? !zero(&rows[i]) : !same(&rows[i], &w[i])) bad |= 4;
    texture_row_release(&rows[4]);   /* a trim: its slot stays, zeroed */
    const uint16_t kept = rows[4].hslot;
    if (!kept || !zero(&rows[4]) || !same(&rows[5], &w[5])) bad |= 8;
    fill(&w[4], 999u); texhdr_store(&rows[4], &w[4]);
    if (rows[4].hslot != kept || !same(&rows[4], &w[4])) bad |= 16;
    texhdr_reset();
    memset(rows, 0, N * 2 * sizeof(*rows));
    for (int i = 0; i < BASE; i++) { fill(&w[i], (uint32_t)i + 7u); texhdr_store(&rows[i], &w[i]); }
    uint32_t used_one = 0;
    for (int visit = 0; visit < 50; visit++) {   /* gallery_load_entry: cut the last entry's rows, then the next entry's maps */
        for (int i = BASE; i < BASE + TAIL; i++) texhdr_give_back(&rows[i]);
        memset(rows + BASE, 0, TAIL * sizeof(*rows));
        for (int i = BASE; i < BASE + TAIL - visit % 5; i++) { fill(&w[i], (uint32_t)(visit * 1000 + i)); if (!texhdr_store(&rows[i], &w[i])) bad |= 32; }
        for (int i = 0; i < BASE + TAIL - visit % 5; i++) if (!same(&rows[i], &w[i])) bad |= 64;
        if (!visit) used_one = texhdr_used;
    }
    if (texhdr_used != used_one) bad |= 128;
    printf("%d %u %u\n", bad, used_one, texhdr_used);
    texhdr_reset(); free(rows);
    return 0;
}
"""


@unittest.skipUnless(CC, "needs a host compiler")
class TexhdrSlab(unittest.TestCase):
    def test_slab(self):
        start = LEVEL.index("typedef struct {\n    pvr_poly_hdr_t detail_mul2;")
        block = LEVEL[start:LEVEL.index("/* TEXHDR-END */")]
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp) / "slab.c", Path(tmp) / "slab.exe"
            src.write_text(PROGRAM.replace("@BLOCK@", block), encoding="utf-8")
            subprocess.run([CC, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-I", str(ROOT / "src"), str(src), "-o", str(exe)], check=True)
            bad, used_one, used = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.split()
        self.assertEqual(int(bad), 0)
        self.assertEqual(int(used_one), 40 + 70)   # the map's rows and one entry's
        self.assertEqual(int(used), int(used_one))   # 50 visits: no new slot

    def test_gallery_gives_back_after_the_drain(self):
        body = LEVEL[LEVEL.index("render_drain();\n    unload_models();   /* the last entry's model"):]
        self.assertLess(body.index("texhdr_give_back(&textures[i]);"), body.index("entry_count = gallery_map_entries;"))
        self.assertEqual(LEVEL.count("texhdr_give_back(&"), 1)   # the gallery cut only: a level's own rows keep their slot


if __name__ == "__main__":
    unittest.main()
