/* Chibi Cortana on a controller VMU LCD (menu.h VMU_SCREEN_CORTANA): a standing idle (she sways her hips) and, after a random gap of
 * 2 to 6 seconds, one action: mostly a blink, now and then a smile, two knocks on the glass, a wave, a swirl (a turn on the spot, a bounce after it) or a walk up
 * to the glass (a step, her face fills the screen, a wink, back). The frames are vmu_cortana_frames.h (tools/assets/make_vmu_cortana.py), hand-pixelled.
 * Pure logic, no KOS: tests/vmu_cortana_test.c runs it on the host. A port-only extra, not from OpenCE (the VMU screens are not either). */
#ifndef VMU_CORTANA_H
#define VMU_CORTANA_H

#include <stdint.h>
#include "vmu_cortana_frames.h"

#define CORTANA_GAP_MIN_MS 2000u
#define CORTANA_GAP_SPAN_MS 4000u   /* the gap is 2000 .. 5999 ms */
#define CORTANA_RING_MS 800u        /* the hip sway: one frame of the idle pair per this many ms */
#define CORTANA_WEIGHT_BLINK 11u    /* of 16 picks a blink; the smile, knock, wave, swirl and walk-up get one each */
#define CORTANA_WEIGHT_TOTAL 16u

enum { CORTANA_ACT_BLINK, CORTANA_ACT_SMILE, CORTANA_ACT_KNOCK, CORTANA_ACT_WAVE, CORTANA_ACT_SWIRL, CORTANA_ACT_CLOSE, CORTANA_ACT_COUNT };

typedef struct { uint8_t frame; uint16_t ms; } cortana_step_t;   /* a frame and how long it stays */

/* The game ticks the animation VMU_ANIM_MS after the last tick, and only when a world frame draws, so the real gap is VMU_ANIM_MS plus up to one frame time.
 * CORTANA_TICK_WORST_MS is the longest gap the swirl and its settle are built for (a frame up to 50 ms, 20 fps or better); their steps last longer than that,
 * so such a tick lands in every step. A slower frame can still skip one. The short steps of the other actions (blink 120 ms, knock 140 ms) may drop a frame
 * now and then, which only thins the look. */
#ifndef VMU_ANIM_MS
#define VMU_ANIM_MS 100
#endif
#define CORTANA_TICK_WORST_MS (VMU_ANIM_MS + 50)
#define CORTANA_SEQ_MAX 12
typedef struct { uint8_t count; cortana_step_t step[CORTANA_SEQ_MAX]; } cortana_seq_t;

static const cortana_seq_t cortana_seq[CORTANA_ACT_COUNT] = {
    [CORTANA_ACT_BLINK] = { 3, { { CORTANA_BLINK, 120 }, { CORTANA_IDLE_A, 160 }, { CORTANA_BLINK, 120 } } },
    [CORTANA_ACT_SMILE] = { 2, { { CORTANA_SMILE, 900 }, { CORTANA_IDLE_A, 300 } } },
    [CORTANA_ACT_KNOCK] = { 9, { { CORTANA_KNOCK1, 300 }, { CORTANA_KNOCK2, 140 }, { CORTANA_KNOCK1, 140 }, { CORTANA_KNOCK2, 140 }, { CORTANA_KNOCK1, 350 },
                                 { CORTANA_KNOCK2, 140 }, { CORTANA_KNOCK1, 140 }, { CORTANA_KNOCK2, 140 }, { CORTANA_SMILE, 500 } } },
    [CORTANA_ACT_SWIRL] = { 9, { { CORTANA_IDLE_A, 160 }, { CORTANA_SWIRL_A, 160 }, { CORTANA_SWIRL_B, 160 }, { CORTANA_SWIRL_C, 160 }, { CORTANA_SWIRL_D, 160 },
                                 { CORTANA_BOUNCE_UP, 160 }, { CORTANA_BOUNCE_DOWN, 160 }, { CORTANA_BOUNCE_UP, 160 }, { CORTANA_SMILE, 400 } } },   /* front, three-quarter, side, back, three-quarter; she lands and bounces, then grins */
    [CORTANA_ACT_CLOSE] = { 7, { { CORTANA_STEP, 240 }, { CORTANA_BUST, 260 }, { CORTANA_CLOSE, 1200 }, { CORTANA_CLOSE_WINK, 400 }, { CORTANA_CLOSE, 500 },
                                 { CORTANA_BUST, 260 }, { CORTANA_STEP, 240 } } },   /* a step toward the glass, her face fills it, a wink, and back */
    [CORTANA_ACT_WAVE]  = { 8, { { CORTANA_WAVE_A, 220 }, { CORTANA_WAVE_B, 220 }, { CORTANA_WAVE_A, 220 }, { CORTANA_WAVE_B, 220 }, { CORTANA_WAVE_A, 220 },
                                 { CORTANA_WAVE_B, 220 }, { CORTANA_WAVE_A, 220 }, { CORTANA_SMILE, 500 } } },
};

typedef struct {
    uint32_t rng;
    uint32_t start_ms;      /* when the current idle gap or action began */
    uint32_t gap_ms;        /* idle: how long this gap lasts */
    int action;             /* -1 idling, else CORTANA_ACT_* */
    int last_action;        /* the action last picked */
    int started;
} vmu_cortana_t;

static inline uint32_t cortana_rand(vmu_cortana_t *s) {   /* xorshift32 */
    s->rng ^= s->rng << 13; s->rng ^= s->rng >> 17; s->rng ^= s->rng << 5;
    return s->rng;
}

static inline void cortana_next_gap(vmu_cortana_t *s, uint32_t now_ms) {
    s->action = -1;
    s->start_ms = now_ms;
    s->gap_ms = CORTANA_GAP_MIN_MS + cortana_rand(s) % CORTANA_GAP_SPAN_MS;
}

static inline unsigned cortana_seq_ms(int act) {
    unsigned t = 0;
    for (int i = 0; i < cortana_seq[act].count; i++) t += cortana_seq[act].step[i].ms;
    return t;
}

/* The frame to show at now_ms (milliseconds, any clock that only grows). Call as often as wanted; it returns the same frame until the time for the next. */
static inline int vmu_cortana_frame(vmu_cortana_t *s, uint32_t now_ms) {
    if (!s->started) {
        s->started = 1;
        s->rng = now_ms * 2654435761u + 0x9e3779b9u;
        if (!s->rng) s->rng = 1;
        s->last_action = -1;
        cortana_next_gap(s, now_ms);
    }
    for (int guard = 0; guard < 4; guard++) {
        uint32_t t = now_ms - s->start_ms;
        if (s->action < 0) {
            if (t >= s->gap_ms) {   /* the gap is over: pick an action (a special that equals the last pick becomes a blink) */
                uint32_t r = cortana_rand(s) % CORTANA_WEIGHT_TOTAL;   /* mostly she blinks and sways; now and then one of the others */
                int a = r < CORTANA_WEIGHT_BLINK ? CORTANA_ACT_BLINK : (int)(r - CORTANA_WEIGHT_BLINK) + 1;
                if (a != CORTANA_ACT_BLINK && a == s->last_action) a = CORTANA_ACT_BLINK;   /* a special never comes twice running */
                s->action = s->last_action = a;
                s->start_ms += s->gap_ms;
                continue;
            }
            return (t / CORTANA_RING_MS) & 1 ? CORTANA_IDLE_B : CORTANA_IDLE_A;
        }
        const cortana_seq_t *q = &cortana_seq[s->action];
        for (int i = 0; i < q->count; i++) {
            if (t < q->step[i].ms) return q->step[i].frame;
            t -= q->step[i].ms;
        }
        cortana_next_gap(s, s->start_ms + cortana_seq_ms(s->action));   /* the action is over: idle again from where it ended */
    }
    cortana_next_gap(s, now_ms);   /* the clock jumped far ahead (a long load): start the idle over from now */
    return CORTANA_IDLE_A;
}

/* After an LCD write: note what the LCD shows only when the write went through (KOS vmu_draw_lcd writes nothing when the maple frame is busy).
 * A dropped write leaves the old note, so the next call sees a different frame and writes again. Returns 1 when it was noted. */
static inline int vmu_lcd_note(int written, int *showing, int *showing_frame, int screen, int frame) {
    if (!written) return 0;
    *showing = screen; *showing_frame = frame;
    return 1;
}

#endif
