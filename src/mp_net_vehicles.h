/* Vehicles in a two-player network match: wire trailer on SNAP (protocol 5), host pick, guest smoothing. Pure and
 * portable; MP ELF only; host tested by tests/mp_net_vehicles_test.c. Wire table: docs/archive/multiplayer/NET_PROTOCOL.md.
 * OpenCE (port/linux/game/, beside OPENCE_SOURCE): network_objects.c:22 the host sends where its moving objects are
 * every tick; network_distributed.c:1715, :2677-2688 a player's state names its vehicle and seat, the client sets the seat.
 * ADAPT: one trailer per SNAP in place of per-object messages; placement index in place of an object index (both ends load
 * one map; a match's vehicles only come from placements).
 * Memory: in the match's bot-nav union; no heap, VRAM or AICA. */
#ifndef DCE_MP_NET_VEHICLES_H
#define DCE_MP_NET_VEHICLES_H
#include "mp_authority.h"

#define MP_NV_HEAD_BYTES 11u   /* count u8, echo u16, live u64 */
#define MP_NV_ENTRY_BYTES 34u
#define MP_NV_MAX_ENTRIES 3u
#define MP_NV_BYTES (MP_NV_HEAD_BYTES + MP_NV_MAX_ENTRIES * MP_NV_ENTRY_BYTES)
#define MP_NV_PLACEMENTS 64u   /* level.c MP_VEH_OK's mask */
#define MP_NV_REPEAT 4u        /* a change or a stop is sent this many SNAPs (unreliable; keyframes repair the rest) */
#define MP_NV_KEY_TICKS 10u    /* one resting vehicle's keyframe; moving vehicles go in every SNAP */
#define MP_NV_POS_SCALE 1024.0f
#define MP_NV_POS_BOUND 8191.0f
#define MP_NV_AXIS_SCALE 511.0f
_Static_assert(MP_AUTH_BYTES + MP_NV_BYTES <= NET_MAX_PAYLOAD, "SNAP carries a full trailer");

enum { MP_NV_MOVING = 1u, MP_NV_DEAD = 2u, MP_NV_EXIT_P0 = 4u, MP_NV_EXIT_P1 = 8u, MP_NV_FLAGS = 15u };

typedef struct {
    uint8_t placement, flags;
    uint8_t seat[NET_MAX_PLAYERS];     /* by wire player: seat index + 1, 0 not in this vehicle */
    uint8_t body, wheel;               /* fractions x255: body vitality, wheel / circumference */
    int8_t turn, speed;                /* radians x127, wu a tick x127 (visual and engine sound) */
    uint8_t susp[4];
    float com[3], forward[3], up[3], vel[3];
} mp_nv_entry_t;

typedef struct {
    uint64_t live;
    uint16_t echo;                     /* the guest's newest input tick the host had, low 16 bits */
    uint8_t count;
    mp_nv_entry_t entry[MP_NV_MAX_ENTRIES];
} mp_nv_packet_t;

static inline uint32_t mp_nv_axis_pack(const float v[3]) {
    uint32_t out = 0;
    for (unsigned k = 0; k < 3; k++) {
        const float x = net_input_pin(net_f32_or_zero(&v[k]), -1.0f, 1.0f) * MP_NV_AXIS_SCALE;
        out |= ((uint32_t)net_snap_round(x) & 0x3FFu) << (10u * k);
    }
    return out;
}
static inline void mp_nv_axis_unpack(uint32_t bits, float v[3]) {
    for (unsigned k = 0; k < 3; k++) {
        int32_t x = (int32_t)(bits >> (10u * k) & 0x3FFu);
        if (x >= 512) x -= 1024;
        v[k] = (float)x / MP_NV_AXIS_SCALE;
    }
}
static inline int mp_nv_axis_valid(const float v[3]) { return v[0]*v[0] + v[1]*v[1] + v[2]*v[2] > 0.5f; }

/* The trailer into out (room for MP_NV_BYTES); 0 if an entry cannot be carried. */
static inline unsigned mp_nv_put(uint8_t *out, uint64_t live, uint16_t echo, const mp_nv_entry_t *e, unsigned n) {
    if (n > MP_NV_MAX_ENTRIES) return 0;
    out[0] = (uint8_t)n; net_put16(out + 1, echo);
    net_put32(out + 3, (uint32_t)live); net_put32(out + 7, (uint32_t)(live >> 32));
    for (unsigned i = 0; i < n; i++, e++) {
        uint8_t *b = out + MP_NV_HEAD_BYTES + i * MP_NV_ENTRY_BYTES;
        if (e->placement >= MP_NV_PLACEMENTS || e->seat[0] > 15 || e->seat[1] > 15) return 0;
        b[0] = e->placement; b[1] = e->flags; b[2] = (uint8_t)(e->seat[0] | e->seat[1] << 4); b[3] = e->body;
        b[4] = (uint8_t)e->turn; b[5] = e->wheel; b[6] = (uint8_t)e->speed; memcpy(b + 7, e->susp, 4);
        for (unsigned k = 0; k < 3; k++) {
            const float p = net_f32_or_zero(&e->com[k]);
            if (shz_fabsf(p) > MP_NV_POS_BOUND) return 0;
            const uint32_t q = (uint32_t)net_snap_round(p * MP_NV_POS_SCALE);
            b[11 + 3*k] = (uint8_t)q; b[12 + 3*k] = (uint8_t)(q >> 8); b[13 + 3*k] = (uint8_t)(q >> 16);
            net_put16(b + 20 + 2*k, (uint16_t)net_snap_part_pack(net_f32_or_zero(&e->vel[k]), NET_SNAP_VELOCITY_SCALE));
        }
        net_put32(b + 26, mp_nv_axis_pack(e->forward)); net_put32(b + 30, mp_nv_axis_pack(e->up));
    }
    return MP_NV_HEAD_BYTES + n * MP_NV_ENTRY_BYTES;
}

/* Validates the whole trailer before writing *out. Duplicates, unknown flags, a dead axis, a not-live placement or two players in one seat refuse it. */
static inline int mp_nv_take(mp_nv_packet_t *out, const uint8_t *data, unsigned len) {
    mp_nv_packet_t p;
    if (len < MP_NV_HEAD_BYTES || data[0] > MP_NV_MAX_ENTRIES || len != MP_NV_HEAD_BYTES + data[0] * MP_NV_ENTRY_BYTES) return 0;
    memset(&p, 0, sizeof p);
    p.count = data[0]; p.echo = net_get16(data + 1);
    p.live = (uint64_t)net_get32(data + 3) | (uint64_t)net_get32(data + 7) << 32;
    uint64_t seen = 0;
    for (unsigned i = 0; i < p.count; i++) {
        const uint8_t *b = data + MP_NV_HEAD_BYTES + i * MP_NV_ENTRY_BYTES;
        mp_nv_entry_t *e = &p.entry[i];
        e->placement = b[0]; e->flags = b[1]; e->seat[0] = b[2] & 15u; e->seat[1] = b[2] >> 4; e->body = b[3];
        if (e->placement >= MP_NV_PLACEMENTS || (e->flags & ~MP_NV_FLAGS) || !(p.live >> e->placement & 1u) ||
                (seen >> e->placement & 1u) || (e->seat[0] && e->seat[0] == e->seat[1])) return 0;
        seen |= UINT64_C(1) << e->placement;
        e->turn = (int8_t)b[4]; e->wheel = b[5]; e->speed = (int8_t)b[6]; memcpy(e->susp, b + 7, 4);
        for (unsigned k = 0; k < 3; k++) {
            uint32_t q = (uint32_t)b[11 + 3*k] | (uint32_t)b[12 + 3*k] << 8 | (uint32_t)b[13 + 3*k] << 16;
            if (q & 0x800000u) q |= 0xFF000000u;
            e->com[k] = (float)(int32_t)q / MP_NV_POS_SCALE;
            e->vel[k] = (float)(int16_t)net_get16(b + 20 + 2*k) / NET_SNAP_VELOCITY_SCALE;
        }
        mp_nv_axis_unpack(net_get32(b + 26), e->forward); mp_nv_axis_unpack(net_get32(b + 30), e->up);
        if (!mp_nv_axis_valid(e->forward) || !mp_nv_axis_valid(e->up)) return 0;
    }
    *out = p;
    return 1;
}

/* ---- host: what this SNAP carries. Moving and just-changed vehicles first (occupied ahead), one resting keyframe when due. ---- */
typedef struct { uint8_t sig[MP_NV_PLACEMENTS], repeat[MP_NV_PLACEMENTS]; uint8_t rot; } mp_nv_host_t;

static inline unsigned mp_nv_pick(mp_nv_host_t *h, const mp_nv_entry_t *c, unsigned n, unsigned key_ticks, uint32_t tick, uint8_t out[MP_NV_MAX_ENTRIES]) {
    unsigned got = 0;
    uint64_t taken = 0;
    for (unsigned i = 0; i < n; i++) {
        const unsigned p = c[i].placement & (MP_NV_PLACEMENTS - 1u);
        const uint8_t sig = (uint8_t)((c[i].seat[0] | c[i].seat[1] << 4) ^ c[i].flags << 3);
        if (sig != h->sig[p] || (c[i].flags & MP_NV_MOVING)) { h->sig[p] = sig; h->repeat[p] = MP_NV_REPEAT; }
    }
    for (unsigned pass = 0; pass < 2; pass++)
        for (unsigned k = 0; k < n && got < MP_NV_MAX_ENTRIES; k++) {
            const unsigned i = (k + h->rot) % n, p = c[i].placement & (MP_NV_PLACEMENTS - 1u);
            if (!h->repeat[p] || (taken >> i & 1u) || (!pass && !c[i].seat[0] && !c[i].seat[1])) continue;
            taken |= UINT64_C(1) << i; out[got++] = (uint8_t)i;
            if (!(c[i].flags & MP_NV_MOVING)) h->repeat[p]--;
        }
    if (got == MP_NV_MAX_ENTRIES) h->rot++;   /* more than fit: the next SNAP starts further on */
    if (n && got < MP_NV_MAX_ENTRIES && key_ticks && tick % key_ticks == 0) {
        const unsigned i = (tick / key_ticks) % n;
        if (!(taken >> i & 1u)) out[got++] = (uint8_t)i;
    }
    return got;
}

/* The SNAP payload: match state, then the trailer if any. A bad trailer refuses the whole packet before anything commits. */
static inline int mp_nv_snap_take(mp_snapshot_t *pose, mp_authority_t *a, uint32_t nonce, uint32_t seed,
        const uint8_t *data, unsigned len, mp_nv_packet_t *trailer, uint8_t *fresh) {
    mp_nv_packet_t next;
    if (!data || len < MP_AUTH_BYTES) return 0;
    const int has = len > MP_AUTH_BYTES;
    if (has && !mp_nv_take(&next, data + MP_AUTH_BYTES, len - MP_AUTH_BYTES)) return 0;
    if (!mp_authority_take(pose, a, nonce, seed, data, MP_AUTH_BYTES)) return 0;
    if (has) { *trailer = next; *fresh = 1; }
    return 1;
}

/* ---- guest: what it draws. Not simulated: each vehicle eases toward the host's newest pose, dead reckoned along the host's velocity. ---- */
#define MP_NV_TRACKS 36u         /* == VEHICLE_MAX (level.c asserts) */
#define MP_NV_SNAP_WU 3.0f       /* further than this: jump, a respawn or a teleport */
#define MP_NV_COAST_TICKS 15u    /* dead reckoning stops after half a second without news */
#define MP_NV_BLEND 0.25f        /* of the error, each tick */
typedef struct { float com[3], forward[3], up[3], vel[3]; uint16_t age; uint8_t have, pad; } mp_nv_track_t;

static inline void mp_nv_track_set(mp_nv_track_t *t, const mp_nv_entry_t *e) {
    memcpy(t->com, e->com, 12); memcpy(t->forward, e->forward, 12); memcpy(t->up, e->up, 12); memcpy(t->vel, e->vel, 12);
    t->age = 0; t->have = 1;
}
static inline void mp_nv_ease_axis(float v[3], const float to[3], float k) {
    for (unsigned i = 0; i < 3; i++) v[i] += (to[i] - v[i]) * k;
    const float m = v[0]*v[0] + v[1]*v[1] + v[2]*v[2];
    if (m < 0.01f) { memcpy(v, to, 12); return; }
    const float s = 1.0f / shz_sqrtf(m);
    for (unsigned i = 0; i < 3; i++) v[i] *= s;
}
/* ticks of presentation for one vehicle. Returns 1 when it jumped. */
static inline int mp_nv_smooth(mp_nv_track_t *t, float com[3], float forward[3], float up[3], float vel[3], unsigned ticks) {
    if (!t->have) return 0;
    int jumped = 0;
    for (unsigned n = 0; n < ticks; n++) {
        if (t->age < MP_NV_COAST_TICKS) { t->age++; for (unsigned k = 0; k < 3; k++) t->com[k] += t->vel[k]; }
        else memset(t->vel, 0, 12);
        float d2 = 0.0f;
        for (unsigned k = 0; k < 3; k++) { const float d = t->com[k] - com[k]; d2 += d*d; }
        if (d2 > MP_NV_SNAP_WU * MP_NV_SNAP_WU) { memcpy(com, t->com, 12); memcpy(forward, t->forward, 12); memcpy(up, t->up, 12); jumped = 1; continue; }
        for (unsigned k = 0; k < 3; k++) com[k] += (t->com[k] - com[k]) * MP_NV_BLEND;
        mp_nv_ease_axis(forward, t->forward, MP_NV_BLEND); mp_nv_ease_axis(up, t->up, MP_NV_BLEND);
    }
    memcpy(vel, t->vel, 12);
    return jumped;
}

/* MP_NV_SEAT_SECTION */
#endif
