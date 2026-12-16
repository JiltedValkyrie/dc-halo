/* Textures copied between RAM and video memory.
   Every copy (vram_copy, vram_job_start, vram_job_start_lazy, vram_job_start_dir) is written
   by the CPU (KOS pvr_txr_load; a copy out of video memory is a plain read) between two
   scenes: vram_copy before it returns, a job at the next gap after a frame is handed off,
   the caller drawing its stand-in until the job reads DONE. Nothing uses the PVR's DMA
   channel. vram_job_start_lazy is a picture copied into video memory when play first needs
   it (a gun HUD picture, the plasma or the bleed map); vram_job_start_dir moves a texture
   out to RAM and back.
   A job cancelled before its end keeps its RAM until its copy has run (vram_job_pump frees
   it then), and a pvr_mem_free of a block a copy still uses waits for that copy (the link
   wraps pvr_mem_free).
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
    VRAM_COPY_BUSY = -1,      /* inside a frame or no free record: try again later */
    VRAM_COPY_FAILED = -2,    /* a source or length the copy cannot take */
    VRAM_COPY_RUNNING = -3    /* a job's copy is waiting for the gap between scenes */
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
/* Copies waiting for the gap between two scenes (serial rows). */
unsigned vram_pending(void);
/* Copies that may wait at once for a gap: vram_channel_free is 0 from this many on. */
#define VRAM_MAX_WAITING 4u
void *vram_pending_caller(void);
void vram_dma_on(void);
void vram_dma_off(void);
#endif
