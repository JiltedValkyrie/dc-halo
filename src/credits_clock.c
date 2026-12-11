#include "credits_clock.h"
#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

#define VBLANK (1.0f / 60.0f)

void credits_clock_start(credits_clock_t *clock) {
    clock->shown = 0.0f;
    clock->filtered = VBLANK;
    clock->started = 0;
    clock->frames = 0;
}

float credits_clock_step(credits_clock_t *clock, float wall, unsigned vblanks) {
    if (!clock->started) {   /* the first frame: the roll's time is the wall clock, the filter starts at one vblank */
        clock->started = 1;
        clock->shown = wall;
        clock->filtered = VBLANK;
        clock->frames = 0;
        return clock->shown;
    }
    const float measured = (vblanks ? (float)vblanks : 1.0f) * VBLANK;
    /* the first frames are a running mean (the roll may run at 30 or 60 frames a second: the filter must not start at the wrong speed), then the low pass */
    clock->frames++;
    const float weight = shz_clampf(shz_invf((float)clock->frames + 1.0f), CREDITS_CLOCK_SMOOTH, 1.0f);
    clock->filtered = shz_lerpf(clock->filtered, measured, weight);   /* a late frame is spread over about 200 */
    float step = clock->filtered + shz_lerpf(0.0f, wall - clock->shown, CREDITS_CLOCK_PULL);   /* back towards the true time: it ends on schedule */
    step = shz_clampf(step, clock->filtered * (1.0f - CREDITS_CLOCK_SWING), clock->filtered * (1.0f + CREDITS_CLOCK_SWING));   /* never backwards, never stopped, never lurching */
    clock->shown += step;
    return clock->shown;
}
