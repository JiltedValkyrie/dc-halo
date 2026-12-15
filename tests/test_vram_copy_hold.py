"""src/vram_copy.c on the host, against stand-ins for the SH4DER-PVR DMA queue and the KOS
copy: a CPU copy runs only between scenes with no lazy load queued or running, and never waits
for a disc read or for the load's own pause; a cancelled copy that has not run is dropped; a
lazy load waits while a load is under way or a CPU copy waits; and no video memory block is
given back while a copy that uses it has not run."""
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
    "dc/pvr.h": """#pragma once
#include <stddef.h>
typedef void *pvr_ptr_t;
void pvr_txr_load(const void *src, pvr_ptr_t dst, size_t count);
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
    uint32_t pauses;
} sh4der_dmaq_t;
const sh4der_dmaq_t *sh4der_dmaq_state(void);
int sh4der_dmaq_push(const sh4der_dmaq_job_t *job);
int sh4der_dmaq_wait(uint32_t timeout_us);
unsigned sh4der_dmaq_pending(void);
int sh4der_dmaq_pause(void);
int sh4der_dmaq_resume(void);
int sh4der_dmaq_init(void);
int sh4der_dmaq_pause_mode(void);
int sh4der_dmaq_shutdown(void);
""",
}

MAIN = r"""
#include <stdio.h>
#include <stdint.h>
#include "vram_copy.h"
#include "vram_watch.h"
#include "crash_screen.h"
#include "sh4der_dmaq.h"

static sh4der_pvrx_guard_t guard;
static sh4der_dmaq_t state;
static unsigned queued;
static volatile int32_t *ended[8];
static unsigned ended_n;
static int refuse_pause;
static uint64_t clock_us;
static int loads, frees;
static pvr_ptr_t freed;

void thd_sleep(int ms) { (void)ms; }
uint64_t timer_us_gettime64(void) { return clock_us += 700000u; }
int sh4der_pvrx_dma_ok(const void *src, uint32_t bytes) { (void)src; return bytes != 0; }
int sh4der_pvrx_vram_download_busy(void) { return 0; }
sh4der_pvrx_guard_t *sh4der_pvrx_guard(void) { return &guard; }
const sh4der_dmaq_t *sh4der_dmaq_state(void) { return &state; }
unsigned sh4der_dmaq_pending(void) { return queued; }
int sh4der_dmaq_push(const sh4der_dmaq_job_t *job) {
    ended[ended_n++ % 8u] = job->done;
    queued++;
    return 0;
}
int sh4der_dmaq_pause(void) {
    if (refuse_pause)
        return 0;
    state.pauses++;
    return 1;
}
int sh4der_dmaq_resume(void) { state.pauses--; return 0; }
int sh4der_dmaq_init(void) { return 1; }
int sh4der_dmaq_pause_mode(void) { return 1; }
int sh4der_dmaq_shutdown(void) { return 1; }
/* a healthy queue empties at once; a queue with copies in it does not move in a scene or
   while paused */
int sh4der_dmaq_wait(uint32_t timeout_us) {
    (void)timeout_us;
    if ((guard.open || state.pauses) && queued)
        return SH4DER_DMAQ_MISUSE;
    for (unsigned i = 0; i < ended_n && i < 8u; i++)
        *ended[i] = 1;
    ended_n = 0;
    queued = 0;
    return 0;
}
void pvr_txr_load(const void *src, pvr_ptr_t dst, size_t count) {
    (void)src; (void)dst; (void)count;
    loads++;
}
void vram_live_reset(void) {}
void vram_live_add(void *block, size_t bytes) { (void)block; (void)bytes; }
void vram_live_remove(void *block) { (void)block; }
void vram_live_check(const void *dst, uint32_t bytes, void *caller) {
    (void)dst; (void)bytes; (void)caller;
}
void vram_picture_watch(void *vram, uint32_t bytes, const char *name, unsigned index) {
    (void)vram; (void)bytes; (void)name; (void)index;
}
void vram_watch_pass(int summary) { (void)summary; }
void vram_watch_tick(void) {}
void crash_pvr_start(void) {}
void crash_pvr_stop(void) {}
void vram_watch_arm(void) {}
void vram_watch_disarm(void) {}
void __real_pvr_mem_free(pvr_ptr_t p) { frees++; freed = p; }
void alloc_vram_free_row(void *p, void *caller) { (void)p; (void)caller; }
void __wrap_pvr_mem_free(pvr_ptr_t p);

static char block_a[32], block_b[32];
static char pool_mem[128];
static char src[64];

/* The check that failed is the exit code. */
enum {
    PASSED,
    FAIL_QUIET_COPY_NOT_WRITTEN,
    FAIL_QUEUED_LOAD_NOT_EMPTIED,
    FAIL_COPY_IN_SCENE_WRITTEN,
    FAIL_JOB_NOT_WAITING,
    FAIL_JOB_RAN_IN_SCENE,
    FAIL_JOB_WAITED_FOR_DISC_READ,
    FAIL_JOB_NOT_WRITTEN,
    FAIL_JOB_NOT_WAITING_FOR_QUEUE,
    FAIL_JOB_RAN_WITH_QUEUE,
    FAIL_LAZY_STARTED_WITH_CPU_COPY_WAITING,
    FAIL_JOB_NOT_WRITTEN_AFTER_QUEUE,
    FAIL_CANCEL_JOB_NOT_WAITING,
    FAIL_CANCEL_FREED_EARLY,
    FAIL_CANCEL_NOT_DROPPED,
    FAIL_CANCEL_WROTE,
    FAIL_HOLD_LEFT_QUEUED,
    FAIL_HOLD_STARTED_LAZY,
    FAIL_RELEASE_NO_LAZY,
    FAIL_HOLD_GATE_OPEN,
    FAIL_HOLD_BLOCKED_COPY,
    FAIL_HOLD_BLOCKED_JOB,
    FAIL_RELEASE_KEPT_PAUSE,
    FAIL_HOLD_IN_SCENE_EMPTIED,
    FAIL_HOLD_IN_SCENE_GATE_OPEN,
    FAIL_HOLD_IN_SCENE_STARTED_LAZY,
    FAIL_HOLD_IN_SCENE_BLOCKED_COPY,
    FAIL_HOLD_IN_SCENE_KEPT_PAUSE,
    FAIL_STOP_RAN_QUEUE_UNDER_HOLD,
    FAIL_RESTART_KEPT_OLD_PAUSE,
    FAIL_RESTART_LOST_HOLD,
    FAIL_RESTART_KEPT_PAUSE_AFTER_RELEASE,
    FAIL_GIVE_UP_SET_PAUSE,
    FAIL_GIVE_UP_RELEASE,
    FAIL_POOL_WRITE_REFUSED_INSIDE,
    FAIL_POOL_WRITE_PAST_END,
    FAIL_POOL_WRITE_BELOW,
    FAIL_POOL_REFUSED_JOB_NOT_FAILED,
    FAIL_RING_COUNT,
    FAIL_RING_ORDER
};

int main(void) {
    /* a waiting copy on a quiet bus is written at once */
    if (vram_copy(block_a, src, 32) != VRAM_COPY_DONE || loads != 1)
        return FAIL_QUIET_COPY_NOT_WRITTEN;

    /* a queued lazy load ends first, then the waiting copy is written */
    queued = 1;
    if (vram_copy(block_a, src, 32) != VRAM_COPY_DONE || loads != 2 || queued)
        return FAIL_QUEUED_LOAD_NOT_EMPTIED;

    /* inside a frame a waiting copy is refused and writes nothing */
    guard.open = 1;
    if (vram_copy(block_a, src, 32) != VRAM_COPY_BUSY || loads != 2)
        return FAIL_COPY_IN_SCENE_WRITTEN;

    /* a CPU job waits for the gap between scenes */
    vram_job_t job = { 0 };
    if (vram_job_start(&job, block_a, src, 32, NULL) != VRAM_COPY_RUNNING)
        return FAIL_JOB_NOT_WAITING;
    if (vram_job_poll(&job) != VRAM_JOB_RUNNING || loads != 2)
        return FAIL_JOB_RAN_IN_SCENE;
    guard.open = 0;

    /* ... and does not wait for a disc read, which holds the queue paused */
    state.pauses = 1;
    if (vram_job_poll(&job) != VRAM_JOB_DONE || loads != 3)
        return FAIL_JOB_WAITED_FOR_DISC_READ;
    state.pauses = 0;
    if (job.state != VRAM_JOB_DONE)
        return FAIL_JOB_NOT_WRITTEN;

    /* a CPU job waits while a lazy load is queued: a lazy load then does not start */
    queued = 1;
    if (vram_job_start(&job, block_a, src, 32, NULL) != VRAM_COPY_RUNNING)
        return FAIL_JOB_NOT_WAITING_FOR_QUEUE;
    if (vram_job_poll(&job) != VRAM_JOB_RUNNING || loads != 3)
        return FAIL_JOB_RAN_WITH_QUEUE;
    vram_job_t lazy = { 0 };
    if (vram_job_start_lazy(&lazy, block_b, src, 32, NULL) != VRAM_COPY_BUSY)
        return FAIL_LAZY_STARTED_WITH_CPU_COPY_WAITING;
    queued = 0;
    if (vram_job_poll(&job) != VRAM_JOB_DONE || loads != 4)
        return FAIL_JOB_NOT_WRITTEN_AFTER_QUEUE;

    /* a job cancelled inside a frame before it ran is dropped: nothing is written, and its
       block, freed meanwhile, goes back at the cancel */
    guard.open = 1;
    if (vram_job_start(&job, block_b, src, 32, NULL) != VRAM_COPY_RUNNING)
        return FAIL_CANCEL_JOB_NOT_WAITING;
    __wrap_pvr_mem_free(block_b);
    if (frees != 0)
        return FAIL_CANCEL_FREED_EARLY;
    vram_job_cancel(&job);
    if (job.state != VRAM_JOB_IDLE || frees != 1 || freed != block_b)
        return FAIL_CANCEL_NOT_DROPPED;
    guard.open = 0;
    vram_job_pump();
    if (loads != 4)
        return FAIL_CANCEL_WROTE;

    /* a loading screen call: nothing queued or running is left, no lazy load starts until
       the first frame of play */
    queued = 2;
    vram_load_begin();
    if (queued)
        return FAIL_HOLD_LEFT_QUEUED;
    if (state.pauses != 1)
        return FAIL_HOLD_GATE_OPEN;
    if (vram_job_start_lazy(&lazy, block_a, src, 32, NULL) != VRAM_COPY_BUSY)
        return FAIL_HOLD_STARTED_LAZY;
    /* the hold's own pause does not stop a CPU copy */
    const int before = loads;
    if (vram_copy(block_a, src, 32) != VRAM_COPY_DONE || loads != before + 1)
        return FAIL_HOLD_BLOCKED_COPY;
    if (vram_job_start(&job, block_a, src, 32, NULL) != VRAM_COPY_RUNNING)
        return FAIL_HOLD_BLOCKED_JOB;
    if (vram_job_poll(&job) != VRAM_JOB_DONE || loads != before + 2)
        return FAIL_HOLD_BLOCKED_JOB;
    vram_load_release();
    if (state.pauses != 0)
        return FAIL_RELEASE_KEPT_PAUSE;
    if (vram_job_start_lazy(&lazy, block_a, src, 32, NULL) != VRAM_COPY_RUNNING)
        return FAIL_RELEASE_NO_LAZY;

    /* a load that begins inside a scene cannot empty the queue: it says so, once, and shuts
       the gate, so the copies already queued do not start at the scene's finish */
    vram_job_cancel(&lazy);
    guard.open = 1;
    queued = 1;
    vram_load_begin();
    vram_load_begin();
    if (!queued)
        return FAIL_HOLD_IN_SCENE_EMPTIED;
    if (state.pauses != 1)
        return FAIL_HOLD_IN_SCENE_GATE_OPEN;
    if (vram_job_start_lazy(&lazy, block_a, src, 32, NULL) != VRAM_COPY_BUSY)
        return FAIL_HOLD_IN_SCENE_STARTED_LAZY;
    /* ... and a CPU copy after the scene is not held up by those queued copies */
    guard.open = 0;
    if (vram_copy(block_a, src, 32) != VRAM_COPY_DONE)
        return FAIL_HOLD_IN_SCENE_BLOCKED_COPY;
    vram_load_release();
    if (state.pauses != 0)
        return FAIL_HOLD_IN_SCENE_KEPT_PAUSE;
    /* a stop or a cancel under a load's hold leaves the queued copies queued */
    guard.open = 1;
    queued = 1;
    vram_load_begin();
    guard.open = 0;
    vram_job_stop();
    if (!queued || state.pauses != 1)
        return FAIL_STOP_RAN_QUEUE_UNDER_HOLD;

    /* a PVR restart under a load gives its pause back and takes it again: one pause only */
    queued = 0;
    ended_n = 0;
    vram_dma_off();
    if (state.pauses != 0)
        return FAIL_RESTART_KEPT_OLD_PAUSE;
    vram_dma_on();
    if (state.pauses != 1)
        return FAIL_RESTART_LOST_HOLD;
    vram_load_release();
    if (state.pauses != 0)
        return FAIL_RESTART_KEPT_PAUSE_AFTER_RELEASE;

    /* a gate that will not shut does not hang the load: one row, no pause taken */
    refuse_pause = 1;
    vram_load_begin();
    refuse_pause = 0;
    if (state.pauses != 0)
        return FAIL_GIVE_UP_SET_PAUSE;
    vram_load_release();
    if (state.pauses != 0)
        return FAIL_GIVE_UP_RELEASE;
    /* a write outside the texture pool is refused, one row, and noted for the crash page */
    vram_copy_pool((uintptr_t)pool_mem + 32u, (uintptr_t)pool_mem + 96u);
    loads = 0;
    if (vram_copy(pool_mem + 32, src, 32) != VRAM_COPY_DONE || loads != 1)
        return FAIL_POOL_WRITE_REFUSED_INSIDE;
    if (vram_copy(pool_mem + 64, src, 64) != VRAM_COPY_FAILED || loads != 1)
        return FAIL_POOL_WRITE_PAST_END;
    if (vram_copy(pool_mem, src, 32) != VRAM_COPY_FAILED || loads != 1)
        return FAIL_POOL_WRITE_BELOW;
    vram_job_t refused = { 0 };
    if (vram_job_start(&refused, pool_mem + 64, src, 64, NULL) != VRAM_COPY_RUNNING)
        return FAIL_POOL_REFUSED_JOB_NOT_FAILED;
    if (vram_job_poll(&refused) != VRAM_JOB_FAILED || loads != 1)
        return FAIL_POOL_REFUSED_JOB_NOT_FAILED;
    vram_copy_note_t seen[8];
    if (vram_copy_recent(seen, 4) != 4u)
        return FAIL_RING_COUNT;
    if (seen[0].bytes != 64u || seen[0].vram != (uint32_t)(uintptr_t)(pool_mem + 64)
        || seen[1].vram != (uint32_t)(uintptr_t)pool_mem)
        return FAIL_RING_ORDER;
    vram_copy_pool(0, 0);
    puts("ok");
    return PASSED;
}
"""


MAIN_OFF = r"""
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "vram_copy.h"
#include "vram_watch.h"
#include "crash_screen.h"
#include "sh4der_dmaq.h"

static sh4der_pvrx_guard_t guard;
static int queue_calls, loads;
static pvr_ptr_t freed;

void thd_sleep(int ms) { (void)ms; }
uint64_t timer_us_gettime64(void) { return 0; }
int sh4der_pvrx_dma_ok(const void *src, uint32_t bytes) { (void)src; return bytes != 0; }
int sh4der_pvrx_vram_download_busy(void) { queue_calls++; return 0; }
sh4der_pvrx_guard_t *sh4der_pvrx_guard(void) { return &guard; }
const sh4der_dmaq_t *sh4der_dmaq_state(void) { queue_calls++; return NULL; }
unsigned sh4der_dmaq_pending(void) { queue_calls++; return 0; }
int sh4der_dmaq_push(const sh4der_dmaq_job_t *job) { (void)job; queue_calls++; return 0; }
int sh4der_dmaq_pause(void) { queue_calls++; return 1; }
int sh4der_dmaq_resume(void) { queue_calls++; return 0; }
int sh4der_dmaq_init(void) { queue_calls++; return 1; }
int sh4der_dmaq_pause_mode(void) { queue_calls++; return 1; }
int sh4der_dmaq_shutdown(void) { queue_calls++; return 1; }
int sh4der_dmaq_wait(uint32_t timeout_us) { (void)timeout_us; queue_calls++; return 0; }
void pvr_txr_load(const void *src, pvr_ptr_t dst, size_t count) {
    memcpy(dst, src, count);
    loads++;
}
void vram_live_reset(void) {}
void vram_live_add(void *block, size_t bytes) { (void)block; (void)bytes; }
void vram_live_remove(void *block) { (void)block; }
void vram_live_check(const void *dst, uint32_t bytes, void *caller) {
    (void)dst; (void)bytes; (void)caller;
}
void vram_picture_watch(void *vram, uint32_t bytes, const char *name, unsigned index) {
    (void)vram; (void)bytes; (void)name; (void)index;
}
void vram_watch_pass(int summary) { (void)summary; }
void vram_watch_tick(void) {}
void crash_pvr_start(void) {}
void crash_pvr_stop(void) {}
void vram_watch_arm(void) {}
void vram_watch_disarm(void) {}
void __real_pvr_mem_free(pvr_ptr_t p) { freed = p; }
void alloc_vram_free_row(void *p, void *caller) { (void)p; (void)caller; }

static char vram_block[64];
static char ram_in[64];
static char ram_out[64];

enum {
    PASSED,
    FAIL_QUEUE_TOUCHED,
    FAIL_START_NOT_WAITING,
    FAIL_RAN_IN_SCENE,
    FAIL_NOT_WRITTEN,
    FAIL_DIR_NOT_WAITING,
    FAIL_READ_BACK,
    FAIL_COPY_NOT_DONE,
    FAIL_CHANNEL_NOT_FREE
};

int main(void) {
    memset(ram_in, 0x5a, sizeof ram_in);
    vram_dma_on();
    vram_load_begin();
    vram_job_t lazy = { 0 };
    guard.open = 1;
    if (vram_job_start_lazy(&lazy, vram_block, ram_in, 64, NULL) != VRAM_COPY_RUNNING)
        return FAIL_START_NOT_WAITING;
    vram_job_pump();
    if (loads != 0)
        return FAIL_RAN_IN_SCENE;
    guard.open = 0;
    if (vram_job_poll(&lazy) != VRAM_JOB_DONE || loads != 1
        || memcmp(vram_block, ram_in, 64) != 0)
        return FAIL_NOT_WRITTEN;
    vram_job_t out = { 0 };
    if (vram_job_start_dir(&out, VRAM_TO_RAM, vram_block, ram_out, 64, NULL)
        != VRAM_COPY_RUNNING)
        return FAIL_DIR_NOT_WAITING;
    if (vram_job_poll(&out) != VRAM_JOB_DONE)
        return FAIL_COPY_NOT_DONE;
    if (memcmp(ram_out, ram_in, 64) != 0)
        return FAIL_READ_BACK;
    if (vram_copy(vram_block, ram_in, 64) != VRAM_COPY_DONE || !vram_channel_free())
        return FAIL_CHANNEL_NOT_FREE;
    vram_job_stop();
    vram_load_release();
    vram_dma_off();
    if (queue_calls != 0)
        return FAIL_QUEUE_TOUCHED;
    puts("ok");
    return PASSED;
}
"""


class VramCopyHold(unittest.TestCase):
    def test_cpu_copy_waits_for_a_quiet_bus(self):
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
            built = subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror",
                                    "-DSERIAL_VERBOSE=1",
                                    "-I", str(stub), "-I", str(ROOT / "src"), str(main),
                                    str(ROOT / "src" / "vram_copy.c"), "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(built.returncode, 0, built.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, "failed check %d" % run.returncode)
            rows = run.stdout.strip().splitlines()
            mode_rows = [r for r in rows if r.startswith("VRAM COPY: the disc-read pause waits")]
            self.assertEqual(mode_rows, ["VRAM COPY: the disc-read pause waits in mode 1"])
            rows = [r for r in rows if r not in mode_rows]
            self.assertEqual(rows[-1], "ok")
            refused = [r for r in rows if r.startswith("VRAM COPY: a write of")]
            self.assertEqual(len(refused), 1, "one row for the refused writes")
            rows = [r for r in rows if r not in refused]
            self.assertEqual(len(rows), 4, "the in-frame row, the hold row, the give-up row, ok")
            self.assertTrue(rows[0].startswith("VRAM COPY: a waiting copy was asked for inside"))
            self.assertEqual(rows[1], "VRAM COPY: a load began inside a scene "
                                      "(1 copies queued)")
            self.assertTrue(rows[2].startswith("VRAM COPY: the load gave up shutting the queue"))

    def test_queue_off_copies_by_cpu_both_ways(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            stub = Path(tmp) / "stub"
            for name, text in STUBS.items():
                path = stub / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(text, encoding="utf-8")
            main, exe = Path(tmp) / "off.c", Path(tmp) / "off.exe"
            main.write_text(MAIN_OFF, encoding="utf-8")
            built = subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror",
                                    "-DSERIAL_VERBOSE=1",
                                    "-DVRAM_COPY_QUEUE=0", "-I", str(stub),
                                    "-I", str(ROOT / "src"), str(main),
                                    str(ROOT / "src" / "vram_copy.c"), "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(built.returncode, 0, built.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, "failed check %d" % run.returncode)
            self.assertIn("VRAM COPY: the DMA queue is off, every copy is made by the CPU",
                          run.stdout)


if __name__ == "__main__":
    unittest.main()
