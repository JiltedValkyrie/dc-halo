#include "frame_pace.h"
#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

unsigned frame_pace_interval(int frame_rate) { return frame_rate ? 1u : FRAME_PACE_CAP30; }

unsigned frame_pace_remaining(uint32_t vbl_now, uint32_t vbl_last, unsigned interval) {
    const uint32_t passed = vbl_now - vbl_last;   /* unsigned: a wrapped counter still counts forward */
    return passed >= interval || passed > 0x7fffffffu ? 0u : interval - passed;
}

float frame_pace_dt(unsigned interval, float measured) {
    if (interval == FRAME_PACE_CAP30 && shz_fabsf(measured - FRAME_PACE_FRAME_30) < 0.004f) return FRAME_PACE_FRAME_30;
    return measured;
}

void frame_pace_auto_init(frame_pace_auto_t *a) {
    const frame_pace_auto_t zero = { 1u, 0u, 0u, 0u, FRAME_PACE_HOLD, FRAME_PACE_FAST_FAIL, 0u, 0u };
    *a = zero;
}

int frame_pace_auto_step(frame_pace_auto_t *a, uint32_t took, uint32_t work_us) {
    if (a->interval == 1u) {
        if (a->since_rise < FRAME_PACE_FAST_FAIL) a->since_rise++;
        if (took > 1u) a->misses++;
        if (a->misses >= FRAME_PACE_DROP_MISSES) {
            a->hold = a->since_rise < FRAME_PACE_FAST_FAIL ? (a->hold * 2u > FRAME_PACE_HOLD_MAX ? FRAME_PACE_HOLD_MAX : a->hold * 2u) : FRAME_PACE_HOLD;
            a->interval = FRAME_PACE_CAP30; a->frames = a->misses = a->calm = 0u; a->drops++;
            return 1;
        }
        if (++a->frames >= FRAME_PACE_WINDOW) a->frames = a->misses = 0u;
        return 0;
    }
    a->calm = took <= FRAME_PACE_CAP30 && work_us < FRAME_PACE_CALM_US ? a->calm + 1u : 0u;
    if (a->calm < a->hold) return 0;
    a->interval = 1u; a->calm = a->frames = a->misses = a->since_rise = 0u; a->rises++;
    return -1;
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

unsigned frame_pace_wait(unsigned interval) {
    if (!vbl_hooked) {
        vbl_hook();   /* the first present: nothing to wait for */
        return 0u;
    }
    while (frame_pace_remaining(vbl_count, vbl_last, interval)) thd_pass();
    const uint32_t now = vbl_count, took = now - vbl_last;
    vbl_last = now;
    return took;
}
#endif
