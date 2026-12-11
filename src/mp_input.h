/* DCE guest controls -> the existing OpenCE-shaped input queue. OpenCE
 * player_control.c:698-727 keeps desired inventory selection; distributed_client_
 * send_inputs sends completed ticks, with four ticks of button history.
 * DCE samples controls once per render: pending presses belong to the newest
 * completed tick, including a catch-up frame. Never send a catch-up burst.
 * This is input transport, not prediction replay or gameplay acceptance. */
#ifndef DCE_MP_INPUT_H
#define DCE_MP_INPUT_H
#include "controls.h"
#include "mp_authority.h"
#include "net_rate.h"
#include "dce_mem.h"

#define MP_INPUT_BYTES (NET_INPUT_BYTES + 32u)
#define MP_INPUT_SWAP_TICKS 7u /* level.c SWAP_HOLD_TICKS, action-held pickup */
_Static_assert(MP_INPUT_BYTES <= NET_MAX_PAYLOAD, "match input payload fits");

typedef struct {
    net_input_guest_t history;
    net_rate_t rate;
    uint32_t tick, life;
    uint16_t pending;
    int8_t weapon, grenade, zoom;
    uint8_t kind, valid, action_ticks;
} mp_input_t;
_Static_assert(sizeof(mp_input_t) == 32, "guest input state budget");

/* Completed guest endpoint, not a claim that the host replayed this input.
 * Sent with v3 INPUT so positions cannot outrun the modem's packet cadence. */
typedef struct {
    uint32_t tick, life;
    float pos[3], vel[3];
    uint8_t valid;
} mp_input_prediction_t;
_Static_assert(sizeof(mp_input_prediction_t) == 36, "pending prediction budget");

static inline int mp_input_prediction_valid(const mp_input_prediction_t *p) {
    for (unsigned k = 0; k < 3; k++) {
        uint32_t pos, vel;
        dce_memcpy(&pos, &p->pos[k], 4); dce_memcpy(&vel, &p->vel[k], 4);
        if (!net_finite_bits(pos) || !net_finite_bits(vel) ||
                shz_fabsf(p->pos[k]) > NET_SNAP_WORLD_BOUND) return 0;
    }
    return 1;
}

static inline void mp_input_reset(mp_input_t *s) {
    dce_memset(s, 0, sizeof *s);
    s->weapon = s->grenade = s->zoom = NET_INPUT_NONE; s->kind = WPN_TYPES;
}

/* v1/v2 retain exactly their original 28 bytes. v3 binds delayed input to the
 * connection, agreed match and spawned life before changing any queue/RTT. */
static inline unsigned mp_input_put(uint8_t *out, unsigned proto, const net_input_t *in,
        uint32_t nonce, uint32_t seed, uint32_t life, const mp_input_prediction_t *prediction) {
    if (proto != NET_PROTO && proto != NET_PROTO_V2 && proto != NET_PROTO_LEGACY) return 0;
    if (proto == NET_PROTO && prediction && prediction->valid &&
            (prediction->tick != in->tick || prediction->life != life || !mp_input_prediction_valid(prediction))) return 0;
    net_input_put(out, in);
    if (proto != NET_PROTO) return NET_INPUT_BYTES;
    net_put32(out + NET_INPUT_BYTES, nonce);
    net_put32(out + NET_INPUT_BYTES + 4, seed);
    net_put32(out + NET_INPUT_BYTES + 8, life);
    uint8_t *p = out + NET_INPUT_BYTES + 12;
    dce_memset(p, 0, 20);
    if (prediction && prediction->valid) {
        for (unsigned k = 0; k < 3; k++) {
            net_put_f32(p + 4*k, prediction->pos[k]);
            net_put16(p + 12 + 2*k, (uint16_t)net_snap_part_pack(prediction->vel[k], NET_SNAP_VELOCITY_SCALE));
        }
        p[18] = 1;
    }
    return MP_INPUT_BYTES;
}

#if defined(NET_MODEM_DIAG) && NET_MODEM_DIAG
extern uint32_t mp_input_rej[7];   /* test image, level.c: 0 length, 1 nonce, 2 seed, 3 life, 4 prediction, 5 tick already had, 6 other */
#define MP_INPUT_REJECT(n) (mp_input_rej[n]++, 0)
#else
#define MP_INPUT_REJECT(n) 0
#endif
static inline int mp_input_take(net_input_host_t *host, unsigned proto,
        uint32_t nonce, uint32_t seed, uint32_t life, const uint8_t *data,
        unsigned len, int32_t host_tick, mp_input_prediction_t *prediction) {
    mp_input_prediction_t next = {0};
    if (proto == NET_PROTO) {
        if (len != MP_INPUT_BYTES) return MP_INPUT_REJECT(0);
        if (net_get32(data + NET_INPUT_BYTES) != nonce) return MP_INPUT_REJECT(1);
        if (net_get32(data + NET_INPUT_BYTES + 4) != seed) return MP_INPUT_REJECT(2);
        if (!life || net_get32(data + NET_INPUT_BYTES + 8) != life) return MP_INPUT_REJECT(3);
        const uint8_t *p = data + NET_INPUT_BYTES + 12;
        if (p[18] > 1 || p[19]) return MP_INPUT_REJECT(4);
        if (p[18]) {
            next.valid = 1; next.life = life; next.tick = net_get32(data + 4);
            for (unsigned k = 0; k < 3; k++) {
                if (!net_finite_bits(net_get32(p + 4*k))) return MP_INPUT_REJECT(4);
                next.pos[k] = net_get_f32(p + 4*k);
                next.vel[k] = (float)(int16_t)net_get16(p + 12 + 2*k) * (1.0f / NET_SNAP_VELOCITY_SCALE);
            }
            if (!mp_input_prediction_valid(&next)) return MP_INPUT_REJECT(4);
        } else {
            for (unsigned k = 0; k < 18; k++) if (p[k]) return MP_INPUT_REJECT(4);
        }
    } else if (proto != NET_PROTO_LEGACY && proto != NET_PROTO_V2) return 0;
    net_input_t in;
    if (!net_input_get(&in, data, len)) return MP_INPUT_REJECT(6);
    const int had_tick = host->valid && (int32_t)(in.tick - host->last_tick) <= 0;
    if (!net_input_host_take(host, &in, 1, host_tick)) { (void)had_tick; return MP_INPUT_REJECT(had_tick ? 5 : 6); }
    if (prediction) *prediction = next;
    return 1;
}

static inline int mp_input_owned(const mp_authority_player_t *a, int slot) {
    return slot >= 0 && (unsigned)slot < MP_AUTH_WEAPONS && a->weapon[slot].kind < WPN_TYPES;
}

/* One controls sample, even when this frame completes no simulation tick.
 * Desired selectors survive a delayed snapshot until the selected item is
 * removed/replaced. No weapon, inventory, ammo or gameplay object is mutated. */
static inline void mp_input_sample(mp_input_t *s, const controls_out_t *co,
        const net_snap_player_t *pose, const mp_authority_player_t *a,
        const uint8_t zooms[MP_AUTH_WEAPONS], uint8_t no_grenades, float yaw, float pitch,
        int crouch, int blocked, net_action_t *out) {
    const int alive = a && pose && a->life && (pose->flags & NET_SNAP_ALIVE);
    if (alive && (!s->valid || s->life != a->life)) {
        s->life = a->life; s->valid = 1; s->pending = 0; s->action_ticks = 0;
        net_input_guest_reset(&s->history);
        s->weapon = pose->weapon; s->grenade = (int8_t)a->grenade_type; s->zoom = a->zoom;
        s->kind = mp_input_owned(a, s->weapon) ? a->weapon[s->weapon].kind : WPN_TYPES;
    }
    dce_memset(out, 0, sizeof *out);
    out->yaw = yaw; out->pitch = pitch;
    out->weapon = out->grenade = out->zoom = NET_INPUT_NONE;
    if (!alive || blocked) {
        s->pending = 0; s->action_ticks = 0; net_input_guest_reset(&s->history);
        return;
    }
    if (!mp_input_owned(a, s->weapon) || a->weapon[s->weapon].kind != s->kind) {
        s->weapon = pose->weapon; s->zoom = NET_INPUT_NONE;
    }
    if (co->pressed & (1u << ACT_SWITCH_WEAPON)) {
        for (unsigned n = 1; n <= MP_AUTH_WEAPONS; n++) {
            const int slot = (s->weapon + (int)n + MP_AUTH_WEAPONS) % MP_AUTH_WEAPONS;
            if (mp_input_owned(a, slot)) { s->weapon = (int8_t)slot; break; }
        }
        s->zoom = NET_INPUT_NONE;
    }
    s->kind = mp_input_owned(a, s->weapon) ? a->weapon[s->weapon].kind : WPN_TYPES;
    if (s->grenade != 0 && s->grenade != 1) s->grenade = (int8_t)a->grenade_type;
    const unsigned counts[2] = {a->grenades, a->plasma};
    if ((co->pressed & (1u << ACT_SWITCH_GRENADE)) || !counts[(unsigned)s->grenade])
        if (counts[1u - (unsigned)s->grenade]) s->grenade = (int8_t)(1 - s->grenade);
    unsigned levels = mp_input_owned(a, s->weapon) && !a->off_active ? zooms[s->weapon] : 0;   /* #530: no zoom with a gun in each hand */
    if (levels > 128u) levels = 128u; /* signed wire index: 0..127 */
    if (a->reload_ticks || s->zoom >= (int)levels) s->zoom = NET_INPUT_NONE;
    if ((co->pressed & (1u << ACT_ZOOM)) && levels && !a->reload_ticks)
        s->zoom = s->zoom + 1 < (int)levels ? (int8_t)(s->zoom + 1) : NET_INPUT_NONE;
    /* unit_throw_grenade_begin unzooms. Clear the desired selector too, or
     * a later INPUT would reapply the pre-throw scope without a new zoom press.
     * Rejected empty/prevented/reloading throws do not clear it. Host busy
     * feedback also discards zoom presses received during the animation. */
    if ((pose->unit_flags & MP_AUTH_THROWING) ||
            ((co->pressed & (1u << ACT_GRENADE)) && (a->grenades || a->plasma) &&
             !a->reload_ticks && mp_input_owned(a, pose->weapon) && !(no_grenades & (1u << pose->weapon))))
        s->zoom = NET_INPUT_NONE;
    out->weapon = s->weapon; out->grenade = s->grenade; out->zoom = s->zoom;
    out->throttle_i = co->value[ACT_FORWARD] - co->value[ACT_BACK];
    out->throttle_j = co->value[ACT_STRAFE_LEFT] - co->value[ACT_STRAFE_RIGHT];
    out->trigger = co->value[ACT_FIRE];
    if (crouch) out->flags |= NET_INPUT_CROUCH;
    if (co->held & (1u << ACT_FIRE)) out->flags |= NET_INPUT_FIRE;
    if (a->off_active && (co->held & (1u << ACT_ZOOM))) out->flags |= NET_INPUT_LEFT;   /* #530: ZOOM is the left gun's trigger while two guns are held (the dual map) */
    if (co->held & (1u << ACT_RELOAD)) out->flags |= NET_INPUT_ACTION | NET_INPUT_RELOAD;
    if ((co->held & (1u << ACT_GRENADE)) && !a->off_active) out->flags |= NET_INPUT_GRENADE | NET_INPUT_SECONDARY;   /* #530: no throw with both hands full */
    if (co->pressed & (1u << ACT_JUMP)) s->pending |= NET_INPUT_JUMP;
    if (co->pressed & (1u << ACT_MELEE)) s->pending |= NET_INPUT_MELEE;
    if (co->pressed & (1u << ACT_FIRE)) s->pending |= NET_INPUT_FIRE;
    if (a->off_active && (co->pressed & (1u << ACT_ZOOM))) s->pending |= NET_INPUT_LEFT;
    if (co->pressed & (1u << ACT_RELOAD)) s->pending |= NET_INPUT_ACTION | NET_INPUT_RELOAD;
    if ((co->pressed & (1u << ACT_GRENADE)) && !a->off_active) s->pending |= NET_INPUT_GRENADE | NET_INPUT_SECONDARY;
}

/* Record each completed tick's buttons, send only the newest when due. A
 * frame press stays pending through zero-tick frames and appears once, on the
 * newest tick of catch-up, so six-step frames do not age it out of four slots.
 * Lost packets recover four ticks; this is not a reliable action/event queue. */
static inline int mp_input_advance(mp_input_t *s, uint32_t tick, uint32_t host_time,
        const net_action_t *action, int local_link, int peer_link, net_input_t *out) {
    const uint32_t elapsed = tick - s->tick;
    if (!elapsed || elapsed >= 0x80000000u) return 0;
    const unsigned count = elapsed > NET_INPUT_HISTORY ? NET_INPUT_HISTORY : elapsed;
    if (elapsed > NET_INPUT_HISTORY) {
        net_input_guest_reset(&s->history);
        const uint32_t skipped = elapsed - count;
        if (action->flags & NET_INPUT_ACTION)
            s->action_ticks = skipped >= MP_INPUT_SWAP_TICKS - s->action_ticks
                ? MP_INPUT_SWAP_TICKS : (uint8_t)(s->action_ticks + skipped);
        else s->action_ticks = 0;
    }
    for (unsigned i = count; i > 0; i--) {
        net_action_t a = *action;
        if (i == 1) { a.flags |= s->pending; s->pending = 0; }
        if (a.flags & NET_INPUT_ACTION) {
            if (s->action_ticks < MP_INPUT_SWAP_TICKS) s->action_ticks++;
            if (s->action_ticks >= MP_INPUT_SWAP_TICKS) a.flags |= NET_INPUT_SWAP;
        } else s->action_ticks = 0;
        net_input_guest_tick(&s->history, 1, tick - i + 1u, host_time, &a, out);
    }
    s->tick = tick;
    return net_rate_due(&s->rate, NET_ROLE_GUEST, local_link, peer_link, tick);
}
#endif
