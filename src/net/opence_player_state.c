/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include "opence_player_state.h"

#include <string.h>
#include "../dce_mem.h"

/* Unsigned serial arithmetic avoids signed overflow. The transport must reset
 * on a clock discontinuity; exactly half the space is never an ordering proof.
 * Native equal-tick chunks: network_distributed.c:3984-4019. */
static int order(uint32_t now, uint32_t before)
{
    uint32_t d = now - before;
    if (!d) return 0;
    if (d == UINT32_C(0x80000000)) return 2;
    return d < UINT32_C(0x80000000) ? 1 : -1;
}

static void empty_player(opence_player_inbox_t *p)
{
    dce_memset(p, 0, sizeof(*p));
    p->native_id = p->definition_id = p->retired_id = -1;
    p->unit.unit_id = p->unit.vehicle_id = -1;
    p->unit.seat = -1; p->unit.killer = 255; p->unit.up[2] = 32767;
    p->local_unit = UINT16_MAX;
}

int opence_player_state_init(opence_player_state_t *s, uint32_t revision,
                              const uint8_t *roster, unsigned count,
                              unsigned local_slot)
{
    opence_player_state_t next;
    unsigned i, k;
    if (!s || !roster || !revision || count < 1 || count > OPENCE_PLAYER_SLOTS || local_slot >= count)
        return OPENCE_PLAYER_INVALID;
    for (i = 0; i < count; ++i) {
        if (roster[i] >= 128) return OPENCE_PLAYER_INVALID;
        for (k = 0; k < i; ++k) if (roster[k] == roster[i]) return OPENCE_PLAYER_INVALID;
    }
    dce_memset(&next, 0, sizeof(next));
    for (i = 0; i < OPENCE_PLAYER_SLOTS; ++i) {
        empty_player(&next.player[i]);
        next.roster[i] = i < count ? roster[i] : 255;
        next.player[i].unit.player = next.roster[i];
    }
    next.count = (uint8_t)count;
    next.content_revision = revision;
    next.local_slot = (uint8_t)local_slot; next.active = 1;
    *s = next;
    return 0;
}

int opence_player_state_add(opence_player_state_t *s, unsigned native)
{
    unsigned i;
    if (!s || !s->active || native >= 128) return OPENCE_PLAYER_INVALID;
    for (i = 0; i < s->count; ++i) if (s->roster[i] == native) return (int)i;
    if (s->count >= OPENCE_PLAYER_SLOTS) return OPENCE_PLAYER_INVALID;
    i = s->count;
    empty_player(&s->player[i]);
    s->roster[i] = (uint8_t)native; s->player[i].unit.player = (uint8_t)native;
    s->count = (uint8_t)(i + 1u);
    return (int)i;
}

void opence_player_state_close(opence_player_state_t *s)
{
    if (s) dce_memset(s, 0, sizeof(*s));
}

static int slot_of(const opence_player_state_t *s, uint8_t native)
{
    unsigned i;
    for (i = 0; i < s->count; ++i)
        if (s->roster[i] == native) return (int)i;
    return -1;
}

/* Reconstruct decoder defaults for fields retained only as older known state.
 * This permits exact semantic repeat checks without another resident record.
 * All records originate in the zero-initializing native decoder, including
 * padding; no floating arithmetic or approximate position test is involved. */
static void canonical(opence_unit_state_t *u)
{
    if (!(u->flags & OPENCE_UNIT_ALIVE)) {
        uint8_t player = u->player, flags = u->flags, parts = u->parts, killer = u->killer;
        dce_memset(u, 0, sizeof(*u));
        u->player = player; u->flags = flags; u->parts = parts; u->killer = killer;
        u->unit_id = u->vehicle_id = -1; u->seat = -1; u->up[2] = 32767;
        return;
    }
    if (!(u->flags & OPENCE_UNIT_PLACED)) {
        dce_memset(u->position, 0, sizeof(u->position));
        dce_memset(u->velocity, 0, sizeof(u->velocity));
        dce_memset(u->forward, 0, sizeof(u->forward));
        dce_memset(u->up, 0, sizeof(u->up)); u->up[2] = 32767;
    }
    if (!(u->flags & OPENCE_UNIT_PREDICTED)) u->predicted_tick = 0;
}

static int take_one(opence_player_state_t *s, unsigned slot, uint32_t tick,
                    const opence_unit_state_t *u,
                    opence_player_resolve_fn resolve, void *user)
{
    opence_player_inbox_t *p = &s->player[slot];
    opence_player_object_t object;
    opence_unit_state_t keep;
    int rel = p->valid & OPENCE_PLAYER_CLOCK ? order(tick, p->host_tick) : 1;
    int new_life;
    if (rel == 2) return OPENCE_PLAYER_AMBIGUOUS;
    if (rel < 0) return 0;
    if (!rel && (p->valid & OPENCE_PLAYER_WIRE)) {
        /* Sender: :3279-3324,3843-3850 sends once/player/recipient/tick.
         * Receiver :3984-4019 allows equal-tick chunks. Harden only conflicting
         * repeats of THIS player, not other players at the same host tick. */
        keep = p->unit; canonical(&keep);
        return memcmp(&keep, u, sizeof(keep)) == 0 ? 0 : OPENCE_PLAYER_AMBIGUOUS;
    }
    if (!(u->flags & OPENCE_UNIT_ALIVE)) {
        /* Native dead entries have no object ID. Do not attach this unqualified
         * death to a body first bound at the same host tick (or no body at all).
         * Death handler source: network_distributed.c:2624-2656. */
        if ((p->valid & OPENCE_PLAYER_BOUND) && (p->valid & OPENCE_PLAYER_CLOCK) && order(tick, p->life_tick) == 0)
            return OPENCE_PLAYER_AMBIGUOUS;
        if (!(p->valid & OPENCE_PLAYER_DEATH)) p->death_tick = tick;
        p->unit.flags = u->flags; p->unit.parts = u->parts;
        p->unit.killer = u->killer;
        p->unit.unit_id = -1; /* preserve absence; binding lives in native_id */
        p->valid = (uint8_t)((p->valid | OPENCE_PLAYER_CLOCK | OPENCE_PLAYER_DEATH | OPENCE_PLAYER_WIRE) &
                            ~(OPENCE_PLAYER_VITALITY | OPENCE_PLAYER_PREDICTION));
        p->host_tick = tick;
        return 1;
    }
#if defined(DCE_XP_VEHICLES) && DCE_XP_VEHICLES
    /* XP_VEHICLES: a seated unit's state (RIDING: the vehicle and the seat, no PLACED pose: network_distributed.c:1875-1879) is taken;
     * the seat it names is the level's to apply (opence_vehicles.h opence_vehicle_riding). */
    if ((u->flags & OPENCE_UNIT_PREDICTED) && slot != s->local_slot)
        return OPENCE_PLAYER_UNSUPPORTED;
#else
    if ((u->parts & OPENCE_UNIT_RIDING) ||
        ((u->flags & OPENCE_UNIT_PREDICTED) && slot != s->local_slot))
        return OPENCE_PLAYER_UNSUPPORTED;
#endif
    if (!resolve) return OPENCE_PLAYER_OBJECT;
    dce_memset(&object, 0, sizeof(object));
    if (resolve(user, u->unit_id, &object) != 1 ||
        object.native_id != u->unit_id || object.content_revision != s->content_revision ||
        object.definition_id == -1 || object.local_unit == UINT16_MAX ||
        !object.local_generation)
        return OPENCE_PLAYER_OBJECT;
    for (unsigned k = 0; k < s->count; ++k) {
        const opence_player_inbox_t *other = &s->player[k];
        if (k != slot && (other->valid & OPENCE_PLAYER_BOUND) &&
            (other->native_id == object.native_id || other->local_unit == object.local_unit))
            return OPENCE_PLAYER_OBJECT; /* on-foot humans need distinct bodies: every other bound slot */
    }
    rel = order(tick, object.creation_tick);
    if (rel == 2) return OPENCE_PLAYER_AMBIGUOUS;
    if (rel < 0) return 0;
    new_life = !(p->valid & OPENCE_PLAYER_BOUND) || p->native_id != u->unit_id;
    if (u->unit_id == p->retired_id) return 0;
    if (new_life) {
        if ((p->valid & OPENCE_PLAYER_CLOCK) && order(tick, p->host_tick) != 1)
            return OPENCE_PLAYER_AMBIGUOUS;
        if (p->valid & OPENCE_PLAYER_BOUND) {
            rel = order(object.creation_tick, p->creation_tick);
            if (rel == 2) return OPENCE_PLAYER_AMBIGUOUS;
            if (rel < 0) return 0;
        }
        /* Successful object creation precedes attachment in native
         * network_distributed.c:2661-2681. Clear the old life's prediction,
         * pose and vitality; no old native unit becomes a new DCE body. */
        int32_t retired = p->native_id;
        if (retired == -1) retired = p->retired_id;
        empty_player(p); p->retired_id = retired;
        p->native_id = object.native_id; p->definition_id = object.definition_id;
        p->local_unit = object.local_unit; p->local_generation = object.local_generation;
        p->creation_tick = object.creation_tick; p->life_tick = tick;
        p->valid = OPENCE_PLAYER_BOUND;
    } else if (object.local_generation != p->local_generation ||
               object.local_unit != p->local_unit ||
               object.definition_id != p->definition_id ||
               object.creation_tick != p->creation_tick) {
        return OPENCE_PLAYER_OBJECT; /* caller must report an actual destruction */
    }
    keep = p->unit;
    p->unit = *u;
    if (u->flags & OPENCE_UNIT_PLACED) {
        p->pose_tick = tick; p->valid |= OPENCE_PLAYER_POSE;
    } else {
        dce_memcpy(p->unit.position, keep.position, sizeof(keep.position));
        dce_memcpy(p->unit.velocity, keep.velocity, sizeof(keep.velocity));
        dce_memcpy(p->unit.forward, keep.forward, sizeof(keep.forward));
        dce_memcpy(p->unit.up, keep.up, sizeof(keep.up));
    }
    if (u->flags & OPENCE_UNIT_PREDICTED) {
        p->prediction_tick = tick; p->valid |= OPENCE_PLAYER_PREDICTION;
    } else p->unit.predicted_tick = keep.predicted_tick;
    p->host_tick = p->vitality_tick = tick;
    p->valid = (uint8_t)((p->valid | OPENCE_PLAYER_CLOCK | OPENCE_PLAYER_VITALITY | OPENCE_PLAYER_WIRE) &
                        ~OPENCE_PLAYER_DEATH);
    return 1;
}

int opence_player_state_take(opence_player_state_t *s, uint32_t revision,
                              const opence_dist_view_t *view,
                              opence_player_resolve_fn resolve, void *user)
{
    opence_player_state_t next;
    opence_unit_state_t unit;
    size_t offset = 0;
    unsigned i, seen = 0;
    int changed = 0;
    if (!s || !s->active || !revision || revision != s->content_revision || !view ||
        view->kind != OPENCE_DIST_UNITS || view->count > OPENCE_PLAYER_VIEW_MAX ||
        (!view->entries && view->size)) return OPENCE_PLAYER_INVALID;
    if (s->unit_clock) {
        int rel = order((uint32_t)view->tick, s->unit_tick);
        if (rel == 2) return OPENCE_PLAYER_AMBIGUOUS;
        if (rel < 0) return 0;
    }
    next = *s;
    for (i = 0; i < view->count; ++i) {
        int slot, result;
        if (opence_dist_unit(view, &offset, &unit) != OPENCE_DIST_OK)
            return OPENCE_PLAYER_INVALID;
        slot = slot_of(s, unit.player);
        /* A player outside this match's roster (one who joined after the load: ADD_PLAYER_INGAME, opence_lobby.c) is not drawn
         * here; its entry is read past (the parse above bounds it) so the roster's own players in the same view still apply.
         * Refusing the view froze every player and ran the world's soft-drop count to OPENCE_SOFT_RUN_MAX. */
        if (slot < 0) continue;
        if (seen & (1u << slot)) return OPENCE_PLAYER_INVALID;
        seen |= 1u << slot;
        result = take_one(&next, (unsigned)slot, (uint32_t)view->tick, &unit, resolve, user);
        if (result < 0) return result;
        changed += result;
    }
    if (offset != view->size) return OPENCE_PLAYER_INVALID;
    /* Only publish a clock with an accepted fact. A retired/unknown life must
     * not move the ordering floor and suppress the real current life later. */
    if (changed) { next.unit_tick = (uint32_t)view->tick; next.unit_clock = 1; }
    *s = next;
    return changed;
}

int opence_player_state_forget(opence_player_state_t *s, uint32_t revision,
                                int32_t native_id, uint32_t generation)
{
    unsigned i;
    int count = 0;
    if (!s || !s->active || !revision || revision != s->content_revision)
        return OPENCE_PLAYER_INVALID;
    for (i = 0; i < OPENCE_PLAYER_SLOTS; ++i) {
        opence_player_inbox_t *p = &s->player[i];
        if ((p->valid & OPENCE_PLAYER_BOUND) && p->native_id == native_id &&
            p->local_generation == generation) {
            uint32_t tick = p->host_tick;
            empty_player(p);
            p->host_tick = tick; p->valid = OPENCE_PLAYER_CLOCK;
            p->retired_id = native_id; p->unit.player = s->roster[i];
            ++count;
        }
    }
    return count;
}
