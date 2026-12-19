/* Vehicles in a network match: wire trailer on SNAP (protocol 6), host pick per guest, guest smoothing. Pure and
 * portable; MP ELF only; host tested by tests/mp_net_vehicles_test.c. Wire table: docs/archive/multiplayer/NET_PROTOCOL.md.
 * OpenCE (port/linux/game/, beside OPENCE_SOURCE): network_objects.c:22 the host sends where its moving objects are
 * every tick; network_distributed.c:1715, :2677-2688 a player's state names its vehicle and seat, the client sets the seat.
 * ADAPT: one trailer per SNAP in place of per-object messages; placement index in place of an object index (both ends load
 * one map; a match's vehicles only come from placements).
 * Memory: in mp_online_t, allocated only online: 129 B + an action per guest on a host, guest state in the guest's half of its union. No VRAM or AICA. */
#ifndef DCE_MP_NET_VEHICLES_H
#define DCE_MP_NET_VEHICLES_H
#include "mp_authority.h"
#include <sh4zam/shz_sh4zam.h>
#include "vehicle.h"
#include "dce_mem.h"

#define MP_NV_HEAD_BYTES 11u   /* count u8, echo u16, live u64 */
#define MP_NV_ENTRY_BYTES 36u
#define MP_NV_SEATS 5u         /* seats a wire entry names; Warthog 3, Ghost 1, Scorpion 5 */
#define MP_NV_MAX_ENTRIES 3u
#define MP_NV_BYTES (MP_NV_HEAD_BYTES + MP_NV_MAX_ENTRIES * MP_NV_ENTRY_BYTES)
#define MP_NV_PLACEMENTS 64u   /* level.c MP_VEH_OK's mask */
#define MP_NV_REPEAT 4u        /* a change or a stop is sent this many SNAPs (unreliable; keyframes repair the rest) */
#define MP_NV_KEY_TICKS 10u    /* one resting vehicle's keyframe; moving vehicles go in every SNAP */
#define MP_NV_KEY_TICKS_MODEM 60u   /* compatibility mode: moving vehicles only, plus a keyframe every 2 s that repairs a lost stop */
#define MP_NV_POS_SCALE 1024.0f
#define MP_NV_POS_BOUND 8191.0f
#define MP_NV_AXIS_SCALE 511.0f
_Static_assert(MP_AUTH_SNAP_BYTES(MP_AUTH_SHOWN_MAX) + MP_NV_BYTES <= NET_MAX_PAYLOAD,
               "an 8-player SNAP carries a full trailer");

enum { MP_NV_MOVING = 1u, MP_NV_DEAD = 2u, MP_NV_HORN = 128u, MP_NV_FLAGS = 255u };   /* MP_NV_HORN: its driver holds the horn; every flag bit is used (seat 4 exit took 64) */
/* A guest at a gun: the own section's charge_ticks carries the gun's heat (its hands are empty there). Low 8 bits heat x255, bit 8 overheated. */
static inline uint16_t mp_nv_heat_pack(float heat, int overheated) {
    const float h = shz_saturatef(heat);
    return (uint16_t)((unsigned)(h * 255.0f + 0.5f) | (overheated ? 256u : 0u));
}
static inline float mp_nv_heat_unpack(uint16_t v, uint8_t *overheated) { *overheated = (uint8_t)(v >> 8 & 1u); return (float)(v & 255u) / 255.0f; }
#define MP_NV_EXIT_SEAT(s) (4u << (s))   /* the rider of seat s is leaving; bits 2..6 */

typedef struct {
    uint8_t placement, flags;
    uint8_t rider[MP_NV_SEATS];        /* by seat: wire slot + 1, 0 empty */
    uint8_t body, wheel;               /* fractions x255: body vitality, wheel / circumference; a tank: left tread / circumference */
    int8_t turn, speed;                /* radians x127, wu a tick x127 (visual and engine sound); a tank has no steering clip: turn = right tread / circumference x127 */
    uint8_t susp[4];                   /* first 4; a tank's 8: every second one, mp_nv_susp_take doubles them (APPROXIMATED, visual) */
    float com[3], forward[3], up[3], vel[3];
} mp_nv_entry_t;

typedef struct {
    uint64_t live;
    uint16_t echo;                     /* the guest's newest input tick the host had, low 16 bits */
    uint8_t count;
    mp_nv_entry_t entry[MP_NV_MAX_ENTRIES];
} mp_nv_packet_t;


/* The trailer into out (room for MP_NV_BYTES); 0 if an entry cannot be carried. */
unsigned mp_nv_put(uint8_t *out, uint64_t live, uint16_t echo, const mp_nv_entry_t *e, unsigned n);

/* Validates the whole trailer before writing *out. Duplicates, unknown flags, a dead axis, a not-live placement, a slot above 8 or one player in two seats refuse it. */
int mp_nv_take(mp_nv_packet_t *out, const uint8_t *data, unsigned len);

/* ---- host: what this SNAP carries. Moving and just-changed vehicles first (occupied ahead), one resting keyframe when due. ---- */
typedef struct { uint8_t sig[MP_NV_PLACEMENTS], repeat[MP_NV_PLACEMENTS]; uint8_t rot; } mp_nv_host_t;

unsigned mp_nv_pick(mp_nv_host_t *h, const mp_nv_entry_t *c, unsigned n, unsigned key_ticks, uint32_t tick, uint8_t out[MP_NV_MAX_ENTRIES]);

/* The SNAP payload: match state, then the trailer if any. A bad trailer refuses the whole packet before anything commits. */
int mp_nv_snap_take(mp_snapshot_t *pose, mp_authority_t *a, unsigned me, unsigned n, uint32_t tag,
        const uint8_t *data, unsigned len, mp_nv_packet_t *trailer, uint8_t *fresh);

/* ---- guest: what it draws. Not simulated: each vehicle eases toward the host's newest pose, dead reckoned along the host's velocity. ---- */
#define MP_NV_TRACKS 36u         /* == VEHICLE_MAX (level.c asserts) */
#define MP_NV_SNAP_WU 3.0f       /* further than this: jump, a respawn or a teleport */
#define MP_NV_COAST_TICKS 15u    /* dead reckoning stops after half a second without news */
#define MP_NV_BLEND 0.25f        /* of the error, each tick */
typedef struct { float com[3], forward[3], up[3], vel[3]; uint16_t age; uint8_t have, pad; } mp_nv_track_t;

static inline void mp_nv_track_set(mp_nv_track_t *t, const mp_nv_entry_t *e) {
    dce_memcpy(t->com, e->com, 12); dce_memcpy(t->forward, e->forward, 12); dce_memcpy(t->up, e->up, 12); dce_memcpy(t->vel, e->vel, 12);
    t->age = 0; t->have = 1;
}
/* ticks of presentation for one vehicle. Returns 1 when it jumped. */
int mp_nv_smooth(mp_nv_track_t *t, float com[3], float forward[3], float up[3], float vel[3], unsigned ticks);

/* Draw data by type. A Ghost has no wheel or suspension; its hover is the host's pose. */
static inline void mp_nv_susp_put(mp_nv_entry_t *e, const uint8_t *susp, int tank) {
    for (unsigned s = 0; s < 4u; s++) e->susp[s] = susp[tank ? 2u * s : s];
}
static inline void mp_nv_susp_take(const mp_nv_entry_t *e, uint8_t *susp, int tank) {
    for (unsigned s = 0; s < 4u; s++) { if (tank) susp[2u * s] = susp[2u * s + 1u] = e->susp[s]; else susp[s] = e->susp[s]; }
}

/* the seat of a wire slot in this entry, -1 none */
static inline int mp_nv_seat_of(const mp_nv_entry_t *e, unsigned wire) {
    for (unsigned s = 0; s < MP_NV_SEATS; s++) if (e->rider[s] == wire + 1u) return (int)s;
    return -1;
}

/* ---- seats. OpenCE network_distributed.c:2677-2688: the client compares the player state's vehicle and seat with its own and sets them; it never decides. ---- */
enum { MP_NV_SEAT_KEEP = 0, MP_NV_SEAT_ENTER, MP_NV_SEAT_LEAVE };
/* here: this machine's seat in this vehicle, -1 none. want: the host's, -1 none. Changing seat is leave, then enter on a later SNAP. */
static inline int mp_nv_seat_step(int here, int want, int in_other_vehicle, int dead) {
    if (here >= 0 && here != want) return MP_NV_SEAT_LEAVE;
    if (want >= 0 && here < 0 && !in_other_vehicle && !dead) return MP_NV_SEAT_ENTER;
    return MP_NV_SEAT_KEEP;
}
/* A guest not driving has no solver tick: vehicle.c seat_tick's clip countdown. phase: VEHICLE_PHASE_* values, 1 entering, 2 exiting, 0 seated. An exit clip holds at its end: the host's word ends it. */
void mp_nv_seat_tick(uint8_t *phase, uint8_t *left, unsigned ticks);

/* ---- driving. Host: the guest's INPUT is the driver's control (units.c:5546-5568 copies throttle and facing; player_control.c:1593-1598 the scout's unit throttle).
 * Guest: runs the same solver on its own vehicle for instant feel and is pulled to the host: it compares the host's pose with its own at the tick the host had
 * (echo), and works off the error over a few ticks. DEPARTURE from OpenCE network_objects.c:28-30 (the host takes the client's word within bounds): the host
 * simulates, as requested; a client position costs INPUT bytes and needs its own bounds. APPROXIMATED: no replay, so a wrong prediction eases rather than rewinds. */
#define MP_NV_RING 32u
typedef struct { float com[MP_NV_RING][3]; uint32_t tick[MP_NV_RING]; float err[3]; } mp_nv_own_t;
void mp_nv_control(const net_action_t *a, int scout, vehicle_control_t *c);
void mp_nv_own_note(mp_nv_own_t *o, uint32_t tick, const float com[3]);
int mp_nv_own_correct(mp_nv_own_t *o, const mp_nv_entry_t *e, uint16_t echo, uint32_t now, float com[3], float forward[3], float up[3], float vel[3]);
void mp_nv_own_tick(mp_nv_own_t *o, float com[3], unsigned ticks);

/* physics.c:1153-1170: a run-over's damage is owned by the driver, else the vehicle. attacker, gameplay's code: -1 the host's human, an actor slot, none. */
static inline int mp_nv_splat_attacker(int driver, int none) { return driver == 0 ? -1 : driver > 0 && driver != VEHICLE_RESERVED_SLOT ? driver - 1 : none; }

#endif
