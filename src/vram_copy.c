/* Copies between RAM and video memory through the SH4DER-PVR DMA queue: the waiting copy
   and the background jobs (vram_copy.h). Each queued copy has a record here; the queue
   writes its end into the record's done flag from the DMA's end interrupt. A block that a
   copy not yet ended still uses is never given back: the pvr_mem_free wrap holds it, and the
   record frees it once the copy has ended. */
#include <stdio.h>
#include <stdlib.h>
#include <malloc.h>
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
#define VRAM_LIMIT_US 4000000u        /* every wait ends by here: before the 8 s hang page */
#define VRAM_RELEASE_ROW_US 3000000u  /* a PVR stop this late prints that the channel is busy */
#define GD_WAITED_US 1000u            /* a GD-ROM read that waited this long for a copy counts */
#define GD_GIVE_UP_US 2000000u        /* a copy that keeps the channel this long fails the read */
#define GD_GIVE_UP_ROWS 4u            /* rows a load for a failed read; the count goes on */

typedef struct {
    vram_job_t *job;                  /* NULL: a waiting copy, or a job cancelled early */
    void *own;                        /* freed once the copy has ended */
    pvr_ptr_t vram;                   /* where in video memory the copy writes or reads */
    pvr_ptr_t block;                  /* the allocated block that address lies in */
    const void *ram;                  /* the RAM side of the copy */
    uint32_t bytes;                   /* its length */
    volatile int32_t done;            /* the queue's flag: 0 queued, 1 copied, -1 failed */
    uint8_t used;
    uint8_t held;                     /* its block was freed early: freed at the copy's end */
} vram_rec_t;

static vram_rec_t recs[VRAM_RECS];
static uint8_t late_said;             /* one late-copy row a load */
static uint8_t inside_said;           /* one row a load for a waiting copy inside a frame */
/* GD-ROM reads and PVR DMA copies both run on the SH-4's DMA channel 0 (Holly's DDT
   requests); one beside the other can leave the GD-ROM read waiting for good. A GD-ROM read
   shuts the queue's gate (sh4der_dmaq_pause) and runs once the channel is idle. */
static uint32_t gd_waits;             /* reads that waited for a running copy, this load */
static uint32_t gd_wait_us;           /* their wait, this load */
static uint32_t gd_give_ups;          /* reads failed: a copy kept the channel, this load */
static uint32_t table_full;           /* refusals since the last PVR start for want of a free
                                         record: a copy tried each frame counts each time */

/* What the queue last did, for the hang page and the stuck rows (vram_snapshot). */
typedef struct {
    uint32_t op;                      /* VRAM_OP_*: the last call into this module */
    uint32_t vram;                    /* its video memory address, 0 when it has none */
    uint32_t ram;                     /* its RAM address, 0 when it has none */
    uint32_t bytes;                   /* its length */
    uint32_t stuck;                   /* waits that ran out of time since the last PVR start */
    uint8_t on;                       /* the queue owns the channel */
    uint8_t draining;                 /* a drain is waiting */
    uint8_t stuck_said;               /* one stuck row a load */
    uint8_t kept_said;                /* one kept-buffer row a load */
} vram_last_t;
static vram_last_t last;

void __real_pvr_mem_free(pvr_ptr_t p);
void alloc_vram_free_row(void *p, void *caller);

static void note(uint32_t op, const void *vram, const void *ram, uint32_t bytes) {
    last.op = op;
    last.vram = (uint32_t)(uintptr_t)vram;
    last.ram = (uint32_t)(uintptr_t)ram;
    last.bytes = bytes;
}

static uint32_t queue_state(const sh4der_dmaq_t *q) {
    if (!last.on)
        return VRAM_Q_OFF;
    if (q->halted)
        return VRAM_Q_HALTED;
    if (last.draining)
        return VRAM_Q_DRAINING;
    if (q->pauses)
        return VRAM_Q_PAUSED;
    return VRAM_Q_ON;
}

/* Plain words only: the hang page reads this inside an interrupt. */
void vram_snapshot(vram_snapshot_t *out) {
    const sh4der_dmaq_t *q = sh4der_dmaq_state();
    out->state = queue_state(q);
    out->op = last.op;
    out->vram = last.vram;
    out->ram = last.ram;
    out->bytes = last.bytes;
    out->pending = q->pushed - q->finished;
    out->pauses = q->pauses;
    out->stuck = last.stuck;
}

/* A wait gave up after waited_us (0: it could not wait, inside a frame): one row a load
   names the queue, and the page keeps the same words. */
static void stuck_row(const char *what, uint64_t waited_us) {
    last.stuck++;
    if (last.stuck_said)
        return;
    last.stuck_said = 1;
    vram_snapshot_t v;
    vram_snapshot(&v);
    printf("VRAM COPY: %s did not end after %lu ms: state %lu, op %lu, %lu queued, "
           "%lu pauses, %lu B, vram %08lx, ram %08lx\n", what,
           (unsigned long)(waited_us / 1000u), (unsigned long)v.state,
           (unsigned long)v.op, (unsigned long)v.pending, (unsigned long)v.pauses,
           (unsigned long)v.bytes, (unsigned long)v.vram, (unsigned long)v.ram);
}

static uint64_t elapsed_us(uint64_t since) {
    return timer_us_gettime64() - since;
}

static vram_rec_t *rec_take(void) {
    for (unsigned i = 0; i < VRAM_RECS; i++) {
        if (recs[i].used)
            continue;
        recs[i].used = 1;
        recs[i].held = 0;
        recs[i].job = NULL;
        recs[i].own = NULL;
        recs[i].vram = NULL;
        recs[i].block = NULL;
        recs[i].ram = NULL;
        recs[i].bytes = 0;
        recs[i].done = 0;
        return &recs[i];
    }
    table_full++;
    return NULL;
}

static void rec_free(vram_rec_t *r) {
    free(r->own);
    if (r->held)
        __real_pvr_mem_free(r->block);
    r->own = NULL;
    r->job = NULL;
    r->held = 0;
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

/* The live record whose copy uses this block, anywhere inside it, or NULL. */
static vram_rec_t *rec_using(pvr_ptr_t p) {
    for (unsigned i = 0; i < VRAM_RECS; i++) {
        vram_rec_t *r = &recs[i];
        if (r->used && !r->held && r->block == p && !rec_ended(r))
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

/* The copy into the queue, at vram inside block. VRAM_COPY_RUNNING, or BUSY / FAILED with
   the record freed (its own not taken). */
static int rec_push(vram_rec_t *r, int dir, pvr_ptr_t block, pvr_ptr_t vram, void *ram,
                    uint32_t bytes) {
    sh4der_dmaq_job_t j = { 0 };
    j.dir = dir == VRAM_TO_RAM ? SH4DER_DMAQ_DOWN : SH4DER_DMAQ_UP;
    j.vram = (uint32_t)(uintptr_t)vram;
    j.ram = ram;
    j.bytes = bytes;
    j.area = SH4DER_PVRX_AREA_64;
    j.done = &r->done;
    r->vram = vram;
    r->block = block;
    r->ram = ram;
    r->bytes = bytes;
    const int t = sh4der_dmaq_push(&j);
    if (t >= 0)
        return VRAM_COPY_RUNNING;
    r->used = 0;
    if (t == SH4DER_DMAQ_FULL)
        return VRAM_COPY_BUSY;
    return VRAM_COPY_FAILED;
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
    for (unsigned i = 0; i < VRAM_RECS; i++)
        if (recs[i].used && !recs[i].job && rec_ended(&recs[i]))
            rec_free(&recs[i]);
}

/* 1 between a scene's finish and the next begin. */
static int scene_closed(void) {
    return !sh4der_pvrx_guard()->open;
}

/* 1 when a drain's last wait left nothing running: the queue empty, or off and its channel
   idle (a halted queue has failed its jobs). */
static int drain_ended(int got) {
    if (got == 0)
        return 1;
    return got == SH4DER_DMAQ_OFF && !sh4der_pvrx_vram_download_busy();
}

/* 1 when a drain should wait on: the queue timed out, or a GD-ROM read on another thread
   holds the gate shut between scenes. */
static int drain_retry(int got) {
    if (got == -1)
        return 1;
    return got == SH4DER_DMAQ_MISUSE && scene_closed();
}

/* Waits until every queued copy has ended: 1 when the queue is empty. 0 after VRAM_LIMIT_US,
   or at once when called inside a scene: the caller then keeps every buffer a copy may
   still use. */
static int queue_drain(void) {
    const uint64_t start = timer_us_gettime64();
    note(VRAM_OP_DRAIN, NULL, NULL, 0);
    last.draining = 1;
    int got = sh4der_dmaq_wait(VRAM_WAIT_US);
    while (drain_retry(got) && elapsed_us(start) < VRAM_LIMIT_US) {
        if (got != -1)
            thd_sleep(VRAM_IDLE_POLL_MS);
        got = sh4der_dmaq_wait(VRAM_WAIT_US);
    }
    last.draining = 0;
    vram_job_pump();
    if (drain_ended(got))
        return 1;
    stuck_row("the queue", elapsed_us(start));
    return 0;
}

/* Between scenes: waits until the record's copy has ended, at most VRAM_LIMIT_US. A halted
   queue fails the copy at once; the channel is then read until it goes idle. 1 ended, 0 not:
   the copy may still run, so the caller must not free or reuse what it reads or writes. */
static int rec_wait(const vram_rec_t *r) {
    const uint64_t start = timer_us_gettime64();
    while (!rec_ended(r)) {
        if (elapsed_us(start) >= VRAM_LIMIT_US) {
            stuck_row("a copy", elapsed_us(start));
            return 0;
        }
        if (sh4der_dmaq_wait(VRAM_WAIT_US) != 0)
            thd_sleep(VRAM_IDLE_POLL_MS);
    }
    return 1;
}

/* One row a load: a waiting copy asked for inside a frame, which it refuses. */
static void inside_row(void *caller) {
    if (inside_said)
        return;
    inside_said = 1;
    printf("VRAM COPY: a waiting copy was asked for inside a frame (from %p)\n", caller);
}

/* VRAM_COPY_DONE, BUSY (inside a frame, or the queue full), FAILED, or STUCK (the copy did
   not end in time). After DONE or FAILED the copy has ended or never started, so the caller
   may free or reuse its source and its block. After STUCK it must not: the record keeps the
   copy and holds the block against a free, and a source freed with vram_free is kept until
   the copy ends. The block is the pvr_mem_malloc pointer the copy lands in, offset bytes
   into it: the record holds the whole block, so a free of it waits for the copy. */
int vram_copy_part(pvr_ptr_t block, uint32_t offset, const void *src, uint32_t bytes) {
    if (!block || !sh4der_pvrx_dma_ok(src, bytes))
        return VRAM_COPY_FAILED;
    if (!scene_closed()) {
        inside_row(__builtin_return_address(0));
        return VRAM_COPY_BUSY;   /* inside a frame the copy could not be waited for */
    }
    vram_job_pump();
    vram_rec_t *r = rec_take();
    if (!r)
        return VRAM_COPY_BUSY;
    const pvr_ptr_t vram = (pvr_ptr_t)((uint8_t *)block + offset);
    const int got = rec_push(r, VRAM_TO_VIDEO, block, vram, (void *)src, bytes);
    if (got != VRAM_COPY_RUNNING)
        return got;
    note(VRAM_OP_COPY, vram, src, bytes);
    if (!rec_wait(r))
        return VRAM_COPY_STUCK;
    const int copied = r->done > 0;
    rec_free(r);
    return copied ? VRAM_COPY_DONE : VRAM_COPY_FAILED;
}

int vram_copy(pvr_ptr_t vram, const void *src, uint32_t bytes) {
    return vram_copy_part(vram, 0u, src, bytes);
}

/* 1 when the byte ranges [a, a + an) and [b, b + bn) share a byte. */
static int overlaps(const uint8_t *a, size_t an, const uint8_t *b, size_t bn) {
    return a < b + bn && b < a + an;
}

/* The live copy that reads or writes inside this buffer, or NULL. */
static vram_rec_t *rec_in_buffer(const void *p, size_t extent) {
    for (unsigned i = 0; i < VRAM_RECS; i++) {
        vram_rec_t *r = &recs[i];
        if (r->used && r->ram && !rec_ended(r) &&
            overlaps(p, extent, r->ram, r->bytes))
            return r;
    }
    return NULL;
}

/* free(p) for a heap buffer (malloc or memalign, never a static or arena one) that a DMA
   copy may use. A copy that has not ended (a late or stuck copy, or a job cancelled inside
   a frame) takes the buffer, and its record frees it when the copy ends. A record that
   already owns another buffer cannot take this one: it is kept for good, one row a load.
   Returns 1 when the buffer was freed now, 0 when a copy keeps it. */
int vram_free(void *p) {
    if (!p)
        return 0;
    vram_rec_t *r = rec_in_buffer(p, malloc_usable_size(p));
    if (!r) {
        free(p);
        return 1;
    }
    if (r->own == p)
        return 0;
    if (!r->own) {
        r->own = p;
        return 0;
    }
    if (!last.kept_said)
        printf("VRAM COPY: a buffer is kept for a copy that has not ended\n");
    last.kept_said = 1;
    return 0;
}

/* A job's copy at offset bytes into block: the record holds the block, so a free of it
   waits for the copy's end wherever in the block the copy lands. */
static int job_start(vram_job_t *job, int dir, pvr_ptr_t block, uint32_t offset, void *ram,
                     uint32_t bytes, void *own) {
    if (vram_job_poll(job) == VRAM_JOB_RUNNING)
        return VRAM_COPY_BUSY;   /* still queued: its state stays */
    job->state = VRAM_JOB_IDLE;
    if (!block || !sh4der_pvrx_dma_ok(ram, bytes))
        return VRAM_COPY_FAILED;
    vram_job_pump();
    vram_rec_t *r = rec_take();
    if (!r)
        return VRAM_COPY_BUSY;
    const pvr_ptr_t vram = (pvr_ptr_t)((uint8_t *)block + offset);
    const int got = rec_push(r, dir, block, vram, ram, bytes);
    if (got != VRAM_COPY_RUNNING)
        return got;
    note(VRAM_OP_JOB_START, vram, ram, bytes);
    r->job = job;
    r->own = own;
    job->vram = vram;
    job->own = own;
    job->rec = (uint8_t)(r - recs);
    job->state = VRAM_JOB_RUNNING;
    return VRAM_COPY_RUNNING;
}

int vram_job_start_dir(vram_job_t *job, int dir, pvr_ptr_t vram, void *ram, uint32_t bytes,
                       void *own) {
    return job_start(job, dir, vram, 0u, ram, bytes, own);
}

/* VRAM_COPY_RUNNING: queued, and own now belongs to the job. VRAM_COPY_BUSY or
   VRAM_COPY_FAILED: nothing queued, own stays the caller's. */
int vram_job_start(vram_job_t *job, pvr_ptr_t vram, const void *src, uint32_t bytes,
                   void *own) {
    return job_start(job, VRAM_TO_VIDEO, vram, 0u, (void *)src, bytes, own);
}

int vram_job_start_part(vram_job_t *job, pvr_ptr_t block, uint32_t offset, const void *src,
                        uint32_t bytes, void *own) {
    return job_start(job, VRAM_TO_VIDEO, block, offset, (void *)src, bytes, own);
}

/* The job's state: RUNNING, DONE or FAILED (IDLE: never started). */
int vram_job_poll(vram_job_t *job) {
    if (job->state == VRAM_JOB_RUNNING && rec_ended(&recs[job->rec]))
        job_close(job);
    return job->state;
}

/* The job leaves RUNNING. Between scenes the queue is let empty first; inside a scene (or
   when the queue stopped) the copy is left to run: its record frees its RAM, and holds its
   block if the caller frees it, until the copy ends. */
void vram_job_cancel(vram_job_t *job) {
    note(VRAM_OP_JOB_CANCEL, job->vram, NULL, 0);
    if (vram_job_poll(job) == VRAM_JOB_RUNNING && scene_closed())
        queue_drain();
    if (vram_job_poll(job) == VRAM_JOB_RUNNING) {
        recs[job->rec].job = NULL;
        job->rec = VRAM_NO_REC;
        job->own = NULL;
    }
    job->state = VRAM_JOB_IDLE;
}

/* Between scenes, before VRAM is reused wholesale: every queued copy ends. 1 when the queue
   is empty; 0 when it is not (a copy may still run: keep its RAM and VRAM). */
int vram_job_stop(void) {
    return queue_drain();
}

/* 1 when no copy is queued or under way. */
int vram_channel_free(void) {
    vram_job_pump();
    return sh4der_dmaq_pending() == 0u;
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
    last.stuck = 0;
    last.stuck_said = 0;
    last.kept_said = 0;
    gd_row();
    if (table_full)
        printf("VRAM COPY: %lu copy refusals (no free record) since the last PVR start\n",
               (unsigned long)table_full);
    table_full = 0;
    note(VRAM_OP_INIT, NULL, NULL, 0);
    last.on = sh4der_dmaq_init() != 0;
    if (!last.on)
        printf("VRAM COPY: the DMA queue did not start (a copy was running)\n");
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
    r->used = 0;
}

/* Waits until the queue gives the channel back: the first call waits for the running piece,
   a later one only reads the channel. The PVR and the copies' memory must stay until it
   returns, so a channel that never goes idle is not given up: after VRAM_RELEASE_ROW_US a
   row names it, and the hang page the watch draws shows the state (vram_snapshot). */
static void dmaq_release(void) {
    const uint64_t start = timer_us_gettime64();
    int said = 0;
    note(VRAM_OP_RELEASE, NULL, NULL, 0);
    while (!sh4der_dmaq_shutdown()) {
        thd_sleep(VRAM_IDLE_POLL_MS);
        if (!said && elapsed_us(start) >= VRAM_RELEASE_ROW_US) {
            said = 1;
            last.stuck++;
            printf("VRAM DMA: the channel is still busy %u s into the PVR stop\n",
                   VRAM_RELEASE_ROW_US / 1000000u);
        }
    }
    last.on = 0;
}

/* Before pvr_shutdown: the running piece ends, every queued copy fails, the channel goes
   back. A failed copy's record frees its RAM and its held block. */
void vram_dma_off(void) {
    dmaq_release();
    for (unsigned i = 0; i < VRAM_RECS; i++) {
        vram_rec_t *r = &recs[i];
        if (!r->used)
            continue;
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
   vram_gd_read_end. 0: read now. -1: a copy kept the channel GD_GIVE_UP_US; do not read and
   do not call vram_gd_read_end. */
int vram_gd_read_begin(void) {
    const uint64_t t0 = timer_us_gettime64();
    note(VRAM_OP_GD_PAUSE, NULL, NULL, 0);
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
    note(VRAM_OP_GD_RESUME, NULL, NULL, 0);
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
