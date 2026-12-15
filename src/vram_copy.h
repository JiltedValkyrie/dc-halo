/* Textures copied between RAM and video memory through the SH4DER-PVR DMA queue
   (sh4der_dmaq.h), the one owner of the PVR's DMA channel.
   The queue starts a copy only between a scene's finish and the next scene's begin, so no
   copy runs while vertices are sent. A copy asked for while a frame is drawn lands after
   that frame is handed off: the caller draws its stand-in until the job reads DONE.
   A running copy is never stopped. A job cancelled before its end keeps its RAM until the
   queue reports it finished (vram_job_pump frees it then), and a pvr_mem_free of a block a
   copy still uses waits for that copy's end (the link wraps pvr_mem_free).
   The source is 32-byte aligned RAM and the length a whole number of 32-byte units
   (sh4der_pvrx_dma_ok); the destination a VRAM block of that length.
   vram_copy waits for the end: only between scenes (a load, before a frame begins).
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
    VRAM_COPY_RUNNING = -3,   /* a job's copy is queued or under way */
    VRAM_COPY_STUCK = -4      /* a waiting copy did not end in time: it may still run, so keep
                                 its source and its block (the block is held against a free) */
};

/* The queue's last call and state, for the hang page and the stuck rows. */
enum {
    VRAM_OP_NONE = 0,
    VRAM_OP_COPY,
    VRAM_OP_JOB_START,
    VRAM_OP_JOB_CANCEL,
    VRAM_OP_DRAIN,
    VRAM_OP_GD_PAUSE,
    VRAM_OP_GD_RESUME,
    VRAM_OP_RELEASE,
    VRAM_OP_INIT
};

enum {
    VRAM_Q_OFF = 0,
    VRAM_Q_ON,
    VRAM_Q_PAUSED,
    VRAM_Q_DRAINING,
    VRAM_Q_HALTED
};

typedef struct {
    uint32_t state;           /* VRAM_Q_* */
    uint32_t op;              /* VRAM_OP_*: the last call */
    uint32_t vram;            /* its video memory address */
    uint32_t ram;             /* its RAM address */
    uint32_t bytes;           /* its length */
    uint32_t pending;         /* jobs pushed and not finished */
    uint32_t pauses;          /* disc-read pauses not yet resumed */
    uint32_t stuck;           /* waits that ran out of time since the last PVR start */
} vram_snapshot_t;

/* Plain words, safe to call inside an interrupt (the hang page). */
void vram_snapshot(vram_snapshot_t *out);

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
/* As vram_copy, to `offset` bytes into `block` (a pvr_mem_malloc pointer); a free of the block
   waits for the copy, wherever in it the copy lands. */
int vram_copy_part(pvr_ptr_t block, uint32_t offset, const void *src, uint32_t bytes);
/* free() for a heap buffer a copy may use: a copy that has not ended takes it and frees it
   at its end. Heap pointers only (malloc, memalign).
   1: freed now; 0: a copy keeps it. */
int vram_free(void *p);
int vram_job_start(vram_job_t *job, pvr_ptr_t vram, const void *src, uint32_t bytes,
                   void *own);
int vram_job_start_dir(vram_job_t *job, int dir, pvr_ptr_t vram, void *ram, uint32_t bytes,
                       void *own);
/* A copy into part of a block: offset bytes from the block's start. Use it, not a pointer
   into the block, so a free of the block waits for the copy. */
int vram_job_start_part(vram_job_t *job, pvr_ptr_t block, uint32_t offset, const void *src,
                        uint32_t bytes, void *own);
int vram_job_poll(vram_job_t *job);
void vram_job_cancel(vram_job_t *job);
void vram_job_pump(void);
int vram_job_stop(void);   /* 1: the queue is empty. 0: a copy may still run, keep its memory */
int vram_channel_free(void);
void vram_dma_on(void);
void vram_dma_off(void);
#endif
