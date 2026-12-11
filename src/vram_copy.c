/* Copies from RAM to video memory by PVR DMA: the load's waiting copy and the background
   jobs (vram_copy.h). */
#include <stdlib.h>
#include <arch/timer.h>
#include "vram_copy.h"
#include "dce_mem.h"

#define VRAM_JOB_STUCK_US SH4DER_PVRX_DMA_US   /* a job still going after this is stopped */

uint8_t pvrx_owner_now;   /* the PVR-DMA channel's owner (pvrx_owner.h) */

static vram_job_t *job_now;   /* the job on the channel; NULL: none */

/* The job on the channel leaves it: its copy ended (DONE) or was stopped (FAILED). */
static void job_close(uint8_t state) {
    vram_job_t *job = job_now;
    sh4der_pvrx_vram_upload_end();
    pvrx_owner_give(PVRX_OWNER_COPY);
    free(job->own);
    job->own = NULL;
    job->state = state;
    job_now = NULL;
}

void vram_job_pump(void) {
    if (!job_now)
        return;
    if (!sh4der_pvrx_vram_upload_busy()) {
        job_close(VRAM_JOB_DONE);
        return;
    }
    if (timer_us_gettime64() - job_now->started_us > VRAM_JOB_STUCK_US)
        job_close(VRAM_JOB_FAILED);
}

/* At a load: the job on the channel, if any, is let finish (or stopped when stuck). */
static void job_wait(void) {
    while (job_now)
        vram_job_pump();
}

int vram_copy(pvr_ptr_t vram, const void *src, uint32_t bytes) {
    if (!vram || !sh4der_pvrx_dma_ok(src, bytes))
        return VRAM_COPY_FAILED;
    job_wait();
    if (!pvrx_owner_take(PVRX_OWNER_COPY))
        return VRAM_COPY_BUSY;
    const int done = sh4der_pvrx_vram_upload(vram, src, bytes, SH4DER_PVRX_AREA_64,
                                             SH4DER_PVRX_DMA_US);
    pvrx_owner_give(PVRX_OWNER_COPY);
    if (done < 0)
        return VRAM_COPY_FAILED;
    return VRAM_COPY_DONE;
}

/* VRAM_COPY_RUNNING: started, and own now belongs to the job. VRAM_COPY_BUSY or
   VRAM_COPY_FAILED: nothing started, own stays the caller's. */
int vram_job_start(vram_job_t *job, pvr_ptr_t vram, const void *src, uint32_t bytes,
                   void *own) {
    if (job == job_now)
        return VRAM_COPY_BUSY;   /* still running: its state stays */
    job->state = VRAM_JOB_IDLE;
    if (!vram || !sh4der_pvrx_dma_ok(src, bytes))
        return VRAM_COPY_FAILED;
    vram_job_pump();
    if (job_now || !pvrx_owner_take(PVRX_OWNER_COPY))
        return VRAM_COPY_BUSY;
    if (sh4der_pvrx_vram_upload_start(vram, src, bytes, SH4DER_PVRX_AREA_64) < 0) {
        pvrx_owner_give(PVRX_OWNER_COPY);
        return VRAM_COPY_BUSY;
    }
    job->vram = vram;
    job->own = own;
    job->started_us = timer_us_gettime64();
    job->state = VRAM_JOB_RUNNING;
    job_now = job;
    return VRAM_COPY_RUNNING;
}

/* The job's state after a pump: RUNNING, DONE or FAILED (IDLE: never started). */
int vram_job_poll(vram_job_t *job) {
    vram_job_pump();
    return job->state;
}

void vram_job_cancel(vram_job_t *job) {
    if (job_now == job)
        job_close(VRAM_JOB_FAILED);
    job->state = VRAM_JOB_IDLE;
}

/* Before VRAM is freed wholesale, where no frame is drawn: the job on the channel finishes. */
void vram_job_stop(void) {
    job_wait();
}

/* 1 when no copy holds the PVR-DMA channel now. */
int vram_channel_free(void) {
    vram_job_pump();
    return pvrx_owner_is(PVRX_OWNER_NONE);
}
