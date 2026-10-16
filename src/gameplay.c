#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "gameplay.h"

#define GP_SENSE_BUDGET 4
#define GP_MOVE_GROUPS 4 /* Eight actors move per tick; 7.5 Hz each. */
#define GP_MAX_STEPS 4

static int finite_float(float value) {
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return (bits & 0x7f800000u) != 0x7f800000u;
}

static int valid_pos(const float p[3]) {
    return p && finite_float(p[0]) && finite_float(p[1]) && finite_float(p[2]);
}

static float length2(const float v[3]) {
    shz_vec3_t a = shz_vec3_init(v[0], v[1], v[2]);
    return shz_vec3_dot(a, a);
}

static float distance2(const float a[3], const float b[3]) {
    return shz_vec3_distance_sqr(shz_vec3_init(a[0], a[1], a[2]),
                                 shz_vec3_init(b[0], b[1], b[2]));
}

static void emit(gameplay_t *g, const gameplay_world_t *w, unsigned kind,
                 uint32_t id, const float pos[3], const float to[3]) {
    g->events |= kind;
    if (w && w->event) w->event(w->user, kind, id, pos, to);
}

static void emit_player_hurt(gameplay_t *g, const gameplay_world_t *w,
                             uint32_t source, float scale) {
    g->events |= GP_EVENT_PLAYER_HURT;
    if (w && w->event) {
        float effect[3] = { scale, 0.0f, 0.0f };
        w->event(w->user, GP_EVENT_PLAYER_HURT, source, g->player_pos, effect);
    }
}

static float trace(const gameplay_world_t *w, const float a[3], const float b[3], float radius) {
    if (!w || !w->trace) return 1.0f;
    float fraction = w->trace(w->user, a, b, radius);
    if (!finite_float(fraction) || fraction < 0.0f) return 0.0f;
    return fraction > 1.0f ? 1.0f : fraction;
}

static uint32_t random_next(gameplay_t *g) {
    uint32_t x = g->rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return g->rng = x;
}

static int hostile(unsigned a, unsigned b) {
    if (!a || !b || a == b) return 0;
    if ((a == GP_HUMAN && b == GP_SENTINEL) || (b == GP_HUMAN && a == GP_SENTINEL)) return 0;
    return 1;
}

static float player_eye_height(const gameplay_t *g) {
    return g->player.crouched ? GP_PLAYER_CROUCH_HEIGHT : GP_PLAYER_HEIGHT;
}

static float actor_max_body_health(unsigned kind) {
    switch (kind) {
    case GP_CREW: return 40.0f;
    case GP_MARINE: return 100.0f;
    case GP_GRUNT: return 45.0f;
    case GP_JACKAL: return 65.0f;
    case GP_ELITE: return 110.0f;
    case GP_HUNTER: return 300.0f;
    default: return 0.0f;
    }
}

float gameplay_actor_body_vitality(const gameplay_actor_t *actor) {
    if (!actor || !actor->occupied || actor->state == GP_DEAD || !finite_float(actor->health)) return 0.0f;
    float maximum = actor_max_body_health(actor->kind);
    if (maximum <= 0.0f || actor->health <= 0.0f) return 0.0f;
    float fraction = actor->health / maximum;
    return fraction < 1.0f ? fraction : 1.0f;
}

static void remember(gameplay_t *g, gameplay_actor_t *a) {
    gameplay_persistent_t *p = &g->persistent[a->persist];
    memcpy(p->pos, a->pos, sizeof(p->pos));
    p->yaw = a->yaw; p->health = a->health; p->shield = a->shield;
    p->dead = a->state == GP_DEAD;
    p->waypoint = a->waypoint;
}

void gameplay_init(gameplay_t *g, unsigned difficulty, uint32_t seed) {
    memset(g, 0, sizeof(*g));
    g->player.health = g->player.shield = 100.0f;
    g->difficulty = difficulty > 3 ? 3 : (uint8_t)difficulty;
    g->rng = seed ? seed : 0x9e3779b9u;
}

void gameplay_clear_actors(gameplay_t *g) {
    for (int i = 0; i < GP_MAX_ACTORS; i++)
        if (g->actors[i].occupied) remember(g, &g->actors[i]);
    memset(g->actors, 0, sizeof(g->actors));
    memset(g->pickups, 0, sizeof(g->pickups));
    memset(g->grenades, 0, sizeof(g->grenades));
    g->accumulator = 0.0f;
}

void gameplay_suspend_actor(gameplay_t *g, int slot) {
    if (slot < 0 || slot >= GP_MAX_ACTORS || !g->actors[slot].occupied) return;
    remember(g, &g->actors[slot]);
    g->actors[slot].occupied = 0;
    for (int i = 0; i < GP_MAX_ACTORS; i++)
        if (g->actors[i].target == slot) { g->actors[i].target = -2; g->actors[i].last_seen = 0; }
}

void gameplay_forget_actor(gameplay_t *g, uint32_t id) {
    if (id == GP_INVALID_ID) return;
    for (int i = 0; i < GP_MAX_ACTORS; i++)
        if (g->actors[i].occupied && g->actors[i].id == id) gameplay_suspend_actor(g, i);
    for (int i = 0; i < g->persistent_count; i++)
        if (g->persistent[i].id == id) g->persistent[i].id = GP_INVALID_ID;
}

int gameplay_spawn(gameplay_t *g, uint32_t id, uint16_t encounter,
                   uint32_t model_tag, uint8_t kind, uint8_t faction,
                   const float pos[3], float yaw) {
    if (id == GP_INVALID_ID || !valid_pos(pos) || !finite_float(yaw) ||
        kind > GP_HUNTER || faction > GP_SENTINEL) return GP_SPAWN_INVALID;
    int slot = -1, record = -1, free_record = -1;
    for (int i = 0; i < GP_MAX_ACTORS; i++) {
        gameplay_actor_t *a = &g->actors[i];
        if (a->occupied && a->id == id) return a->state == GP_DEAD ? GP_SPAWN_DEAD : i;
        if (slot < 0 && (!a->occupied || (a->state == GP_DEAD && a->death_age > 1.0f))) slot = i;
    }
    for (int i = 0; i < g->persistent_count; i++) {
        if (g->persistent[i].id == id) { record = i; break; }
        if (g->persistent[i].id == GP_INVALID_ID && free_record < 0) free_record = i;
    }
    if (record >= 0 && g->persistent[record].dead) return GP_SPAWN_DEAD;
    if (slot < 0 || (record < 0 && free_record < 0 && g->persistent_count == GP_MAX_PERSISTENT)) return GP_SPAWN_FULL;
    gameplay_actor_t *a = &g->actors[slot];
    memset(a, 0, sizeof(*a));
    a->occupied = 1; a->id = id; a->encounter = encounter; a->model_tag = model_tag;
    a->variant_tag = GP_INVALID_ID; a->kind = kind; a->faction = faction;
    a->target = -2; a->yaw = yaw; a->radius = 0.18f; a->height = 0.60f;
    a->weapon = kind == GP_CREW ? GP_NO_WEAPON : GP_WEAPON_UNKNOWN;   /* the caller sets the variant's weapon */
    a->grenade_type = GP_NO_WEAPON;
    a->health = actor_max_body_health(kind);
    if (kind == GP_GRUNT) { a->height = 0.38f; a->radius = 0.16f; }
    if (kind == GP_JACKAL) { a->shield = 35.0f; }
    if (kind == GP_ELITE) { a->shield = 70.0f; a->height = 0.72f; }
    if (kind == GP_HUNTER) { a->height = 0.90f; a->radius = 0.28f; }
    /* a10 biped tags, autoaim_width at 0x458: elite .07, grunt .07, cyborg .08, marine .06. Jackal/crew/hunter not read: radius. */
    a->autoaim_width = kind == GP_ELITE || kind == GP_GRUNT ? 0.07f : kind == GP_MARINE ? 0.06f : a->radius;
    /* a10 biped tags, unit flags at 0x17c (tools/assets/halotags.py, Biped "unit flags"): elite 0x440000, grunt 0x40000, marine_armored
     * 0x1840000, cyborg 0x448008, crewman 0x40000, pilot 0x40000. None sets bit 19 (inconsequential) or bit 21 (ignored by autoaiming), so
     * every a10 actor gets 0. Only the cinematic wounded marines (0x100200, special) differ and they are not hostile. A biped tag that does
     * set them would set aim_flags here. */
    a->aim_flags = 0;
    memcpy(a->pos, pos, sizeof(a->pos));
    if (record >= 0) {
        gameplay_persistent_t *p = &g->persistent[record];
        memcpy(a->pos, p->pos, sizeof(a->pos));
        a->yaw = p->yaw; a->health = p->health; a->shield = p->shield;
        a->waypoint = p->waypoint;
    } else {
        record = free_record >= 0 ? free_record : g->persistent_count++;
        g->persistent[record].id = id;
    }
    a->persist = (uint16_t)record;
    /* Stagger opening shots; simultaneous encounter activation has no instant volley. */
    a->cooldown = 0.3f + (float)(random_next(g) & 255u) * (1.0f / 256.0f);
    remember(g, a);
    return slot;
}

int gameplay_set_waypoints(gameplay_t *g, int slot, const float (*points)[3], unsigned count) {
    if (slot < 0 || slot >= GP_MAX_ACTORS || !g->actors[slot].occupied ||
        count > GP_MAX_WAYPOINTS || (count && !points)) return 0;
    for (unsigned i = 0; i < count; i++) if (!valid_pos(points[i])) return 0;
    gameplay_actor_t *a = &g->actors[slot];
    if (count) memcpy(a->waypoints, points, count * sizeof(*points));
    if (a->waypoint_count) a->waypoint = 0; /* New orders restart an existing route. */
    if (a->waypoint > count) a->waypoint = (uint8_t)count;
    a->waypoint_count = (uint8_t)count;
    remember(g, a);
    return 1;
}

int gameplay_living_count(const gameplay_t *g, uint16_t encounter) {
    int count = 0;
    for (int i = 0; i < GP_MAX_ACTORS; i++)
        count += g->actors[i].occupied && g->actors[i].encounter == encounter && g->actors[i].state != GP_DEAD;
    return count;
}

void gameplay_remove_encounter(gameplay_t *g, uint16_t encounter, int killed) {
    for (int i = 0; i < GP_MAX_ACTORS; i++) {
        gameplay_actor_t *a = &g->actors[i];
        if (!a->occupied || a->encounter != encounter) continue;
        if (killed) { a->health = a->shield = 0.0f; a->state = GP_DEAD; }
        remember(g, a); a->occupied = 0;
    }
}

unsigned gameplay_take_events(gameplay_t *g) {
    unsigned events = g->events;
    g->events = 0;
    return events;
}

static void damage_player_from(gameplay_t *g, float damage, const float source[3],
                               uint32_t rumble_source, float rumble_scale, const gameplay_world_t *world) {
    gameplay_player_t *p = &g->player;
    if (p->god_mode) return;   /* local debug cheat (pause menu): damage does nothing. It used to kill, so one hit ended every god mode run. */
    if (p->dead || p->invulnerable || !finite_float(damage) || damage <= 0.0f) return;
    p->hurt_delay = 4.0f; p->damage_flash = 0.5f;
    memcpy(p->hit_source, source ? source : g->player_pos, sizeof(p->hit_source));
    p->hit_serial++;
    if (p->shield >= damage) p->shield -= damage;
    else { p->health -= damage - p->shield; p->shield = 0.0f; }
    emit_player_hurt(g, world, rumble_source, rumble_scale);
    if (p->health <= 0.0f) {
        p->health = 0.0f; p->dead = 1;
        emit(g, world, GP_EVENT_PLAYER_DEAD, GP_INVALID_ID, g->player_pos, g->player_pos);
    }
}

void gameplay_damage_player(gameplay_t *g, float damage, const gameplay_world_t *world) {
    damage_player_from(g, damage, NULL, GP_INVALID_ID, 1.0f, world);
}

void gameplay_damage_actor(gameplay_t *g, int slot, float damage, const gameplay_world_t *world) {
    if (slot < 0 || slot >= GP_MAX_ACTORS || !finite_float(damage) || damage <= 0.0f) return;
    gameplay_actor_t *a = &g->actors[slot];
    if (!a->occupied || a->state == GP_DEAD) return;
    a->hurt = 0.2f;
    if (a->shield >= damage) a->shield -= damage;
    else { a->health -= damage - a->shield; a->shield = 0.0f; }
    if (a->health <= 0.0f) {
        a->health = 0.0f; a->shield = 0.0f; a->state = GP_DEAD; a->target = -2;
        emit(g, world, GP_EVENT_ACTOR_DEAD, a->id, a->pos, a->pos);
    }
    remember(g, a);
}

/* Three overlapping spheres approximate a body capsule. Only fired shots do the
 * square roots; broad-phase squared bounds reject most actors first. */
static float body_hit(const float origin[3], const float dir[3], const float feet[3],
                      float height, float radius, float limit) {
    float nearest = limit;
    shz_vec3_t ray_origin = shz_vec3_init(origin[0], origin[1], origin[2]);
    shz_vec3_t ray_dir = shz_vec3_init(dir[0], dir[1], dir[2]);
    for (int s = 0; s < 3; s++) {
        shz_vec3_t center = shz_vec3_init(feet[0], feet[1], feet[2] + radius + s * (height * 0.5f - radius));
        shz_vec3_t delta = shz_vec3_sub(center, ray_origin);
        float along = shz_vec3_dot(delta, ray_dir);
        float radial2 = shz_vec3_dot(delta, delta) - along * along;
        float rr = radius * radius;
        if (radial2 > rr || along + radius < 0.0f || along - radius >= nearest) continue;
        float hit = along - shz_sqrtf(rr - radial2);
        if (hit < 0.0f) hit = 0.0f;
        if (hit < nearest) nearest = hit;
    }
    return nearest;
}

int gameplay_hitscan(gameplay_t *g, const float origin[3], const float direction[3],
                     float range, float damage, const gameplay_world_t *world) {
    if (!valid_pos(origin) || !valid_pos(direction) || !finite_float(range) || range <= 0.0f) return -1;
    float d2 = length2(direction);
    if (d2 < 1.0e-8f || !finite_float(d2)) return -1;
    float inv = shz_inv_sqrtf(d2);
    float dir[3] = { direction[0] * inv, direction[1] * inv, direction[2] * inv };
    float end[3] = { origin[0] + dir[0] * range, origin[1] + dir[1] * range, origin[2] + dir[2] * range };
    float nearest = range * trace(world, origin, end, 0.0f);
    int hit = -1;
    for (int i = 0; i < GP_MAX_ACTORS; i++) {
        gameplay_actor_t *a = &g->actors[i];
        if (!a->occupied || a->state == GP_DEAD) continue;
        float d = body_hit(origin, dir, a->pos, a->height, a->radius, nearest);
        if (d < nearest) { nearest = d; hit = i; }
    }
    if (hit >= 0) {
        gameplay_actor_t *a = &g->actors[hit];
        if (hostile(GP_HUMAN, a->faction) || g->friendly_fire) {
            gameplay_damage_actor(g, hit, damage, world);
            if (a->state != GP_DEAD && hostile(GP_HUMAN, a->faction)) {
                a->target = -1; a->last_seen = 2.0f;
                memcpy(a->last_target, g->player_pos, sizeof(a->last_target));
            }
        }
    }
    return hit;
}

static int target_position(const gameplay_t *g, const gameplay_actor_t *a, float pos[3]) {
    if (a->target == -1) {
        if (g->player.dead) return 0;
        memcpy(pos, g->player_pos, 3 * sizeof(float));
        pos[2] += player_eye_height(g) * 0.8f; /* Aim at chest in either stance. */
        return 1;
    }
    if (a->target >= 0 && a->target < GP_MAX_ACTORS) {
        const gameplay_actor_t *target = &g->actors[a->target];
        if (target->occupied && target->state != GP_DEAD && hostile(a->faction, target->faction)) {
            memcpy(pos, target->pos, 3 * sizeof(float));
            pos[2] += target->height * 0.6f;
            return 1;
        }
    }
    return 0;
}

static void sense(gameplay_t *g, gameplay_actor_t *a, const gameplay_world_t *world) {
    if (a->weapon == GP_NO_WEAPON || a->faction == GP_NEUTRAL) return;   /* an unarmed actor never fights */
    float best = 18.0f * 18.0f;
    int target = -2;
    if (!g->player.dead && hostile(a->faction, GP_HUMAN)) {
        float d2 = distance2(a->pos, g->player_pos);
        if (d2 < best) { best = d2; target = -1; }
    }
    for (int i = 0; i < GP_MAX_ACTORS; i++) {
        const gameplay_actor_t *b = &g->actors[i];
        if (!b->occupied || b->state == GP_DEAD || !hostile(a->faction, b->faction)) continue;
        float d2 = distance2(a->pos, b->pos);
        if (d2 < best) { best = d2; target = i; }
    }
    if (target == -2) { if (a->last_seen <= 0.0f) a->target = -2; return; }
    int16_t previous = a->target;
    a->target = (int16_t)target;
    float to[3], from[3] = { a->pos[0], a->pos[1], a->pos[2] + a->height * 0.7f };
    if (target_position(g, a, to) && trace(world, from, to, 0.0f) >= 0.999f) {
        a->last_seen = 2.0f;
        memcpy(a->last_target, to, sizeof(to));
        a->yaw = shz_atan2f(to[1] - a->pos[1], to[0] - a->pos[0]);
    } else a->target = previous;
}

static void move_actor(gameplay_t *g, gameplay_actor_t *a, const gameplay_world_t *world) {
    const float *goal = NULL;
    if (a->last_seen > 0.0f && a->target != -2) {
        float d2 = distance2(a->pos, a->last_target);
        if (d2 > 4.0f * 4.0f) goal = a->last_target;
    } else if (a->waypoint < a->waypoint_count) {
        goal = a->waypoints[a->waypoint];
        float dx = goal[0] - a->pos[0], dy = goal[1] - a->pos[1];
        if (dx * dx + dy * dy < 0.12f * 0.12f) {
            a->waypoint++;
            remember(g, a);
            goal = a->waypoint < a->waypoint_count ? a->waypoints[a->waypoint] : NULL;
        }
    }
    if (!goal) { if (a->state != GP_ATTACK) a->state = GP_IDLE; return; }
    float dx = goal[0] - a->pos[0], dy = goal[1] - a->pos[1];
    float d2 = dx * dx + dy * dy;
    if (d2 < 0.0025f) return;
    float speed = a->kind == GP_HUNTER ? 0.55f : a->kind == GP_GRUNT ? 0.75f : 1.0f;
    float step = speed * (GP_STEP * GP_MOVE_GROUPS);
    float inv = shz_inv_sqrtf(d2);
    if (step * step > d2) step = d2 * inv;
    float delta[3] = { dx * inv * step, dy * inv * step, 0.0f };
    a->yaw = shz_atan2f(dy, dx); a->state = GP_MOVE;
    if (world && world->move) {
        if (world->move(world->user, a->pos, delta)) {
            /* Collision-safe sidestep; authored waypoints handle larger detours. */
            float side = a->sidestep ? -1.0f : 1.0f;
            float sideways[3] = { -delta[1] * side, delta[0] * side, 0.0f };
            if (world->move(world->user, a->pos, sideways)) a->sidestep ^= 1;
        }
    } else for (int k = 0; k < 3; k++) a->pos[k] += delta[k];
    remember(g, a);
}

static void attack(gameplay_t *g, gameplay_actor_t *a, const gameplay_world_t *world) {
    if (a->cooldown > 0.0f || a->last_seen <= 0.0f || a->weapon == GP_NO_WEAPON) return;
    float to[3];
    if (!target_position(g, a, to)) { a->target = -2; return; }
    float from[3] = { a->pos[0], a->pos[1], a->pos[2] + a->height * 0.7f };
    float d2 = distance2(from, to);
    if (d2 > 14.0f * 14.0f) return;
    /* Recheck at fire time: stale sensing never shoots through a closing door. */
    a->cooldown = 0.20f;
    if (trace(world, from, to, 0.0f) < 0.999f) return;
    a->cooldown = a->kind == GP_HUNTER ? 2.0f : a->kind == GP_MARINE ? 0.35f : 0.75f;
    a->cooldown += (float)(random_next(g) & 127u) * (0.4f / 128.0f);
    a->flash = 0.12f; a->state = GP_ATTACK;
    emit(g, world, GP_EVENT_ACTOR_SHOT, a->id, from, to);
    unsigned accuracy = 40 + 12 * g->difficulty;
    if (a->faction == GP_HUMAN) accuracy = 60;
    if (d2 < 2.0f * 2.0f) accuracy += 20;
    if (random_next(g) % 100u >= accuracy) return;
    float damage = a->kind == GP_HUNTER ? 45.0f : a->kind == GP_ELITE ? 12.0f : 8.0f;
    /* Characters also occlude fire: never damage a target through its ally. */
    float inv = d2 > 0.000001f ? shz_inv_sqrtf(d2) : 0.0f;
    float dir[3] = { (to[0] - from[0]) * inv, (to[1] - from[1]) * inv, (to[2] - from[2]) * inv };
    float nearest = d2 * inv + 0.3f;
    int hit = -2;
    if (!g->player.dead) {
        float d = body_hit(from, dir, g->player_pos, player_eye_height(g) + GP_PLAYER_RADIUS, GP_PLAYER_RADIUS, nearest);
        if (d < nearest) { nearest = d; hit = -1; }
    }
    for (int i = 0; i < GP_MAX_ACTORS; i++) {
        gameplay_actor_t *other = &g->actors[i];
        if (other == a || !other->occupied || other->state == GP_DEAD) continue;
        float d = body_hit(from, dir, other->pos, other->height, other->radius, nearest);
        if (d < nearest) { nearest = d; hit = i; }
    }
    if (hit == -1 && (hostile(a->faction, GP_HUMAN) || g->friendly_fire)) {
        damage *= 0.65f + 0.25f * g->difficulty;
        damage_player_from(g, damage, a->pos, a->variant_tag, 1.0f, world);
    } else if (hit >= 0 && (hostile(a->faction, g->actors[hit].faction) || g->friendly_fire))
        gameplay_damage_actor(g, hit, damage, world);
}

static void explosion(gameplay_t *g, gameplay_grenade_t *grenade, const gameplay_world_t *world) {
    const float radius = 2.5f, radius2 = 6.25f;
    emit(g, world, GP_EVENT_EXPLOSION, GP_INVALID_ID, grenade->pos, grenade->pos);
    for (int i = 0; i < GP_MAX_ACTORS; i++) {
        gameplay_actor_t *a = &g->actors[i];
        if (!a->occupied || a->state == GP_DEAD ||
            (!g->friendly_fire && !hostile(grenade->faction, a->faction))) continue;
        float to[3] = { a->pos[0], a->pos[1], a->pos[2] + a->height * 0.5f };
        float d2 = distance2(to, grenade->pos);
        if (d2 >= radius2 || trace(world, grenade->pos, to, 0.0f) < 0.999f) continue;
        float damage = 180.0f * (1.0f - shz_sqrtf(d2) * (1.0f / radius));
        gameplay_damage_actor(g, i, damage, world);
    }
    /* Own grenades can hurt the player even when friendly fire is disabled. */
    float to[3] = { g->player_pos[0], g->player_pos[1], g->player_pos[2] + player_eye_height(g) };
    float d2 = distance2(to, grenade->pos);
    if (d2 < radius2 && trace(world, grenade->pos, to, 0.0f) >= 0.999f) {
        float falloff = 1.0f - shz_sqrtf(d2) * (1.0f / radius);
        damage_player_from(g, 180.0f * falloff, grenade->pos, GP_DAMAGE_SOURCE_FRAG_GRENADE, falloff, world);
    }
    grenade->active = 0;
}

static void update_grenades(gameplay_t *g, const gameplay_world_t *world) {
    unsigned exploded = 0;
    for (int i = 0; i < GP_MAX_GRENADES; i++) {
        gameplay_grenade_t *p = &g->grenades[i];
        if (!p->active) continue;
        p->fuse -= GP_STEP;
        if (p->fuse <= 0.0f) {
            if (!exploded++) explosion(g, p, world);
            continue; /* At most one radial damage scan per simulation tick. */
        }
        p->velocity[2] -= 3.2f * GP_STEP;
        float end[3];
        for (int k = 0; k < 3; k++) end[k] = p->pos[k] + p->velocity[k] * GP_STEP;
        float fraction = trace(world, p->pos, end, 0.04f);
        for (int k = 0; k < 3; k++) p->pos[k] += (end[k] - p->pos[k]) * fraction;
        if (fraction < 1.0f) {
            /* Settle on first collision. No expensive multi-plane bounce solve. */
            memset(p->velocity, 0, sizeof(p->velocity));
        }
    }
}

void gameplay_update(gameplay_t *g, float dt, const float feet[3], const gameplay_world_t *world) {
    if (!valid_pos(feet) || !finite_float(dt) || dt <= 0.0f) return;
    memcpy(g->player_pos, feet, sizeof(g->player_pos));
    if (dt > GP_STEP * GP_MAX_STEPS) { g->dropped_ticks++; dt = GP_STEP * GP_MAX_STEPS; }
    g->accumulator += dt;
    unsigned steps = 0;
    while (g->accumulator + 0.000001f >= GP_STEP && steps++ < GP_MAX_STEPS) {
        g->accumulator -= GP_STEP;
        if (g->accumulator < 0.0f) g->accumulator = 0.0f;
        g->tick++;
        gameplay_player_t *p = &g->player;
        if (p->damage_flash > 0.0f) p->damage_flash -= GP_STEP;
        if (p->hurt_delay > 0.0f) p->hurt_delay -= GP_STEP;
        else if (!p->dead && p->shield < 100.0f) {
            p->shield += 25.0f * GP_STEP;
            if (p->shield > 100.0f) p->shield = 100.0f;
        }
        for (int i = 0; i < GP_MAX_ACTORS; i++) {
            gameplay_actor_t *a = &g->actors[i];
            if (!a->occupied) continue;
            if (a->state == GP_DEAD) { a->death_age += GP_STEP; continue; }
            a->cooldown -= GP_STEP;
            if (a->flash > 0.0f) a->flash -= GP_STEP;
            if (a->hurt > 0.0f) a->hurt -= GP_STEP;
            if (a->last_seen > 0.0f) a->last_seen -= GP_STEP;
        }
        for (int n = 0; n < GP_SENSE_BUDGET; n++) {
            gameplay_actor_t *a = &g->actors[g->sense_cursor];
            g->sense_cursor = (g->sense_cursor + 1) % GP_MAX_ACTORS;
            if (a->occupied && a->state != GP_DEAD) sense(g, a, world);
        }
        for (int i = 0; i < GP_MAX_ACTORS; i++) {
            gameplay_actor_t *a = &g->actors[i];
            if (!a->occupied || a->state == GP_DEAD) continue;
            if ((unsigned)i % GP_MOVE_GROUPS == g->tick % GP_MOVE_GROUPS) move_actor(g, a, world);
            attack(g, a, world);
        }
        update_grenades(g, world);
    }
}

int gameplay_spawn_pickup(gameplay_t *g, uint32_t id, uint32_t model_tag,
                          unsigned kind, unsigned amount, const float pos[3]) {
    if (id == GP_INVALID_ID || kind >= GP_PICKUP_KINDS || !amount || !valid_pos(pos)) return GP_SPAWN_INVALID;
    int slot = -1, record = -1;
    for (int i = 0; i < GP_MAX_PICKUPS; i++) {
        if (g->pickups[i].occupied && g->pickups[i].id == id) return i;
        if (!g->pickups[i].occupied && slot < 0) slot = i;
    }
    for (int i = 0; i < g->pickup_save_count; i++)
        if (g->pickup_save[i].id == id) { record = i; break; }
    if (record >= 0 && !g->pickup_save[record].remaining) return GP_SPAWN_DEAD;
    if (record < 0 && g->pickup_save_count == GP_MAX_PERSISTENT) return GP_SPAWN_FULL;
    if (record < 0) {
        record = g->pickup_save_count++;
        g->pickup_save[record].id = id;
        g->pickup_save[record].remaining = amount > 65535 ? 65535 : (uint16_t)amount;
        g->pickup_save[record].model_tag = model_tag;
        g->pickup_save[record].kind = (uint8_t)kind;
        memcpy(g->pickup_save[record].pos, pos, sizeof(g->pickup_save[record].pos));
    }
    if (slot < 0) return GP_SPAWN_FULL; /* Keep drop history until a resident slot is available. */
    gameplay_pickup_t *p = &g->pickups[slot];
    p->id = id; p->model_tag = model_tag; p->occupied = 1; p->kind = (uint8_t)kind;
    p->amount = g->pickup_save[record].remaining;
    memcpy(p->pos, pos, sizeof(p->pos));
    return slot;
}

void gameplay_update_pickup_residency(gameplay_t *g, const float pos[3], float range) {
    if (!valid_pos(pos) || !finite_float(range) || range <= 0.0f) return;
    float radius2 = range * range;
    unsigned drops = 0;
    for (int i = 0; i < GP_MAX_PICKUPS; i++) {
        if (!g->pickups[i].occupied) continue;
        if (distance2(g->pickups[i].pos, pos) > radius2 ||
            (!g->pickups[i].model_tag && drops == GP_MAX_DROP_RESIDENT))
            g->pickups[i].occupied = 0;
        else if (!g->pickups[i].model_tag) drops++;
    }
    /* Source placements are restored by their owning BSP. Only procedural drops
     * lack a placement list, so those need their own small persisted position. */
    for (unsigned i = 0; i < g->pickup_save_count && drops < GP_MAX_DROP_RESIDENT; i++) {
        const gameplay_pickup_save_t *p = &g->pickup_save[i];
        if (p->model_tag || !p->remaining || distance2(p->pos, pos) > radius2) continue;
        int present = 0;
        for (int k = 0; k < GP_MAX_PICKUPS; k++) present |= g->pickups[k].occupied && g->pickups[k].id == p->id;
        if (!present && gameplay_spawn_pickup(g, p->id, p->model_tag, p->kind, p->remaining, p->pos) >= 0) drops++;
    }
}

int gameplay_collect(gameplay_t *g, const float pos[3], unsigned ammo_room,
                      gameplay_collected_t *out, const gameplay_world_t *world) {
    gameplay_inventory_room_t room;
    for (int k = 0; k < GP_WEAPON_KINDS; k++) room.ammo[k] = room.weapon[k] = ammo_room;
    return gameplay_collect_inventory(g, pos, &room, out, world);
}

int gameplay_collect_inventory(gameplay_t *g, const float pos[3], const gameplay_inventory_room_t *room,
                                gameplay_collected_t *out, const gameplay_world_t *world) {
    if (!valid_pos(pos) || !out || !room || g->player.dead) return 0;
    for (int i = 0; i < GP_MAX_PICKUPS; i++) {
        gameplay_pickup_t *p = &g->pickups[i];
        if (!p->occupied || distance2(pos, p->pos) > 0.55f * 0.55f) continue;
        float from[3] = { pos[0], pos[1], pos[2] + player_eye_height(g) };
        float to[3] = { p->pos[0], p->pos[1], p->pos[2] + 0.12f };
        if (trace(world, from, to, 0.0f) < 0.999f) continue;
        unsigned take = p->amount;
        if (p->kind >= GP_PICKUP_AMMO) {   /* weapons.c:1084: the magazine object's rounds, up to the room left */
            unsigned room_left = room->ammo[p->kind - GP_PICKUP_AMMO];
            if (take > room_left) take = room_left;
        } else if (p->kind >= GP_PICKUP_WEAPON) {
            unsigned room_left = room->weapon[p->kind - GP_PICKUP_WEAPON];
            if (take > room_left) take = room_left;
        } else if (p->kind >= GP_PICKUP_GRENADE) {   /* players.c:4229: one at a time below the matg maximum count */
            uint8_t *count = p->kind == GP_PICKUP_GRENADE ? &g->player.grenades : &g->player.plasma_grenades;
            unsigned room_left = *count < GP_GRENADE_MAX ? GP_GRENADE_MAX - *count : 0;
            if (take > room_left) take = room_left;
            *count += (uint8_t)take;
        } else if (p->kind == GP_PICKUP_HEALTH) {
            if (g->player.health >= 100.0f) continue;
            g->player.health += take;
            if (g->player.health > 100.0f) g->player.health = 100.0f;
        } else {
            if (g->player.shield >= 100.0f) continue;
            g->player.shield += take;
            if (g->player.shield > 100.0f) g->player.shield = 100.0f;
        }
        if (!take) continue;
        p->amount -= (uint16_t)take;
        p->occupied = p->amount != 0;
        for (int k = 0; k < g->pickup_save_count; k++)
            if (g->pickup_save[k].id == p->id) { g->pickup_save[k].remaining = p->amount; break; }
        out->kind = p->kind; out->amount = take; out->id = p->id;
        emit(g, world, GP_EVENT_PICKUP, p->id, p->pos, p->pos);
        return 1;
    }
    return 0;
}

int gameplay_throw_grenade(gameplay_t *g, const float eye[3], const float direction[3]) {
    if (g->player.dead || !g->player.grenades || !valid_pos(eye) || !valid_pos(direction)) return 0;
    float d2 = length2(direction);
    if (d2 < 1.0e-8f || !finite_float(d2)) return 0;
    int slot = -1;
    for (int i = 0; i < GP_MAX_GRENADES; i++) if (!g->grenades[i].active) { slot = i; break; }
    if (slot < 0) return 0;
    gameplay_grenade_t *p = &g->grenades[slot];
    float inv = shz_inv_sqrtf(d2);
    memcpy(p->pos, eye, sizeof(p->pos));
    for (int k = 0; k < 3; k++) p->velocity[k] = direction[k] * inv * 4.0f;
    p->velocity[2] += 1.0f;
    p->fuse = 2.0f; p->active = 1; p->faction = GP_HUMAN;
    g->player.grenades--;
    return 1;
}
