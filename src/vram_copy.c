/* Copies between RAM and video memory (vram_copy.h). Every copy is written by the CPU
   between two scenes (KOS pvr_txr_load, or a plain read for a copy out of video memory).
   Each background copy has a record here; the CPU copy sets its done flag when it has run.
   A block that a copy not yet ended still uses is never given back: the pvr_mem_free wrap
   holds it, and the record frees it once the copy has ended. */
#include <stdio.h>
#include <stdlib.h>
#include "vram_copy.h"
#include "dce_mem.h"
#include "vram_watch.h"
#include "crash_screen.h"

#define VRAM_RECS 20u                 /* copies waiting, or ended and not yet read */
#define VRAM_NO_REC 0xFFu
#define POOL_PROBE_BYTES 32u          /* the block that finds the pool's first address */

typedef struct {
    vram_job_t *job;                  /* NULL: a waiting copy, or a job cancelled early */
    void *own;                        /* freed once the copy has ended */
    pvr_ptr_t vram;                   /* the block the copy writes into or reads from */
    void *ram;                        /* a CPU copy's RAM end, until it runs */
    uint32_t bytes;                   /* a CPU copy's length */
    void *caller;                     /* who asked for a CPU copy that waits */
    volatile int32_t done;            /* 0 waiting, 1 copied, -1 failed */
    uint8_t used;
    uint8_t pending;                  /* a CPU copy waiting for the next gap between scenes */
    uint8_t dir;                      /* its way: VRAM_TO_VIDEO or VRAM_TO_RAM */
    uint8_t held;                     /* its block was freed early: freed at the copy's end */
} vram_rec_t;

static vram_rec_t recs[VRAM_RECS];
static uint8_t inside_said;           /* one row a load for a waiting copy inside a frame */
static uint32_t table_full;           /* refusals since the last PVR start for want of a free
                                         record: a copy tried each frame counts each time */
static vram_copy_note_t ring[VRAM_COPY_RING];   /* the last CPU writes, for the crash page */
static uint8_t ring_next;
static uint32_t ring_total;           /* writes noted since the start */
static uintptr_t pool_lo;             /* the texture pool; equal ends: no range check */
static uintptr_t pool_hi;
static uint8_t range_said;            /* one row per PVR start: a write outside the pool */

void __real_pvr_mem_free(pvr_ptr_t p);
#if defined(_arch_dreamcast) && SERIAL_VERBOSE
void __real_pvr_txr_load(const void *src, pvr_ptr_t dst, size_t count);
#define TXR_LOAD __real_pvr_txr_load   /* the link's wrap would check the write twice */
#else
#define TXR_LOAD pvr_txr_load
#endif
void alloc_vram_free_row(void *p, void *caller);

static vram_rec_t *rec_take(void) {
    for (unsigned i = 0; i < VRAM_RECS; i++) {
        if (recs[i].used)
            continue;
        recs[i].used = 1;
        recs[i].held = 0;
        recs[i].job = NULL;
        recs[i].own = NULL;
        recs[i].vram = NULL;
        recs[i].ram = NULL;
        recs[i].dir = VRAM_TO_VIDEO;
        recs[i].bytes = 0;
        recs[i].caller = NULL;
        recs[i].pending = 0;
        recs[i].done = 0;
        return &recs[i];
    }
    table_full++;
    return NULL;
}

static void rec_free(vram_rec_t *r) {
    free(r->own);
    if (r->held) {
        vram_live_remove(r->vram);
        __real_pvr_mem_free(r->vram);
    }
    r->own = NULL;
    r->job = NULL;
    r->held = 0;
    r->pending = 0;
    r->used = 0;
}

/* A copy has ended once it was written or refused. */
static int rec_ended(const vram_rec_t *r) {
    return r->done != 0;
}

/* The live record whose copy uses this block, or NULL. */
static vram_rec_t *rec_using(pvr_ptr_t p) {
    for (unsigned i = 0; i < VRAM_RECS; i++) {
        vram_rec_t *r = &recs[i];
        if (r->used && !r->held && r->vram == p && !rec_ended(r))
            return r;
    }
    return NULL;
}

/* Every pvr_mem_free in the program: a block a copy still uses is freed after the copy. */
void __wrap_pvr_mem_free(pvr_ptr_t p) {
    alloc_vram_free_row(p, __builtin_return_address(0));
    vram_rec_t *r = rec_using(p);
    if (r) {
        r->held = 1;
        return;
    }
    vram_live_remove(p);
    __real_pvr_mem_free(p);
}

/* An ordinary copy: written by the CPU at the next gap between scenes (pending_run). */
static int rec_defer(vram_rec_t *r, int dir, pvr_ptr_t vram, void *ram, uint32_t bytes,
                     void *caller) {
    r->vram = vram;
    r->ram = ram;
    r->dir = (uint8_t)dir;
    r->bytes = bytes;
    r->caller = caller;
    r->pending = 1;
    return VRAM_COPY_RUNNING;
}

/* 1 between a scene's finish and the next begin. */
static int scene_closed(void) {
    return !sh4der_pvrx_guard()->open;
}

void vram_copy_pool(uintptr_t lo, uintptr_t hi) {
    pool_lo = lo;
    pool_hi = hi;
}

unsigned vram_copy_recent(vram_copy_note_t *out, unsigned max) {
    unsigned n = 0;
    for (unsigned i = 0; i < VRAM_COPY_RING && n < max; i++) {
        const vram_copy_note_t *e = &ring[(ring_next + VRAM_COPY_RING - 1u - i) % VRAM_COPY_RING];
        if (e->bytes == 0u)
            break;
        out[n++] = *e;
    }
    return n;
}

void vram_copy_note_write(pvr_ptr_t vram, uint32_t bytes, void *caller) {
    vram_copy_note_t *e = &ring[ring_next];
    e->vram = (uint32_t)(uintptr_t)vram;
    e->bytes = bytes;
    e->caller = (uint32_t)(uintptr_t)caller;
    ring_next = (uint8_t)((ring_next + 1u) % VRAM_COPY_RING);
    ring_total++;
}

uint32_t vram_copy_note_count(void) {
    return ring_total;
}

int vram_copy_last_over(uint32_t vram, uint32_t bytes, uint32_t since,
                        vram_copy_note_t *out) {
    const uint32_t newer = ring_total - since;
    for (uint32_t i = 0; i < VRAM_COPY_RING && i < newer; i++) {
        const vram_copy_note_t *e = &ring[(ring_next + VRAM_COPY_RING - 1u - i) % VRAM_COPY_RING];
        if (e->vram < vram + bytes && vram < e->vram + e->bytes) {
            *out = *e;
            return 1;
        }
    }
    return 0;
}

/* 1 when the write stays inside the texture pool (or no pool is known). */
static int range_ok(pvr_ptr_t vram, uint32_t bytes) {
    if (pool_lo == pool_hi)
        return 1;
    const uintptr_t at = (uintptr_t)vram;
    return at >= pool_lo && at <= pool_hi && bytes <= pool_hi - at;
}

static void range_row(pvr_ptr_t vram, uint32_t bytes, void *caller) {
    if (range_said)
        return;
    range_said = 1;
    printf("VRAM COPY: a write of %lu B to %p lies outside the texture pool %p..%p (from %p), "
           "refused (one row per PVR start)\n",
           (unsigned long)bytes, vram, (void *)pool_lo, (void *)pool_hi, caller);
}

enum {
    CPU_WRITTEN,
    CPU_REFUSED     /* outside the texture pool */
};

/* One CPU write into video memory. */
static int cpu_write(const void *src, pvr_ptr_t vram, uint32_t bytes, void *caller) {
    vram_copy_note_write(vram, bytes, caller);
    if (!range_ok(vram, bytes)) {
        range_row(vram, bytes, caller);
        return CPU_REFUSED;
    }
    vram_live_check(vram, bytes, caller);
    TXR_LOAD(src, vram, bytes);
    return CPU_WRITTEN;
}

/* One CPU read of video memory into RAM (a texture evicted to RAM). */
static int cpu_read(void *ram, pvr_ptr_t vram, uint32_t bytes, void *caller) {
    if (!range_ok(vram, bytes)) {
        range_row(vram, bytes, caller);
        return CPU_REFUSED;
    }
    dce_memcpy(ram, vram, bytes);
    return CPU_WRITTEN;
}

static int cpu_copy(const vram_rec_t *r) {
    if (r->dir == VRAM_TO_RAM)
        return cpu_read(r->ram, r->vram, r->bytes, r->caller);
    return cpu_write(r->ram, r->vram, r->bytes, r->caller);
}

/* Between scenes: every waiting CPU copy is written into video memory. */
static void pending_run(void) {
    if (!scene_closed())
        return;
    for (unsigned i = 0; i < VRAM_RECS; i++) {
        vram_rec_t *r = &recs[i];
        if (!r->used || !r->pending)
            continue;
        const int wrote = cpu_copy(r);
        r->pending = 0;
        r->done = wrote == CPU_WRITTEN ? 1 : -1;
    }
}

static unsigned pending_count(void) {
    unsigned n = 0;
    for (unsigned i = 0; i < VRAM_RECS; i++)
        if (recs[i].used && recs[i].pending)
            n++;
    return n;
}

/* The job's copy has ended: its state, its RAM freed, its record back. */
static void job_close(vram_job_t *job) {
    vram_rec_t *r = &recs[job->rec];
    job->state = r->done > 0 ? VRAM_JOB_DONE : VRAM_JOB_FAILED;
    job->own = NULL;
    job->rec = VRAM_NO_REC;
    rec_free(r);
}

/* The records whose copies ended with no job left to read them: their RAM and held blocks
   go back. */
void vram_job_pump(void) {
    pending_run();
    vram_watch_tick();
    for (unsigned i = 0; i < VRAM_RECS; i++)
        if (recs[i].used && !recs[i].job && rec_ended(&recs[i]))
            rec_free(&recs[i]);
}

/* Between scenes: every waiting copy is written. 1 when none is left. */
static int copies_drain(void) {
    pending_run();
    vram_job_pump();
    return pending_count() == 0u;
}

/* The start of a load, before its first file opens (and at every loading screen call). */
void vram_load_begin(void) {
    vram_watch_disarm();
}

/* The first frame of play. */
void vram_load_release(void) {
    vram_watch_arm();
}

/* One row a load: a waiting copy asked for inside a frame, which it refuses. */
static void inside_row(void *caller) {
    if (inside_said)
        return;
    inside_said = 1;
    printf("VRAM COPY: a waiting copy was asked for inside a frame (from %p)\n", caller);
}

/* VRAM_COPY_DONE, BUSY (inside a frame) or FAILED. The CPU writes the copy before it
   returns, so the caller may then free or reuse its source and its block. */
int vram_copy(pvr_ptr_t vram, const void *src, uint32_t bytes) {
    if (!vram || !sh4der_pvrx_dma_ok(src, bytes))
        return VRAM_COPY_FAILED;
    if (!scene_closed()) {
        inside_row(__builtin_return_address(0));
        return VRAM_COPY_BUSY;   /* a frame is being drawn: the store queue is the TA's */
    }
    const int wrote = cpu_write(src, vram, bytes, __builtin_return_address(0));
    return wrote == CPU_WRITTEN ? VRAM_COPY_DONE : VRAM_COPY_FAILED;
}

static int job_start(vram_job_t *job, int dir, pvr_ptr_t vram, void *ram, uint32_t bytes,
                     void *own, void *caller) {
    if (vram_job_poll(job) == VRAM_JOB_RUNNING)
        return VRAM_COPY_BUSY;   /* still waiting: its state stays */
    job->state = VRAM_JOB_IDLE;
    if (!vram || !sh4der_pvrx_dma_ok(ram, bytes))
        return VRAM_COPY_FAILED;
    vram_job_pump();
    vram_rec_t *r = rec_take();
    if (!r)
        return VRAM_COPY_BUSY;
    rec_defer(r, dir, vram, ram, bytes, caller);
    r->job = job;
    r->own = own;
    job->vram = vram;
    job->own = own;
    job->rec = (uint8_t)(r - recs);
    job->state = VRAM_JOB_RUNNING;
    return VRAM_COPY_RUNNING;
}

/* A swap, either way, written by the CPU at the next gap between scenes. */
int vram_job_start_dir(vram_job_t *job, int dir, pvr_ptr_t vram, void *ram, uint32_t bytes,
                       void *own) {
    return job_start(job, dir, vram, ram, bytes, own, __builtin_return_address(0));
}

/* A lazy load into video memory, written by the CPU at the next gap between scenes. */
int vram_job_start_lazy(vram_job_t *job, pvr_ptr_t vram, const void *src, uint32_t bytes,
                        void *own) {
    return job_start(job, VRAM_TO_VIDEO, vram, (void *)src, bytes, own,
                     __builtin_return_address(0));
}

/* VRAM_COPY_RUNNING: waiting for the next gap between scenes, and own now belongs to the
   job. VRAM_COPY_BUSY or VRAM_COPY_FAILED: nothing queued, own stays the caller's. */
int vram_job_start(vram_job_t *job, pvr_ptr_t vram, const void *src, uint32_t bytes,
                   void *own) {
    return job_start(job, VRAM_TO_VIDEO, vram, (void *)src, bytes, own,
                     __builtin_return_address(0));
}

/* The job's state: RUNNING, DONE or FAILED (IDLE: never started). */
int vram_job_poll(vram_job_t *job) {
    pending_run();
    if (job->state == VRAM_JOB_RUNNING && rec_ended(&recs[job->rec]))
        job_close(job);
    return job->state;
}

/* A CPU copy that has not run is dropped, not run: its source may be reused at once. */
static void job_drop_pending(vram_job_t *job) {
    if (job->state != VRAM_JOB_RUNNING || !recs[job->rec].pending)
        return;
    rec_free(&recs[job->rec]);
    job->rec = VRAM_NO_REC;
    job->own = NULL;
    job->state = VRAM_JOB_IDLE;
}

/* The job leaves RUNNING. Between scenes the waiting copies are written first; inside a
   scene the copy is left waiting: its record frees its RAM, and holds its block if the
   caller frees it, until the copy has run. */
void vram_job_cancel(vram_job_t *job) {
    job_drop_pending(job);
    if (vram_job_poll(job) == VRAM_JOB_RUNNING && scene_closed())
        copies_drain();
    if (vram_job_poll(job) == VRAM_JOB_RUNNING) {
        recs[job->rec].job = NULL;
        job->rec = VRAM_NO_REC;
        job->own = NULL;
    }
    job->state = VRAM_JOB_IDLE;
}

/* Between scenes, before VRAM is reused wholesale: every waiting copy is written. */
void vram_job_stop(void) {
    copies_drain();
}

/* Copies waiting for the gap between two scenes. */
unsigned vram_pending(void) {
    return pending_count();
}

/* The caller of the first waiting copy, or NULL (serial rows). */
void *vram_pending_caller(void) {
    for (unsigned i = 0; i < VRAM_RECS; i++)
        if (recs[i].used && recs[i].pending)
            return recs[i].caller;
    return NULL;
}

/* A record is free for one more copy, and fewer than VRAM_MAX_WAITING copies wait. */
static int rec_available(void) {
    if (pending_count() >= VRAM_MAX_WAITING)
        return 0;
    for (unsigned i = 0; i < VRAM_RECS; i++)
        if (!recs[i].used)
            return 1;
    return 0;
}

/* 1 when another copy can be started. CPU copies need no channel: waiting ones do not block it. */
int vram_channel_free(void) {
    vram_job_pump();
    return rec_available();
}

#ifdef _arch_dreamcast
/* Right after pvr_init the pool is empty: its first block is the pool's first address. */
static void pool_find(void) {
    pvr_ptr_t first = pvr_mem_malloc(POOL_PROBE_BYTES);
    if (!first) {
        vram_copy_pool(0, 0);
        return;
    }
    alloc_vram_free_row(first, 0);   /* the allocation ledger saw the probe taken */
    vram_live_remove(first);
    __real_pvr_mem_free(first);
    vram_copy_pool((uintptr_t)first, (uintptr_t)PVR_RAM_INT_TOP);
}
#else
static void pool_find(void) {
}
#endif

/* After pvr_init. Nothing may allocate video memory between pvr_init and this call: the
   pool's first address is found here. */
void vram_dma_on(void) {
    vram_live_reset();
    crash_pvr_start();
    pool_find();
    range_said = 0;
    inside_said = 0;
    if (table_full)
        printf("VRAM COPY: %lu copy refusals (no free record) since the last PVR start\n",
               (unsigned long)table_full);
    table_full = 0;
}

/* Before pvr_shutdown: every waiting copy fails. A failed copy's record frees its RAM and
   its held block. */
void vram_dma_off(void) {
    crash_pvr_stop();
    for (unsigned i = 0; i < VRAM_RECS; i++) {
        vram_rec_t *r = &recs[i];
        if (!r->used)
            continue;
        if (r->pending) {
            r->pending = 0;
            r->done = -1;
        }
        if (r->job)
            job_close(r->job);
        else
            rec_free(r);
    }
}
