#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include "frame_pace.h"

int main(void) {
    assert(frame_pace_interval(0) == 2 && frame_pace_interval(1) == 1);
    /* swap interval 2: a frame presented at vblank 10 waits for 12 */
    assert(frame_pace_remaining(10, 10, 2) == 2 && frame_pace_remaining(11, 10, 2) == 1 && frame_pace_remaining(12, 10, 2) == 0);
    assert(frame_pace_remaining(15, 10, 2) == 0);                          /* a slow frame never waits */
    assert(frame_pace_remaining(10, 10, 1) == 1 && frame_pace_remaining(11, 10, 1) == 0);   /* uncapped: the next vblank at most */
    assert(frame_pace_remaining(0, 0xffffffffu, 2) == 1 && frame_pace_remaining(1, 0xffffffffu, 2) == 0);   /* the counter wraps */
    assert(frame_pace_remaining(5, 9, 2) == 0);                            /* a counter that went backwards (hook restarted): present */
    /* a simulated run: frames that take 20 ms of CPU (a vblank is 16.67 ms) present every second vblank = 30 fps */
    uint32_t vbl = 0, last = 0;
    int presented = 0;
    for (int frame = 0; frame < 60; frame++) {
        vbl += 2;   /* 20 ms of work, then the wait up to the interval */
        while (frame_pace_remaining(vbl, last, 2)) vbl++;
        assert(vbl - last == 2);
        last = vbl; presented++;
    }
    assert(presented == 60 && vbl == 120);   /* 60 frames over 120 vblanks = 2 s */
    /* the viewer's dt: exactly 1/30 near it at the cap, measured otherwise */
    assert(frame_pace_dt(2, 0.0333f) == FRAME_PACE_FRAME_30 && frame_pace_dt(2, 0.0337f) == FRAME_PACE_FRAME_30);
    assert(frame_pace_dt(2, 0.050f) == 0.050f && frame_pace_dt(2, 0.0166f) == 0.0166f);
    assert(frame_pace_dt(1, 0.0333f) == 0.0333f);
    /* AUTO pacing: 60 holds through a lone missed vblank, locks to 30 on a run of them, comes back only after 2 s of calm frames */
    frame_pace_auto_t a;
    frame_pace_auto_init(&a);
    assert(a.interval == 1u);
    for (int i = 0; i < 100; i++) assert(frame_pace_auto_step(&a, i % 40 == 0 ? 2u : 1u, 9000u) == 0);   /* a hitch now and then: still 60 */
    assert(a.interval == 1u && a.drops == 0u);
    assert(frame_pace_auto_step(&a, 2u, 18000u) == 0 && frame_pace_auto_step(&a, 1u, 18000u) == 0 && frame_pace_auto_step(&a, 2u, 18000u) == 0);
    assert(frame_pace_auto_step(&a, 3u, 18000u) == 1 && a.interval == 2u && a.drops == 1u && a.hold == FRAME_PACE_HOLD);   /* third miss in the window: steady 30 */
    for (unsigned i = 0; i < 200; i++) assert(frame_pace_auto_step(&a, 2u, 13000u) == 0);   /* busy but fitting 30: stays locked */
    for (unsigned i = 0; i + 1 < FRAME_PACE_HOLD; i++) assert(frame_pace_auto_step(&a, 2u, 8000u) == 0);
    assert(frame_pace_auto_step(&a, 3u, 8000u) == 0 && a.calm == 0u);   /* a slow locked frame restarts the calm count */
    for (unsigned i = 0; i + 1 < FRAME_PACE_HOLD; i++) assert(frame_pace_auto_step(&a, 2u, 8000u) == 0);
    assert(frame_pace_auto_step(&a, 2u, 8000u) == -1 && a.interval == 1u && a.rises == 1u);   /* 2 s calm: 60 again */
    for (int i = 0; i < 3; i++) frame_pace_auto_step(&a, 2u, 18000u);   /* fails at once: the hold doubles */
    assert(a.interval == 2u && a.hold == 2u * FRAME_PACE_HOLD);
    for (int r = 0; r < 6; r++) {   /* repeated quick failures cap at 16 s */
        while (frame_pace_auto_step(&a, 2u, 8000u) != -1) {}
        for (int i = 0; i < 3; i++) frame_pace_auto_step(&a, 2u, 18000u);
    }
    assert(a.interval == 2u && a.hold == FRAME_PACE_HOLD_MAX);
    while (frame_pace_auto_step(&a, 2u, 8000u) != -1) {}
    for (unsigned i = 0; i < FRAME_PACE_FAST_FAIL + 10u; i++) assert(frame_pace_auto_step(&a, 1u, 9000u) == 0);   /* 60 lasted: the next lock holds 2 s again */
    for (int i = 0; i < 3; i++) frame_pace_auto_step(&a, 2u, 18000u);
    assert(a.interval == 2u && a.hold == FRAME_PACE_HOLD);
    puts("frame_pace ok");
    return 0;
}
