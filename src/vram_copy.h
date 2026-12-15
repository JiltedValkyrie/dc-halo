/* Textures copied between RAM and video memory.
   An ordinary copy (vram_copy, vram_job_start) is written by the CPU (KOS pvr_txr_load)
   between two scenes: vram_copy before it returns, a job at the next gap after a frame is
   handed off, the caller drawing its stand-in until the job reads DONE. It never uses the
   PVR's DMA channel.
   A hot swap (vram_job_start_hot, vram_job_start_dir) goes through the SH4DER-PVR DMA queue
   (sh4der_dmaq.h), the one owner of that channel: weapon and HUD pictures taken from RAM,
   a texture evicted to RAM and brought back, the per-frame plasma and bleed textures. Never
   use it for a load.
   The queue starts a copy only between a scene's finish and the next scene's begin, so no
   copy runs while vertices are sent. A running copy is never stopped. A job cancelled
   before its end keeps its RAM until its copy has ended (vram_job_pump frees it then), and
   a pvr_mem_free of a block a copy still uses waits for that copy's end (the link wraps
   pvr_mem_free).
   The source is 32-byte aligned RAM and the length a whole number of 32-byte units
   (sh4der_pvrx_dma_ok); the destination a VRAM block of that length.
   vram_copy: only between scenes (a load, before a frame begins).
   vram_dma_off before every pvr_shutdown, vram_dma_on after every pvr_init. */
#ifndef VRAM_COPY_H
#define VRAM_COPY_H
#include <stdint.h>
#include <dc/pvr.h>
#include "sh4der_pvrx.h"

enum {
    VRAM_COPY_DONE = 0,
    VRAM_COPY_BUSY = -1,      /* the queue is full: try again later */
    VRAM_COPY_FAILED = -2,    /* a source or length the DMA cannot take, or the queue is off */
    VRAM_COPY_RUNNING = -3    /* a job's copy is queued or under way */
};

enum {
    VRAM_JOB_IDLE = 0,
    VRAM_JOB_RUNNING = 1,
    VRAM_JOB_DONE = 2,
    VRAM_JOB_FAILED = 3
};

enum {
    VRAM_TO_VIDEO = 0,        /* RAM to video memory */
    VRAM_TO_RAM = 1           /* video memory to RAM */
};

/* One background copy. own is freed when the copy has ended (NULL: the caller keeps the
   source, which must then live until the job leaves RUNNING). */
typedef struct {
    pvr_ptr_t vram;
    void *own;
    uint8_t state;
    uint8_t rec;              /* its record in vram_copy.c while RUNNING */
} vram_job_t;

int vram_copy(pvr_ptr_t vram, const void *src, uint32_t bytes);
int vram_job_start(vram_job_t *job, pvr_ptr_t vram, const void *src, uint32_t bytes,
                   void *own);
int vram_job_start_hot(vram_job_t *job, pvr_ptr_t vram, const void *src, uint32_t bytes,
                       void *own);
int vram_job_start_dir(vram_job_t *job, int dir, pvr_ptr_t vram, void *ram, uint32_t bytes,
                       void *own);
int vram_job_poll(vram_job_t *job);
void vram_job_cancel(vram_job_t *job);
void vram_job_pump(void);
void vram_job_stop(void);
int vram_channel_free(void);
void vram_dma_on(void);
void vram_dma_off(void);
#endif
