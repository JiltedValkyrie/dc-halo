/* MULTIPLAYER net snapshot: the host's match state on the wire (SNAP, F-NET-SNAPSHOT step 5b, Lead go + Parity PASS 2026-11-03). MP ELF only, header-only, no globals.
 * Host tested by tests/net_snap_test.c. The wire table is docs/archive/multiplayer/NET_PROTOCOL.md: change both together.
 *
 * Who calls it (the MULTIPLAYER match loop, game thread):
 *   host:  each send tick (BBA every tick, modem every 4th) fills a net_snap_player_t per player -> net_snap_put -> net_play_send(NET_K_SNAP);
 *   guest: net_play_poll hands each SNAP payload over -> net_snap_take (newest tick only) -> net_snap_get_player for i < the count it returned;
 *          predicted_time means something only with NET_SNAP_PREDICTED (as OpenCE). net_snap_guest_reset at each match start: the host's tick starts over.
 *
 * OpenCE (OPENCE_SOURCE; NDc = port/linux/game/network_distributed.c), CONFIRMED by Parity 2026-11-03:
 * - one entry a player: struct distributed_unit_state (NDc:295-326), filled by distributed_unit_state_from (NDc:1355-1420): player, flags (same bits, NDc:207-224),
 *   killing player (NO_PLAYER 0xFF none), unit flags (camouflaged, super camouflaged, NDc:226-232), position, velocity at 1/1024 wu a tick, body / shield vitality
 *   x VITALITY_SCALE 16384 (NDc:291, 836-848: a FRACTION, body 0..1, shield 0..3 with the overshield), predicted_time (the low 16 bits of a client tick),
 *   active_camouflage of 255.
 * - packing: distributed_vector_pack (NDc:785-807: clamp +-32767, floor(x + 0.5)), distributed_vitality_pack (NDc:836-842: clamp 0..65535), distributed_angle_pack (NDc:850).
 * - the guest checks what it is sent (distributed_point_valid: finite and within UNIT_WORLD_BOUND 32768 of the origin, network_distributed.h:152); a bad entry is skipped.
 * ADAPT (Parity 2026-11-03): facing as yaw / pitch turns in place of forward (+ up) vectors (biped only; vehicles keep forward + up when they go on the net); the held
 * weapon u8 here in place of _distributed_message_inventories (what units carry); the host-run buttons u16 per player in place of _distributed_message_relayed_actions
 * (Lead 2026-11-03: others' jump / crouch / melee / grenade / flashlight / fire animate from OpenCE's own source); camouflage the only powerup.
 * DEPARTURE (F-NET-SNAPSHOT): the 4 damage words (current / recent body / shield, NDc:317-322) are not sent: visual only (shield flare, HUD flash), 8 B a player a tick
 * to restore. The guest never runs its own shield recharge: vitality is the host's.
 * Our vitality is a PERCENT of the tag maximum (gameplay.h:363-366, overshield to 300): the caller passes percent / 100.
 * Wire (little-endian): game tick u32, then NET_SNAP_PLAYER_BYTES a player: player u8, flags u8, killer u8, unit flags u8, position f32 x 3, velocity s16 x 3,
 * yaw u16, pitch u16, body u16, shield u16, weapon s8, buttons u16, predicted_time u16, camouflage u8, pad u8. The count is the payload length.
 * Adapted from upstream multiplayer 5a23bd34 for the existing DCE v1 session.
 * NET_PROTO 5: the full entry is the receiving guest's own pose only; every other player goes in the 24 B compact entry (below, NET_PROTO.md "SNAP"). Approximate by design: 1/256 wu, 1/128 wu a tick, u8 vitality; a guest draws those bodies, it never simulates from them.
 * Memory: net_snap_guest_t 8 B, no heap. Upstream's 1,320 B SH-4 text measurement
 * has not been repeated for this branch. */
#ifndef DCE_NET_SNAP_H
#define DCE_NET_SNAP_H

#include <stdint.h>
#include <string.h>
#include "sh4zam/shz_sh4zam.h"
#include "net_proto.h"
#include "net_input.h"
#include "dce_mem.h"

#define NET_SNAP_HEAD_BYTES 4u
#define NET_SNAP_PLAYER_BYTES 37u
#define NET_SNAP_MAX_ENTRIES ((NET_MAX_PAYLOAD - NET_SNAP_HEAD_BYTES) / NET_SNAP_PLAYER_BYTES)   /* (400 - 4) / 37 = 10 in one packet */
#define NET_SNAP_NO_PLAYER 0xFFu          /* NO_PLAYER (network_distributed.h:161) */
#define NET_SNAP_VELOCITY_SCALE 1024.0f   /* DISTRIBUTED_VELOCITY_SCALE (network_distributed.h:262) */
#define NET_SNAP_VITALITY_SCALE 16384.0f  /* VITALITY_SCALE (NDc:291) */
#define NET_SNAP_WORLD_BOUND 32768.0f     /* UNIT_WORLD_BOUND (network_distributed.h:152) */
#define NET_SNAP_PART_MAX 32767.0f        /* a vector part's s16 (NDc:801) */
#define NET_SNAP_VITALITY_MAX 65535.0f    /* NDc:840 */
#define NET_SNAP_CAMO_MAX 255.0f          /* active_camouflage of 255 (NDc:1398) */
#define NET_SNAP_COMPACT_BYTES 25u        /* another player's entry, NET_PROTO 6 */
/* Presentation counters (cosmetic, F-NET-SHOT-FX): low 4 bits shots, then 2 melee swings, 2 grenade throws. Each wraps; a guest shows the change since the last SNAP it took,
 * so a lost SNAP loses no event and the byte never grows. */
#define NET_SNAP_EV_SHOT 1u
#define NET_SNAP_EV_MELEE 16u
#define NET_SNAP_EV_THROW 64u
static inline uint8_t net_snap_ev_add(uint8_t ev, unsigned which) {
    if (which == NET_SNAP_EV_SHOT) return (uint8_t)((ev & 0xF0u) | ((ev + 1u) & 0x0Fu));
    if (which == NET_SNAP_EV_MELEE) return (uint8_t)((ev & 0xCFu) | ((ev + 16u) & 0x30u));
    return (uint8_t)(ev + 64u);
}
#define NET_SNAP_COMPACT_POS 256.0f       /* s24: the whole +-32768 world at 1/256 wu */
#define NET_SNAP_COMPACT_VEL 128.0f       /* s8: +-0.99 wu a tick (30 wu/s) */
#define NET_SNAP_COMPACT_SHIELD 85.0f     /* u8: shield fraction 0..3 */
#define NET_SNAP_NO_KIND 0xFFu            /* compact: nothing held */

/* An 8-player match's full entries fit one SNAP; a larger match splits (mp_authority.h). */
_Static_assert(NET_SNAP_MAX_ENTRIES >= 8u, "every player's entry fits one SNAP");

/* flags: OpenCE's bits in OpenCE's order (NDc:207-224) */
enum {
    NET_SNAP_ALIVE = 1u << 0,             /* the player has a living unit */
    NET_SNAP_PLACED = 1u << 1,            /* ... not riding: its position is its own */
    NET_SNAP_FRIENDLY_FIRE = 1u << 2,     /* (dead) killed by a team mate */
    NET_SNAP_KILLED_BY_VEHICLE = 1u << 3, /* (dead) by an empty vehicle */
    NET_SNAP_SHIELD_DEPLETED = 1u << 4,   /* (alive) shields down */
    NET_SNAP_SHIELD_CHARGING = 1u << 5,
    NET_SNAP_SHIELD_OVER_CHARGING = 1u << 6,
    NET_SNAP_PREDICTED = 1u << 7          /* (alive) predicted_time says at which of the guest's ticks the host had it (step 5c) */
};
/* F-MP-GUEST-VOICES, a dead entry only: bits 4..6, which death cry (mp_deathvox.h mp_dv_wire). The shield and predicted bits mean nothing on a dead entry. */
#define NET_SNAP_DEAD_VOC_SHIFT 4u
#define NET_SNAP_DEAD_VOC_MASK 7u
/* unit flags (NDc:226-232) */
enum { NET_SNAP_CAMOUFLAGED = 1u << 0, NET_SNAP_SUPER_CAMOUFLAGED = 1u << 1 };
#define NET_SNAP_CARRIER (1u << 4)        /* holds the flag or ball, F-NET-MODES: 0 B, the guest knows at SNAP rate (mp_net_modes.h) */
#define NET_SNAP_UNIT_GONE (1u << 3)      /* this player's console left: no body, no scoreboard row, never back this match (bit 2 is MP_AUTH_THROWING) */

/* One player as the game uses it. */
typedef struct {
    uint8_t player, flags, killer, unit_flags;   /* killer NET_SNAP_NO_PLAYER for none */
    float pos[3];
    float vel[3];                                /* wu a tick */
    float yaw, pitch;                            /* radians: yaw 0..2 pi, pitch -pi..pi */
    float body, shield;                          /* OpenCE fraction: body 0..1, shield 0..3 (our percent / 100) */
    int8_t weapon;                               /* NET_INPUT_NONE or 0..3: the slot in the owner's own block */
    uint8_t kind;                                /* compact entry: the kind in hand, NET_SNAP_NO_KIND none */
    uint16_t buttons;                            /* the control_flags the host ran this tick */
    uint16_t predicted_time;                     /* the guest tick, low 16 bits (NET_SNAP_PREDICTED) */
    uint8_t events;                              /* compact entry and own block: NET_SNAP_EV_* counters */
    float camo;                                  /* active camouflage 0..1 */
} net_snap_player_t;

/* guest: the newest host tick taken */
typedef struct { uint8_t valid; uint32_t tick; } net_snap_guest_t;

/* ---- packing (OpenCE's rounding) ---------------------------------------------------------------------------------------------------------------------------- */

static inline int32_t net_snap_round(float x) { return (int32_t)shz_floorf(x + 0.5f); }   /* OpenCE's floor(x + 0.5); x finite and in range */

static inline int16_t net_snap_part_pack(float v, float scale) {   /* finite v, positive scale; clamp before multiply to avoid overflow */
    v = net_input_pin(v, -NET_SNAP_PART_MAX / scale, NET_SNAP_PART_MAX / scale);
    float x = v * scale;
    x = x > NET_SNAP_PART_MAX ? NET_SNAP_PART_MAX : x < -NET_SNAP_PART_MAX ? -NET_SNAP_PART_MAX : x;
    return (int16_t)net_snap_round(x);
}

static inline uint16_t net_snap_vitality_pack(float v) {           /* finite v; distributed_vitality_pack */
    v = net_input_pin(v, 0.0f, NET_SNAP_VITALITY_MAX / NET_SNAP_VITALITY_SCALE);
    float x = v * NET_SNAP_VITALITY_SCALE;
    x = shz_clampf(x, 0.0f, NET_SNAP_VITALITY_MAX);
    return (uint16_t)net_snap_round(x);
}

static inline void net_put_f32(uint8_t *b, float f) { uint32_t u; dce_memcpy(&u, &f, 4); net_put32(b, u); }
static inline float net_get_f32(const uint8_t *b) { const uint32_t u = net_get32(b); float f; dce_memcpy(&f, &u, 4); return f; }

/* ---- host --------------------------------------------------------------------------------------------------------------------------------------------------- */

/* One full entry: e has NET_SNAP_PLAYER_BYTES. */
static inline void net_snap_put_one(uint8_t *e, const net_snap_player_t *p) {
    e[0] = p->player; e[1] = p->flags; e[2] = p->killer; e[3] = p->unit_flags;
    /* Copy position words exactly; the receiver rejects invalid positions. */
    for (unsigned k = 0; k < 3; k++) { uint32_t u; dce_memcpy(&u, &p->pos[k], 4); net_put32(e + 4 + 4 * k, u); }
    for (unsigned k = 0; k < 3; k++) net_put16(e + 16 + 2 * k, (uint16_t)net_snap_part_pack(net_f32_or_zero(&p->vel[k]), NET_SNAP_VELOCITY_SCALE));
    net_put16(e + 22, net_angle_pack(net_f32_or_zero(&p->yaw))); net_put16(e + 24, net_angle_pack(net_f32_or_zero(&p->pitch)));
    net_put16(e + 26, net_snap_vitality_pack(net_f32_or_zero(&p->body))); net_put16(e + 28, net_snap_vitality_pack(net_f32_or_zero(&p->shield)));
    e[30] = (uint8_t)p->weapon;
    net_put16(e + 31, p->buttons); net_put16(e + 33, p->predicted_time);
    e[35] = (uint8_t)net_snap_round(net_input_pin(net_f32_or_zero(&p->camo), 0.0f, 1.0f) * NET_SNAP_CAMO_MAX);   /* NDc:1397-1398 */
    e[36] = 0;
}

/* tick + n entries into b (room for NET_MAX_PAYLOAD); returns the bytes, 0 when n is more than one packet holds */
static inline unsigned net_snap_put(uint8_t *b, uint32_t tick, const net_snap_player_t *pl, unsigned n) {
    if (n > NET_SNAP_MAX_ENTRIES) return 0;
    net_put32(b, tick);
    for (unsigned i = 0; i < n; i++) net_snap_put_one(b + NET_SNAP_HEAD_BYTES + i * NET_SNAP_PLAYER_BYTES, &pl[i]);
    return NET_SNAP_HEAD_BYTES + n * NET_SNAP_PLAYER_BYTES;
}

static inline uint8_t net_snap_u8_pack(float v, float scale) {   /* finite v */
    return (uint8_t)net_snap_round(net_input_pin(v * scale, 0.0f, 255.0f));
}
static inline uint8_t net_snap_buttons_pack(uint16_t b) {
    return (uint8_t)((b & (NET_INPUT_CROUCH | NET_INPUT_JUMP | NET_INPUT_LIGHT | NET_INPUT_ACTION | NET_INPUT_MELEE)) |
        ((b & NET_INPUT_FIRE) ? 4u : 0u) | ((b & NET_INPUT_GRENADE) ? 8u : 0u) | ((b & NET_INPUT_RELOAD) ? 32u : 0u));
}
static inline uint16_t net_snap_buttons_unpack(uint8_t b) {
    return (uint16_t)((b & (NET_INPUT_CROUCH | NET_INPUT_JUMP | NET_INPUT_LIGHT | NET_INPUT_ACTION | NET_INPUT_MELEE)) |
        ((b & 4u) ? NET_INPUT_FIRE : 0u) | ((b & 8u) ? NET_INPUT_GRENADE : 0u) | ((b & 32u) ? NET_INPUT_RELOAD : 0u));
}

/* Another player, as a body to draw. life: the low byte of its serial (a change is a new unit). Dead: the camo byte names the killer. */
static inline void net_snap_compact_put(uint8_t *e, const net_snap_player_t *p, uint8_t life) {
    e[0] = p->player; e[1] = p->flags; e[2] = life; e[3] = p->unit_flags;
    for (unsigned k = 0; k < 3; k++) {
        const int32_t v = net_snap_round(net_input_pin(net_f32_or_zero(&p->pos[k]), -32767.0f, 32767.0f) * NET_SNAP_COMPACT_POS);
        e[4 + 3 * k] = (uint8_t)v; e[5 + 3 * k] = (uint8_t)(v >> 8); e[6 + 3 * k] = (uint8_t)(v >> 16);
        e[13 + k] = (uint8_t)(int8_t)net_snap_round(net_input_pin(net_f32_or_zero(&p->vel[k]) * NET_SNAP_COMPACT_VEL, -127.0f, 127.0f));
    }
    net_put16(e + 16, net_angle_pack(net_f32_or_zero(&p->yaw)));
    e[18] = (uint8_t)((net_angle_pack(net_f32_or_zero(&p->pitch)) + 128u) >> 8);
    e[19] = net_snap_u8_pack(net_f32_or_zero(&p->body), 255.0f);
    e[20] = net_snap_u8_pack(net_f32_or_zero(&p->shield), NET_SNAP_COMPACT_SHIELD);
    e[21] = p->kind; e[22] = net_snap_buttons_pack(p->buttons);
    e[23] = (p->flags & NET_SNAP_ALIVE) ? net_snap_u8_pack(net_f32_or_zero(&p->camo), NET_SNAP_CAMO_MAX) : p->killer;
    e[24] = p->events;
}

/* 0: bad player or killer (the whole SNAP is refused by the caller). Position cannot leave the world: s24 at 1/256 wu. */
static inline int net_snap_compact_get(net_snap_player_t *p, uint8_t *life, const uint8_t *e) {
    dce_memset(p, 0, sizeof *p);
    p->player = e[0]; p->flags = e[1]; *life = e[2]; p->unit_flags = e[3];
    p->killer = (p->flags & NET_SNAP_ALIVE) ? NET_SNAP_NO_PLAYER : e[23];
    if (p->player >= NET_MAX_PLAYERS || (p->killer != NET_SNAP_NO_PLAYER && p->killer >= NET_MAX_PLAYERS)) return 0;
    for (unsigned k = 0; k < 3; k++) {
        const uint32_t u = (uint32_t)e[4 + 3 * k] | (uint32_t)e[5 + 3 * k] << 8 | (uint32_t)e[6 + 3 * k] << 16;
        p->pos[k] = (float)((int32_t)(u << 8) >> 8) / NET_SNAP_COMPACT_POS;
        p->vel[k] = (float)(int8_t)e[13 + k] / NET_SNAP_COMPACT_VEL;
    }
    p->yaw = net_angle_unpack(net_get16(e + 16), 0); p->pitch = net_angle_unpack((uint16_t)(e[18] << 8), 1);
    p->body = (float)e[19] / 255.0f; p->shield = (float)e[20] / NET_SNAP_COMPACT_SHIELD;
    p->weapon = NET_INPUT_NONE; p->kind = e[21]; p->buttons = net_snap_buttons_unpack(e[22]);
    p->camo = (p->flags & NET_SNAP_ALIVE) ? (float)e[23] / NET_SNAP_CAMO_MAX : 0.0f;
    p->events = e[24];
    return 1;
}

/* ---- guest -------------------------------------------------------------------------------------------------------------------------------------------------- */

static inline void net_snap_guest_reset(net_snap_guest_t *g) { dce_memset(g, 0, sizeof *g); }

/* A SNAP payload: its entry count when it is the newest host tick yet (then *tick is it), 0 when short, empty, not whole entries, more than NET_SNAP_MAX_ENTRIES, or not newer (SNAP is unreliable:
 * an older or repeated one is dropped whole). */
static inline unsigned net_snap_take(net_snap_guest_t *g, const uint8_t *b, unsigned n, uint32_t *tick) {
    if (n < NET_SNAP_HEAD_BYTES || (n - NET_SNAP_HEAD_BYTES) % NET_SNAP_PLAYER_BYTES) return 0;
    const unsigned count = (n - NET_SNAP_HEAD_BYTES) / NET_SNAP_PLAYER_BYTES;
    if (!count || count > NET_SNAP_MAX_ENTRIES) return 0;
    const uint32_t t = net_get32(b);
    if (g->valid && (int32_t)(t - g->tick) <= 0) return 0;
    g->valid = 1; g->tick = t; *tick = t;
    return count;
}

/* Entry i (< the count net_snap_take returned); 0 when it fails the checks: skipped, as OpenCE's guest skips a unit state that fails its own. */
static inline int net_snap_get_player(net_snap_player_t *p, const uint8_t *b, unsigned i) {
    const uint8_t *e = b + NET_SNAP_HEAD_BYTES + i * NET_SNAP_PLAYER_BYTES;
    p->player = e[0]; p->flags = e[1]; p->killer = e[2]; p->unit_flags = e[3];
    if (p->player >= NET_MAX_PLAYERS || (p->killer != NET_SNAP_NO_PLAYER && p->killer >= NET_MAX_PLAYERS)) return 0;
    for (unsigned k = 0; k < 3; k++) {
        if (!net_finite_bits(net_get32(e + 4 + 4 * k))) return 0;   /* the bits: -ffast-math folds a NaN compare */
        p->pos[k] = net_get_f32(e + 4 + 4 * k);
        if (shz_fabsf(p->pos[k]) > NET_SNAP_WORLD_BOUND) return 0;   /* distributed_point_valid */
        p->vel[k] = (float)(int16_t)net_get16(e + 16 + 2 * k) / NET_SNAP_VELOCITY_SCALE;
    }
    p->yaw = net_angle_unpack(net_get16(e + 22), 0); p->pitch = net_angle_unpack(net_get16(e + 24), 1);
    p->body = (float)net_get16(e + 26) / NET_SNAP_VITALITY_SCALE; p->shield = (float)net_get16(e + 28) / NET_SNAP_VITALITY_SCALE;
    p->weapon = (int8_t)e[30];
    if (!net_weapon_valid(p->weapon)) return 0;
    p->buttons = net_get16(e + 31); p->predicted_time = net_get16(e + 33);
    p->camo = (float)e[35] / NET_SNAP_CAMO_MAX;
    return 1;
}

#endif
