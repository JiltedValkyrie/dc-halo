/* Host test for src/footstep.c (tests/test_footsteps.py compiles and runs it with a fixture made by tools/assets/export_footsteps.py).
 * collision and the sound core are faked here: coll_trace is a floor at z = 0 whose material the test sets, sfx_* record what they
 * were asked to do. Also checks anim_foot_frames (src/anim.c) against a DCN2 blob baked by tools/assets/convert_anims.py.
 *   footstep_test.exe <good.bin> <truncated.bin> <bad_sound_index.bin> <dcn2.bin> */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "anim.h"
#include "collision.h"
#include "footstep.h"
#include "matfx.h"
#include "sfx.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* fixture tags (tests/test_footsteps.py fixture()) */
enum { T_WALK = 1000, T_RUN = 1001, T_SHUFFLE = 1003, T_JUMP = 1004, T_LAND = 1005, T_DIRT_RUN = 1010, T_ALIEN_RUN = 2001 };

/* ---- fake collision: a floor at z = 0 (x < 50), the given material ---- */
static int fake_floor = 1, fake_material = 7, probes;
static float last_probe_a[3], last_probe_b[3];
int coll_trace(const float a[3], const float b[3], float radius, coll_trace_t *t) {
    probes++;
    memcpy(last_probe_a, a, 12); memcpy(last_probe_b, b, 12);
    t->fraction = 1; t->normal[0] = t->normal[1] = 0; t->normal[2] = 1; t->push[0] = t->push[1] = 0;
    t->material = COLL_MATERIAL_NONE;
    (void)radius;
    if (!fake_floor || a[2] < 0 || b[2] > 0) return 0;
    t->fraction = a[2] / (a[2] - b[2]);
    t->material = (uint8_t)fake_material;
    return 1;
}

/* ---- fake sound core ---- */
typedef struct { uint32_t tag; int volume, pan, chan; } play_t;
static play_t plays[512];
static int play_count, next_chan, play_fails, stops[64], stop_count, fake_duration = 500;
int sfx_play(uint32_t tag, int volume, int pan) {
    if (play_fails || play_count >= 512) return -1;
    plays[play_count++] = (play_t){ tag, volume, pan, next_chan };
    return next_chan++;
}
void sfx_stop(int chan) { if (stop_count < 64) stops[stop_count++] = chan; }
uint32_t sfx_duration_ms(uint32_t tag) { (void)tag; return (uint32_t)fake_duration; }
static uint32_t pn_tags[64], pn_perms[64];   /* sfx_preload_n calls (footstep_preload_surfaces) */
static int pn_count;
int sfx_preload_n(uint32_t tag, uint32_t permutations) {
    if (pn_count < 64) { pn_tags[pn_count] = tag; pn_perms[pn_count++] = permutations; }
    return 1;
}
static int block_index = -1, in_area = 1, preload_calls, preload_result = 7;
static int vdirt_index = -1;   /* the "vehdirt" block: first 70 */
static int vblock_index = -1, vpreload_result = 4;   /* the "vehfoot" block: first 60, 4 clips */
static uint32_t preload_first, preload_count;
int sfx_block_find(const char *name, sfx_block_t *out) {
    if (!strcmp(name, FOOT_VEHICLE_DIRT_BLOCK)) {
        if (vdirt_index >= 0 && out) { memset(out, 0, sizeof(*out)); strcpy(out->name, name); out->first = 70; out->count = 2; }
        return vdirt_index;
    }
    if (!strcmp(name, FOOT_VEHICLE_BLOCK)) {
        if (vblock_index >= 0 && out) { memset(out, 0, sizeof(*out)); strcpy(out->name, name); out->first = 60; out->count = 4; }
        return vblock_index;
    }
    if (strcmp(name, FOOT_BLOCK)) return -1;
    if (block_index >= 0 && out) { memset(out, 0, sizeof(*out)); strcpy(out->name, name); out->first = 40; out->count = 13; }
    return block_index;
}
int sfx_block_in_area(uint32_t index) { (void)index; return in_area; }
int sfx_preload_block(uint32_t first, uint32_t count) {
    if (first == 60) return vpreload_result;
    if (first == 70) return 2;
    preload_calls++; preload_first = first; preload_count = count; return preload_result;
}

/* ---- fake material effects (src/matfx.c has its own test, tests/matfx_test.c): emit() hands every probed hit over ---- */
static int matfx_calls, matfx_last_material = -1, matfx_last_player = -1, matfx_last_event = -1;
static float matfx_last_point[3];
void matfx_foot(int foot, int event, unsigned material, const float point[3], const float normal[3], int player) {
    (void)foot; (void)normal;
    matfx_calls++; matfx_last_material = (int)material; matfx_last_player = player; matfx_last_event = event;
    memcpy(matfx_last_point, point, 12);
}
static int fake_under;   /* the probe's hit point is under water: matfx_foot_material (src/matfx.c has its own test) answers 28 */
unsigned matfx_foot_material(const float hit[3], unsigned material) { (void)hit; return fake_under ? 28u : material; }

/* ---- helpers ---- */
static const float EYE[3] = { 0, 0, 0.62f }, FWD[3] = { 1, 0, 0 }, RIGHT[3] = { 0, -1, 0 };   /* Halo: x forward, y left */
static const float STEP = 1.0f / 30.0f;

static void restart(void) {
    footstep_reset();
    matfx_calls = 0;
    fake_under = 0;
    play_count = 0; next_chan = 1; play_fails = 0; stop_count = 0; probes = 0; fake_floor = 1; fake_material = 7; fake_duration = 500;
    footstep_frame(0, EYE, FWD, RIGHT);
}

static footstep_player_t walker(float forward, float left) {
    footstep_player_t p;
    memset(&p, 0, sizeof(p));
    p.throttle[0] = forward; p.throttle[1] = left; p.grounded = 1; p.armed = 1;
    return p;
}

/* n ticks, one per call (render frames of exactly one tick); the live-clip clock advances with them */
static void run_ticks(const footstep_player_t *p, int n) {
    for (int i = 0; i < n; i++) {
        footstep_frame(STEP, EYE, FWD, RIGHT);
        footstep_player_update(STEP + 1e-5f, p);
    }
}

static int count_tag(uint32_t tag) {
    int n = 0;
    for (int i = 0; i < play_count; i++) n += plays[i].tag == tag;
    return n;
}

static void load_tests(char **argv) {
    CHECK(footstep_load("no such file.bin") == -1 && !footstep_loaded(), "a missing file loaded");
    CHECK(footstep_load(argv[2]) == -1 && !footstep_loaded(), "a truncated file loaded");
    CHECK(footstep_load(argv[3]) == -1 && !footstep_loaded(), "a sound index past the table loaded");
    CHECK(footstep_load(argv[1]) == 0 && footstep_loaded(), "good file refused");
    CHECK(footstep_foot_for_model(500) == 1 && footstep_foot_for_model(600) == 0 && footstep_foot_for_model(7) == -1,
          "model to foot: %d %d %d", footstep_foot_for_model(500), footstep_foot_for_model(600), footstep_foot_for_model(7));
    footstep_free();
    CHECK(!footstep_loaded() && footstep_foot_for_model(500) == -1, "free left tables");
    CHECK(footstep_load(argv[1]) == 0, "reload");

    /* preload: the block of the sound index, in this area, one sequential read */
    block_index = -1;
    CHECK(footstep_preload() == 0 && preload_calls == 0, "no block must preload nothing");
    block_index = 2; in_area = 0;
    CHECK(footstep_preload() == 0 && preload_calls == 0, "a block of another area must not load");
    in_area = 1;
    CHECK(footstep_preload() == 7 && preload_calls == 1 && preload_first == 40 && preload_count == 13, "block preload %d (%d %u %u)",
          preload_calls, (int)preload_result, preload_first, preload_count);
    preload_result = -1;
    CHECK(footstep_preload() == -1, "an over budget block reports -1");
    preload_result = 7;

    /* FIREFIGHT: only the sounds of the listed materials, a cap of permutations each, no block read; a sound many feet share loads once */
    preload_calls = 0; pn_count = 0;
    CHECK(footstep_preload_surfaces(1u << 7, 2) == 6 && pn_count == 6 && preload_calls == 0, "surfaces of material 7: %d tags %d calls %d", 6, pn_count, preload_calls);
    int found = 0;
    for (int i = 0; i < pn_count; i++) { CHECK(pn_perms[i] == 2, "cap %u", pn_perms[i]); found += pn_tags[i] == T_WALK || pn_tags[i] == T_RUN || pn_tags[i] == T_SHUFFLE || pn_tags[i] == T_JUMP || pn_tags[i] == T_LAND || pn_tags[i] == T_ALIEN_RUN; }
    CHECK(found == 6, "the six material 7 sounds, found %d", found);
    pn_count = 0;
    CHECK(footstep_preload_surfaces(1u << 0, 3) == 1 && pn_count == 1 && pn_tags[0] == T_DIRT_RUN && pn_perms[0] == 3, "material 0 is the dirt run only");
    pn_count = 0;
    CHECK(footstep_preload_surfaces(1u << 28, 2) == 0 && pn_count == 0, "this fixture lists no sound for water");
    CHECK(footstep_preload_surfaces(0, 2) == 0 && pn_count == 0, "an empty mask loads nothing");
}

static void cadence_tests(void) {
    /* stand armed front: 20 frames, left on 0, right on 10 -> a step on ticks 0, 10, 20 ... : 6 in 60 ticks, event run */
    restart();
    footstep_player_t p = walker(1, 0);
    p.feet[0] = 0; p.feet[1] = 0; p.feet[2] = 0;
    run_ticks(&p, 60);
    const footstep_stats_t *s = footstep_stats();
    CHECK(s->events == 6 && s->played == 6 && count_tag(T_RUN) == 6, "run cadence: events %u played %u run clips %d", s->events, s->played, count_tag(T_RUN));
    CHECK(plays[0].volume == 128, "cyborg gain 0.5: volume %d", plays[0].volume);
    CHECK(fabsf(last_probe_a[2] - 0.15f) < 1e-5f && fabsf(last_probe_b[2] + 0.15f) < 1e-5f, "probe %.3f -> %.3f", last_probe_a[2], last_probe_b[2]);

    /* crouch: the walk event, crouch armed front 30 frames, left 29 right 15 -> ticks 15 and 29 */
    restart();
    p = walker(1, 0); p.crouched = 1;
    run_ticks(&p, 16);
    CHECK(count_tag(T_WALK) == 1 && count_tag(T_RUN) == 0, "crouch walk event: walk %d run %d", count_tag(T_WALK), count_tag(T_RUN));
    run_ticks(&p, 14);
    CHECK(count_tag(T_WALK) == 2, "second crouch step at frame 29: %d", count_tag(T_WALK));

    /* unarmed uses its own clip: left 11 right 1 -> ticks 1 and 11 */
    restart();
    p = walker(1, 0); p.armed = 0;
    run_ticks(&p, 2);
    CHECK(count_tag(T_RUN) == 1, "unarmed first step on frame 1: %d", count_tag(T_RUN));
    run_ticks(&p, 10);
    CHECK(count_tag(T_RUN) == 2, "unarmed second step on frame 11: %d", count_tag(T_RUN));

    /* strafe left picks the left clip (left 17 right 8): ticks 8 and 17 */
    restart();
    p = walker(0, 1);
    run_ticks(&p, 9);
    CHECK(count_tag(T_RUN) == 1, "strafe left step on frame 8: %d", count_tag(T_RUN));
    run_ticks(&p, 9);
    CHECK(count_tag(T_RUN) == 2, "strafe left step on frame 17: %d", count_tag(T_RUN));
    /* strafe right: the right clip (left 8, right 17); a dominant forward axis wins ties: |f| >= |l| */
    restart();
    p = walker(0, -1);
    run_ticks(&p, 9);
    CHECK(count_tag(T_RUN) == 1, "strafe right step on frame 8: %d", count_tag(T_RUN));
    restart();
    p = walker(0.7f, 0.7f);
    run_ticks(&p, 1);
    CHECK(count_tag(T_RUN) == 1, "equal axes are a front move (frame 0 is the left foot)");
    /* backwards: frames 5, loop 2, left 3, right 4: frames 0 1 2 3 4 2 3 4 2 3 -> steps on ticks 3 4 6 7 9 */
    restart();
    p = walker(-1, 0);
    run_ticks(&p, 10);
    CHECK(count_tag(T_RUN) == 5, "loop frame wrap: %d steps in 10 ticks", count_tag(T_RUN));
    /* a changed direction restarts the clip: front (left 0) fires at its first tick again */
    restart();
    p = walker(1, 0);
    run_ticks(&p, 3);
    p = walker(0, 1);
    run_ticks(&p, 1);
    p = walker(1, 0);
    run_ticks(&p, 1);
    CHECK(count_tag(T_RUN) == 2, "clip change restarts at frame 0: %d", count_tag(T_RUN));

    /* a stick under 0.5 is a move state but makes no step (|throttle|^2 > 0.25); the frames still advance */
    restart();
    p = walker(0.4f, 0);
    run_ticks(&p, 40);
    CHECK(footstep_stats()->events == 0, "slow walk made %u steps", footstep_stats()->events);
    p = walker(1, 0);
    run_ticks(&p, 1);
    CHECK(footstep_stats()->events == 1 && footstep_stats()->played == 1, "frame after the slow walk: clip kept its frame (40 mod 20 = 0 -> left foot)");

    /* a render frame that spans several ticks replays them: crouch unarmed front 6 frames, left 1 right 2 */
    restart();
    p = walker(1, 0); p.crouched = 1; p.armed = 0;
    footstep_frame(0, EYE, FWD, RIGHT);
    footstep_player_update(3 * STEP + 1e-4f, &p);   /* frames 0 1 2: steps on 1 and 2 */
    CHECK(footstep_stats()->events == 2, "three ticks in one call: %u steps", footstep_stats()->events);
    restart();
    footstep_player_update(1.0f, &p);               /* a one second hitch replays only FOOT_MAX_TICKS = 4 ticks: frames 0 1 2 3 */
    CHECK(footstep_stats()->events == 2, "a long hitch replayed %u steps (cap %d ticks)", footstep_stats()->events, FOOT_MAX_TICKS);

    /* airborne and dead: no steps, and they reset the clip */
    restart();
    p = walker(1, 0); p.grounded = 0;
    run_ticks(&p, 30);
    CHECK(footstep_stats()->events == 0, "airborne steps");
    p.grounded = 1; p.dead = 1;
    run_ticks(&p, 30);
    CHECK(footstep_stats()->events == 0, "dead steps");
}

static void shuffle_jump_land_tests(void) {
    /* stopping: stop_ticks = 1 while moving, then ++ per idle tick, a shuffle of both feet on the one that passes 3 */
    restart();
    footstep_player_t p = walker(1, 0);
    run_ticks(&p, 1);
    int base = (int)footstep_stats()->events;      /* the frame 0 step */
    p = walker(0, 0);
    run_ticks(&p, 2);
    CHECK((int)footstep_stats()->events == base, "shuffle too early");
    run_ticks(&p, 1);
    CHECK((int)footstep_stats()->events == base + 2 && count_tag(T_SHUFFLE) == 2, "shuffle both feet on the third idle tick: %d %d",
          (int)footstep_stats()->events - base, count_tag(T_SHUFFLE));
    run_ticks(&p, 20);
    CHECK(count_tag(T_SHUFFLE) == 2, "shuffle repeated");
    /* standing still from the start never shuffles; a jump cancels a pending shuffle */
    restart();
    p = walker(0, 0);
    run_ticks(&p, 10);
    CHECK(footstep_stats()->events == 0, "idle made noise");
    p = walker(1, 0);
    run_ticks(&p, 1);
    const float feet[3] = { 0, 0, 0 };
    footstep_player_jump(feet);
    CHECK(count_tag(T_JUMP) == 2, "jump sounds on both feet: %d", count_tag(T_JUMP));
    p = walker(0, 0); p.grounded = 0;
    run_ticks(&p, 10);
    p.grounded = 1;
    run_ticks(&p, 10);
    CHECK(count_tag(T_SHUFFLE) == 0, "a jump must clear the stop counter");

    /* landing (cyborg 1.5 / 5 / 8 wu/s, 0.6 s / 1.0 s): under 1.5 nothing */
    restart();
    footstep_player_land(1.4f, feet);
    p = walker(0, 0);
    run_ticks(&p, 5);
    CHECK(count_tag(T_LAND) == 0, "a soft touch down landed");
    /* 2.0: soft, (2-1.5)/3.5 -> recovery (int)(18 * 0.143) = 2 ticks -> the sound is 2 ticks later */
    footstep_player_land(2.0f, feet);
    run_ticks(&p, 1);
    CHECK(count_tag(T_LAND) == 0, "landing sounded after one tick");
    run_ticks(&p, 1);
    CHECK(count_tag(T_LAND) == 2, "landing both feet after two ticks: %d", count_tag(T_LAND));
    run_ticks(&p, 10);
    CHECK(count_tag(T_LAND) == 2, "landing repeated");
    /* the landing state the third person body reads: soft 2.0 = 2 recovery ticks, hard 6.0 = 30, none under the minimum */
    {
        int left = -1;
        restart();
        CHECK(footstep_player_landing(&left) == 0 && left == 0, "no landing before a touchdown");
        footstep_player_land(1.4f, feet);
        CHECK(footstep_player_landing(&left) == 0, "under the minimum soft landing velocity: none");
        footstep_player_land(2.0f, feet);
        CHECK(footstep_player_landing(&left) == 1 && left == 2, "soft landing, 2 ticks: %d %d", footstep_player_landing(&left), left);
        p = walker(0, 0);
        run_ticks(&p, 1);
        CHECK(footstep_player_landing(&left) == 1 && left == 1, "one tick left: %d", left);
        run_ticks(&p, 1);
        CHECK(footstep_player_landing(&left) == 0, "the recovery is over");
        restart();
        footstep_player_land(6.0f, feet);
        CHECK(footstep_player_landing(&left) == 2 && left == 30, "hard landing, 30 ticks: %d", left);
        p.grounded = 0;
        run_ticks(&p, 1);
        CHECK(footstep_player_landing(NULL) == 0, "airborne again: not a landing state");
        p.grounded = 1;
    }
    /* 1.55: recovery 0 ticks -> the first update sounds it */
    restart();
    footstep_player_land(1.55f, feet);
    run_ticks(&p, 1);
    CHECK(count_tag(T_LAND) == 2, "a barely landing sounds on the first tick: %d", count_tag(T_LAND));
    /* 6.0: hard, velocity 6 over (8 - 5) pins to 1 -> 30 ticks recovery -> sounds on tick 2 */
    restart();
    footstep_player_land(6.0f, feet);
    run_ticks(&p, 2);
    CHECK(count_tag(T_LAND) == 2, "hard landing: %d", count_tag(T_LAND));
    /* the landing state is not a move state (biped_update_landing :2186 forces land_soft / land_hard): no run steps and no stopping
     * scuff while the recovery lasts (30 ticks for the 6.0 landing), the steps resume with a fresh clip afterwards */
    restart();
    footstep_player_land(6.0f, feet);
    p = walker(1, 0);
    run_ticks(&p, 29);
    CHECK(count_tag(T_RUN) == 0 && count_tag(T_LAND) == 2, "no steps during the landing recovery: runs %d lands %d", count_tag(T_RUN), count_tag(T_LAND));
    run_ticks(&p, 2);
    CHECK(count_tag(T_RUN) >= 1, "steps resume after the recovery: %d", count_tag(T_RUN));
    restart();
    footstep_player_land(6.0f, feet);
    p = walker(0, 0);
    run_ticks(&p, 40);
    CHECK(count_tag(T_SHUFFLE) == 0, "standing still after a landing does not scuff: %d", count_tag(T_SHUFFLE));
    /* dying before it sounds cancels it */
    restart();
    footstep_player_land(3.0f, feet);
    p.dead = 1;
    run_ticks(&p, 4);
    CHECK(count_tag(T_LAND) == 0, "a dead player landed");
}

static void world_tests(void) {
    /* cull: 10 wu is the hard edge for another unit's feet (the far actor below); F129: never the player's own */
    restart();
    footstep_player_t p = walker(1, 0);
    p.feet[0] = 10.2f; p.feet[2] = -0.62f;           /* eye at (0, 0, 0.62): distance over 10 */
    run_ticks(&p, 1);
    CHECK(footstep_stats()->culled == 0 && probes == 1, "the player's own step over 10 wu is not culled: %u probes %d", footstep_stats()->culled, probes);
    restart();
    p.feet[0] = 9.8f; p.feet[2] = 0;
    run_ticks(&p, 1);
    CHECK(footstep_stats()->culled == 0 && probes == 1 && play_count == 1, "9.8 wu: culled %u probes %d", footstep_stats()->culled, probes);
    /* distance fade 0.9 / d: a mono 3D sound beyond its minimum distance; panned by the side of the listener frame */
    CHECK(plays[0].volume == (int)(128.0f * 0.9f / 9.8f + 0.5f) || plays[0].volume == 12, "volume at 9.8 wu: %d", plays[0].volume);
    restart();
    p.feet[0] = 3; p.feet[1] = -4; p.feet[2] = 0;    /* 3 ahead, 4 to the right: d ~ 5 */
    run_ticks(&p, 1);
    CHECK(play_count == 1 && plays[0].pan > 195 && plays[0].pan < 215, "right pan %d", play_count ? plays[0].pan : -1);
    restart();
    p.feet[0] = 3; p.feet[1] = 4; p.feet[2] = 0;
    run_ticks(&p, 1);
    CHECK(play_count == 1 && plays[0].pan > 40 && plays[0].pan < 60, "left pan %d", play_count ? plays[0].pan : -1);
    restart();
    p.feet[0] = 0; p.feet[1] = 0; p.feet[2] = 0;     /* straight below the camera: centred, full gain */
    run_ticks(&p, 1);
    CHECK(play_count == 1 && plays[0].pan == 128 && plays[0].volume == 128, "close: pan %d volume %d", plays[0].pan, plays[0].volume);

    /* materials: NONE is silent, an unlisted material is silent, a miss is counted */
    restart();
    p.feet[0] = p.feet[1] = p.feet[2] = 0;
    fake_material = COLL_MATERIAL_NONE;
    run_ticks(&p, 1);
    CHECK(footstep_stats()->silent == 1 && play_count == 0, "NONE material played");
    CHECK(matfx_calls == 0, "a NONE material must start no material effect");
    restart();
    fake_material = 8;                               /* rubber: no fallback (F123), silent as in OpenCE */
    matfx_calls = 0;
    run_ticks(&p, 1);
    CHECK(footstep_stats()->silent == 1 && play_count == 0, "unlisted material played");
    /* the effect half (material_effect_new :114) runs even when the foot has no sound for the material, at hit + 0.01 normal */
    CHECK(matfx_calls == 1 && matfx_last_material == 8 && matfx_last_player == 1 && matfx_last_event == FOOT_RUN &&
          fabsf(matfx_last_point[2] - 0.01f) < 1e-5f, "matfx hand-over: %d calls material %d player %d event %d z %.4f", matfx_calls,
          matfx_last_material, matfx_last_player, matfx_last_event, matfx_last_point[2]);
    restart();
    fake_material = 0;                               /* dirt: only the run event is listed */
    run_ticks(&p, 1);
    CHECK(play_count == 1 && plays[0].tag == T_DIRT_RUN, "dirt run tag %u", play_count ? plays[0].tag : 0);
    restart();
    fake_material = 3;                               /* F123: snow has no sound in this fixture: its first fallback, dirt */
    run_ticks(&p, 1);
    CHECK(play_count == 1 && plays[0].tag == T_DIRT_RUN, "snow falls back to dirt: tag %u", play_count ? plays[0].tag : 0);
    /* under water the material is 28 whatever the floor under the foot (material_effects.c :182), a NONE floor too; this fixture lists no sound for 28, so its fallback (dirt) plays (F123) */
    restart();
    fake_under = 1;
    fake_material = 0;
    run_ticks(&p, 1);
    CHECK(matfx_calls == 1 && matfx_last_material == 28 && play_count == 1 && plays[0].tag == T_DIRT_RUN, "dirt under water: %d calls material %d plays %d", matfx_calls, matfx_last_material, play_count);
    restart();
    fake_under = 1;
    fake_material = COLL_MATERIAL_NONE;
    run_ticks(&p, 1);
    CHECK(matfx_calls == 1 && matfx_last_material == 28 && play_count == 1, "NONE floor under water: %d calls material %d", matfx_calls, matfx_last_material);
    restart();
    fake_floor = 0;
    fake_under = 1;
    run_ticks(&p, 1);
    CHECK(footstep_stats()->no_floor == 1 && matfx_calls == 0, "no floor under the probe: nothing, even under water");
    restart();
    fake_floor = 0;
    run_ticks(&p, 1);
    CHECK(footstep_stats()->no_floor == 1 && play_count == 0, "a missed probe played");
}

static void limit_tests(void) {
    const float feet[3] = { 0, 0, 0 };
    /* four live per sound; the fifth inside 200 ms is dropped */
    restart();
    for (int i = 0; i < 3; i++) footstep_player_jump(feet);     /* 6 jump events */
    CHECK(footstep_stats()->played == 4 && footstep_stats()->dropped == 2, "per tag limit: played %u dropped %u", footstep_stats()->played, footstep_stats()->dropped);
    /* 250 ms later (the clips run 500 ms): the oldest, started >= 200 ms ago, is cut for the newcomer */
    footstep_frame(0.25f, EYE, FWD, RIGHT);
    footstep_player_jump(feet);
    CHECK(footstep_stats()->preempted == 2 && stop_count == 2 && footstep_stats()->played == 6, "preempt: %u stops %d played %u",
          footstep_stats()->preempted, stop_count, footstep_stats()->played);
    CHECK(stops[0] == 1 && stops[1] >= 2 && stops[1] <= 4, "one of the oldest clips stopped each time (equal start times): %d %d", stops[0], stops[1]);
    /* everything has finished: the ring drains */
    footstep_frame(1.0f, EYE, FWD, RIGHT);
    footstep_player_jump(feet);
    CHECK(footstep_stats()->played == 8 && footstep_stats()->dropped == 2 && stop_count == 2, "after expiry: played %u", footstep_stats()->played);

    /* the Dreamcast cap: 6 clips of any sound */
    restart();
    footstep_player_jump(feet);                                  /* 2 live */
    footstep_player_land(2.0f, feet);                            /* soft, 2 ticks of recovery (a longer one would hold the steps back) */
    footstep_player_t p = walker(0, 0);
    run_ticks(&p, 2);                                            /* the landing: 4 live */
    p = walker(1, 0);
    run_ticks(&p, 1);                                            /* a run step on frame 0: 5 live */
    p = walker(0, 0);
    run_ticks(&p, 3);                                            /* the stopping shuffle: the 6th clip, the 7th is over the cap */
    CHECK(footstep_stats()->played == 6 && footstep_stats()->dropped == 1, "channel cap: played %u dropped %u", footstep_stats()->played, footstep_stats()->dropped);

    /* F129: the player's own step cuts another unit's clip at the per-tag limit (her b16 a30_b: a dropship's marines walking beside her) */
    restart();
    for (int i = 0; i < 5; i++) footstep_scene_step(0, feet);   /* four live run clips of other feet, the fifth (inside 200 ms) dropped */
    CHECK(footstep_stats()->played == 4 && footstep_stats()->dropped == 1, "others fill the tag: played %u dropped %u", footstep_stats()->played, footstep_stats()->dropped);
    p = walker(1, 0);
    run_ticks(&p, 1);                                            /* the player's run step on frame 0, same sound */
    CHECK(footstep_stats()->played == 5 && footstep_stats()->preempted == 1 && stop_count == 1, "the player cuts in: played %u preempted %u stops %d",
          footstep_stats()->played, footstep_stats()->preempted, stop_count);

    /* sfx_play refusing (no free AICA channel) is a drop, not a crash */
    restart();
    play_fails = 1;
    footstep_player_jump(feet);
    CHECK(footstep_stats()->played == 0 && footstep_stats()->dropped == 2, "no channel: played %u dropped %u", footstep_stats()->played, footstep_stats()->dropped);
}

static void actor_tests(void) {
    const float at[3] = { 4, 0, 0 };
    /* frames 8, left 2, right 6: a step on ticks with t % 8 == 2 or 6 */
    restart();
    footstep_actor_step(0, 77, 1, at, 8, 2, 6, 100);             /* the first call only records the tick */
    CHECK(footstep_stats()->events == 0, "first actor call stepped");
    int expect = 0;
    for (uint32_t t = 101; t <= 140; t++) {
        footstep_actor_step(0, 77, 1, at, 8, 2, 6, t);
        expect += (t % 8 == 2) || (t % 8 == 6);
    }
    CHECK((int)footstep_stats()->events == expect && expect == 10, "actor cadence %u, expected %d", footstep_stats()->events, expect);
    CHECK(plays[0].tag == T_ALIEN_RUN && abs(plays[0].volume - 57) <= 1, "alien run: tag %u volume %d (255 * 0.9 / 4.05)", plays[0].tag, plays[0].volume);
    /* a render frame spanning ticks 141..143 (143 % 8 = 7, 142 = 6): one step; the replay is capped at FOOT_MAX_TICKS */
    uint32_t before = footstep_stats()->events;
    footstep_actor_step(0, 77, 1, at, 8, 2, 6, 143);
    CHECK(footstep_stats()->events == before + 1, "ticks 141..143: %u", footstep_stats()->events - before);
    before = footstep_stats()->events;
    footstep_actor_step(0, 77, 1, at, 8, 2, 6, 183);             /* 40 ticks later: only 180 181 182 183 replay (182 % 8 = 6) */
    CHECK(footstep_stats()->events == before + 1, "capped replay: %u", footstep_stats()->events - before);
    /* stopping and starting again records a fresh tick, a new id in the slot likewise */
    before = footstep_stats()->events;
    footstep_actor_stop(0);
    footstep_actor_step(0, 77, 1, at, 8, 2, 6, 190);
    footstep_actor_step(0, 78, 1, at, 8, 2, 6, 194);             /* another actor: records, no replay */
    CHECK(footstep_stats()->events == before, "restart stepped");
    footstep_actor_step(0, 78, 1, at, 8, 2, 6, 195);
    CHECK(footstep_stats()->events == before, "195 mod 8 = 3 made a step");
    footstep_actor_step(0, 78, 1, at, 8, 2, 6, 196);             /* 196 % 8 = 4 */
    footstep_actor_step(0, 78, 1, at, 8, 2, 6, 198);             /* 197 5, 198 6 -> a step */
    CHECK(footstep_stats()->events == before + 1, "198: %u", footstep_stats()->events - before);
    /* silent bipeds, clips without foot frames, an actor over 10 wu away */
    before = footstep_stats()->events;
    footstep_actor_step(1, 5, -1, at, 8, 2, 6, 10); footstep_actor_step(1, 5, -1, at, 8, 2, 6, 14);
    footstep_actor_step(2, 5, 1, at, 8, 0, 0, 10);   footstep_actor_step(2, 5, 1, at, 8, 0, 0, 14);
    CHECK(footstep_stats()->events == before, "silent actors stepped");
    const float far[3] = { 11, 0, 0 };
    int probes_before = probes;
    footstep_actor_step(3, 5, 1, far, 8, 2, 6, 10);
    footstep_actor_step(3, 5, 1, far, 8, 2, 6, 14);              /* ticks 11..14: 14 % 8 = 6 is a step, 11 wu away */
    CHECK(footstep_stats()->culled == 1 && probes == probes_before, "far actor: culled %u, probed %d times", footstep_stats()->culled, probes - probes_before);
    footstep_actor_step(-1, 1, 1, at, 8, 2, 6, 1);               /* bad slots are ignored */
    footstep_actor_step(FOOT_ACTOR_SLOTS, 1, 1, at, 8, 2, 6, 1);
    footstep_actor_stop(-1);
    /* a scene's recorded biped (level.c cinematic_footsteps): one call is one step, the run event, the same cull and silent bipeds as an actor's */
    restart();
    footstep_scene_step(1, at);
    CHECK(footstep_stats()->events == 1 && footstep_stats()->played == 1 && plays[0].tag == T_ALIEN_RUN, "scene step: events %u played %u", footstep_stats()->events, footstep_stats()->played);
    footstep_scene_step(1, far);
    footstep_scene_step(-1, at);
    CHECK(footstep_stats()->events == 3 && footstep_stats()->culled == 1 && footstep_stats()->played == 1, "scene step far / silent: events %u culled %u played %u",
          footstep_stats()->events, footstep_stats()->culled, footstep_stats()->played);
}

static void anim_tests(const char *dcn2) {
    FILE *f = fopen(dcn2, "rb");
    CHECK(f != NULL, "open %s", dcn2);
    if (!f) return;
    static uint8_t blob[4096] __attribute__((aligned(16)));
    size_t n = fread(blob, 1, sizeof(blob), f);
    fclose(f);
    anim_set_t set;
    CHECK(anim_set_init(&set, blob, n) == 0 && set.anim_count == 3, "DCN2 fixture");
    int l = -1, r = -1;
    CHECK(anim_foot_frames(&set, 0, &l, &r) == 1 && l == 3 && r == 17, "clip 0 foot frames %d %d", l, r);
    CHECK(anim_foot_frames(&set, 1, &l, &r) == 1 && l == 0 && r == 9, "a left foot of 0 with a right foot of 9: %d %d", l, r);
    CHECK(anim_foot_frames(&set, 2, &l, &r) == 0 && l == 0 && r == 0, "no foot frames %d %d", l, r);
    CHECK(anim_foot_frames(&set, 3, &l, &r) == 0 && anim_foot_frames(&set, -1, &l, &r) == 0 && anim_foot_frames(NULL, 0, &l, &r) == 0, "bad index");
    CHECK(anim_foot_frames(&set, 0, NULL, NULL) == 1, "NULL outputs");
    CHECK(anim_frame_count(&set, 0) == 20 && anim_loop_frame(&set, 0) == 0, "the foot bytes must not disturb the other fields");
}

/* The vehicle foot (units/vehicles.c create_slipping_effects -> material_effect_new :131): fixture tests/test_footsteps.py vehicle_fixture():
 * foot 2, event 9 on water (28) plays tag 3000 (gain 0 at scale 0, 1 at scale 1, 2.0 .. 8.0 wu), event 10 has no sound. */
enum { T_TYRE = 3000, T_SKID = 3001 };
static void vehicle_tests(const char *path) {
    float at[3] = { 3.0f, 0.0f, 0.62f }, far[3] = { 20.0f, 0.0f, 0.62f };
    CHECK(footstep_load(path) == 0 && footstep_loaded(), "vehicle fixture refused");
    restart();
    block_index = -1; vblock_index = -1;
    footstep_preload();
    CHECK(!footstep_vehicle_ready(), "no vehfoot block: not ready");
    footstep_vehicle(9, 28, 1.0f, at);
    CHECK(play_count == 0 && footstep_stats()->vehicle_events == 0, "not ready: nothing is offered or played");
    vblock_index = 3; vpreload_result = -1;
    footstep_preload();
    CHECK(!footstep_vehicle_ready(), "a block that does not fit leaves the vehicle sounds off");
    vpreload_result = 4;
    in_area = 0;
    footstep_preload();
    CHECK(!footstep_vehicle_ready(), "a block of another area is not resident");
    in_area = 1;
    CHECK(footstep_preload() == 0 && footstep_vehicle_ready(), "vehicle block resident (the biped block result stays its own)");

    footstep_vehicle(9, 28, 1.0f, at);
    CHECK(play_count == 1 && plays[0].tag == T_TYRE, "event 9 on water plays the tyre sound (%d plays)", play_count);
    CHECK(plays[0].volume > 165 && plays[0].volume < 175, "scale 1 at 3 wu: gain 1 x min 2 / 3 = 0.667 (%d)", plays[0].volume);
    restart();
    footstep_vehicle(9, 28, 0.5f, at);
    CHECK(play_count == 1 && plays[0].volume > 80 && plays[0].volume < 90, "scale 0.5: half the gain (%d)", play_count ? plays[0].volume : -1);
    restart();
    footstep_vehicle(9, 28, 0.0f, at);
    footstep_vehicle(10, 28, 1.0f, at);
    footstep_vehicle(9, 7, 1.0f, at);
    footstep_vehicle(8, 28, 1.0f, at);
    footstep_vehicle(11, 28, 1.0f, at);
    footstep_vehicle(9, 99, 1.0f, at);
    CHECK(play_count == 0 && footstep_stats()->vehicle_silent == 6, "scale 0, no row, other material, bad event, bad material: silent (%d, %u)", play_count,
          footstep_stats()->vehicle_silent);
    footstep_vehicle(9, 28, 1.0f, far);
    CHECK(play_count == 0 && footstep_stats()->vehicle_culled == 1, "beyond the 8 wu maximum distance: culled");
    footstep_vehicle(9, 28, 1.0f, (float[3]){ 8.5f, 0.0f, 0.62f });
    CHECK(play_count == 0 && footstep_stats()->vehicle_culled == 2, "8.5 wu is past the maximum too");

    /* dirt_skid is its own block: rows of dirt (0) and sand (1) play only when "vehdirt" is resident; the water row only with "vehfoot" */
    restart();
    footstep_vehicle(9, 0, 1.0f, at);
    CHECK(play_count == 0 && footstep_stats()->vehicle_silent == 1, "dirt row, no vehdirt block: silent, never an unloaded sound");
    vdirt_index = 4;
    footstep_preload();
    footstep_vehicle(9, 0, 1.0f, at);
    footstep_vehicle(10, 1, 1.0f, at);
    CHECK(play_count == 2 && plays[0].tag == T_SKID && plays[1].tag == T_SKID, "dirt and sand rows play dirt_skid once vehdirt is resident (%d)", play_count);
    vblock_index = -1;
    footstep_preload();
    restart();
    footstep_vehicle(9, 28, 1.0f, at);
    CHECK(play_count == 0 && footstep_vehicle_ready(), "water row without vehfoot: silent while the dirt block is resident");
    vblock_index = 3; vdirt_index = -1;
    footstep_preload();

    /* the cap: 3 clips alive; a 4th inside 1000 ms is dropped; after 1000 ms the oldest is replaced */
    restart();
    fake_duration = 5000;
    for (int i = 0; i < 3; i++) { footstep_vehicle(9, 28, 1.0f, at); footstep_frame(0.05f, EYE, FWD, RIGHT); }
    CHECK(play_count == 3 && footstep_stats()->vehicle_played == 3, "three clips start (%d)", play_count);
    footstep_vehicle(9, 28, 1.0f, at);
    CHECK(play_count == 3 && footstep_stats()->vehicle_dropped == 1, "a 4th inside the preemption time is dropped (%d, dropped %u)", play_count, footstep_stats()->vehicle_dropped);
    footstep_frame(1.0f, EYE, FWD, RIGHT);
    footstep_vehicle(9, 28, 1.0f, at);
    CHECK(play_count == 4 && stop_count == 1 && stops[0] == 1, "after 1000 ms the oldest clip (channel 1) is replaced (%d plays, %d stops)", play_count, stop_count);
    CHECK(footstep_stats()->vehicle_played == 4 && footstep_stats()->vehicle_events == 5, "stats: played %u events %u", footstep_stats()->vehicle_played, footstep_stats()->vehicle_events);

    /* clips that finished free their slot */
    restart();
    fake_duration = 200;
    for (int i = 0; i < 3; i++) footstep_vehicle(9, 28, 1.0f, at);
    footstep_frame(0.3f, EYE, FWD, RIGHT);
    footstep_vehicle(9, 28, 1.0f, at);
    CHECK(play_count == 4 && stop_count == 0, "an ended clip is not cut, its slot is free (%d plays, %d stops)", play_count, stop_count);
    restart();
    play_fails = 1;
    footstep_vehicle(9, 28, 1.0f, at);
    CHECK(play_count == 0 && footstep_stats()->vehicle_dropped == 1, "no AICA channel: dropped");
    footstep_free();
    CHECK(!footstep_vehicle_ready(), "free drops the vehicle table");
    vblock_index = -1; block_index = -1;
}

int main(int argc, char **argv) {
    if (argc < 6) { printf("usage: footstep_test good.bin truncated.bin bad_index.bin dcn2.bin vehicle.bin\n"); return 2; }
    load_tests(argv);
    cadence_tests();
    shuffle_jump_land_tests();
    world_tests();
    limit_tests();
    actor_tests();
    footstep_free();
    vehicle_tests(argv[5]);
    anim_tests(argv[4]);
    printf(failures ? "FAILED (%d)\n" : "footstep_test: ok\n", failures);
    return failures != 0;
}
