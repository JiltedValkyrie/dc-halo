"""Work item B (a30 things that did not spawn): placed-dead bodies, script-created scenery in the .pl, object_destroy of an ai_actors element.

* The level.c placed-body block (bodies.bin rows -> corpse pool) runs on the host over the REAL a30 marine and pilot graphs (assets_build/a30/anims.pak).
* The converter half: placed_bodies.py with synthetic data, the a30 package outputs (bodies.bin, objects.bin, runtime_audit.json, the .pl) when built.
* Text wiring of src/level.c and build_map.py that a host harness cannot call.

Every built-asset test skips (never passes) without assets_build/a30.
"""
import json
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import numpy as np
import campaign_maps
import placed_bodies as pb

A30 = ROOT / "assets_build/a30"
PAK = A30 / "anims.pak"
BODIES = A30 / "campaign/bodies.bin"
NONE = 0xFFFFFFFF

HARNESS = r'''
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "anim.h"
#include "campaign.h"
#include "collision.h"   /* #164 corpse_ground_tilt */
#include "finite_f32.h"   /* corpse_ground_tilt's NaN guard (F-B10-CORPSE-TILT-NAN) */
#include "corpse.h"
#include "gameplay.h"
#define NONE 0xFFFFFFFFu

%(graph_typedef)s
typedef struct { uint32_t tag; graph_t *graph; void *rig; } model_t;
static gameplay_t gameplay;
static campaign_t campaign;
static model_t *models;
static uint32_t model_count;
%(corpse_state)s
/* #164 corpse_rotation (copied with the corpse state) draws rotation(yaw) turned by the slot's tilt: level.c's Rz (no BSP here: coll_loaded() 0, every body upright) */
static void rotation(float yaw, float pitch, float roll, float *r) {
    (void)pitch; (void)roll;
    const float c = cosf(yaw), s = sinf(yaw);
    r[0] = c; r[1] = -s; r[2] = 0; r[3] = s; r[4] = c; r[5] = 0; r[6] = 0; r[7] = 0; r[8] = 1;
}
%(placed_state)s
%(placed_block)s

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
    assert(blob && anim_set_init(&g.set, blob, size) == 0);
    g.tag = antr; g.blob = blob;
    if (damage && anim_damage_init(&g.damage, damage, dsize, g.set.anim_count) == 0) { g.damage_blob = damage; g.has_damage = 1; }
    return g;
}
static void set_object(uint32_t name, int alive) {
    campaign.state.object_touched[name >> 5] |= 1u << (name & 31);
    if (alive) campaign.state.object_alive[name >> 5] |= 1u << (name & 31);
    else campaign.state.object_alive[name >> 5] &= ~(1u << (name & 31));
}
static placed_body_row_t row_of(int32_t name, uint32_t model_tag, uint32_t bsp, float x, float y, float yaw, uint32_t flags, uint32_t graph, const char *pose) {
    placed_body_row_t r;
    memset(&r, 0, sizeof r);
    r.name = name; r.model_tag = model_tag; r.bsp = bsp; r.pos[0] = x; r.pos[1] = y; r.pos[2] = 60.0f; r.yaw = yaw; r.flags = flags; r.graph = graph;
    strncpy(r.pose, pose, sizeof r.pose - 1);
    return r;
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
    graph_t marine_graph = graph_of(%(marine_antr)d), pilot_graph = graph_of(1305), no_damage = pilot_graph;
    CHECK(marine_graph.has_damage && !pilot_graph.has_damage);
    model_t table[3] = { { 347, &marine_graph, (void *)1 }, { 1299, &pilot_graph, (void *)1 }, { 5000, &no_damage, (void *)1 } };
    models = table; model_count = 3;
    corpse_init(&corpse_pool);
    campaign.storage = (void *)1;

    /* rows: an automatic marine, the pilot (custom death_pose of his own graph), a marine whose custom graph is not his own (antr 2828),
     * a script created marine, a model without a kill row and without the named clip */
    placed_body_row_t rows[5] = {
        row_of(-1, 347, 0, 10.0f, 20.0f, 0.5f, 0, NONE, ""),
        row_of(53, 1299, 0, 11.0f, 21.0f, -1.42f, 2, 1305, "death_pose"),
        row_of(56, 347, 0, 12.0f, 22.0f, 2.5f, 2, 2828, "death_pose_1"),
        row_of(58, 347, 0, 13.0f, 23.0f, 0.0f, PLACED_BODY_NOT_AUTOMATIC, NONE, ""),
        row_of(60, 5000, 0, 14.0f, 24.0f, 0.0f, 0, 1305, "no_such_clip"),
    };
    placed_body_rows = rows; placed_body_count = 5;
    placed_resident_count = 5;
    for (unsigned i = 0; i < 5; i++) placed_resident[i] = (placed_resident_t){ (uint16_t)(i == 1 ? 1 : i == 4 ? 2 : 0), (uint16_t)i };
    gameplay.tick = 123;

    int head = anim_damage_head(&marine_graph.damage, ANIM_DAMAGE_SOFT_KILL, ANIM_DAMAGE_BACK, ANIM_PART_GUT);
    CHECK(head >= 0);
    placed_bodies_sync(1);
    CHECK(corpse_count_actors(&corpse_pool) == 3);   /* automatic marine, pilot, marine with a foreign custom graph; the script created one waits, the last has no clip */
    int a = corpse_find_by_actor(&corpse_pool, PLACED_BODY_ACTOR_ID | 0), p = corpse_find_by_actor(&corpse_pool, PLACED_BODY_ACTOR_ID | 1);
    int c2 = corpse_find_by_actor(&corpse_pool, PLACED_BODY_ACTOR_ID | 2);
    CHECK(a >= 0 && p >= 0 && c2 >= 0 && corpse_find_by_actor(&corpse_pool, PLACED_BODY_ACTOR_ID | 3) < 0 && corpse_find_by_actor(&corpse_pool, PLACED_BODY_ACTOR_ID | 4) < 0);
    if (a < 0 || p < 0 || c2 < 0) return 1;
    const corpse_t *body = corpse_get(&corpse_pool, a);
    CHECK(body->placed && body->done && !body->is_player && body->model_tag == 347 && body->start_tick == 123);
    CHECK(anim_damage_main(&marine_graph.damage, body->clip) == head);                          /* the soft kill row, direction back, part gut (units.c:4782) */
    CHECK(body->clip_frames == anim_frame_count(&marine_graph.set, body->clip) && body->clip_frames > 4);
    CHECK(corpse_pose_time(body, 0) == (float)(body->clip_frames - 4) && corpse_pose_time(body, 99999) == (float)(body->clip_frames - 4));   /* MAX(0, frames - 4) */
    CHECK(body->pos[0] == 10.0f && body->pos[1] == 20.0f && body->pos[2] == 60.0f && body->yaw == 0.5f);
    CHECK(corpse_blend[a].prev_anim == -1 && corpse_blend[a].ticks == 0 && !corpse_vis[a].valid);
    body = corpse_get(&corpse_pool, p);                                                         /* the pilot: his own graph's death_pose, one frame */
    CHECK(body->clip == anim_find(&pilot_graph.set, "death_pose") && body->clip_frames == 1 && corpse_pose_time(body, 5) == 0.0f && body->placed);
    CHECK(body->yaw == -1.42f);
    body = corpse_get(&corpse_pool, c2);                                                        /* a custom graph the model does not have: the kill row */
    CHECK(anim_damage_main(&marine_graph.damage, body->clip) == head);

    /* the permutation is the placement's, not the stream: the same on a rebuild, and the gameplay random stream is untouched */
    uint32_t rng_before = gameplay.rng;
    int clip_before = corpse_get(&corpse_pool, a)->clip;
    corpse_clear(&corpse_pool); placed_bodies_reset();
    placed_bodies_sync(1);
    CHECK(gameplay.rng == rng_before && corpse_get(&corpse_pool, corpse_find_by_actor(&corpse_pool, PLACED_BODY_ACTOR_ID | 0))->clip == clip_before);
    CHECK(corpse_count_actors(&corpse_pool) == 3);

    /* sync is idempotent: no second body, the slot is kept */
    int slot_before = corpse_find_by_actor(&corpse_pool, PLACED_BODY_ACTOR_ID | 0);
    placed_bodies_sync(1); placed_bodies_sync(1);
    CHECK(corpse_count_actors(&corpse_pool) == 3 && corpse_find_by_actor(&corpse_pool, PLACED_BODY_ACTOR_ID | 0) == slot_before);

    /* object_create makes the script created body (campaign_object_alive), object_destroy removes it, and so for an automatic named one */
    set_object(58, 1);
    placed_bodies_sync(1);
    CHECK(corpse_count_actors(&corpse_pool) == 4 && corpse_find_by_actor(&corpse_pool, PLACED_BODY_ACTOR_ID | 3) >= 0);
    set_object(58, 0);
    placed_bodies_sync(1);
    CHECK(corpse_count_actors(&corpse_pool) == 3 && corpse_find_by_actor(&corpse_pool, PLACED_BODY_ACTOR_ID | 3) < 0);
    set_object(56, 0);                                                                          /* a named automatic body that a script destroyed */
    placed_bodies_sync(1);
    CHECK(corpse_find_by_actor(&corpse_pool, PLACED_BODY_ACTOR_ID | 2) < 0 && corpse_count_actors(&corpse_pool) == 2);
    set_object(56, 1);                                                                          /* ... and a later object_create brings it back */
    placed_bodies_sync(1);
    CHECK(corpse_find_by_actor(&corpse_pool, PLACED_BODY_ACTOR_ID | 2) >= 0);

    /* a checkpoint restore empties the pool (actor_death_reset) and the sync brings every body that should exist back */
    corpse_clear(&corpse_pool); placed_bodies_reset();
    placed_bodies_sync(1);
    CHECK(corpse_count_actors(&corpse_pool) == 3);

    /* an ordinary death body never touches the placed ones while a slot is free, and evicts one of its own kind first */
    for (uint32_t i = 0; i < 10; i++) {
        corpse_spawn_t s;
        memset(&s, 0, sizeof s);
        s.model_tag = 347; s.actor_id = 100 + i; s.clip = 0; s.clip_frames = 40; s.start_tick = 130;
        CHECK(corpse_add(&corpse_pool, &s, 1000 + i) >= 0);
    }
    CHECK(corpse_count_actors(&corpse_pool) == 13);
    for (unsigned i = 0; i < 3; i++) CHECK(corpse_find_by_actor(&corpse_pool, PLACED_BODY_ACTOR_ID | i) >= 0);
    for (uint32_t i = 10; i < 40; i++) {                                                        /* a long fight: only ordinary bodies are replaced */
        corpse_spawn_t s;
        memset(&s, 0, sizeof s);
        s.model_tag = 347; s.actor_id = 100 + i; s.clip = 0; s.clip_frames = 40; s.start_tick = 130;
        corpse_add(&corpse_pool, &s, 1000 + i);
    }
    for (unsigned i = 0; i < 3; i++) CHECK(corpse_find_by_actor(&corpse_pool, PLACED_BODY_ACTOR_ID | i) >= 0);

    /* MAP_STARTS P5a, c10's bsp_biped_recycler: 24 resident bodies (swamp A and the rest), one object event per body in scenario-name order (destroy "biped", then create "bsp0_biped"),
     * the ordered pass once the events are quiet: the standing set is the nearest bodies of the complete set, whatever the event order, and the same after a checkpoint restore */
    {
        placed_body_row_t many[24];
        for (unsigned i = 0; i < 24; i++) {   /* name 100 + i; distance from the eye scrambled against the name order: i * 7 mod 24 */
            many[i] = row_of((int32_t)(100 + i), 347, 0, 1.0f + (float)((i * 7) %% 24), 0.0f, 0.0f, PLACED_BODY_NOT_AUTOMATIC, NONE, "");
        }
        placed_body_rows = many; placed_body_count = 24;
        placed_resident_count = 24;
        table[2].graph = &no_damage;
        for (unsigned i = 0; i < 24; i++) placed_resident[i] = (placed_resident_t){ 0, (uint16_t)i };
        cam[0] = cam[1] = cam[2] = 0.0f;
        const unsigned cap = CORPSE_ACTOR_SLOTS - CORPSE_ACTOR_RESERVE;
        unsigned nearest[24];   /* the cap nearest by construction: distance rank r has x = 1 + r, i.e. i * 7 mod 24 == r */
        for (unsigned i = 0; i < 24; i++) nearest[i] = (i * 7) %% 24 < cap;
        for (int pass = 0; pass < 3; pass++) {
            corpse_clear(&corpse_pool); placed_bodies_reset();
            for (unsigned i = 0; i < 24; i++) set_object((uint32_t)(100 + i), 0);   /* nothing created yet (the recycler's destroy) */
            placed_bodies_sync(0);
            CHECK(corpse_count_actors(&corpse_pool) == 0);
            for (unsigned k = 0; k < 24; k++) {   /* one create event per body: name order, reversed, interleaved */
                unsigned i = pass == 0 ? k : pass == 1 ? 23 - k : (k * 5) %% 24;
                set_object((uint32_t)(100 + i), 1);
                placed_bodies_sync(0);
                CHECK(corpse_count_actors(&corpse_pool) == 0);   /* nothing is tried per event */
                placed_bodies_tick();                            /* the frames between two events are fewer than the settle count */
            }
            for (unsigned f = 0; f < PLACED_SETTLE_FRAMES + 2; f++) placed_bodies_tick();
            CHECK(corpse_count_actors(&corpse_pool) == (int)cap);
            for (unsigned i = 0; i < 24; i++) CHECK((corpse_find_by_actor(&corpse_pool, PLACED_BODY_ACTOR_ID | i) >= 0) == (nearest[i] != 0));
            /* a checkpoint restore: the pool is emptied, the whole set is known, the same nearest bodies stand at once */
            corpse_clear(&corpse_pool); placed_bodies_reset();
            placed_bodies_sync(1);
            for (unsigned i = 0; i < 24; i++) CHECK((corpse_find_by_actor(&corpse_pool, PLACED_BODY_ACTOR_ID | i) >= 0) == (nearest[i] != 0));
            /* the recycler destroys and creates again (a BSP change and back): the same set */
            for (unsigned i = 0; i < 24; i++) set_object((uint32_t)(100 + i), 0);
            placed_bodies_sync(0);
            CHECK(corpse_count_actors(&corpse_pool) == 0);
            for (unsigned k = 0; k < 24; k++) { set_object((uint32_t)(100 + (23 - k + pass) %% 24), 1); placed_bodies_sync(0); }
            for (unsigned f = 0; f < PLACED_SETTLE_FRAMES + 2; f++) placed_bodies_tick();
            for (unsigned i = 0; i < 24; i++) CHECK((corpse_find_by_actor(&corpse_pool, PLACED_BODY_ACTOR_ID | i) >= 0) == (nearest[i] != 0));
        }
        placed_resident_count = 0;
    }

    /* a row of a BSP whose model is not resident, a missing graph: no body, no crash */
    placed_resident_count = 0;
    corpse_clear(&corpse_pool); placed_bodies_reset();
    placed_bodies_sync(1);
    CHECK(corpse_count(&corpse_pool) == 0);
    placed_resident[0] = (placed_resident_t){ 2, 4 };
    placed_resident_count = 1;
    table[2].graph = NULL;
    placed_bodies_sync(1);
    CHECK(corpse_count(&corpse_pool) == 0);

    /* bodies.bin: a loader that rejects a bad file and terminates the pose names */
    {
        char path[] = "placed_dead_rows.bin";
        FILE *w = fopen(path, "wb");
        uint32_t head2[2] = { 0x44424344u, 2 };   /* 'DCBD' */
        memcpy(head2, "DCBD", 4);
        fwrite(head2, 4, 2, w);
        placed_body_row_t two[2] = { row_of(7, 347, 1, 1.0f, 2.0f, 0.1f, 0, NONE, ""), row_of(8, 347, 0, 3.0f, 4.0f, 0.2f, 1, NONE, "") };
        memset(two[1].pose, 'x', sizeof two[1].pose);   /* no terminator at all */
        fwrite(two, sizeof(placed_body_row_t), 2, w);
        fclose(w);
        placed_body_rows = NULL; placed_body_count = 0;
        placed_bodies_load(path);
        CHECK(placed_body_count == 2 && placed_body_rows[0].name == 7 && placed_body_rows[1].pose[sizeof placed_body_rows[1].pose - 1] == 0);
        CHECK(placed_body_rows[1].bsp == 0 && placed_body_rows[0].bsp == 1);
        w = fopen(path, "wb");
        fwrite("DCBX\1\0\0\0", 1, 8, w);
        fclose(w);
        placed_bodies_load(path);
        CHECK(placed_body_count == 0 && placed_body_rows == NULL);
        placed_bodies_load("no_such_bodies_file.bin");
        CHECK(placed_body_count == 0);
        remove(path);
    }
    if (fails) return 1;
    puts("placed bodies: ok");
    return 0;
}
'''


def level_source():
    return (ROOT / "src/level.c").read_text(encoding="utf8")


def sliced(source, start, end):
    a = source.index(start)
    return source[a:source.index(end, a)]


class PlacedBodiesSourceTests(unittest.TestCase):
    """Text wiring in src/level.c and the builders."""

    def test_pl_loader_still_skips_every_biped_row(self):
        source = level_source()
        self.assertRegex(source, r"if\(campaign_mode && \(r\[28\]==1 \|\| \(r\[28\]==2 && !cryo_unit\)\)\) continue;")   # bodies come from bodies.bin, not the .pl

    def test_bodies_load_and_free_with_the_campaign_tables(self):
        source = level_source()
        self.assertIn('placed_bodies_load(map_file("campaign/bodies.bin"))', source)
        self.assertRegex(source, r"scripted_objects_free\(\);\s*placed_bodies_free\(\);")   # level_set_map drops the old map's table
        body = re.search(r"^static void unload_models\(void\) \{.*?^\}", source, re.M | re.S).group()
        self.assertIn("placed_resident_count = 0", body)

    def test_a_bsp_load_lists_its_bodies_and_makes_them(self):
        source = level_source()
        load = re.search(r"^static int load_models\(const char \*name\) \{.*?^\}", source, re.M | re.S).group()
        self.assertIn("placed_resident_count=0;", load)
        self.assertIn("b->bsp!=(unsigned)loading_bsp", load)
        self.assertIn("b->model_tag", load)
        self.assertLess(load.index("placed_resident[placed_resident_count++]"), load.index("placed_bodies_sync(1);"))
        self.assertLess(load.index("placed_bodies_reset();"), load.index("placed_bodies_sync(1);"))   # MAP_STARTS P5a: the one try per body is renewed with the emptied pool

    def test_object_events_and_restores_resync_the_bodies(self):
        source = level_source()
        apply = re.search(r"^static void apply_scripted_objects\(void\) \{.*?^\}", source, re.M | re.S).group()
        self.assertIn("placed_bodies_sync(0);", apply)
        restore = re.search(r"^static int restore_checkpoint\(void\) \{.*?^\}", source, re.M | re.S).group()
        self.assertLess(restore.index("actor_death_reset(0)"), restore.index("apply_scripted_objects()"))   # the pool is emptied first, then re-made
        self.assertLess(restore.index("actor_death_reset(0)"), restore.index("placed_bodies_reset()"))
        self.assertLess(restore.index("placed_bodies_reset()"), restore.index("placed_bodies_sync(1)"))
        self.assertLess(restore.index("placed_bodies_sync(1)"), restore.index("apply_scripted_objects()"))
        events = re.search(r"^static int campaign_events\(float dt\) \{.*?^\}", source, re.M | re.S).group()
        self.assertIn("if(e.type==CAMP_OBJECT) {\n            apply_scripted_objects();", events)

    def test_placed_bodies_do_not_fade(self):
        source = level_source()
        fade = re.search(r"^static float corpse_fade_alpha\(const corpse_t \*c\) \{.*?^\}", source, re.M | re.S).group()
        never = re.search(r"^static int corpse_never_fades\(const corpse_t \*c\) \{.*?^\}", source, re.M | re.S).group()
        self.assertIn("c->is_player || c->placed", never)
        self.assertIn("if (corpse_never_fades(c)) return 1.0f;", fade)   # the eviction fade (c->evicting) comes after it: a placed body, the player's and a hero never fade

    def test_a_full_pool_fades_its_oldest_bodies_before_it_pops_one(self):
        # her ruling 2026-10-29: eviction fades. corpse_tick starts the early fade (corpse.c corpse_pressure: fewer than 3 of 15 actor slots free, at most 4 at a time,
        # never a hero / placed / player body), corpse_fade_alpha applies it with the normal fade (whichever is further on), and corpse_add takes a fading body's slot first
        source = level_source()
        self.assertIn("#define CORPSE_PRESSURE_FREE 3", source)
        self.assertIn("#define CORPSE_PRESSURE_FADING 4", source)
        self.assertIn("corpse_pressure(&corpse_pool, now, CORPSE_PRESSURE_FREE, CORPSE_PRESSURE_FADING, CORPSE_FADE_DELAY, CORPSE_FADE_TICKS, corpse_exempt_cb, NULL);", source)
        fade = re.search(r"^static float corpse_fade_alpha\(const corpse_t \*c\) \{.*?^\}", source, re.M | re.S).group()
        self.assertIn("corpse_fade_factor(c, gameplay.tick, CORPSE_FADE_DELAY, CORPSE_FADE_TICKS, CORPSE_EVICT_FADE_TICKS)", fade)   # the arithmetic (normal + early, lower wins) is host tested in corpse.c
        self.assertLess(fade.index("corpse_never_fades(c)"), fade.index("corpse_fade_factor("))
        corpse = (ROOT / "src/corpse.c").read_text(encoding="utf-8")
        factor = re.search(r"^float corpse_fade_factor\(.*?^\}", corpse, re.M | re.S).group()
        self.assertIn("if (c->evicting && tick > c->evict_tick) {", factor)
        self.assertIn("if (early < alpha) alpha = early;", factor)
        self.assertIn("if (fading >= 0) return fading;", corpse)
        self.assertLess(corpse.index("if (fading >= 0) return fading;"), corpse.index("if (unseen >= 0) return unseen;"))

    def test_a_dead_actor_with_no_death_clip_fades_instead_of_vanishing(self):
        # the old death (no DCDA row: the idle pose rolled 90 degrees) is an actor placement; placement_veil fades it over its dying time, whether or not ENEMY HIDE is on
        veil = re.search(r"^static float placement_veil\(const placement_t \*pl\) \{.*?^\}", level_source(), re.M | re.S).group()
        self.assertIn("d->state == GP_DEAD && d->death_duration > 0.0f", veil)
        self.assertIn("1.0f - d->death_age / d->death_duration", veil)
        self.assertNotIn("if (!veil_on) return 1.0f;", veil)   # the dying fade does not depend on OBJECT DISTANCE

    def test_actor_destroy_is_chosen_before_the_ack_and_applied_after(self):
        events = re.search(r"^static int campaign_events\(float dt\) \{.*?^\}", level_source(), re.M | re.S).group()
        choose = events.index("campaign_nth_living_spawn(&campaign,e.arg,(uint32_t)e.value)")
        ack = events.index("campaign_ack(&campaign,e.id)", choose)
        forget = events.index("forget_actor((uint32_t)destroy_id)")   # level.c forget_actor: FRAME FAR's key, then gameplay_forget_actor
        self.assertLess(choose, ack)
        self.assertLess(ack, forget)
        self.assertIn("e.aux!=CAMP_ACTOR_DESTROY) apply_actor_op(&e)", events)   # the health / flag handler must not see a destroy

    def test_staging_and_build_steps(self):
        import build_map
        self.assertIn("bodies.bin", (ROOT / "tools/assets/build_map.py").read_text(encoding="utf8"))
        a30, b30 = build_map.steps("a30"), build_map.steps("b30")
        self.assertNotIn("--skip-not-automatic", a30["placements"])    # the script-created scenery stays in the .pl, absent until object_create
        self.assertNotIn("--skip-not-automatic", build_map.steps("a50")["placements"])   # a50 (J1) is a compiled campaign too
        self.assertNotIn("--skip-not-automatic", b30["placements"])      # b30 (K1) is a compiled campaign too
        from unittest import mock
        with mock.patch.object(build_map, "CAMPAIGN", build_map.CAMPAIGN - {"c10"}):   # every map is compiled now: c10 stands in for an Alpha map
            self.assertIn("--skip-not-automatic", build_map.steps("c10")["placements"])   # an Alpha map runs no script
        self.assertEqual({"a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"}, set(build_map.CAMPAIGN))

    def test_only_a30_owns_a_bodies_file(self):
        self.assertTrue(campaign_maps.load("a30").PLACED_DEAD_OBJECTS)
        self.assertEqual(("setup_dead",), tuple(campaign_maps.load("a30").PLACED_DEAD_SCRIPTS))
        self.assertFalse(getattr(campaign_maps.load("a10"), "PLACED_DEAD_OBJECTS", False))   # a10's package stays byte-identical (test_campaign_split)


@unittest.skipUnless(PAK.exists(), "assets_build/a30/anims.pak not built")
class PlacedBodiesHarness(unittest.TestCase):
    def test_level_block_over_the_real_a30_graphs(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc not installed")
        source = level_source()
        graph = re.search(r"^typedef struct graph \{.*?\} graph_t;", source, re.M | re.S)
        self.assertIsNotNone(graph)
        blend = sliced(source, "static corpse_pool_t corpse_pool;", "/* The weapon overlay an actor shows")
        marine_antr = json.loads((A30 / "anims.json").read_text(encoding="utf8"))["graph characters\\marine\\marine"]["antr_tag"]   # the baked marine graph (398 in the current bake; 1308 was an older tag layout)
        harness = HARNESS % {
            "marine_antr": marine_antr,
            "graph_typedef": graph.group(),
            "corpse_state": blend + "static uint32_t corpse_frame;",
            "placed_state": sliced(source, "/* Scenario bipeds placed dead (OpenCE units.c:4769 unit_place", "#define PLACED_SETTLE_FRAMES 3") + "#define PLACED_SETTLE_FRAMES 3\nstatic float cam[3];",
            "placed_block": sliced(source, "static void placed_bodies_free(void)", "/* ---- STUCK hunt (VERBOSE / DEBUG INFO 2+ only;")   # the debug hunt (her a10 report 2026-10-25) sits between the bodies and apply_scripted_objects and is not part of the placed bodies,
        }
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "placed_dead.c"
            exe = Path(tmp) / "placed_dead.exe"
            src.write_text(harness, encoding="utf8")
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Wno-unused-function", "-Werror", "-Dmemalign(a,n)=malloc(n)",
                            "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(src),
                            str(ROOT / "src/corpse.c"), str(ROOT / "src/anim.c"), str(ROOT / "src/fp_weapon.c"), str(ROOT / "src/campaign.c"), str(ROOT / "src/collision.c"),   # collision.c: #164 corpse_ground_tilt
                            str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe), str(PAK)], capture_output=True, text=True, cwd=tmp)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertNotIn("FAIL", run.stdout)
        self.assertTrue(run.stdout.rstrip().endswith("ok"), run.stdout)


class PlacedBodiesConverterTests(unittest.TestCase):
    """placed_bodies.py with synthetic data."""

    @staticmethod
    def inventory():
        names = [{"name": "pod", "object type": "scenery", "object index": 0},
                 {"name": "body_a", "object type": "biped", "object index": 1},
                 {"name": "alive_b", "object type": "biped", "object index": 2},
                 {"name": "body_c", "object type": "biped", "object index": 3}]
        bipeds = [{"type": 0, "name": -1, "not placed": 0, "flags": 1, "position": [1.0, 2.0, 3.0], "rotation": [0.25, 0, 0]},
                  {"type": 0, "name": 1, "not placed": 1, "flags": 1, "position": [100.0, 0.0, 0.0], "rotation": [0.0, 0, 0]},
                  {"type": 0, "name": 2, "not placed": 1, "flags": 0, "position": [5.0, 0.0, 0.0], "rotation": [0.0, 0, 0]},
                  {"type": 1, "name": 3, "not placed": 0, "flags": 1, "position": [-9.0, -9.0, -9.0], "rotation": [1.5, 0, 0]}]
        return {"object names": names, "bipeds": bipeds}

    def test_dead_bipeds_are_the_named_dead_placements(self):
        self.assertEqual({1: 1, 3: 3}, pb.dead_bipeds(self.inventory()))

    def test_row_is_sixty_bytes_and_round_trips(self):
        self.assertEqual(60, pb.BODY_ROW.size)
        row = pb.BODY_ROW.pack(-1, 347, 1, 1.0, 2.0, 3.0, 0.5, 3, 1305, b"death_pose".ljust(24, b"\0"))
        self.assertEqual((-1, 347, 1, 1.0, 2.0, 3.0, 0.5, 3, 1305, b"death_pose".ljust(24, b"\0")), pb.BODY_ROW.unpack(row))

    def test_table_attaches_flags_and_drops_bodies_no_bsp_holds(self):
        inv = self.inventory()
        rows, notes = pb.body_table(inv, [347, NONE], {1: (0, "driver")}, {1: (1305, "death_pose")},
                                    lambda pos: None if pos[0] == -9.0 else 2 if pos[0] == 7.0 else 0, lambda parent, marker: ((7.0, 8.0, 9.0), 1.0))
        self.assertEqual(2, len(rows))                                 # biped 2 is alive, biped 3's model is NONE... its BSP is irrelevant
        first, second = (pb.BODY_ROW.unpack(r) for r in rows)
        self.assertEqual((-1, 347, 0, 1.0, 2.0, 3.0, 0.25, 0, NONE), first[:9])                  # automatic, at its own placement, no custom pose
        self.assertEqual(b"", first[9].rstrip(b"\0"))
        self.assertEqual((1, 347, 2, 7.0, 8.0, 9.0, 1.0, pb.FLAG_NOT_AUTOMATIC | pb.FLAG_ATTACHED, 1305), second[:9])   # the attach target, script created
        self.assertEqual(b"death_pose", second[9].rstrip(b"\0"))
        self.assertTrue(any("palette entry 1 has no model" in n for n in notes))

    def test_a_body_outside_every_bsp_is_reported_not_written(self):
        inv = self.inventory()
        rows, notes = pb.body_table(inv, [347, 348], {}, {}, lambda pos: None, lambda parent, marker: ((0, 0, 0), 0))
        self.assertEqual([], rows)
        self.assertEqual(3, sum("no BSP holds" in n for n in notes))
        self.assertIsNone(pb.body_blob(rows))

    def test_blob_header_and_pose_limit(self):
        row = pb.BODY_ROW.pack(0, 1, 0, 0, 0, 0, 0, 0, NONE, b"".ljust(24, b"\0"))
        blob = pb.body_blob([row, row])
        self.assertEqual(b"DCBD", blob[:4])
        self.assertEqual((2, 8 + 120), (struct.unpack_from("<I", blob, 4)[0], len(blob)))
        inv = self.inventory()
        with self.assertRaises(ValueError):
            pb.body_table(inv, [347, 348], {}, {1: (1305, "x" * 24)}, lambda pos: 0, lambda parent, marker: ((0, 0, 0), 0))

    def test_rotation_matrix_is_levels(self):
        # src/level.c rotation(): Rz(yaw) Ry(pitch) Rx(roll)
        yaw, pitch, roll = 0.7, -0.3, 0.2
        m = pb.rotation_matrix(yaw, pitch, roll)
        cy, sy, cp, sp, cr, sr = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch), math.cos(roll), math.sin(roll)
        expected = [cy * cp, cy * sp * sr - sy * cr, cy * sp * cr + sy * sr, sy * cp, sy * sp * sr + cy * cr, sy * sp * cr - cy * sr, -sp, cp * sr, cp * cr]
        for got, want in zip(m.reshape(-1), expected):
            self.assertAlmostEqual(got, want, places=12)
        self.assertAlmostEqual(abs(float(np.linalg.det(m))), 1.0, places=12)

    def test_the_runtime_row_struct_matches(self):
        source = level_source()
        self.assertIn("typedef struct { int32_t name; uint32_t model_tag, bsp; float pos[3], yaw; uint32_t flags, graph; char pose[24]; } placed_body_row_t;", source)
        self.assertIn("#define PLACED_BODY_NOT_AUTOMATIC 1u", source)
        self.assertEqual(pb.FLAG_NOT_AUTOMATIC, 1)


needs_a30 = unittest.skipUnless((A30 / "campaign/inventory.json").is_file() and BODIES.is_file(), "a30 package not built (campaign-runtime)")


@needs_a30
class A30PackageTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        data = BODIES.read_bytes()
        count = struct.unpack_from("<I", data, 4)[0]
        cls.header = data[:4]
        cls.rows = [pb.BODY_ROW.unpack_from(data, 8 + 60 * i) for i in range(count)]
        cls.size = len(data)
        cls.inv = json.loads((A30 / "campaign/inventory.json").read_text())
        cls.audit = json.loads((A30 / "campaign/runtime_audit.json").read_text())

    def test_every_placed_dead_biped_is_a_body_but_the_pod_crew(self):
        dead = [p for p in self.inv["bipeds"] if p["flags"] & 1]
        self.assertEqual(b"DCBD", self.header)
        self.assertEqual(18, len(dead))                       # 14 automatic + pilot_intro + dead_marine_1..3
        # her saved editor profile (2026-11-20 marines, 2026-11-22 pilot: the pod with everyone in it removed for performance, F-A30A-POD-HIDE) hides those four: no row
        self.assertEqual(14, len(self.rows))
        self.assertEqual(8 + 60 * 14, self.size)
        self.assertEqual(14, sum(1 for r in self.rows if not r[7] & pb.FLAG_NOT_AUTOMATIC))
        self.assertEqual(set(), {self.inv["object names"][r[0]]["name"] for r in self.rows if r[0] >= 0 and r[7] & pb.FLAG_NOT_AUTOMATIC})
        self.assertEqual(18, len(self.audit["placed_bodies"]))   # one note per biped, the four hidden ones say so
        hidden = [n for n in self.audit["placed_bodies"] if "hidden by the editor pin" in n]
        self.assertEqual(["pilot_intro", "dead_marine_1", "dead_marine_2", "dead_marine_3"], [n.split(":")[0] for n in hidden])

    def test_bodies_are_split_over_the_two_bsps(self):
        self.assertEqual({0: 5, 1: 9}, {b: sum(1 for r in self.rows if r[2] == b) for b in (0, 1)})   # (was 9 + 9 with the pod crew: pilot + 3 marines, all in a30_a)
        for r in self.rows:
            if not r[7] & pb.FLAG_ATTACHED:
                self.assertEqual(r[2], 0 if r[3] > -200.0 else 1, r)   # a30_a lies at x > -200, a30_b below (the .pl split)

    def test_setup_dead_attaches_nobody_to_the_removed_crashed_pod(self):
        # her saved profile removes the pod and everyone in it (pod_of_death scenery:172 disabled + Draw: off, pilot_intro, dead_marine_1..3 disabled): no body is left to hang at its
        # markers, and setup_dead / death_pod_load only name them in ops that bake into bodies.bin or object_destroy, which need no row (campaign_object_alive of a name with no row)
        self.assertEqual([], [r for r in self.rows if r[7] & pb.FLAG_ATTACHED])
        self.assertEqual([], [r for r in self.rows if r[0] >= 0 and self.inv["object names"][r[0]]["name"] in ("pilot_intro", "dead_marine_1", "dead_marine_2", "dead_marine_3")])
        notes = [a["adaptation"] for a in self.audit["approximations"] if a["script"] == "setup_dead"]
        self.assertEqual(8, sum("(campaign/bodies.bin)" in n for n in notes))              # 4 objects_attach + 4 custom_animation
        self.assertEqual(4, sum(n.startswith("ai_disregard of the placed-dead body") for n in notes))

    def test_the_setup_dead_ops_are_baked_not_skipped(self):
        skipped = {(k["script"], k["op"]) for k in self.audit["skipped"]}
        for op in ("objects_attach", "custom_animation", "ai_disregard"):
            self.assertNotIn(("setup_dead", op), skipped)
        # cutscene_intro (inlined into mission_a30) animates pilot_intro in the flying pod, alive: that stays skipped
        self.assertIn(("mission_a30", "custom_animation"), skipped)

    def test_cutscene_intro_does_not_create_the_pilot_at_the_crash_site(self):
        # cutscene_intro's object_create / object_create_anew of pilot_intro (to ride the flying pod, attach not ported) would put the baked body
        # in the crashed pod for the whole opening: only setup_dead's object_create may make it
        notes = [a["adaptation"] for a in self.audit["approximations"] if a["script"] == "mission_a30" and "not made here" in a["adaptation"]]
        self.assertEqual(2, len(notes), notes)
        self.assertTrue(all("pilot_intro" in n for n in notes))
        self.assertEqual(0, sum("dead_marine" in n for n in notes))

    def test_objects_bin_lists_the_named_dead_bipeds(self):
        data = (A30 / "campaign/objects.bin").read_bytes()
        count = struct.unpack_from("<I", data, 4)[0]
        rows = [struct.unpack_from("<IIIfffI", data, 8 + 28 * i) for i in range(count)]
        names = [r[0] for r in rows if r[1] == 1]
        wanted = {i for i, n in enumerate(self.inv["object names"]) if n["name"] in ("pilot_intro", "dead_marine_1", "dead_marine_2", "dead_marine_3")}
        self.assertEqual(wanted, set(names))
        for r in rows:
            if r[1] == 1:
                self.assertEqual(3, r[6])                      # not automatic | placed dead
        self.assertEqual({"intro_tree", "rifle", "pod_of_death"}, {self.inv["object names"][r[0]]["name"] for r in rows if r[1] == 0})

    def test_pilot_clip_exists_in_the_pilot_graph(self):
        if not PAK.exists():
            self.skipTest("anims.pak not built")
        names = json.loads((A30 / "anims.json").read_text())
        self.assertIn("graph cinematics\\animations\\pilot\\x30\\x30", names)
        self.assertEqual(2, names["graph cinematics\\animations\\pilot\\x30\\x30"]["animations"])   # death_pose + stand talk (the harness checks the name)


@needs_a30
class A30ScriptCreatedScenery(unittest.TestCase):
    def test_pl_keeps_intro_tree_and_rifle_as_absent_until_created(self):
        inv = json.loads((A30 / "campaign/inventory.json").read_text())
        placements = {}
        for bsp in ("a30_a", "a30_b"):
            data = (A30 / "bsp" / f"{bsp}.pl").read_bytes()
            count = struct.unpack_from("<I", data, 4)[0]
            placements[bsp] = [struct.unpack_from("<I6fBBH", data, 8 + 48 * i) for i in range(count)]
        scenery = inv["scenery"]
        names = {n["name"]: n for n in inv["object names"]}
        objects = (A30 / "campaign/objects.bin").read_bytes()
        rows = [struct.unpack_from("<IIIfffI", objects, 8 + 28 * i) for i in range(struct.unpack_from("<I", objects, 4)[0])]
        for name in ("intro_tree", "rifle"):
            placement = scenery[names[name]["object index"]]
            self.assertEqual(1, placement["not placed"] & 1)
            hit = [(bsp, r) for bsp, rs in placements.items() for r in rs
                   if r[7] == 0 and all(abs(a - b) < 1e-3 for a, b in zip(r[1:4], placement["position"]))]
            self.assertEqual(1, len(hit), name)                # exactly one .pl row, in one BSP
            self.assertEqual(1, [row for row in rows if row[0] == list(names).index(name)][0][6] & 1)   # objects.bin: not automatic, so the runtime hides it
            self.assertAlmostEqual(placement["rotation"][0], hit[0][1][4], places=4)   # the yaw is in the .pl row (no rotation column needed in objects.bin)

    def test_every_scenario_placement_that_belongs_in_the_campaign_has_a_pl_row(self):
        placements = json.loads((A30 / "placements.json").read_text())
        count = {}
        for p in placements:
            if p["kind"] in ("scenery", "equipment", "weapon", "machine", "control"):
                count.setdefault(p["kind"], [0, 0])
                count[p["kind"]][0] += 1
                count[p["kind"]][1] += 1 if p["bsps"] or p.get("pl_disabled") else 0   # a placement the map's own pin disabled left the .pl on purpose (F-MAP-PIN-BAKE)
        self.assertEqual({"scenery": [702, 701], "equipment": [61, 61], "weapon": [19, 19], "machine": [4, 4], "control": [1, 1]},
                         {k: v for k, v in count.items()})   # one scenery row lies outside both BSPs (tools/assets/audit_a30_spawns.py names it)


class ConverterSourceTests(unittest.TestCase):
    def test_object_destroy_of_a_list_element_is_an_actor_event(self):
        source = (ROOT / "tools/assets/convert_campaign.py").read_text(encoding="utf8")
        self.assertIn("ACTOR_DESTROY = 4", source)
        self.assertRegex(source, r'self\.event\("actor", self\.nodes\[owner_args\[0\]\]\["data"\], ACTOR_DESTROY, float\(element\)\)')
        header = (ROOT / "src/campaign.h").read_text(encoding="utf8")
        self.assertRegex(header, r"CAMP_ACTOR_HEALTH,[^}]*CAMP_ACTOR_DESTROY[,\s}]")   # later actor ops (F157 CAMP_ACTOR_FLASHLIGHT) follow it
        import convert_campaign as cc
        self.assertEqual(4, cc.ACTOR_DESTROY)
        self.assertNotIn("object_destroy", cc.ACTOR_AUX)

    def test_a10_object_table_has_no_biped_rows(self):
        import inspect
        import convert_campaign as cc
        self.assertEqual(False, inspect.signature(cc.object_table).parameters["placed_dead"].default)


@needs_a30
class A30KillScripts(unittest.TestCase):
    def test_cont_kill_scripts_compile_to_an_actor_destroy_of_their_encounter(self):
        import convert_campaign as cc
        report = {}
        cc.package(A30, None, campaign_maps.load("a30"), dry_run=True, report=report)
        comp = report["compiler"]
        destroys = [row for row in comp.code if row[0] == cc.OPS["event"] and row[1] == cc.EVENT["actor"] and row[3] == cc.ACTOR_DESTROY]
        self.assertEqual(4, len(destroys))
        inv = json.loads((A30 / "campaign/inventory.json").read_text())
        encounters = sorted(inv["encounters"][e[2]]["name"] for e in destroys)
        self.assertEqual(["cliff_wave", "first_wave", "river_wave", "rubble_wave"], encounters)
        self.assertTrue(all(e[4] == 0.0 for e in destroys))                              # element 0
        self.assertNotIn(("object_destroy"), {k["op"] for k in comp.skips})

    def test_no_a30_event_changed_apart_from_the_new_ones(self):
        # the unresolved wolf squad is reported, not placed (docs/archive/campaign/CAMPAIGN_RUNTIME.md "the_last_stand / wolf")
        audit = json.loads((A30 / "campaign/runtime_audit.json").read_text())
        self.assertEqual([{"encounter": "the_last_stand", "squad": "wolf", "actor_type": -1}], audit["unresolved_spawns"])


@needs_a30
class A30SpawnAudit(unittest.TestCase):
    """tools/assets/audit_a30_spawns.py over the built package: no unexplained gap, and the numbers the docs quote."""

    @classmethod
    def setUpClass(cls):
        import audit_a30_spawns as audit
        cls.audit = audit
        cls.rows = audit.run(A30, "a30")

    def test_no_failure_and_every_known_gap_is_still_a_gap(self):
        self.assertEqual([], [r for r in self.rows if r[2] == "FAIL"])
        gaps = {r[1] for r in self.rows if r[2] == "gap"}
        self.assertEqual(set(self.audit.KNOWN), gaps)          # a KNOWN entry that stopped being a gap is a stale excuse: remove it

    def test_placement_counts(self):
        text = {r[1]: r[3] for r in self.rows if r[0] == "placements" and r[1].startswith("count:")}
        off = {}   # the placements the map's own pin disabled (F-MAP-PIN-BAKE) are no longer automatic rows of the .pl
        for p in json.loads((A30 / "placements.json").read_text()):
            if p.get("pl_disabled"):
                off[p["kind"]] = off.get(p["kind"], 0) + 1
        self.assertIn(f"702 placed = {699 - off.get('scenery', 0)} automatic + 2 script-created", text["count:scenery"])
        self.assertIn(f"61 placed = {61 - off.get('equipment', 0)} automatic", text["count:equipment"])
        self.assertIn(f"19 placed = {19 - off.get('weapon', 0)} automatic", text["count:weapon"])
        self.assertIn(f"4 placed = {4 - off.get('machine', 0)} automatic", text["count:machine"])
        self.assertIn(f"1 placed = {1 - off.get('control', 0)} automatic", text["count:control"])

    def test_the_removed_pod_and_its_crew_are_pin_disabled_not_missing(self):
        # her saved profile removes pod_of_death (scenery:172) and pilot_intro / dead_marine_1..3 (F-A30A-POD-HIDE): the audit counts them as the map's own pin, not as gaps or failures
        self.assertEqual([], [r for r in self.rows if r[0] == "placements" and r[1] == "scenery:172"])
        count = {r[1]: r for r in self.rows if r[0] == "placements" and r[1].startswith("count:")}["count:scenery"]
        self.assertEqual("ok", count[2], count)
        placements = json.loads((A30 / "placements.json").read_text())
        self.assertTrue(next(p for p in placements if p["id"] == "scenery:172")["pl_disabled"])
        dead = [r for r in self.rows if r[0] == "bipeds" and r[1] == "dead"][0]
        self.assertEqual("ok", dead[2], dead)
        self.assertIn("4 hidden by the map's pin", dead[3])

    def test_only_body_ops_excuse_a_named_pin_disabled_placement(self):
        # a script that creates / destroys / reads the object itself still fails: it would need the placement the pin removed
        self.assertEqual(("objects_attach", "objects_detach", "custom_animation", "ai_disregard"), self.audit.BAKED_REF_OPS)
        for op in ("object_create", "object_create_anew", "object_destroy", "object_teleport", "device_set_position"):
            self.assertNotIn(op, self.audit.BAKED_REF_OPS)

    def test_pickup_slots_hold_the_crash_site_cluster_and_the_resident_drops(self):
        cluster = [r for r in self.rows if r[1] == "resident"][0]
        self.assertEqual("ok", cluster[2], cluster)
        self.assertIn("at most 20 placed pickups", cluster[3])
        import re
        gameplay_h = (ROOT / "src/gameplay.h").read_text(encoding="utf8")
        slots = int(re.search(r"#define GP_MAX_PICKUPS (\d+)", gameplay_h).group(1))
        drops = int(re.search(r"#define GP_MAX_DROP_RESIDENT (\d+)", gameplay_h).group(1))
        self.assertGreaterEqual(slots - drops, 20)

    def test_vehicles_and_encounters_that_never_spawn_are_unused_by_opence_too(self):
        by_key = {r[1]: r for r in self.rows}
        self.assertEqual("ok", by_key["vehicles:river_pipe_cship"][2])
        self.assertEqual("ok", by_key["vehicles:test_jeep_2"][2])
        self.assertEqual("gap", by_key["encounters:the_last_stand"][2])
        self.assertEqual("ok", by_key["encounters:mid_cliff_1"][2])
        for living in ("shotgun", "chief"):
            self.assertEqual("gap", by_key[f"bipeds:{living}"][2])
        self.assertEqual("ok", by_key["bipeds:gunner"][2])                    # work item E: a spawn row of first_marine/left_back
        self.assertIn("spawn row 229 of first_marine/left_back", by_key["bipeds:gunner"][3])   # after the 229 squad rows (encounters.c:2205 per-difficulty rows)


@needs_a30
class A30InitialEncounters(unittest.TestCase):
    def test_mid_cliff_1_is_created_on_the_first_tick_like_encounters_create_for_new_map(self):
        import convert_campaign as cc
        inv = json.loads((A30 / "campaign/inventory.json").read_text())
        flags = {e["name"]: e["flags"] for e in inv["encounters"]}
        self.assertEqual(0, flags["mid_cliff_1"] & 1)          # OpenCE encounters.c:394 bit 0 clear: created at map load
        self.assertEqual({"mid_cliff_1"}, {n for n, f in flags.items() if not f & 1})
        report = {}
        cc.package(A30, None, campaign_maps.load("a30"), dry_run=True, report=report)
        comp = report["compiler"]
        start, count, gate, name = comp.tracks[0]
        self.assertEqual(("dc_initial_encounters", 0), (name, gate))
        events = [row for row in comp.code[start:start + count] if row[0] == cc.OPS["event"]]
        self.assertEqual([cc.EVENT["spawn"]], [e[1] for e in events])
        self.assertEqual([[n["name"] for n in inv["encounters"]].index("mid_cliff_1")], [e[2] for e in events])
        self.assertEqual(["mid_cliff_1"], report["audit"]["initial_encounters"])
        self.assertEqual(cc.OPS["end"], comp.code[start + count - 1][0])    # runs once, no loop

    def test_a10_has_no_such_audit_key(self):
        self.assertFalse(hasattr(campaign_maps.load("a10"), "initial_encounters"))


if __name__ == "__main__":
    unittest.main()
