/* Test images only (NET_CEILING_TEST, MODEM-PLAN step 1): the host steps its SNAP rate to find the modem line's real ceiling. Simulation stays 30 Hz. Each step lasts
 * NET_CEILING_STEP_TICKS, then the last rate holds. A send falls on the tick where tick * rate / 30 crosses a whole number, so every rate meets tick multiples of 60 (all but 12.5 Hz meet those of 30).
 * Portable, host tested (tests/test_net_ceiling.py). Never built into a release: 8 B a guest. */
#ifndef DCE_NET_CEILING_H
#define DCE_NET_CEILING_H
#include <stdint.h>

#if defined(NET_CEILING_AB) && NET_CEILING_AB
/* 10 against 7.5 Hz, turn about, so a line that changes mid-session (seen 11-05: 7% loss, then 0.1%) hits both rates. 12 min, then 7.5 holds. */
#ifndef NET_CEILING_STEP_TICKS
#define NET_CEILING_STEP_TICKS 3600u   /* 120 s */
#endif
#define NET_CEILING_STEPS 6u
static const uint8_t net_ceiling_hz2[NET_CEILING_STEPS] = { 20, 15, 20, 15, 20, 15 };   /* rate x 2 */
#else
#ifndef NET_CEILING_STEP_TICKS
#define NET_CEILING_STEP_TICKS 1350u   /* 45 s */
#endif
#define NET_CEILING_STEPS 4u
static const uint8_t net_ceiling_hz2[NET_CEILING_STEPS] = { 20, 25, 30, 40 };   /* rate x 2: 10, 12.5, 15, 20 Hz */
#endif

typedef struct { uint32_t last; uint8_t valid; } net_ceiling_t;

static inline unsigned net_ceiling_step(uint32_t tick) {
    const uint32_t s = tick / NET_CEILING_STEP_TICKS;
    return s < NET_CEILING_STEPS ? (unsigned)s : NET_CEILING_STEPS - 1u;
}

static inline int net_ceiling_due(net_ceiling_t *c, uint32_t tick) {
    const uint32_t hz2 = net_ceiling_hz2[net_ceiling_step(tick)];
    if (c->valid && tick <= c->last && c->last - tick < 0x80000000u) {
        if (tick == c->last) return 0;
        c->valid = 0;   /* the tick went back: a new match */
    }
    const int due = !c->valid || tick * hz2 / 60u != c->last * hz2 / 60u;
    if (due) { c->last = tick; c->valid = 1; }
    return due;
}
#endif
