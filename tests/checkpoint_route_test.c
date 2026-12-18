/* Host test, work item H (checkpoint audit): the a30 campaign package driven through its first area, the cave and the bridge control with the REAL vehicle table (src/vehicle.c over the
 * built vehicles.bin + vehpaths.bin) and the REAL device model (src/devices.c over the package's machine table and campaign/controls.bin), and the player dying at chosen moments.
 *   checkpoint_route_test <a30.dccp> <vehicles.bin> <vehpaths.bin> <controls.bin>
 *   gcc -std=gnu17 -O2 -ffast-math -Wall -Wextra -Werror -Wno-unused-function -Dmemalign(a,n)=malloc(n) -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/checkpoint_route_test.c src/campaign.c \
 *       src/devices.c src/collision.c src/anim.c src/save_world.c src/savegame.c third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm
 * It includes tests/dropship_route_test.c (its hooks: the frame hook that ticks the vehicles and binds the squads, the event hook that applies CAMP_OBJECT / CAMP_VEHICLE) and adds what a
 * checkpoint is made of in src/level.c: a CAMP_CHECKPOINT takes (campaign_save, the vehicle table, the device table) after campaign_ack advanced the script (save_checkpoint); a death
 * is restore_checkpoint (campaign_restore, the tables back); a quit and CONTINUE is save_world_capture_* -> save_pack -> save_unpack -> save_world_apply_* -> campaign_restore.
 * The route is a list of steps (visit a volume for N frames, or pull the bridge control), so a revert resumes it at the step and frame the checkpoint was taken in: the player who died
 * stands where he was when the checkpoint was written and does what the route does next. The end state of a run that died (or quit and continued) is compared with the end state of
 * the run that did not: the script (every track's pc, the bits, the globals), the device groups and machines, the vehicle table. A checkpoint that forgot something shows up as a difference.
 * Proves: dying right after the bridge control was used puts the group, the machine and the "changed once" flag back and the cave waits for the control again; a checkpoint taken after
 * the use keeps the bridge out; dying with a dropship in the air and its squad aboard replays the wave to the same end; the VMU save (F11) does the same.
 * OpenCE: saved games/game_state.c game_state_save / game_state_revert / game_state_save_to_persistent_storage (the whole image: objects, device groups, hs state), main/main.c
 * main_save_map_* / main_lost_map_private -> game_state_revert, devices/device_controls.c control_toggle (group change, "change only once"). Not covered here (level.c is not host
 * linkable): the glue, which tests/test_campaign_integration.py and tests/test_vehicle_draw.py run from the real functions. */
#include <stdarg.h>
#define DROPSHIP_ROUTE_LIBRARY
#include "dropship_route_test.c"
#include "devices.h"
#include "save_world.h"

/* ---- the level's device layer, stood in by devices.c ---- */
static devices_t dev;
static device_controls_t controls;
static float dacc;
static unsigned bridge_name;

static const float ident[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };

static void devices_reset(const campaign_t *c) {
    devices_init(&dev);
    devices_load_scenario(&dev, c->doors, c->door_count, c->groups, c->group_count);
    if (controls.count) {
        CHECK(devices_bind(&dev, controls.c[0].id, controls.c[0].pos, ident) == 0);
        device_control_bind(&controls, 0, ident, NULL);
    }
    dacc = 0.0f;
}

/* level.c campaign_events, CAMP_DOOR */
static unsigned long g_total;
static void forward_door(const campaign_event_t *e) {
    if (e->aux == CAMP_DOOR_POWER) devices_set_power(&dev, e->arg, e->value);
    else if (e->aux == CAMP_DOOR_AUTOMATIC) devices_set_automatic(&dev, e->arg, e->value != 0);
    else if (e->aux == CAMP_DOOR_POSITION_IMMEDIATE) devices_set_actual_position(&dev, e->arg, e->value);
    else if (e->aux == CAMP_DOOR_GROUP) devices_group_set(&dev, e->arg, e->value);
    else if (e->aux == CAMP_DOOR_GROUP_IMMEDIATE) devices_group_set_immediate(&dev, e->arg, e->value);
    else devices_set_desired_position(&dev, e->arg, e->value);
}

/* level.c campaign_step: device_group_get is the device model's group, fed to the script each frame before campaign_update */
static void route_devices_frame(campaign_t *c, float dt) {
    for (dacc += dt * 30.0f; dacc >= 1.0f; dacc -= 1.0f) devices_update(&dev, DEVICE_TICK, NULL, 0);
    for (uint32_t k = 0; k < c->group_count && k < CAMPAIGN_MAX_GROUPS && k < dev.group_count; k++) c->group_value[k] = devices_group_get(&dev, k);
}

/* ---- checkpoints ---- */
typedef struct {
    int step, frame;                   /* where the route resumes: the step and the first frame to run */
    unsigned ordinal;
    unsigned long total;               /* g_total when it was written */
    campaign_snapshot_t script;
    vehicles_t vs;
    devices_t dev;
    float dacc;
    /* the host driver's own books (dropship_route_test.c), put back so its checks keep their footing; none of them is game state */
    ship_t ships[CAMPAIGN_MAX_OBJECTS];
    visit_t visits[32];
    unsigned visit_count;
    unsigned long vticks;
    float vacc;
    int last_bsp, sim_frames;
} ckpt_t;
#define CK_MAX 80
static ckpt_t *cks[CK_MAX];
static unsigned ck_count;
static int g_step, g_frame;
static unsigned long g_total;

static void ckpt_take(campaign_t *c) {
    if (ck_count >= CK_MAX) return;
    ckpt_t *k = calloc(1, sizeof(*k));
    CHECK(k != NULL);
    if (!k) return;
    k->step = g_step; k->frame = g_frame + 1; k->ordinal = ck_count; k->total = g_total;
    campaign_save(c, &k->script);
    k->vs = vs; k->dev = dev; k->dacc = dacc;
    memcpy(k->ships, ships, sizeof(ships)); memcpy(k->visits, visits, sizeof(visits));
    k->visit_count = visit_count; k->vticks = vticks; k->vacc = vacc; k->last_bsp = last_bsp; k->sim_frames = sim_frames;
    cks[ck_count++] = k;
}
static void books_put_back(const ckpt_t *k) {
    memcpy(ships, k->ships, sizeof(ships)); memcpy(visits, k->visits, sizeof(visits));
    visit_count = k->visit_count; vticks = k->vticks; vacc = k->vacc; last_bsp = k->last_bsp; sim_frames = k->sim_frames;
    g_step = k->step; g_frame = k->frame;
}
/* level.c restore_checkpoint + the BSP load that follows (vehicle_checkpoint_apply): the script, the device table and the vehicle table come back */
static void revert_to(campaign_t *c, const ckpt_t *k) {
    CHECK(campaign_restore(c, &k->script) == 0);
    dev = k->dev; dacc = k->dacc;
    vs = k->vs;
    books_put_back(k);
}
/* quit to the title and CONTINUE: what save_build writes from the checkpoint, through the file format, and what save_apply + restore_checkpoint put back */
static save_t *saved, *loaded;
static int continue_keeps_sounds;   /* the one thing the file does not hold: a line still playing (scripts that wait for it); a scenario puts it back to prove nothing else is lost */
static void continue_from(campaign_t *c, const ckpt_t *k) {
    static uint8_t blob[SAVE_MAX_BYTES];
    if (!saved) { saved = calloc(1, sizeof(*saved)); loaded = calloc(1, sizeof(*loaded)); }
    static devices_t scenario;
    devices_init(&scenario);
    devices_load_scenario(&scenario, c->doors, c->door_count, c->groups, c->group_count);
    memset(saved, 0, sizeof(*saved));
    saved->map = 1; saved->difficulty = (uint8_t)k->script.difficulty; saved->bsp = (uint16_t)k->script.bsp; saved->package_id = c->package_id;
    saved->script = k->script;
    memset(saved->script.sound_remaining, 0, sizeof(saved->script.sound_remaining));
    for (int i = 0; i < 32; i++) saved->script.sound_tags[i] = CAMPAIGN_NONE;
    saved->track_count = (uint16_t)c->track_count; saved->spawn_count = (uint16_t)c->spawn_count;
    saved->weapon_kind = 0;
    save_world_capture_devices(saved, &k->dev, &scenario);
    int32_t spawn_of_slot[32];
    for (int i = 0; i < 32; i++) spawn_of_slot[i] = i;   /* this driver's actor slot k is spawn k (ride_slot) */
    save_world_capture_vehicles(saved, &k->vs, spawn_of_slot, 32);
    const size_t size = save_pack(saved, blob, sizeof(blob));
    CHECK(size > 0 && size <= SAVE_MAX_BYTES);
    CHECK(save_unpack(loaded, blob, size) == SAVE_OK);
    CHECK(campaign_restore(c, &loaded->script) == 0);
    if (continue_keeps_sounds) { memcpy(c->state.sound_tags, k->script.sound_tags, sizeof(c->state.sound_tags)); memcpy(c->state.sound_remaining, k->script.sound_remaining, sizeof(c->state.sound_remaining)); }
    devices_init(&dev);
    devices_load_scenario(&dev, c->doors, c->door_count, c->groups, c->group_count);
    save_world_apply_devices(&dev, loaded);
    if (controls.count) { CHECK(devices_bind(&dev, controls.c[0].id, controls.c[0].pos, ident) == 0); device_control_bind(&controls, 0, ident, NULL); }
    dacc = 0.0f;
    CHECK(save_world_apply_vehicles(&vs, loaded, &defs) == (int)loaded->vehicle_count);
    books_put_back(k);
    last_bsp = (int)k->script.bsp;   /* the BSP the table belongs to (vehicle_checkpoint_apply: vehicles_bsp == vehicle_bsp) */
    printf("continue: %zu bytes (%u vehicles, %u riders, %u device rows, %u group rows)\n", size, loaded->vehicle_count,
           (unsigned)({ unsigned n = 0; for (unsigned i = 0; i < loaded->vehicle_count; i++) n += loaded->vehicles[i].rider_count; n; }), loaded->device_count, loaded->group_count);
}

/* ---- the route: a list of steps, each a volume the player stands in for N frames of dt seconds (a30_visit), or the pull of the bridge control ---- */
enum { STEP_START, STEP_VISIT, STEP_PRESS };
typedef struct { int kind; const char *volume; unsigned frames; float dt; } step_t;
static const step_t route[] = {
    { STEP_START, "start", 700, 1.0f / 30.0f },                 /* cutscene_intro: 635 ticks with the player in lz_lifeboat */
    { STEP_VISIT, "lz_bridge", 120, .25f }, { STEP_VISIT, "first_arrival", 240, .25f }, { STEP_VISIT, "first_trigger_1", 240, .25f }, { STEP_VISIT, "first_welcome", 240, .25f },
    { STEP_VISIT, "first_defend", 240, .25f }, { STEP_VISIT, "first_back_lz", 240, .25f }, { STEP_VISIT, "cave_entrance", 240, .25f }, { STEP_VISIT, "cave_floor_entrance", 240, .25f },
    { STEP_VISIT, "cave_gap", 240, .25f },
    { STEP_PRESS, "bridge_control", 1, 0 },                      /* the action key on the control (device_control_touch) */
    { STEP_VISIT, "cave_gap", 30, .25f }, { STEP_VISIT, "cave_floor_exit", 120, .25f }, { STEP_VISIT, "bsp0,1", 60, .25f }, { STEP_VISIT, "cave_floor_exit", 30, .25f },
    { STEP_VISIT, "cave_exit", 120, .25f },
};
#define ROUTE_N ((int)(sizeof(route) / sizeof(route[0])))
#define STEP_CAVE_GAP 9
#define STEP_PRESS_AT 10
#define STEP_EXIT 15

static unsigned movies_seen[3], checkpoints_seen;
static unsigned long press_total = (unsigned long)-1;
static unsigned presses;
static uint32_t cave_wait_pc;

static unsigned long death_frame;
static int (*die_when)(campaign_t *c);
static int (*die_how)(campaign_t *c, ckpt_t *last);   /* the death or the quit: 1 when it was done */
static int died;

static int step_position(campaign_t *c, const step_t *s, int frame, float pos[3]) {
    static const float far_away_[3] = { 10000, 10000, 10000 };
    if (frame < 0 && s->kind == STEP_VISIT) { memcpy(pos, far_away_, 12); return 1; }   /* a30_visit's first frame clears the BSP switch overlap latch */
    if (s->kind == STEP_START) {
        const campaign_point_t *start = campaign_start_point(c, 0);
        CHECK(start != NULL);
        if (!start) return 0;
        memcpy(pos, start->pos, 12);
        return 1;
    }
    CHECK(named_volume(c, s->volume, pos));
    pos[2] += 0.1f;
    return 1;
}

static int cave_waits_on_the_control(const campaign_t *c);
static void run_route(campaign_t *c) {
    while (g_step < ROUTE_N && c->state.status != CAMP_FINISHED) {
        const step_t *s = &route[g_step];
        if (s->kind == STEP_PRESS) {
            if (g_frame <= 0) {
                const unsigned t = a30_track(c, "mission_cave");
                cave_wait_pc = c->state.pc[t];
                CHECK(cave_waits_on_the_control(c));   /* nobody has pulled it yet: the cave sits on the wait for device group 1 */
                CHECK(device_control_touch(&dev, &controls.c[0]) == 1);   /* group 1 (bridge_control_position) goes to 1, once */
                ++presses; press_total = g_total;
            }
            g_step++; g_frame = -1;
            continue;
        }
        if (g_frame >= (int)s->frames) { g_step++; g_frame = -1; continue; }
        float pos[3];
        if (!step_position(c, s, g_frame, pos)) return;
        if (g_frame < 0) simulate_frame(c, pos, s->kind == STEP_START ? 0.0f : 0.0f, movies_seen, &checkpoints_seen);
        else { ++sim_frames; simulate_frame(c, pos, s->dt, movies_seen, &checkpoints_seen); }
        g_frame++; g_total++;
        if (die_when && !died && ck_count && die_when(c)) {
            died = 1;
            death_frame = g_total;
            CHECK(die_how(c, cks[ck_count - 1]));   /* main_lost_map_private -> game_state_revert: the LAST checkpoint */
        }
    }
}

static void checkpoint_hook(campaign_t *c, const campaign_event_t *e) {
    if (e->type == CAMP_DOOR) forward_door(e);
    event_hook_fn(c, e);
    if (e->type == CAMP_CHECKPOINT && e->aux != 3) ckpt_take(c);
}
static void checkpoint_frame(campaign_t *c, float dt) {
    route_devices_frame(c, dt);
    frame_hook_fn(c, dt);
}

static void run_reset(campaign_t *c) {
    for (unsigned i = 0; i < ck_count; i++) free(cks[i]);
    ck_count = 0;
    campaign_start(c, 2);
    c->cl_status = fake_cl_status;
    memset(c->group_value, 0, sizeof(c->group_value));
    memset(c->landing, 0, sizeof(c->landing));
    vehicles_init(&vs);
    memset(ships, 0, sizeof(ships)); memset(visits, 0, sizeof(visits)); visit_count = 0;
    memset(stuck, 0, sizeof(stuck)); overflow_erased = overflow_stuck = 0;
    vticks = 0; vacc = 0.0f; last_bsp = -1; sim_frames = 0; stray_riders = 0; max_pinned = 0;
    devices_reset(c);
    g_step = 0; g_frame = -1; g_total = 0; died = 0; die_when = NULL; die_how = NULL; presses = 0; press_total = (unsigned long)-1; cave_wait_pc = 0;
    memset(movies_seen, 0, sizeof(movies_seen)); checkpoints_seen = 0;
}

/* ---- what the end of a run is compared on ---- */
typedef struct {
    campaign_snapshot_t script;
    float group[DEVICE_GROUPS];
    uint8_t group_flags[DEVICE_GROUPS];
    float position[DEVICE_NAMES], power[DEVICE_NAMES];
    vehicles_t vs;
    unsigned checkpoints_at_end;
} final_t;
static void final_take(const campaign_t *c, final_t *f) {
    memset(f, 0, sizeof(*f));
    campaign_save(c, &f->script);
    memset(f->script.sound_remaining, 0, sizeof(f->script.sound_remaining));
    for (int i = 0; i < 32; i++) f->script.sound_tags[i] = CAMPAIGN_NONE;
    for (unsigned k = 0; k < dev.group_count; k++) { f->group[k] = dev.groups[k].value; f->group_flags[k] = dev.groups[k].flags; }
    for (unsigned k = 0; k < DEVICE_NAMES; k++) { f->position[k] = dev.dev[k].position; f->power[k] = dev.dev[k].power; }
    f->vs = vs;
    f->checkpoints_at_end = ck_count;
}
static int vehicles_alike(const vehicles_t *a, const vehicles_t *b, const char *what) {
    int ok = 1;
    for (int i = 0; i < VEHICLE_MAX; i++) {
        const vehicle_t *x = &a->v[i], *y = &b->v[i];
        if (x->created != y->created) { fprintf(stderr, "%s: slot %d created %d vs %d\n", what, i, x->created, y->created); ok = 0; continue; }
        if (!x->created) continue;
        int same = x->type == y->type && x->placement == y->placement && x->enterable == y->enterable && x->parent == y->parent && x->flags == y->flags && x->path_state == y->path_state &&
                   (x->path_state != VEH_PATH_PLAY || x->path_tick == y->path_tick) && x->path_index == y->path_index   /* save_world.c keeps path_tick only for a ship on a path; a finished path leaves a stale value nothing reads (ship_tick, vehicle_recording_time) */ && x->door_state == y->door_state && x->pilot == y->pilot;
        same = same && fabsf(x->com[0] - y->com[0]) < 1e-3f && fabsf(x->com[1] - y->com[1]) < 1e-3f && fabsf(x->com[2] - y->com[2]) < 1e-3f;
        for (int s = 0; s < VEHICLE_MAX_SEATS; s++) same = same && x->rider[s] == y->rider[s] && x->rider_spawn[s] == y->rider_spawn[s];
        if (!same) { fprintf(stderr, "%s: vehicle slot %d (placement %u) differs\n", what, i, x->placement); ok = 0; }
    }
    return ok;
}
static int finals_alike(const final_t *a, const final_t *b, const char *what, int exact_waits) {
    int ok = 1;
    const float eps = exact_waits == 1 ? 1e-4f : 0.05f;   /* a saved game keeps a machine's position, not its velocity: the ones still moving at the end (the looping beam emitters) are a few hundredths apart */
    const campaign_snapshot_t *x = &a->script, *y = &b->script;
    for (unsigned i = 0; i < CAMPAIGN_MAX_TRACKS; i++)
        if (x->pc[i] != y->pc[i] || (exact_waits && x->wait[i] != y->wait[i]) || ((x->dormant[i >> 5] ^ y->dormant[i >> 5]) >> (i & 31) & 1u)) { fprintf(stderr, "%s: track %u differs (pc %u/%u wait %g/%g)\n", what, i, x->pc[i], y->pc[i], x->wait[i], y->wait[i]); ok = 0; }
    if (memcmp(x->spawn_active, y->spawn_active, sizeof(x->spawn_active)) || memcmp(x->spawn_dead, y->spawn_dead, sizeof(x->spawn_dead))) { fprintf(stderr, "%s: placed / dead units differ\n", what); ok = 0; }
    if (memcmp(x->object_touched, y->object_touched, sizeof(x->object_touched)) || memcmp(x->object_alive, y->object_alive, sizeof(x->object_alive))) { fprintf(stderr, "%s: created / destroyed objects differ\n", what); ok = 0; }
    if (memcmp(x->globals, y->globals, sizeof(x->globals))) { fprintf(stderr, "%s: globals differ\n", what); ok = 0; }
    if (memcmp(x->door_position, y->door_position, sizeof(x->door_position)) || memcmp(x->door_power, y->door_power, sizeof(x->door_power))) { fprintf(stderr, "%s: door state differs\n", what); ok = 0; }
    if (memcmp(x->spawn_original_count, y->spawn_original_count, sizeof(x->spawn_original_count))) { fprintf(stderr, "%s: placement counts differ\n", what); ok = 0; }
    if (x->bsp != y->bsp || x->stage != y->stage || x->status != y->status || x->objective != y->objective || x->random_seed != y->random_seed || memcmp(x->conv_status, y->conv_status, sizeof(x->conv_status))) {
        fprintf(stderr, "%s: bsp/stage/status/objective/seed/conversations differ\n", what); ok = 0;
    }
    if (memcmp(x->nav, y->nav, sizeof(x->nav))) { fprintf(stderr, "%s: nav points differ\n", what); ok = 0; }
    for (unsigned k = 0; k < DEVICE_GROUPS; k++)
        if (fabsf(a->group[k] - b->group[k]) > eps || a->group_flags[k] != b->group_flags[k]) { fprintf(stderr, "%s: device group %u differs (%g/%u vs %g/%u)\n", what, k, a->group[k], a->group_flags[k], b->group[k], b->group_flags[k]); ok = 0; }
    for (unsigned k = 0; k < DEVICE_NAMES; k++)
        if (fabsf(a->position[k] - b->position[k]) > eps || fabsf(a->power[k] - b->power[k]) > eps) { fprintf(stderr, "%s: machine %u differs (%g/%g vs %g/%g)\n", what, k, a->position[k], a->power[k], b->position[k], b->power[k]); ok = 0; }
    return vehicles_alike(&a->vs, &b->vs, what) && ok;
}

/* ---- the deaths ---- */
static int cave_waits_on_the_control(const campaign_t *c) {
    const campaign_instruction_t *in = c->instructions + c->state.pc[a30_track(c, "mission_cave")];
    int on_group = 0;
    for (uint32_t k = 0; in->op == CAMP_OP_WAIT && k < in->b; ++k) on_group |= c->predicates[in->a + k].op == CAMP_P_GROUP && c->predicates[in->a + k].arg == 1;
    return on_group;
}
static int after_press(campaign_t *c) { (void)c; return press_total != (unsigned long)-1 && g_total == press_total + 3; }   /* three 0.25 s frames after the pull */
static int late_after_bridge(campaign_t *c) { (void)c; return g_step == STEP_EXIT - 3 && g_frame == 40; }                    /* in cave_floor_exit, after save_cave_floor_exit, before the BSP switch */
static int ship_with_riders(const vehicles_t *t) {
    for (int i = 0; i < VEHICLE_MAX; i++)
        if (t->v[i].created && t->v[i].type == DROPSHIP_TYPE && t->v[i].path_state == VEH_PATH_PLAY && vehicle_rider_count(&t->v[i]) >= 3) return 1;
    return 0;
}
static unsigned riders_aboard(const vehicles_t *t) {
    unsigned n = 0;
    for (int i = 0; i < VEHICLE_MAX; i++) if (t->v[i].created && t->v[i].type == DROPSHIP_TYPE) n += (unsigned)vehicle_rider_count(&t->v[i]);
    return n;
}
static unsigned ships_flying(const vehicles_t *t) {
    unsigned n = 0;
    for (int i = 0; i < VEHICLE_MAX; i++) n += t->v[i].created && t->v[i].path_state == VEH_PATH_PLAY;
    return n;
}
/* the death in a wave: the LAST checkpoint holds the squads in the air (at least two ships on a path and eight riders aboard) and a ship with its squad is flying now, a little later */
static int mid_wave(campaign_t *c) {
    (void)c;
    if (!ck_count) return 0;
    const ckpt_t *last = cks[ck_count - 1];
    return ships_flying(&last->vs) >= 2 && riders_aboard(&last->vs) >= 6 && ship_with_riders(&vs) && g_total > last->total + 40;   /* 6 riders: heroic places the AVERAGE of a squad's min_count and max_count since 44c4d5f (it was 8 with the full rows) */
}

/* what the world was at the moment of the death, and the checks a scenario wants right after the revert */
typedef struct { campaign_snapshot_t script; vehicles_t vs; float group1, bridge; unsigned riders; int wave; } death_t;
static death_t at_death;
static unsigned death_ck;
static void (*after_revert)(campaign_t *c, const ckpt_t *last);

static void death_note(campaign_t *c) {
    campaign_save(c, &at_death.script);
    at_death.vs = vs;
    at_death.group1 = dev.groups[1].value; at_death.bridge = dev.dev[bridge_name].position;
    at_death.riders = riders_aboard(&vs); at_death.wave = ship_with_riders(&vs);
    death_ck = ck_count ? ck_count - 1 : 0;
}
static int die_revert(campaign_t *c, ckpt_t *last) {
    death_note(c);
    revert_to(c, last);
    if (after_revert) after_revert(c, last);
    return 1;
}
static int die_continue(campaign_t *c, ckpt_t *last) {
    death_note(c);
    continue_from(c, last);
    if (after_revert) after_revert(c, last);
    return 1;
}

/* the checks */
/* argv[5] "bypass": the bridge scene is bypassed, so its checkpoint is written at the pull */
static int bridge_bypassed;
/* died right after the pull; the checkpoint is from before it, or from the pull when bypassed */
static void check_cave_before_the_pull(campaign_t *c, const ckpt_t *last) {
    CHECK(at_death.group1 == 1.0f);                                          /* the pull had happened */
    if (bridge_bypassed) {   /* the revert keeps the pull: bridge out, control spent */
        CHECK(dev.groups[1].value == 1.0f && (dev.groups[1].flags & DEVICE_GROUP_CHANGED));
        CHECK(dev.dev[bridge_name].position == 1.0f);
        CHECK(!device_can_change_position(&dev, controls.c[0].id));
    } else {   /* and is undone: the control is whole again */
        CHECK(dev.groups[1].value == 0.0f && !(dev.groups[1].flags & DEVICE_GROUP_CHANGED));
        CHECK(dev.dev[bridge_name].position == 0.0f);
        CHECK(device_can_change_position(&dev, controls.c[0].id));
    }
    CHECK(c->state.pc[a30_track(c, "mission_cave")] == last->script.pc[a30_track(c, "mission_cave")]);   /* the cave script is where the checkpoint left it */
}
static void check_cave_after_the_pull(campaign_t *c, const ckpt_t *last) {    /* died in the cave floor exit, after the pull; the checkpoint is from after it */
    (void)c;
    CHECK(last->dev.groups[1].value > 0.0f);
    CHECK(dev.groups[1].value == last->dev.groups[1].value && (dev.groups[1].flags & DEVICE_GROUP_CHANGED) && dev.dev[bridge_name].position == last->dev.dev[bridge_name].position);
    CHECK(!device_can_change_position(&dev, controls.c[0].id));               /* spent: the revert does not give the pull back */
    CHECK(dev.dev[bridge_name].position > 0.0f);                              /* and the bridge is on its way out, not retracted */
}
static void check_wave(campaign_t *c, const ckpt_t *last) {
    CHECK(at_death.wave && at_death.riders >= 3);                             /* a ship was in the air with its squad when the player died */
    CHECK(ships_flying(&last->vs) >= 2 && riders_aboard(&last->vs) >= 6);       /* and the checkpoint has ships mid path and riders aboard to bring back */
    printf("  the checkpoint holds %u ships on a path and %u riders aboard; the revert brought them back\n", ships_flying(&vs), riders_aboard(&vs));
    CHECK(!memcmp(&vs, &last->vs, sizeof(vs)));                               /* and the table is the checkpoint's, bit for bit (continue: the rows the file holds) */
    CHECK(riders_aboard(&vs) == riders_aboard(&last->vs));
    CHECK(!ship_with_riders(&vs) || ship_with_riders(&last->vs));
    (void)c;
}
static void check_wave_continue(campaign_t *c, const ckpt_t *last) {
    CHECK(at_death.wave && at_death.riders >= 3);
    CHECK(vehicles_alike(&vs, &last->vs, "continue") && riders_aboard(&vs) == riders_aboard(&last->vs));
    CHECK(ships_flying(&last->vs) >= 2 && ships_flying(&vs) == ships_flying(&last->vs) && riders_aboard(&vs) >= 6);   /* the ships come back mid path with their squads */
    for (int i = 0; i < VEHICLE_MAX; i++)                                        /* aboard by spawn id, no actor slot until the units are resident */
        for (int k = 0; k < VEHICLE_MAX_SEATS; k++) if (vs.v[i].created && vs.v[i].rider[k] == 2) CHECK(vs.v[i].rider_spawn[k] != 0);
    (void)c;
}

static int run_scenario(campaign_t *c, final_t *a, const char *name, int (*when)(campaign_t *), int (*how)(campaign_t *, ckpt_t *), void (*check)(campaign_t *, const ckpt_t *), int exact_waits) {
    final_t b;
    run_reset(c);
    die_when = when; die_how = how; after_revert = check;
    run_route(c);
    CHECK(died);
    final_take(c, &b);
    const int same = finals_alike(a, &b, name, exact_waits);
    CHECK(same);
    CHECK(c->state.status == CAMP_PLAYING && !c->error[0] && c->state.bsp == 1);
    printf("%s: died at frame %lu of the route (checkpoint #%u of %u), the run ended in the same state as the one without a death: %s\n", name, death_frame, death_ck, ck_count, same ? "yes" : "NO");
    return same;
}

#ifndef CHECKPOINT_ROUTE_LIBRARY   /* tests/a30_full_route_test.c includes this file for its device layer, route and checkpoints and runs its own main */
int main(int argc, char **argv) {
    if (argc < 5) {
        fprintf(stderr, "usage: checkpoint_route_test <a30.dccp> <vehicles.bin> <vehpaths.bin> "
                        "<controls.bin> [scene|bypass]\n");
        return 2;
    }
    bridge_bypassed = argc > 5 && strcmp(argv[5], "bypass") == 0;
    size_t vsize, psize, csize;
    void *vblob = slurp(argv[2], &vsize), *pblob = slurp(argv[3], &psize), *cblob = slurp(argv[4], &csize);
    if (!vblob || !pblob || !cblob || vehicles_load(&defs, vblob, vsize) != VEHICLE_LOAD_OK || vehicle_paths_load(&defs, pblob, psize) != VEHICLE_LOAD_OK ||
        device_controls_parse(&controls, cblob, csize) != 0) { fprintf(stderr, "cannot load the a30 files\n"); return 2; }
    defs.seat_markers = markers;
    memset(markers, 0, sizeof(markers));
    for (unsigned s = 0; s < defs.types[DROPSHIP_TYPE].seat_count; s++) {
        vehicle_marker_t *m = &markers[DROPSHIP_TYPE * VEHICLE_MAX_SEATS + s];
        m->ok = 1; m->pos[2] = -0.4f; m->r[0] = m->r[4] = m->r[8] = 1.0f;
    }
    CHECK(controls.count == 1);
    static campaign_t c;
    int result = campaign_load(&c, argv[1]);
    CHECK(result == 0);
    if (result != 0) return 1;
    for (uint32_t i = 0; i < c.door_count; i++) if (c.doors[i].type == 1 && c.doors[i].position_group == 1) bridge_name = c.doors[i].object_name;
    CHECK(bridge_name != 0);
    c.vehicle_query = query;
    frame_hook = checkpoint_frame;
    event_hook = checkpoint_hook;
    protect_spawn = riding_spawn;

    /* ---- A: nobody dies ---- */
    static final_t a;
    run_reset(&c);
    run_route(&c);
    CHECK(c.state.status == CAMP_PLAYING && !c.error[0] && c.state.bsp == 1);
    CHECK(!a30_dormant(&c, "mission_cliff") && !a30_dormant(&c, "mission_rubble") && !a30_dormant(&c, "mission_river"));   /* the three missions are awake: the player reached the cave exit */
    /* the control was pulled once (group 1 out, the bridge sliding, "changed once" set); mission_cave then snaps it back after the BSP switch (device_set_position_immediate, OpenCE
     * devices.c device_set_actual_position -> device_group_set_actual_value), the flag stays and the control is spent */
    CHECK(presses == 1 && dev.groups[1].value == 0.0f && (dev.groups[1].flags & DEVICE_GROUP_CHANGED) && dev.dev[bridge_name].position == 0.0f);
    CHECK(!device_can_change_position(&dev, controls.c[0].id));
    const unsigned total_checkpoints = ck_count;
    int before_pull = -1, after_pull = -1;
    for (unsigned i = 0; i < ck_count; i++) {
        if (!(cks[i]->dev.groups[1].flags & DEVICE_GROUP_CHANGED)) before_pull = (int)i;
        else if (cks[i]->dev.groups[1].value > 0.0f && after_pull < 0) after_pull = (int)i;
    }
    CHECK(total_checkpoints >= 12 && before_pull >= 0 && after_pull > before_pull);   /* a30 saves in the cave floor before the control and again at the floor exit, after it */
    printf("route without a death: %lu frames, %u checkpoints (#%d is the last before the pull, #%d the first after it), bsp %u, %u dropship squads loaded\n", g_total, total_checkpoints,
           before_pull, after_pull, (unsigned)c.state.bsp, (unsigned)seen_ops[CAMP_VEH_LOAD_SQUAD]);
    for (unsigned i = 0; i < ck_count; i++) {
        unsigned live = 0, flying = 0;
        for (int v = 0; v < VEHICLE_MAX; v++) { live += cks[i]->vs.v[v].created; flying += cks[i]->vs.v[v].created && cks[i]->vs.v[v].path_state == VEH_PATH_PLAY; }
        printf("  ck %u: step %d frame %d, %u vehicles, %u on a path, %u riders in dropships\n", i, cks[i]->step, cks[i]->frame, live, flying, riders_aboard(&cks[i]->vs));
    }
    final_take(&c, &a);

    /* B: the player dies three frames after he pulled the control; the revert is to the cave floor
     * checkpoint, before the pull (bypassed: to the bridge checkpoint, after it) */
    run_scenario(&c, &a, "death right after the bridge control", after_press, die_revert, check_cave_before_the_pull, 1);
    /* the pull was undone, so the route pulls again and the cave lets him through;
     * bypassed, the pull stayed and there is no second press */
    CHECK(presses == (bridge_bypassed ? 1 : 2));
    /* C: the player dies after the checkpoint that was written once the bridge was out */
    run_scenario(&c, &a, "death after the bridge checkpoint", late_after_bridge, die_revert, check_cave_after_the_pull, 1);
    CHECK(presses == 1);
    /* D: a dropship is in the air with its squad aboard, and the player dies; the wave is played again from the checkpoint */
    run_scenario(&c, &a, "death in a dropship wave", mid_wave, die_revert, check_wave, 1);
    /* E: the same moment, but the player quit to the title and pressed CONTINUE (the VMU save, F11) */
    continue_keeps_sounds = 1;   /* the file holds everything but the lines still playing: with those put back the end state is EXACTLY the one without a death, waits included */
    run_scenario(&c, &a, "quit and continue in a dropship wave (lines in flight kept)", mid_wave, die_continue, check_wave_continue, 2);
    continue_keeps_sounds = 0;   /* as the game does: a line still playing is gone, so a script that waited on it goes on at once; only those wait timers differ, nothing else */
    run_scenario(&c, &a, "quit and continue in a dropship wave", mid_wave, die_continue, check_wave_continue, 0);

    printf("checkpoint route: %s\n", failed ? "FAILED" : "passed");
    return failed ? 1 : 0;
}
#endif
