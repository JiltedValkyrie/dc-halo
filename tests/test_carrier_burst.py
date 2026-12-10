"""GP_EVENT_CARRIER_BURST in src/level.c (carrier_burst, carrier_burst_flush) and the runtime spawn rows of src/campaign.c, run on the host.

level.c needs KOS and the PVR, so this copies the real corpse state and the real carrier burst block out of it into a small harness and drives it with gameplay.c's
own pop (a carrier shot dead pops at the end of its clip and emits the event), campaign.c's runtime rows, ai.c's unit state and savegame.c's pack / unpack.  What it pins
(OpenCE units.c:10421 unit_update_animation -> unit_destroy :2689 -> object_destroy then unit_test_spawning :1617 -> ai/actors.c:2866 actors_spawn_from_unit ->
actor_create_for_unit -> encounters.c:2068 encounter_attach_actor / :2138 original_count++):
  * the carrier's body (its corpse) is gone with the pop;
  * a carrier whose spawn row has no encounter or squad (actors.c:2897), or that has no spawn row, makes no form and draws nothing from the gameplay stream;
  * a carrier with both draws the placement of every form from the gameplay stream in gameplay_burst_form's order (angle, speed, lift per form), so the stream is
    what a real spawn would leave, and then makes 3..6 infection forms: alive rows in the carrier's encounter and squad, counted by the script reference lookups, one placement
    each, resident actors at feet + (0.3 along the angle, 0.3 up), alerted (target -1, last_seen 2);
  * the pool is bounded and reuses a dead form's row, never a living one; CAMP_SPAWN never places a runtime row; no free persistent record = no form and no row left behind;
  * a checkpoint revert (campaign_save / campaign_restore) takes the forms away with the state they were born in and gives them back with a state they were in, no
    duplicate, no ghost row; the VMU save (save_pack / save_unpack) keeps them with the header's package count, and a package without a carrier is untouched.
No c-map has a campaign module yet: nothing here has run in a level.
"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r'''
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "ai.h"
#include "campaign.h"
#include "collision.h"
#include "finite_f32.h"   /* corpse_ground_tilt's NaN guard (F-B10-CORPSE-TILT-NAN) */
#include "corpse.h"
#include "gameplay.h"
#include "savegame.h"

static gameplay_t gameplay, reference;
static campaign_t campaign;
static void forget_actor(uint32_t id) { gameplay_forget_actor(&gameplay, id); }   /* level.c also forgets its frame-far culling key; not under test here, no ff_ctl in this harness */
static ai_state_t ai_state;
static ai_data_t ai_data;
%(corpse_state)s
/* #164 corpse_rotation (copied with the corpse state) draws rotation(yaw) turned by the slot's tilt: level.c's Rz (no BSP here: coll_loaded() 0, every body upright) */
static void rotation(float yaw, float pitch, float roll, float *r) {
    (void)pitch; (void)roll;
    const float c = cosf(yaw), s = sinf(yaw);
    r[0] = c; r[1] = -s; r[2] = 0; r[3] = s; r[4] = c; r[5] = 0; r[6] = 0; r[7] = 0; r[8] = 1;
}
static void populate_actors(void);
#include "atan2_refined.h"   /* the burst's yaw: atan2_refined (SH4ZAM atan2 + one Newton step) */
%(burst)s
%(spawn_actor)s

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %%s:%%d: %%s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

#define MODEL_CARRIER 777u
#define MODEL_FORM 888u
#define REF_SQUAD(enc, squad) ((2u << 30) | ((uint32_t)(squad) << 16) | (enc))
#define REF_ENCOUNTER(enc) (enc)

/* level.c populate_actors for the rows that matter here: every living row of the BSP gets its actor (the 32 nearest rule is not under test) */
static void populate_actors(void) {
    for (uint32_t i = 0; i < campaign.spawn_count; i++) {
        const campaign_spawn_t *s = &campaign.spawns[i];
        if (!campaign_spawn_alive(&campaign, s->id)) continue;
        float at[3];
        campaign_spawn_start_pos(&campaign, s->id, at);
        int slot = gameplay_spawn(&gameplay, s->id, (uint16_t)s->encounter, s->model_tag, (uint8_t)s->kind, (uint8_t)s->faction, at, s->yaw);
        if (slot >= 0) ai_apply_actor(&ai_state, s->id, &gameplay.actors[slot]);
    }
}

/* A package of a carrier (row 0) and an infection form (row 1, never placed) in encounter `enc` squad `squad`, storage laid out as campaign_load makes it: spawns, then the group table. */
static void build(unsigned enc, unsigned squad, int with_form, int enable) {
    free(campaign.storage);
    memset(&campaign, 0, sizeof(campaign));
    unsigned n = with_form ? 2 : 1;
    campaign.storage = calloc(1, n * sizeof(campaign_spawn_t) + 64);
    campaign.spawns = campaign.storage;
    campaign.spawn_count = n;
    campaign.groups = (campaign_group_t *)(campaign.spawns + n);
    campaign.package_id = 0xabcdu;
    for (unsigned i = 0; i < n; i++) {
        campaign_spawn_t *s = &campaign.spawns[i];
        s->id = i; s->encounter = enc; s->squad = squad; s->platoon = 0; s->bsp = 0;
        s->kind = i ? GP_INFECTION : GP_CARRIER; s->faction = GP_FLOOD;
        s->model_tag = i ? MODEL_FORM : MODEL_CARRIER; s->variant_tag = i ? 0x5555u : 0x6666u;
        s->pos[0] = 30.0f; s->pos[1] = 0.0f; s->pos[2] = 0.0f;
    }
    campaign.state.generation = campaign.package_id;
    campaign.state.spawn_active[0] = 1u;
    campaign.state.spawn_body_vitality[0] = 1.0f;
    campaign.state.spawn_original_count[0] = 1;
    if (enable) campaign_dynamic_enable(&campaign);
}

static unsigned living_in_squad(unsigned enc, unsigned squad) {
    unsigned n = 0;
    while (campaign_nth_living_spawn(&campaign, REF_SQUAD(enc, squad), n) >= 0) n++;
    return n;
}
static unsigned forms_resident(void) {
    unsigned n = 0;
    for (int i = 0; i < GP_MAX_ACTORS; i++)
        if (gameplay.actors[i].occupied && gameplay.actors[i].id >= campaign_package_spawns(&campaign)) n++;
    return n;
}

static void check_fresh(void);
static unsigned bursts, draws_ok, forms_flushed_ok;
static uint32_t burst_rng_before, burst_rng_after;
static float burst_count_seen;
static unsigned expect_draw_forms;   /* how many forms the case says carrier_burst must draw */
static float burst_feet[3];

/* combat_event's own dispatch for the carrier, around the real function: the rng is read on both sides of it */
static void on_event(void *user, unsigned kind, uint32_t id, const float pos[3], const float target[3]) {
    (void)user;
    if (kind != GP_EVENT_CARRIER_BURST) return;
    bursts++;
    burst_count_seen = target[0];
    memcpy(burst_feet, pos, sizeof(burst_feet));
    burst_rng_before = gameplay.rng;
    gameplay_copy(&reference, &gameplay);
    for (unsigned k = 0; k < expect_draw_forms * (unsigned)target[0]; k++) {   /* the draws a real spawn makes: gameplay_burst_form per form */
        float o[3], v[3];
        gameplay_burst_form(&reference, o, v);
    }
    carrier_burst(id, pos, target);
    campaign_set_dead(&campaign, id);   /* combat_event's GP_EVENT_ACTOR_DEAD, which came first */
    burst_rng_after = gameplay.rng;
    draws_ok = reference.rng == gameplay.rng;
}
static const gameplay_world_t world = { NULL, NULL, on_event, NULL, NULL, NULL, NULL, NULL };

/* One carrier (spawn row 0) shot dead with its body in the pool; returns after the pop and the flush that follows its update. */
static void burst_case(int with_corpse, unsigned forms_drawn, unsigned seed) {
    memset(carrier_burst_log, 0, sizeof(carrier_burst_log));
    carrier_burst_reset();
    gameplay_init(&gameplay, 1, seed);
    ai_reset(&ai_state, &campaign, &ai_data);
    corpse_init(&corpse_pool);
    memset(corpse_vis, 0, sizeof(corpse_vis));
    bursts = 0; draws_ok = 0; expect_draw_forms = forms_drawn;
    float at[3] = { 30.0f, 0.0f, 0.0f };
    int slot = gameplay_spawn(&gameplay, 0, 1, MODEL_CARRIER, GP_CARRIER, GP_FLOOD, at, 0.0f);
    CHECK(slot >= 0);
    if (slot < 0) return;
    gameplay.actors[slot].ai_flags |= GP_AI_BRAINDEAD;
    if (with_corpse) {
        corpse_spawn_t s = { .model_tag = MODEL_CARRIER, .actor_id = 0, .pos = { 30.0f, 0.0f, 0.0f }, .start_tick = 0, .clip = 3, .clip_frames = 3 };
        CHECK(corpse_add(&corpse_pool, &s, 1) >= 0);
        CHECK(corpse_find_by_actor(&corpse_pool, 0) >= 0);
        corpse_vis[corpse_find_by_actor(&corpse_pool, 0)].valid = 1;
    }
    gameplay_set_death_duration(&gameplay, slot, 0.1f);
    gameplay_damage_actor(&gameplay, slot, 1.0e6f, &world);
    CHECK(gameplay.actors[slot].state == GP_DEAD && bursts == 0);
    for (int t = 0; t < 60 && !bursts; t++) {
        gameplay.accumulator = 0.0f;
        gameplay_update(&gameplay, GP_STEP, (const float[3]){ 0.0f, 0.0f, 0.0f }, &world);
        carrier_burst_flush();
        if (bursts) check_fresh();
    }
    CHECK(bursts == 1);
    for (int t = 0; t < 60; t++) { gameplay_update(&gameplay, GP_STEP, (const float[3]){ 0.0f, 0.0f, 0.0f }, &world); carrier_burst_flush(); }
    CHECK(bursts == 1);   /* once */
    CHECK(corpse_find_by_actor(&corpse_pool, 0) < 0);   /* object_delete: the body went with the pop */
    CHECK(carrier_burst_log[0] == 1);
    CHECK(draws_ok);
}

/* on the tick the forms are made (before they move): at feet + 0.3 along the angle, alerted at the player */
static unsigned fresh_forms;
static void check_fresh(void) {
    fresh_forms = 0;
    for (int k = 0; k < GP_MAX_ACTORS; k++) {
        const gameplay_actor_t *a = &gameplay.actors[k];
        if (!a->occupied || a->id < campaign_package_spawns(&campaign)) continue;
        fresh_forms++;
        float dx = a->pos[0] - burst_feet[0], dy = a->pos[1] - burst_feet[1];
        CHECK(fabsf(sqrtf(dx * dx + dy * dy) - 0.3f) < 0.001f);
        CHECK(a->target == -1 && a->last_seen == 2.0f);   /* alert: the player is the target, 2 ticks of sight */
        CHECK(memcmp(a->last_target, gameplay.player_pos, sizeof(a->last_target)) == 0);
    }
}

static void forms_made_properly(unsigned count) {
    unsigned base = campaign_package_spawns(&campaign);
    CHECK(living_in_squad(2, 1) == count);                      /* the script reference (the squad) counts them */
    CHECK(campaign_nth_living_spawn(&campaign, REF_ENCOUNTER(2), count - 1) >= 0);   /* and so does the encounter */
    CHECK(forms_resident() == count);
    for (uint32_t i = base; i < campaign.spawn_count; i++) {
        const campaign_spawn_t *r = &campaign.spawns[i];
        if (!campaign_spawn_alive(&campaign, i)) continue;
        CHECK(r->encounter == 2 && r->squad == 1 && r->kind == GP_INFECTION && r->faction == GP_FLOOD && r->model_tag == MODEL_FORM && r->variant_tag == 0x5555u);
        CHECK(campaign.state.spawn_original_count[i] == (((0u + 1u) << CAMPAIGN_DYN_PARENT_SHIFT) | 1u));   /* parent 0, one placement */
        CHECK(campaign.state.spawn_body_vitality[i] == 1.0f);
        const gameplay_actor_t *a = NULL;
        for (int k = 0; k < GP_MAX_ACTORS; k++) if (gameplay.actors[k].occupied && gameplay.actors[k].id == i) a = &gameplay.actors[k];
        CHECK(a != NULL);
        if (!a) continue;
        CHECK(a->kind == GP_INFECTION && a->model_tag == MODEL_FORM);
        CHECK(a->encounter == 2);
        CHECK(ai_state.unit[i].encounter == 2 && ai_state.unit[i].squad == 1 && !(ai_state.unit[i].flags & AI_U_HELD));
    }
}

static void pool_and_spawn_rule(void) {
    build(2, 1, 1, 1);
    unsigned base = campaign_package_spawns(&campaign);
    CHECK(base == 2 && campaign.spawn_count == 2 + CAMPAIGN_DYNAMIC_SPAWNS && campaign.dynamic_count == CAMPAIGN_DYNAMIC_SPAWNS);
    /* the unused rows are not units: no reference matches them, none is alive */
    CHECK(living_in_squad(2, 1) == 1);   /* the carrier only */
    float feet[3] = { 1, 2, 3 };
    for (unsigned k = 0; k < CAMPAIGN_DYNAMIC_SPAWNS; k++) CHECK(campaign_dynamic_spawn(&campaign, 0, feet, 0.5f) == (int)(base + k));
    CHECK(campaign_dynamic_spawn(&campaign, 0, feet, 0.5f) < 0);   /* every row a living form: no 25th */
    CHECK(living_in_squad(2, 1) == 1 + CAMPAIGN_DYNAMIC_SPAWNS);
    campaign_set_dead(&campaign, base + 5);
    CHECK(living_in_squad(2, 1) == CAMPAIGN_DYNAMIC_SPAWNS);
    CHECK(campaign_dynamic_spawn(&campaign, 0, feet, 0.5f) == (int)(base + 5));   /* a dead form's row, never a living one */
    CHECK(campaign.state.spawn_original_count[base + 5] == ((1u << CAMPAIGN_DYN_PARENT_SHIFT) | 1u));
    CHECK(!(campaign.state.spawn_dead[(base + 5) >> 5] >> ((base + 5) & 31) & 1u));
    /* a parent that is not a package row, or has no squad, makes nothing */
    CHECK(campaign_dynamic_spawn(&campaign, base, feet, 0.0f) < 0);
    campaign.spawns[0].squad = CAMPAIGN_NONE;
    campaign_set_dead(&campaign, base + 6);
    CHECK(campaign_dynamic_spawn(&campaign, 0, feet, 0.0f) < 0);
    campaign.spawns[0].squad = 1;
    /* ai_place of the encounter again (CAMP_SPAWN) places the package's rows only: the dead form stays dead, the unused rows stay unused */
    campaign_set_dead(&campaign, base + 7);
    campaign.pending.id = 77; campaign.pending.type = CAMP_SPAWN; campaign.pending.arg = REF_ENCOUNTER(2); campaign.pending.aux = 0; campaign.pending.value = 0;
    campaign.pending_valid = 1; campaign.pending_track = CAMPAIGN_NONE;
    CHECK(campaign_ack(&campaign, 77) == 0);
    CHECK(campaign_spawn_alive(&campaign, 0) && campaign_spawn_alive(&campaign, 1));   /* the package's rows were placed (even the template row) */
    CHECK(!campaign_spawn_alive(&campaign, base + 7));
    CHECK(campaign.state.spawn_original_count[base + 7] == ((1u << CAMPAIGN_DYN_PARENT_SHIFT) | 1u));
    /* a package with no carrier / no infection form gets no rows and keeps its count */
    build(2, 1, 0, 1);
    CHECK(campaign.spawn_count == 1 && campaign.dynamic_count == 0 && campaign_package_spawns(&campaign) == 1);
    CHECK(campaign_dynamic_spawn(&campaign, 0, feet, 0.0f) < 0);
}

/* ai_spawn_actor (ai_script.c:3013 -> encounters.c:1846): a runtime row CLONED from one of the squad's package rows (campaign.h CAMPAIGN_DYN_CLONE), its model / kind its own parent's,
 * kept through a revert / save rebuild; a platoon reference takes the platoon's first squad, an encounter reference places nothing; a package with only an ai_spawn_actor event
 * (no carrier) gets the runtime rows too. */
static void spawn_actor_rows(void) {
    build(4, 2, 1, 1);
    const uint32_t base = campaign_package_spawns(&campaign);
    int row = campaign_dynamic_spawn_actor(&campaign, REF_SQUAD(4, 2));
    CHECK(row == (int)base);
    if (row < 0) return;
    uint32_t parent = campaign_dynamic_parent(&campaign, (uint32_t)row);
    CHECK(parent < base && campaign.spawns[row].kind == campaign.spawns[parent].kind && campaign.spawns[row].model_tag == campaign.spawns[parent].model_tag);
    CHECK(campaign.spawns[row].encounter == 4 && campaign.spawns[row].squad == 2 && campaign_spawn_alive(&campaign, (uint32_t)row));
    CHECK(campaign.state.spawn_original_count[row] == (((parent + 1u) << CAMPAIGN_DYN_PARENT_SHIFT) | CAMPAIGN_DYN_CLONE | 1u));
    CHECK(living_in_squad(4, 2) == 2);   /* the carrier and the new unit */
    /* the revert / save rebuild keeps a clone a clone (a carrier's clone is a carrier, not an infection form) */
    campaign_snapshot_t copy = campaign.state;
    campaign.spawns[row].kind = 99; campaign.spawns[row].model_tag = 0;
    campaign_dynamic_rebuild(&campaign, &copy);
    CHECK(campaign.spawns[row].kind == campaign.spawns[parent].kind && campaign.spawns[row].model_tag == campaign.spawns[parent].model_tag);
    /* a carrier's form row stays a form */
    float feet[3] = { 1, 2, 3 };
    int form = campaign_dynamic_spawn(&campaign, 0, feet, 0.0f);
    CHECK(form == (int)base + 1 && form >= 0 && campaign.spawns[form].kind == GP_INFECTION && !(campaign.state.spawn_original_count[form] & CAMPAIGN_DYN_CLONE));
    /* platoon 0 of encounter 4: its first squad, 2 */
    CHECK(campaign_dynamic_spawn_actor(&campaign, (1u << 30) | 4u) == (int)base + 2);
    /* an encounter reference, a squad with no row, a platoon with no row: nothing */
    CHECK(campaign_dynamic_spawn_actor(&campaign, REF_ENCOUNTER(4)) < 0);
    CHECK(campaign_dynamic_spawn_actor(&campaign, REF_SQUAD(4, 3)) < 0);
    CHECK(campaign_dynamic_spawn_actor(&campaign, (1u << 30) | (5u << 16) | 4u) < 0);
    /* the generation count of a clone row is what the predicates read (ai_living_fraction's original count): 1 */
    CHECK(campaign_dynamic_parent(&campaign, 0) == CAMPAIGN_NONE && campaign_dynamic_parent(&campaign, campaign.spawn_count - 1) == CAMPAIGN_NONE);
    /* no carrier, but an ai_spawn_actor event in the code: the runtime rows exist (campaign_dynamic_enable) */
    free(campaign.storage);
    memset(&campaign, 0, sizeof(campaign));
    campaign.storage = calloc(1, sizeof(campaign_spawn_t) + sizeof(campaign_instruction_t) + 64);
    campaign.spawns = campaign.storage;
    campaign.spawn_count = 1;
    campaign.instructions = (campaign_instruction_t *)(campaign.spawns + 1);
    campaign.instructions[0] = (campaign_instruction_t){ CAMP_OP_EVENT, CAMP_AI, REF_SQUAD(6, 0), 0, (float)CAMP_AI_OP_SPAWN_ACTOR };
    campaign.instruction_count = 1;
    campaign.groups = (campaign_group_t *)(campaign.instructions + 1);
    campaign.spawns[0] = (campaign_spawn_t){ .id = 0, .encounter = 6, .squad = 0, .platoon = 0, .bsp = 0, .kind = GP_ELITE, .faction = GP_COVENANT, .model_tag = 4242u };
    CHECK(campaign_dynamic_enable(&campaign) == CAMPAIGN_DYNAMIC_SPAWNS);
    CHECK(campaign.instructions[0].a == CAMP_AI && campaign.instructions[0].value == (float)CAMP_AI_OP_SPAWN_ACTOR);   /* moved with the storage */
    row = campaign_dynamic_spawn_actor(&campaign, REF_SQUAD(6, 0));
    CHECK(row == 1 && campaign.spawns[1].kind == GP_ELITE && campaign.spawns[1].model_tag == 4242u);
    CHECK(campaign_dynamic_spawn(&campaign, 0, feet, 0.0f) < 0);   /* no infection form template: a carrier pop would make nothing */
    /* level.c script_spawn_actor: the unit gets its squad's unit state; with every runtime row alive nothing is made and nothing is left behind */
    gameplay_init(&gameplay, 1, 3);
    ai_reset(&ai_state, &campaign, &ai_data);
    corpse_init(&corpse_pool);
    memset(corpse_vis, 0, sizeof(corpse_vis));
    script_spawn_actor(REF_SQUAD(6, 0));
    CHECK(campaign_spawn_alive(&campaign, 2) && campaign.spawns[2].encounter == 6 && campaign.spawns[2].squad == 0 && campaign.spawns[2].model_tag == 4242u);   /* no ai.bin here: ai_place_clone is not reached */
    for (unsigned k = 3; k < campaign.spawn_count; k++) script_spawn_actor(REF_SQUAD(6, 0));
    CHECK(campaign_dynamic_spawn_actor(&campaign, REF_SQUAD(6, 0)) < 0);   /* the pool is full of living units */
    script_spawn_actor(REF_SQUAD(6, 0));                                     /* logs, makes nothing */
    script_spawn_actor(REF_ENCOUNTER(6));                                    /* an encounter reference: nothing */
}

static void revert_and_save(unsigned seed) {
    build(2, 1, 1, 1);
    unsigned base = campaign_package_spawns(&campaign);
    static campaign_snapshot_t before, after;
    campaign_save(&campaign, &before);
    static gameplay_t before_combat;
    gameplay_init(&gameplay, 1, seed);
    CHECK(gameplay_copy(&before_combat, &gameplay) == 0);   /* level.c save_checkpoint: the one deep copy */
    burst_case(1, 1, seed);
    unsigned count = (unsigned)burst_count_seen;
    forms_made_properly(count);
    CHECK(carrier_burst_log[2] == 0);
    campaign_save(&campaign, &after);
    static gameplay_t after_combat;
    CHECK(gameplay_copy(&after_combat, &gameplay) == 0);
    /* a checkpoint taken after the burst, then a revert to it: the same forms, once */
    CHECK(campaign_restore(&campaign, &after) == 0);
    CHECK(living_in_squad(2, 1) == count);
    for (uint32_t i = base; i < campaign.spawn_count; i++) if (campaign_spawn_alive(&campaign, i)) CHECK(campaign.spawns[i].encounter == 2 && campaign.spawns[i].model_tag == MODEL_FORM);
    CHECK(gameplay_copy(&gameplay, &after_combat) == 0);   /* restore_checkpoint */
    unsigned resident = forms_resident();
    populate_actors();
    CHECK(forms_resident() == resident && resident == count);   /* no duplicate */
    /* a revert to the checkpoint before it: no form, no ghost row, the carrier alive again */
    CHECK(campaign_restore(&campaign, &before) == 0);
    CHECK(living_in_squad(2, 1) == 1 && campaign_spawn_alive(&campaign, 0));
    for (uint32_t i = base; i < campaign.spawn_count; i++) {
        CHECK(!campaign_spawn_alive(&campaign, i) && campaign.state.spawn_original_count[i] == 0);
        CHECK(campaign.spawns[i].encounter == CAMPAIGN_NONE && campaign.spawns[i].squad == CAMPAIGN_NONE);
    }
    /* the VMU save: header count = the package's, the forms come back in a freshly loaded package of the same map */
    static campaign_snapshot_t saved_state;
    campaign_save(&campaign, &saved_state);
    CHECK(campaign_restore(&campaign, &after) == 0);
    save_t *s = calloc(1, sizeof(*s));
    CHECK(s != NULL);
    if (!s) return;
    s->map = 7; s->difficulty = 1; s->package_id = campaign.package_id; s->script = after;
    s->track_count = 0; s->spawn_count = (uint16_t)campaign_package_spawns(&campaign);
    s->actor_count = 0;
    for (unsigned k = 0; k < 8; k++) s->slots[k].owned = 0;
    static uint8_t blob[SAVE_MAX_BYTES];
    size_t size = save_pack(s, blob, sizeof(blob));
    CHECK(size > 0);
    save_t *loaded = calloc(1, sizeof(*loaded));
    CHECK(loaded && save_unpack(loaded, blob, size) == SAVE_OK);
    CHECK(loaded->spawn_count == base);
    build(2, 1, 1, 1);   /* a fresh load of the same package */
    CHECK(loaded->spawn_count == campaign_package_spawns(&campaign) && loaded->package_id == 0xabcdu);
    static campaign_snapshot_t applied;
    applied = loaded->script;
    campaign_dynamic_rebuild(&campaign, &applied);   /* save_apply */
    CHECK(campaign_restore(&campaign, &applied) == 0);
    CHECK(living_in_squad(2, 1) == count);
    for (uint32_t i = base; i < campaign.spawn_count; i++) if (campaign_spawn_alive(&campaign, i)) {
        CHECK(campaign.spawns[i].encounter == 2 && campaign.spawns[i].squad == 1 && campaign.spawns[i].kind == GP_INFECTION && campaign.spawns[i].bsp == 0);
        CHECK(campaign.state.spawn_original_count[i] == ((1u << CAMPAIGN_DYN_PARENT_SHIFT) | 1u));
    }
    /* a package with no runtime rows saves its own count and nothing else changed */
    build(2, 1, 0, 1);
    s->spawn_count = (uint16_t)campaign_package_spawns(&campaign);
    CHECK(s->spawn_count == 1);
    free(loaded);
    free(s);
}

int main(void) {
    pool_and_spawn_rule();
    /* a carrier of a squad: the placement draws of 3 to 6 forms, and the forms */
    for (unsigned seed = 1; seed <= 24; seed++) {
        build(2, 1, 1, 1);
        burst_case(1, 1, seed * 2654435761u + 7u);
        CHECK(burst_count_seen >= 3.0f && burst_count_seen <= 6.0f);
        CHECK(carrier_burst_log[1] == (unsigned)burst_count_seen && carrier_burst_log[2] == 0);
        CHECK(burst_rng_after != burst_rng_before);   /* it drew */
        forms_made_properly((unsigned)burst_count_seen);
        CHECK(fresh_forms == (unsigned)burst_count_seen);
    }
    /* encounter 0 / squad 0 are real indices (CAMPAIGN_NONE is the absence) */
    build(0, 0, 1, 1);
    burst_case(1, 1, 99);
    CHECK(carrier_burst_log[1] >= 3 && living_in_squad(0, 0) == carrier_burst_log[1]);
    /* no encounter, or no squad (actors.c:2897): the body goes, nothing is drawn, nothing is made */
    build(CAMPAIGN_NONE, 1, 1, 0);
    burst_case(1, 0, 11);
    CHECK(carrier_burst_log[1] == 0 && burst_rng_after == burst_rng_before && forms_resident() == 0);
    build(2, CAMPAIGN_NONE, 1, 0);
    burst_case(1, 0, 12);
    CHECK(carrier_burst_log[1] == 0 && burst_rng_after == burst_rng_before && forms_resident() == 0);
    /* a unit that has no spawn row at all (an id past the package's rows) */
    build(2, 1, 1, 1);
    campaign.spawn_count = 0;
    campaign.dynamic_count = 0;
    {
        const float feet[3] = { 0, 0, 0 }, info[3] = { 4.0f, 0.1f, 0.0f };
        unsigned before = gameplay.rng;
        carrier_burst(5, feet, info);
        CHECK(gameplay.rng == before);
    }
    /* a package with the carrier and no infection form row (the variant is not baked): the draws are made, no form is */
    build(2, 1, 0, 1);
    burst_case(1, 1, 31);
    CHECK(carrier_burst_log[1] >= 3 && carrier_burst_log[2] == carrier_burst_log[1] && forms_resident() == 0);
    /* a carrier whose model had no death clip has no body to delete: no fault */
    build(2, 1, 1, 1);
    burst_case(0, 1, 14);
    CHECK(carrier_burst_log[1] >= 3 && forms_resident() == carrier_burst_log[1]);
    /* no persistent record left: the forms are not made and leave no row (actors.c:2917) */
    build(2, 1, 1, 1);
    {
        memset(carrier_burst_log, 0, sizeof(carrier_burst_log));
        carrier_burst_reset();
        gameplay_init(&gameplay, 1, 5);
        ai_reset(&ai_state, &campaign, &ai_data);
        gameplay.persistent_count = gameplay.persistent_cap;   /* the pool is full */
        for (unsigned k = 0; k < gameplay.persistent_cap; k++) { gameplay.persistent[k].id = 1000u + k; }
        const float feet[3] = { 30, 0, 0 }, info[3] = { 4.0f, 0.1f, 0.0f };
        carrier_burst(0, feet, info);
        carrier_burst_flush();
        CHECK(carrier_burst_log[1] == 4 && carrier_burst_log[2] == 4);
        CHECK(living_in_squad(2, 1) == 1);   /* the carrier row only; campaign_dynamic_spawn rows were released */
        for (uint32_t i = campaign_package_spawns(&campaign); i < campaign.spawn_count; i++) CHECK(campaign.state.spawn_original_count[i] == 0);
    }
    for (unsigned seed = 3; seed < 9; seed++) revert_and_save(seed * 40503u);
    spawn_actor_rows();
    if (fails) return 1;
    puts("carrier burst: ok");
    return 0;
}
'''


def level_source():
    return (ROOT / "src/level.c").read_text(encoding="utf8")


def sliced(source, start, end):
    a = source.index(start)
    return source[a:source.index(end, a)]


class CarrierBurstWiring(unittest.TestCase):
    def test_combat_event_hands_the_burst_to_carrier_burst(self):
        source = level_source()
        body = re.search(r"^static void combat_event\(.*?^\}", source, re.M | re.S).group()
        self.assertIn("kind==GP_EVENT_CARRIER_BURST", body)
        self.assertIn("carrier_burst(id,pos,target)", body)
        burst = sliced(source, "static unsigned carrier_burst(", "static void combat_event(")
        self.assertIn("corpse_remove(&corpse_pool,cs)", burst)            # object_delete
        self.assertIn("row->encounter==CAMPAIGN_NONE || row->squad==CAMPAIGN_NONE", burst)   # actors.c:2897
        self.assertIn("gameplay_burst_form(&gameplay,offset,velocity)", burst)   # one placement draw per form
        self.assertIn("campaign_dynamic_spawn(&campaign,q->parent,q->at,q->yaw)", burst)   # the runtime row in the carrier's encounter and squad
        self.assertIn("ai_place_spawned(", burst)
        self.assertIn("a->target=-1;a->last_seen=2.0f", burst)             # alert
        self.assertNotIn("gameplay_spawn(", burst)                         # the actor is made by populate_actors, never inside the update that popped the carrier

    def test_the_update_flushes_the_burst_and_a_revert_drops_it(self):
        source = level_source()
        self.assertRegex(source, r"gameplay_update\(&gameplay,dt,feet,&combat_world\)\);(?:[^\n]*\n\s*){1,4}PROFILE_JOB\(FP_AI, carrier_burst_flush\(\)\)")
        revert = sliced(source, "static int restore_checkpoint(void) {", "/* ---- the campaign save on the VMU")
        self.assertIn("carrier_burst_reset()", revert)
        self.assertIn("campaign_dynamic_enable(&campaign)", source)
        self.assertIn("s->spawn_count=(uint16_t)campaign_package_spawns(&campaign)", source)
        self.assertIn("s->spawn_count!=campaign_package_spawns(&campaign)", source)

    def test_it_is_written_down(self):
        if not (ROOT / "docs/archive/campaign/CAMPAIGN_RUNTIME.md").exists():
            self.skipTest("docs/archive is git-ignored")
        docs = (ROOT / "docs/archive/campaign/CAMPAIGN_RUNTIME.md").read_text(encoding="utf8")
        self.assertIn("Carrier burst", docs)
        self.assertIn("GP_EVENT_CARRIER_BURST", docs)
        self.assertIn("campaign_dynamic_spawn", docs)


class CarrierBurstHarness(unittest.TestCase):
    def test_burst_over_gameplay_c_pop(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc not installed")
        source = level_source()
        harness = HARNESS % {
            "corpse_state": sliced(source, "static corpse_pool_t corpse_pool;", "/* The weapon overlay an actor shows"),
            "burst": sliced(source, "_Static_assert(GP_INFECTION==CAMPAIGN_KIND_INFECTION", "/* ---- FIREFIGHT piece B (firefight_waves.h"),   # the carrier code ends where the FIREFIGHT director begins
            "spawn_actor": sliced(source, "/* ai_spawn_actor (ai_script.c:3013 -> encounters.c:1846", "static int campaign_events(float dt) {"),
        }
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "carrier_burst.c"
            exe = Path(tmp) / "carrier_burst.exe"
            src.write_text(harness, encoding="utf8")
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Wno-unused-function", "-Wno-unused-variable", "-Werror", "-Dmemalign(a,n)=malloc(n)",
                            "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(src),
                            *[str(ROOT / "src" / name) for name in ("ai.c", "ai_nav.c", "anim.c", "campaign.c", "corpse.c", "gameplay.c", "weapon.c", "collision.c", "savegame.c")],
                            str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"),
                            "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True, cwd=ROOT)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("carrier burst: ok", run.stdout)


if __name__ == "__main__":
    unittest.main()
