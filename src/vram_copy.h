/* Whole textures copied from RAM to video memory by PVR DMA, under PVRX_OWNER_COPY.
   The source is 32-byte aligned RAM and the length a whole number of 32-byte units
   (sh4der_pvrx_dma_ok); the destination a VRAM block of that length.
   vram_copy waits for the end: only at a load, where no frame is drawn.
   A job runs in the background while the game draws: one at a time on the channel. The
   block is not drawn and the source not changed until the job reads DONE. vram_job_pump
   ends a finished job; it runs at every frame start and in every vram_job_poll. A site
   cancels its own job before it frees the block (the DMA is stopped first); vram_job_stop
   lets any job finish before VRAM is freed wholesale (a PVR restart, a level release). */
#ifndef VRAM_COPY_H
#define VRAM_COPY_H
#include <stdint.h>
#include <dc/pvr.h>
#include "sh4der_pvrx.h"
#include "pvrx_owner.h"

enum {
    VRAM_COPY_DONE = 0,
    VRAM_COPY_BUSY = -1,      /* another copy holds the channel: try again later */
    VRAM_COPY_FAILED = -2,    /* a source or length the DMA cannot take, or a timeout */
    VRAM_COPY_RUNNING = -3    /* a job's copy is still going */
};

enum {
    VRAM_JOB_IDLE = 0,
    VRAM_JOB_RUNNING = 1,
    VRAM_JOB_DONE = 2,
    VRAM_JOB_FAILED = 3
};

/* One background copy. own is freed when the copy ends or stops (NULL: the caller keeps
   the source, which must then live until the job leaves RUNNING). */
typedef struct {
    pvr_ptr_t vram;
    void *own;
    uint64_t started_us;
    uint8_t state;
} vram_job_t;

int vram_copy(pvr_ptr_t vram, const void *src, uint32_t bytes);
int vram_job_start(vram_job_t *job, pvr_ptr_t vram, const void *src, uint32_t bytes,
                   void *own);
int vram_job_poll(vram_job_t *job);
void vram_job_cancel(vram_job_t *job);
void vram_job_pump(void);
void vram_job_stop(void);
int vram_channel_free(void);
#endif
