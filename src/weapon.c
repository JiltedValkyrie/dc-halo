#include <string.h>
#include "collision.h"
#include "weapon.h"

static const int magazine_capacity[WPN_TYPES] = { WPN_MAG, 60 };
static const int reserve_capacity[WPN_TYPES] = { 120, 600 };
static const float reload_time[WPN_TYPES] = { WPN_RELOAD_TIME, 2.5f };
/* a10 Xbox tags: pistol 3.5 and assault rifle 15 rounds/s. OpenCE's
 * weapon_trigger_can_fire_again quantizes these to 9 and 2 ticks at 30 Hz. */
static const float fire_interval[WPN_TYPES] = { WPN_FIRE_INTERVAL, 2.0f / 30.0f };

int weapon_mag_capacity(const weapon_t *w) { return magazine_capacity[w->kind]; }
float weapon_damage(const weapon_t *w) { return w->kind == WPN_RIFLE ? 10.0f : 25.0f; }
float weapon_range(const weapon_t *w) { return w->kind == WPN_RIFLE ? 55.0f : WPN_RANGE; }

int weapon_select(weapon_t *w, unsigned kind) {
    if (kind >= WPN_TYPES || kind == w->kind || !w->slots[kind].owned) return 0;
    w->slots[w->kind].mag = w->mag;
    w->slots[w->kind].reserve = w->reserve;
    w->kind = kind;
    w->mag = w->slots[kind].mag;
    w->reserve = w->slots[kind].reserve;
    w->reload_t = 0.0f; w->kick = w->flash = 0.0f;
    if (w->cooldown < 0.25f) w->cooldown = 0.25f;
    return 1;
}

int weapon_switch(weapon_t *w) { return weapon_select(w, (w->kind + 1) % WPN_TYPES); }

unsigned weapon_ammo_room(const weapon_t *w, unsigned kind) {
    if (kind >= WPN_TYPES || !w->slots[kind].owned) return 0;
    int reserve = kind == w->kind ? w->reserve : w->slots[kind].reserve;
    return reserve < reserve_capacity[kind] ? (unsigned)(reserve_capacity[kind] - reserve) : 0;
}

unsigned weapon_pickup_room(const weapon_t *w, unsigned kind) {
    if (kind >= WPN_TYPES) return 0;
    return w->slots[kind].owned ? weapon_ammo_room(w, kind) :
        (unsigned)(magazine_capacity[kind] + reserve_capacity[kind]);
}

unsigned weapon_add_ammo(weapon_t *w, unsigned kind, unsigned rounds) {
    unsigned room = weapon_ammo_room(w, kind);
    if (rounds > room) rounds = room;
    if (!rounds) return 0;
    if (kind == w->kind) w->reserve += (int)rounds;
    else w->slots[kind].reserve += (int)rounds;
    return rounds;
}

unsigned weapon_give(weapon_t *w, unsigned kind, unsigned rounds) {
    if (kind >= WPN_TYPES) return 0;
    if (w->slots[kind].owned) return weapon_add_ammo(w, kind, rounds);
    w->slots[kind].owned = 1;
    unsigned magazine = rounds < (unsigned)magazine_capacity[kind] ? rounds : (unsigned)magazine_capacity[kind];
    w->slots[kind].mag = (int)magazine;
    w->slots[kind].reserve = 0;
    if (kind == w->kind) { w->mag = (int)magazine; w->reserve = 0; }
    return magazine + weapon_add_ammo(w, kind, rounds - magazine);
}

void weapon_init(weapon_t *w) {
    memset(w, 0, sizeof(*w));
    w->mag = WPN_MAG;
    w->reserve = WPN_RESERVE;
    w->slots[WPN_PISTOL].owned = 1;
    for (int i = 0; i < WPN_IMPACTS; i++)
        w->impacts[i].age = 1e9f;
}

static void reload(weapon_t *w) {
    int take = weapon_mag_capacity(w) - w->mag;
    if (take > w->reserve)
        take = w->reserve;
    w->mag += take;
    w->reserve -= take;
}

int weapon_update(weapon_t *w, float dt, int fire_held, int reload_pressed, const float eye[3], const float dir[3]) {
    int ev = 0;
    for (int i = 0; i < WPN_IMPACTS; i++)
        w->impacts[i].age += dt;
    w->kick -= 8.0f * dt;
    if (w->kick < 0) w->kick = 0;
    w->flash -= 14.0f * dt;
    if (w->flash < 0) w->flash = 0;
    if (w->cooldown > 0) {
        w->cooldown -= dt;
        /* Frame time is floating-point; source tick boundaries must not drift
         * one rendered frame late from a few ulps of subtraction error. */
        if (w->cooldown < 0.000001f) w->cooldown = 0;
    }

    if (w->reload_t > 0) {
        w->reload_t -= dt;
        if (w->reload_t <= 0) {
            w->reload_t = 0;
            reload(w);
        }
        return ev;
    }
    if (reload_pressed && w->mag < weapon_mag_capacity(w) && w->reserve > 0) {
        w->reload_t = reload_time[w->kind];
        return ev | WPN_EV_RELOAD;
    }
    if (!fire_held || w->cooldown > 0)
        return ev;
    if (w->mag == 0) {
        w->cooldown = 0.4f;
        if (w->reserve > 0) {
            w->reload_t = reload_time[w->kind];
            return ev | WPN_EV_RELOAD;
        }
        return ev | WPN_EV_DRY;
    }
    w->mag--;
    w->cooldown = fire_interval[w->kind];
    w->kick = 1.0f;
    w->flash = 1.0f;
    ev |= WPN_EV_FIRE;
    float range = weapon_range(w);
    float end[3] = { eye[0] + dir[0] * range, eye[1] + dir[1] * range, eye[2] + dir[2] * range };
    coll_trace_t t;
    if (coll_trace(eye, end, 0.0f, &t)) {
        wpn_impact *im = &w->impacts[w->next_impact];
        w->next_impact = (w->next_impact + 1) % WPN_IMPACTS;
        for (int k = 0; k < 3; k++) {
            im->pos[k] = eye[k] + dir[k] * range * t.fraction + t.normal[k] * 0.01f;
            im->normal[k] = t.normal[k];
        }
        im->age = 0;
        ev |= WPN_EV_HIT;
    }
    return ev;
}

float weapon_lowered(const weapon_t *w) {
    if (w->reload_t <= 0)
        return 0;
    float p = 1.0f - w->reload_t / reload_time[w->kind];   /* 0..1 through the reload */
    return p < 0.25f ? p / 0.25f : p > 0.75f ? (1.0f - p) / 0.25f : 1.0f;
}
