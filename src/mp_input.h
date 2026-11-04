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

#define MP_INPUT_BYTES (NET_INPUT_BYTES + 12u)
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

static inline void mp_input_reset(mp_input_t *s) {
    memset(s, 0, sizeof *s);
    s->weapon = s->grenade = s->zoom = NET_INPUT_NONE; s->kind = WPN_TYPES;
}

/* v1/v2 retain exactly their original 28 bytes. v3 binds delayed input to the
 * connection, agreed match and spawned life before changing any queue/RTT. */
static inline unsigned mp_input_put(uint8_t *out, unsigned proto, const net_input_t *in,
        uint32_t nonce, uint32_t seed, uint32_t life) {
    if (proto != NET_PROTO && proto != NET_PROTO_V2 && proto != NET_PROTO_LEGACY) return 0;
    net_input_put(out, in);
    if (proto != NET_PROTO) return NET_INPUT_BYTES;
    net_put32(out + NET_INPUT_BYTES, nonce);
    net_put32(out + NET_INPUT_BYTES + 4, seed);
    net_put32(out + NET_INPUT_BYTES + 8, life);
    return MP_INPUT_BYTES;
}

static inline int mp_input_take(net_input_host_t *host, unsigned proto,
        uint32_t nonce, uint32_t seed, uint32_t life, const uint8_t *data,
        unsigned len, int32_t host_tick) {
    if (proto == NET_PROTO) {
        if (len != MP_INPUT_BYTES || !life || net_get32(data + NET_INPUT_BYTES) != nonce ||
                net_get32(data + NET_INPUT_BYTES + 4) != seed ||
                net_get32(data + NET_INPUT_BYTES + 8) != life) return 0;
    } else if (proto != NET_PROTO_LEGACY && proto != NET_PROTO_V2) return 0;
    net_input_t in;
    return net_input_get(&in, data, len) && net_input_host_take(host, &in, 1, host_tick);
}

static inline int mp_input_owned(const mp_authority_player_t *a, int slot) {
    return slot >= 0 && (unsigned)slot < MP_AUTH_WEAPONS && a->weapon[slot].kind < WPN_TYPES;
}

/* One controls sample, even when this frame completes no simulation tick.
 * Desired selectors survive a delayed snapshot until the selected item is
 * removed/replaced. No weapon, inventory, ammo or gameplay object is mutated. */
static inline void mp_input_sample(mp_input_t *s, const controls_out_t *co,
        const net_snap_player_t *pose, const mp_authority_player_t *a,
        const uint8_t zooms[MP_AUTH_WEAPONS], float yaw, float pitch,
        int crouch, int blocked, net_action_t *out) {
    const int alive = a && pose && a->life && (pose->flags & NET_SNAP_ALIVE);
    if (alive && (!s->valid || s->life != a->life)) {
        s->life = a->life; s->valid = 1; s->pending = 0; s->action_ticks = 0;
        net_input_guest_reset(&s->history);
        s->weapon = pose->weapon; s->grenade = (int8_t)a->grenade_type; s->zoom = a->zoom;
        s->kind = mp_input_owned(a, s->weapon) ? a->weapon[s->weapon].kind : WPN_TYPES;
    }
    memset(out, 0, sizeof *out);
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
    unsigned levels = mp_input_owned(a, s->weapon) ? zooms[s->weapon] : 0;
    if (levels > 128u) levels = 128u; /* signed wire index: 0..127 */
    if (a->reload_ticks || s->zoom >= (int)levels) s->zoom = NET_INPUT_NONE;
    if ((co->pressed & (1u << ACT_ZOOM)) && levels && !a->reload_ticks)
        s->zoom = s->zoom + 1 < (int)levels ? (int8_t)(s->zoom + 1) : NET_INPUT_NONE;
    out->weapon = s->weapon; out->grenade = s->grenade; out->zoom = s->zoom;
    out->throttle_i = co->value[ACT_FORWARD] - co->value[ACT_BACK];
    out->throttle_j = co->value[ACT_STRAFE_LEFT] - co->value[ACT_STRAFE_RIGHT];
    out->trigger = co->value[ACT_FIRE];
    if (crouch) out->flags |= NET_INPUT_CROUCH;
    if (co->held & (1u << ACT_FIRE)) out->flags |= NET_INPUT_FIRE;
    if (co->held & (1u << ACT_RELOAD)) out->flags |= NET_INPUT_ACTION | NET_INPUT_RELOAD;
    if (co->held & (1u << ACT_GRENADE)) out->flags |= NET_INPUT_GRENADE | NET_INPUT_SECONDARY;
    if (co->pressed & (1u << ACT_JUMP)) s->pending |= NET_INPUT_JUMP;
    if (co->pressed & (1u << ACT_MELEE)) s->pending |= NET_INPUT_MELEE;
    if (co->pressed & (1u << ACT_FIRE)) s->pending |= NET_INPUT_FIRE;
    if (co->pressed & (1u << ACT_RELOAD)) s->pending |= NET_INPUT_ACTION | NET_INPUT_RELOAD;
    if (co->pressed & (1u << ACT_GRENADE)) s->pending |= NET_INPUT_GRENADE | NET_INPUT_SECONDARY;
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
