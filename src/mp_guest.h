/* Guest state setters, never gameplay actions. OpenCE network_distributed.c
 * distributed_handle_unit_state / player_statistics and network_objects.c
 * distributed_client_apply_inventory assign host state without replaying kills
 * or pickups. Prediction reconciliation and its round-trip inventory holdback
 * are separate: these setters establish the authoritative baseline only.
 * No allocation or static storage. Call only with a validated v3 envelope. */
#ifndef DCE_MP_GUEST_H
#define DCE_MP_GUEST_H
#include "mp_authority.h"
#include "mp_level.h"
#include "dce_mem.h"

/* Local slots: 0 this console, the rest as mp_snapshot_slot. Scores come from RULES, life and clock from SNAP. */
static inline void mp_guest_rules(mp_match_t *m, const mp_authority_t *a,
        const mp_snapshot_t *pose, unsigned me) {
    m->game.tick = a->rules_tick; m->game.over = a->over;
    for (unsigned local = 0; local < m->game.count && local < NET_MAX_PLAYERS; local++) {
        const unsigned wire = (unsigned)mp_snapshot_slot(me, local);
        const mp_authority_player_t *s = &a->player[wire];
        mp_player_t *p = &m->game.p[local];
        p->alive = (pose->wire[wire].flags & NET_SNAP_ALIVE) != 0;
        if (a->rules_valid) p->in_game = (a->in_game >> wire) & 1u;
        if (pose->wire[wire].unit_flags & NET_SNAP_UNIT_GONE) { p->in_game = 0; p->alive = 0; }
        p->score = s->score; p->respawn_timer = s->respawn; p->speed = s->speed;
        p->kills = s->kills; p->deaths = s->deaths;
        p->suicides = s->suicides; p->betrayals = s->betrayals;
        /* FFA teams are player slots; team games retain red/blue identity. */
        p->team = m->game.v.teams ? (int8_t)s->team : (int8_t)local;
        m->hook.team[mp_faction_of((int)local)] = p->team;
        m->game.team_score[local] = m->game.v.teams ? (local < 2u ? a->team_score[local] : 0) : s->score;
    }
}

/* Direct inventory assignment avoids weapon_select's stop_reload/store_slot:
 * those are gameplay operations and could credit rounds from the old gun. */
static inline int mp_guest_inventory(weapon_t *w, uint8_t slots[NET_INPUT_WEAPONS],
        const mp_authority_player_t *s, int selected) {
    const unsigned kind = selected >= 0 && (unsigned)selected < MP_AUTH_WEAPONS ? s->weapon[selected].kind : WPN_TYPES;
    const int changed = w->kind != kind;
    if (changed) { dce_memset(w, 0, sizeof *w); w->kind = kind; }
    dce_memset(w->slots, 0, sizeof w->slots);
    dce_memset(slots, WPN_TYPES, NET_INPUT_WEAPONS);
    for (unsigned i = 0; i < MP_AUTH_WEAPONS; i++) {
        const mp_authority_weapon_t *v = &s->weapon[i];
        if (v->kind >= WPN_TYPES) continue;
        slots[i] = v->kind;
        weapon_slot_t *d = &w->slots[v->kind];
        d->owned = 1; d->mag = v->mag; d->reserve = v->reserve;
        d->heat = (float)v->heat * (1.0f / 255.0f); d->age = (float)v->age * (1.0f / 255.0f);
        d->overheated = v->overheated;
    }
    if (kind < WPN_TYPES) {
        const weapon_slot_t *v = &w->slots[kind];
        w->mag = v->mag; w->reserve = v->reserve; w->heat = v->heat; w->age = v->age; w->overheated = v->overheated;
    } else { w->mag = w->reserve = 0; w->heat = w->age = 0.0f; w->overheated = 0; }
    w->reload_t = (float)s->reload_ticks * GP_STEP;
    w->cooldown = (float)s->cooldown_ticks * GP_STEP;
    w->charge_t = (float)s->charge_ticks * GP_STEP;
#if WPN_H2_KINDS
    if (kind < WPN_TYPES && s->off_active) {   /* #530: the gun in the left hand, the host's numbers */
        weapon_off_t *o = &w->off;
        if (!o->active || o->kind != s->off.kind) dce_memset(o, 0, sizeof *o);
        o->active = 1; o->kind = s->off.kind; o->mag = s->off.mag; o->reserve = s->off.reserve;
        o->heat = (float)s->off.heat * (1.0f / 255.0f); o->age = (float)s->off.age * (1.0f / 255.0f);
        o->overheated = s->off.overheated; o->reload_t = (float)s->off_reload_ticks * GP_STEP;
    } else dce_memset(&w->off, 0, sizeof w->off);
#endif
    return changed;
}

/* The guest's frame runs no weapon_update, so its own shot shows only in the host's numbers. A shot alone lowers the magazine (weapon.c:1093) or raises the heat (:1094)
 * of the same weapon in the same hand; a reload, pickup or respawn raises the magazine, and a swap or new life is ruled out here. Compare before and after mp_guest_inventory. */
static inline int mp_guest_own_shot(const weapon_t *w, unsigned was_kind, int was_mag, float was_heat, int was_selected, int selected, int new_life) {
    if (new_life || selected != was_selected || w->kind != was_kind || w->kind >= WPN_TYPES) return 0;
    return w->mag < was_mag || w->heat > was_heat;
}

#if WPN_H2_KINDS
/* #530: the left gun's shot, as mp_guest_own_shot reads the right one: its magazine fell or its heat rose since the last SNAP, same gun. */
static inline int mp_guest_off_shot(const weapon_t *w, int was_active, unsigned was_kind, int was_mag, float was_heat, int new_life) {
    return !new_life && was_active && w->off.active && w->off.kind == was_kind && (w->off.mag < was_mag || w->off.heat > was_heat);
}
#endif

static inline void mp_guest_player(gameplay_player_t *p, const net_snap_player_t *s,
        const mp_authority_player_t *a) {
    p->dead = !(s->flags & NET_SNAP_ALIVE);
    p->health = s->body * 100.0f; p->shield = s->shield * 100.0f;
    p->over_charging = (s->flags & NET_SNAP_SHIELD_OVER_CHARGING) != 0;
    /* No client recharge runs. This is the HUD's charging state, not a claim
     * about the host's unsent exact shield-stun countdown. */
    p->hurt_delay = (s->flags & NET_SNAP_SHIELD_CHARGING) ? 0.0f : GP_STEP;
    p->camo = s->camo;
    p->grenades = a->grenades; p->plasma_grenades = a->plasma; p->grenade_type = a->grenade_type;
}

static inline void mp_guest_actor(gameplay_actor_t *p, const net_snap_player_t *s) {
    dce_memcpy(p->pos, s->pos, sizeof p->pos); dce_memcpy(p->vel, s->vel, sizeof p->vel);
    p->yaw = s->yaw;
    p->health = s->body * p->max_body; p->shield = s->shield * p->max_shield;
    p->dcrouch = (uint8_t)((p->dcrouch & ~GP_DCROUCH_DOWN) | ((s->buttons & NET_INPUT_CROUCH) ? GP_DCROUCH_DOWN : 0));
}
#endif
