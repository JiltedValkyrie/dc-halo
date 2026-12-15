/* Textures copied between RAM and video memory.
   An ordinary copy (vram_copy, vram_job_start) is written by the CPU (KOS pvr_txr_load)
   between two scenes: vram_copy before it returns, a job at the next gap after a frame is
   handed off, the caller drawing its stand-in until the job reads DONE. It never uses the
   PVR's DMA channel.
   Only a lazy load in play (vram_job_start_lazy: a picture copied from RAM into video memory
   when play first needs it, such as a gun HUD picture, the plasma or the bleed map) goes
   through the SH4DER-PVR DMA queue (sh4der_dmaq.h), the one owner of that channel.
   vram_job_start_dir is the same queue, both ways, for a texture
   evicted to RAM and brought back. No queue copy is started from a loading screen call
   (vram_load_begin, called before a load's first file opens) until the first frame of play
   (vram_load_release): the queue's gate stays shut for the whole load. A queue copy and a
   disc read never overlap: every disc read pauses the queue (gd_read.h). A CPU copy waits
   for a queued or running queue copy, never for a disc read.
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

/* 1: lazy loads and texture swaps go through the PVR DMA queue (the way the game ships).
   0: the queue is never started and every copy, both ways, is made by the CPU between two
   scenes. Set by the Makefile (make VRAM_COPY_QUEUE=1); only vram_copy.c reads it. */
#ifndef VRAM_COPY_QUEUE
#define VRAM_COPY_QUEUE 1
#endif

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

/* One CPU write into video memory, for the crash page: where, how long, who asked (the
   caller's return address). */
typedef struct {
    uint32_t vram;
    uint32_t bytes;
    uint32_t caller;
} vram_copy_note_t;

#ifndef SERIAL_VERBOSE
#define SERIAL_VERBOSE 0
#endif
#if SERIAL_VERBOSE
#define VRAM_COPY_RING 64u      /* CPU writes kept for the crash page and the verify rows */
#else
#define VRAM_COPY_RING 4u       /* CPU writes kept for the crash page */
#endif

int vram_copy(pvr_ptr_t vram, const void *src, uint32_t bytes);
/* The texture pool a CPU copy may write into: [lo, hi). A write outside it is refused. lo equal
   to hi: no check. */
void vram_copy_pool(uintptr_t lo, uintptr_t hi);
/* The last CPU writes, newest first, at most max; the count. Safe to call from an interrupt. */
unsigned vram_copy_recent(vram_copy_note_t *out, unsigned max);
/* A texture write made by the CPU outside vram_copy (the libraries'). */
void vram_copy_note_write(pvr_ptr_t vram, uint32_t bytes, void *caller);
/* How many writes were noted since the start. */
uint32_t vram_copy_note_count(void);
/* The newest write after the first `since` ones that overlaps [vram, vram + bytes): 1 and
   out filled, or 0. */
int vram_copy_last_over(uint32_t vram, uint32_t bytes, uint32_t since,
                        vram_copy_note_t *out);
int vram_job_start(vram_job_t *job, pvr_ptr_t vram, const void *src, uint32_t bytes,
                   void *own);
int vram_job_start_lazy(vram_job_t *job, pvr_ptr_t vram, const void *src, uint32_t bytes,
                        void *own);
int vram_job_start_dir(vram_job_t *job, int dir, pvr_ptr_t vram, void *ram, uint32_t bytes,
                       void *own);
int vram_job_poll(vram_job_t *job);
void vram_job_cancel(vram_job_t *job);
void vram_job_pump(void);
void vram_load_begin(void);     /* a load starts: gate shut, no lazy load until the release */
void vram_load_release(void);   /* the first frame of play */
void vram_job_stop(void);
int vram_channel_free(void);
void vram_dma_on(void);
void vram_dma_off(void);
#endif
