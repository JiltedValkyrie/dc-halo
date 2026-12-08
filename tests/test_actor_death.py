"""M4 in src/level.c: the persistent actor animator, pings, deaths, bodies and deferred weapon drops, run on the host.

level.c needs KOS and the PVR, so this copies the real M4 block out of it (from `#define STATE_BLEND_TICKS` to the voice events, the
DEATH_BLEND_TICKS block with corpse_hold_time, the graph_t typedef and the corpse state) into a small harness and runs it over the real
a10 marine and elite graphs (assets_build/a10/anims.pak, skipped when missing), gameplay.c, corpse.c and anim.c. What the pure
selection and wiring tests in gameplay_test.c / anim_test.c / corpse_test.c cannot see is here: the glue that reads the kill record,
picks the clip, snaps the facing, starts the body, blends and returns a hard ping to locomotion, and queues the weapon drop.

The AI melee swing (GP_EVENT_ACTOR_MELEE, the DCMC clip, melee_age posing) runs over the real b30 hunter and elite graphs, b30's weapons.bin and the
real gameplay.c swing (assets_build/b30/anims.pak and weapons.bin, skipped when missing or baked before DCMC).
"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PAK = ROOT / "assets_build/a10/anims.pak"
B30_PAK = ROOT / "assets_build/b30/anims.pak"
B30_WEAPONS = ROOT / "assets_build/b30/weapons.bin"

# 9c P2 (d26a634 / b6d2c20): level.c's actor_locomotion and actor_seat_animate read the seat tables; the harness has no riders, so the rows
# are the real typedefs (sliced from level.c) and the lookups answer 'not seated'.
RIDER_STUBS = r'''
static void conv_gate_reset(void) {}   /* F26: the conversation runs, cleared by the same reset block; none here */
enum { RIDER_PHASE_NONE = 0, RIDER_PHASE_ENTERING = 1, RIDER_PHASE_EXITING = 2 };
typedef struct { uint32_t id; uint8_t phase, shown; uint16_t ticks, frames; int16_t clip; } rider_anim_t;
static rider_anim_t actor_seat_anim[GP_MAX_ACTORS];
static const vehicle_rider_row_t *actor_seat_row(const gameplay_actor_t *a, int *vi, int *seat) { (void)a; (void)vi; (void)seat; return NULL; }
static int actor_seat_idle(const gameplay_actor_t *a, const vehicle_rider_row_t *r) { (void)a; (void)r; return -1; }
'''

# 2026-11-15: the M4 slice now carries level.c's a10 bridge chair block (#365, 461a1658: chair_seats_frame / chair_seat_event, placement lookups by script name);
# the harness has no placements or chair rows, so they are declared here and answer 'no chair' (the block then does nothing).
CHAIR_STUBS = """typedef struct { int16_t model; int16_t script_name; uint16_t variant; uint8_t absent; } placement_t;
static placement_t placements[1];
static uint32_t static_placement_count;
static int model_marker(const model_t *m, const char *name, unsigned variant, unsigned *node, anim_mat_t *out) { (void)m; (void)name; (void)variant; (void)node; (void)out; return 0; }
static void model_node_bind(const model_t *m, unsigned node, anim_mat_t *out) { (void)m; (void)node; (void)out; }
static void placement_matrix(const placement_t *pl, anim_mat_t *out) { (void)pl; (void)out; }
/* 2026-11-15 F-ENEMY-FADE-IN (45005be3): the level reset clears the spawn fades (memset(sfade...); sfade_calm = 0); the per actor state is src/spawn_fade.h's, tests/test_spawn_fade.py runs the real one */
static unsigned char sfade[64 * 16];
static uint32_t sfade_calm;
"""
HARNESS = r'''
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "anim.h"
#include "campaign.h"
#include "collision.h"   /* #164 corpse_ground_tilt's down trace (collision.c is linked; no BSP loaded: coll_loaded() 0, every body upright) */
#include "finite_f32.h"   /* its NaN guard (F-B10-CORPSE-TILT-NAN) */
#include "corpse.h"
#include "gameplay.h"
#include "weapon.h"
#include "sndclass.h"

%(graph_typedef)s
typedef struct { uint32_t tag; graph_t *graph; void *rig; int idle, move; int16_t stance_idle[WPN_TYPES + 1], stance_move[WPN_TYPES + 1], stance_air[WPN_TYPES + 1], stance_crouch[WPN_TYPES + 1]; int16_t move_dir_clip[3], stance_dir[WPN_TYPES + 1][3]; } model_t;
static gameplay_t gameplay;
static model_t *models;
static uint32_t model_count;
static int actor_move(void *user, float pos[3], const float delta[3]) { (void)user; for (int k = 0; k < 2; k++) pos[k] += delta[k]; return 0; }
/* level.c corpse_move (OpenCE mover, src/actor_mover.c) is copied with the block: the harness has the old mover only (amove_on() == 0 sends it to actor_move above) */
typedef struct { uint32_t id, variant_tag; uint8_t kind, dead; float yaw; } amove_body_t;
static int amove_on(void) { return 0; }
static int fall_now;   /* the airborne tests: what amove_falling answers for every slot */
static int amove_falling(unsigned body) { (void)body; return fall_now; }
static int amove_airborne(unsigned body) { (void)body; return 0; }   /* #164 actor_death_start: an airborne kill is put on the floor (the old mover: amove_on() 0, never asked) */
static void amove_add_us(uint32_t us) { (void)us; }
static void actor_veil_body(int corpse_slot, uint32_t actor_id) { (void)corpse_slot; (void)actor_id; }   /* level.c ENEMY HIDE: a body takes its actor's alpha (draw only) */
static struct { float alpha; uint32_t id; uint8_t valid; } veil[1];   /* level.c ENEMY HIDE: actor_death_reset clears it */
static uint64_t timer_us_gettime64(void) { return 0; }
static int frame_profile;
enum { FP_PHYSICS = 1 };
static unsigned frame_profile_enter(int *profile, unsigned job, uint64_t t) { (void)profile; (void)t; return job; }
enum { PS_CORPSE = 8 };   /* level.c PHYSDIAG split (src/phys_split.h): no timing here */
enum { CW_CORPSE = 19 };   /* level.c Collision page context (src/coll_prof.h): the corpse slide's owner, no accounts here */
#define CP_ENT_NONE (-1)
typedef struct { unsigned char who; short ent; } cp_ctx_t;
static cp_ctx_t cp_ctx;
#define CP_SET(w, e) do { cp_ctx.who = (unsigned char)(w); cp_ctx.ent = (short)(e); } while (0)
#define PHYS_ENTER(part, now) unsigned saved_part = (part)
#define PHYS_LEAVE(now) ((void)saved_part, (void)(now))
#define PERF_ADD(counter) ((void)0)
static int bip_step(unsigned body, const amove_body_t *who, float pos[3], const float delta[3]) { (void)body; (void)who; (void)pos; (void)delta; return 0; }

%(rider_decls)s
static int16_t ff_player_model = -1;   /* level.c OUTPOST: no body row here (player_drawn_body comes with the corpse state) */
static inline int outpost_player_active(void) { return 0; }
static float outpost_pl_scale = 1.0f;
%(corpse_state)s
%(blend_block)s
static campaign_t campaign;   /* level.c: the scripted custom animations and permutations of the M4 block read the campaign's spawn rows */
static size_t sys_free_ram(void) { return 0; }   /* the DEATH row's KB free (F138) */
%(custom_shared)s
%(m4_block)s

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %%s:%%d: %%s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static uint8_t *pak;
static uint32_t pak_count;
static const uint32_t *pak_table;
static uint8_t *entry(uint32_t key, uint32_t *size) {
    for (uint32_t i = 0; i < pak_count; i++)
        if (pak_table[i * 3] == key) { *size = pak_table[i * 3 + 2]; return pak + pak_table[i * 3 + 1]; }
    return NULL;
}
static graph_t graph_of(uint32_t antr) {
    graph_t g;
    uint32_t size, dsize;
    memset(&g, 0, sizeof g);
    uint8_t *blob = entry(0x80000000u | antr, &size), *damage = entry(ANIM_DAMAGE_KEY | antr, &dsize);
    assert(blob && damage && anim_set_init(&g.set, blob, size) == 0);
    g.tag = antr; g.blob = blob; g.damage_blob = damage;
    assert(anim_damage_init(&g.damage, damage, dsize, g.set.anim_count) == 0);
    g.has_damage = 1;
    uint32_t fire_size;
    uint8_t *fire = entry(ANIM_FIRE_KEY | antr, &fire_size);
    if (fire) { g.fire_blob = fire; g.fire_size = fire_size; }
    uint32_t melee_size;
    uint8_t *melee = entry(ANIM_MELEE_KEY | antr, &melee_size);
    if (melee) { g.melee_blob = melee; g.melee_size = melee_size; }
    return g;
}
static model_t model_of(graph_t *g, uint32_t tag) {
    model_t m;
    memset(&m, 0, sizeof m);
    m.tag = tag; m.graph = g; m.rig = (void *)1;
    m.idle = anim_find_idle(&g->set);
    m.move = anim_find_related(&g->set, m.idle, "move-front");
    for (int k = 0; k <= WPN_TYPES; k++) { m.stance_idle[k] = m.stance_move[k] = m.stance_air[k] = m.stance_crouch[k] = -1; for (int d = 0; d < 3; d++) m.stance_dir[k][d] = -1; }
    for (int d = 0; d < 3; d++) m.move_dir_clip[d] = anim_find_related(&g->set, m.idle, d == 0 ? "move-back" : d == 1 ? "move-left" : "move-right");
    assert(m.idle >= 0 && (m.move >= 0 || tag == 1386));   /* the Chief's body graph is baked lean on every map (a10 too since F116): its idle is the fallback idle clip, no move-front sibling */
    return m;
}

static unsigned events_dead, events_ping, events_melee, last_drop_delay, event_perm;
static int force_perm = -1;   /* melee tests: the permutation gameplay.c drew as the swing began is replaced (the actor's and the event's) by this one, -1 keeps the draw */
static void on_event(void *user, unsigned kind, uint32_t id, const float pos[3], const float target[3]) {
    (void)user; (void)pos;
    int slot = -1;
    for (int i = 0; i < GP_MAX_ACTORS; i++) if (gameplay.actors[i].occupied && gameplay.actors[i].id == id) slot = i;
    if (slot < 0) return;
    if (kind == GP_EVENT_ACTOR_DEAD) { events_dead++; actor_death_start(slot, &gameplay.actors[slot], &last_drop_delay); }
    if (kind == GP_EVENT_ACTOR_PING) { events_ping++; actor_ping[slot].id = id; actor_ping[slot].tick = gameplay.tick; actor_ping[slot].pending = 1; }
    if (kind == GP_EVENT_ACTOR_MELEE) {   /* combat_event's own handler, verbatim (the forced draw first: gameplay.c's `facing` array is writable and melee_swing reads melee_perm on the ticks after) */
        events_melee++;
        if (force_perm >= 0) { gameplay.actors[slot].melee_perm = (uint8_t)force_perm; ((float *)target)[2] = (float)force_perm; }
        if (actor_melee[slot].id != id) actor_melee[slot].active = 0;
        actor_melee[slot].id = id; actor_melee[slot].tick = gameplay.tick; actor_melee[slot].pending = 1;
        actor_melee[slot].perm = (uint8_t)target[2];
        event_perm = actor_melee[slot].perm;
    }
}
static const gameplay_world_t world = { NULL, NULL, on_event, NULL, NULL, NULL, NULL, NULL };

static int spawn(uint32_t id, uint32_t model, unsigned kind, unsigned faction, float yaw) {
    float pos[3] = { 10.0f, 20.0f, 1.0f };
    int slot = gameplay_spawn(&gameplay, id, 1, model, (uint8_t)kind, (uint8_t)faction, pos, yaw);
    assert(slot >= 0);
    actor_set_thresholds(slot, &gameplay.actors[slot]);
    return slot;
}
static uint32_t reset_seed = 7;
static void reset_all(void) {
    gameplay_init(&gameplay, 1, reset_seed);
    actor_death_reset(0);
}
static gameplay_hit_t hit_from(const float dir[3], unsigned part, unsigned kind) {
    gameplay_hit_t h;
    memset(&h, 0, sizeof h);
    memcpy(h.dir, dir, 12);
    h.part = (uint8_t)part; h.kind = (uint8_t)kind; h.source = -1;
    return h;
}

/* The side of the kill and the clip the body plays: the table's chain head of that type / side / part, or the front alias. */
static void kill_tests(model_t *marine, graph_t *g) {
    models = marine; model_count = 1;
    static const float dirs[4][3] = { { -1, 0, 0 }, { 0, -1, 0 }, { 0, 1, 0 }, { 1, 0, 0 } };   /* yaw 0: front, left, right, back */
    static const unsigned sides[4] = { GP_SIDE_FRONT, GP_SIDE_LEFT, GP_SIDE_RIGHT, GP_SIDE_BACK };
    for (int s = 0; s < 4; s++) {
        reset_all();
        int slot = spawn(100 + s, marine->tag, GP_MARINE, GP_HUMAN, 0.0f);
        gameplay_actor_t *a = &gameplay.actors[slot];
        gameplay.tick = 50;
        gameplay_hit_t hit = hit_from(dirs[s], GP_PART_GUT, GP_HIT_BULLET);
        gameplay_damage_actor_ex(&gameplay, slot, 1000.0f, &hit, &world);
        CHECK(events_dead >= 1 && a->state == GP_DEAD);
        CHECK(a->death_side == sides[s]);
        CHECK(a->death_hard == 1);   /* 1000 damage: current body damage 1.0 > the marine's hard death threshold 0.4 */
        int cs = corpse_find_by_actor(&corpse_pool, a->id);
        CHECK(cs >= 0);
        const corpse_t *c = corpse_get(&corpse_pool, cs);
        CHECK(c && c->start_tick == 50 && c->clip >= 0);
        if (!c) continue;
        int head = anim_damage_head(&g->damage, ANIM_DAMAGE_HARD_KILL, (int)sides[s], ANIM_PART_GUT);
        CHECK(anim_damage_main(&g->damage, c->clip) == head);   /* a chain member of the table's entry (permutation) */
        CHECK(c->clip_frames == anim_frame_count(&g->set, c->clip) && c->clip_frames > 2);
        /* the slot stays dying for the clip's length, the old fixed second no longer applies (autosave, slot reuse) */
        CHECK(fabsf(a->death_duration - (float)c->clip_frames / 30.0f) < 1e-5f);
        CHECK(gameplay_actor_dying(a) && !gameplay_actor_death_done(a));
        /* the facing is snapped so that the clip's side is the damage's side: the same kill read again from the new facing */
        unsigned after = gameplay_damage_side(a->death_dir, a->yaw);
        CHECK(after == sides[s] || after == GP_SIDE_FRONT);   /* FRONT: the clip is the front entry's chain (units.c:6903) */
        CHECK(fabsf(c->yaw - a->yaw) < 1e-6f && fabs(c->pos[0] - 10.0f) < 1e-6 && fabs(c->pos[1] - 20.0f) < 1e-6);
        CHECK(corpse_blend[cs].prev_anim == a->anim.base.anim);   /* the pose it blends from: the actor's base clip (never synced here: -1) */
        CHECK(last_drop_delay >= 1);   /* units.c:6853: drawn from the table clip's frames */
        CHECK(corpse_blend[cs].ticks == DEATH_BLEND_TICKS);
    }
    /* a damage that ran no ping animation leaves the unit dying in the stand seat's landing-dead clip: 6 tick state blend, the weapon falls at once */
    reset_all();
    int slot = spawn(190, marine->tag, GP_MARINE, GP_HUMAN, 0.0f);
    gameplay_hit_t silent = hit_from(dirs[0], GP_PART_GUT, GP_HIT_BULLET);
    silent.flags = GP_HITF_SILENT;
    last_drop_delay = 99;
    gameplay_damage_actor_ex(&gameplay, slot, 1000.0f, &silent, &world);
    int cs = corpse_find_by_actor(&corpse_pool, 190);
    const corpse_t *c = cs >= 0 ? corpse_get(&corpse_pool, cs) : NULL;
    CHECK(c && anim_damage_main(&g->damage, c->clip) == anim_damage_main(&g->damage, anim_damage_landing_dead(&g->damage)));
    CHECK(c && corpse_blend[cs].ticks == STATE_BLEND_TICKS && last_drop_delay == 0);
}

static void snap_tests(void) {
    static const unsigned sides[4] = { GP_SIDE_FRONT, GP_SIDE_LEFT, GP_SIDE_RIGHT, GP_SIDE_BACK };
    for (int s = 0; s < 4; s++)
        for (int k = 0; k < 24; k++) {
            float yaw = -3.0f + 0.27f * (float)k, ang = 0.4f * (float)k + 0.1f, dir[3] = { cosf(ang), sinf(ang), 0.2f };
            CHECK(gameplay_damage_side(dir, snapped_yaw(yaw, dir, sides[s])) == sides[s]);
        }
    float none[3] = { 0, 0, 1 };
    CHECK(snapped_yaw(1.25f, none, GP_SIDE_LEFT) == 1.25f);   /* no 2D direction: no alignment (units.c:6949 needs direction_valid) */
}

static void scripted_kill_tests(model_t *marine) {
    models = marine; model_count = 1;
    reset_all();
    int slot = spawn(200, marine->tag, GP_MARINE, GP_HUMAN, 0.7f);
    gameplay_damage_actor(&gameplay, slot, 1000.0f, &world);   /* the NULL wrapper: ai_kill, CAMP_KILL */
    gameplay_actor_t *a = &gameplay.actors[slot];
    CHECK(a->state == GP_DEAD && a->death_kind == GP_HIT_SCRIPTED && a->death_side == GP_SIDE_BACK);
    CHECK(fabsf(a->yaw - 0.7f) < 1e-6f);   /* a scripted kill has no direction: the facing stays */
    int cs = corpse_find_by_actor(&corpse_pool, a->id);
    CHECK(cs >= 0);
}

static void body_tests(model_t *marine, graph_t *g) {
    models = marine; model_count = 1;
    reset_all();
    int slot = spawn(300, marine->tag, GP_MARINE, GP_HUMAN, 0.0f);
    gameplay_actor_t *a = &gameplay.actors[slot];
    gameplay.tick = 10;
    float back[3] = { 1, 0, 0 };   /* from behind: the body slides forward (marine h-kill back gut dx +1.70398 over the clip) */
    gameplay_hit_t hit = hit_from(back, GP_PART_GUT, GP_HIT_BULLET);
    gameplay_damage_actor_ex(&gameplay, slot, 1000.0f, &hit, &world);
    int cs = corpse_find_by_actor(&corpse_pool, a->id);
    CHECK(cs >= 0);
    const corpse_t *c = corpse_get(&corpse_pool, cs);
    if (!c) return;
    int clip = c->clip, frames = c->clip_frames;
    float expect_x = 0.0f, expect_y = 0.0f, info[4];
    for (int f = 0; f < frames - 1; f++) {   /* the last frame's info is never applied */
        if (anim_damage_frame_info(&g->damage, clip, f, info) != ANIM_INFO_NONE) { expect_x += info[0]; expect_y += info[1]; }
    }
    float last[4];
    int last_type = anim_damage_frame_info(&g->damage, clip, frames - 1, last);
    corpse_step(&corpse_pool, 10 + 3, corpse_motion, NULL);   /* a frame spanning three ticks consumes frames 0..3 in order */
    corpse_step(&corpse_pool, 10 + frames + 40, corpse_motion, NULL);
    float x = corpse_get(&corpse_pool, cs)->pos[0] - 10.0f, y = corpse_get(&corpse_pool, cs)->pos[1] - 20.0f;
    CHECK(fabsf(x - expect_x) < 1e-3f && fabsf(y - expect_y) < 1e-3f);
    CHECK(corpse_get(&corpse_pool, cs)->done);
    CHECK(last_type == ANIM_INFO_NONE || fabsf(last[0]) >= 0.0f);   /* (only checks the last frame is readable) */
    /* the pose: frame 0 at the start, then the clip's second to last frame forever (units.c:10398-10438) */
    CHECK(corpse_hold_time(marine, c, 10) == 0.0f);
    CHECK(corpse_hold_time(marine, c, 10 + 5) == 5.0f);
    CHECK(corpse_hold_time(marine, c, 10 + frames + 500) == (float)(frames - 2));
    /* the weapon drop is deferred by the delay and falls at the body */
    unsigned before = 0;
    for (int i = 0; i < GP_MAX_PICKUPS; i++) before += gameplay.pickups[i].occupied;
    actor_drop_weapon(a->id, 5, 0, 10, 8, 0, a->pos);
    CHECK(weapon_drop_count == 1);
    weapon_drops_update(gameplay.tick + 4);
    CHECK(weapon_drop_count == 1);
    weapon_drops_update(gameplay.tick + 5);
    CHECK(weapon_drop_count == 0);
    unsigned after = 0;
    for (int i = 0; i < GP_MAX_PICKUPS; i++) after += gameplay.pickups[i].occupied;
    CHECK(after == before + 1);
    actor_drop_weapon(a->id + 1, 0, 0, 10, 8, 0, a->pos);   /* no delay: now (each id is one pickup) */
    CHECK(weapon_drop_count == 0);
    actor_drop_weapon(a->id + 2, 30, 0, 10, 8, 0, a->pos);
    CHECK(weapon_drop_count == 1);
    actor_death_reset(0);   /* a revert: the death never happened */
    CHECK(weapon_drop_count == 0 && corpse_count(&corpse_pool) == 0 && animator_tick == gameplay.tick);
    actor_drop_weapon(a->id + 3, 30, 0, 10, 8, 0, a->pos);
    unsigned pre = 0;
    for (int i = 0; i < GP_MAX_PICKUPS; i++) pre += gameplay.pickups[i].occupied;
    actor_death_reset(1);   /* the BSP unloads: the weapon falls now */
    unsigned post = 0;
    for (int i = 0; i < GP_MAX_PICKUPS; i++) post += gameplay.pickups[i].occupied;
    CHECK(weapon_drop_count == 0 && post == pre + 1);
}

/* body_start serves the player's death too (the next wave): a player body goes to its reserved slot and does not slide (player physics). */
static void player_body_tests(model_t *marine) {
    models = marine; model_count = 1;
    reset_all();
    float pos[3] = { 5.0f, 6.0f, 0.0f }, back[3] = { 1, 0, 0 }, yaw;
    int frames, from_table;
    gameplay.tick = 7;
    int cs = body_start(marine, CORPSE_NO_ACTOR, 1, pos, 0.0f, back, GP_SIDE_BACK, GP_PART_GUT, 1, 0, 1, NULL, &yaw, &frames, &from_table);
    CHECK(cs == CORPSE_PLAYER_SLOT && from_table && frames > 2 && corpse_find_player(&corpse_pool) == cs);
    CHECK(corpse_blend[cs].prev_anim == -1 && corpse_blend[cs].ticks == DEATH_BLEND_TICKS);
    float pos2[3] = { 9.0f, 9.0f, 0.0f };
    int actor_cs = body_start(marine, 77, 0, pos2, 0.0f, back, GP_SIDE_BACK, GP_PART_GUT, 1, 0, 1, NULL, &yaw, &frames, &from_table);
    CHECK(actor_cs >= 0 && actor_cs != CORPSE_PLAYER_SLOT);
    corpse_tick(7 + (uint32_t)frames + 3);
    const corpse_t *p = corpse_get(&corpse_pool, cs), *b = corpse_get(&corpse_pool, actor_cs);
    CHECK(p && b && p->done && b->done);
    CHECK(p->pos[0] == 5.0f && p->pos[1] == 6.0f);   /* no slide */
    CHECK(b->pos[0] > 9.5f);                          /* the marine's h-kill back slides forward by 1.7 wu */
}

/* The fire overlay (units.c:3555 unit_animation_start_overlay_action, 10454 unit_update_animation) over the real a10 DCFA rows. */
static void fire_tests(model_t *marine, graph_t *g, model_t *elite) {
    models = marine; model_count = 1;
    reset_all();
    int slot = spawn(600, marine->tag, GP_MARINE, GP_HUMAN, 0.0f);
    gameplay_actor_t *a = &gameplay.actors[slot];
    a->weapon = WPN_RIFLE;   /* the built-in assault rifle, label "ar": marine rifle ar fire-1 is clip 139, 4 frames, fire-2 140 */
    a->state = GP_IDLE;
    animator_tick = gameplay.tick = 10;
    int16_t clips[ANIM_FIRE_CLIPS];
    CHECK(anim_fire_find(g->fire_blob, g->fire_size, "ar", 2, clips) == 0 && clips[0] == anim_find(&g->set, "stand rifle ar fire-1"));   /* by name: the trimmed a10 graph renumbers (F116: 139 -> 117) */
    actor_fire_start(slot, a);
    actor_fire_t *f = &actor_fire[slot];
    CHECK(f->active && f->id == a->id && f->clip == anim_find(&g->set, "stand rifle ar fire-1") && f->head == f->clip && f->frame == 0 && f->last == 10 && f->action == ANIM_OVERLAY_PRIMARY_RECOIL);
    /* one frame per tick; the 4 frame clip is gone when the counter reaches frame_count - 1 = 3 (it shows frames 0 .. 2) */
    gameplay.tick = 11;
    actor_animate(slot, a, marine, 1);
    animator_tick = 11;   /* sync_actor_models moves the clock on after each frame */
    CHECK(f->active && f->frame == 1);
    gameplay.tick = 12;
    actor_animate(slot, a, marine, 1);
    animator_tick = 12;
    CHECK(f->active && f->frame == 2);
    gameplay.tick = 13;
    actor_animate(slot, a, marine, 1);
    animator_tick = 13;
    CHECK(!f->active);
    /* a frame that spans several ticks counts them from the shot's own tick */
    animator_tick = 20; gameplay.tick = 21;
    actor_fire_start(slot, a);
    CHECK(f->active && f->last == 21);
    gameplay.tick = 24;
    actor_animate(slot, a, marine, 4);   /* the frame spans ticks 20 .. 24, the overlay started at 21: 3 ticks, so it is gone */
    animator_tick = 24;
    CHECK(!f->active);
    /* a new shot restarts a running one (the priority is >=) */
    animator_tick = 30; gameplay.tick = 30;
    actor_fire_start(slot, a);
    gameplay.tick = 32; actor_animate(slot, a, marine, 2);
    animator_tick = 32;
    CHECK(f->active && f->frame == 2);
    actor_fire_start(slot, a);
    CHECK(f->active && f->frame == 0 && f->last == 32);
    /* walking forward: the recoil loops instead of clearing (unit_animation_overlay_action_loops) */
    a->state = GP_MOVE; a->moving = 1;   /* WP7: the locomotion clip follows the throttle (a->moving), not the state */
    animator_tick = 32; gameplay.tick = 33; actor_animate(slot, a, marine, 1);   /* the base switches to the move loop */
    animator_tick = 33;
    CHECK(a->anim.base.looping && actor_unit_state(slot, a) == ANIM_UNIT_MOVE_FRONT);
    gameplay.tick = 53; actor_animate(slot, a, marine, 20);
    animator_tick = 53;
    CHECK(f->active);
    a->state = GP_IDLE; a->moving = 0;
    gameplay.tick = 63; actor_animate(slot, a, marine, 10);   /* standing again: it clears at the end of the running clip */
    animator_tick = 63;
    CHECK(!f->active);
    /* refused: a hard ping (the base is a non-looping clip), dying; unknown label; no row */
    animator_tick = gameplay.tick = 70;
    a->anim.base.looping = 0; a->anim.base.anim = a->anim.base.anim >= 0 ? a->anim.base.anim : 5;
    CHECK(actor_unit_state(slot, a) == ANIM_UNIT_HARD_PING);
    actor_fire_start(slot, a);
    CHECK(!f->active);
    a->anim.base.looping = 1;
    a->state = GP_DEAD;
    CHECK(actor_unit_state(slot, a) == ANIM_UNIT_DYING);
    actor_fire_start(slot, a);
    CHECK(!f->active);
    a->state = GP_IDLE;
    a->weapon = GP_WEAPON_UNKNOWN;
    actor_fire_start(slot, a);
    CHECK(!f->active);
    a->weapon = WPN_RIFLE;
    uint8_t *saved = g->fire_blob;
    g->fire_blob = NULL;   /* a graph with no DCFA row: no behaviour change */
    actor_fire_start(slot, a);
    CHECK(!f->active);
    g->fire_blob = saved;
    actor_fire_start(slot, a);
    CHECK(f->active);
    /* the death clears the overlay (unit_died) and a spawn into the slot starts clean */
    unsigned drop;
    a->state = GP_DEAD; a->death_side = GP_SIDE_BACK; a->death_part = GP_PART_GUT;
    actor_death_start(slot, a, &drop);
    CHECK(!f->active);
    f->active = 1; f->id = a->id;
    actor_set_thresholds(slot, a);
    CHECK(!f->active);
    f->active = 1; f->id = a->id;
    actor_death_reset(0);
    CHECK(!f->active);
    /* a reused slot (another actor id) drops the stale overlay at its next advance */
    reset_all();
    slot = spawn(601, marine->tag, GP_MARINE, GP_HUMAN, 0.0f);
    a = &gameplay.actors[slot];
    a->weapon = WPN_RIFLE;
    animator_tick = gameplay.tick = 5;
    actor_fire_start(slot, a);
    CHECK(actor_fire[slot].active);
    actor_fire[slot].id = a->id + 1;
    gameplay.tick = 6; actor_animate(slot, a, marine, 1);
    CHECK(!actor_fire[slot].active);
    /* the elite has no row for the built-in pistol / rifle labels ("hp", "ar"): nothing changes for it */
    models = elite; model_count = 1;
    reset_all();
    slot = spawn(602, elite->tag, GP_ELITE, GP_COVENANT, 0.0f);
    a = &gameplay.actors[slot];
    a->weapon = WPN_RIFLE;
    actor_fire_start(slot, a);
    CHECK(!actor_fire[slot].active);
}

/* The player's death: the Chief body over the cyborg graph 1393 (player_body_load), the s-kill row, never a hard kill, no slide. */
static void chief_body_tests(model_t *chief, graph_t *g, model_t *decoy) {
    models = chief; model_count = 1;
    reset_all();
    anim_damage_thresholds_t th;
    CHECK(anim_damage_thresholds(&g->damage, 3103, &th) >= 0);
    CHECK(th.hard_death == 0.0f);   /* cyborg hard_death_threshold 0: the player never takes a hard kill (units.c:6583) */
    float pos[3] = { 3.0f, 4.0f, 0.5f }, yaw_out;
    float dir[3] = { 1, 0, 0 };   /* the damage travels along +x: a player facing +x was shot from behind */
    gameplay.tick = 40;
    int frames, from_table;
    unsigned side = gameplay_damage_side(dir, 0.0f);
    CHECK(side == GP_SIDE_BACK);
    gameplay_anim_t from = { (int16_t)chief->idle, 1, 0, 0.0f };
    int cs = body_start(chief, CORPSE_NO_ACTOR, 1, pos, 0.0f, dir, side, GP_PART_GUT, 0, 0, 1, &from, &yaw_out, &frames, &from_table);
    CHECK(cs == CORPSE_PLAYER_SLOT && from_table);
    const corpse_t *c = corpse_get(&corpse_pool, cs);
    CHECK(c && c->is_player && c->start_tick == 40 && c->model_tag == chief->tag);
    if (!c) return;
    CHECK(anim_damage_main(&g->damage, c->clip) == anim_damage_head(&g->damage, ANIM_DAMAGE_SOFT_KILL, GP_SIDE_BACK, ANIM_PART_GUT));
    CHECK(c->clip_frames == anim_frame_count(&g->set, c->clip) && c->clip_frames == (uint16_t)frames);
    CHECK(corpse_blend[cs].prev_anim == chief->idle && corpse_blend[cs].ticks == DEATH_BLEND_TICKS);
    corpse_tick(40 + (uint32_t)frames + 10);
    c = corpse_get(&corpse_pool, cs);
    CHECK(c && c->done && c->pos[0] == 3.0f && c->pos[1] == 4.0f);   /* player physics: the clip does not slide the body */
    CHECK(corpse_hold_time(chief, c, 40 + (uint32_t)frames + 10) == (float)(frames - 2));
    /* the body model is found by its index when the level also places the Chief over another graph */
    static model_t two[2];
    two[0] = *decoy; two[0].tag = chief->tag;   /* a placed Chief: the same tag, another graph */
    two[1] = *chief;
    models = two; model_count = 2;
    player_body = -1;
    CHECK(animated_model(chief->tag) == &two[0]);   /* without the body index the first model of the tag wins, as before */
    player_body = 1;
    CHECK(animated_model(chief->tag) == &two[1]);
    player_body = -1;
}

static void animator_tests(model_t *marine, graph_t *g) {
    models = marine; model_count = 1;
    reset_all();
    int slot = spawn(400, marine->tag, GP_MARINE, GP_HUMAN, 0.0f);
    gameplay_actor_t *a = &gameplay.actors[slot];
    animator_tick = 0;
    a->weapon = GP_NO_WEAPON;
    int idle, move;
    actor_locomotion(a, marine, &idle, &move);
    /* WP7b: the move clip follows the throttle direction (bipeds.c:3597-3625; gameplay.c a->move_dir). The candidate that faces the movement
     * rotated +90 degrees (GP_MOVE_FACE_LEFT) moves to its right: move-right; the one facing -90 degrees moves to its left: move-left. */
    CHECK(marine->move_dir_clip[0] >= 0 && marine->move_dir_clip[1] >= 0 && marine->move_dir_clip[2] >= 0);   /* the a10 marine graph has all three */
    a->moving = 1;
    a->move_dir = GP_MOVE_FRONT; CHECK(actor_move_clip(a, marine) == move && move_dir_state(a->move_dir) == ANIM_UNIT_MOVE_FRONT);
    a->move_dir = GP_MOVE_BACK; CHECK(actor_move_clip(a, marine) == marine->move_dir_clip[0] && actor_move_clip(a, marine) != move);
    CHECK(move_dir_state(a->move_dir) == ANIM_UNIT_MOVE_BACK && actor_unit_state(slot, a) == ANIM_UNIT_MOVE_BACK);
    a->move_dir = GP_MOVE_FACE_LEFT; CHECK(actor_move_clip(a, marine) == marine->move_dir_clip[2] && move_dir_state(a->move_dir) == ANIM_UNIT_MOVE_RIGHT);
    a->move_dir = GP_MOVE_FACE_RIGHT; CHECK(actor_move_clip(a, marine) == marine->move_dir_clip[1] && move_dir_state(a->move_dir) == ANIM_UNIT_MOVE_LEFT);
    {   /* a model without the directional clips keeps move-front */
        model_t bare = *marine;
        for (int d = 0; d < 3; d++) bare.move_dir_clip[d] = -1;
        CHECK(actor_move_clip(a, &bare) == move);
    }
    {   /* the airborne state (bipeds.c:889 airborne_ticks > 3, :2168 biped_update_airborne): a fall of more than 3 ticks plays the class's airborne clip, a shorter one stays a walk */
        model_t air = *marine;
        int air_clip = marine->move_dir_clip[0];
        CHECK(air_clip >= 0 && air_clip != move);
        air.stance_air[WPN_TYPES] = (int16_t)air_clip;
        a->move_dir = GP_MOVE_FRONT; a->state = GP_MOVE; a->moving = 1;
        actor_animate(slot, a, &air, 1);
        CHECK(a->anim.base.anim == move && actor_unit_state(slot, a) == ANIM_UNIT_MOVE_FRONT);
        fall_now = 1;
        actor_animate(slot, a, &air, 3);   /* 3 ticks in the air: a stair step, not a fall */
        CHECK(a->anim.base.anim == move && actor_unit_state(slot, a) == ANIM_UNIT_MOVE_FRONT);
        actor_animate(slot, a, &air, 1);   /* the 4th: _unit_state_airborne */
        CHECK(a->anim.base.anim == air_clip && a->anim.base.looping && a->anim.blend.prev_anim == move && actor_unit_state(slot, a) == ANIM_UNIT_AIRBORNE);
        actor_animate(slot, a, &air, 5);
        CHECK(a->anim.base.anim == air_clip);
        fall_now = 0;
        actor_animate(slot, a, &air, 1);   /* landed: back to the throttle's state */
        CHECK(a->anim.base.anim == move && actor_unit_state(slot, a) == ANIM_UNIT_MOVE_FRONT);
        fall_now = 1;
        actor_animate(slot, a, marine, 10);   /* a graph with no airborne column (a10) keeps its walk pose */
        CHECK(a->anim.base.anim == move && actor_unit_state(slot, a) == ANIM_UNIT_AIRBORNE);   /* the unit state is the engine's even then: the overlay rules follow it */
        fall_now = 0;
        a->moving = 0; a->state = GP_IDLE;
        actor_animate(slot, a, marine, 100);   /* settle on the idle again: the checks below start from a finished blend */
    }
    a->moving = 0; a->move_dir = GP_MOVE_FRONT;
    a->state = GP_IDLE;
    actor_animate(slot, a, marine, 100);
    CHECK(a->anim.base.anim == idle && a->anim.base.looping && !a->anim.blend.count);
    CHECK(a->anim.base.t >= 0.0f && a->anim.base.t < (float)anim_frame_count(&g->set, idle));
    a->state = GP_MOVE; a->moving = 1;
    actor_animate(slot, a, marine, 1);
    CHECK(a->anim.base.anim == move && a->anim.blend.count == STATE_BLEND_TICKS && a->anim.blend.prev_anim == idle);   /* 6 ticks, from the idle pose */
    CHECK(a->anim.blend.index == 0);
    actor_animate(slot, a, marine, 3);
    CHECK(a->anim.blend.index == 3 && a->anim.blend.count == STATE_BLEND_TICKS);
    actor_animate(slot, a, marine, 3);
    CHECK(a->anim.blend.count == 0);
    /* the loop is frame 0 for this clip: whole ticks walk it exactly, as the footsteps' tick-modulo-frames replay assumes */
    float t0 = a->anim.base.t;
    actor_animate(slot, a, marine, 7);
    int frames = anim_frame_count(&g->set, move);
    CHECK(fabsf(fmodf(t0 + 7.0f, (float)frames) - a->anim.base.t) < 1e-3f);

    /* a hard ping from behind: the marine hard pings at any body damage (soft 0, hard 0), the 3 tick blend, back to locomotion at the end */
    animator_tick = gameplay.tick = 200;
    float back[3] = { 1, 0, 0 };
    gameplay_hit_t hit = hit_from(back, GP_PART_CHEST, GP_HIT_BULLET);
    unsigned serial = a->ping_serial;
    gameplay.tick = 202;   /* the ping falls two ticks into a three tick span */
    gameplay_damage_actor_ex(&gameplay, slot, 5.0f, &hit, &world);
    CHECK(events_ping >= 1 && a->ping_serial != serial && a->ping_kind == GP_PING_HARD && a->ping_side == GP_SIDE_BACK);
    gameplay.tick = 203;
    actor_animate(slot, a, marine, 3);
    animator_tick = 203;
    CHECK(!a->anim.base.looping && a->anim.blend.count == PING_BLEND_TICKS && a->anim.blend.prev_anim == move);
    CHECK(anim_damage_main(&g->damage, a->anim.base.anim) == anim_damage_head(&g->damage, ANIM_DAMAGE_HARD_PING, GP_SIDE_BACK, ANIM_PART_CHEST) ||
          anim_damage_main(&g->damage, a->anim.base.anim) == anim_damage_head(&g->damage, ANIM_DAMAGE_HARD_PING, GP_SIDE_FRONT, ANIM_PART_CHEST));
    CHECK(a->anim.blend.index == 1);   /* started at tick 202, one tick of the span after it: the blend ticked once */
    CHECK(a->anim.base.t == 1.0f);
    int ping_frames = anim_frame_count(&g->set, a->anim.base.anim);
    int ping_clip = a->anim.base.anim;
    for (int i = 0; i < ping_frames + 4; i++) { gameplay.tick++; actor_animate(slot, a, marine, 1); animator_tick = gameplay.tick; }
    CHECK(a->anim.base.looping && a->anim.base.anim == move && a->anim.blend.prev_anim == ping_clip);   /* back to the state it desires, 6 tick blend */
    CHECK(a->ping_kind == GP_PING_NONE && a->hard_age == 255);   /* gameplay_ping_finished freed the interrupt gate */
}

static void soft_ping_tests(model_t *elite, graph_t *g) {
    models = elite; model_count = 1;
    reset_all();
    int slot = spawn(500, elite->tag, GP_ELITE, GP_COVENANT, 0.0f);
    gameplay_actor_t *a = &gameplay.actors[slot];
    animator_tick = 0;
    CHECK(a->ping_enabled && a->hard_interrupt == 15);   /* the elite's DCDA row: hard ping interrupt 0.5 s = 15 ticks */
    actor_animate(slot, a, elite, 10);
    float back[3] = { 1, 0, 0 };
    gameplay_hit_t hit = hit_from(back, GP_PART_GUT, GP_HIT_BULLET);
    gameplay.tick = 11;
    gameplay_damage_actor_ex(&gameplay, slot, 10.0f, &hit, &world);   /* the shield holds it: a soft ping */
    CHECK(a->ping_kind == GP_PING_SOFT && a->body_decay_timer == 0 && a->current_body_damage == 0.0f);
    actor_animate(slot, a, elite, 1);
    animator_tick = 11;
    CHECK(a->anim.overlay.anim >= 0 && anim_is_overlay(&g->set, a->anim.overlay.anim) && a->anim.base.looping);
    int clip = a->anim.overlay.anim, frames = anim_frame_count(&g->set, clip);
    for (int i = 0; i < frames + 2 && a->anim.overlay.anim >= 0; i++) { gameplay.tick++; actor_animate(slot, a, elite, 1); animator_tick = gameplay.tick; }
    CHECK(a->anim.overlay.anim < 0);   /* cleared when the counter reached the last frame: frames 0..n-2 showed */
    CHECK(a->ping_kind == GP_PING_NONE && a->soft_age == 255);
}

/* ---- the AI melee swing over the b30 hunter and elite graphs and b30's weapons.bin (units.c:4372 unit_melee_attack_begin, :10501
 * unit_animation_set_state, :10312 the key frame): gameplay.c's real swing, the level glue animating it tick by tick ---- */
static void load_pak(const char *path) {
    FILE *f = fopen(path, "rb");
    assert(f);
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    pak = malloc((size_t)size);
    assert(pak && fread(pak, 1, (size_t)size, f) == (size_t)size);
    fclose(f);
    assert(!memcmp(pak, "DCAP", 4));
    memcpy(&pak_count, pak + 4, 4);
    pak_table = (const uint32_t *)(pak + 8);
}

enum { B30_ELITE_RIFLE = 2526, B30_HUNTER = 2532, B30_SWORD = 2827 };   /* the actv tags of tests/gameplay_test.c melee_ai */
typedef struct {
    const char *name, *label, *head_name, *clip_name;   /* head_name: the DCMC row's clip of the label; clip_name: the permutation the swing plays (the head's, or its next) */
    unsigned kind;
    uint32_t variant;
    float distance;
    int frames, key;   /* the antr clip of the permutation: frame count and key frame index (convert_anims.py bake_melee, gameplay.c melee_def_t / melee_picked) */
    unsigned perm;     /* the permutation gameplay.c draws as the swing begins (GP_EVENT_ACTOR_MELEE target[2]): 0 the chain head, 1 its next */
} melee_case_t;
static const melee_case_t melee_cases[] = {
    { "hunter", "fr", "stand unarmed melee", "stand unarmed melee", GP_HUNTER, B30_HUNTER, 3.5f, 61, 18, 0 },
    { "sword elite", "fb", "stand sword melee%%0", "stand sword melee%%0", GP_ELITE, B30_SWORD, 6.0f, 28, 15, 0 },
    { "rifle elite", "pr", "stand pistol melee", "stand pistol melee", GP_ELITE, B30_ELITE_RIFLE, 1.5f, 40, 20, 0 },
    { "sword elite, permutation 1", "fb", "stand sword melee%%0", "stand sword melee%%1", GP_ELITE, B30_SWORD, 6.0f, 35, 13, 1 },
};

static float melee_trace(void *user, const float from[3], const float to[3], float radius) { (void)user; (void)from; (void)to; (void)radius; return 1.0f; }
static const gameplay_world_t melee_world = { melee_trace, actor_move, on_event, NULL, NULL, NULL, NULL, NULL };
static const float melee_feet[3] = { 0.0f, 0.0f, 0.0f };

static int melee_graph(const char *label, uint32_t *antr) {
    for (uint32_t i = 0; i < pak_count; i++) {
        uint32_t key = pak_table[i * 3];
        int16_t clip;
        if ((key & 0xF0000000u) != ANIM_MELEE_KEY) continue;
        if (anim_melee_find(pak + pak_table[i * 3 + 1], pak_table[i * 3 + 2], label, strlen(label), &clip) == 0 && clip >= 0) { *antr = key & 0x0FFFFFFFu; return 1; }
    }
    return 0;
}
static model_t melee_model(graph_t *g, uint32_t tag) {   /* model_of without the move-front requirement (the hunter's idle has no move sibling) */
    model_t m;
    memset(&m, 0, sizeof m);
    m.tag = tag; m.graph = g; m.rig = (void *)1;
    m.idle = anim_find_idle(&g->set);
    m.move = m.idle >= 0 ? anim_find_related(&g->set, m.idle, "move-front") : -1;
    for (int k = 0; k <= WPN_TYPES; k++) { m.stance_idle[k] = m.stance_move[k] = m.stance_air[k] = m.stance_crouch[k] = -1; for (int d = 0; d < 3; d++) m.stance_dir[k][d] = -1; }
    for (int d = 0; d < 3; d++) m.move_dir_clip[d] = -1;
    return m;
}
static float player_total(void) { return gameplay.player.shield + gameplay.player.health; }

/* An actor of the case, linked to its b30 variant the way populate_actors does, holding its fire. */
static int melee_actor(const melee_case_t *c, uint32_t id) {
    float at[3] = { c->distance, 0.0f, 0.0f };
    int slot = gameplay_spawn(&gameplay, id, 1, 777, (uint8_t)c->kind, GP_COVENANT, at, 3.14159f);
    CHECK(slot >= 0);
    if (slot < 0) return -1;
    gameplay_actor_t *a = &gameplay.actors[slot];
    gameplay_set_actor_variant_tag(&gameplay, slot, c->variant);
    const wpn_variant_t *v = weapon_variant(c->variant);
    a->variant_tag = c->variant;
    a->weapon = GP_WEAPON_UNKNOWN;
    a->ai_trigger = v ? v->ai_trigger : WPN_NO_TRIGGER;
    a->cooldown = 1000;
    actor_set_thresholds(slot, a);
    return slot;
}

/* One swing, `span` ticks per animated frame. span 1 checks every tick. */
static void melee_swing(const melee_case_t *c, unsigned span) {
    uint32_t antr = 0;
    CHECK(melee_graph(c->label, &antr));
    if (!antr) return;
    graph_t g = graph_of(antr);
    model_t model = melee_model(&g, 777);
    models = &model; model_count = 1;
    reset_all();
    events_melee = 0;
    force_perm = (int)c->perm;
    int slot = melee_actor(c, 90);
    if (slot < 0) return;
    gameplay_actor_t *a = &gameplay.actors[slot];
    int clip = anim_find(&g.set, c->clip_name), head = anim_find(&g.set, c->head_name);
    CHECK(clip >= 0 && head >= 0 && anim_frame_count(&g.set, clip) == c->frames);   /* the antr numbers gameplay.c's melee_def_t (melee_picked) were read from */
    int16_t found = -2, next = -2;
    CHECK(anim_melee_find(g.melee_blob, g.melee_size, c->label, strlen(c->label), &found) == 0 && found == head);
    CHECK(anim_melee_next(g.melee_blob, g.melee_size, head, &next) == 0 && (c->perm == 0 || next == clip));   /* the chain: the head's next is the second permutation */
    CHECK(actor_melee_clip(a, &model, c->perm) == clip);   /* the variant's label, through the same link gameplay.c takes its numbers from */
    float total0 = player_total(), max_t = -1.0f;
    uint32_t begin_tick = 0, blow_tick = 0, end_tick = 0;
    unsigned swing_ticks = 0;
    int seen = 0, before_clip = -1;
    animator_tick = gameplay.tick;
    for (unsigned guard = 0; guard < 1200 && !end_tick; guard += span) {
        for (unsigned k = 0; k < span; k++) {
            if (!seen) before_clip = a->anim.base.anim;
            gameplay_update(&gameplay, GP_STEP, melee_feet, &melee_world);
            int sw = a->melee_state == GP_MELEE_SWING;
            if (sw && !seen) { seen = 1; begin_tick = gameplay.tick; }
            if (sw) swing_ticks++;
            if (seen && !sw && !end_tick) end_tick = gameplay.tick;
            if (!blow_tick && player_total() < total0) blow_tick = gameplay.tick;
        }
        actor_animate(slot, a, &model, gameplay.tick - animator_tick);
        animator_tick = gameplay.tick;
        if (actor_swinging(a)) {
            float want = a->melee_age > 0 ? (float)(a->melee_age - 1) : 0.0f;
            CHECK(actor_melee[slot].active && a->anim.base.anim == clip && a->anim.base.t == want && !a->anim.base.looping);
            CHECK(gameplay_actor_melee_perm(a) == c->perm && actor_melee[slot].perm == c->perm && event_perm == c->perm);   /* one draw: gameplay.c's actor, the event, the level's copy */
            CHECK(actor_unit_state(slot, a) == ANIM_UNIT_MELEE_ATTACK);
            if (a->anim.base.t > max_t) max_t = a->anim.base.t;
            if (begin_tick == gameplay.tick - (span - 1) || begin_tick == gameplay.tick) {   /* the span the swing began in */
                unsigned since = gameplay.tick - actor_melee[slot].tick;
                CHECK(a->anim.blend.count == STATE_BLEND_TICKS && a->anim.blend.prev_anim == before_clip && a->anim.blend.index == since);   /* 6 ticks, from the pose it left, counted from the event's own tick */
            }
        }
        if (span == 1 && blow_tick == gameplay.tick) CHECK(a->anim.base.t == (float)c->key && a->anim.base.anim == clip);   /* the key frame is on screen on the tick of the blow */
    }
    CHECK(events_melee == 1 && seen && end_tick && blow_tick);
    CHECK(swing_ticks == (unsigned)c->frames);                       /* gameplay.c times the swing from this clip's frame count */
    CHECK(blow_tick == begin_tick + (uint32_t)c->key + 1);          /* and lands the blow on swing tick key + 1 (begin tick = 0) */
    CHECK(span == 1 ? max_t == (float)(c->frames - 2) : (max_t <= (float)(c->frames - 2) && max_t > (float)(c->frames - 2 - (int)span)));   /* the last frame shown is frame_count - 2, as OpenCE's (a span may skip the last tick's frame) */
    CHECK(!actor_melee[slot].active && a->anim.base.looping && a->anim.blend.prev_anim == clip && a->anim.blend.count == STATE_BLEND_TICKS);   /* back to the desired state, 6 tick blend */
    CHECK(a->anim.base.anim == model.idle || a->anim.base.anim == model.move);
    CHECK(a->melee_state == GP_MELEE_NONE && actor_unit_state(slot, a) != ANIM_UNIT_MELEE_ATTACK);
    force_perm = -1;
}

/* A hard ping in the swing: the ping's clip replaces the swing's, the flag goes without a locomotion restart over the ping; the soft ping overlay does not
 * end the swing. */
static void melee_interrupt(const melee_case_t *c) {
    uint32_t antr = 0;
    CHECK(melee_graph(c->label, &antr));
    graph_t g = graph_of(antr);
    model_t model = melee_model(&g, 777);
    models = &model; model_count = 1;
    reset_all();
    force_perm = (int)c->perm;
    int slot = melee_actor(c, 91);
    gameplay_actor_t *a = &gameplay.actors[slot];
    animator_tick = gameplay.tick;
    for (int i = 0; i < 600 && !(a->melee_state == GP_MELEE_SWING && a->melee_age >= 6); i++) {
        gameplay_update(&gameplay, GP_STEP, melee_feet, &melee_world);
        actor_animate(slot, a, &model, gameplay.tick - animator_tick);
        animator_tick = gameplay.tick;
    }
    CHECK(a->melee_state == GP_MELEE_SWING && actor_melee[slot].active);
    int clip = actor_melee[slot].clip;
    /* a soft ping overlay: the swing goes on */
    a->ping_kind = GP_PING_SOFT; a->ping_side = GP_SIDE_BACK; a->ping_part = GP_PART_CHEST;
    CHECK(actor_swinging(a));
    a->ping_kind = GP_PING_NONE;
    /* the hard ping through gameplay.c's own classifier (the damage chain -> unit_ping_animation, GP_HITF_FORCE_HARD): it writes the record and emits the event
     * (on_event queued it); the swing's gameplay state ends in the tick of the ping (classify_ping) or, in a gameplay.c that leaves it to melee_swing, on the next tick */
    gameplay.tick++;
    float back[3] = { cosf(a->yaw), sinf(a->yaw), 0.0f };   /* the damage travels the way the unit faces: it hits the back */
    gameplay_hit_t hit = hit_from(back, GP_PART_CHEST, GP_HIT_BULLET);
    hit.flags |= GP_HITF_FORCE_HARD;
    gameplay_damage_actor_ex(&gameplay, slot, 1.0f, &hit, &melee_world);
    CHECK(a->ping_kind == GP_PING_HARD && a->ping_side == GP_SIDE_BACK && actor_ping[slot].pending);
    CHECK(!actor_swinging(a) && actor_unit_state(slot, a) == ANIM_UNIT_HARD_PING);
    actor_animate(slot, a, &model, gameplay.tick - animator_tick);
    animator_tick = gameplay.tick;
    int head = anim_damage_head(&g.damage, ANIM_DAMAGE_HARD_PING, GP_SIDE_BACK, GP_PART_CHEST);
    CHECK(head >= 0);
    CHECK(!actor_melee[slot].active);
    CHECK(!a->anim.base.looping && a->anim.base.anim != clip && anim_damage_main(&g.damage, a->anim.base.anim) == head);   /* the ping clip, not locomotion over it */
    CHECK(a->anim.blend.prev_anim == clip && a->anim.blend.count == PING_BLEND_TICKS);                                       /* blended from the swing's pose */
    int ping_clip = a->anim.base.anim;
    gameplay_update(&gameplay, GP_STEP, melee_feet, &melee_world);   /* one more tick: the swing is over whichever of the two ended it */
    CHECK(a->melee_state == GP_MELEE_NONE);
    actor_animate(slot, a, &model, gameplay.tick - animator_tick);
    animator_tick = gameplay.tick;
    CHECK(a->anim.base.anim == ping_clip && !a->anim.base.looping && !actor_melee[slot].active);
    force_perm = -1;
}

/* A hard ping that falls inside a multi-tick frame of a swing: `lead` ticks into a frame of `delta` ticks. The swing ends AT the ping's tick (units.c:6719-6756
 * unit_ping_animation sets the hard_ping state at once; unit_update_animation :10425-10500 then counts every later tick), so the ping clip, its 3 tick blend and its
 * `done` test all run for the (delta - lead) ticks after it. Before the fix actor_melee[slot].active stayed 1 until the second actor_advance had run, which skips the
 * base clip and the blend of a swinging actor: the ping clip lost those ticks and popped (a frame spanning a hard ping always did). */
static void melee_interrupt_span(const melee_case_t *c, unsigned lead, unsigned delta) {
    uint32_t antr = 0;
    CHECK(melee_graph(c->label, &antr));
    graph_t g = graph_of(antr);
    model_t model = melee_model(&g, 777);
    models = &model; model_count = 1;
    reset_all();
    force_perm = (int)c->perm;
    int slot = melee_actor(c, 93);
    gameplay_actor_t *a = &gameplay.actors[slot];
    animator_tick = gameplay.tick;
    for (int i = 0; i < 600 && !(a->melee_state == GP_MELEE_SWING && a->melee_age >= 6); i++) {
        gameplay_update(&gameplay, GP_STEP, melee_feet, &melee_world);
        actor_animate(slot, a, &model, gameplay.tick - animator_tick);
        animator_tick = gameplay.tick;
    }
    CHECK(a->melee_state == GP_MELEE_SWING && actor_melee[slot].active);
    int clip = actor_melee[slot].clip;
    a->ping_kind = GP_PING_HARD; a->ping_side = GP_SIDE_BACK; a->ping_part = GP_PART_CHEST;
    uint32_t start = animator_tick;
    gameplay.tick += delta;                                                       /* one frame of `delta` ticks, the ping on its `lead`th */
    actor_ping[slot].id = a->id; actor_ping[slot].tick = start + lead; actor_ping[slot].pending = 1;
    actor_animate(slot, a, &model, gameplay.tick - animator_tick);
    animator_tick = gameplay.tick;
    unsigned after = delta - lead;
    int ping_clip = a->anim.base.anim;
    if (a->ping_kind == GP_PING_NONE) {
        /* a graph whose hard ping table has no clip for this hit (the hunter's back / chest row): actor_ping_start frees the gate at once and clears the kind, no animation state
         * changes (units.c:6822-6841), and gameplay.c's swing (melee_state is still SWING here) goes on: the swing clip, its flag and its pose stay, nothing returns to locomotion */
        CHECK(anim_damage_head(&g.damage, ANIM_DAMAGE_HARD_PING, GP_SIDE_BACK, GP_PART_CHEST) < 0);
        CHECK(actor_melee[slot].active && ping_clip == clip && !a->anim.base.looping && actor_swinging(a));
        CHECK(fabsf(a->anim.base.t - (float)(a->melee_age > 0 ? a->melee_age - 1 : 0)) < 1.0e-3f);
        gameplay.tick += 1;
        actor_animate(slot, a, &model, gameplay.tick - animator_tick);
        animator_tick = gameplay.tick;
        CHECK(actor_melee[slot].active && a->anim.base.anim == clip);
        force_perm = -1;
        return;
    }
    CHECK(!actor_melee[slot].active && ping_clip != clip && !a->anim.base.looping);   /* the swing flag is gone and the swing's clip with it: the ping clip plays */
    CHECK(anim_frame_count(&g.set, ping_clip) > (int)after + 1);                    /* long enough that the clip is still playing */
    CHECK(fabsf(a->anim.base.t - (float)after) < 1.0e-3f);                          /* it played every tick after its start (it stood at 0.0: the ticks were lost) */
    CHECK(a->anim.blend.prev_anim == clip && a->anim.blend.count == PING_BLEND_TICKS && a->anim.blend.index == after);   /* its blend counted the ticks too */
    CHECK(!a->anim.base.done);
    /* the next frame goes on from there, a tick at a time */
    gameplay.tick += 1;
    actor_animate(slot, a, &model, gameplay.tick - animator_tick);
    animator_tick = gameplay.tick;
    CHECK(!actor_melee[slot].active && a->anim.base.anim == ping_clip && fabsf(a->anim.base.t - (float)(after + 1)) < 1.0e-3f);
    force_perm = -1;
}

/* The weapon overlay: refused in the swing (units.c:3571), allowed after it; and a swing the animator never saw (a restored checkpoint), no clip. */
static void melee_overlay_and_restore(const melee_case_t *c) {
    uint32_t antr = 0;
    CHECK(melee_graph(c->label, &antr));
    graph_t g = graph_of(antr);
    model_t model = melee_model(&g, 777);
    models = &model; model_count = 1;
    reset_all();
    int slot = melee_actor(c, 92);
    gameplay_actor_t *a = &gameplay.actors[slot];
    a->weapon = WPN_PLASMA_RIFLE;   /* label "pr": the elite pistol class has its fire-1 overlay */
    animator_tick = gameplay.tick = 100;
    actor_animate(slot, a, &model, 0);
    a->melee_state = GP_MELEE_SWING; a->melee_age = 10;   /* no event: what a snapshot restore leaves (melee_state is in it, the level side is not) */
    gameplay.tick = 101;
    actor_animate(slot, a, &model, 1);
    int clip = anim_find(&g.set, c->clip_name);
    CHECK(actor_melee[slot].active && a->anim.base.anim == clip && a->anim.base.t == 9.0f);
    CHECK(a->anim.blend.count == STATE_BLEND_TICKS && a->anim.blend.index == 1);   /* started at the frame's first tick */
    animator_tick = 101;
    actor_fire_start(slot, a);
    CHECK(!actor_fire[slot].active);                                                /* units.c:3571: a melee unit starts no weapon overlay */
    a->melee_age = 39;
    gameplay.tick = 102;
    actor_animate(slot, a, &model, 1);
    animator_tick = 102;
    CHECK(a->anim.base.t == (float)(anim_frame_count(&g.set, clip) - 1 < 38 ? anim_frame_count(&g.set, clip) - 1 : 38));   /* a swing that outlasts its clip holds the last frame it has */
    a->melee_state = GP_MELEE_NONE; a->melee_age = 0;
    gameplay.tick = 103;
    actor_animate(slot, a, &model, 1);
    animator_tick = 103;
    CHECK(!actor_melee[slot].active && a->anim.base.looping);
    actor_fire_start(slot, a);
    CHECK(actor_fire[slot].active);
    /* a reused slot (another id) drops a stale swing, and a spawn into it starts clean */
    actor_melee[slot].id = a->id + 5; actor_melee[slot].active = 1; actor_melee[slot].pending = 1;
    gameplay.tick = 104;
    actor_animate(slot, a, &model, 1);
    CHECK(!actor_melee[slot].active && !actor_melee[slot].pending && actor_melee[slot].id == a->id);
    actor_melee[slot].active = 1;
    actor_set_thresholds(slot, a);
    CHECK(!actor_melee[slot].active);
    /* no DCMC row (a map that does not port the clips): the swing is gameplay.c's timer alone and the unit keeps its locomotion pose */
    graph_t bare = g;
    bare.melee_blob = NULL; bare.melee_size = 0;
    model.graph = &bare;
    a->melee_state = GP_MELEE_SWING; a->melee_age = 3;
    gameplay.tick = 105;
    actor_animate(slot, a, &model, 1);
    CHECK(!actor_melee[slot].active && a->anim.base.looping && actor_unit_state(slot, a) == ANIM_UNIT_MELEE_ATTACK);
    model.graph = &g;
    /* the labels of the b30 elite: the pistol class swings "stand pistol melee", the rifle and sword classes "stand sword melee%%0" */
    if (!strcmp(c->label, "pr")) {
        static const char *const pistol[] = { "pr", "hp", "pp", "ne", "PR" }, *const sword[] = { "pb", "c needler", "fb" };
        for (unsigned i = 0; i < sizeof(pistol) / sizeof(pistol[0]); i++) {
            int16_t found = -2;
            CHECK(anim_melee_find(g.melee_blob, g.melee_size, pistol[i], strlen(pistol[i]), &found) == 0 && found == anim_find(&g.set, "stand pistol melee"));
        }
        for (unsigned i = 0; i < sizeof(sword) / sizeof(sword[0]); i++) {
            int16_t found = -2;
            CHECK(anim_melee_find(g.melee_blob, g.melee_size, sword[i], strlen(sword[i]), &found) == 0 && found == anim_find(&g.set, "stand sword melee%%0"));
        }
        int16_t found = -2;
        CHECK(anim_melee_find(g.melee_blob, g.melee_size, "zz", 2, &found) == -1 && anim_melee_find(g.melee_blob, g.melee_size, "", 0, &found) == -1);   /* the elite has no unarmed row */
    }
}

/* A swing the animator never saw (a restored checkpoint: melee_state and melee_perm are in the gameplay_t snapshot, the event is not) plays the permutation the actor
 * holds, both of them (the sword's %%0 and %%1), and a chain the bake cut plays the head. */
static void melee_restore_perm(const melee_case_t *c) {
    uint32_t antr = 0;
    CHECK(melee_graph(c->label, &antr));
    graph_t g = graph_of(antr);
    model_t model = melee_model(&g, 777);
    models = &model; model_count = 1;
    for (unsigned perm = 0; perm < 2; perm++) {
        reset_all();
        int slot = melee_actor(c, 94);
        gameplay_actor_t *a = &gameplay.actors[slot];
        animator_tick = gameplay.tick = 100;
        actor_animate(slot, a, &model, 0);
        a->melee_state = GP_MELEE_SWING; a->melee_age = 10; a->melee_perm = (uint8_t)perm;   /* no event: nothing queued, actor_melee[slot].perm is stale */
        actor_melee[slot].perm = (uint8_t)(1 - perm);
        gameplay.tick = 101;
        actor_animate(slot, a, &model, 1);
        int clip = anim_find(&g.set, perm ? "stand sword melee%%1" : "stand sword melee%%0");
        CHECK(clip >= 0 && gameplay_actor_melee_perm(a) == perm);
        CHECK(actor_melee[slot].active && a->anim.base.anim == clip && a->anim.base.t == 9.0f);
    }
    reset_all();
    int slot = melee_actor(c, 95);
    gameplay_actor_t *a = &gameplay.actors[slot];
    int head = anim_find(&g.set, "stand sword melee%%0");
    CHECK(actor_melee_clip(a, &model, 5) == anim_find(&g.set, "stand sword melee%%1"));   /* %%1 ends the chain: a longer walk stays on the last link */
    CHECK(actor_melee_clip(a, &model, 0) == head);
    graph_t cut = g;   /* a DCMC whose chain rows lost the %%1 link: the head's next is -1, the clip stays the head */
    uint8_t *copy = malloc(g.melee_size);
    CHECK(copy != NULL);
    if (!copy) return;
    memcpy(copy, g.melee_blob, g.melee_size);
    uint16_t labels, chains;
    memcpy(&labels, copy + 4, 2);
    memcpy(&chains, copy + 6, 2);
    for (unsigned i = 0; i < chains; i++) {
        uint8_t *row = copy + 8 + (size_t)labels * 20 + (size_t)i * 12;
        int16_t clip, none = -1;
        memcpy(&clip, row, 2);
        if (clip == head) memcpy(row + 2, &none, 2);
    }
    cut.melee_blob = copy;
    model.graph = &cut;
    CHECK(actor_melee_clip(a, &model, 1) == head);
    model.graph = &g;
    free(copy);
}

/* gameplay.c's own draw (no forced permutation): over many seeds the sword swings both permutations and the level shows the one the event carries, with the
 * numbers gameplay.c times that permutation with. */
static void melee_natural_draw(const melee_case_t *c) {
    uint32_t antr = 0;
    CHECK(melee_graph(c->label, &antr));
    graph_t g = graph_of(antr);
    model_t model = melee_model(&g, 777);
    models = &model; model_count = 1;
    unsigned seen[2] = { 0, 0 };
    for (uint32_t seed = 1; seed <= 48; seed++) {
        reset_seed = seed * 2654435761u + 12345u;   /* small seeds start a xorshift stream with small draws */
        reset_all();
        force_perm = -1;
        events_melee = 0;
        int slot = melee_actor(c, 96);
        gameplay_actor_t *a = &gameplay.actors[slot];
        animator_tick = gameplay.tick;
        unsigned perm = 9, ticks = 0;
        for (int i = 0; i < 1200 && !(events_melee && a->melee_state == GP_MELEE_NONE); i++) {
            gameplay_update(&gameplay, GP_STEP, melee_feet, &melee_world);
            actor_animate(slot, a, &model, gameplay.tick - animator_tick);
            animator_tick = gameplay.tick;
            if (actor_swinging(a)) {
                perm = gameplay_actor_melee_perm(a);
                ticks++;
                CHECK(actor_melee[slot].perm == perm && event_perm == perm);
                CHECK(a->anim.base.anim == anim_find(&g.set, perm ? "stand sword melee%%1" : "stand sword melee%%0"));
            }
        }
        CHECK(events_melee == 1 && perm < 2);
        if (perm < 2) { seen[perm]++; CHECK(ticks == (perm ? 35u : 28u)); }   /* melee_picked's frames: the swing lasts as long as the clip that plays */
    }
    CHECK(seen[0] > 4 && seen[1] > 4);   /* a 0.5 head weight: both are drawn (the cumulative weights 0.5 / 1.0) */
    reset_seed = 7;
    models = NULL; model_count = 0;   /* the model is a local */
}

static void melee_tests(const char *weapons_path) {
    CHECK(weapon_defs_load_file(weapons_path) == 0);
    const wpn_projectile_def_t *defs; const wpn_response_t *resp; unsigned nd, nr;
    weapon_projectile_tables(&defs, &nd, &resp, &nr);
    gameplay_set_projectile_defs(defs, nd, resp, nr);
    gameplay_set_grenade_defs(weapon_grenade(0)->projectile_def, weapon_grenade(1)->projectile_def);
    for (unsigned i = 0; i < sizeof(melee_cases) / sizeof(melee_cases[0]); i++) {
        melee_swing(&melee_cases[i], 1);
        melee_swing(&melee_cases[i], 3);   /* a frame spanning three ticks: the same poses, the blend counted from the event's tick */
    }
    melee_interrupt(&melee_cases[2]);
    for (unsigned i = 0; i < sizeof(melee_cases) / sizeof(melee_cases[0]); i++) {   /* the ping on the first tick of a 3 tick frame, the second of a 3, the first of a 2 */
        melee_interrupt_span(&melee_cases[i], 1, 3);
        melee_interrupt_span(&melee_cases[i], 2, 3);
        melee_interrupt_span(&melee_cases[i], 1, 2);
    }
    melee_overlay_and_restore(&melee_cases[2]);
    melee_restore_perm(&melee_cases[1]);
    melee_natural_draw(&melee_cases[1]);
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 77;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    pak = malloc((size_t)size);
    assert(pak && fread(pak, 1, (size_t)size, f) == (size_t)size);
    fclose(f);
    assert(!memcmp(pak, "DCAP", 4));
    memcpy(&pak_count, pak + 4, 4);
    pak_table = (const uint32_t *)(pak + 8);
    graph_t marine_graph = graph_of(239), elite_graph = graph_of(2438);
    model_t marine = model_of(&marine_graph, 420), elite = model_of(&elite_graph, 2440);
    graph_t chief_graph = graph_of(1393);
    model_t chief = model_of(&chief_graph, 1386);
    kill_tests(&marine, &marine_graph);
    snap_tests();
    scripted_kill_tests(&marine);
    body_tests(&marine, &marine_graph);
    player_body_tests(&marine);
    animator_tests(&marine, &marine_graph);
    soft_ping_tests(&elite, &elite_graph);
    fire_tests(&marine, &marine_graph, &elite);
    chief_body_tests(&chief, &chief_graph, &elite);
    if (argc > 3) {   /* the b30 anims.pak and weapons.bin: the AI melee swing over the real hunter and elite */
        load_pak(argv[2]);
        melee_tests(argv[3]);
    }
    if (fails) return 1;
    puts("actor death: ok");
    if (argc > 3) puts("actor melee: ok");
    return 0;
}
'''


def level_source():
    return (ROOT / "src/level.c").read_text(encoding="utf8")


def has_b30_melee():
    """b30's anims.pak was baked with the DCMC rows (convert_anims.py MELEE_MAPS) and its weapons.bin is built"""
    if not (B30_PAK.exists() and B30_WEAPONS.exists()):
        return False
    data = B30_PAK.read_bytes()
    count = int.from_bytes(data[4:8], "little")
    return any(int.from_bytes(data[8 + 12 * i:12 + 12 * i], "little") & 0xF0000000 == 0x30000000 for i in range(count))


# corpse_tick (sliced from level.c) also runs corpse.c's eviction fade (corpse_pressure); the fade constants and the hero-model test live elsewhere in level.c
# (corpse_never_fades needs the tag names), so the harness carries the same values and no exempt model
CORPSE_FADE_STUBS = """
#define CORPSE_FADE_DELAY 30
#define CORPSE_FADE_TICKS 30
#define CORPSE_PRESSURE_FREE 3
#define CORPSE_PRESSURE_FADING 4
#define PICKUP_DROP_HEIGHT 0.5f   /* level.c F124 (defined near its includes) */
static int corpse_exempt_cb(void *user, const corpse_t *c) { (void)user; (void)c; return 0; }
/* #164 corpse_rotation (copied with the corpse state) draws rotation(yaw) turned by the slot's tilt: level.c's Rz */
static void rotation(float yaw, float pitch, float roll, float *r) {
    (void)pitch; (void)roll;
    const float c = cosf(yaw), s = sinf(yaw);
    r[0] = c; r[1] = -s; r[2] = 0; r[3] = s; r[4] = c; r[5] = 0; r[6] = 0; r[7] = 0; r[8] = 1;
}
"""


def sliced(source, start, end):
    a = source.index(start)
    return source[a:source.index(end, a)]


class ActorDeathWiring(unittest.TestCase):
    """Text-level wiring of the M4 pieces in level.c (what a host harness cannot call)."""

    def test_no_fixed_second_dying_time_left(self):
        source = level_source()
        self.assertNotRegex(source, r"death_age\s*>\s*1\b")
        self.assertIn("gameplay_actor_death_done(&gameplay.actors[k])", source)    # populate_actors suspends by the actor's own clip length
        self.assertIn("gameplay_actor_death_done(a)", source)                      # sync_actor_models

    def test_sync_does_not_phase_by_the_global_tick(self):
        source = level_source()
        body = re.search(r"^static void sync_actor_models\(void\) \{.*?^\}", source, re.M | re.S).group()
        self.assertNotRegex(body, r"gameplay\.tick\s*%")
        self.assertNotIn("anim.t=frames", body)
        self.assertIn("actor_animate(i,a,mm,delta)", body)
        self.assertIn("corpse_tick(now)", body)
        self.assertIn("weapon_drops_update(now)", body)

    def test_actor_and_body_placements_skip_the_shared_animator(self):
        source = level_source()
        body = re.search(r"^static void update_placement_anims\(float dt\) \{.*?^\}", source, re.M | re.S).group()
        self.assertIn("pl->actor >= 0 || pl->corpse", body)
        draw = re.search(r"^static void draw_models\(int translucent\) \{.*?^\}", source, re.M | re.S).group()
        self.assertIn("pose_corpse(", draw)
        self.assertIn("pose_actor(", draw)
        self.assertIn("corpse_mark_visible(&corpse_pool, pl->corpse - 1, corpse_frame)", draw)
        self.assertIn("pl->corpse ||", draw)   # no MODEL_ANIM_FAR bind pose for a body

    def test_every_spawn_and_every_reset_goes_through_the_new_state(self):
        source = level_source()
        populate = re.search(r"^static void populate_actors\(void\) \{.*?^\}", source, re.M | re.S).group()
        self.assertIn("actor_set_thresholds(slot,a)", populate)
        for name in ("restore_checkpoint", "campaign_begin_state"):
            body = re.search(r"^static [^\n]*\b" + name + r"\([^\n]*\) \{.*?^\}", source, re.M | re.S).group()
            self.assertIn("actor_death_reset(0)", body, name)
        unload = re.search(r"^static void unload_models\(void\) \{.*?^\}", source, re.M | re.S).group()
        self.assertIn("actor_death_reset(1)", unload)
        self.assertIn("free(graphs[i].damage_blob)", unload)

    def test_melee_and_scripted_kills(self):
        source = level_source()
        self.assertIn("gameplay_melee(&gameplay,cam,dir,m,scale,&combat_world)", source)   # the player's melee fan, GP_HIT_MELEE inside gameplay.c
        self.assertIn("weapon_melee_begin(&weapon,zoom_level>=0)", source)
        events = re.search(r"^static int campaign_events\(float dt\) \{.*?^\}", source, re.M | re.S).group()
        # CAMP_KILL is a scripted kill (NULL hit context: SCRIPTED, BACK, no facing snap) through the REAL combat world, so GP_EVENT_ACTOR_DEAD
        # reaches combat_event: the corpse, the death clip and the weapon drop (units.c unit_kill -> unit_died). Not the NULL world.
        self.assertIn("gameplay_damage_actor(&gameplay,i,10000,&combat_world)", events)
        self.assertNotIn("gameplay_damage_actor(&gameplay,i,10000,NULL)", events)
        ai_frame = re.search(r"^static void ai_frame\(float dt\) \{.*?^\}", source, re.M | re.S).group()
        self.assertIn("ai_trace,&combat_world,ai_body_trace,level_board_dest}", ai_frame)   # AI_ATOM_DIE: the same world through ai_world_t.combat; WP7: and the body sweep for the steering
        ai = (ROOT / "src/ai.c").read_text(encoding="utf8")
        self.assertIn("gameplay_damage_actor(g, slot, 1.0e6f, w ? w->combat : NULL)", ai)

    def test_combat_event_starts_the_death_and_defers_the_drop(self):
        source = level_source()
        body = re.search(r"^static void combat_event\(.*?^\}", source, re.M | re.S).group()
        self.assertIn("actor_death_start(dead_slot,dead,&drop_delay)", body)
        self.assertIn("actor_drop_weapon(id,drop_delay,", body)
        self.assertNotIn("gameplay_spawn_weapon_pickup(", body)
        self.assertIn("GP_EVENT_ACTOR_PING", body)

    def test_footsteps_follow_the_animator(self):
        source = level_source()
        body = re.search(r"^static void actor_footsteps\(void\) \{.*?^\}", source, re.M | re.S).group()
        self.assertIn("a->anim.base.anim!=move", body)


@unittest.skipUnless(PAK.exists(), "assets_build/a10/anims.pak not built")
class ActorDeathHarness(unittest.TestCase):
    def test_level_m4_block_over_the_real_marine_and_elite_graphs(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc not installed")
        source = level_source()
        graph = re.search(r"^typedef struct graph \{.*?\} graph_t;", source, re.M | re.S)
        self.assertIsNotNone(graph)
        harness = HARNESS % {
            "graph_typedef": graph.group(),
            "rider_decls": sliced(source, "#define VEHICLE_RIDER_ROWS 64", "static vehicle_rider_row_t vehicle_rider_rows[") + RIDER_STUBS,
            "corpse_state": sliced(source, "static corpse_pool_t corpse_pool;", "static uint32_t corpse_frame;") + "static uint32_t corpse_frame;" + CORPSE_FADE_STUBS,
            "blend_block": sliced(source, "#define DEATH_BLEND_TICKS", "static void pose_corpse("),
            "custom_shared": sliced(source, "/* Scripted custom animations and permutations (hs custom_animation", "/* The tinted additive shaders of the actor build_ctx draws next"),
            "m4_block": CHAIR_STUBS + sliced(source, "#define PING_BLEND_TICKS", "/* gameplay.c voice events to src/aivox.c"),
        }
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "actor_death.c"
            exe = Path(tmp) / "actor_death.exe"
            src.write_text(harness, encoding="utf8")
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Wno-unused-function", "-Wno-unused-const-variable", "-Werror", "-Dmemalign(a,n)=malloc(n)",   # level_dive_ops (fc9152ea) rides in the copied block, the harness does not register it
                            "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(src),
                            *[str(ROOT / "src" / name) for name in ("anim.c", "campaign.c", "corpse.c", "gameplay.c", "sndclass.c", "weapon.c", "collision.c")],
                            str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"),
                            "-lm", "-o", str(exe)], check=True)
            args = [str(exe), str(PAK)]
            if has_b30_melee():
                args += [str(B30_PAK), str(B30_WEAPONS)]
            run = subprocess.run(args, capture_output=True, text=True, cwd=ROOT)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("actor death: ok", run.stdout)
        if has_b30_melee():
            self.assertIn("actor melee: ok", run.stdout)


if __name__ == "__main__":
    unittest.main()
