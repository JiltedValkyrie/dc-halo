#ifndef FIREFIGHT_HEAL_H
#define FIREFIGHT_HEAL_H
/* FIREFIGHT / OUTPOST bots and the health and shield packs (hardware boot 2026-10-25: "Do they not pick up health? If they are in the Warthog they don't try to get health packs and come
 * back."). Halo: DCE DEPARTURE, not OpenCE: in OpenCE only a player on foot takes a pack (players.c:4595 player_examine_nearby_objects, :4508 parent_object_index == NONE; health is
 * object_restore_body, :4422-4432); ai/ has no item pickup at all. The bots are a port feature (OUTPOST), so they get one, on these rules:
 *
 * ON FOOT (the walk, ffhl_foot; B4's rule made firmer): a bot whose health is under FFHL_HEALTH of its maximum wants a health pack, one whose shield is under FFHL_SHIELD a shield pack.
 *   It goes for the nearest wanted pack within FFHL_SEEK_WU of it (the detour cap) and within the leash of the player, when no enemy is within FFHL_BLANK_WU (point blank: it keeps
 *   fighting) and either no enemy is within FFHL_CALM_WU, or the pack is nearer than the nearest enemy by FFHL_NEARER_WU, or it is badly hurt (under FFHL_CRITICAL of health + shield).
 *   Once it goes it is COMMITTED (hysteresis: no flip-flop as the enemies move): it walks on until it takes the pack, the pack is gone, it no longer wants it, an enemy comes to point
 *   blank, or FFHL_MAX_S passed; a walk given up waits FFHL_COOL_S before the next.
 * IN A VEHICLE (ffhl_seat): a seated bot (driver, gunner or passenger) whose health + shield is under FFHL_SEAT_FIT of the maxima, while the vehicle stands (under FFHL_SEAT_SPEED: the
 *   player stopped, or a bot driver holds), no enemy is within FFHL_SEAT_CALM_WU, and a wanted pack lies within FFHL_SEAT_DETOUR_WU of the vehicle, GETS OUT for it (the seat plan's
 *   EXIT, as a reviver does; never mid-combat, never moving), walks to it committed (the foot rule, its own time cap FFHL_SEAT_MAX_S), and when done the seat plan boards it again
 *   (firefight_hog.h: it boards while the player rides, the free seat it left first). A walk given up blocks the next exit for FFHL_SEAT_COOL_S. No teleport: it walks both ways.
 * Distances in world units (1 wu is about 3 m); seconds. Portable C (host tested, tests/firefight_heal_test.c). Cost: one pass over the level's pickups (GP_MAX_PICKUPS) a bot a frame. */
#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>

#define FFHL_HEALTH 0.80f          /* B4's FFA_PICKUP_HEALTH */
#define FFHL_SHIELD 0.50f          /* B4's FFA_PICKUP_SHIELD */
#define FFHL_SEEK_WU 15.0f         /* the detour cap on foot (about 45 m) */
#define FFHL_BLANK_WU 5.0f         /* an enemy this near: it keeps fighting */
#define FFHL_CALM_WU 15.0f
#define FFHL_NEARER_WU 2.0f
#define FFHL_CRITICAL 0.40f        /* health + shield over their maxima */
#define FFHL_TAKE_WU 0.7f          /* B4's FFA_PICKUP_TAKE_WU */
#define FFHL_MAX_S 8.0f
#define FFHL_COOL_S 4.0f
#define FFHL_SEAT_FIT 0.50f
#define FFHL_SEAT_SPEED 1.0f       /* wu a second */
#define FFHL_SEAT_CALM_WU 12.0f
#define FFHL_SEAT_DETOUR_WU 10.0f  /* the pack from the vehicle (about 30 m) */
#define FFHL_SEAT_MAX_S 12.0f
#define FFHL_SEAT_COOL_S 10.0f
#define FFHL_GREN_WANT 2           /* F-OUTPOST-BOT-LOOT: a bot with fewer grenades than this (of its own type) goes for a grenade drop of that type (the cap is GP_GRENADE_MAX, 4) */

enum { FFHL_PACK_HEALTH = 1, FFHL_PACK_SHIELD = 2, FFHL_PACK_GRENADE = 3 };   /* FFHL_PACK_GRENADE + the grenade type (0 fragmentation, 1 plasma): F-OUTPOST-BOT-LOOT */
typedef struct { float pos[3]; uint8_t kind, live; } ffhl_pack_t;                       /* kind FFHL_PACK_*, 0: not a pack a bot takes */
typedef struct { float pos[3]; float health, max_body, shield, max_shield, enemy_d; uint8_t grenades, grenade_type; } ffhl_bot_t;   /* absolute vitality; enemy_d: the nearest live enemy, 1e9 none; grenades of grenade_type (255: none) */
typedef struct { int8_t pack; uint8_t from_seat; float t, cool, seat_cool; } ffhl_t;    /* one bot: the committed pack (-1 none), whether it got out of a seat for it, the walk's age, the cooldowns */

static inline void ffhl_init(ffhl_t *s) { s->pack = -1; s->from_seat = 0; s->t = s->cool = s->seat_cool = 0.0f; }
static inline float ffhl_d2(const float a[3], const float b[3]) { const float x = a[0] - b[0], y = a[1] - b[1]; return shz_vec2_magnitude_sqr(shz_vec2_init(x, y)); }
static inline int ffhl_wants(const ffhl_bot_t *b, unsigned kind) {
    if (kind == FFHL_PACK_HEALTH) return b->max_body > 0.0f && b->health < b->max_body * FFHL_HEALTH;
    if (kind == FFHL_PACK_SHIELD) return b->max_shield > 0.0f && b->shield < b->max_shield * FFHL_SHIELD;
    if (kind == FFHL_PACK_GRENADE || kind == FFHL_PACK_GRENADE + 1u) return b->grenade_type == kind - FFHL_PACK_GRENADE && b->grenades < FFHL_GREN_WANT;   /* its own type, running low */
    return 0;
}
static inline float ffhl_fit(const ffhl_bot_t *b) {
    const float m = b->max_body + b->max_shield;
    return m > 0.0f ? (b->health + b->shield) / m : 1.0f;
}
/* the walk ends: success (no cooldown) or given up (the cooldowns) */
static inline void ffhl_end(ffhl_t *s, int given_up) {
    if (given_up) { s->cool = FFHL_COOL_S; if (s->from_seat) s->seat_cool = FFHL_SEAT_COOL_S; }
    s->pack = -1; s->from_seat = 0; s->t = 0.0f;
}

/* On foot, once a frame for a living bot not in a seat. -> the pack index to walk to (and take at FFHL_TAKE_WU), -1 none. leash: how far from the player a pack may lie (its follow
 * distance and the leash's extra), ignored for a bot that got out of a seat for that pack. can_walk: its plan this frame may become the walk (FOLLOW, RETREAT); 0 for a HOLD order or a
 * revive: no walk starts, and one under way ends at once with no cooldown (a bot out of a seat for it is then free to board again, not left standing for FFHL_SEAT_MAX_S). */
static inline int ffhl_foot(ffhl_t *s, const ffhl_bot_t *b, const ffhl_pack_t *packs, unsigned n, const float player[3], float leash, int can_walk, float dt) {
    if (s->cool > 0.0f) s->cool -= dt;
    if (s->seat_cool > 0.0f) s->seat_cool -= dt;
    if (!can_walk) { if (s->pack >= 0) ffhl_end(s, 0); return -1; }
    if (s->pack >= 0) {   /* committed */
        s->t += dt;
        const unsigned k = (unsigned)s->pack;
        if (k >= n || !packs[k].live || !ffhl_wants(b, packs[k].kind)) { ffhl_end(s, 0); return -1; }   /* taken (by it or anyone), or no longer needed */
        if (b->enemy_d <= FFHL_BLANK_WU || s->t > (s->from_seat ? FFHL_SEAT_MAX_S : FFHL_MAX_S)) { ffhl_end(s, 1); return -1; }
        return s->pack;
    }
    if (s->cool > 0.0f || b->enemy_d <= FFHL_BLANK_WU) return -1;
    const int critical = ffhl_fit(b) < FFHL_CRITICAL;
    int best = -1;
    float best_d2 = FFHL_SEEK_WU * FFHL_SEEK_WU;
    for (unsigned k = 0; k < n && k < 127u; k++) {
        if (!packs[k].live || !ffhl_wants(b, packs[k].kind)) continue;
        const float d2 = ffhl_d2(packs[k].pos, b->pos);
        if (d2 > best_d2 || ffhl_d2(packs[k].pos, player) > leash * leash) continue;
        const float near = b->enemy_d - FFHL_NEARER_WU;
        if (!(b->enemy_d > FFHL_CALM_WU || critical || (near > 0.0f && d2 < near * near))) continue;
        best = (int)k; best_d2 = d2;
    }
    if (best >= 0) { s->pack = (int8_t)best; s->t = 0.0f; }
    return best;
}

/* In a seat, at each seat check (dt: the seconds since the last). -> 1: the bot gets out (and does not board) for a pack, 0: it keeps its seat. veh: the vehicle's centre; speed in wu a second.
 * allowed: 0 for a bot held by a HOLD order or chosen to revive: it never leaves its seat for a pack, and a pending exit for one is dropped (no cooldown). */
static inline int ffhl_seat(ffhl_t *s, const ffhl_bot_t *b, const ffhl_pack_t *packs, unsigned n, const float veh[3], float speed, int allowed, float dt) {
    if (s->seat_cool > 0.0f) s->seat_cool -= dt;
    if (!allowed) { if (s->from_seat) ffhl_end(s, 0); return 0; }
    if (s->from_seat) {   /* already leaving for its pack: still out unless the exit never happened in time */
        s->t += dt;
        const unsigned k = (unsigned)s->pack;
        if (s->pack < 0 || k >= n || !packs[k].live || !ffhl_wants(b, packs[k].kind)) { ffhl_end(s, 0); return 0; }
        if (s->t > FFHL_SEAT_MAX_S) { ffhl_end(s, 1); return 0; }
        return 1;
    }
    if (s->seat_cool > 0.0f || speed > FFHL_SEAT_SPEED || b->enemy_d <= FFHL_SEAT_CALM_WU || ffhl_fit(b) >= FFHL_SEAT_FIT) return 0;
    int best = -1;
    float best_d2 = FFHL_SEAT_DETOUR_WU * FFHL_SEAT_DETOUR_WU;
    for (unsigned k = 0; k < n && k < 127u; k++) {
        if (!packs[k].live || packs[k].kind > FFHL_PACK_SHIELD || !ffhl_wants(b, packs[k].kind)) continue;   /* a grenade drop is never worth leaving a seat for */
        const float d2 = ffhl_d2(packs[k].pos, veh);
        if (d2 <= best_d2) { best = (int)k; best_d2 = d2; }
    }
    if (best < 0) return 0;
    s->pack = (int8_t)best; s->from_seat = 1; s->t = 0.0f;
    return 1;
}
#endif
