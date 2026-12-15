"""src/vram_copy.c on the host, against stand-ins for the SH4DER-PVR DMA queue: no video
memory block is given back while a copy that uses it has not ended, and the waiting copy
returns only once its copy has ended."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

STUBS = {
    "kos/thread.h": """#pragma once
void thd_sleep(int ms);
""",
    "arch/timer.h": """#pragma once
#include <stdint.h>
uint64_t timer_us_gettime64(void);
""",
    "malloc.h": """#pragma once
#include <stddef.h>
size_t malloc_usable_size(void *p);
""",
    "dc/pvr.h": """#pragma once
typedef void *pvr_ptr_t;
""",
    "sh4der_pvrx.h": """#pragma once
#include <stdint.h>
#define SH4DER_PVRX_AREA_64 0u
typedef struct { uint32_t open; } sh4der_pvrx_guard_t;
int sh4der_pvrx_dma_ok(const void *src, uint32_t bytes);
int sh4der_pvrx_vram_download_busy(void);
sh4der_pvrx_guard_t *sh4der_pvrx_guard(void);
""",
    "sh4der_dmaq.h": """#pragma once
#include <stdint.h>
#define SH4DER_DMAQ_UP 0
#define SH4DER_DMAQ_DOWN 1
#define SH4DER_DMAQ_FULL (-1)
#define SH4DER_DMAQ_OFF (-3)
#define SH4DER_DMAQ_MISUSE (-4)
typedef struct {
    int dir;
    uint32_t vram;
    void *ram;
    uint32_t bytes;
    uint32_t area;
    volatile int32_t *done;
} sh4der_dmaq_job_t;
typedef struct {
    uint32_t pushed;
    uint32_t finished;
    uint32_t pauses;
    uint32_t halted;
} sh4der_dmaq_t;
const sh4der_dmaq_t *sh4der_dmaq_state(void);
int sh4der_dmaq_push(const sh4der_dmaq_job_t *job);
int sh4der_dmaq_wait(uint32_t timeout_us);
unsigned sh4der_dmaq_pending(void);
int sh4der_dmaq_init(void);
int sh4der_dmaq_shutdown(void);
""",
}

MAIN = r"""
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "vram_copy.h"
#include "sh4der_dmaq.h"

static volatile int32_t *last_done;
static int busy, halted, paused, sleeps, frees;
static sh4der_dmaq_t state;
const sh4der_dmaq_t *sh4der_dmaq_state(void) { return &state; }
static pvr_ptr_t freed;
static sh4der_pvrx_guard_t guard;

/* a halted copy's channel goes idle after 4,000 reads of 1 ms, once; a later halted copy
   never does */
void thd_sleep(int ms) {
    (void)ms;
    sleeps++;
    if (sleeps == 4000)
        busy = 0;
}
uint64_t timer_us_gettime64(void) { return (uint64_t)sleeps * 1000u; }
int sh4der_pvrx_dma_ok(const void *src, uint32_t bytes) { (void)src; return bytes != 0; }
int sh4der_pvrx_vram_download_busy(void) { return busy; }
sh4der_pvrx_guard_t *sh4der_pvrx_guard(void) { return &guard; }
/* the real queue's ring: 16 copies at once, a copy leaves it when its done flag is set */
#define QUEUE_SLOTS 16
static volatile int32_t *pushed_done[64];
static int pushes;
/* records are reused, so a flag pushed twice counts once */
static int queued(void) {
    int n = 0;
    for (int i = 0; i < pushes; i++) {
        int seen = 0;
        for (int k = i + 1; k < pushes; k++)
            seen |= pushed_done[k] == pushed_done[i];
        n += !seen && *pushed_done[i] == 0;
    }
    return n;
}
int sh4der_dmaq_push(const sh4der_dmaq_job_t *job) {
    if (queued() >= QUEUE_SLOTS)
        return SH4DER_DMAQ_FULL;
    last_done = job->done;
    pushed_done[pushes++] = job->done;
    return 0;
}
unsigned sh4der_dmaq_pending(void) { return 1; }
int sh4der_dmaq_init(void) { return 1; }
int sh4der_dmaq_shutdown(void) { return 1; }
/* a healthy queue copies at once; a halted one fails the job while the DMA still runs */
int sh4der_dmaq_wait(uint32_t timeout_us) {
    (void)timeout_us;
    if (guard.open || paused)
        return -4;
    if (halted) {
        if (*last_done == 0) {
            *last_done = -1;
            busy = 1;
        }
        return SH4DER_DMAQ_OFF;
    }
    *last_done = 1;
    return 0;
}
void __real_pvr_mem_free(pvr_ptr_t p) { frees++; freed = p; }
size_t malloc_usable_size(void *p) { (void)p; return 64; }
void alloc_vram_free_row(void *p, void *caller) { (void)p; (void)caller; }
void __wrap_pvr_mem_free(pvr_ptr_t p);

static char block_a[32], block_b[32], block_c[32];
static char src[64];

int main(void) {
    /* a copy that ends: its block goes back at once */
    if (vram_copy(block_a, src, 32) != VRAM_COPY_DONE) return 1;
    __wrap_pvr_mem_free(block_a);
    if (frees != 1 || freed != block_a) return 2;

    /* a halted copy: the waiting copy returns only once the channel is idle, then its block
       goes back at once */
    halted = 1;
    if (vram_copy(block_b, src, 32) != VRAM_COPY_FAILED) return 3;
    if (sleeps != 4000 || busy) return 4;
    __wrap_pvr_mem_free(block_b);
    if (frees != 2 || freed != block_b) return 5;

    /* inside a frame a waiting copy is refused and queues nothing */
    halted = 0;
    guard.open = 1;
    if (vram_copy(block_b, src, 32) != VRAM_COPY_BUSY) return 6;
    if (vram_copy(block_b, src, 32) != VRAM_COPY_BUSY) return 7;

    /* a job cancelled inside a frame: the queued copy still lands, its block waits for it */
    vram_job_t job = { 0 };
    if (vram_job_start(&job, block_c, src, 32, NULL) != VRAM_COPY_RUNNING) return 8;
    vram_job_cancel(&job);
    if (job.state != VRAM_JOB_IDLE) return 9;
    __wrap_pvr_mem_free(block_c);
    if (frees != 2) return 10;
    *last_done = 1;   /* the copy ends after the scene's finish */
    vram_job_pump();
    if (frees != 3 || freed != block_c) return 11;

    /* a full queue: 16 copies queued, the 17th gets BUSY from the queue (no refusal counted)
       and its record goes back */
    static vram_job_t many[20];
    for (int i = 0; i < 16; i++)
        if (vram_job_start(&many[i], block_c, src, 32, NULL) != VRAM_COPY_RUNNING) return 12;
    if (vram_job_start(&many[16], block_c, src, 32, NULL) != VRAM_COPY_BUSY) return 13;
    if (many[16].state != VRAM_JOB_IDLE) return 14;

    /* a full table: the 16 end but are not polled yet, so their records stay; 4 more fill the
       20; the next gets BUSY with nothing pushed, and the refusal is said at the PVR start */
    for (int i = pushes - 16; i < pushes; i++)
        *pushed_done[i] = 1;
    for (int i = 16; i < 20; i++)
        if (vram_job_start(&many[i], block_c, src, 32, NULL) != VRAM_COPY_RUNNING) return 15;
    const int pushed = pushes;
    vram_job_t extra = { 0 };
    if (vram_job_start(&extra, block_c, src, 32, NULL) != VRAM_COPY_BUSY) return 16;
    if (pushes != pushed || extra.state != VRAM_JOB_IDLE) return 17;
    vram_dma_on();

    /* a copy whose channel never goes idle: the waiting copy gives up after the limit and
       says STUCK, its block stays held, and the snapshot counts the stuck wait */
    for (int i = 0; i < pushes; i++)
        *pushed_done[i] = 1;
    for (int i = 0; i < 20; i++)
        vram_job_poll(&many[i]);   /* the table's records go back */
    halted = 1;
    guard.open = 0;
    if (vram_copy(block_a, src, 32) != VRAM_COPY_STUCK) return 18;
    const int before = frees;
    __wrap_pvr_mem_free(block_a);
    if (frees != before) return 19;

    /* a pause that is never resumed: the drain gives up after the limit, no endless loop */
    halted = 0;
    paused = 1;
    const int slept = sleeps;
    if (vram_job_stop() != 0) return 20;
    if (sleeps - slept < 3000 || sleeps - slept > 5000) return 21;
    vram_snapshot_t snap;
    vram_snapshot(&snap);
    if (snap.stuck < 2u || snap.op != VRAM_OP_DRAIN) return 22;

    /* a buffer a copy still reads is not freed: its record takes it and frees it at the copy's
       end (a double free or a freed-then-read buffer would crash the run) */
    guard.open = 1;
    paused = 0;
    halted = 0;
    uint8_t *held = malloc(64);
    vram_job_t held_job = { 0 };
    if (vram_job_start(&held_job, block_c, held, 32, NULL) != VRAM_COPY_RUNNING) return 23;
    if (vram_free(held) != 0) return 24;
    held[0] = 1;   /* still allocated: the record owns it now */
    *last_done = 1;
    vram_job_pump();
    vram_job_poll(&held_job);   /* the copy ended: the record frees held */
    if (vram_free(malloc(64)) != 1) return 25;   /* no copy uses it: freed at once */
    /* a stuck copy into the middle of a block holds the whole block against a free */
    halted = 1;
    guard.open = 0;
    if (vram_copy_part(block_c, 32, src, 32) != VRAM_COPY_STUCK) return 26;
    const int kept = frees;
    __wrap_pvr_mem_free(block_c);
    if (frees != kept) return 27;
    puts("ok");
    return 0;
}
"""


class VramCopyHold(unittest.TestCase):
    def test_block_held_until_copy_ends(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            stub = Path(tmp) / "stub"
            for name, text in STUBS.items():
                path = stub / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(text, encoding="utf-8")
            main, exe = Path(tmp) / "main.c", Path(tmp) / "hold.exe"
            main.write_text(MAIN, encoding="utf-8")
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-I", str(stub), "-I", str(ROOT / "src"), str(main),
                            str(ROOT / "src" / "vram_copy.c"), "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, "failed check %d" % run.returncode)
            rows = run.stdout.strip().splitlines()
            self.assertEqual(rows[-1], "ok")
            self.assertEqual(len(rows), 4, "inside-a-frame, full-table and stuck rows, once each")
            self.assertEqual(rows[1], "VRAM COPY: 1 copy refusals (no free record) since the "
                                      "last PVR start")
            self.assertTrue(rows[0].startswith("VRAM COPY: a waiting copy was asked for inside"))
            self.assertTrue(rows[2].startswith("VRAM COPY: a copy did not end after 4"))


if __name__ == "__main__":
    unittest.main()
