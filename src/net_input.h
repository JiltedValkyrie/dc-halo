/* MULTIPLAYER net input: the guest's player input on the wire (INPUT, F-NET-SNAPSHOT step 5a, Lead go + Parity PASS 2026-11-03). MP ELF only, header-only, no globals.
 * Host tested by tests/net_input_test.c. The wire table is docs/archive/multiplayer/NET_PROTOCOL.md: change both together.
 *
 * Who calls it (the MULTIPLAYER match loop, game thread, once a tick):
 *   guest: net_input_guest_tick(its tick's action) -> net_input_put -> net_play_send(NET_K_INPUT) (BBA every tick, modem every 2nd tick);
 *   host:  net_play_poll hands each INPUT payload over -> net_input_get -> net_input_host_take; then once a host tick net_input_host_action is the
 *          guest's player's action for that tick. net_input_guest_reset / net_input_host_reset at each match start (the ticks start over).
 *
 * OpenCE (OPENCE_SOURCE; NDc = port/linux/game/network_distributed.c, PQ = source/game/player_queues_new.c), CONFIRMED by Parity 2026-11-03:
 * - the message: struct distributed_player_input (NDc:330-348): player, tick, host_time, player_action, control_flags x DISTRIBUTED_INPUT_HISTORY (4, newest first).
 * - the host takes it: update_server_handle_distributed_input (PQ:1111-1138) + distributed_add_new_ticks (PQ:1089-1109): a tick <= the last one is dropped whole; else the
 *   buttons of every tick since the last (at most 4; the first message its own tick only) are ORed into pending, and the action (sticks, facing, weapon, zoom) is
 *   the latest, held for a tick with no message. Each host tick: the action, its buttons ORed with pending, pending cleared (PQ:442-447).
 * - silence: input older than DISTRIBUTED_INPUT_SILENCE_TICKS (10, PQ:133) stands the player still, buttons and trigger let go, facing kept (PQ:448-463).
 * - checks (the guest is untrusted): the player must be the sender's own (distributed_machine_has_player, NDc:2428), distributed_action_valid (PQ:1075-1085),
 *   throttle PINned -1..1, trigger 0..1 (NDc:2437-2440).
 * - rtt in ticks from host_time: sample = host tick - host_time, clamped 0..MAXIMUM_ROUND_TRIP_TICKS (60, NDc:181); average += d / 8, deviation += (|d| - dev) / 4,
 *   the first sample avg = s, dev = s / 2 (NDc:2455-2476).
 * ADAPT (Parity 2026-11-03): the action in relayed_action's form (NDc:354-369, 2491-2529): weapon / grenade / zoom s8, yaw / pitch as distributed_angle_pack turns
 * (NDc:850-868), throttle s8 of 127, trigger u8 of 255. 28 B in place of OpenCE's 52 B. DEPARTURE: no structure_bsp_index (co-op only, one BSP in MP).
 * Wire (little-endian, NET_INPUT_BYTES): player u8, weapon s8, grenade s8, zoom s8, tick u32, host_time u32 (NET_INPUT_NO_TIME: none yet), control_flags u16 x 4,
 * yaw u16, pitch u16, throttle_i s8, throttle_j s8, trigger u8, pad u8.
 * Adapted from upstream multiplayer 5a23bd34 for the existing DCE v1 session.
 * Memory: net_input_guest_t 8 B, net_input_host_t 52 B, no heap. Upstream's
 * 1,512 B SH-4 text measurement has not been repeated for this branch. */
#ifndef DCE_NET_INPUT_H
#define DCE_NET_INPUT_H

#include <stdint.h>
#include <string.h>
#include "sh4zam/shz_sh4zam.h"
#include "net_proto.h"
#include "dce_mem.h"

#define NET_INPUT_HISTORY 4u           /* DISTRIBUTED_INPUT_HISTORY (player_queues_new.h:69) */
#define NET_INPUT_BYTES 28u
#define NET_INPUT_NO_TIME 0xFFFFFFFFu  /* host_time NONE: the guest has had no host tick yet */
#define NET_INPUT_SILENCE_TICKS 10     /* DISTRIBUTED_INPUT_SILENCE_TICKS (PQ:133) */
#define NET_INPUT_RTT_MAX_TICKS 60     /* MAXIMUM_ROUND_TRIP_TICKS (NDc:181) */
#define NET_INPUT_WEAPONS 4            /* MAXIMUM_WEAPONS_PER_UNIT (units.h:29) */
#define NET_INPUT_GRENADES 2           /* NUMBER_OF_UNIT_GRENADE_TYPES (units.h:314-319) */
#define NET_INPUT_NONE (-1)            /* weapon / grenade / zoom NONE */
#define NET_INPUT_PI 3.14159265358979f

_Static_assert(NET_INPUT_BYTES <= NET_MAX_PAYLOAD, "INPUT fits one packet");

/* control_flags: OpenCE's unit control bits (units/units.h:103-119), set from the buttons by player_control.c:1419-1493 */
enum {
    NET_INPUT_CROUCH = 1u << 0, NET_INPUT_JUMP = 1u << 1, NET_INPUT_LIGHT = 1u << 4, NET_INPUT_ACTION = 1u << 6,
    NET_INPUT_HORN = 1u << 9,   /* Halo: DCE DEPARTURE: a guest driver holds the horn (level.c); not an OpenCE bit */
    NET_INPUT_MELEE = 1u << 7,   /* _unit_control_use_equipment_bit: the melee button sets it (player_control.c:1486-1489) */
    NET_INPUT_RELOAD = 1u << 10, NET_INPUT_FIRE = 1u << 11, NET_INPUT_SECONDARY = 1u << 12, NET_INPUT_GRENADE = 1u << 13, NET_INPUT_SWAP = 1u << 14,
    NET_INPUT_LEFT = 1u << 15   /* Halo: DCE DEPARTURE (#530, Halo 2 dual wield, console to console): the left gun's trigger; not an OpenCE bit, never sent to a PC host */
};

/* One tick's player action as the game uses it (struct player_action, players.h:52-62; control_flags: the 16 bits the wire carries, NET_INPUT_*). */
typedef struct {
    uint16_t flags;
    int8_t weapon, grenade, zoom;      /* NET_INPUT_NONE or an index */
    float yaw, pitch;                  /* radians: yaw 0..2 pi, pitch -pi..pi */
    float throttle_i, throttle_j;      /* -1..1 */
    float trigger;                     /* 0..1 */
} net_action_t;

/* The message as on the wire, unpacked. */
typedef struct {
    uint8_t player;
    int8_t weapon, grenade, zoom;
    uint32_t tick, host_time;
    uint16_t flags[NET_INPUT_HISTORY]; /* newest first */
    uint16_t yaw, pitch;
    int8_t throttle_i, throttle_j;
    uint8_t trigger;
} net_input_t;

/* guest: the buttons of its last ticks (newest first) */
typedef struct { uint16_t flags[NET_INPUT_HISTORY]; } net_input_guest_t;

/* host: one guest player's input as taken (update_server_distributed_inputs + the queue's current_action + pending, PQ:249-260) */
typedef struct {
    uint8_t valid, rtt_valid;
    uint32_t last_tick;                /* the guest's newest tick taken */
    int32_t received;                  /* host tick it came in */
    uint16_t pending;                  /* buttons of the ticks since the last host tick */
    net_action_t current;              /* the latest action, held */
    float rtt_avg, rtt_dev;            /* ticks */
} net_input_host_t;

/* ---- quantising (OpenCE's own rounding: floor(x * scale + 0.5)) --------------------------------------------------------------------------------------------- */

/* distributed_angle_pack (NDc:850-857): an angle as a 16-bit fraction of a turn */
/* Inspect storage before passing a value to floating-point code. Under fast-math,
 * even memcpy inside a function taking float by value can be optimized as if the
 * argument were finite (reproduced with Clang 21). Raw received words use the same
 * exponent test. No float argument, operation or conversion precedes this check. */
static inline int net_finite_bits(uint32_t u) { return (u & 0x7F800000u) != 0x7F800000u; }
static inline float net_f32_or_zero(const float *p) {
    uint32_t u; dce_memcpy(&u, p, 4);
    if (!net_finite_bits(u)) u = 0;
    float f; dce_memcpy(&f, &u, 4); return f;
}

/* Finite input only: the action/snapshot entry points sanitize from storage. */
static inline uint16_t net_angle_pack(float angle) {
    float turns = angle / (2.0f * NET_INPUT_PI);
    turns -= shz_floorf(turns);
    return (uint16_t)((int32_t)shz_floorf(turns * 65536.0f + 0.5f) & 0xFFFF);
}

/* distributed_angle_unpack (NDc:859-868): signed for pitch (-pi..pi), else 0..2 pi */
static inline float net_angle_unpack(uint16_t v, int signed_angle) {
    float a = (float)v * (2.0f * NET_INPUT_PI) / 65536.0f;
    if (signed_angle && a >= NET_INPUT_PI) a -= 2.0f * NET_INPUT_PI;
    return a;
}

static inline float net_input_pin(float x, float lo, float hi) {   /* finite input, including sanitized 0 */
    return shz_clampf(x, lo, hi);
}

/* relayed_action's throttle of 127 and trigger of 255 (NDc:2526-2528 pack, :2902-2904 unpack, PINned) */
#define NET_INPUT_THROTTLE_MAX 127.0f
#define NET_INPUT_TRIGGER_MAX 255.0f
static inline int8_t net_throttle_pack(float x) { return (int8_t)(int32_t)shz_floorf(net_input_pin(x, -1.0f, 1.0f) * NET_INPUT_THROTTLE_MAX + 0.5f); }
static inline float net_throttle_unpack(int8_t v) { return net_input_pin((float)v / NET_INPUT_THROTTLE_MAX, -1.0f, 1.0f); }
static inline uint8_t net_trigger_pack(float x) { return (uint8_t)(int32_t)shz_floorf(net_input_pin(x, 0.0f, 1.0f) * NET_INPUT_TRIGGER_MAX + 0.5f); }
static inline float net_trigger_unpack(uint8_t v) { return (float)v / NET_INPUT_TRIGGER_MAX; }

/* ---- guest -------------------------------------------------------------------------------------------------------------------------------------------------- */

static inline void net_input_guest_reset(net_input_guest_t *g) { dce_memset(g, 0, sizeof *g); }

/* Every guest tick (sent or not): this tick's buttons go first in the history, then the message for this tick (relayed_action's form, NDc:2497-2528).
 * host_time: the newest host tick the guest has had a SNAP of, NET_INPUT_NO_TIME for none. */
static inline void net_input_guest_tick(net_input_guest_t *g, uint8_t player, uint32_t tick, uint32_t host_time, const net_action_t *a, net_input_t *out) {
    dce_memmove(g->flags + 1, g->flags, (NET_INPUT_HISTORY - 1) * sizeof g->flags[0]);
    g->flags[0] = a->flags;
    out->player = player; out->tick = tick; out->host_time = host_time;
    out->weapon = a->weapon; out->grenade = a->grenade; out->zoom = a->zoom;
    dce_memcpy(out->flags, g->flags, sizeof out->flags);
    out->yaw = net_angle_pack(net_f32_or_zero(&a->yaw)); out->pitch = net_angle_pack(net_f32_or_zero(&a->pitch));
    out->throttle_i = net_throttle_pack(net_f32_or_zero(&a->throttle_i)); out->throttle_j = net_throttle_pack(net_f32_or_zero(&a->throttle_j));
    out->trigger = net_trigger_pack(net_f32_or_zero(&a->trigger));
}

/* ---- wire --------------------------------------------------------------------------------------------------------------------------------------------------- */

static inline unsigned net_input_put(uint8_t *b, const net_input_t *in) {
    b[0] = in->player; b[1] = (uint8_t)in->weapon; b[2] = (uint8_t)in->grenade; b[3] = (uint8_t)in->zoom;
    net_put32(b + 4, in->tick); net_put32(b + 8, in->host_time);
    for (unsigned i = 0; i < NET_INPUT_HISTORY; i++) net_put16(b + 12 + 2 * i, in->flags[i]);
    net_put16(b + 20, in->yaw); net_put16(b + 22, in->pitch);
    b[24] = (uint8_t)in->throttle_i; b[25] = (uint8_t)in->throttle_j; b[26] = in->trigger; b[27] = 0;
    return NET_INPUT_BYTES;
}

/* 0 when short (dropped), else 1. A longer payload reads its first NET_INPUT_BYTES (room for later fields). */
static inline int net_input_get(net_input_t *in, const uint8_t *b, unsigned n) {
    if (n < NET_INPUT_BYTES) return 0;
    in->player = b[0]; in->weapon = (int8_t)b[1]; in->grenade = (int8_t)b[2]; in->zoom = (int8_t)b[3];
    in->tick = net_get32(b + 4); in->host_time = net_get32(b + 8);
    for (unsigned i = 0; i < NET_INPUT_HISTORY; i++) in->flags[i] = net_get16(b + 12 + 2 * i);
    in->yaw = net_get16(b + 20); in->pitch = net_get16(b + 22);
    in->throttle_i = (int8_t)b[24]; in->throttle_j = (int8_t)b[25]; in->trigger = b[26];
    return 1;
}

/* ---- host --------------------------------------------------------------------------------------------------------------------------------------------------- */

static inline void net_input_host_reset(net_input_host_t *h) {
    dce_memset(h, 0, sizeof *h);
    h->current.weapon = h->current.grenade = h->current.zoom = NET_INPUT_NONE;
}

static inline int net_weapon_valid(int8_t w) { return w == NET_INPUT_NONE || (w >= 0 && w < NET_INPUT_WEAPONS); }

/* distributed_action_valid (PQ:1075-1085) on what the wire can carry (the floats are made from integers: always finite). Zoom has no upper bound here, as in
 * OpenCE: a guest may send 0..127. The HOST MUST BOUND IT AT USE against the held weapon's zoom level count, as weapon_get_zoom_magnification does
 * (items/weapons.c:1238: a level past the weapon's count is magnification 1, unzoomed). Never index a table with it unchecked. */
static inline int net_input_valid(const net_input_t *in) {
    return net_weapon_valid(in->weapon) &&
           (in->grenade == NET_INPUT_NONE || (in->grenade >= 0 && in->grenade < NET_INPUT_GRENADES)) &&
           (in->zoom == NET_INPUT_NONE || in->zoom >= 0);
}

/* distributed_add_new_ticks (PQ:1089-1109): 0 for a tick already had; else the buttons of the ticks since the last into pending */
static inline int net_input_new_ticks(net_input_host_t *h, const net_input_t *in) {
    if (h->valid && (int32_t)(in->tick - h->last_tick) <= 0) return 0;
    uint32_t count = NET_INPUT_HISTORY;
    if (!h->valid) count = 1;
    else if (in->tick - h->last_tick < count) count = in->tick - h->last_tick;
    for (uint32_t i = 0; i < count; i++) h->pending |= in->flags[i];
    h->valid = 1; h->last_tick = in->tick;
    return 1;
}

/* distributed_handle_inputs rtt (NDc:2455-2476), in ticks */
static inline void net_input_rtt_sample(net_input_host_t *h, int32_t host_tick, uint32_t host_time) {
    if (host_time == NET_INPUT_NO_TIME) return;
    int32_t s = (int32_t)((uint32_t)host_tick - host_time);   /* unsigned subtraction: no signed overflow; a host_time ahead of the host comes out negative, no sample */
    if (s < 0) return;
    if (s > NET_INPUT_RTT_MAX_TICKS) s = NET_INPUT_RTT_MAX_TICKS;
    if (!h->rtt_valid) { h->rtt_valid = 1; h->rtt_avg = (float)s; h->rtt_dev = (float)s / 2.0f; return; }
    const float d = (float)s - h->rtt_avg;
    h->rtt_avg += d / 8.0f;
    h->rtt_dev += (shz_fabsf(d) - h->rtt_dev) / 4.0f;
}

/* An INPUT from the guest whose player is owner (distributed_handle_inputs NDc:2416-2449 + update_server_handle_distributed_input PQ:1111-1138).
 * 1 when taken; 0 when another machine's player (nothing used), an invalid action or a tick already had (dropped whole: no action, no buttons). The rtt sample is
 * taken from any input of the guest's own player, as OpenCE takes host_time whatever the handler did with the tick (NDc:2446-2448). */
static inline int net_input_host_take(net_input_host_t *h, const net_input_t *in, uint8_t owner, int32_t host_tick) {
    if (in->player != owner) return 0;
    net_input_rtt_sample(h, host_tick, in->host_time);
    if (!net_input_valid(in) || !net_input_new_ticks(h, in)) return 0;
    h->received = host_tick;
    net_action_t *a = &h->current;
    a->flags = in->flags[0];
    a->weapon = in->weapon; a->grenade = in->grenade; a->zoom = in->zoom;
    a->yaw = net_angle_unpack(in->yaw, 0); a->pitch = net_angle_unpack(in->pitch, 1);
    a->throttle_i = net_throttle_unpack(in->throttle_i); a->throttle_j = net_throttle_unpack(in->throttle_j);
    a->trigger = net_trigger_unpack(in->trigger);
    return 1;
}

/* Once a host tick: the guest player's action (update_server_new PQ:441-463). Before any input: idle, nothing held. */
static inline void net_input_host_action(net_input_host_t *h, int32_t host_tick, net_action_t *out) {
    *out = h->current;
    out->flags |= h->pending;
    h->pending = 0;
    if (h->valid && (int32_t)((uint32_t)host_tick - (uint32_t)h->received) > NET_INPUT_SILENCE_TICKS) {   /* wrap without signed overflow */
        out->throttle_i = out->throttle_j = out->trigger = 0.0f;
        out->flags = 0;
    }
}

/* the smoothed rtt in ticks, 0 before a sample (the deviation is h->rtt_dev) */
static inline float net_input_rtt_ticks(const net_input_host_t *h) { return h->rtt_valid ? h->rtt_avg : 0.0f; }

#endif
