#include "frame_pace.h"
#include <math.h>

unsigned frame_pace_interval(int frame_rate) { return frame_rate ? 1u : FRAME_PACE_CAP30; }

unsigned frame_pace_remaining(uint32_t vbl_now, uint32_t vbl_last, unsigned interval) {
    const uint32_t passed = vbl_now - vbl_last;   /* unsigned: a wrapped counter still counts forward */
    return passed >= interval || passed > 0x7fffffffu ? 0u : interval - passed;
}

float frame_pace_dt(unsigned interval, float measured) {
    if (interval == FRAME_PACE_CAP30 && fabsf(measured - FRAME_PACE_FRAME_30) < 0.004f) return FRAME_PACE_FRAME_30;
    return measured;
}

#ifdef _arch_dreamcast
#include <kos.h>
#include <dc/vblank.h>

static volatile uint32_t vbl_count;
static uint32_t vbl_last;
static int vbl_hooked;

static void vbl_tick(uint32_t code, void *data) { (void)code; (void)data; vbl_count++; }

static void vbl_hook(void) {
    if (vbl_hooked) return;
    vbl_hooked = 1;
    vblank_handler_add(vbl_tick, NULL);
    vbl_last = vbl_count;
}

uint32_t frame_pace_count(void) {
    vbl_hook();
    return vbl_count;
}

void frame_pace_wait(unsigned interval) {
    if (!vbl_hooked) {
        vbl_hook();   /* the first present: nothing to wait for */
        return;
    }
    while (frame_pace_remaining(vbl_count, vbl_last, interval)) thd_pass();
    vbl_last = vbl_count;
}
#endif
