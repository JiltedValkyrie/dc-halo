#ifndef FRAME_PROFILE_H
#define FRAME_PROFILE_H
#include <stdint.h>
#include <string.h>
#include "dce_mem.h"

/* Exclusive wall-clock buckets. Nested work suspends its caller's bucket. */
enum frame_job { FP_UPDATE, FP_VISIBILITY, FP_BSP, FP_MODELS, FP_ANIMATION,
    FP_AUDIO, FP_UPLOAD, FP_WAIT, FP_PRESENT, FP_HUD, FP_OTHER, FP_AI, FP_PHYSICS, FP_SCRIPT, FP_ACTORS, FP_FX, FP_DETAIL,
    FP_INPUT, FP_SHADOW, FP_VBLANK, FP_OVERLAY,   /* perf overlay split (src/perf_window.h): the pad read, object shadows, the idle out to the frame cap, and the overlay's own cost (excluded from its numbers) */
    FP_JOBS };
/* A frame longer than this is a hitch: its buckets are kept (hitch_us) for the caller to log. Diagnostics only. */
#define FRAME_HITCH_US 100000
typedef struct {
    uint64_t last, start, us[FP_JOBS], sum[FP_JOBS], window, peak;
    uint64_t last_us[FP_JOBS], last_total;   /* the buckets and length of the frame frame_profile_finish closed last (the VERBOSE perf windows read them) */
    uint64_t hitch_us[FP_JOBS], hitch_total;   /* buckets and length of the latest hitch frame */
    double mean[FP_JOBS], frame_ms, worst_ms;
    unsigned job, frames, valid, active;
    unsigned hitches, hitch_new;   /* hitch_new: set by finish, cleared by the logger */
} frame_profile_t;

static inline unsigned frame_profile_enter(frame_profile_t *p, unsigned job, uint64_t now) {
    unsigned old = p->job;
    if (p->active) {
        p->us[old] += now - p->last;
        p->last = now;
        p->job = job;
    }
    return old;
}

static inline void frame_profile_finish(frame_profile_t *p, uint64_t now) {
    if (p->active) {
        frame_profile_enter(p, FP_UPDATE, now);
        uint64_t elapsed = now - p->start;
        dce_memcpy(p->last_us, p->us, sizeof(p->last_us));
        p->last_total = elapsed;
        p->window += elapsed;
        if (elapsed > p->peak) p->peak = elapsed;
        if (elapsed > FRAME_HITCH_US) {
            dce_memcpy(p->hitch_us, p->us, sizeof(p->hitch_us));
            p->hitch_total = elapsed;
            p->hitches++;
            p->hitch_new = 1;
        }
        for (unsigned i = 0; i < FP_JOBS; i++) p->sum[i] += p->us[i];
        p->frames++;
        if (p->window >= 500000) {
            p->frame_ms = (double)p->window / (1000.0 * p->frames);
            p->worst_ms = p->peak / 1000.0;
            for (unsigned i = 0; i < FP_JOBS; i++) p->mean[i] = (double)p->sum[i] / (1000.0 * p->frames);
            p->valid = 1;
            dce_memset(p->sum, 0, sizeof(p->sum));
            p->window = p->peak = p->frames = 0;
        }
    }
    dce_memset(p->us, 0, sizeof(p->us));
    p->start = p->last = now;
    p->job = FP_UPDATE;
    p->active = 1;
}
#endif
