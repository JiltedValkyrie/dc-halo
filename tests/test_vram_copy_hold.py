"""src/vram_copy.c on the host, against stand-ins for the SH4DER-PVR scene guard and the KOS
copy: every copy is written by the CPU, only between two scenes; a job waits for the gap and
reads DONE once written; a copy out of video memory reads back into RAM; a cancelled copy that
has not run is dropped; a write outside the texture pool is refused with one row and noted;
and no video memory block is given back while a copy that uses it has not run."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

STUBS = {
    "dc/pvr.h": """#pragma once
#include <stddef.h>
typedef void *pvr_ptr_t;
void pvr_txr_load(const void *src, pvr_ptr_t dst, size_t count);
""",
    "sh4der_pvrx.h": """#pragma once
#include <stdint.h>
typedef struct { uint32_t open; } sh4der_pvrx_guard_t;
int sh4der_pvrx_dma_ok(const void *src, uint32_t bytes);
sh4der_pvrx_guard_t *sh4der_pvrx_guard(void);
""",
}

MAIN = r"""
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "vram_copy.h"

static sh4der_pvrx_guard_t guard;
static int loads, frees;
static pvr_ptr_t freed;

int sh4der_pvrx_dma_ok(const void *src, uint32_t bytes) { (void)src; return bytes != 0; }
sh4der_pvrx_guard_t *sh4der_pvrx_guard(void) { return &guard; }
void pvr_txr_load(const void *src, pvr_ptr_t dst, size_t count) {
    memcpy(dst, src, count);
    loads++;
}
void __real_pvr_mem_free(pvr_ptr_t p) { frees++; freed = p; }
void alloc_vram_free_row(void *p, void *caller) { (void)p; (void)caller; }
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
void vram_watch_arm(void) {}
void vram_watch_disarm(void) {}
void vram_watch_tick(void) {}
void crash_pvr_start(void) {}
void crash_pvr_stop(void) {}
void __wrap_pvr_mem_free(pvr_ptr_t p);

static char vram_block[128];
static char other_block[128];
static char pool_mem[128];
static char ram_in[64];
static char ram_out[64];

/* The check that failed is the exit code. */
enum {
    PASSED,
    FAIL_COPY_IN_SCENE_WRITTEN,
    FAIL_COPY_NOT_WRITTEN,
    FAIL_JOB_NOT_WAITING,
    FAIL_JOB_RAN_IN_SCENE,
    FAIL_JOB_NOT_WRITTEN,
    FAIL_READ_NOT_WAITING,
    FAIL_READ_BACK,
    FAIL_CANCEL_NOT_WAITING,
    FAIL_CANCEL_NOT_DROPPED,
    FAIL_CANCEL_WROTE,
    FAIL_FREED_EARLY,
    FAIL_NOT_FREED_AFTER_COPY,
    FAIL_CHANNEL_NOT_FREE,
    FAIL_OFF_NOT_FAILED,
    FAIL_POOL_WRITE_REFUSED_INSIDE,
    FAIL_POOL_WRITE_PAST_END,
    FAIL_POOL_WRITE_BELOW,
    FAIL_POOL_REFUSED_JOB_NOT_FAILED,
    FAIL_RING_COUNT,
    FAIL_RING_ORDER,
    FAIL_CHANNEL_BLOCKED,
    FAIL_CHANNEL_NOT_CAPPED
};

static int copy_checks(void) {
    guard.open = 1;
    if (vram_copy(vram_block, ram_in, 64) != VRAM_COPY_BUSY || loads != 0)
        return FAIL_COPY_IN_SCENE_WRITTEN;
    guard.open = 0;
    if (vram_copy(vram_block, ram_in, 64) != VRAM_COPY_DONE || loads != 1)
        return FAIL_COPY_NOT_WRITTEN;
    return PASSED;
}

static int job_checks(void) {
    vram_job_t job = { 0 };
    guard.open = 1;
    if (vram_job_start_lazy(&job, vram_block, ram_in, 64, NULL) != VRAM_COPY_RUNNING)
        return FAIL_JOB_NOT_WAITING;
    vram_job_pump();
    if (loads != 1)
        return FAIL_JOB_RAN_IN_SCENE;
    guard.open = 0;
    memset(vram_block, 0, sizeof vram_block);
    if (vram_job_poll(&job) != VRAM_JOB_DONE || loads != 2
        || memcmp(vram_block, ram_in, 64) != 0)
        return FAIL_JOB_NOT_WRITTEN;
    vram_job_t out = { 0 };
    guard.open = 1;
    if (vram_job_start_dir(&out, VRAM_TO_RAM, vram_block, ram_out, 64, NULL)
        != VRAM_COPY_RUNNING)
        return FAIL_READ_NOT_WAITING;
    guard.open = 0;
    if (vram_job_poll(&out) != VRAM_JOB_DONE || memcmp(ram_out, ram_in, 64) != 0)
        return FAIL_READ_BACK;
    return PASSED;
}

static int cancel_checks(void) {
    vram_job_t job = { 0 };
    const int before = loads;
    guard.open = 1;
    if (vram_job_start(&job, vram_block, ram_in, 64, NULL) != VRAM_COPY_RUNNING)
        return FAIL_CANCEL_NOT_WAITING;
    vram_job_cancel(&job);
    if (job.state != VRAM_JOB_IDLE)
        return FAIL_CANCEL_NOT_DROPPED;
    guard.open = 0;
    vram_job_pump();
    if (loads != before)
        return FAIL_CANCEL_WROTE;
    return PASSED;
}

static int channel_checks(void) {
    vram_job_t job = { 0 };
    guard.open = 1;
    if (vram_job_start(&job, vram_block, ram_in, 64, NULL) != VRAM_COPY_RUNNING)
        return FAIL_CANCEL_NOT_WAITING;
    if (!vram_channel_free())   /* a waiting copy does not hold the others back */
        return FAIL_CHANNEL_BLOCKED;
    vram_job_t more[VRAM_MAX_WAITING] = { { 0 } };
    for (unsigned i = 0; i < VRAM_MAX_WAITING - 1u; i++)
        vram_job_start(&more[i], vram_block, ram_in, 64, NULL);
    if (vram_channel_free())   /* VRAM_MAX_WAITING copies wait: the next one is held back */
        return FAIL_CHANNEL_NOT_CAPPED;
    guard.open = 0;
    if (vram_job_poll(&job) != VRAM_JOB_DONE)
        return FAIL_JOB_NOT_WRITTEN;
    for (unsigned i = 0; i < VRAM_MAX_WAITING - 1u; i++)
        vram_job_poll(&more[i]);
    return PASSED;
}

static int free_checks(void) {
    vram_job_t job = { 0 };
    guard.open = 1;
    if (vram_job_start(&job, other_block, ram_in, 64, NULL) != VRAM_COPY_RUNNING)
        return FAIL_CANCEL_NOT_WAITING;
    frees = 0;
    __wrap_pvr_mem_free(other_block);   /* the copy has not run: the block is held */
    if (frees != 0)
        return FAIL_FREED_EARLY;
    guard.open = 0;
    if (vram_job_poll(&job) != VRAM_JOB_DONE || frees != 1 || freed != other_block)
        return FAIL_NOT_FREED_AFTER_COPY;
    if (!vram_channel_free())
        return FAIL_CHANNEL_NOT_FREE;
    return PASSED;
}

static int off_checks(void) {
    vram_job_t job = { 0 };
    guard.open = 1;
    if (vram_job_start(&job, vram_block, ram_in, 64, NULL) != VRAM_COPY_RUNNING)
        return FAIL_CANCEL_NOT_WAITING;
    vram_dma_off();   /* the PVR stops: a waiting copy fails */
    if (job.state != VRAM_JOB_FAILED)
        return FAIL_OFF_NOT_FAILED;
    guard.open = 0;
    return PASSED;
}

static int pool_checks(void) {
    vram_copy_pool((uintptr_t)pool_mem + 32u, (uintptr_t)pool_mem + 96u);
    const int before = loads;
    if (vram_copy(pool_mem + 32, ram_in, 32) != VRAM_COPY_DONE || loads != before + 1)
        return FAIL_POOL_WRITE_REFUSED_INSIDE;
    if (vram_copy(pool_mem + 64, ram_in, 64) != VRAM_COPY_FAILED || loads != before + 1)
        return FAIL_POOL_WRITE_PAST_END;
    if (vram_copy(pool_mem, ram_in, 32) != VRAM_COPY_FAILED || loads != before + 1)
        return FAIL_POOL_WRITE_BELOW;
    vram_job_t refused = { 0 };
    if (vram_job_start(&refused, pool_mem + 64, ram_in, 64, NULL) != VRAM_COPY_RUNNING)
        return FAIL_POOL_REFUSED_JOB_NOT_FAILED;
    if (vram_job_poll(&refused) != VRAM_JOB_FAILED || loads != before + 1)
        return FAIL_POOL_REFUSED_JOB_NOT_FAILED;
    vram_copy_note_t seen[8];
    if (vram_copy_recent(seen, 4) != 4u)
        return FAIL_RING_COUNT;
    if (seen[0].bytes != 64u || seen[0].vram != (uint32_t)(uintptr_t)(pool_mem + 64)
        || seen[1].vram != (uint32_t)(uintptr_t)pool_mem)
        return FAIL_RING_ORDER;
    vram_copy_pool(0, 0);
    return PASSED;
}

int main(void) {
    memset(ram_in, 0x5a, sizeof ram_in);
    vram_dma_on();
    int failed = copy_checks();
    if (!failed)
        failed = job_checks();
    if (!failed)
        failed = cancel_checks();
    if (!failed)
        failed = channel_checks();
    if (!failed)
        failed = free_checks();
    if (!failed)
        failed = off_checks();
    if (!failed)
        failed = pool_checks();
    if (failed)
        return failed;
    puts("ok");
    return PASSED;
}
"""


class VramCopyHold(unittest.TestCase):
    def test_cpu_copies_wait_for_the_gap_between_scenes(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            stub = Path(tmp) / "stub"
            for name, text in STUBS.items():
                path = stub / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(text, encoding="utf-8")
            main, exe = Path(tmp) / "main.c", Path(tmp) / "copy.exe"
            main.write_text(MAIN, encoding="utf-8")
            built = subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror",
                                    "-DSERIAL_VERBOSE=1", "-I", str(stub),
                                    "-I", str(ROOT / "src"), str(main),
                                    str(ROOT / "src" / "vram_copy.c"), "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(built.returncode, 0, built.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, "failed check %d" % run.returncode)
            rows = run.stdout.strip().splitlines()
            self.assertEqual(rows[-1], "ok")
            inside = [r for r in rows if r.startswith("VRAM COPY: a waiting copy was asked")]
            self.assertEqual(len(inside), 1, "one row for the copy asked for inside a frame")
            refused = [r for r in rows if r.startswith("VRAM COPY: a write of")]
            self.assertEqual(len(refused), 1, "one row for the refused writes")


if __name__ == "__main__":
    unittest.main()
