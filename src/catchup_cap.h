/* F-FRAMETIME-CATCHUP: the adaptive catch-up cap (Lead call 2026-11-06, option a). DEPARTURE from OpenCE game_time.c:393-454 (every owed tick runs, up to 7 a frame on a local game, no time dilation):
 * a frame that owes n ticks costs F = R + n*C (R render, C one tick), so on a console already below ~12 fps each extra tick makes the frame that pays for it longer. The port caps the
 * ticks a frame may run (gameplay.h GP_MAX_STEPS: campaign at most 2, in force 1 or 2 by the floor below; MP 6) and drops the rest. MP: this lowers that cap to half (MP 3) only while the frames are sustained-slow:
 *   enter  every frame of the last CATCHUP_HOLD_US (1 s) took more than CATCHUP_ENTER_US (100 ms, under 10 fps); one frame at or under it starts the second again;
 *   leave  CATCHUP_LEAVE_FRAMES (3) frames in a row under CATCHUP_LEAVE_US (50 ms); a frame between 50 and 100 ms holds the state.
 * At 30 fps (33 ms frames) it never leaves the full cap. A frame of CATCHUP_LOAD_US (1 s) or more is a load or a pause, not play: the counters start over, the state is kept (a level start calls
 * catchup_reset). CAMPAIGN (F-ONE-TICK, her rule 2026-12-07, DEPARTURE perf): 1 tick a frame (slow motion between 15 and 30 fps), the 2nd tick (the FLOOR) only while
 * the frames are under 15 fps: on after one frame over FLOOR_ENTER_US (66.7 ms), off after FLOOR_LEAVE_FRAMES (3) in a row under FLOOR_LEAVE_US (60 ms); the halving above is
 * not used there (catchup_campaign_cap). Portable, no KOS: tests/test_catchup_cap.py compiles it with the host gcc and feeds synthetic frame times. Diagnostics read the fields only; gameplay reads catchup_cap(). */
#ifndef CATCHUP_CAP_H
#define CATCHUP_CAP_H
#include <stdint.h>

#define CATCHUP_ENTER_US 100000u
#define CATCHUP_HOLD_US 1000000u
#define CATCHUP_LEAVE_US 50000u
#define CATCHUP_LEAVE_FRAMES 3u
#define CATCHUP_LOAD_US 1000000u
#define FLOOR_ENTER_US 66667u
#define FLOOR_LEAVE_US 60000u
#define FLOOR_LEAVE_FRAMES 3u

typedef struct {
    uint32_t slow_us;       /* the run of frames over CATCHUP_ENTER_US, in microseconds */
    uint32_t slow_frames;   /* ... and how many */
    uint32_t fast_frames;   /* consecutive frames under CATCHUP_LEAVE_US while reduced */
    uint8_t reduced;
    uint8_t floor;          /* campaign: frames under 15 fps, the 2nd tick allowed */
    uint8_t floor_fast;     /* ... consecutive frames under FLOOR_LEAVE_US while on */
} catchup_t;

static inline void catchup_reset(catchup_t *c) { c->slow_us = c->slow_frames = c->fast_frames = 0; c->reduced = 0; c->floor = c->floor_fast = 0; }

/* The cap for a frame: the full cap, or half of it (rounded up: 2 -> 1, 6 -> 3) while reduced. */
static inline unsigned catchup_cap(const catchup_t *c, unsigned full) { return c->reduced ? (full + 1u) / 2u : full; }

/* Campaign cap: 1, or 2 while the floor is on. */
static inline unsigned catchup_campaign_cap(const catchup_t *c) { return c->floor ? 2u : 1u; }

/* Campaign floor: one finished frame. A load or pause frame (>= CATCHUP_LOAD_US) changes nothing. Returns 1 when the floor turned on or off. */
static inline int catchup_floor_frame(catchup_t *c, uint32_t frame_us) {
    if (frame_us >= CATCHUP_LOAD_US) { c->floor_fast = 0; return 0; }
    if (!c->floor) {
        if (frame_us <= FLOOR_ENTER_US) return 0;
        c->floor = 1; c->floor_fast = 0;
        return 1;
    }
    if (frame_us >= FLOOR_LEAVE_US) { c->floor_fast = 0; return 0; }
    if (++c->floor_fast < FLOOR_LEAVE_FRAMES) return 0;
    c->floor = 0; c->floor_fast = 0;
    return 1;
}

/* One finished frame of frame_us microseconds. Returns 1 when the state changed this frame (the caller logs it; slow_us / slow_frames still hold the run that triggered an entry). */
static inline int catchup_frame(catchup_t *c, uint32_t frame_us) {
    if (frame_us >= CATCHUP_LOAD_US) { c->slow_us = c->slow_frames = c->fast_frames = 0; return 0; }
    if (!c->reduced) {
        if (frame_us <= CATCHUP_ENTER_US) { c->slow_us = c->slow_frames = 0; return 0; }
        c->slow_us += frame_us; c->slow_frames++;
        if (c->slow_us < CATCHUP_HOLD_US) return 0;
        c->reduced = 1; c->fast_frames = 0;
        return 1;
    }
    if (frame_us >= CATCHUP_LEAVE_US) { c->fast_frames = 0; return 0; }
    if (++c->fast_frames < CATCHUP_LEAVE_FRAMES) return 0;
    c->reduced = 0; c->fast_frames = 0; c->slow_us = c->slow_frames = 0;
    return 1;
}
#endif
