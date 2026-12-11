/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include "opence_clock.h"
#include <string.h>
#include "../dce_mem.h"

static uint32_t be32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 |
           (uint32_t)p[2] << 8 | p[3];
}
/* Conversion defined for every wire bit pattern, without implementation-defined
 * unsigned->signed conversion or an unaligned network-endian struct cast. */
static int32_t signed32(uint32_t u) {
    return u <= INT32_MAX ? (int32_t)u : -1 - (int32_t)(UINT32_MAX - u);
}
int opence_clock_decode(opence_clock_update_t *out, const uint8_t *p, size_t n) {
    if (!out || !p || n < OPENCE_CLOCK_MIN_FRAME || n > OPENCE_CLOCK_MAX_FRAME) return 0;
    unsigned header = (unsigned)p[0] << 8 | p[1];
    if ((header >> 4) != n || (header & 15u) != 12u || p[2] != 1 || p[n-1] != 20) return 0;
    unsigned count = p[15];
    if (count > OPENCE_CLOCK_MAX_ACTIONS || n != OPENCE_CLOCK_MIN_FRAME + 30u * count) return 0;
    opence_clock_update_t v = {0};
    v.update_number = be32(p + 3);
    v.random_seed = signed32(be32(p + 7));
    v.game_time = signed32(be32(p + 11));
    v.action_count = (uint16_t)count;
    *out = v;
    return 1;
}
void opence_clock_reset(opence_clock_t *s) {
    if (s) dce_memset(s, 0, sizeof *s);
}
void opence_clock_start(opence_clock_t *s) {
    if (s) { opence_clock_reset(s); s->active = s->pending = 1; }
}
int opence_clock_held(const opence_clock_t *s) {
    return !s || !s->active || s->pending;
}
opence_clock_decision_t opence_clock_observe(opence_clock_t *s,
    uint32_t current, const opence_clock_update_t *v, uint32_t *target) {
    if (!s || !v || !target || !s->active) return OPENCE_CLOCK_HOLD;
    s->next_update_number = v->update_number + 1u;
    if (v->game_time >= 0 && v->game_time <= OPENCE_CLOCK_MAX_TIME) {
        uint32_t host = (uint32_t)v->game_time;
        unsigned threshold = s->pending ? 0u : OPENCE_CLOCK_TICKS_PER_SECOND;
        s->pending = 0;
        /* Subtraction after order check avoids native signed current+30 overflow. */
        if (host > current && host - current > threshold) {
            *target = host;
            return OPENCE_CLOCK_CORRECT;
        }
    }
    return s->pending ? OPENCE_CLOCK_HOLD : OPENCE_CLOCK_UNCHANGED;
}
