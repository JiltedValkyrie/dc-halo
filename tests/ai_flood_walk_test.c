/* The Flood against the player over a REAL map: src/gameplay.c + src/ai.c + src/ai_nav.c + src/collision.c over the real a10a collision BSP, nav portals and
 * ai.bin, with the c40 weapons.bin for the Flood variants (lane C, 2026-10-20). a10 has no Flood: the unit is a Flood form placed at one real firing position, with
 * that position as its encounter's only one (so a unit that was sent to it would sit there), the player standing at a real position with a line of sight to it.
 * What it shows: the form walks the BSP's portals to the player (the shared chase / steering, not a firing position) and cuts it; before the change src/ai.c held
 * it at the firing position. Same world as tests/ai_walk_test.c (level.c actor_move); door panels and scenery are not modelled.
 *
 *   gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include -Dmemalign\(a,n\)=malloc\(n\) tests/ai_flood_walk_test.c src/ai.c src/ai_nav.c
 *       src/campaign.c src/gameplay.c src/weapon.c src/collision.c src/actor_mover.c src/bipmove.c -lm
 *   ai_flood_walk_test <a10a.dcc> <a10a.dcb> <a10a.dcv> <a10 ai.bin> <c40 weapons.bin> [<a10a.dcm with the c40 biped rows>]
 * With the sixth argument the forms walk on OpenCE's biped mover (src/actor_mover.c) with their real rows: the infection form is the climbs_anything biped (flood_infection), the
 * combat forms the floodcombat ones. tests/test_actor_kinds.py builds that .dcm: the a10a features with the c40 map's phys section (rows and actv -> bipd table). AI_MOVER=old
 * keeps the old mover for the A/B. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ai.h"
#include "actor_mover.h"
#include "collision.h"
#include "weapon.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); puts(""); } } while (0)
#define BODY_R COLL_RADIUS

enum { C40_INFECTION = 2619, C40_HUMAN_UNARMED = 2704, C40_HUMAN_RIFLE = 2696 };

/* ---- the level: BSP portals + leaf -> cluster table (src/level.c load_assets), as tests/ai_walk_test.c ---- */
static uint8_t *dcb;
static uint32_t counts[7], offsets[7];
static ai_nav_portal_t nav_portals[AI_NAV_MAX_PORTALS];
static ai_nav_t nav;
static int16_t *leaf_clusters;
static uint32_t leaf_cluster_count;

static uint8_t *slurp(const char *path, long *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc((size_t)n);
    if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(buf); return NULL; }
    fclose(f);
    if (size) *size = n;
    return buf;
}
static int cluster_of(void *user, const float p[3]) {
    (void)user;
    if (!leaf_clusters) return -1;
    int leaf = coll_point_leaf(p);
    return leaf >= 0 && (uint32_t)leaf < leaf_cluster_count ? leaf_clusters[leaf] : -1;
}
static int load_level(const char *dcc, const char *dcb_path, const char *dcv_path) {
    if (coll_load(dcc) != 0) return -1;
    long n;
    dcb = slurp(dcb_path, &n);
    if (!dcb || memcmp(dcb, "DCBS", 4)) return -1;
    memcpy(counts, dcb + 8, sizeof(counts));
    memcpy(offsets, dcb + 64, sizeof(offsets));
    if (!counts[5] || counts[5] > AI_NAV_MAX_PORTALS) return -1;
    for (uint32_t i = 0; i < counts[5]; i++) {
        const uint8_t *r = dcb + offsets[5] + i * 28u;
        memcpy(&nav_portals[i].front, r, 2);
        memcpy(&nav_portals[i].back, r + 2, 2);
        memcpy(nav_portals[i].centroid, r + 12, 12);
    }
    nav.portals = nav_portals; nav.portal_count = (int)counts[5]; nav.cluster_count = (int)counts[1]; nav.cluster_at = cluster_of;
    long vn;
    uint8_t *dcv = slurp(dcv_path, &vn);
    if (!dcv || memcmp(dcv, "DCPV", 4)) return -1;
    uint32_t head[3];
    memcpy(head, dcv, 12);
    size_t at = 12 + (size_t)head[1] * head[2] * 4;
    uint32_t lf[2];
    if (at + 8 > (size_t)vn) return -1;
    memcpy(lf, dcv + at, 8);
    if (memcmp(&lf[0], "DCLF", 4) || at + 8 + (size_t)lf[1] * 2 > (size_t)vn) return -1;
    leaf_clusters = malloc((size_t)lf[1] * 2);
    memcpy(leaf_clusters, dcv + at + 8, (size_t)lf[1] * 2);
    leaf_cluster_count = lf[1];
    free(dcv);
    return 0;
}

/* ---- the combat world, as level.c builds it ---- */
static int melees, shots;
static float w_trace(void *user, const float a[3], const float b[3], float radius) {
    (void)user;
    coll_trace_t t;
    coll_trace(a, b, radius, &t);
    return t.fraction;
}
static int w_move(void *user, float pos[3], const float delta[3]) {
    (void)user;
    pos[2] += BODY_R;
    int blocked = coll_slide_height(pos, delta, COLL_HEAD);
    coll_ground(pos, 0.4f);
    pos[2] -= BODY_R;
    return blocked;
}
static void w_event(void *user, unsigned kind, uint32_t id, const float pos[3], const float to[3]) {
    (void)user; (void)id; (void)pos; (void)to;
    melees += kind == GP_EVENT_ACTOR_MELEE;
    shots += kind == GP_EVENT_ACTOR_SHOT;
}
static const gameplay_t *game_ptr;
static int w_move_slot(void *user, int slot, float pos[3], const float delta[3]) {
    if (!amove_on() || slot < 0 || slot >= GP_MAX_ACTORS) return w_move(user, pos, delta);
    const gameplay_actor_t *a = &game_ptr->actors[slot];
    amove_body_t who = { a->id, a->variant_tag, a->kind, 0, a->yaw };
    return amove_step((unsigned)slot, &who, game_ptr->tick, pos, delta);
}
static int settle_slot_of(void *user, unsigned body, amove_slot_t *out) {
    (void)user;
    if (body >= GP_MAX_ACTORS) return 0;
    gameplay_actor_t *a = &((gameplay_t *)game_ptr)->actors[body];
    if (!a->occupied || a->state == GP_DEAD || a->dormant) return 0;
    out->pos = a->pos; out->who = (amove_body_t){ a->id, a->variant_tag, a->kind, 0, a->yaw };
    return 1;
}
static const gameplay_world_t combat = { .trace = w_trace, .move = w_move, .event = w_event };
static float ai_trace_cb(void *user, const float a[3], const float b[3]) { return w_trace(user, a, b, 0.0f); }
static float ai_body_cb(void *user, const float a[3], const float b[3]) {
    float pos[3] = { a[0], a[1], a[2] - AI_PATH_LIFT }, delta[3] = { b[0] - a[0], b[1] - a[1], 0.0f };
    float length = sqrtf(delta[0] * delta[0] + delta[1] * delta[1]);
    if (length < 1.0e-4f) return 1.0f;
    w_move(user, pos, delta);
    float made = sqrtf((pos[0] - a[0]) * (pos[0] - a[0]) + (pos[1] - a[1]) * (pos[1] - a[1]));
    return made >= 0.999f * length ? 1.0f : made / length;
}
static unsigned infection_probes;
static float ai_body_actor_cb(void *user, const gameplay_actor_t *actor, const float a[3], const float b[3]) {
    if (!amove_on()) return ai_body_cb(user, a, b);
    float pos[3] = { a[0], a[1], a[2] - AI_PATH_LIFT }, delta[3] = { b[0] - a[0], b[1] - a[1], 0.0f };
    float length = sqrtf(delta[0] * delta[0] + delta[1] * delta[1]);
    if (length < 1.0e-4f) return 1.0f;
    amove_body_t who = { actor->id, actor->variant_tag, actor->kind, 0, actor->yaw };
    float reach = 1.0f;
    if (actor->kind == GP_INFECTION) infection_probes++;   /* #441 AI INFECTION SWARM: the swarm walk asks no probe */
    amove_probe_reach(&who, pos, delta, &reach);   /* level.c ai_body_trace_for: the share of the walk along the slope */
    return reach >= 0.999f ? 1.0f : reach;
}
static const ai_world_t ai_world_default = { NULL, &nav, ai_trace_cb, &combat, ai_body_cb, NULL };

static float dist2d(const float a[3], const float b[3]) { float dx = a[0] - b[0], dy = a[1] - b[1]; return sqrtf(dx * dx + dy * dy); }
static int floor_pos(const float in[3], float out[3]) {
    float body[3] = { in[0], in[1], in[2] + BODY_R + 0.05f };
    if (coll_point_leaf(body) < 0 || !coll_ground(body, 2.0f)) return 0;
    if (coll_point_leaf(body) < 0 || cluster_of(NULL, body) < 0) return 0;
    out[0] = body[0]; out[1] = body[1]; out[2] = body[2] - BODY_R;
    return 1;
}
static int los(const float a[3], const float b[3]) {
    float from[3] = { a[0], a[1], a[2] + 0.5f }, to[3] = { b[0], b[1], b[2] + 0.5f };
    return w_trace(NULL, from, to, 0.0f) >= 0.999f;
}

/* ---- the scenario ---- */
static campaign_t campaign;
static campaign_spawn_t spawns[1];
static gameplay_t game;
static ai_state_t state;
static ai_squad_t squads[2];
static ai_encounter_t enc[1];
static ai_platoon_t platoons[2];
static ai_position_t position[1];

static ai_data_t synthetic(const float b[3]) {
    memset(squads, 0, sizeof(squads));
    for (int s = 0; s < 2; s++) {
        squads[s].platoon = (int16_t)s; squads[s].maneuver_to = -1; squads[s].initial = AI_STATE_GUARDING;
        for (int k = 0; k < 7; k++) squads[s].mask[k] = 1u;
    }
    enc[0] = (ai_encounter_t){ 0, 2, 0, 2, 0, 1, 0, 0 };
    platoons[0] = (ai_platoon_t){ 0, AI_RULE_NEVER, 0, 0 };
    platoons[1] = (ai_platoon_t){ AI_PLATOON_INITIALLY_DEFENDING, AI_RULE_NEVER, 0, 0 };
    position[0] = (ai_position_t){ { b[0], b[1], b[2] }, 0, 0, 0 };
    ai_data_t d;
    memset(&d, 0, sizeof(d));
    d.storage = (void *)1;
    d.encounter_count = 1; d.squad_count = 2; d.platoon_count = 2; d.position_count = 1;
    d.encounters = enc; d.squads = squads; d.platoons = platoons; d.positions = position;
    return d;
}

typedef struct { int position_ever, melees, shots; float closest, final_to_position, loss; long ticks_to_first_melee; } outcome_t;

/* One unit at A, its firing position B, the player at P (a position with a line of sight to A within 13 wu). squad 1 = the defending platoon. */
static outcome_t run(unsigned kind, uint32_t tag, unsigned squad, const float A[3], const float B[3], const float P[3], int ticks) {
    outcome_t o = { .closest = 1.0e9f, .ticks_to_first_melee = -1 };
    ai_data_t d = synthetic(B);
    memset(&campaign, 0, sizeof(campaign));
    memset(spawns, 0, sizeof(spawns));
    spawns[0].id = 0; spawns[0].encounter = 0; spawns[0].squad = squad; spawns[0].platoon = squad;
    campaign.state.spawn_active[0] |= 1u;
    campaign.spawns = spawns; campaign.spawn_count = 1;
    amove_reset_all();
    gameplay_init(&game, 1, 12345);
    memcpy(game.player_pos, P, sizeof(game.player_pos));
    int slot = gameplay_spawn(&game, 0, 0, 100, (uint8_t)kind, GP_FLOOD, A, atan2f(P[1] - A[1], P[0] - A[0]));
    if (slot != 0) { CHECK(0, "spawn"); return o; }
    gameplay_actor_t *a = &game.actors[0];
    gameplay_set_actor_variant_tag(&game, 0, tag);
    const wpn_variant_t *v = weapon_variant(tag);
    a->variant_tag = tag;
    a->weapon = v && v->weapon_tag == WPN_NONE ? GP_NO_WEAPON : GP_WEAPON_UNKNOWN;
    a->ai_trigger = v ? v->ai_trigger : WPN_NO_TRIGGER;
    ai_reset(&state, &campaign, &d);
    ai_apply_actor(&state, 0, a);
    melees = shots = 0;
    for (int t = 0; t < ticks; t++) {
        if (t % 30 == 0) { a->target = -1; a->last_seen = 6.0f; memcpy(a->last_target, game.player_pos, sizeof(a->last_target)); }   /* ai_magically_see_players */
        ai_update(&state, &d, &campaign, &game, &ai_world_default);
        if (a->target == -1 && a->last_seen > 0.0f && state.unit[0].position >= 0) o.position_ever = 1;
        gameplay_update(&game, GP_STEP, P, &combat);
        amove_settle(game.tick, settle_slot_of, NULL);
        float dist = dist2d(a->pos, P);
        if (dist < o.closest) o.closest = dist;
        if (melees && o.ticks_to_first_melee < 0) o.ticks_to_first_melee = t;
        float loss = (100.0f - game.player.shield) * 0.75f + (100.0f - game.player.health) * 0.75f;
        if (loss > o.loss) o.loss = loss;
        if (game.player.dead) break;
    }
    o.melees = melees; o.shots = shots;
    o.final_to_position = dist2d(a->pos, B);
    return o;
}

typedef struct { float a[3], b[3], player[3]; int portals; } leg_t;
static leg_t legs[64];
static unsigned leg_count;

static void collect_legs(const ai_data_t *d) {
    static float pts[64][3];
    for (uint32_t e = 0; e < d->encounter_count && leg_count < 64; e++) {
        const ai_encounter_t *en = &d->encounters[e];
        unsigned n = 0;
        for (uint32_t i = 0; i < en->position_count && n < 64; i++) if (floor_pos(d->positions[en->first_position + i].pos, pts[n])) n++;
        for (unsigned i = 0; i < n && leg_count < 64; i++) {
            unsigned j = (i + 1 + (e % 3)) % n;
            if (j == i) continue;
            float path[8][3];
            int portals = ai_nav_path(&nav, pts[i], pts[j], path, 8);
            float dd = dist2d(pts[i], pts[j]);
            if (portals < 0 || dd < 3.0f || dd > 14.0f) continue;
            /* the player stands on the far side: at pts[j], the unit starts at pts[i], its firing position is a third spot of the encounter, 6..13 wu from the start */
            for (unsigned k = 0; k < n; k++) {
                if (k == i || k == j || dist2d(pts[k], pts[i]) < 4.0f || dist2d(pts[k], pts[i]) > 13.0f) continue;
                if (!los(pts[i], pts[j])) continue;
                leg_t *l = &legs[leg_count++];
                memcpy(l->a, pts[i], 12); memcpy(l->b, pts[k], 12); memcpy(l->player, pts[j], 12); l->portals = portals;
                break;
            }
        }
    }
}

int main(int argc, char **argv) {
    if (argc < 6) { fprintf(stderr, "usage: ai_flood_walk_test a10a.dcc a10a.dcb a10a.dcv ai.bin c40-weapons.bin\n"); return 2; }
    if (load_level(argv[1], argv[2], argv[3]) != 0) { fprintf(stderr, "level load failed\n"); return 2; }
    game_ptr = &game;
    {
        const char *want = getenv("AI_MOVER");
        amove_set_enabled(!(want && !strcmp(want, "old")));
        if (argc > 6 && amove_load(argv[6]) != 0) { fprintf(stderr, "mover load failed\n"); return 2; }
        gameplay_set_move_actor(w_move_slot);
        ai_set_body_trace_actor(ai_body_actor_cb);
        ai_set_infection_swarm(getenv("AI_SWARM") != NULL);   /* #441 DEBUG AI INFECTION SWARM: the infection form walks at its target in a direct vector */
        printf("mover_bip %d\n", amove_on());
    }
    ai_data_t real;
    if (ai_load(&real, argv[4]) != 0) { fprintf(stderr, "ai.bin load failed\n"); return 2; }
    if (weapon_defs_load_file(argv[5]) != 0) { puts("SKIP: c40 weapons.bin"); return 0; }
    {
        const wpn_projectile_def_t *defs; const wpn_response_t *resp; unsigned nd, nr;
        weapon_projectile_tables(&defs, &nd, &resp, &nr);
        gameplay_set_projectile_defs(defs, nd, resp, nr);
        gameplay_set_grenade_defs(weapon_grenade(0)->projectile_def, weapon_grenade(1)->projectile_def);
    }
    collect_legs(&real);
    printf("legs %u\n", leg_count);
    CHECK(leg_count >= 8, "legs from the real encounters (%u)", leg_count);

    unsigned multi = 0, form_ok = 0, inf_ok = 0, armed_ok = 0, armed_pos = 0, defending_ok = 0, runs = 0, form_pos = 0, inf_pos = 0;
    float form_closest = 1.0e9f, inf_closest = 1.0e9f, defending_closest = 1.0e9f;   /* the nearest a unit that reached the player came to it (xy) */
    for (unsigned i = 0; i < leg_count && i < 24; i++) {
        const leg_t *l = &legs[i];
        outcome_t f = run(GP_FLOODCOMBAT, C40_HUMAN_UNARMED, 0, l->a, l->b, l->player, 1200);
        outcome_t n = run(GP_INFECTION, C40_INFECTION, 0, l->a, l->b, l->player, 1500);
        outcome_t g = run(GP_FLOODCOMBAT, C40_HUMAN_RIFLE, 0, l->a, l->b, l->player, 600);
        outcome_t h = run(GP_FLOODCOMBAT, C40_HUMAN_UNARMED, 1, l->a, l->b, l->player, 1200);
        runs++; multi += l->portals > 0;
        form_ok += f.melees >= 1; form_pos += f.position_ever;
        inf_ok += n.melees >= 1; inf_pos += n.position_ever;
        armed_ok += g.shots > 0; armed_pos += g.position_ever;
        defending_ok += h.melees >= 1;
        if (f.melees >= 1 && f.closest < form_closest) form_closest = f.closest;
        if (n.melees >= 1 && n.closest < inf_closest) inf_closest = n.closest;
        if (h.melees >= 1 && h.closest < defending_closest) defending_closest = h.closest;
        if (getenv("VERBOSE")) printf("LEG %u portals %d dist %.1f: form melees %d closest %.2f | infection melees %d closest %.2f | armed shots %d pos %d | defending melees %d\n", i, l->portals, dist2d(l->a, l->player),
                                      f.melees, f.closest, n.melees, n.closest, g.shots, g.position_ever, h.melees);
    }
    printf("runs %u (through a portal %u): weaponless form struck %u, infection form struck %u, armed form shot %u, defending weaponless form struck %u\n", runs, multi, form_ok, inf_ok, armed_ok, defending_ok);
    printf("held a firing position while engaged: form %u, infection %u, armed %u\n", form_pos, inf_pos, armed_pos);
    CHECK(runs >= 8, "enough legs ran (%u)", runs);
    /* door panels and scenery are not modelled and a leg may end behind a corner, so not every leg need strike: most do, and none may hold a position */
    CHECK(form_ok * 10 >= runs * 8, "the weaponless form reaches the player over the portals on 80%% of the legs (%u of %u)", form_ok, runs);
    CHECK(inf_ok * 10 >= runs * 8, "so does the infection form (%u of %u)", inf_ok, runs);
    CHECK(defending_ok * 10 >= runs * 8, "and the weaponless form of a defending platoon (%u of %u)", defending_ok, runs);
    CHECK(armed_ok * 10 >= runs * 8, "the armed form comes into its weapon range and shoots (%u of %u)", armed_ok, runs);
    CHECK(form_pos == 0 && inf_pos == 0 && armed_pos == 0, "and none of them holds a firing position while it sees the player");
    /* the Flood body stops at the touch of the pills (gameplay.c contact_goal: OpenCE bipeds.c:2578-2611 collides a living biped with the player's pill): human form 0.18 + 0.2,
     * infection form 0.12 + 0.2. Before it walked onto the player's xy: closest 0.02 .. 0.05 wu, inside the first person camera. */
    printf("infection_probes %u\n", infection_probes);
    printf("closest approach: weaponless form %.2f, infection form %.2f, defending weaponless form %.2f\n", form_closest, inf_closest, defending_closest);
    CHECK(form_closest >= 0.25f && inf_closest >= 0.25f && defending_closest >= 0.25f, "no Flood body walks onto the player: closest %.2f / %.2f / %.2f wu", form_closest, inf_closest, defending_closest);
    CHECK(form_closest <= 0.6f && inf_closest <= 0.6f, "and it does close to the pills' touch (%.2f / %.2f)", form_closest, inf_closest);
    printf("ai_flood_walk_test %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
