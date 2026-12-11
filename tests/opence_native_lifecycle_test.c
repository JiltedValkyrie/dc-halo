/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Host-only fixture for actual level constructor/population and gameplay
 * ownership. The Python driver extracts current production function bodies.
 *
 * Mocks: valid synthetic actor variant, no AI holds/riders/spawn cap, no
 * projectiles or cosmetic corpses. Gameplay, campaign and net structs are real;
 * the level run/placement containers expose only fields used by the slices.
 * The host transport's accepted object receipt is represented by a binding
 * after the real constructor succeeds. No renderer/assets/hardware are run.
 */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"
#include "gameplay.h"
#include "campaign.h"
#include "net/opence_world.h"
#include "net/opence_authority.h"

#define GP_AGE_NONE 255
#define PERCEPTION_NO_TARGET (-3)
#define MP_BOT_VARIANT_TAG 123u
#define VEHICLE_MAX 1
#define VEHICLE_MAX_SEATS 1
#define VEHICLE_BOARD_MAX 1

static float actor_speed_scale[GP_MAX_ACTORS], actor_aim_scale[GP_MAX_ACTORS][2];
static int16_t percep_target[GP_MAX_ACTORS];
static float percep_aware[GP_MAX_ACTORS];
static float actor_clip_speed[GP_MAX_ACTORS];
static void shot_noise_forget(int slot) { (void)slot; }
static uint8_t aifire_seen[32];
static unsigned aifire_rows;
static uint8_t bombard_miss[GP_MAX_ACTORS];
static gameplay_t gameplay;
static campaign_t campaign;
static gameplay_persistent_t records[GP_MAX_ACTORS];
static campaign_spawn_t spawn_rows[GP_MAX_ACTORS];
static struct { int hidden, absent; } placements[OPENCE_WORLD_OBJECTS];
static struct { int unused; } corpse_pool;
static struct { int valid; } corpse_vis[16];
typedef struct { float d; uint16_t i; } chunk_key_t;
static chunk_key_t candidate_buf[GP_MAX_ACTORS], *populate_candidates = candidate_buf;
static uint8_t riding_buf[GP_MAX_ACTORS], *populate_riding = riding_buf;
static uint32_t populate_rows = GP_MAX_ACTORS;
static int populate_capped, populate_waiting, loading_bsp, vehicle_ready, vehicles, ai_state;
static struct { void *storage; } ai_data;
static float cam[3];
typedef struct {
    opence_world_t world;
    int16_t pose_actor;
    unsigned placement_first, placement_end;
    struct { int32_t id; uint32_t generation; } item[OPENCE_WORLD_OBJECTS];
    uint8_t teams; /* free for all: the factions as ever (level.c mp_native_spawn_biped) */
    int32_t flag_id[2]; uint8_t flag_carried[2];   /* #542: a CTF flag's binding (level.c mp_native_t) */
    int32_t ball_id;   /* #543: the Oddball ball's binding */
} native_fixture_t;
typedef struct {
    native_fixture_t *native;
    uint32_t model_tag;
    struct { int player_of_actor[GP_MAX_ACTORS], actor_of[2]; } match;
    struct { struct { uint16_t created; } oddball; } mode_st;   /* #543 */
} mp_run_t;

static int mp_native_game_slot(const mp_run_t *r, unsigned slot) { (void)r; return (int)slot; }
/* #542 CTF flags: level.c's flag unit range; the carriers' presentation is not this test's */
#define MP_NATIVE_FLAG_UNIT 0xFFF0u
static int mp_native_flag_unit(const opence_world_object_t *b) {
    return b->kind==OPENCE_WORLD_WEAPON && b->local_unit>=MP_NATIVE_FLAG_UNIT && b->local_unit<MP_NATIVE_FLAG_UNIT+2u;
}
static void mp_native_ctf_carriers(mp_run_t *r) { (void)r; }
/* #543 Oddball: level.c's ball unit */
#define MP_NATIVE_BALL_UNIT (MP_NATIVE_FLAG_UNIT+2u)
static int mp_native_ball_unit(const opence_world_object_t *b) { return b->kind==OPENCE_WORLD_WEAPON && b->local_unit==MP_NATIVE_BALL_UNIT; }
static int mp_faction_of(int player) { return player == 0 ? GP_PLAYER : GP_MP_FACTION0 + player - 1; }
static int corpse_find_player(const void *p) { (void)p; return -1; }
static int corpse_find_by_actor(const void *p, unsigned id) { (void)p; (void)id; return -1; }
static void corpse_remove(void *p, int i) { (void)p; (void)i; }
static void update_projectiles(gameplay_t *g, const gameplay_world_t *w) { (void)g; (void)w; }
static int vehicle_ride_spawns(const void *v, uint16_t *r, unsigned n) { (void)v; (void)r; (void)n; return 0; }
static int vehicle_board_spawns(const void *v, uint16_t *r, unsigned n) { (void)v; (void)r; (void)n; return 0; }
static int ai_unit_held(const void *a, uint32_t id) { (void)a; (void)id; return 0; }
static void ai_apply_actor(void *s, uint32_t id, gameplay_actor_t *a) { (void)s; (void)id; (void)a; }
static int spawn_cap_allow(int enabled, int exempt, unsigned *made, int *waiting) {
    (void)enabled; (void)exempt; (void)made; (void)waiting; return 1;
}
static uint32_t spawn_variant_tag(const campaign_spawn_t *s) { return s->variant_tag; }
static float scripted_actor_health(const campaign_spawn_t *s, float value) { (void)s; return value; }
static void actor_set_thresholds(int slot, const gameplay_actor_t *a) { (void)slot; (void)a; }
static void spoils_apply(gameplay_actor_t *a, uint32_t model_tag) { (void)a; (void)model_tag; }   /* #473 SPOILS: the campaign skull swap, never on here */
static int chunk_key_cmp(const void *left, const void *right) {
    const chunk_key_t *a = left, *b = right;
    return (a->d > b->d) - (a->d < b->d);
}
static const wpn_variant_t valid_variant = { .weapon_tag = WPN_NONE, .grenade_type = GP_GRENADE_TYPES };
const wpn_variant_t *weapon_variant(uint32_t tag) { (void)tag; return &valid_variant; }
const wpn_variant_t *wpn_variant_at(unsigned index) { (void)index; return &valid_variant; }
int weapon_kind_for_tag(uint32_t tag) { (void)tag; return -1; }
const wpn_def_t *weapon_def(unsigned kind) { (void)kind; return NULL; }
const wpn_trigger_def_t *weapon_trigger_at(unsigned index) { (void)index; return NULL; }
const wpn_ai_fire_t *wpn_ai_fire_at(unsigned index) { (void)index; return NULL; }
int gameplay_set_actor_variant(gameplay_t *g, int actor, int index) {
    (void)index; g->actors[actor].vlink = GP_VLINK_LINKED; return 1;
}
int gameplay_set_actor_variant_tag(gameplay_t *g, int actor, uint32_t tag) {
    (void)tag; return gameplay_set_actor_variant(g, actor, 0);
}
static int mp_bot_row_linked(const wpn_variant_t *v, int link) { return v && link == GP_VLINK_LINKED; }
/* level.c forget_actor's far-cache half (frame_far.c owns the cache; tested in test_frame_far). */
static unsigned far_forgets; static uint32_t far_forgot = UINT32_MAX;
static void frame_far_forget_actor(uint32_t id) { far_forgets++; far_forgot = id; }

/* gameplay.c file static (#348): gameplay_spawn clears a reused slot's unstick walk; the slice is cut out of gameplay.c without that table (tested in the unstick tests). */
static void unstick_forget(int slot) { (void)slot; }

#include "native_lifecycle_source.inc"

static void reset(native_fixture_t *native, mp_run_t *r) {
    memset(&gameplay, 0, sizeof gameplay);
    memset(&campaign, 0, sizeof campaign);
    memset(records, 0, sizeof records);
    memset(spawn_rows, 0, sizeof spawn_rows);
    memset(native, 0, sizeof *native);
    memset(r, 0, sizeof *r);
    far_forgets = 0; far_forgot = UINT32_MAX;
    gameplay.persistent = records; gameplay.persistent_cap = GP_MAX_ACTORS;
    gameplay.tick = 100; gameplay.player.dead = 1;
    campaign.spawns = spawn_rows; campaign.storage = spawn_rows;
    campaign.spawn_count = GP_MAX_ACTORS;
    for (unsigned i = 0; i < GP_MAX_ACTORS; i++) spawn_rows[i].id = i;
    native->pose_actor = -1; native->world.active = 1;
    native->world.players.roster[0] = 7; native->world.players.roster[1] = 9; native->world.players.count = 2;
    native->world.players.local_slot = 0;
    r->native = native; r->model_tag = 456;
}

static opence_world_object_t binding(int32_t id, uint16_t slot) {
    return (opence_world_object_t){ .native_id = id, .definition_id = 0x10000,
        .generation = (uint32_t)id, .local_unit = slot, .kind = OPENCE_WORLD_BIPED,
        .owner = 7, .active = 1 };
}

/* This order is the production frame boundary: native frame-start clamp,
 * native tick, next network create before the next frame-start clamp. */
static void expire_during_native_tick(unsigned slot) {
    gameplay_actor_t *a = &gameplay.actors[slot];
    a->state = GP_DEAD; a->death_age = a->death_duration;
    campaign_set_dead(&campaign, a->id);
    frame_start_clamp();
    assert(!gameplay_actor_death_done(a));
    gameplay_world_t world = {0};
    assert(gameplay_update_native_tick(&gameplay, gameplay.tick, &world) == 1);
    assert(gameplay_actor_death_done(a));
}

static int ownership(const char *mode) {
    native_fixture_t native; mp_run_t r; reset(&native, &r);
    const float oldpos[3] = {1, 2, 3}, newpos[3] = {10, 20, 30};
    uint16_t oldslot = UINT16_MAX, newslot = UINT16_MAX;
    assert(mp_native_spawn_biped(&r, oldpos, 0, 7, &oldslot) == 1);
    assert(oldslot == 0 && gameplay.actors[oldslot].id == 0);
    native.world.object[0] = binding(0x10001, oldslot);
    if (!strcmp(mode, "local-pose")) {
        native.world.object[0].local_unit = GP_MAX_ACTORS;
        native.pose_actor = (int16_t)oldslot;
        gameplay.actor_veiled[oldslot] = 1;
    } else if (!strcmp(mode, "retired")) native.world.object[0].dropped = 1;
    else if (!strcmp(mode, "unowned")) native.world.object[0].active = 0;
    expire_during_native_tick(oldslot);
    assert(mp_native_spawn_biped(&r, newpos, 0, 7, &newslot) == 1);
    assert(gameplay.actors[newslot].occupied && gameplay.actors[newslot].id == 1);
    native.world.object[1] = binding(0x20002, newslot);
    const int reclaimable = !strcmp(mode, "retired") || !strcmp(mode, "unowned");
    if (reclaimable) {
        int ok = newslot == oldslot;
        printf("%s: reclaimed old slot=%u new slot=%u: %s\n", mode, oldslot, newslot, ok ? "PASS" : "FAIL");
        return ok;
    }
    int kept_owned_slot = newslot != oldslot;
    assert(mp_native_destroy(&r, &native.world.object[0]) == 1);
    int survives = gameplay.actors[newslot].occupied && gameplay.actors[newslot].id == 1 &&
                   campaign_spawn_alive(&campaign, 1);
    printf("%s: old slot=%u new slot=%u; delayed old delete preserves new life=%d: %s\n",
           mode, oldslot, newslot, survives, kept_owned_slot && survives ? "PASS" : "FAIL");
    return kept_owned_slot && survives;
}

static int full_pool(void) {
    native_fixture_t native; mp_run_t r; reset(&native, &r);
    const float pos[3] = {1, 2, 3};
    for (unsigned i = 0; i < GP_MAX_ACTORS; i++) {
        uint16_t slot = UINT16_MAX;
        assert(mp_native_spawn_biped(&r, pos, 0, 7, &slot) == 1);
        assert(slot == i);
        native.world.object[i] = binding((int32_t)(0x10001 + i), slot);
    }
    expire_during_native_tick(0);
    uint16_t newslot = UINT16_MAX;
    assert(mp_native_spawn_biped(&r, pos, 0, 7, &newslot) == 1);
    opence_authority_object_t out;
    int old_resolves = mp_native_resolve(&r, native.world.object[0].native_id, &out);
    /* Every spawn clears its row through forget_actor; the reused row 0 last, far cache included. */
    int far_ok = far_forgets == GP_MAX_ACTORS + 1u && far_forgot == 0;
    int ok = newslot == 0 && native.world.object[0].dropped == 1 && !old_resolves &&
             gameplay.actors[newslot].occupied && campaign_spawn_alive(&campaign, 0) && far_ok;
    printf("full-pool: new slot=%u old binding dropped=%u old resolves=%d far forgets=%u last=%ld: %s\n",
           newslot, native.world.object[0].dropped, old_resolves, far_forgets, far_forgot == UINT32_MAX ? -1L : (long)far_forgot,
           ok ? "PASS" : "FAIL");
    return ok;
}

static int resolve_dropped(void) {
    native_fixture_t native; mp_run_t r; reset(&native, &r);
    gameplay.actors[0].occupied = 1; gameplay.actors[0].id = 7;
    gameplay.actors[0].state = GP_IDLE;
    opence_world_object_t *b = &native.world.object[0];
    *b = binding(0x10001, 0);
    opence_authority_object_t out;
    b->dropped = 1; int terminal = mp_native_resolve(&r, b->native_id, &out);
    b->dropped = 2; int retryable = mp_native_resolve(&r, b->native_id, &out);
    b->dropped = 0; int live = mp_native_resolve(&r, b->native_id, &out);
    int absent = mp_native_resolve(&r, 0x20002, &out);
    int ok = !terminal && !retryable && live == 1 && !absent;
    printf("resolve: terminal=%d retryable=%d live=%d absent=%d: %s\n",
           terminal, retryable, live, absent, ok ? "PASS" : "FAIL");
    return ok;
}

/* Review of PR 5: after body B reuses body A's actor slot, the hit-report body lookup and the report-current check must not
 * select or accept A's retired binding (a hit on B went out under A's id, and A's generation was accepted). */
static int retired_lookups(void) {
    native_fixture_t native; mp_run_t r; reset(&native, &r);
    native.world.object[0] = binding(100, 3);              /* A, retired when B took its slot */
    native.world.object[0].dropped = 1;
    native.world.object[1] = binding(101, 3);              /* B, the live body of the same slot */
    native.world.object[2] = binding(102, 0);              /* a placeholder (dropped, local_unit 0) */
    native.world.object[2].dropped = 2;
    gameplay.actors[3].occupied = 1; gameplay.actors[3].id = 3; gameplay.actors[3].state = GP_IDLE;
    const opence_world_object_t *body = mp_native_body(&r, 3);
    const opence_world_object_t *none = mp_native_body(&r, 0);
    opence_authority_object_t out;
    int old_resolves = mp_native_resolve(&r, 100, &out);
    int old_current = mp_native_report_current(&r, 100, native.world.object[0].generation);
    int new_current = mp_native_report_current(&r, 101, native.world.object[1].generation);
    int placeholder_current = mp_native_report_current(&r, 102, native.world.object[2].generation);
    int ok = body == &native.world.object[1] && !none && !old_resolves && !old_current && new_current && !placeholder_current;
    printf("retired-lookups: body of slot 3 is id %ld, slot 0 placeholder body=%d, old resolves=%d old current=%d new current=%d placeholder current=%d: %s\n",
           body ? (long)body->native_id : -1L, none != NULL, old_resolves, old_current, new_current, placeholder_current, ok ? "PASS" : "FAIL");
    return ok;
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    if (!strcmp(argv[1], "resolve")) return resolve_dropped() ? 0 : 1;
    if (!strcmp(argv[1], "full-pool")) return full_pool() ? 0 : 1;
    if (!strcmp(argv[1], "retired-lookups")) return retired_lookups() ? 0 : 1;
    if (!strcmp(argv[1], "ownership") || !strcmp(argv[1], "local-pose") ||
        !strcmp(argv[1], "retired") || !strcmp(argv[1], "unowned"))
        return ownership(argv[1]) ? 0 : 1;
    return 2;
}
