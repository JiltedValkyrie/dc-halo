"""Verify film_grain uploads via CPU vram_copy (no PVR-DMA) and level.c guards vram_job_pump."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

STUBS = {
    "kos.h": """#pragma once
#include <stddef.h>
#include <stdint.h>
typedef void *pvr_ptr_t;
pvr_ptr_t pvr_mem_malloc(size_t size);
void pvr_mem_free(pvr_ptr_t p);
size_t pvr_mem_available(void);
int pvr_wait_render_done(void);
""",
    "pvr_fx.h": """#pragma once
#include <stdint.h>
#define PVR_FX_SUBSET 1
int sh4der_fx_vram_fits(unsigned kb);
uint32_t sh4der_fx_wake_count(void);
""",
    "sh4der_pvrx.h": """#pragma once
int sh4der_pvrx_wait_idle(void);
""",
    "sh4der_lens.h": """#pragma once
#include <stdint.h>
#define SH4DER_LENS_GRAIN_TILE 64u
#define SH4DER_LENS_GRAIN_SEED 0x9a1du
#define SH4DER_LENS_GRAIN_MONO 0u
#define SH4DER_LENS_MOVE_JUMP 0u
typedef struct {
    void *tex;
    unsigned tile;
    unsigned px;
    unsigned move;
    unsigned step;
    float mean[3];
} sh4der_lens_grain_t;
unsigned sh4der_lens_grain_fill(uint16_t *px, unsigned tile, uint32_t seed,
                                unsigned kind, uint32_t sum[3]);
float sh4der_lens_grain_mean(uint32_t sum, unsigned texels);
int sh4der_lens_grain_use(sh4der_lens_grain_t *g, void *tex, unsigned tile,
                          unsigned px, const float mean[3]);
void sh4der_lens_grain_move(sh4der_lens_grain_t *g, unsigned move, unsigned step);
void sh4der_lens_grain_free(sh4der_lens_grain_t *g);
void sh4der_lens_grain_forget(sh4der_lens_grain_t *g);
unsigned sh4der_lens_grain_draw(const sh4der_lens_grain_t *g, uint32_t frame,
                                float x0, float y0, float x1, float y1,
                                float z, float amp, int neutral);
""",
    "vram_copy.h": """#pragma once
#include <stdint.h>
#include "kos.h"
enum { VRAM_COPY_DONE = 0, VRAM_COPY_BUSY = 1, VRAM_COPY_FAILED = 2 };
int vram_copy(pvr_ptr_t vram, const void *src, uint32_t bytes);
""",
    "dce_mem.h": "#pragma once\n",
    "malloc.h": """#pragma once
#include <stdlib.h>
static inline void *memalign(size_t a, size_t s) {
    (void)a;
    return malloc(s);
}
""",
}

MAIN = r"""
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "kos.h"
#include "vram_copy.h"
#include "sh4der_pvrx.h"
#include "sh4der_lens.h"
#include "film_grain.h"

static int mallocs, frees, wait_done_calls, wait_idle_calls;
static int vram_copies, vram_copy_ret, use_calls, free_calls, forget_calls, draw_calls;
static uint32_t last_copy_bytes;
static char fake_vram[64u * 64u * 2u];
static void *last_freed;

pvr_ptr_t pvr_mem_malloc(size_t size) {
    (void)size;
    mallocs++;
    return fake_vram;
}
void pvr_mem_free(pvr_ptr_t p) {
    frees++;
    last_freed = p;
}
size_t pvr_mem_available(void) { return 1024u * 1024u; }
int pvr_wait_render_done(void) { wait_done_calls++; return 0; }
int sh4der_fx_vram_fits(unsigned kb) { (void)kb; return 1; }
uint32_t sh4der_fx_wake_count(void) { return 1u; }
int sh4der_pvrx_wait_idle(void) { wait_idle_calls++; return 0; }
int vram_copy(pvr_ptr_t vram, const void *src, uint32_t bytes) {
    (void)vram;
    (void)src;
    vram_copies++;
    last_copy_bytes = bytes;
    return vram_copy_ret;
}
unsigned sh4der_lens_grain_fill(uint16_t *px, unsigned tile, uint32_t seed,
                                unsigned kind, uint32_t sum[3]) {
    (void)seed;
    (void)kind;
    unsigned n = tile * tile;
    for (unsigned i = 0; i < n; i++)
        px[i] = 0xf888u;
    sum[0] = sum[1] = sum[2] = 8u * n;
    return n;
}
float sh4der_lens_grain_mean(uint32_t sum, unsigned texels) {
    return (float)sum / (15.0f * (float)texels);
}
int sh4der_lens_grain_use(sh4der_lens_grain_t *g, void *tex, unsigned tile,
                          unsigned px, const float mean[3]) {
    use_calls++;
    g->tex = tex;
    g->tile = tile;
    g->px = px;
    g->mean[0] = mean[0];
    g->mean[1] = mean[1];
    g->mean[2] = mean[2];
    return 1;
}
void sh4der_lens_grain_move(sh4der_lens_grain_t *g, unsigned move, unsigned step) {
    g->move = move;
    g->step = step;
}
void sh4der_lens_grain_free(sh4der_lens_grain_t *g) {
    (void)g;
    free_calls++;
}
void sh4der_lens_grain_forget(sh4der_lens_grain_t *g) {
    (void)g;
    forget_calls++;
}
unsigned sh4der_lens_grain_draw(const sh4der_lens_grain_t *g, uint32_t frame,
                                float x0, float y0, float x1, float y1,
                                float z, float amp, int neutral) {
    (void)g;
    (void)frame;
    (void)x0;
    (void)y0;
    (void)x1;
    (void)y1;
    (void)z;
    (void)amp;
    (void)neutral;
    draw_calls++;
    return 2u;
}

int main(void) {
    film_grain_set(1);

    /* Busy copy retries on the next frame instead of latching refusal. */
    vram_copy_ret = VRAM_COPY_BUSY;
    film_grain_prepare();
    if (frees != 1 || use_calls != 0 || wait_done_calls != 1)
        return 1;

    /* Next frame succeeds with CPU vram_copy of 8192 bytes + grain_use. */
    vram_copy_ret = VRAM_COPY_DONE;
    film_grain_prepare();
    if (vram_copies != 2 || last_copy_bytes != 8192u || use_calls != 1)
        return 2;
    film_grain_draw(1u, 640.0f, 480.0f);
    if (draw_calls != 1)
        return 3;

    /* Turning off waits idle and frees our VRAM block. */
    film_grain_set(0);
    if (free_calls != 1 || wait_idle_calls != 1 || frees != 2 || last_freed != fake_vram)
        return 4;

    /* Forget clears state without freeing VRAM. */
    film_grain_set(1);
    film_grain_prepare();
    int frees_before = frees;
    film_grain_forget();
    if (forget_calls != 1 || frees != frees_before)
        return 5;

    puts("ok");
    return 0;
}
"""


class FilmGrainNoDmaTest(unittest.TestCase):
    def test_film_grain_uses_cpu_vram_copy(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            stub = Path(tmp) / "stub"
            for name, text in STUBS.items():
                path = stub / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(text, encoding="utf-8")
            main, exe = Path(tmp) / "main.c", Path(tmp) / "grain.exe"
            main.write_text(MAIN, encoding="utf-8")
            shutil.copy2(ROOT / "src" / "film_grain.h", stub / "film_grain.h")
            shutil.copy2(ROOT / "src" / "film_grain.c", Path(tmp) / "film_grain.c")
            built = subprocess.run(
                [cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror",
                 "-I", str(stub),
                 str(main), str(Path(tmp) / "film_grain.c"), "-o", str(exe)],
                capture_output=True, text=True,
            )
            self.assertEqual(built.returncode, 0, built.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, "failed check %d" % run.returncode)
            self.assertEqual(run.stdout.strip().splitlines()[-1], "ok")

    def test_source_pins_no_pvr_dma_and_level_pump_guard(self):
        grain = (ROOT / "src" / "film_grain.c").read_text(encoding="utf-8")
        self.assertIn("vram_copy(", grain)
        self.assertIn("sh4der_lens_grain_use(", grain)
        for banned in ("sh4der_lens_grain_make", "sh4der_pvrx_txr_upload",
                       "sh4der_pvrx_vram_upload"):
            self.assertNotIn(banned, grain)

        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        self.assertIn("PROFILE_JOB(FP_WAIT, pvr_ready = pvr_wait_ready());", level)
        self.assertIn("if (pvr_ready < 0) {", level)
        self.assertIn("if (vram_pending() > 0u) {", level)
        self.assertIn("PROFILE_JOB(FP_WAIT, rnd_ok = pvr_wait_render_done());", level)


if __name__ == "__main__":
    unittest.main()
