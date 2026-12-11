/* The IO tab of the VERBOSE perf overlay (level.c perf_draw_io): how long the GAME thread sits inside disc and VMU calls, by caller. Diagnostics only: nothing here feeds gameplay.
 * There is no IO thread: dialogue and music refills (snd_stream_poll), lazy sfx loads, lazy asset loads and saves all run on the thread that draws the frame, so one GD-ROM seek
 * is a frame of that length. Each hook below times one call (fread / fopen / vmufs) with the SH-4 microsecond timer and charges it to a source; the frame total is published at
 * the frame end and shows in the Hitch row (level.c) so a 500 ms update can be attributed.
 *
 * Active on the Dreamcast build (_arch_dreamcast) and in tests/io_prof_test.c (IO_PROF_REAL); every other host build compiles the hooks away, so the portable stream code
 * (musicstream.c, streamread.h) is unchanged on the host. The one object (io_prof) lives in discio.c. Cost: two timer reads per IO call, and IO calls are tens a second. */
#ifndef IO_PROF_H
#define IO_PROF_H
#include <stdint.h>
#include <string.h>
#include "dce_mem.h"

#define IO_WINDOW 120u
enum io_src {
    IOS_FILES,      /* disc_fread / disc_fopen: the level, map and asset loaders, lazy texture and model reads in gameplay */
    IOS_SFX,        /* sfx.c: group pak opens, lazy clip loads, block loads (loading_read under the sfx context) */
    IOS_MUSIC,      /* musicstream.c read_run and the music fopens: the soundtrack ring refills */
    IOS_DIALOGUE,   /* streamread.h stage reads and the dialogue fopen: the voice stream refills */
    IOS_SAVE,       /* savegame.c VMU reads and writes */
    IOS_N
};

typedef struct {
    uint32_t reads, bytes, read_us, read_worst_us;   /* read calls (SAVE: VMU reads and writes), bytes they returned, time in them, the longest one */
    uint32_t opens, open_us, open_worst_us;          /* open calls (iso9660 directory walks), time in them, the longest one */
} io_acc_t;
#define IO_ACC_US(a) ((a).read_us + (a).open_us)

typedef struct {
    io_acc_t sum[IOS_N];                  /* this window, worst fields are maxima */
    uint32_t frames, io_frames;           /* frames in the window, frames that spent any time in IO */
    uint64_t wall_us;                     /* the window's frame time */
    uint32_t worst_frame_us, worst_frame_len_us;   /* the frame with the most IO in the window: its IO time and its length */
    io_acc_t worst_frame[IOS_N];          /* ... and its split by source */
} io_win_t;

typedef struct {
    io_acc_t cur[IOS_N];                  /* this frame, read by the hitch log before io_frame_end clears it for the next */
    io_acc_t last[IOS_N];                 /* the frame just closed */
    uint32_t last_us;                     /* its total IO time */
    uint32_t read_worst_us;               /* #492: the longest disc read (FILES, SFX, MUSIC, DIALOGUE; not the VMU) since the level load, a cutscene start keeps it: the VERBOSE AUD row's IO, the AUDIO streams end row */
    uint8_t ctx;                          /* the source disc_fread charges: IOS_FILES, or IOS_SFX around the sfx loads */
    io_win_t win;                         /* accumulating */
    io_win_t out;                         /* the last full window */
    uint8_t valid;
} io_prof_t;

static inline uint32_t io_acc_total_us(const io_acc_t a[IOS_N]) {
    uint32_t t = 0;
    for (unsigned i = 0; i < IOS_N; i++) t += IO_ACC_US(a[i]);
    return t;
}
static inline void io_acc_add(io_acc_t *d, const io_acc_t *s) {
    d->reads += s->reads; d->bytes += s->bytes; d->read_us += s->read_us; d->opens += s->opens; d->open_us += s->open_us;
    if (s->read_worst_us > d->read_worst_us) d->read_worst_us = s->read_worst_us;
    if (s->open_worst_us > d->open_worst_us) d->open_worst_us = s->open_worst_us;
}
/* A level load or a cutscene start: what the load read is not a frame's IO (io_prof_frame_end runs only in the frame loops), so the open frame and the window start empty.
 * The published window (out) and the source context stay. */
static inline void io_prof_reset(io_prof_t *p) {
    dce_memset(p->cur, 0, sizeof(p->cur));
    dce_memset(&p->win, 0, sizeof(p->win));
}
/* The frame just ended: len_us is its length. Folds cur into the window, publishes every IO_WINDOW frames, clears cur. */
static inline void io_prof_frame_end(io_prof_t *p, uint64_t len_us) {
    io_win_t *w = &p->win;
    const uint32_t total = io_acc_total_us(p->cur);
    dce_memcpy(p->last, p->cur, sizeof(p->last));
    p->last_us = total;
    for (unsigned i = 0; i < IOS_N; i++) io_acc_add(&w->sum[i], &p->cur[i]);
    for (unsigned i = 0; i < IOS_SAVE; i++) if (p->cur[i].read_worst_us > p->read_worst_us) p->read_worst_us = p->cur[i].read_worst_us;
    w->frames++;
    w->wall_us += len_us;
    if (total) w->io_frames++;
    if (total > w->worst_frame_us) {
        w->worst_frame_us = total;
        w->worst_frame_len_us = (uint32_t)(len_us > 0xffffffffu ? 0xffffffffu : len_us);
        dce_memcpy(w->worst_frame, p->cur, sizeof(w->worst_frame));
    }
    dce_memset(p->cur, 0, sizeof(p->cur));
    if (w->frames >= IO_WINDOW) {
        p->out = *w;
        p->valid = 1;
        dce_memset(w, 0, sizeof(*w));
    }
}

#if defined(_arch_dreamcast) || defined(IO_PROF_REAL)
#ifdef _arch_dreamcast
#include <arch/timer.h>
#define IO_NOW() timer_us_gettime64()
#elif !defined(IO_NOW)
#error "IO_PROF_REAL needs IO_NOW(), the test's microsecond clock"
#endif
extern io_prof_t io_prof;
static inline void io_read_done(unsigned src, uint64_t t0, uint32_t bytes) {
    const uint32_t us = (uint32_t)(IO_NOW() - t0);
    io_acc_t *a = &io_prof.cur[src];
    a->reads++; a->bytes += bytes; a->read_us += us;
    if (us > a->read_worst_us) a->read_worst_us = us;
}
static inline void io_open_done(unsigned src, uint64_t t0) {
    const uint32_t us = (uint32_t)(IO_NOW() - t0);
    io_acc_t *a = &io_prof.cur[src];
    a->opens++; a->open_us += us;
    if (us > a->open_worst_us) a->open_worst_us = us;
}
/* The source the next disc_fread / disc_fopen is charged to; returns the old one for the restore. */
static inline unsigned io_ctx_set(unsigned src) { const unsigned old = io_prof.ctx; io_prof.ctx = (uint8_t)src; return old; }
static inline unsigned io_ctx_cur(void) { return io_prof.ctx; }
#define IO_T0() IO_NOW()
#else
#define IO_T0() ((uint64_t)0)
static inline void io_read_done(unsigned src, uint64_t t0, uint32_t bytes) { (void)src; (void)t0; (void)bytes; }
static inline void io_open_done(unsigned src, uint64_t t0) { (void)src; (void)t0; }
static inline unsigned io_ctx_set(unsigned src) { (void)src; return 0; }
static inline unsigned io_ctx_cur(void) { return IOS_FILES; }
#endif
#endif
