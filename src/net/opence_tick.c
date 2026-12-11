/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include "opence_tick.h"
#include <string.h>
#include "../dce_mem.h"

static int finite_nonnegative(float f) {
    uint32_t bits; dce_memcpy(&bits, &f, sizeof bits);
    return (bits & 0x7f800000u) != 0x7f800000u && f >= 0.0f;
}
static void clear_work(opence_tick_t *s) {
    s->fraction = 0.0f;
    s->due = s->reserved = 0;
}
static int barrier(opence_tick_t *s) {
    clear_work(s);
    if (s->epoch == UINT32_MAX) {
        s->active = s->player_ready = s->correction = 0;
        s->reset_pending = 1;
        opence_clock_reset(&s->clock);
        return 0;
    }
    ++s->epoch;
    s->reset_pending = 1;
    return 1;
}
static int same_player(const opence_tick_identity_t *a,
                     const opence_tick_identity_t *b) {
    return a->connection == b->connection && a->revision == b->revision &&
        a->player == b->player && a->slot == b->slot;
}
void opence_tick_init(opence_tick_t *s) {
    if (s) dce_memset(s, 0, sizeof *s);
}
int opence_tick_start(opence_tick_t *s, uint32_t connection,
                      uint32_t revision, uint32_t tick) {
    if (!s || !connection || !revision || tick > INT32_MAX) return 0;
    uint32_t epoch = s->epoch;
    dce_memset(s, 0, sizeof *s);
    s->epoch = epoch;
    if (!barrier(s)) return 0;
    s->identity.connection = connection;
    s->identity.revision = revision;
    s->identity.player = s->identity.slot = UINT8_MAX;
    s->tick = s->target = tick;
    s->active = 1;
    opence_clock_start(&s->clock);
    return 1;
}
void opence_tick_close(opence_tick_t *s) {
    if (!s) return;
    (void)barrier(s);
    s->active = s->player_ready = s->correction = 0;
    opence_clock_reset(&s->clock);
}
static int distinct_roster(const opence_player_state_t *p) {
    for (unsigned i = 0; i < p->count; i++) {
        if (p->roster[i] >= 128) return 0;
        for (unsigned k = 0; k < i; k++) if (p->roster[k] == p->roster[i]) return 0;
    }
    return 1;
}
int opence_tick_bind(opence_tick_t *s, const opence_player_state_t *p) {
    if (!s || !s->active) return -1;
    if (!p || !p->active || p->content_revision != s->identity.revision ||
        p->count < 1 || p->count > OPENCE_PLAYER_SLOTS || p->local_slot >= p->count || !distinct_roster(p)) {
        opence_tick_close(s);
        return -1;
    }
    opence_tick_identity_t next = s->identity;
    next.player = p->roster[p->local_slot]; next.slot = p->local_slot;
    if (s->player_ready && !same_player(&s->identity, &next)) {
        opence_tick_close(s);
        return -1;
    }
    s->identity = next;
    s->player_ready = 1;
    return 1;
}
opence_clock_decision_t opence_tick_observe(opence_tick_t *s,
                                          const opence_clock_update_t *v) {
    if (!s || !s->active || !v) return OPENCE_CLOCK_HOLD;
    uint32_t target = s->correction ? s->target : s->tick;
    opence_clock_decision_t d = opence_clock_observe(&s->clock, target, v, &target);
    if (d == OPENCE_CLOCK_CORRECT) {
        if (!barrier(s)) return OPENCE_CLOCK_HOLD;
        s->target = target;
        s->correction = 1;
    }
    return d;
}
int opence_tick_ack_reset(opence_tick_t *s, uint32_t epoch) {
    if (!s || !s->active || !s->player_ready || !s->reset_pending ||
        !epoch || epoch != s->epoch) return 0;
    if (s->correction) s->tick = s->target;
    s->correction = s->reset_pending = 0;
    clear_work(s);
    return 1;
}
int opence_tick_frame(opence_tick_t *s, float seconds) {
    if (!s || !finite_nonnegative(seconds)) return -1;
    if (s->due || s->reserved) return -1;
    if (!s->active || !s->player_ready || s->reset_pending) {
        clear_work(s);
        return 0;
    }
    if (s->tick >= INT32_MAX) return -1;
    unsigned whole;
    float remainder;
    /* Native large-frame cap discards all leftover when floor(dt*30)>30.
     * Short-circuit >2s avoids overflow even for finite FLT_MAX input. Below
     * that bound, unsigned truncation is exactly floor for nonnegative <=61;
     * no vector math or libm call is needed (SH4ZAM has no work to replace). */
    if (seconds > 2.0f) {
        whole = OPENCE_TICK_MAX_FRAME + 1u; remainder = 0.0f;
    } else {
        float elapsed = seconds + s->fraction;
        whole = (unsigned)(elapsed * (float)OPENCE_CLOCK_TICKS_PER_SECOND);
        remainder = whole > OPENCE_TICK_MAX_FRAME ? 0.0f :
            elapsed - (float)whole / (float)OPENCE_CLOCK_TICKS_PER_SECOND;
        if (remainder < 0.0f) remainder = 0.0f;
    }
    s->fraction = remainder;
    if (opence_clock_held(&s->clock)) return 0;
    unsigned due = whole > OPENCE_TICK_MAX_FRAME ? OPENCE_TICK_MAX_FRAME : whole;
    unsigned room = (uint32_t)INT32_MAX - s->tick;
    if (due > room) due = room;
    s->due = (uint8_t)due;
    return (int)due;
}
int opence_tick_begin(opence_tick_t *s, opence_tick_token_t *t) {
    if (!s || !t || !s->active || !s->player_ready || s->reset_pending ||
        opence_clock_held(&s->clock) || !s->due || s->reserved) return 0;
    t->identity = s->identity; t->epoch = s->epoch; t->tick = s->tick;
    s->reserved = 1;
    return 1;
}
int opence_tick_complete(opence_tick_t *s, const opence_tick_token_t *t) {
    if (!s || !t || !s->active || !s->player_ready || s->reset_pending ||
        opence_clock_held(&s->clock) || !s->due || !s->reserved ||
        t->epoch != s->epoch || t->tick != s->tick ||
        !same_player(&t->identity, &s->identity) || s->tick >= INT32_MAX) return 0;
    ++s->tick; --s->due; s->reserved = 0;
    return 1;
}
