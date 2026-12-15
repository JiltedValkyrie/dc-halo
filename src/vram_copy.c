/* Copies between RAM and video memory (vram_copy.h). An ordinary copy is written by the
   CPU between two scenes (KOS pvr_txr_load); only a lazy load in play goes through the
   SH4DER-PVR DMA queue. Each background copy has a record here; the queue writes its end
   into the record's done flag from the DMA's end interrupt, and a CPU copy sets it when it
   has run. A block that a copy not yet ended still uses is never given back: the
   pvr_mem_free wrap holds it, and the record frees it once the copy has ended. */
#include <stdio.h>
#include <stdlib.h>
#include <kos/thread.h>
#include <arch/timer.h>
#include "vram_copy.h"
#include "gd_read.h"
#include "sh4der_dmaq.h"
#include "dce_mem.h"
#ifdef _arch_dreamcast
#include <dc/cdrom.h>
#endif

#define VRAM_RECS 20u                 /* copies queued or ended and not yet read: the queue's
                                         16, and the ended ones a frame reads late */
#define VRAM_NO_REC 0xFFu
#define VRAM_WAIT_US 500000u          /* one wait for the queue to empty */
#define VRAM_IDLE_POLL_MS 1           /* a halted queue: the channel read again after this */
#define VRAM_HANG_ROW_US 3000000u     /* a waiting copy this late prints which one it is */
#define GD_WAITED_US 1000u            /* a GD-ROM read that waited this long for a copy counts */
#define GD_GIVE_UP_US 2000000u        /* a copy that keeps the channel this long fails the read */
#define GD_GIVE_UP_ROWS 4u            /* rows a load for a failed read; the count goes on */

typedef struct {
    vram_job_t *job;                  /* NULL: a waiting copy, or a job cancelled early */
    void *own;                        /* freed once the copy has ended */
    pvr_ptr_t vram;                   /* the block the copy writes into or reads from */
    const void *src;                  /* a CPU copy's source, until it runs */
    uint32_t bytes;                   /* a CPU copy's length */
    volatile int32_t done;            /* the queue's flag: 0 queued, 1 copied, -1 failed */
    uint8_t used;
    uint8_t pending;                  /* a CPU copy waiting for the next gap between scenes */
    uint8_t held;                     /* its block was freed early: freed at the copy's end */
} vram_rec_t;

static vram_rec_t recs[VRAM_RECS];
static uint8_t late_said;             /* one late-copy row a load */
static uint8_t inside_said;           /* one row a load for a waiting copy inside a frame */
/* GD-ROM reads and PVR DMA copies both run on the SH-4's DMA channel 0 (Holly's DDT
   requests); one beside the other can leave the GD-ROM read waiting for good. A GD-ROM read
   shuts the queue's gate (sh4der_dmaq_pause) and runs once the channel is idle. A disc read
   and a CPU copy never wait for each other. */
static uint32_t gd_waits;             /* reads that waited for a running copy, this load */
static uint32_t gd_wait_us;           /* their wait, this load */
static uint32_t gd_give_ups;          /* reads failed: a copy kept the channel, this load */
static uint32_t table_full;           /* refusals since the last PVR start for want of a free
                                         record: a copy tried each frame counts each time */
static uint8_t load_held;             /* 1 from a load's start to the first play frame */
static uint8_t hold_paused;           /* 1 while the load holds the queue's gate shut */
static uint8_t hold_said;             /* one row a load: a loading screen call inside a scene */
static uint8_t hold_gave_up;          /* one row a load: the hold waited GD_GIVE_UP_US in vain */

void __real_pvr_mem_free(pvr_ptr_t p);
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
        recs[i].src = NULL;
        recs[i].bytes = 0;
        recs[i].pending = 0;
        recs[i].done = 0;
        return &recs[i];
    }
    table_full++;
    return NULL;
}

static void rec_free(vram_rec_t *r) {
    free(r->own);
    if (r->held)
        __real_pvr_mem_free(r->vram);
    r->own = NULL;
    r->job = NULL;
    r->held = 0;
    r->pending = 0;
    r->used = 0;
}

/* A halted queue fails the copy it was running while the DMA may still move it: a failed
   copy has ended only once the channel reads idle. */
static int rec_ended(const vram_rec_t *r) {
    if (r->done > 0)
        return 1;
    return r->done < 0 && !sh4der_pvrx_vram_download_busy();
}

/* One row a load when the PVR stops under a copy that has not ended. */
static void late_row(void) {
    if (late_said)
        return;
    late_said = 1;
    printf("VRAM COPY: a copy had not ended at the PVR stop (%u queued)\n",
           sh4der_dmaq_pending());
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
    __real_pvr_mem_free(p);
}

/* The copy into the queue. VRAM_COPY_RUNNING, or BUSY / FAILED with the record freed (its
   own not taken). */
static int rec_push(vram_rec_t *r, int dir, pvr_ptr_t vram, void *ram, uint32_t bytes) {
    sh4der_dmaq_job_t j = { 0 };
    j.dir = dir == VRAM_TO_RAM ? SH4DER_DMAQ_DOWN : SH4DER_DMAQ_UP;
    j.vram = (uint32_t)(uintptr_t)vram;
    j.ram = ram;
    j.bytes = bytes;
    j.area = SH4DER_PVRX_AREA_64;
    j.done = &r->done;
    r->vram = vram;
    const int t = sh4der_dmaq_push(&j);
    if (t >= 0)
        return VRAM_COPY_RUNNING;
    r->used = 0;
    if (t == SH4DER_DMAQ_FULL)
        return VRAM_COPY_BUSY;
    return VRAM_COPY_FAILED;
}

/* An ordinary copy: written by the CPU at the next gap between scenes (pending_run). */
static int rec_defer(vram_rec_t *r, pvr_ptr_t vram, const void *src, uint32_t bytes) {
    r->vram = vram;
    r->src = src;
    r->bytes = bytes;
    r->pending = 1;
    return VRAM_COPY_RUNNING;
}

/* 1 between a scene's finish and the next begin. */
static int scene_closed(void) {
    return !sh4der_pvrx_guard()->open;
}

/* 1 when no lazy load is queued or running. A disc read does not matter: a CPU copy never
   waits for one. The load's own pause does not count either: it keeps the queued copies
   from starting, so none can run. */
static int bus_quiet(void) {
    if (sh4der_dmaq_pending() == 0u)
        return 1;
    return hold_paused && sh4der_dmaq_state()->pauses == 1u;
}

/* One CPU write into video memory, only when no queue copy is queued or running. 1 when
   written. */
static int cpu_write(const void *src, pvr_ptr_t vram, uint32_t bytes) {
    if (!bus_quiet())
        return 0;
    pvr_txr_load(src, vram, bytes);
    return 1;
}

/* Between scenes, until no lazy load is queued or running. */
static void bus_wait(void) {
    while (!bus_quiet()) {
        if (sh4der_dmaq_wait(VRAM_WAIT_US) != 0)
            thd_sleep(VRAM_IDLE_POLL_MS);
    }
}

/* One row a load: the load's wait for the queue gave up. */
static void hold_give_up_row(const char *what) {
    if (hold_gave_up)
        return;
    hold_gave_up = 1;
    printf("VRAM COPY: the load gave up %s after %u s (%u copies queued)\n",
           what, GD_GIVE_UP_US / 1000000u, sh4der_dmaq_pending());
}

/* Between scenes, until nothing is queued or running, for at most GD_GIVE_UP_US. A disc read
   in progress holds the gate: the wait goes on until it has ended. The load's own pause is
   not taken yet. */
static void queue_empty_wait(void) {
    const uint64_t t0 = timer_us_gettime64();
    while (sh4der_dmaq_pending() != 0u) {
        if (timer_us_gettime64() - t0 >= GD_GIVE_UP_US) {
            hold_give_up_row("waiting for the queue to empty");
            return;
        }
        if (sh4der_dmaq_wait(VRAM_WAIT_US) != 0)
            thd_sleep(VRAM_IDLE_POLL_MS);
    }
}

/* Between scenes: every waiting CPU copy is written into video memory, once the bus is quiet. */
static void pending_run(void) {
    if (!scene_closed())
        return;
    for (unsigned i = 0; i < VRAM_RECS; i++) {
        vram_rec_t *r = &recs[i];
        if (!r->used || !r->pending)
            continue;
        if (!cpu_write(r->src, r->vram, r->bytes))
            return;
        r->pending = 0;
        r->done = 1;
    }
}

static unsigned pending_count(void) {
    unsigned n = 0;
    for (unsigned i = 0; i < VRAM_RECS; i++)
        if (recs[i].used && recs[i].pending)
            n++;
    return n;
}

/* The load shuts the queue's gate: nothing queued starts, not at a scene's finish either. */
static void hold_pause(void) {
    if (hold_paused)
        return;
    const uint64_t t0 = timer_us_gettime64();
    while (!sh4der_dmaq_pause()) {
        if (timer_us_gettime64() - t0 >= GD_GIVE_UP_US) {
            hold_give_up_row("shutting the queue's gate");
            return;   /* the gate stays as it is; no lazy load starts until the release */
        }
        thd_sleep(VRAM_IDLE_POLL_MS);
    }
    hold_paused = 1;
}

static void hold_resume(void) {
    if (!hold_paused)
        return;
    hold_paused = 0;
    (void)sh4der_dmaq_resume();
}

/* A lazy load waits while a load is under way, and while a CPU copy waits for the bus. */
static int lazy_blocked(void) {
    return load_held || pending_count() != 0u;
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
    for (unsigned i = 0; i < VRAM_RECS; i++)
        if (recs[i].used && !recs[i].job && rec_ended(&recs[i]))
            rec_free(&recs[i]);
}

/* Between scenes: every queued copy ends. 1 when the queue is empty. A GD-ROM read on
   another thread holds the gate shut: the wait starts once it has returned. While a load
   holds the gate, nothing is waited for and no copy is let run: the queued ones wait for
   the release. */
static int queue_drain(void) {
    pending_run();
    if (hold_paused) {   /* a load keeps the gate shut: queued copies wait for the release */
        vram_job_pump();
        return sh4der_dmaq_pending() == 0u;
    }
    int got = sh4der_dmaq_wait(VRAM_WAIT_US);
    while (got == SH4DER_DMAQ_MISUSE && scene_closed()) {
        thd_sleep(VRAM_IDLE_POLL_MS);
        got = sh4der_dmaq_wait(VRAM_WAIT_US);
    }
    vram_job_pump();
    return got == 0;
}

/* The start of a load, before its first file opens (and at every loading screen call): no
   lazy load starts and the queue's gate stays shut until vram_load_release. Between scenes
   the queue first runs empty. Inside a scene nothing can be waited for: one row says so, and
   the copies already queued stay queued until the release. */
void vram_load_begin(void) {
    if (load_held)
        return;
    load_held = 1;
    if (scene_closed()) {
        queue_empty_wait();
    } else if (!hold_said) {
        hold_said = 1;
        printf("VRAM COPY: a load began inside a scene (%u copies queued)\n",
               sh4der_dmaq_pending());
    }
    hold_pause();
}

/* The first frame of play: the gate opens and lazy loads may start again. */
void vram_load_release(void) {
    load_held = 0;
    hold_resume();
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
    do {
        bus_wait();
    } while (!cpu_write(src, vram, bytes));
    return VRAM_COPY_DONE;
}

/* How a job's copy is made. */
enum {
    BY_CPU,     /* written by the CPU between two scenes */
    BY_QUEUE    /* sent by the PVR DMA queue */
};

static int job_start(vram_job_t *job, int dir, pvr_ptr_t vram, void *ram, uint32_t bytes,
                     void *own, int how) {
    if (vram_job_poll(job) == VRAM_JOB_RUNNING)
        return VRAM_COPY_BUSY;   /* still queued: its state stays */
    if (how == BY_QUEUE && lazy_blocked())
        return VRAM_COPY_BUSY;   /* a load is under way, or a CPU copy waits for the bus */
    job->state = VRAM_JOB_IDLE;
    if (!vram || !sh4der_pvrx_dma_ok(ram, bytes))
        return VRAM_COPY_FAILED;
    vram_job_pump();
    vram_rec_t *r = rec_take();
    if (!r)
        return VRAM_COPY_BUSY;
    const int got = how == BY_QUEUE ? rec_push(r, dir, vram, ram, bytes)
                                    : rec_defer(r, vram, ram, bytes);
    if (got != VRAM_COPY_RUNNING)
        return got;
    r->job = job;
    r->own = own;
    job->vram = vram;
    job->own = own;
    job->rec = (uint8_t)(r - recs);
    job->state = VRAM_JOB_RUNNING;
    return VRAM_COPY_RUNNING;
}

/* A swap, either way, through the DMA queue. */
int vram_job_start_dir(vram_job_t *job, int dir, pvr_ptr_t vram, void *ram, uint32_t bytes,
                       void *own) {
    return job_start(job, dir, vram, ram, bytes, own, BY_QUEUE);
}

/* A lazy load into video memory through the DMA queue. */
int vram_job_start_lazy(vram_job_t *job, pvr_ptr_t vram, const void *src, uint32_t bytes,
                        void *own) {
    return job_start(job, VRAM_TO_VIDEO, vram, (void *)src, bytes, own, BY_QUEUE);
}

/* VRAM_COPY_RUNNING: waiting for the next gap between scenes, and own now belongs to the
   job. VRAM_COPY_BUSY or VRAM_COPY_FAILED: nothing queued, own stays the caller's. */
int vram_job_start(vram_job_t *job, pvr_ptr_t vram, const void *src, uint32_t bytes,
                   void *own) {
    return job_start(job, VRAM_TO_VIDEO, vram, (void *)src, bytes, own, BY_CPU);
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

/* The job leaves RUNNING. Between scenes the queue is let empty first; inside a scene (or
   when the queue stopped) the copy is left to run: its record frees its RAM, and holds its
   block if the caller frees it, until the copy ends. */
void vram_job_cancel(vram_job_t *job) {
    job_drop_pending(job);
    if (vram_job_poll(job) == VRAM_JOB_RUNNING && scene_closed())
        queue_drain();
    if (vram_job_poll(job) == VRAM_JOB_RUNNING) {
        recs[job->rec].job = NULL;
        job->rec = VRAM_NO_REC;
        job->own = NULL;
    }
    job->state = VRAM_JOB_IDLE;
}

/* Between scenes, before VRAM is reused wholesale: every queued copy ends. */
void vram_job_stop(void) {
    queue_drain();
}

/* 1 when no copy is queued or under way. */
int vram_channel_free(void) {
    vram_job_pump();
    return sh4der_dmaq_pending() == 0u && pending_count() == 0u;
}

/* Once a load: how often a GD-ROM read (music, sound and file reads, also those during
   play) waited for a running PVR copy, and how many a copy failed. */
static void gd_row(void) {
    if (!gd_waits && !gd_give_ups)
        return;
    printf("DISC DMA: %lu reads waited for PVR copies, %lu ms; %lu reads failed\n",
           (unsigned long)gd_waits, (unsigned long)(gd_wait_us / 1000u),
           (unsigned long)gd_give_ups);
    gd_waits = 0;
    gd_wait_us = 0;
    gd_give_ups = 0;
}

/* After pvr_init: the queue takes the channel and its end interrupt. */
void vram_dma_on(void) {
    late_said = 0;
    inside_said = 0;
    hold_said = 0;
    hold_gave_up = 0;
    gd_row();
    if (table_full)
        printf("VRAM COPY: %lu copy refusals (no free record) since the last PVR start\n",
               (unsigned long)table_full);
    table_full = 0;
    if (!sh4der_dmaq_init())
        printf("VRAM COPY: the DMA queue did not start (a copy was running)\n");
    if (load_held)
        hold_pause();   /* a load under way keeps the gate shut across a PVR restart */
}

/* A copy still running when the PVR stops: the pool its block came from is wiped, so the
   record lets go of it (its RAM stays allocated). */
static void rec_abandon(vram_rec_t *r) {
    late_row();
    if (r->job) {
        r->job->state = VRAM_JOB_FAILED;
        r->job->rec = VRAM_NO_REC;
        r->job->own = NULL;
    }
    r->own = NULL;
    r->job = NULL;
    r->held = 0;
    r->pending = 0;
    r->used = 0;
}

/* Waits, with no limit, until the queue gives the channel back: the first call waits for
   the running piece, a later one only reads the channel. The PVR and the copies' memory
   stay until it returns 1. */
static void dmaq_release(void) {
    const uint64_t start = timer_us_gettime64();
    int said = 0;
    while (!sh4der_dmaq_shutdown()) {
        thd_sleep(VRAM_IDLE_POLL_MS);
        if (!said && timer_us_gettime64() - start >= VRAM_HANG_ROW_US) {
            said = 1;
            printf("VRAM DMA: the channel is still busy %u s into the PVR stop\n",
                   VRAM_HANG_ROW_US / 1000000u);
        }
    }
}

/* Before pvr_shutdown: the running piece ends, every queued copy fails, the channel goes
   back. A failed copy's record frees its RAM and its held block. */
void vram_dma_off(void) {
    dmaq_release();
    hold_resume();   /* the queue keeps pauses over a restart: vram_dma_on takes this one again */
    for (unsigned i = 0; i < VRAM_RECS; i++) {
        vram_rec_t *r = &recs[i];
        if (!r->used)
            continue;
        if (r->pending) {
            r->pending = 0;
            r->done = -1;
        }
        if (!rec_ended(r))
            rec_abandon(r);
        else if (r->job)
            job_close(r->job);
        else
            rec_free(r);
    }
}

#ifdef _arch_dreamcast
/* A read a copy kept from the channel: a row for the first few a load, all in the count. */
static void gd_give_up_row(void) {
    gd_give_ups++;
    if (gd_give_ups > GD_GIVE_UP_ROWS)
        return;
    printf("DISC DMA: a PVR copy kept the channel %u s, the disc read fails\n",
           GD_GIVE_UP_US / 1000000u);
}

/* The queue's gate shuts and the running copy ends; a copy pushed meanwhile waits until
   vram_gd_read_end. A CPU copy in progress is not waited for. 0: read now. -1: a copy kept
   the channel GD_GIVE_UP_US; do not read and do not call vram_gd_read_end. */
int vram_gd_read_begin(void) {
    const uint64_t t0 = timer_us_gettime64();
    while (!sh4der_dmaq_pause()) {
        if (timer_us_gettime64() - t0 >= GD_GIVE_UP_US) {
            gd_give_up_row();
            return -1;
        }
        thd_sleep(VRAM_IDLE_POLL_MS);
    }
    const uint32_t waited = (uint32_t)(timer_us_gettime64() - t0);
    if (waited >= GD_WAITED_US) {
        gd_waits++;
        gd_wait_us += waited;
    }
    return 0;
}

void vram_gd_read_end(void) {
    (void)sh4der_dmaq_resume();
}

int __real_cdrom_read_sectors_ex(void *buffer, uint32_t sector, size_t cnt, bool dma);
int __wrap_cdrom_read_sectors_ex(void *buffer, uint32_t sector, size_t cnt, bool dma);
int __wrap_cdrom_read_sectors_ex(void *buffer, uint32_t sector, size_t cnt, bool dma) {
    if (vram_gd_read_begin())
        return ERR_TIMEOUT;   /* nothing was read */
    const int rv = __real_cdrom_read_sectors_ex(buffer, sector, cnt, dma);
    vram_gd_read_end();
    return rv;
}
#endif
