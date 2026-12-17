/* Match state, NET_PROTO 9 (5 for the layout it grew from): one SNAP per guest, one RULES per guest. Wire table in docs/archive/multiplayer/NET_PROTOCOL.md.
 * SNAP = head 12 + this guest's own block 46 (37 + the left hand's gun, NET_PROTO 9) + its own full pose 37 + 25 for each other player. 2 players 120 B, 4 170 B, 8 270 B.
 * RULES = the scoreboard, 18 + 13 a player, sent on change (bounded) and at 1 Hz. 2 players 44 B, 4 70 B, 8 122 B.
 * Current-state repetition repairs lost unit births/inventory/statistics; it does not deliver transient events.
 * OpenCE network_distributed.c distributed_handle_unit_state binds unit_index,
 * distributed_send_statistics refreshes scores; inventories are separate there.
 * ADAPT: two DCE carried weapons, per-life serial instead of an object datum, only the owner hears its own
 * inventory (OpenCE sends it to the machine that owns the unit too). Gameplay/presentation application is
 * separate; quantized weapon timers are not a replay of weapon_update.
 * Caller-owned, in mp_online_t; no allocation/VRAM/AICA. Pure: host tested by tests/net_players_test.c. */
#ifndef DCE_MP_AUTHORITY_H
#define DCE_MP_AUTHORITY_H
#include "mp_snapshot.h"
#include "mp_weapon.h"
#include "dce_mem.h"

#define MP_AUTH_HEAD_BYTES 12u
#define MP_AUTH_OWN_BYTES 46u   /* 37 + the left hand's gun (9, NET_PROTO 9) */
#define MP_AUTH_SNAP_BYTES(n) (MP_AUTH_HEAD_BYTES + MP_AUTH_OWN_BYTES + NET_SNAP_PLAYER_BYTES + ((n) - 1u) * NET_SNAP_COMPACT_BYTES)
#define MP_AUTH_THROWING (1u << 2) /* pose unit_flags only: host animation still busy */
#define MP_AUTH_WEAPONS 2u
#define MP_RULES_HEAD_BYTES 18u
#define MP_RULES_PLAYER_BYTES 13u
#define MP_RULES_BYTES(n) (MP_RULES_HEAD_BYTES + (n) * MP_RULES_PLAYER_BYTES)
#define MP_RULES_REPEAT_MS 1000u
#define MP_RULES_MIN_MS 200u
#define MP_RULES_MODEM_MIN_MS 500u
/* A match of more than MP_AUTH_SHOWN_MAX players: the SNAP carries the first others, and SNAP_MORE
 * packets carry the rest, each with the SNAP's tick. A match of up to 8 sends exactly as before. */
#define MP_AUTH_SHOWN_MAX 8u
#define MP_MORE_HEAD_BYTES 12u
#define MP_MORE_MAX_ENTRIES ((NET_MAX_PAYLOAD - MP_MORE_HEAD_BYTES) / NET_SNAP_COMPACT_BYTES)
#define MP_MORE_BYTES(count) (MP_MORE_HEAD_BYTES + (count) * NET_SNAP_COMPACT_BYTES)
_Static_assert(MP_AUTH_SNAP_BYTES(MP_AUTH_SHOWN_MAX) == 270 &&
               MP_AUTH_SNAP_BYTES(MP_AUTH_SHOWN_MAX) <= NET_MAX_PAYLOAD,
               "match state fits one packet");
_Static_assert(MP_MORE_BYTES(MP_MORE_MAX_ENTRIES) <= NET_MAX_PAYLOAD,
               "a SNAP_MORE fits one packet");
/* RULES carries the first 16 players' scores; a larger match sends the rest in RULES_MORE,
 * with the RULES tick. Wire: tag u32, tick u32, first u8, count u8, then count player rows. */
#define MP_RULES_SHOWN_MAX 16u
#define MP_RULES_MORE_HEAD_BYTES 10u
#define MP_RULES_MORE_BYTES(count) (MP_RULES_MORE_HEAD_BYTES + (count) * MP_RULES_PLAYER_BYTES)
_Static_assert(MP_RULES_BYTES(MP_RULES_SHOWN_MAX) <= NET_MAX_PAYLOAD, "scoreboard fits one packet");
#define MP_RULES_MORE_CAP (NET_MAX_PLAYERS > MP_RULES_SHOWN_MAX ? \
                           NET_MAX_PLAYERS - MP_RULES_SHOWN_MAX : 0u)
_Static_assert(MP_RULES_MORE_BYTES(MP_RULES_MORE_CAP) <= NET_MAX_PAYLOAD,
               "RULES_MORE fits one packet");
_Static_assert(WPN_TYPES <= 0x1f, "the weapon kind of the own block is 5 bits (bits 5 and 6 reserved, bit 7 overheated), and 0xff is no weapon");

typedef struct {
    uint8_t kind, heat, age, overheated;   /* kind WPN_TYPES: empty; heat/age fractions x255 */
    uint16_t mag, reserve;
} mp_authority_weapon_t;
typedef struct {
    uint32_t life;                        /* zero: never spawned; changes on every successful spawn. Guest: the low byte, except its own */
    int32_t score, respawn;
    float speed;
    uint16_t kills, deaths, suicides, betrayals;
    mp_authority_weapon_t weapon[MP_AUTH_WEAPONS];
    mp_authority_weapon_t off;            /* #530: the gun in the left hand (kind WPN_TYPES: none) */
    uint16_t off_reload_ticks;
    uint8_t off_active;                   /* off.kind is only read when this is set (a zeroed record is no left gun) */
    uint16_t reload_ticks, cooldown_ticks, charge_ticks;
    int8_t zoom;
    uint8_t team, grenades, plasma, grenade_type;
} mp_authority_player_t;
typedef struct {
    int32_t rules_tick, team_score[2];
    uint32_t rules_seen;                  /* guest: newest RULES tick */
    uint16_t end_ticks;
    uint8_t over, rules_valid, in_game;   /* in_game: wire-slot mask from RULES */
    mp_authority_player_t player[NET_MAX_PLAYERS];
} mp_authority_t;

static inline uint32_t mp_authority_tag(uint32_t nonce, uint32_t seed) { return nonce ^ seed; }

static inline const mp_authority_player_t *mp_authority_local(const mp_authority_t *a,
        const mp_snapshot_t *pose, unsigned me, unsigned local) {
    const int wire = mp_snapshot_slot(me, local);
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
    dce_memset(p->weapon, 0, sizeof p->weapon);
    dce_memset(&p->off, 0, sizeof p->off);
    p->off_active = 0; p->off_reload_ticks = 0;
#if WPN_H2_KINDS
    if (w->off.active) {
        p->off_active = 1; p->off.kind = w->off.kind; p->off.mag = mp_authority_rounds(w->off.mag); p->off.reserve = mp_authority_rounds(w->off.reserve);
        p->off.heat = mp_authority_fraction(&w->off.heat); p->off.age = mp_authority_fraction(&w->off.age);
        p->off.overheated = (uint8_t)(w->off.overheated != 0);
        p->off_reload_ticks = mp_authority_ticks(&w->off.reload_t);
    }
#endif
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

/* One player's own block as this end holds it, against its own pose. */
static inline int mp_authority_own_valid(const mp_authority_player_t *p, const net_snap_player_t *pose, unsigned me) {
    uint32_t bits; dce_memcpy(&bits, &p->speed, sizeof bits);
    if (!net_finite_bits(bits) || p->speed <= 0.0f || p->speed > 4.0f || p->respawn < 0 ||
            p->team >= NET_MAX_PLAYERS || p->grenades > 15 || p->plasma > 15 || p->grenade_type > 1 || p->zoom < -1 ||
            pose->player != me || ((pose->flags & NET_SNAP_ALIVE) && !p->life)) return 0;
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
    if (!p->off_active) {
        if (p->off.kind || p->off.mag || p->off.reserve || p->off.heat || p->off.age || p->off.overheated || p->off_reload_ticks) return 0;
    } else if (p->off.kind >= WPN_TYPES || p->off.overheated > 1) return 0;
    const int selected = pose->weapon;
    if (selected != NET_INPUT_NONE && (selected < 0 || (unsigned)selected >= MP_AUTH_WEAPONS ||
            p->weapon[selected].kind == WPN_TYPES)) return 0;
    return 1;
}

/* Players in the SNAP itself: all of them up to 8, else the first 8 (the receiver and 7 others). */
static inline unsigned mp_auth_shown(unsigned n) {
    return n < MP_AUTH_SHOWN_MAX ? n : MP_AUTH_SHOWN_MAX;
}

/* SNAP_MORE packets a guest gets after each SNAP: none for 8 players or fewer. */
static inline unsigned mp_more_parts(unsigned n) {
    const unsigned rest = n - mp_auth_shown(n);
    return (rest + MP_MORE_MAX_ENTRIES - 1u) / MP_MORE_MAX_ENTRIES;
}

/* The k-th other player of the guest in wire slot me: every slot but me, in slot order. */
static inline unsigned mp_auth_other(unsigned me, unsigned k) {
    return k < me ? k : k + 1u;
}

/* Host: the SNAP for the guest in wire slot me. pose: wire order, n players. 0 refused. */
static inline unsigned mp_authority_put(uint8_t *out, uint32_t tick, const net_snap_player_t *pose, unsigned n,
        const mp_authority_t *a, unsigned me, uint32_t tag) {
    if (n < 2 || n > NET_MAX_PLAYERS || me >= n || a->over > 1 || (!a->over && a->end_ticks) ||
            tick != (uint32_t)a->rules_tick + a->end_ticks || !mp_authority_own_valid(&a->player[me], &pose[me], me)) return 0;
    const mp_authority_player_t *p = &a->player[me];
    net_put32(out, tick); net_put32(out + 4, tag); net_put16(out + 8, a->end_ticks); out[10] = a->over; out[11] = (uint8_t)n;
    uint8_t *b = out + MP_AUTH_HEAD_BYTES;
    net_put32(b, p->life); net_put32(b + 4, (uint32_t)p->respawn); net_put_f32(b + 8, p->speed);
    for (unsigned k = 0; k < MP_AUTH_WEAPONS; k++) {
        const mp_authority_weapon_t *w = &p->weapon[k]; uint8_t *v = b + 12 + 7 * k;
        v[0] = w->kind == WPN_TYPES ? 0xffu : (uint8_t)(w->kind | (w->overheated << 7));
        net_put16(v + 1, w->mag); net_put16(v + 3, w->reserve); v[5] = w->heat; v[6] = w->age;
    }
    {   /* the left hand's gun: kind (0xff none) with the overheated bit, magazine, reserve, heat, age, reload ticks */
        const mp_authority_weapon_t *w = &p->off; uint8_t *v = b + 37;
        v[0] = !p->off_active ? 0xffu : (uint8_t)(w->kind | (w->overheated << 7));
        net_put16(v + 1, w->mag); net_put16(v + 3, w->reserve); v[5] = w->heat; v[6] = w->age; net_put16(v + 7, p->off_reload_ticks);
    }
    net_put16(b + 26, p->reload_ticks); net_put16(b + 28, p->cooldown_ticks); net_put16(b + 30, p->charge_ticks);
    b[32] = p->team; b[33] = (uint8_t)(p->grenades | (p->plasma << 4)); b[34] = p->grenade_type; b[35] = (uint8_t)p->zoom; b[36] = pose[me].events;
    net_snap_put_one(out + MP_AUTH_HEAD_BYTES + MP_AUTH_OWN_BYTES, &pose[me]);
    uint8_t *e = out + MP_AUTH_HEAD_BYTES + MP_AUTH_OWN_BYTES + NET_SNAP_PLAYER_BYTES;
    const unsigned shown = mp_auth_shown(n);
    for (unsigned k = 0; k + 1u < shown; k++) {
        const unsigned i = mp_auth_other(me, k);
        net_snap_compact_put(e, &pose[i], (uint8_t)a->player[i].life);
        e += NET_SNAP_COMPACT_BYTES;
    }
    return MP_AUTH_SNAP_BYTES(shown);
}

/* Host: SNAP_MORE part of the guest in wire slot me, after the SNAP of the same tick. Wire:
 * tick u32, tag u32, part u8, n u8, first other u8, count u8, then count compact entries.
 * 0: no such part. */
static inline unsigned mp_more_put(uint8_t *out, uint32_t tick, uint32_t tag,
                                   const net_snap_player_t *pose, unsigned n,
                                   const mp_authority_t *a, unsigned me, unsigned part) {
    if (n > NET_MAX_PLAYERS || me >= n || part >= mp_more_parts(n))
        return 0;
    const unsigned first = mp_auth_shown(n) - 1u + part * MP_MORE_MAX_ENTRIES;
    const unsigned others = n - 1u;
    unsigned count = others - first;
    if (count > MP_MORE_MAX_ENTRIES)
        count = MP_MORE_MAX_ENTRIES;
    net_put32(out, tick);
    net_put32(out + 4, tag);
    out[8] = (uint8_t)part;
    out[9] = (uint8_t)n;
    out[10] = (uint8_t)first;
    out[11] = (uint8_t)count;
    uint8_t *e = out + MP_MORE_HEAD_BYTES;
    for (unsigned k = 0; k < count; k++) {
        const unsigned i = mp_auth_other(me, first + k);
        net_snap_compact_put(e, &pose[i], (uint8_t)a->player[i].life);
        e += NET_SNAP_COMPACT_BYTES;
    }
    return MP_MORE_BYTES(count);
}

/* Guest: pose, own life and inventory share one tick and one commit. A malformed packet cannot poison the clock;
 * a delayed prior match fails the tag. Every player of the roster present exactly once. */
static inline int mp_authority_take(mp_snapshot_t *pose, mp_authority_t *a, unsigned me, unsigned n, uint32_t tag,
        const uint8_t *data, unsigned len) {
    const unsigned shown = mp_auth_shown(n);
    if (!data || n < 2 || n > NET_MAX_PLAYERS || me >= n || !me ||
            len != MP_AUTH_SNAP_BYTES(shown) ||
            net_get32(data + 4) != tag || data[11] != n) return 0;
    const uint32_t tick = net_get32(data);
    if (pose->clock.valid && (int32_t)(tick - pose->clock.tick) <= 0) return 0;
    const uint16_t end_ticks = net_get16(data + 8);
    const uint8_t over = data[10];
    if (over > 1 || (!over && end_ticks)) return 0;

    mp_snapshot_t next_pose; dce_memset(&next_pose, 0, sizeof next_pose);
    mp_authority_t next = *a;
    const uint8_t *b = data + MP_AUTH_HEAD_BYTES;
    mp_authority_player_t *p = &next.player[me];
    if (!net_finite_bits(net_get32(b + 8))) return 0;
    p->life = net_get32(b); p->respawn = (int32_t)net_get32(b + 4); p->speed = net_get_f32(b + 8);
    for (unsigned k = 0; k < MP_AUTH_WEAPONS; k++) {
        mp_authority_weapon_t *w = &p->weapon[k]; const uint8_t *v = b + 12 + 7 * k;
        if (v[0] != 0xffu && ((v[0] & 0x60u) || (v[0] & 0x1fu) >= WPN_TYPES)) return 0;
        w->kind = v[0] == 0xffu ? WPN_TYPES : v[0] & 0x1fu; w->overheated = v[0] == 0xffu ? 0 : v[0] >> 7;
        w->mag = net_get16(v + 1); w->reserve = net_get16(v + 3); w->heat = v[5]; w->age = v[6];
    }
    {
        mp_authority_weapon_t *w = &p->off; const uint8_t *v = b + 37;
        if (v[0] != 0xffu && ((v[0] & 0x60u) || (v[0] & 0x1fu) >= WPN_TYPES)) return 0;
        p->off_active = v[0] != 0xffu; w->kind = p->off_active ? v[0] & 0x1fu : 0; w->overheated = p->off_active ? v[0] >> 7 : 0;
        w->mag = net_get16(v + 1); w->reserve = net_get16(v + 3); w->heat = v[5]; w->age = v[6]; p->off_reload_ticks = net_get16(v + 7);
    }
    p->reload_ticks = net_get16(b + 26); p->cooldown_ticks = net_get16(b + 28); p->charge_ticks = net_get16(b + 30);
    p->team = b[32]; p->grenades = b[33] & 15u; p->plasma = b[33] >> 4; p->grenade_type = b[34]; p->zoom = (int8_t)b[35];

    net_snap_guest_t unused = {0};
    uint8_t own[NET_SNAP_HEAD_BYTES + NET_SNAP_PLAYER_BYTES]; uint32_t own_tick;
    dce_memcpy(own, data, NET_SNAP_HEAD_BYTES);
    dce_memcpy(own + NET_SNAP_HEAD_BYTES, data + MP_AUTH_HEAD_BYTES + MP_AUTH_OWN_BYTES, NET_SNAP_PLAYER_BYTES);
    net_snap_player_t entry; dce_memset(&entry, 0, sizeof entry);
    if (net_snap_take(&unused, own, sizeof own, &own_tick) != 1 || !net_snap_get_player(&entry, own, 0) || entry.player != me) return 0;
    entry.kind = entry.weapon >= 0 && (unsigned)entry.weapon < MP_AUTH_WEAPONS && p->weapon[entry.weapon].kind < WPN_TYPES ? p->weapon[entry.weapon].kind : NET_SNAP_NO_KIND;
    entry.events = b[36];
    next_pose.wire[me] = entry;
    if (!mp_authority_own_valid(p, &entry, me)) return 0;

    uint32_t seen = 1u << me;
    const uint8_t *e = data + MP_AUTH_HEAD_BYTES + MP_AUTH_OWN_BYTES + NET_SNAP_PLAYER_BYTES;
    for (unsigned i = 1; i < shown; i++, e += NET_SNAP_COMPACT_BYTES) {
        uint8_t life;
        if (!net_snap_compact_get(&entry, &life, e) || entry.player >= n || (seen & (1u << entry.player))) return 0;
        if (entry.kind != NET_SNAP_NO_KIND && entry.kind >= WPN_TYPES) return 0;
        seen |= 1u << entry.player;
        next_pose.wire[entry.player] = entry;
        next.player[entry.player].life = life;
    }
    if (pose->clock.valid) {   /* own serial only moves forward, and a corpse cannot walk again on the same serial */
        const uint32_t old = a->player[me].life;
        if (p->life != old && (!p->life || (int32_t)(p->life - old) <= 0)) return 0;
        if (old && p->life == old && !(pose->wire[me].flags & NET_SNAP_ALIVE) && (next_pose.wire[me].flags & NET_SNAP_ALIVE)) return 0;
    }
    /* the SNAP_MORE players keep their last pose */
    for (unsigned i = 0; i < n && shown < n; i++) {
        if (!(seen & (1u << i)))
            next_pose.wire[i] = pose->wire[i];
    }
    next.over = over; next.end_ticks = end_ticks; next.rules_tick = (int32_t)(tick - end_ticks);
    next_pose.clock.valid = 1; next_pose.clock.tick = tick; next_pose.count = (uint8_t)n;
    *pose = next_pose; *a = next;
    return 1;
}

/* Guest: a SNAP_MORE part. Taken only for the tick of the SNAP last committed, so a late or
 * reordered part is dropped; a lost part leaves those players on their last pose. */
static inline int mp_more_take(mp_snapshot_t *pose, mp_authority_t *a, unsigned me, unsigned n,
                               uint32_t tag, const uint8_t *data, unsigned len) {
    if (!data || len < MP_MORE_HEAD_BYTES || n > NET_MAX_PLAYERS || me >= n || !me)
        return 0;
    const unsigned count = data[11];
    const unsigned first = data[10];
    if (data[9] != n || data[8] >= mp_more_parts(n) || count > MP_MORE_MAX_ENTRIES ||
            len != MP_MORE_BYTES(count) || first + count > n - 1u ||
            first < mp_auth_shown(n) - 1u)
        return 0;
    if (net_get32(data + 4) != tag || !pose->clock.valid || net_get32(data) != pose->clock.tick)
        return 0;
    net_snap_player_t got[MP_MORE_MAX_ENTRIES];
    uint8_t life[MP_MORE_MAX_ENTRIES];
    const uint8_t *e = data + MP_MORE_HEAD_BYTES;
    for (unsigned k = 0; k < count; k++, e += NET_SNAP_COMPACT_BYTES) {
        if (!net_snap_compact_get(&got[k], &life[k], e))
            return 0;
        if (got[k].player != mp_auth_other(me, first + k))
            return 0;
        if (got[k].kind != NET_SNAP_NO_KIND && got[k].kind >= WPN_TYPES)
            return 0;
    }
    for (unsigned k = 0; k < count; k++) {
        pose->wire[got[k].player] = got[k];
        a->player[got[k].player].life = life[k];
    }
    return 1;
}

/* BLAST (cosmetic, F-NET-SHOT-FX): an explosion the guest cannot derive: where and how big. Unreliable, never repeated: a lost one is a missed flash. */
#define MP_BLAST_BYTES 11u
#define MP_BLAST_MODEM_MS 500u   /* a modem guest gets at most 2 a second; more are dropped */
static inline unsigned mp_blast_put(uint8_t *o, uint32_t tag, const float pos[3], float radius) {
    net_put32(o, tag);
    for (unsigned k = 0; k < 3; k++) net_put16(o + 4 + 2 * k, (uint16_t)(int16_t)net_snap_round(net_input_pin(net_f32_or_zero(&pos[k]), -4000.0f, 4000.0f) * 8.0f));
    o[10] = net_snap_u8_pack(net_f32_or_zero(&radius), 16.0f);
    return MP_BLAST_BYTES;
}
static inline int mp_blast_take(const uint8_t *d, unsigned len, uint32_t tag, float pos[3], float *radius) {
    if (!d || len != MP_BLAST_BYTES || net_get32(d) != tag) return 0;
    for (unsigned k = 0; k < 3; k++) pos[k] = (float)(int16_t)net_get16(d + 4 + 2 * k) * 0.125f;
    *radius = (float)d[10] * 0.0625f;
    return 1;
}

/* RULES. The scores of all and the in-game mask; team score 0 and 1 (free for all: each player's score is its own). */
/* Players whose scores ride in RULES itself: all of them up to 16. */
static inline unsigned mp_rules_shown(unsigned n) {
    return n < MP_RULES_SHOWN_MAX ? n : MP_RULES_SHOWN_MAX;
}

static inline void mp_rules_row_put(uint8_t *b, const mp_authority_player_t *p) {
    net_put32(b, (uint32_t)p->score);
    net_put16(b + 4, p->kills);
    net_put16(b + 6, p->deaths);
    net_put16(b + 8, p->suicides);
    net_put16(b + 10, p->betrayals);
    b[12] = p->team;
}

static inline void mp_rules_row_get(mp_authority_player_t *p, const uint8_t *b) {
    p->score = (int32_t)net_get32(b);
    p->kills = net_get16(b + 4);
    p->deaths = net_get16(b + 6);
    p->suicides = net_get16(b + 8);
    p->betrayals = net_get16(b + 10);
    p->team = b[12];
}

static inline unsigned mp_rules_put(uint8_t *out, const mp_authority_t *a, unsigned n, uint32_t tick, uint32_t tag) {
    if (n > NET_MAX_PLAYERS) return 0;
    const unsigned shown = mp_rules_shown(n);
    net_put32(out, tag); net_put32(out + 4, tick); out[8] = a->in_game; out[9] = (uint8_t)n;
    net_put32(out + 10, (uint32_t)a->team_score[0]); net_put32(out + 14, (uint32_t)a->team_score[1]);
    for (unsigned i = 0; i < shown; i++)
        mp_rules_row_put(out + MP_RULES_HEAD_BYTES + i * MP_RULES_PLAYER_BYTES, &a->player[i]);
    return MP_RULES_BYTES(shown);
}

/* Host: the scores of players 16 and up, after a RULES of the same tick. 0: none to send. */
static inline unsigned mp_rules_more_put(uint8_t *out, const mp_authority_t *a, unsigned n,
                                         uint32_t tick, uint32_t tag) {
    const unsigned first = mp_rules_shown(n);
    if (n > NET_MAX_PLAYERS || first >= n)
        return 0;
    const unsigned count = n - first;
    net_put32(out, tag);
    net_put32(out + 4, tick);
    out[8] = (uint8_t)first;
    out[9] = (uint8_t)count;
    for (unsigned k = 0; k < count; k++) {
        uint8_t *b = out + MP_RULES_MORE_HEAD_BYTES + k * MP_RULES_PLAYER_BYTES;
        mp_rules_row_put(b, &a->player[first + k]);
    }
    return MP_RULES_MORE_BYTES(count);
}
static inline int mp_rules_take(mp_authority_t *a, unsigned n, uint32_t tag, const uint8_t *data, unsigned len) {
    const unsigned shown = mp_rules_shown(n);
    if (!data || n > NET_MAX_PLAYERS || len != MP_RULES_BYTES(shown) || net_get32(data) != tag ||
            data[9] != n)
        return 0;
    const uint32_t tick = net_get32(data + 4);
    if (a->rules_valid && (int32_t)(tick - a->rules_seen) < 0) return 0;
    for (unsigned i = 0; i < shown; i++) {
        if (data[MP_RULES_HEAD_BYTES + i * MP_RULES_PLAYER_BYTES + 12] >= NET_MAX_PLAYERS)
            return 0;
    }
    a->rules_seen = tick; a->rules_valid = 1; a->in_game = data[8];
    a->team_score[0] = (int32_t)net_get32(data + 10); a->team_score[1] = (int32_t)net_get32(data + 14);
    for (unsigned i = 0; i < shown; i++)
        mp_rules_row_get(&a->player[i], data + MP_RULES_HEAD_BYTES + i * MP_RULES_PLAYER_BYTES);
    return 1;
}

/* Guest: RULES_MORE, taken only for the tick of the RULES last taken; a late one is dropped and
 * a lost one is repaired by the next repeat. */
static inline int mp_rules_more_take(mp_authority_t *a, unsigned n, uint32_t tag,
                                     const uint8_t *data, unsigned len) {
    if (!data || len < MP_RULES_MORE_HEAD_BYTES || n > NET_MAX_PLAYERS)
        return 0;
    const unsigned first = data[8];
    const unsigned count = data[9];
    if (first != mp_rules_shown(n) || first + count != n || len != MP_RULES_MORE_BYTES(count))
        return 0;
    if (net_get32(data) != tag || !a->rules_valid || net_get32(data + 4) != a->rules_seen)
        return 0;
    for (unsigned k = 0; k < count; k++) {
        if (data[MP_RULES_MORE_HEAD_BYTES + k * MP_RULES_PLAYER_BYTES + 12] >= NET_MAX_PLAYERS)
            return 0;
    }
    for (unsigned k = 0; k < count; k++) {
        const uint8_t *b = data + MP_RULES_MORE_HEAD_BYTES + k * MP_RULES_PLAYER_BYTES;
        mp_rules_row_get(&a->player[first + k], b);
    }
    return 1;
}
/* Bounded: change at most every min ms, repeat each second; loss repairs itself. */
static inline uint32_t mp_rules_sig(const uint8_t *b, unsigned len) {   /* FNV-1a over everything but the tag and the tick */
    uint32_t h = 2166136261u;
    for (unsigned i = 8; i < len; i++) h = (h ^ b[i]) * 16777619u;
    return h;
}
static inline int mp_rules_due(int sent, uint32_t last_sig, uint32_t sig, uint32_t last_ms, uint32_t now, int modem) {
    const uint32_t age = now - last_ms;
    return !sent || age >= MP_RULES_REPEAT_MS || (sig != last_sig && age >= (modem ? MP_RULES_MODEM_MIN_MS : MP_RULES_MIN_MS));
}
#include "mp_net_vehicles.h"
#endif
