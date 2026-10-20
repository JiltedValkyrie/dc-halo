"""M4 in src/level.c: the persistent actor animator, pings, deaths, bodies and deferred weapon drops, run on the host.

level.c needs KOS and the PVR, so this copies the real M4 block out of it (from `#define STATE_BLEND_TICKS` to the voice events, the
DEATH_BLEND_TICKS block with corpse_hold_time, the graph_t typedef and the corpse state) into a small harness and runs it over the real
a10 marine and elite graphs (assets_build/a10/anims.pak, skipped when missing), gameplay.c, corpse.c and anim.c. What the pure
selection and wiring tests in gameplay_test.c / anim_test.c / corpse_test.c cannot see is here: the glue that reads the kill record,
picks the clip, snaps the facing, starts the body, blends and returns a hard ping to locomotion, and queues the weapon drop.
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

HARNESS = r'''
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "anim.h"
#include "corpse.h"
#include "gameplay.h"
#include "weapon.h"

%(graph_typedef)s
typedef struct { uint32_t tag; graph_t *graph; void *rig; int idle, move; int16_t stance_idle[WPN_TYPES + 1], stance_move[WPN_TYPES + 1]; int16_t move_dir_clip[3], stance_dir[WPN_TYPES + 1][3]; } model_t;
static gameplay_t gameplay;
static model_t *models;
static uint32_t model_count;
static int actor_move(void *user, float pos[3], const float delta[3]) { (void)user; for (int k = 0; k < 2; k++) pos[k] += delta[k]; return 0; }

%(corpse_state)s
%(blend_block)s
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
    return g;
}
static model_t model_of(graph_t *g, uint32_t tag) {
    model_t m;
    memset(&m, 0, sizeof m);
    m.tag = tag; m.graph = g; m.rig = (void *)1;
    m.idle = anim_find_idle(&g->set);
    m.move = anim_find_related(&g->set, m.idle, "move-front");
    for (int k = 0; k <= WPN_TYPES; k++) { m.stance_idle[k] = m.stance_move[k] = -1; for (int d = 0; d < 3; d++) m.stance_dir[k][d] = -1; }
    for (int d = 0; d < 3; d++) m.move_dir_clip[d] = anim_find_related(&g->set, m.idle, d == 0 ? "move-back" : d == 1 ? "move-left" : "move-right");
    assert(m.idle >= 0 && m.move >= 0);
    return m;
}

static unsigned events_dead, events_ping, last_drop_delay;
static void on_event(void *user, unsigned kind, uint32_t id, const float pos[3], const float target[3]) {
    (void)user; (void)pos; (void)target;
    int slot = -1;
    for (int i = 0; i < GP_MAX_ACTORS; i++) if (gameplay.actors[i].occupied && gameplay.actors[i].id == id) slot = i;
    if (slot < 0) return;
    if (kind == GP_EVENT_ACTOR_DEAD) { events_dead++; actor_death_start(slot, &gameplay.actors[slot], &last_drop_delay); }
    if (kind == GP_EVENT_ACTOR_PING) { events_ping++; actor_ping[slot].id = id; actor_ping[slot].tick = gameplay.tick; actor_ping[slot].pending = 1; }
}
static const gameplay_world_t world = { NULL, NULL, on_event, NULL, NULL, NULL, NULL, NULL };

static int spawn(uint32_t id, uint32_t model, unsigned kind, unsigned faction, float yaw) {
    float pos[3] = { 10.0f, 20.0f, 1.0f };
    int slot = gameplay_spawn(&gameplay, id, 1, model, (uint8_t)kind, (uint8_t)faction, pos, yaw);
    assert(slot >= 0);
    actor_set_thresholds(slot, &gameplay.actors[slot]);
    return slot;
}
static void reset_all(void) {
    gameplay_init(&gameplay, 1, 7);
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
        CHECK(after == sides[s] || after == GP_SIDE_FRONT);   /* FRONT: the clip is the front entry's chain (units.c:6867) */
        CHECK(fabsf(c->yaw - a->yaw) < 1e-6f && fabs(c->pos[0] - 10.0f) < 1e-6 && fabs(c->pos[1] - 20.0f) < 1e-6);
        CHECK(corpse_blend[cs].prev_anim == a->anim.base.anim);   /* the pose it blends from: the actor's base clip (never synced here: -1) */
        CHECK(last_drop_delay >= 1);   /* units.c:6817: drawn from the table clip's frames */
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
    CHECK(snapped_yaw(1.25f, none, GP_SIDE_LEFT) == 1.25f);   /* no 2D direction: no alignment (units.c:6913 needs direction_valid) */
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
    /* the pose: frame 0 at the start, then the clip's second to last frame forever (units.c:10351-10391) */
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

/* The fire overlay (units.c:3517 unit_animation_start_overlay_action, 10454 unit_update_animation) over the real a10 DCFA rows. */
static void fire_tests(model_t *marine, graph_t *g, model_t *elite) {
    models = marine; model_count = 1;
    reset_all();
    int slot = spawn(600, marine->tag, GP_MARINE, GP_HUMAN, 0.0f);
    gameplay_actor_t *a = &gameplay.actors[slot];
    a->weapon = WPN_RIFLE;   /* the built-in assault rifle, label "ar": marine rifle ar fire-1 is clip 139, 4 frames, fire-2 140 */
    a->state = GP_IDLE;
    animator_tick = gameplay.tick = 10;
    int16_t clips[ANIM_FIRE_CLIPS];
    CHECK(anim_fire_find(g->fire_blob, g->fire_size, "ar", 2, clips) == 0 && clips[0] == 139);
    actor_fire_start(slot, a);
    actor_fire_t *f = &actor_fire[slot];
    CHECK(f->active && f->id == a->id && f->clip == 139 && f->head == 139 && f->frame == 0 && f->last == 10 && f->action == ANIM_OVERLAY_PRIMARY_RECOIL);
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
    CHECK(a->anim.base.looping && actor_unit_state(a) == ANIM_UNIT_MOVE_FRONT);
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
    CHECK(actor_unit_state(a) == ANIM_UNIT_HARD_PING);
    actor_fire_start(slot, a);
    CHECK(!f->active);
    a->anim.base.looping = 1;
    a->state = GP_DEAD;
    CHECK(actor_unit_state(a) == ANIM_UNIT_DYING);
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
    CHECK(th.hard_death == 0.0f);   /* cyborg hard_death_threshold 0: the player never takes a hard kill (units.c:6547) */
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
    /* WP7b: the move clip follows the throttle direction (bipeds.c:3607-3635; gameplay.c a->move_dir). The candidate that faces the movement
     * rotated +90 degrees (GP_MOVE_FACE_LEFT) moves to its right: move-right; the one facing -90 degrees moves to its left: move-left. */
    CHECK(marine->move_dir_clip[0] >= 0 && marine->move_dir_clip[1] >= 0 && marine->move_dir_clip[2] >= 0);   /* the a10 marine graph has all three */
    a->moving = 1;
    a->move_dir = GP_MOVE_FRONT; CHECK(actor_move_clip(a, marine) == move && move_dir_state(a->move_dir) == ANIM_UNIT_MOVE_FRONT);
    a->move_dir = GP_MOVE_BACK; CHECK(actor_move_clip(a, marine) == marine->move_dir_clip[0] && actor_move_clip(a, marine) != move);
    CHECK(move_dir_state(a->move_dir) == ANIM_UNIT_MOVE_BACK && actor_unit_state(a) == ANIM_UNIT_MOVE_BACK);
    a->move_dir = GP_MOVE_FACE_LEFT; CHECK(actor_move_clip(a, marine) == marine->move_dir_clip[2] && move_dir_state(a->move_dir) == ANIM_UNIT_MOVE_RIGHT);
    a->move_dir = GP_MOVE_FACE_RIGHT; CHECK(actor_move_clip(a, marine) == marine->move_dir_clip[1] && move_dir_state(a->move_dir) == ANIM_UNIT_MOVE_LEFT);
    {   /* a model without the directional clips keeps move-front */
        model_t bare = *marine;
        for (int d = 0; d < 3; d++) bare.move_dir_clip[d] = -1;
        CHECK(actor_move_clip(a, &bare) == move);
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
    if (fails) return 1;
    puts("actor death: ok");
    return 0;
}
'''


def level_source():
    return (ROOT / "src/level.c").read_text(encoding="utf8")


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
        self.assertIn("gameplay_melee(&gameplay,cam,fwd_axis,m,scale,&combat_world)", source)   # the player's melee fan, GP_HIT_MELEE inside gameplay.c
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
            "corpse_state": sliced(source, "static corpse_pool_t corpse_pool;", "static uint32_t corpse_frame;") + "static uint32_t corpse_frame;",
            "blend_block": sliced(source, "#define DEATH_BLEND_TICKS", "static void pose_corpse("),
            "m4_block": sliced(source, "#define PING_BLEND_TICKS", "/* gameplay.c voice events to src/aivox.c"),
        }
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "actor_death.c"
            exe = Path(tmp) / "actor_death.exe"
            src.write_text(harness, encoding="utf8")
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Wno-unused-function", "-Werror", "-Dmemalign(a,n)=malloc(n)",
                            "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"), str(src),
                            *[str(ROOT / "src" / name) for name in ("anim.c", "corpse.c", "gameplay.c", "weapon.c", "collision.c")],
                            str(ROOT / "third_party/sh4zam/source/sw/shz_xmtrx_sw.c"),
                            "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe), str(PAK)], capture_output=True, text=True, cwd=ROOT)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("actor death: ok", run.stdout)


if __name__ == "__main__":
    unittest.main()
