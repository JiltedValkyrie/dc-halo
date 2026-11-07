/* Frame pacing (the user, 2026-10-22: "Cap the model viewer to 30 fps", "a 30fps cap or uncapped option", "Default game to 30").
 * OpenCE runs its game at 30 ticks a second (TICKS_PER_SECOND, game_time_update(1 / TICKS_PER_SECOND), main.c:2078) and throttles the frame
 * to a vertical-blank interval: requested_interval = 60 / 30 = 2 (main.c:2550-2556), the frame waits for the vblank index of its target
 * (main.c:2790-2825). The Dreamcast cap is the same rule: a frame is presented only every second vblank of the 60 Hz display ("swap interval 2").
 * UNCAPPED is the Dreamcast-only departure: interval 1, a frame whenever the PVR can flip (KOS flips at a vblank, so 60 at most).
 *
 * The logic is portable and host tested (tests/frame_pace_test.c); the KOS part counts vblanks through vblank_handler_add. The wait goes just before
 * pvr_scene_finish (level.c render_frame, the gallery's frame): the lists are already built, so the idle time is exactly the slack of the frame. */
#ifndef FRAME_PACE_H
#define FRAME_PACE_H

#include <stdint.h>

#define FRAME_PACE_CAP30 2u    /* vblanks per presented frame at the 30 CAP */
#define FRAME_PACE_FRAME_30 (1.0f / 30.0f)

/* video_t.frame_rate (menu.h VIDEO_FPS_*: 0 = 30 CAP, 1 = UNCAPPED) -> vblanks per frame. */
unsigned frame_pace_interval(int frame_rate);
/* Vblanks still to wait before presenting, `last` being the vblank count at the previous present; wrap safe. 0: present now. */
unsigned frame_pace_remaining(uint32_t vbl_now, uint32_t vbl_last, unsigned interval);
/* The time step of a frame locked to `interval` vblanks: the measured seconds, except that a frame within 4 ms of exactly 1/30 s at the 30 CAP is
 * exactly 1/30 (the viewer's animation, spring and camera steps do not jitter with the timer). */
float frame_pace_dt(unsigned interval, float measured);

/* AUTO pacing (FIREFIGHT / OUTPOST at FRAME RATE 60; Halo: DCE DEPARTURE, the user 2026-10-27: "it's a slog when it goes between 30-60 in demanding
 * moments"). OpenCE has no 60 mode at all (it is always interval 2, main.c:2550-2556), so the steady fallback IS OpenCE's cadence. Uncapped, a frame
 * that misses its vblank shows for two, so a busy wave alternates 60 / 30 every few frames (judder). The rule: present every vblank until
 * FRAME_PACE_DROP_MISSES frames of a FRAME_PACE_WINDOW frame window took more than one vblank, then lock to every second vblank (a steady 30); go back
 * to every vblank only after `hold` locked frames in a row whose work (CPU without the PVR wait, and the last render's GPU time) was under
 * FRAME_PACE_CALM_US. A return that fails within FRAME_PACE_FAST_FAIL frames doubles `hold` (2 s, 4 s .. 16 s), a lasting one resets it.
 * The game is not slowed by either cadence: gameplay ticks at a fixed 30 Hz from real time (gameplay.h GP_STEP, GP_MAX_STEPS), so at the 30 lock
 * every frame runs one tick and the render is in effect skipped every other vblank. Host tested (tests/frame_pace_test.c). */
#define FRAME_PACE_WINDOW 30u          /* frames (half a second at 60) */
#define FRAME_PACE_DROP_MISSES 3u      /* missed vblanks in a window that lock to 30 */
#define FRAME_PACE_CALM_US 12000u      /* a frame this cheap fits a 16.7 ms vblank with room */
#define FRAME_PACE_HOLD 60u            /* calm locked frames before trying 60 again: 2 s at 30 */
#define FRAME_PACE_HOLD_MAX 480u       /* 16 s */
#define FRAME_PACE_FAST_FAIL 120u      /* a drop within 2 s (at 60) of a return doubles the hold */

typedef struct {
    unsigned interval;       /* 1 (60) or 2 (the 30 lock) */
    unsigned frames, misses; /* the current window at 60 */
    unsigned calm, hold;     /* at the lock: calm frames in a row, calm frames needed */
    unsigned since_rise;     /* frames at 60 since the last return */
    uint32_t drops, rises;   /* counts for the serial row */
} frame_pace_auto_t;

void frame_pace_auto_init(frame_pace_auto_t *a);
/* One presented frame: `took` vblanks since the previous present, `work_us` the frame's work (max of CPU busy and GPU render).
 * Returns +1 when it locked to 30 now, -1 when it returned to 60 now, 0 otherwise; a->interval is the next frame's interval. */
int frame_pace_auto_step(frame_pace_auto_t *a, uint32_t took, uint32_t work_us);

#ifdef _arch_dreamcast
/* Blocks (thd_pass) until `interval` vblanks have passed since the last return of this call, then marks the present. The first call returns at once.
 * Returns the vblanks since the previous return (the frame's length in vblanks; more than `interval` = a missed vblank), 0 on the first call. */
unsigned frame_pace_wait(unsigned interval);
/* The vblanks counted since the hook was made (made by the first call of this or of frame_pace_wait): a loop that must know how many vblanks its last frame took (the credits roll's clock) reads it once a frame. */
uint32_t frame_pace_count(void);
#endif

#endif
