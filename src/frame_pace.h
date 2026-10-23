/* Frame pacing (the user, 2026-10-22: "Cap the model viewer to 30 fps", "a 30fps cap or uncapped option", "Default game to 30").
 * OpenCE runs its game at 30 ticks a second (TICKS_PER_SECOND, game_time_update(1 / TICKS_PER_SECOND), main.c:2054) and throttles the frame
 * to a vertical-blank interval: requested_interval = 60 / 30 = 2 (main.c:2500-2506), the frame waits for the vblank index of its target
 * (main.c:2735-2770). The Dreamcast cap is the same rule: a frame is presented only every second vblank of the 60 Hz display ("swap interval 2").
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

#ifdef _arch_dreamcast
/* Blocks (thd_pass) until `interval` vblanks have passed since the last return of this call, then marks the present. The first call returns at once. */
void frame_pace_wait(unsigned interval);
/* The vblanks counted since the hook was made (made by the first call of this or of frame_pace_wait): a loop that must know how many vblanks its last frame took (the credits roll's clock) reads it once a frame. */
uint32_t frame_pace_count(void);
#endif

#endif
