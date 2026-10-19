#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "ai.h"
#include "perf_counters.h"

#define TICKS 30
#define MAX_PATH 8
#define ARRIVE_RADIUS 0.12f          /* the smallest destination tolerance: a set radius atom widens it */
#define PATH_ARRIVE 0.35f            /* a path waypoint is passed this close */
#define STUCK_TICKS 600              /* a go to that has not arrived in 20 s ends where it is told to (a unit the world blocks must not hang a script) */
#define FIRING_ARRIVE 0.3f
#define STALL_TICKS 120              /* a unit that has not come closer to its firing position in 4 s gives it up */
#define SETTLE_TICKS 10              /* action_obey.c:2574: a go to that must stop waits 10 ticks of stillness */
#define MAGIC_REFRESH_TICKS 30
#define MAGIC_LIFETIME_TICKS (60 * TICKS)

/* The rows are read in place from the file bytes, so their layout must be the file's. */
typedef char ai_atom_size_check[sizeof(ai_atom_t) == 16 ? 1 : -1];
typedef char ai_squad_size_check[sizeof(ai_squad_t) == 44 ? 1 : -1];
typedef char ai_encounter_size_check[sizeof(ai_encounter_t) == 32 ? 1 : -1];
typedef char ai_position_size_check[sizeof(ai_position_t) == 16 ? 1 : -1];

/* ---- data ---- */
int ai_load(ai_data_t *d, const char *path) {
    memset(d, 0, sizeof(*d));
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = n >= 48 ? malloc((size_t)n) : NULL;
    int ok = buf && fread(buf, 1, (size_t)n, f) == (size_t)n;
    fclose(f);
    uint32_t h[12];
    if (ok) memcpy(h, buf, sizeof(h));
    ok = ok && !memcmp(buf, "DCAI", 4) && h[1] == 1;
    size_t at = sizeof(h);
    static const size_t sizes[10] = { 16, 16, 12, 32, 44, 8, 16, 2, 8, 8 };
    const uint8_t *tables[10] = { 0 };
    for (int k = 0; ok && k < 10; k++) {
        size_t bytes = (size_t)h[2 + k] * sizes[k];
        if (h[2 + k] > 1000000u || at + bytes > (size_t)n) ok = 0;
        else { tables[k] = buf + at; at += bytes; }
    }
    if (!ok || at != (size_t)n) { free(buf); return -1; }
    d->storage = buf;
    d->list_count = h[2]; d->atom_count = h[3]; d->point_count = h[4]; d->encounter_count = h[5]; d->squad_count = h[6];
    d->platoon_count = h[7]; d->position_count = h[8]; d->spawn_list_count = h[9];
    d->conversation_count = h[10]; d->participant_count = h[11];
    d->lists = (const ai_list_t *)tables[0]; d->atoms = (const ai_atom_t *)tables[1]; d->points = (const ai_point_t *)tables[2];
    d->encounters = (const ai_encounter_t *)tables[3]; d->squads = (const ai_squad_t *)tables[4];
    d->platoons = (const ai_platoon_t *)tables[5]; d->positions = (const ai_position_t *)tables[6]; d->spawn_lists = (const int16_t *)tables[7];
    d->conversations = (const ai_conversation_t *)tables[8]; d->participants = (const ai_participant_t *)tables[9];
    return 0;
}

void ai_free(ai_data_t *d) { free(d->storage); memset(d, 0, sizeof(*d)); }

/* ---- helpers ---- */
static float dist2d(const float a[3], const float b[3]) {
    float dx = a[0] - b[0], dy = a[1] - b[1];
    return shz_sqrtf(dx * dx + dy * dy);
}

static const ai_squad_t *squad_of(const ai_data_t *d, const ai_unit_t *u) {
    if (u->encounter >= d->encounter_count) return NULL;
    const ai_encounter_t *e = &d->encounters[u->encounter];
    return u->squad < e->squad_count ? &d->squads[e->first_squad + u->squad] : NULL;
}

int ai_member(const ai_state_t *s, uint32_t index, uint32_t ref) {
    if (index >= CAMPAIGN_MAX_SPAWNS || ref == CAMPAIGN_NONE) return 0;
    const ai_unit_t *u = &s->unit[index];
    uint32_t kind = ref >> 30, child = (ref >> 16) & 255u;
    if (u->encounter != (ref & 0xffffu)) return 0;
    if (kind == 0) return 1;
    if (kind == 1) return u->platoon == child;
    return kind == 2 && u->squad == child;
}

int ai_unit_held(const ai_state_t *s, uint32_t index) { return index < CAMPAIGN_MAX_SPAWNS && (s->unit[index].flags & AI_U_HELD) != 0; }

static gameplay_actor_t *actor_of(gameplay_t *g, uint32_t index) {
    for (int k = 0; k < GP_MAX_ACTORS; k++)
        if (g->actors[k].occupied && g->actors[k].id == index) return &g->actors[k];
    return NULL;
}

static void clear_list(ai_cl_t *cl) {
    memset(cl, 0, sizeof(*cl));
    cl->list = AI_NO_LIST;
    cl->cur = 255;
}

static void start_list(ai_cl_t *cl, int list) {
    clear_list(cl);
    cl->list = (int16_t)list;
}

/* ---- reset ---- */
void ai_reset(ai_state_t *s, const campaign_t *c, const ai_data_t *d) {
    memset(s, 0, sizeof(*s));
    for (uint32_t i = 0; i < CAMPAIGN_MAX_SPAWNS; i++) {
        ai_unit_t *u = &s->unit[i];
        clear_list(&u->cl);
        u->position = -1; u->avoid = -1; u->last_distance = 1.0e9f;
        if (i < c->spawn_count) {
            const campaign_spawn_t *sp = &c->spawns[i];
            u->encounter = (uint16_t)sp->encounter; u->squad = (uint8_t)sp->squad; u->platoon = (uint8_t)sp->platoon;
            const ai_squad_t *q = squad_of(d, u);
            if (q) u->state = q->initial;
        }
    }
    for (uint32_t e = 0; e < d->encounter_count && e < CAMPAIGN_MAX_ENCOUNTERS; e++) {
        const ai_encounter_t *enc = &d->encounters[e];
        for (uint32_t p = 0; p < enc->platoon_count && p < 8; p++)
            if (d->platoons[enc->first_platoon + p].flags & AI_PLATOON_INITIALLY_DEFENDING) s->encounter[e].defending |= (uint8_t)(1u << p);
    }
}

/* ---- the command list executor (action_obey.c) ---- */
static const ai_atom_t *atom_at(const ai_data_t *d, const ai_cl_t *cl, unsigned index) {
    if (cl->list < 0 || (uint32_t)cl->list >= d->list_count) return NULL;
    const ai_list_t *l = &d->lists[cl->list];
    return index < l->atom_count ? &d->atoms[l->first_atom + index] : NULL;
}

static const float *point_at(const ai_data_t *d, const ai_cl_t *cl, int index) {
    const ai_list_t *l = &d->lists[cl->list];
    return index >= 0 && (uint32_t)index < l->point_count ? d->points[l->first_point + (uint32_t)index].pos : NULL;
}

static int actor_engaged(const gameplay_actor_t *a) { return a->target != -2 && a->last_seen > 0.0f; }

/* action_obey_command_begin :1674. Returns whether the command is valid (OpenCE: a command that cannot start is skipped and its end
 * handler does not run). */
static int cl_begin(const ai_data_t *d, gameplay_t *g, const ai_world_t *w, ai_unit_t *u, gameplay_actor_t *a, int slot) {
    ai_cl_t *cl = &u->cl;
    const ai_atom_t *at = atom_at(d, cl, cl->cur);
    if (!at) return 0;
    const float *p1 = point_at(d, cl, at->point1), *p2 = point_at(d, cl, at->point2);
    switch (at->type) {
    case AI_ATOM_PAUSE:
        cl->pause = (int16_t)(at->p1 * TICKS);
        return 1;
    case AI_ATOM_GO_TO:
    case AI_ATOM_GO_TO_AND_FACE:
        if (!p1) return 0;
        cl->pause = 0;
        cl->stuck = 0;
        memcpy(cl->dest, p1, sizeof(cl->dest));
        cl->flags |= AI_CL_DEST;
        cl->flags &= (uint8_t)~(AI_CL_FACE | AI_CL_ARRIVED);
        if (at->type == AI_ATOM_GO_TO_AND_FACE && p2) { memcpy(cl->face, p2, sizeof(cl->face)); cl->flags |= AI_CL_FACE; }
        return 1;
    case AI_ATOM_LOOK:
    case AI_ATOM_LOOK_RANDOM:
    case AI_ATOM_LOOK_PLAYER:
    case AI_ATOM_LOOK_OBJECT: {
        float duration = at->p1;
        int target = 0;
        if (at->type == AI_ATOM_LOOK) target = p1 != NULL;
        else if (at->type == AI_ATOM_LOOK_RANDOM) {
            target = p1 && p2;
            if (at->p1 == 0.0f && at->p2 == 0.0f) duration = 2.0f;   /* the actor definition's idle look time (not read here) */
            else duration = at->p1 + (at->p2 - at->p1) * (float)(slot & 7) * (1.0f / 8.0f);
        } else if (at->type == AI_ATOM_LOOK_PLAYER) target = !g->player.dead;
        if (duration > 0.0f && target) { cl->pause = (int16_t)(duration * TICKS); return 1; }
        return 0;
    }
    case AI_ATOM_MOVE_IMMEDIATE:
        cl->pause = (int16_t)(at->p1 * TICKS);
        return 1;
    case AI_ATOM_SHOOT:
        if (!p1) return 0;
        cl->pause = 60;   /* max(first burst delay, 60 ticks) :2669; the port shoots by its own rules */
        return 1;
    case AI_ATOM_GRENADE:
        if (!p1 || a->grenades == 0) return 0;
        cl->pause = 2 * TICKS;
        return 1;
    case AI_ATOM_ANIMATION_MODE:
    case AI_ATOM_CROUCH:
    case AI_ATOM_TARGETING:
    case AI_ATOM_INITIATIVE:
    case AI_ATOM_WAIT:
        return 1;
    case AI_ATOM_SET_RADIUS:
        if (!(at->p1 > 0.0f)) return 0;
        cl->radius = at->p1;
        return 1;
    case AI_ATOM_LOOP:
        return at->command >= 0 && atom_at(d, cl, (unsigned)at->command) && at->command != (int16_t)cl->cur;
    case AI_ATOM_DIE:
        a->flags &= (uint8_t)~GP_ACTOR_INVULNERABLE;
        /* action_obey die: unit_kill, the real death (units.c unit_kill -> unit_died: corpse, death clip, weapon drop). The combat world carries
         * GP_EVENT_ACTOR_DEAD to the level, which starts them (scripted context: no direction, BACK, no facing snap). */
        gameplay_damage_actor(g, slot, 1.0e6f, w ? w->combat : NULL);
        return 1;
    case AI_ATOM_TELEPORT:
        if (!p1) return 0;
        memcpy(a->pos, p1, sizeof(a->pos));
        return 1;
    default:
        return 0;   /* animate, action, vocalize, vehicle, jumps, scripts and recordings: skipped (no animations or vocalisation here) */
    }
}

/* action_obey_command_perform :2502: has the current command finished? */
static int cl_perform(const ai_data_t *d, ai_unit_t *u, gameplay_actor_t *a) {
    ai_cl_t *cl = &u->cl;
    const ai_atom_t *at = atom_at(d, cl, cl->cur);
    if (!at) return 1;
    switch (at->type) {
    case AI_ATOM_PAUSE: case AI_ATOM_LOOK: case AI_ATOM_MOVE_IMMEDIATE: case AI_ATOM_LOOK_RANDOM: case AI_ATOM_LOOK_PLAYER:
    case AI_ATOM_LOOK_OBJECT: case AI_ATOM_SHOOT: case AI_ATOM_GRENADE:
        return cl->pause <= 0;
    case AI_ATOM_GO_TO:
    case AI_ATOM_GO_TO_AND_FACE: {
        float tolerance = cl->radius > ARRIVE_RADIUS ? cl->radius : ARRIVE_RADIUS;
        int stop = at->type == AI_ATOM_GO_TO_AND_FACE || at->modifier == AI_GO_TO_STOP_AT_POINT;
        if (!(cl->flags & AI_CL_ARRIVED)) {
            int arrived = dist2d(a->pos, cl->dest) <= tolerance;
            if (++cl->stuck > STUCK_TICKS && !arrived) {   /* the world blocked it: it ends where it was told to */
                memcpy(a->pos, cl->dest, sizeof(a->pos));
                arrived = 1;
            }
            if (!arrived) return 0;
            cl->flags |= AI_CL_ARRIVED;
            a->goal_valid = 0;
            cl->pause = stop ? SETTLE_TICKS : 0;   /* :2569 stop at the point: ten ticks of stillness */
        }
        if (cl->flags & AI_CL_FACE)   /* the unit turns to the facing point in one tick here (OpenCE: until the facing dot is 0.984) */
            a->yaw = shz_atan2f(cl->face[1] - a->pos[1], cl->face[0] - a->pos[0]);
        return !stop || cl->pause <= 0;
    }
    case AI_ATOM_WAIT:
        if (at->modifier == AI_WAIT_TOLD_TO_ADVANCE) {
            if (cl->flags & AI_CL_TOLD) { cl->flags &= (uint8_t)~(AI_CL_TOLD | AI_CL_WAITING); return 1; }
            cl->flags |= AI_CL_WAITING;
            return 0;
        }
        return actor_engaged(a);   /* alerted / visible enemy: the unit has a target */
    default:
        return 1;
    }
}

/* action_obey_command_end :1325 */
static void cl_end(const ai_data_t *d, ai_unit_t *u, gameplay_actor_t *a, unsigned *next) {
    ai_cl_t *cl = &u->cl;
    const ai_atom_t *at = atom_at(d, cl, cl->cur);
    if (!at) return;
    switch (at->type) {
    case AI_ATOM_GO_TO:
    case AI_ATOM_GO_TO_AND_FACE:
        cl->flags &= (uint8_t)~(AI_CL_DEST | AI_CL_FACE | AI_CL_ARRIVED);
        a->goal_valid = 0;
        break;
    case AI_ATOM_LOOP: {
        int loop = 1;
        if (at->modifier == AI_LOOP_UNTIL_TOLD_TO_ADVANCE) {
            loop = !(cl->flags & AI_CL_TOLD);
            cl->flags &= (uint8_t)~AI_CL_TOLD;
            if (loop) cl->flags |= AI_CL_WAITING; else cl->flags &= (uint8_t)~AI_CL_WAITING;
        }
        if (loop && at->command != (int16_t)cl->cur && cl->loops < AI_MAX_LOOPS) {   /* beyond the limit OpenCE reports and goes on */
            *next = (unsigned)at->command;
            cl->loops++;
        }
        break;
    }
    default:
        break;
    }
}

static void cl_tick(const ai_data_t *d, ai_state_t *s, gameplay_t *g, const ai_world_t *w, ai_unit_t *u, gameplay_actor_t *a, int slot) {
    ai_cl_t *cl = &u->cl;
    if (cl->flags & AI_CL_FINISHED) return;
    if (cl->pause > 0) cl->pause--;   /* action_obey_individual_update :2889 */
    cl->last_tick = s->tick;
    int valid = cl->cur != 255 && atom_at(d, cl, cl->cur) != NULL;
    cl->loops = 0;
    for (int guard = 0; guard < 256; guard++) {
        if (valid && !cl_perform(d, u, a)) break;
        unsigned next = cl->cur == 255 ? 0u : (unsigned)cl->cur + 1u;
        if (valid) cl_end(d, u, a, &next);
        if (next >= d->lists[cl->list].atom_count) {
            cl->flags |= AI_CL_FINISHED;
            cl->flags &= (uint8_t)~(AI_CL_DEST | AI_CL_FACE | AI_CL_WAITING | AI_CL_ARRIVED);
            a->goal_valid = 0;
            break;
        }
        cl->cur = (uint8_t)next;
        valid = cl_begin(d, g, w, u, a, slot);
    }
}

/* ---- steering along the BSP's portals ---- */
typedef struct { uint32_t key; uint8_t count, index; float pts[MAX_PATH][3]; } nav_cache_t;
static nav_cache_t nav_cache[GP_MAX_ACTORS];

static uint32_t dest_key(uint32_t id, const float dest[3]) {
    uint32_t h = 2166136261u ^ id;
    const uint8_t *b = (const uint8_t *)dest;
    for (int i = 0; i < 12; i++) h = (h ^ b[i]) * 16777619u;
    return h | 1u;
}

static void steer(const ai_world_t *w, gameplay_actor_t *a, int slot, const float dest[3]) {
    nav_cache_t *nc = &nav_cache[slot];
    uint32_t key = dest_key(a->id, dest);
    if (nc->key != key) {
        nc->key = key; nc->index = 0; nc->count = 0;
        if (w && w->nav) {
            int n = ai_nav_path(w->nav, a->pos, dest, nc->pts, MAX_PATH);
            nc->count = n > 0 ? (uint8_t)n : 0;
        }
    }
    while (nc->index < nc->count) {
        const float *p = nc->pts[nc->index];
        if (dist2d(a->pos, p) < PATH_ARRIVE) { nc->index++; continue; }
        if ((unsigned)nc->index + 1u < nc->count && w && w->trace) {   /* the next point in plain sight: do not walk the corner */
            float from[3] = { a->pos[0], a->pos[1], a->pos[2] + 0.35f };
            float to[3] = { nc->pts[nc->index + 1][0], nc->pts[nc->index + 1][1], a->pos[2] + 0.35f };
            PERF_ADD(trace_steer);
            if (w->trace(w->user, from, to) >= 0.999f) { nc->index++; continue; }
        }
        break;
    }
    const float *target = nc->index < nc->count ? nc->pts[nc->index] : dest;
    memcpy(a->goal, target, sizeof(a->goal));
    a->goal_valid = 1;
}

/* ---- squads: firing positions (actor_firing_position.c), platoon rules and migration (encounters.c) ---- */
static uint32_t squad_mask(const ai_squad_t *q, int defending, int engaged, int state) {
    if (engaged) return q->mask[defending ? AI_MASK_DEFENDING : AI_MASK_ATTACKING];
    if (state == AI_STATE_SEARCHING) return q->mask[defending ? AI_MASK_DEFENDING_SEARCH : AI_MASK_ATTACKING_SEARCH];
    if (state == AI_STATE_GUARDING) return q->mask[defending ? AI_MASK_DEFENDING_GUARD : AI_MASK_ATTACKING_GUARD];
    return 0;
}

static int position_claimed(const ai_state_t *s, const gameplay_t *g, const gameplay_actor_t *self, int position) {
    const ai_unit_t *su = &s->unit[self->id];
    for (int k = 0; k < GP_MAX_ACTORS; k++) {
        const gameplay_actor_t *o = &g->actors[k];
        if (o == self || !o->occupied || o->state == GP_DEAD || o->id >= CAMPAIGN_MAX_SPAWNS) continue;
        const ai_unit_t *ou = &s->unit[o->id];
        if (ou->encounter == su->encounter && ou->position == position) return 1;
    }
    return 0;
}

/* The firing position of this unit: a position of its encounter whose group is in the squad's mask, the nearest one that nobody holds,
 * and while it fights one with a clear line to its target. */
static int pick_position(const ai_state_t *s, const ai_data_t *d, const gameplay_t *g, const ai_world_t *w, const gameplay_actor_t *a,
                         uint32_t mask, int engaged) {
    const ai_unit_t *u = &s->unit[a->id];
    const ai_encounter_t *e = &d->encounters[u->encounter];
    int best = -1;
    float best_cost = 1e30f;
    for (uint32_t i = 0; i < e->position_count; i++) {
        const ai_position_t *p = &d->positions[e->first_position + i];
        if (p->group >= 32 || !((mask >> p->group) & 1u) || (int)i == u->avoid || position_claimed(s, g, a, (int)i)) continue;
        float cost = dist2d(a->pos, p->pos);
        if (engaged && w && w->trace && a->target != -2) {
            float to[3];
            if (a->target == -1) memcpy(to, g->player_pos, sizeof(to)); else memcpy(to, g->actors[a->target].pos, sizeof(to));
            float from[3] = { p->pos[0], p->pos[1], p->pos[2] + 0.5f };
            to[2] += 0.5f;
            PERF_ADD(trace_pick);
            if (w->trace(w->user, from, to) < 0.999f) cost += 1000.0f;
        }
        if (cost < best_cost) { best_cost = cost; best = (int)i; }
    }
    return best;
}

static void squad_tick(ai_state_t *s, const ai_data_t *d, gameplay_t *g, const ai_world_t *w, gameplay_actor_t *a, int slot) {
    ai_unit_t *u = &s->unit[a->id];
    const ai_squad_t *q = squad_of(d, u);
    if (!q) { a->goal_valid = 0; return; }
    int engaged = actor_engaged(a);
    int defending = u->platoon < 8 && ((s->encounter[u->encounter].defending >> u->platoon) & 1u);
    uint32_t mask = squad_mask(q, defending, engaged, u->state);
    if (!mask) { u->position = -1; a->goal_valid = 0; return; }
    const ai_encounter_t *e = &d->encounters[u->encounter];
    if (u->reselect) u->reselect--;
    int valid = u->position >= 0 && (uint32_t)u->position < e->position_count &&
                ((mask >> d->positions[e->first_position + (uint32_t)u->position].group) & 1u);
    if (!valid || !u->reselect) {
        int pick = pick_position(s, d, g, w, a, mask, engaged);
        if (pick != u->position) { u->stall = 0; u->last_distance = 1.0e9f; }
        u->position = (int16_t)pick;
        u->reselect = engaged ? 90 : 240;
        valid = pick >= 0;
    }
    if (!valid) { a->goal_valid = 0; return; }
    const float *pos = d->positions[e->first_position + (uint32_t)u->position].pos;
    if (dist2d(a->pos, pos) <= FIRING_ARRIVE) {
        a->goal_valid = 0;
        if (engaged) a->ai_flags |= GP_AI_HOLD;   /* it fights from here instead of chasing */
        return;
    }
    float distance = dist2d(a->pos, pos);
    if (distance < u->last_distance - 0.02f) { u->last_distance = distance; u->stall = 0; }
    else if (++u->stall > STALL_TICKS) {   /* the world blocks the way (a closed door, a drop): try another position, not this one */
        u->avoid = u->position; u->position = -1; u->reselect = 30; u->stall = 0; u->last_distance = 1.0e9f;
        a->goal_valid = 0;
        return;
    }
    steer(w, a, slot, pos);
}

/* encounters.c:3268 encounter_test_rule: whether a platoon's rule has fired. dead / total over the units the platoon holds now. */
static int rule_fired(int rule, int dead, int total) {
    if (total <= 0) return 0;
    switch (rule) {
    case AI_RULE_ANYBODY_DEAD: return dead >= 1;
    case AI_RULE_25_DEAD: return dead * 4 >= total;
    case AI_RULE_50_DEAD: return dead * 2 >= total;
    case AI_RULE_75_DEAD: return dead * 4 >= total * 3;
    case AI_RULE_ALL_BUT_ONE_DEAD: return dead >= total - 1;
    case AI_RULE_ALL_DEAD: return dead >= total;
    case AI_RULE_75_STRENGTH: return (total - dead) * 4 <= total * 3;
    case AI_RULE_50_STRENGTH: return (total - dead) * 2 <= total;
    case AI_RULE_25_STRENGTH: return (total - dead) * 4 <= total;
    default: return 0;
    }
}

/* ai_migrate :2558: a unit becomes a unit of squad `to` (the squad of its own index in another encounter when the reference is not a squad). */
static void migrate_unit(ai_state_t *s, const ai_data_t *d, gameplay_actor_t *a, uint32_t index, uint32_t to) {
    ai_unit_t *u = &s->unit[index];
    uint32_t kind = to >> 30, enc = to & 0xffffu, child = (to >> 16) & 255u;
    if (enc >= d->encounter_count) return;
    const ai_encounter_t *e = &d->encounters[enc];
    if (!e->squad_count) return;
    unsigned squad = child;
    if (kind != 2) {
        squad = u->squad < e->squad_count ? u->squad : 0;
        if (kind == 1)
            for (unsigned k = 0; k < e->squad_count; k++) if (d->squads[e->first_squad + k].platoon == (int16_t)child) { squad = k; break; }
    }
    if (squad >= e->squad_count) squad = 0;
    u->encounter = (uint16_t)enc; u->squad = (uint8_t)squad;
    int16_t platoon = d->squads[e->first_squad + squad].platoon;
    u->platoon = platoon >= 0 ? (uint8_t)platoon : 0;
    u->state = d->squads[e->first_squad + squad].initial;
    u->position = -1; u->avoid = -1; u->reselect = 0; u->stall = 0; u->last_distance = 1.0e9f;
    if (a) a->encounter = (uint16_t)enc;
}

/* ---- scripted orders ---- */
typedef struct { gameplay_t *g; uint32_t b, extra; int op; unsigned seen; } op_ctx_t;

static void mirror_flags(const ai_unit_t *u, gameplay_actor_t *a) {
    a->ai_flags = (uint8_t)((u->flags & AI_U_BRAINDEAD ? GP_AI_BRAINDEAD : 0) | (u->flags & AI_U_PLAYFIGHT ? GP_AI_PLAYFIGHT : 0) |
                            (u->flags & AI_U_IGNORED ? GP_AI_IGNORED : 0) |
                            (a->ai_flags & (GP_AI_OBEY | GP_AI_HOLD | GP_AI_SEATED)));
}

static void op_unit(ai_unit_t *u, uint32_t i, op_ctx_t *x) {
    gameplay_actor_t *a = actor_of(x->g, i);
    switch (x->op) {
    case AI_OP_BRAINDEAD: if (x->extra) u->flags |= AI_U_BRAINDEAD; else u->flags &= (uint8_t)~AI_U_BRAINDEAD; break;
    case AI_OP_PLAYFIGHT: if (x->extra) u->flags |= AI_U_PLAYFIGHT; else u->flags &= (uint8_t)~AI_U_PLAYFIGHT; break;
    case AI_OP_FREE: u->flags |= AI_U_FREE; break;
    case AI_OP_DISREGARD: if (x->extra) u->flags |= AI_U_IGNORED; else u->flags &= (uint8_t)~AI_U_IGNORED; break;
    case AI_OP_TIMER_EXPIRE: if (u->flags & AI_U_HELD) u->release_tick = 0; break;   /* released on the next tick */
    case AI_OP_TRY_FIGHT: if (a) a->prefer = (int16_t)(x->b & 0xffffu); break;
    case AI_OP_TRY_FIGHT_PLAYER: if (a) a->prefer = GP_PREFER_PLAYER; break;
    case AI_OP_TRY_FIGHT_NOTHING: if (a) a->prefer = GP_PREFER_NONE; break;
    case AI_OP_COMMAND_LIST: start_list(&u->cl, (int)x->extra); break;
    case AI_OP_ADVANCE: if (u->cl.list >= 0) { u->cl.flags |= AI_CL_TOLD; u->cl.flags &= (uint8_t)~AI_CL_WAITING; } break;
    case AI_OP_COMMAND_LIST_UNIT:
        if (x->seen++ == (x->extra >> 16) - 1u) start_list(&u->cl, (int)(x->extra & 0xffffu));
        break;
    default: break;
    }
    if (a) mirror_flags(u, a);
}

static void platoon_bits(const ai_data_t *d, uint32_t ref, uint8_t *mask_out, unsigned *encounter) {
    uint32_t kind = ref >> 30, child = (ref >> 16) & 255u, enc = ref & 0xffffu;
    *encounter = enc;
    *mask_out = 0;
    if (enc >= d->encounter_count) return;
    unsigned count = d->encounters[enc].platoon_count > 8 ? 8 : d->encounters[enc].platoon_count;
    if (kind == 1) { if (child < 8) *mask_out = (uint8_t)(1u << child); }
    else *mask_out = (uint8_t)((1u << count) - 1u);   /* the whole encounter: every platoon */
}

void ai_op(ai_state_t *s, const ai_data_t *d, const campaign_t *c, gameplay_t *g, int op, uint32_t a, uint32_t b, uint32_t extra) {
    op_ctx_t x = { g, b, extra, op, 0 };
    unsigned enc;
    uint8_t bits;
    switch (op) {
    case AI_OP_MAGIC_SEE:
    case AI_OP_MAGIC_SEE_PLAYERS:
        for (int k = 0; k < AI_MAX_PAIRS; k++) {
            ai_pair_t *m = &s->magic[k];
            if (m->until <= s->tick || (m->a == a && m->b == (op == AI_OP_MAGIC_SEE ? b : CAMPAIGN_NONE))) {
                m->a = a; m->b = op == AI_OP_MAGIC_SEE ? b : CAMPAIGN_NONE; m->until = s->tick + MAGIC_LIFETIME_TICKS;
                break;
            }
        }
        return;
    case AI_OP_PLAYFIGHT:
        platoon_bits(d, a, &bits, &enc);
        if (enc < CAMPAIGN_MAX_ENCOUNTERS) s->encounter[enc].playfight = (uint8_t)(extra != 0);
        break;
    case AI_OP_DEFEND: case AI_OP_ATTACK:
        platoon_bits(d, a, &bits, &enc);
        if (enc < CAMPAIGN_MAX_ENCOUNTERS) {
            if (op == AI_OP_DEFEND) s->encounter[enc].defending |= bits; else s->encounter[enc].defending &= (uint8_t)~bits;
            s->encounter[enc].rule_done |= bits;   /* an explicit order settles the platoon: its defend rule no longer toggles it */
        }
        return;
    case AI_OP_MANEUVER_ENABLE:
        platoon_bits(d, a, &bits, &enc);
        if (enc < d->encounter_count && enc < CAMPAIGN_MAX_ENCOUNTERS) {
            if (extra) s->encounter[enc].maneuver_off &= (uint8_t)~bits; else s->encounter[enc].maneuver_off |= bits;
        }
        return;
    case AI_OP_RETREAT:
        platoon_bits(d, a, &bits, &enc);
        if (enc >= d->encounter_count || enc >= CAMPAIGN_MAX_ENCOUNTERS) return;
        bits &= (uint8_t)~s->encounter[enc].maneuver_off;   /* encounters.c:3927: a platoon with maneuver_disable does not maneuver */
        s->encounter[enc].maneuvering |= bits;
        for (uint32_t i = 0; i < c->spawn_count && i < CAMPAIGN_MAX_SPAWNS; i++) {   /* encounters.c:3899: to the squad's maneuver squad */
            ai_unit_t *u = &s->unit[i];
            if (!campaign_spawn_alive(c, i) || u->encounter != enc || u->platoon >= 8 || !((bits >> u->platoon) & 1u)) continue;
            const ai_squad_t *q = squad_of(d, u);
            if (q && q->maneuver_to >= 0) migrate_unit(s, d, actor_of(g, i), i, 0x80000000u | ((uint32_t)q->maneuver_to << 16) | enc);
        }
        return;
    case AI_OP_FOLLOW:
        if ((a & 0xffffu) < CAMPAIGN_MAX_ENCOUNTERS) s->encounter[a & 0xffffu].follow = (uint8_t)(extra != 0);
        return;
    case AI_OP_MIGRATE:
        for (uint32_t i = 0; i < c->spawn_count && i < CAMPAIGN_MAX_SPAWNS; i++)
            if (campaign_spawn_alive(c, i) && ai_member(s, i, a)) migrate_unit(s, d, actor_of(g, i), i, b);
        return;
    default:
        break;
    }
    for (uint32_t i = 0; i < c->spawn_count && i < CAMPAIGN_MAX_SPAWNS; i++)
        if (campaign_spawn_alive(c, i) && ai_member(s, i, a)) op_unit(&s->unit[i], i, &x);
}

void ai_place_unit(ai_state_t *s, const ai_data_t *d, const campaign_t *c, uint32_t spawn) {
    if (spawn >= c->spawn_count || spawn >= CAMPAIGN_MAX_SPAWNS) return;
    const campaign_spawn_t *sp = &c->spawns[spawn];
    ai_unit_t fresh;
    memset(&fresh, 0, sizeof(fresh));
    fresh.encounter = (uint16_t)sp->encounter; fresh.squad = (uint8_t)sp->squad; fresh.platoon = (uint8_t)sp->platoon;
    clear_list(&fresh.cl);
    if (spawn < d->spawn_list_count && d->spawn_lists[spawn] >= 0) start_list(&fresh.cl, d->spawn_lists[spawn]);   /* the starting location's command list */
    fresh.position = -1; fresh.avoid = -1; fresh.last_distance = 1.0e9f;
    const ai_squad_t *q = squad_of(d, &fresh);
    if (q) {
        fresh.state = q->initial;
        if (q->flags & AI_SQUAD_DELAY_FOREVER) { fresh.flags |= AI_U_HELD; fresh.release_tick = -1; }
        else if (q->delay > 0.0f) { fresh.flags |= AI_U_HELD; fresh.release_tick = s->tick + (int32_t)(q->delay * TICKS); }
        if (q->flags & AI_SQUAD_MAGIC_SIGHT_AFTER_TIMER) fresh.flags |= AI_U_WAKE_SIGHT;
    }
    s->unit[spawn] = fresh;
}

int ai_command_list_status(const ai_state_t *s, const ai_data_t *d, const campaign_t *c, uint32_t ref) {
    int result = 0;
    for (uint32_t i = 0; i < c->spawn_count && i < CAMPAIGN_MAX_SPAWNS; i++) {
        if (!campaign_spawn_alive(c, i) || !ai_member(s, i, ref)) continue;
        const ai_cl_t *cl = &s->unit[i].cl;
        int status = 0;
        if (cl->list >= 0 && (uint32_t)cl->list < d->list_count) {
            if (cl->flags & AI_CL_FINISHED) status = 1;
            else status = (cl->flags & AI_CL_WAITING) ? 2 : 3;
        }
        if (!status && cl->last_tick && cl->last_tick + 150 >= s->tick) status = 1;   /* ai_script.c:4467 */
        if (status > result) result = status;
    }
    return result;
}

int ai_conversation_begin(const ai_state_t *s, const ai_data_t *d, const campaign_t *c, uint32_t conversation) {
    if (conversation >= d->conversation_count) return 1;
    const ai_conversation_t *cv = &d->conversations[conversation];
    for (uint32_t k = 0; k < cv->participant_count && cv->first_participant + k < d->participant_count; k++) {
        const ai_participant_t *p = &d->participants[cv->first_participant + k];
        if (p->encounter == 0xffffffffu || p->optional) continue;
        int found = 0;
        for (uint32_t i = 0; i < c->spawn_count && i < CAMPAIGN_MAX_SPAWNS && !found; i++)
            found = campaign_spawn_alive(c, i) && s->unit[i].encounter == p->encounter && !(s->unit[i].flags & AI_U_HELD);
        if (!found) return 5;
    }
    return 1;
}

void ai_apply_actor(const ai_state_t *s, uint32_t spawn, gameplay_actor_t *a) {
    if (spawn >= CAMPAIGN_MAX_SPAWNS) return;
    const ai_unit_t *u = &s->unit[spawn];
    a->ai_flags = 0;
    mirror_flags(u, a);
    a->encounter = u->encounter;
}

/* ---- per tick ---- */
static void magic_sight(ai_state_t *s, gameplay_t *g) {
    for (int k = 0; k < AI_MAX_PAIRS; k++) {
        ai_pair_t *m = &s->magic[k];
        if (m->until <= s->tick) continue;
        for (int ai = 0; ai < GP_MAX_ACTORS; ai++) {
            gameplay_actor_t *a = &g->actors[ai];
            if (!a->occupied || a->state == GP_DEAD || a->id >= CAMPAIGN_MAX_SPAWNS || (s->unit[a->id].flags & AI_U_BRAINDEAD)) continue;
            if (!ai_member(s, a->id, m->a)) continue;
            if (m->b == CAMPAIGN_NONE) {   /* ai_magically_see_players */
                if (g->player.dead) continue;
                a->target = -1; a->last_seen = 6.0f;
                memcpy(a->last_target, g->player_pos, sizeof(a->last_target));
                continue;
            }
            int best = -1;
            float best_d = 1e30f;
            for (int bi = 0; bi < GP_MAX_ACTORS; bi++) {
                const gameplay_actor_t *b = &g->actors[bi];
                if (!b->occupied || b->state == GP_DEAD || b->id >= CAMPAIGN_MAX_SPAWNS) continue;
                if (!ai_member(s, b->id, m->b)) continue;
                float dd = dist2d(a->pos, b->pos);
                if (dd < best_d) { best_d = dd; best = bi; }
            }
            if (best < 0) continue;
            a->target = (int16_t)best; a->last_seen = 6.0f;
            memcpy(a->last_target, g->actors[best].pos, sizeof(a->last_target));
            a->last_target[2] += g->actors[best].height * 0.6f;
        }
    }
}

/* encounters.c:3594 encounter_update_follow: marines of an encounter with ai_follow_target_players take the squad of the 'automatic
 * migration' kind whose firing positions are nearest the player (2 wu of hysteresis). */
static void follow_tick(ai_state_t *s, const ai_data_t *d, const campaign_t *c, gameplay_t *g) {
    if (g->player.dead) return;
    for (uint32_t e = 0; e < d->encounter_count && e < CAMPAIGN_MAX_ENCOUNTERS; e++) {
        if (!s->encounter[e].follow) continue;
        const ai_encounter_t *enc = &d->encounters[e];
        int best_squad = -1, current_squad = -1;
        float best = 1e30f, current = 1e30f;
        for (uint32_t i = 0; i < c->spawn_count && i < CAMPAIGN_MAX_SPAWNS; i++)
            if (campaign_spawn_alive(c, i) && s->unit[i].encounter == e) {
                const ai_squad_t *own = squad_of(d, &s->unit[i]);
                if (own && (own->flags & AI_SQUAD_AUTOMATIC_MIGRATION)) { current_squad = s->unit[i].squad; break; }
            }
        for (uint32_t q = 0; q < enc->squad_count; q++) {
            const ai_squad_t *sq = &d->squads[enc->first_squad + q];
            if (!(sq->flags & AI_SQUAD_AUTOMATIC_MIGRATION)) continue;
            uint32_t mask = sq->mask[AI_MASK_ATTACKING_GUARD] | sq->mask[AI_MASK_ATTACKING] | sq->mask[AI_MASK_ATTACKING_SEARCH];
            float nearest = 1e30f;
            for (uint32_t p = 0; p < enc->position_count; p++) {
                const ai_position_t *pos = &d->positions[enc->first_position + p];
                if (pos->group < 32 && ((mask >> pos->group) & 1u)) {
                    float dd = dist2d(pos->pos, g->player_pos);
                    if (dd < nearest) nearest = dd;
                }
            }
            if ((int)q == current_squad) current = nearest;
            if (nearest < best) { best = nearest; best_squad = (int)q; }
        }
        if (best_squad < 0 || best_squad == current_squad || best + 2.0f > current) continue;
        for (uint32_t i = 0; i < c->spawn_count && i < CAMPAIGN_MAX_SPAWNS; i++) {
            ai_unit_t *u = &s->unit[i];
            const ai_squad_t *sq = squad_of(d, u);
            if (campaign_spawn_alive(c, i) && u->encounter == e && sq && (sq->flags & AI_SQUAD_AUTOMATIC_MIGRATION))
                migrate_unit(s, d, actor_of(g, i), i, 0x80000000u | ((uint32_t)best_squad << 16) | e);
        }
    }
}

static void platoon_tick(ai_state_t *s, const ai_data_t *d, const campaign_t *c) {
    for (uint32_t e = 0; e < d->encounter_count && e < CAMPAIGN_MAX_ENCOUNTERS; e++) {
        const ai_encounter_t *enc = &d->encounters[e];
        for (uint32_t p = 0; p < enc->platoon_count && p < 8; p++) {
            const ai_platoon_t *pl = &d->platoons[enc->first_platoon + p];
            if (pl->defend_rule == AI_RULE_NEVER || ((s->encounter[e].rule_done >> p) & 1u)) continue;
            int total = 0, dead = 0;
            for (uint32_t i = 0; i < c->spawn_count && i < CAMPAIGN_MAX_SPAWNS; i++) {
                const ai_unit_t *u = &s->unit[i];
                if (u->encounter != e || u->platoon != p || !campaign_spawn_placed(c, i)) continue;
                total++;
                dead += !campaign_spawn_alive(c, i);
            }
            if (rule_fired(pl->defend_rule, dead, total)) {   /* encounters.c:3514: the platoon changes between attacking and defending */
                s->encounter[e].defending ^= (uint8_t)(1u << p);
                s->encounter[e].rule_done |= (uint8_t)(1u << p);
            }
        }
    }
}

void ai_update(ai_state_t *s, const ai_data_t *d, const campaign_t *c, gameplay_t *g, const ai_world_t *w) {
    s->tick++;
    if (!d->storage) return;
    for (uint32_t i = 0; i < c->spawn_count && i < CAMPAIGN_MAX_SPAWNS; i++) {   /* squad delays end (placed or not: held units have no actor) */
        ai_unit_t *u = &s->unit[i];
        if ((u->flags & AI_U_HELD) && u->release_tick >= 0 && s->tick >= u->release_tick) u->flags &= (uint8_t)~AI_U_HELD;
    }
    if (s->tick % 15 == 0) platoon_tick(s, d, c);
    if (s->tick % 45 == 0) follow_tick(s, d, c, g);
    if (s->tick % MAGIC_REFRESH_TICKS == 0) magic_sight(s, g);
    for (int k = 0; k < GP_MAX_ACTORS; k++) {
        gameplay_actor_t *a = &g->actors[k];
        if (!a->occupied || a->id >= c->spawn_count || a->id >= CAMPAIGN_MAX_SPAWNS) continue;
        ai_unit_t *u = &s->unit[a->id];
        if (a->state == GP_DEAD) { a->goal_valid = 0; continue; }
        a->ai_flags &= GP_AI_SEATED;   /* the seat belongs to the vehicle table (level.c), not to the squad logic */
        mirror_flags(u, a);
        if (a->ai_flags & GP_AI_SEATED) { a->goal_valid = 0; continue; }   /* a rider takes no orders: no command list, no firing position, no chase (units.c unit_enter_seat) */
        if (u->flags & AI_U_WAKE_SIGHT) {   /* squad_magic_sight_after_timer: a released squad knows where the player is */
            u->flags &= (uint8_t)~AI_U_WAKE_SIGHT;
            if (!g->player.dead) { a->target = -1; a->last_seen = 6.0f; memcpy(a->last_target, g->player_pos, sizeof(a->last_target)); }
        }
        if (u->flags & AI_U_BRAINDEAD) { a->goal_valid = 0; continue; }
        if (u->cl.list >= 0 && (uint32_t)u->cl.list < d->list_count && !(u->cl.flags & AI_CL_FINISHED)) {
            cl_tick(d, s, g, w, u, a, k);
            a->ai_flags |= GP_AI_OBEY;
            if ((u->cl.flags & AI_CL_DEST) && !(u->cl.flags & AI_CL_ARRIVED)) steer(w, a, k, u->cl.dest); else a->goal_valid = 0;
            continue;
        }
        squad_tick(s, d, g, w, a, k);
    }
}
