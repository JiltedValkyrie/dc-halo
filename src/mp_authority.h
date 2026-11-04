/* v3 match state: unchanged 78 B pose prefix plus a versioned 122 B authority
 * envelope. v1/v2 still use the original SNAP. Current-state repetition repairs
 * lost unit births/inventory/statistics; it does not deliver transient events.
 * OpenCE network_distributed.c distributed_handle_unit_state binds unit_index,
 * distributed_send_statistics refreshes scores; inventories are separate there.
 * ADAPT: two DCE carried weapons, per-life serial instead of an object datum,
 * combined state within the 200 B ceiling. Gameplay/presentation application is
 * separate; quantized weapon timers are not a replay of weapon_update.
 * 120 B caller-owned authority state, no allocation/VRAM/AICA. */
#ifndef DCE_MP_AUTHORITY_H
#define DCE_MP_AUTHORITY_H
#include "mp_snapshot.h"
#include "mp_weapon.h"

#define MP_AUTH_POSE_BYTES (NET_SNAP_HEAD_BYTES + NET_MAX_PLAYERS * NET_SNAP_PLAYER_BYTES)
#define MP_AUTH_HEAD_BYTES 26u
#define MP_AUTH_PLAYER_BYTES 48u
#define MP_AUTH_BYTES (MP_AUTH_POSE_BYTES + MP_AUTH_HEAD_BYTES + NET_MAX_PLAYERS * MP_AUTH_PLAYER_BYTES)
#define MP_AUTH_MAGIC 0x534du
#define MP_AUTH_SCHEMA 1u
#define MP_AUTH_THROWING (1u << 2) /* v3 pose unit_flags only: host animation still busy */
#define MP_AUTH_WEAPONS 2u
_Static_assert(MP_AUTH_BYTES == 200 && MP_AUTH_BYTES <= NET_MAX_PAYLOAD, "full match state fits one packet");

typedef struct {
    uint8_t kind, heat, age, overheated;   /* kind WPN_TYPES: empty; heat/age fractions x255 */
    uint16_t mag, reserve;
} mp_authority_weapon_t;
typedef struct {
    uint32_t life;                        /* zero: never spawned; changes on every successful spawn */
    int32_t score, respawn;
    float speed;
    uint16_t kills, deaths, suicides, betrayals;
    mp_authority_weapon_t weapon[MP_AUTH_WEAPONS];
    uint16_t reload_ticks, cooldown_ticks, charge_ticks;
    int8_t zoom;
    uint8_t team, grenades, plasma, grenade_type;
} mp_authority_player_t;
typedef struct {
    int32_t rules_tick, team_score[NET_MAX_PLAYERS];
    uint16_t end_ticks;
    uint8_t over;
    mp_authority_player_t player[NET_MAX_PLAYERS];
} mp_authority_t;
_Static_assert(sizeof(mp_authority_t) == 120, "authority inbox budget");

static inline const mp_authority_player_t *mp_authority_local(const mp_authority_t *a,
        const mp_snapshot_t *pose, int role, unsigned local) {
    const int wire = mp_snapshot_slot(role, local);
    return pose->clock.valid && wire >= 0 ? &a->player[wire] : NULL;
}

static inline void mp_authority_spawn(mp_authority_t *s, unsigned p) {
    if (p < NET_MAX_PLAYERS && ++s->player[p].life == 0) s->player[p].life = 1;
}
static inline uint16_t mp_authority_ticks(const float *seconds) {
    return (uint16_t)net_snap_round(net_input_pin(net_f32_or_zero(seconds), 0.0f, 65535.0f / 30.0f) * 30.0f);
}
static inline uint8_t mp_authority_fraction(const float *value) {
    return (uint8_t)net_snap_round(net_input_pin(net_f32_or_zero(value), 0.0f, 1.0f) * 255.0f);
}
static inline uint16_t mp_authority_rounds(int value) { return (uint16_t)(value < 0 ? 0 : value > 65535 ? 65535 : value); }

/* Active magazine/reserve/heat/age live in weapon_t, not its cached slot. */
static inline void mp_authority_inventory(mp_authority_player_t *p, const weapon_t *w, const uint8_t *slots) {
    memset(p->weapon, 0, sizeof p->weapon);
    for (unsigned i = 0; i < MP_AUTH_WEAPONS; i++) {
        mp_authority_weapon_t *d = &p->weapon[i];
        const unsigned kind = slots[i];
        d->kind = WPN_TYPES;
        if (kind >= WPN_TYPES || !w->slots[kind].owned) continue;
        const weapon_slot_t *s = &w->slots[kind];
        const int active = kind == w->kind;
        d->kind = (uint8_t)kind;
        d->mag = mp_authority_rounds(active ? w->mag : s->mag);
        d->reserve = mp_authority_rounds(active ? w->reserve : s->reserve);
        d->heat = mp_authority_fraction(active ? &w->heat : &s->heat);
        d->age = mp_authority_fraction(active ? &w->age : &s->age);
        d->overheated = (uint8_t)((active ? w->overheated : s->overheated) != 0);
    }
    p->reload_ticks = mp_authority_ticks(&w->reload_t);
    p->cooldown_ticks = mp_authority_ticks(&w->cooldown);
    p->charge_ticks = mp_authority_ticks(&w->charge_t);
}

static inline int mp_authority_valid(const mp_authority_t *a, const net_snap_player_t *pose) {
    if (a->over > 1 || (!a->over && a->end_ticks)) return 0;
    for (unsigned i = 0; i < NET_MAX_PLAYERS; i++) {
        const mp_authority_player_t *p = &a->player[i];
        uint32_t bits; memcpy(&bits, &p->speed, sizeof bits);
        if (!net_finite_bits(bits) || p->speed <= 0.0f || p->speed > 4.0f || p->respawn < 0 ||
                p->team >= NET_MAX_PLAYERS || p->grenades > 15 || p->plasma > 15 || p->grenade_type > 1 || p->zoom < -1 ||
                pose[i].player != i || ((pose[i].flags & NET_SNAP_ALIVE) && !p->life)) return 0;
        unsigned seen = 0;
        for (unsigned k = 0; k < MP_AUTH_WEAPONS; k++) {
            const mp_authority_weapon_t *w = &p->weapon[k];
            if (w->kind == WPN_TYPES) {
                if (w->mag || w->reserve || w->heat || w->age || w->overheated) return 0;
            } else {
                if (w->kind > WPN_TYPES || w->overheated > 1 || (seen & (1u << w->kind))) return 0;
                seen |= 1u << w->kind;
            }
        }
        const int selected = pose[i].weapon;
        if (selected != NET_INPUT_NONE && (selected < 0 || (unsigned)selected >= MP_AUTH_WEAPONS ||
                p->weapon[selected].kind == WPN_TYPES)) return 0;
    }
    return 1;
}

static inline unsigned mp_authority_put(uint8_t *out, uint32_t tick, const net_snap_player_t *pose,
        const mp_authority_t *a, uint32_t nonce, uint32_t seed) {
    if (!mp_authority_valid(a, pose) || tick != (uint32_t)a->rules_tick + a->end_ticks) return 0;
    net_snap_put(out, tick, pose, NET_MAX_PLAYERS);
    uint8_t *e = out + MP_AUTH_POSE_BYTES;
    net_put16(e, MP_AUTH_MAGIC); e[2] = MP_AUTH_SCHEMA; e[3] = a->over;
    net_put32(e+4, nonce); net_put32(e+8, seed); net_put32(e+12, (uint32_t)a->rules_tick);
    net_put16(e+16, a->end_ticks);
    for (unsigned i=0;i<NET_MAX_PLAYERS;i++) net_put32(e+18+4*i, (uint32_t)a->team_score[i]);
    for (unsigned i=0;i<NET_MAX_PLAYERS;i++) {
        const mp_authority_player_t *p=&a->player[i];
        uint8_t *b=e+MP_AUTH_HEAD_BYTES+i*MP_AUTH_PLAYER_BYTES;
        net_put32(b,p->life); net_put32(b+4,(uint32_t)p->score); net_put32(b+8,(uint32_t)p->respawn); net_put_f32(b+12,p->speed);
        net_put16(b+16,p->kills); net_put16(b+18,p->deaths); net_put16(b+20,p->suicides); net_put16(b+22,p->betrayals);
        for (unsigned k=0;k<MP_AUTH_WEAPONS;k++) {
            const mp_authority_weapon_t *w=&p->weapon[k]; uint8_t *v=b+24+7*k;
            v[0]=w->kind==WPN_TYPES ? 0xffu : (uint8_t)(w->kind | (w->overheated<<7));
            net_put16(v+1,w->mag); net_put16(v+3,w->reserve); v[5]=w->heat; v[6]=w->age;
        }
        net_put16(b+38,p->reload_ticks); net_put16(b+40,p->cooldown_ticks); net_put16(b+42,p->charge_ticks);
        b[44]=p->team; b[45]=(uint8_t)(p->grenades | (p->plasma<<4)); b[46]=p->grenade_type; b[47]=(uint8_t)p->zoom;
    }
    return MP_AUTH_BYTES;
}

/* Pose, life, inventory and rules share one tick and one commit. A malformed
 * envelope cannot poison the pose clock; a delayed prior match fails identity.
 * Repeated state repairs loss, but transient events still need acknowledgement. */
static inline int mp_authority_take(mp_snapshot_t *pose, mp_authority_t *a, uint32_t nonce, uint32_t seed,
        const uint8_t *data, unsigned len) {
    if (!data || len != MP_AUTH_BYTES) return 0;
    const uint8_t *e=data+MP_AUTH_POSE_BYTES;
    if (net_get16(e)!=MP_AUTH_MAGIC || e[2]!=MP_AUTH_SCHEMA || net_get32(e+4)!=nonce || net_get32(e+8)!=seed) return 0;
    mp_snapshot_t next_pose=*pose;
    if (!mp_snapshot_take(&next_pose,data,MP_AUTH_POSE_BYTES)) return 0;
    mp_authority_t next; memset(&next,0,sizeof next);
    next.over=e[3]; next.rules_tick=(int32_t)net_get32(e+12); next.end_ticks=net_get16(e+16);
    for (unsigned i=0;i<NET_MAX_PLAYERS;i++) next.team_score[i]=(int32_t)net_get32(e+18+4*i);
    for (unsigned i=0;i<NET_MAX_PLAYERS;i++) {
        mp_authority_player_t *p=&next.player[i];
        const uint8_t *b=e+MP_AUTH_HEAD_BYTES+i*MP_AUTH_PLAYER_BYTES;
        if (!net_finite_bits(net_get32(b+12))) return 0;
        p->life=net_get32(b); p->score=(int32_t)net_get32(b+4); p->respawn=(int32_t)net_get32(b+8); p->speed=net_get_f32(b+12);
        p->kills=net_get16(b+16); p->deaths=net_get16(b+18); p->suicides=net_get16(b+20); p->betrayals=net_get16(b+22);
        for (unsigned k=0;k<MP_AUTH_WEAPONS;k++) {
            mp_authority_weapon_t *w=&p->weapon[k]; const uint8_t *v=b+24+7*k;
            if (v[0]!=0xffu && ((v[0]&0x70u) || (v[0]&0x0fu)>=WPN_TYPES)) return 0;
            w->kind=v[0]==0xffu ? WPN_TYPES : v[0]&0x0fu; w->overheated=v[0]==0xffu ? 0 : v[0]>>7;
            w->mag=net_get16(v+1); w->reserve=net_get16(v+3); w->heat=v[5]; w->age=v[6];
        }
        p->reload_ticks=net_get16(b+38); p->cooldown_ticks=net_get16(b+40); p->charge_ticks=net_get16(b+42);
        p->team=b[44]; p->grenades=b[45]&15u; p->plasma=b[45]>>4; p->grenade_type=b[46]; p->zoom=(int8_t)b[47];
        if (pose->clock.valid) {
            const uint32_t old=a->player[i].life;
            if (p->life!=old && (!p->life || (int32_t)(p->life-old)<=0)) return 0;
            if (old && p->life==old && !(pose->wire[i].flags & NET_SNAP_ALIVE) && (next_pose.wire[i].flags & NET_SNAP_ALIVE)) return 0;
        }
    }
    if (!mp_authority_valid(&next,next_pose.wire) || next_pose.clock.tick!=(uint32_t)next.rules_tick+next.end_ticks) return 0;
    *pose=next_pose; *a=next;
    return 1;
}
#include "mp_net_vehicles.h"
#endif
