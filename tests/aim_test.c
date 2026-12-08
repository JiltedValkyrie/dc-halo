/* Host test for src/aim.c against the real a10 weap/matg tags.
 *   gcc -std=gnu17 -O2 -ffast-math -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/aim_test.c src/aim.c src/gameplay.c -lm -o build/aim_test
 *   build/aim_test [assets_build/a10/tags.pak]   (skips tag checks when the pak is missing) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "aim.h"

#define PISTOL_WEAP 2136u
#define RIFLE_WEAP 1164u
#define GLOBALS_MATG 21u

static uint8_t *pak;
static uint32_t pak_count;
static int failures;

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)
#define NEAR(a, b, e) (fabsf((a) - (b)) <= (e))

static const uint8_t *tag(uint32_t index, uint32_t *size) {
    for (uint32_t i = 0; i < pak_count; i++) {
        const uint8_t *e = pak + 8 + i * 16;
        uint32_t t, off, sz;
        memcpy(&t, e, 4); memcpy(&off, e + 8, 4); memcpy(&sz, e + 12, 4);
        if (t == index) { *size = sz; return pak + off; }
    }
    return NULL;
}

static aim_weapon_t pistol = { 0.0524f, 30.0f, 0.1047f, 30.0f, 0.0f, 1, 2.0f, 2.0f, 0 };
static aim_weapon_t rifle = { 0.1047f, 25.0f, 0.2094f, 25.0f, 0.0f, 0, 0, 0, 0 };
static aim_control_t control = { 0.6f, 0.7f, 0.5f, 1.0f, 3.0f, 0.85f, 60.0f, 120.0f, 0.5f, 10, 6, { 0.0f, 0.05f, 0.1f, 0.25f, 0.58f, 1.0f } };

static float blocked_trace(void *user, const float a[3], const float b[3], float r) { (void)user; (void)a; (void)b; (void)r; return 0.2f; }

static void load_tags(void) {
    uint32_t size;
    const uint8_t *b = tag(PISTOL_WEAP, &size);
    aim_weapon_t w;
    CHECK(b && aim_weapon_from_tag(b, size, &w));
    CHECK(NEAR(w.autoaim_angle, 3.0f * 0.0174533f, 1e-4f) && NEAR(w.autoaim_distance, 30.0f, 1e-3f));
    CHECK(NEAR(w.magnetism_angle, 6.0f * 0.0174533f, 1e-4f) && w.zoom_levels == 1 && NEAR(w.zoom_min, 2.0f, 1e-3f));
    pistol = w;
    b = tag(RIFLE_WEAP, &size);
    CHECK(b && aim_weapon_from_tag(b, size, &w));
    CHECK(NEAR(w.autoaim_angle, 6.0f * 0.0174533f, 1e-4f) && NEAR(w.autoaim_distance, 25.0f, 1e-3f) && w.zoom_levels == 0);
    rifle = w;
    b = tag(GLOBALS_MATG, &size);
    aim_control_t c;
    CHECK(b && aim_control_from_tag(b, size, &c));
    CHECK(NEAR(c.magnetism_friction, 0.6f, 1e-3f) && NEAR(c.magnetism_adhesion, 0.7f, 1e-3f));
    CHECK(c.look_count == 6 && NEAR(c.look[4], 0.58f, 1e-3f) && NEAR(c.yaw_rate, 120.0f, 1e-3f) && NEAR(c.pitch_rate, 60.0f, 1e-3f));
    CHECK(NEAR(c.autolevel_scale, 0.5f, 1e-3f) && c.autolevel_ticks > 0);
    control = c;
}

static void test_zoom(void) {
    CHECK(NEAR(aim_zoom_magnification(&pistol, -1), 1.0f, 1e-6f));
    CHECK(NEAR(aim_zoom_magnification(&pistol, 0), 2.0f, 1e-5f));
    CHECK(aim_zoom_rotate(&pistol, -1, 0) == 0 && aim_zoom_rotate(&pistol, 0, 0) == -1 && aim_zoom_rotate(&pistol, 0, 1) == 0);
    CHECK(aim_zoom_rotate(&rifle, -1, 0) == -1);   /* a weapon without zoom levels stays unzoomed */
    CHECK(NEAR(aim_field_of_view(&pistol, 1.2f, 0), 0.6f, 1e-5f) && NEAR(aim_field_of_view(&pistol, 1.2f, -1), 1.2f, 1e-6f));
    aim_params_t p;
    CHECK(aim_parameters(&pistol, 0, &p) && NEAR(p.autoaim_angle, pistol.autoaim_angle / 2, 1e-6f) && NEAR(p.autoaim_distance, 60.0f, 1e-3f));
    CHECK(aim_parameters(&pistol, -1, &p) && NEAR(p.deviation_angle, pistol.autoaim_angle, 1e-6f));   /* max(deviation, autoaim) */
}

static void test_look(void) {
    CHECK(NEAR(aim_look_function(&control, 0.0f), 0.0f, 1e-6f));
    CHECK(NEAR(aim_look_function(&control, 0.5f), 0.175f, 1e-5f));
    CHECK(NEAR(aim_look_function(&control, -1.0f), -1.0f, 1e-6f));
    CHECK(NEAR(aim_look_function(&control, 0.9f), 0.79f, 1e-4f));   /* index 4.5: halfway from 0.58 to 1.0 */
    float accel = 0;
    float d0 = aim_look_rate(&control, 0, 1.0f, &accel, 0.5f);   /* first frame: no acceleration yet */
    CHECK(NEAR(d0, 120.0f * 0.0174533f / 30.0f, 1e-5f));
    aim_look_rate(&control, 0, 1.0f, &accel, 0.5f);
    float d1 = aim_look_rate(&control, 0, 1.0f, &accel, 0.5f);   /* held a full second: 3x */
    CHECK(NEAR(d1, 3.0f * d0, 1e-4f));
    float stick = 0.5f;
    accel = 5;
    aim_look_rate(&control, 0, stick, &accel, 0.1f);
    CHECK(accel == 0.0f);                                          /* below the peg threshold resets */
    float pitch = aim_look_rate(&control, 1, 1.0f, NULL, 0.1f);
    CHECK(NEAR(pitch, 60.0f * 0.0174533f / 30.0f, 1e-5f));
    CHECK(aim_pitch_input(0.0f) < 0.31f && aim_pitch_input(0.0f) > 0.29f && aim_pitch_input(1.0f) == 1.0f);
}

static gameplay_t g;

static void spawn_elite(float x, float y, float z) {
    float pos[3] = { x, y, z };
    gameplay_init(&g, 1, 7);   /* keeps g's record pool (a memset first would leak it) */
    int slot = gameplay_spawn(&g, 1, 0, 0, GP_ELITE, GP_COVENANT, pos, 0.0f);
    CHECK(slot == 0);
}

static void test_target(void) {
    aim_params_t p;
    aim_parameters(&pistol, -1, &p);
    float eye[3] = { 0, 0, 0.5f }, dir[3] = { 1, 0, 0 };
    aim_target_t t;
    /* elite 10 wu ahead, body centre on the aim line: locked */
    spawn_elite(10.0f, 0.0f, 0.5f - 0.72f * 0.5f);
    CHECK(aim_find(&g, &p, eye, dir, NULL, &t));
    CHECK(t.actor == 0 && t.autoaim == 1.0f && t.magnetism == 1.0f && NEAR(t.distance, 10.0f, 0.1f));
    /* 4 degrees to the side: outside the 3 degree autoaim cone, inside magnetism's 6 degrees (half angle 3, so partial) */
    float off = 10.0f * tanf(4.0f * 0.0174533f);
    spawn_elite(10.0f, off + 0.72f * 0.0f, 0.5f - 0.72f * 0.5f);
    g.actors[0].autoaim_width = 0.01f;   /* thin, so the pill pull cannot hide the offset */
    CHECK(aim_find(&g, &p, eye, dir, NULL, &t));
    CHECK(t.autoaim == 0.0f && t.magnetism > 0.0f && t.magnetism < 1.0f);
    /* wall in the way */
    gameplay_world_t wall = { blocked_trace, NULL, NULL, NULL, NULL, NULL, NULL, NULL };
    spawn_elite(10.0f, 0.0f, 0.5f - 0.72f * 0.5f);
    CHECK(!aim_find(&g, &p, eye, dir, &wall, &t));
    /* dead, friendly and out of range actors are not targets */
    spawn_elite(10.0f, 0.0f, 0.5f - 0.72f * 0.5f);
    g.actors[0].state = GP_DEAD;
    CHECK(!aim_find(&g, &p, eye, dir, NULL, &t));
    spawn_elite(10.0f, 0.0f, 0.5f - 0.72f * 0.5f);
    g.actors[0].faction = GP_HUMAN;
    CHECK(!aim_find(&g, &p, eye, dir, NULL, &t));
    spawn_elite(40.0f, 0.0f, 0.5f - 0.72f * 0.5f);
    CHECK(!aim_find(&g, &p, eye, dir, NULL, &t));
    /* aim_assist.c:433 game_team_is_enemy(player team, object team) through the allegiance table: a sentinel is a target until a script allies it (c10, c20 ai_allegiance),
     * the Flood are targets, the marines (GP_HUMAN) and the neutral monitor never */
    spawn_elite(10.0f, 0.0f, 0.5f - 0.72f * 0.5f);
    g.actors[0].faction = GP_SENTINEL;
    CHECK(aim_find(&g, &p, eye, dir, NULL, &t) && t.actor == 0);
    gameplay_set_allegiance(&g, GP_PLAYER, GP_SENTINEL, 1);
    CHECK(!aim_find(&g, &p, eye, dir, NULL, &t));
    gameplay_set_allegiance(&g, GP_PLAYER, GP_SENTINEL, 0);
    CHECK(aim_find(&g, &p, eye, dir, NULL, &t));
    g.actors[0].faction = GP_FLOOD;
    CHECK(aim_find(&g, &p, eye, dir, NULL, &t));
    gameplay_set_allegiance(&g, GP_PLAYER, GP_FLOOD, 1);   /* c10's temporary player+flood */
    CHECK(!aim_find(&g, &p, eye, dir, NULL, &t));
    g.actors[0].faction = GP_NEUTRAL;
    CHECK(!aim_find(&g, &p, eye, dir, NULL, &t));
}

/* aim_assist.c:362-366, :421-431: ignored-by-autoaiming actors are skipped, inconsequential ones have their magnetism scaled by matg,
 * hunters (also bipeds) stay targets. */
static void test_unit_flags(void) {
    aim_params_t p;
    aim_parameters(&pistol, -1, &p);
    float eye[3] = { 0, 0, 0.5f }, dir[3] = { 1, 0, 0 };
    aim_target_t t, scaled;
    float off = 10.0f * tanf(4.0f * 0.0174533f);   /* outside autoaim, partial magnetism */
    spawn_elite(10.0f, off, 0.5f - 0.36f);
    g.actors[0].autoaim_width = 0.01f;
    CHECK(aim_find_c(&g, &control, &p, eye, dir, NULL, &t) && t.magnetism > 0.0f);
    g.actors[0].aim_flags = GP_AIM_INCONSEQUENTIAL;
    CHECK(aim_find_c(&g, &control, &p, eye, dir, NULL, &scaled));
    CHECK(NEAR(scaled.magnetism, t.magnetism * control.inconsequential_scale, 1e-6f) && scaled.autoaim == t.autoaim);
    CHECK(aim_find_c(&g, NULL, &p, eye, dir, NULL, &scaled) && scaled.magnetism == t.magnetism);   /* no matg: unscaled */
    g.actors[0].aim_flags = GP_AIM_IGNORED;
    CHECK(!aim_find_c(&g, &control, &p, eye, dir, NULL, &t) && !aim_find(&g, &p, eye, dir, NULL, &t));
    float pos[3] = { 10.0f, 0.0f, 0.5f - 0.45f };
    gameplay_init(&g, 1, 7);   /* keeps g's record pool (a memset first would leak it) */
    CHECK(gameplay_spawn(&g, 1, 0, 0, GP_HUNTER, GP_COVENANT, pos, 0.0f) == 0);
    CHECK(aim_find_c(&g, &control, &p, eye, dir, NULL, &t) && t.actor == 0);   /* hunters are bipeds: not skipped */
}

static float angle_between(const float a[3], const float b[3]) {
    float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    return acosf(d > 1 ? 1 : d < -1 ? -1 : d);
}

static void test_projectile(void) {
    aim_params_t p;
    aim_parameters(&rifle, -1, &p);   /* autoaim 6 degrees */
    float eye[3] = { 0, 0, 0.5f }, dir[3] = { 1, 0, 0 }, hit[3] = { 128, 0, 0.5f }, out[3];
    /* target 2 degrees left and close: full autoaim, the aim bends onto it and stays inside the deviation cone */
    float off = 10.0f * tanf(2.0f * 0.0174533f);
    spawn_elite(10.0f, off, 0.5f - 0.36f);
    g.actors[0].autoaim_width = 0.01f;
    aim_target_t t;
    CHECK(aim_find(&g, &p, eye, dir, NULL, &t));
    CHECK(t.autoaim > 0.9f);
    aim_projectile(&p, &t, eye, dir, hit, out);
    float to_target[3] = { t.vector[0] / t.distance, t.vector[1] / t.distance, t.vector[2] / t.distance };
    CHECK(angle_between(out, to_target) < 0.01f);                 /* essentially on the target */
    CHECK(angle_between(out, dir) <= p.deviation_angle + 1e-4f);
    /* no target: straight at the camera ray's end */
    aim_projectile(&p, NULL, eye, dir, hit, out);
    CHECK(angle_between(out, dir) < 1e-4f);
    /* a target beyond the deviation cone is pinned to its edge */
    aim_target_t far = t;
    far.position[1] = 5.0f; far.position[0] = 10.0f; far.autoaim = 1.0f;
    aim_projectile(&p, &far, eye, dir, hit, out);
    CHECK(NEAR(angle_between(out, dir), p.deviation_angle, 1e-3f));
}

static void test_autolevel(void) {
    float held = 0.0f, pitch = 0.5f;
    for (int i = 0; i < 5; i++) pitch = aim_autolevel(&control, &held, pitch, 1.0f, 0, 0.0f, 0.053f, 1.0f / 30.0f);
    CHECK(pitch == 0.5f);   /* not engaged yet: held ticks below the minimum */
    for (int i = 0; i < 90; i++) pitch = aim_autolevel(&control, &held, pitch, 1.0f, 0, 0.0f, 0.053f, 1.0f / 30.0f);
    CHECK(pitch < 0.5f && pitch > 0.2f);   /* eases, gently */
    float before = pitch;
    pitch = aim_autolevel(&control, &held, pitch, 1.0f, 1, 0.0f, 0.053f, 1.0f / 30.0f);   /* pitch input: off and reset */
    CHECK(pitch == before && held == 0.0f);
    held = 100.0f;
    pitch = aim_autolevel(&control, &held, pitch, 1.0f, 0, 0.5f, 0.053f, 1.0f / 30.0f);    /* magnetism: off */
    CHECK(pitch == before);
}

static void test_magnetism(void) {
    aim_tracker_t tr;
    aim_tracker_reset(&tr);
    aim_target_t t;
    memset(&t, 0, sizeof(t));
    t.actor = 0; t.magnetism = 1.0f; t.autoaim = 1.0f;
    t.position[0] = 10; t.vector[0] = 10; t.actor_pos[0] = 10;
    float eye[3] = { 0, 0, 0 }, look[2] = { 0.1f, 0.05f };
    const float tick = 1.0f / 30.0f;
    aim_magnetism(&control, &tr, &t, eye, look, tick);   /* first sight: no velocity yet, input scaled by 1 - friction */
    CHECK(NEAR(look[0], 0.1f * 0.4f, 1e-6f) && NEAR(look[1], 0.05f * 0.4f, 1e-6f));
    t.position[1] = 0.05f; t.vector[1] = 0.05f; t.actor_pos[1] = 0.05f;   /* actor moved left (+y) by 0.05 in a tick: yaw adhesion follows it */
    look[0] = 0.0f; look[1] = 0.0f;
    aim_magnetism(&control, &tr, &t, eye, look, tick);
    CHECK(look[0] > 0.0f && look[0] < 0.01f);
    t.magnetism = 0.0f;
    look[0] = 0.1f;
    aim_magnetism(&control, &tr, &t, eye, look, tick);
    CHECK(look[0] == 0.1f && !tr.valid);
}

/* Regression: a stationary actor under a turning view. The autoaim point rides the aim ray, the actor does not, so adhesion must
 * stay zero at every frame rate (it once fed the view's own turn back, 1.33x at 30 fps and running away below ~21 fps). */
static void test_magnetism_no_feedback(void) {
    const float rates[3] = { 1.0f / 60.0f, 1.0f / 30.0f, 1.0f / 15.0f };
    for (int r = 0; r < 3; r++) {
        float dt = rates[r];
        aim_tracker_t tr;
        aim_tracker_reset(&tr);
        aim_target_t t;
        memset(&t, 0, sizeof(t));
        t.actor = 0; t.magnetism = 1.0f; t.autoaim = 1.0f;
        t.actor_pos[0] = 10.0f;
        float eye[3] = { 0, 0, 0 }, yaw = 0.0f, last_out = 0.0f;
        for (int i = 0; i < 40; i++) {
            t.position[0] = 10.0f * cosf(yaw); t.position[1] = 10.0f * sinf(yaw);   /* point on the (turning) aim ray */
            t.vector[0] = t.position[0]; t.vector[1] = t.position[1];
            float look[2] = { 0.05f, 0.0f };
            aim_magnetism(&control, &tr, &t, eye, look, dt);
            last_out = look[0];
            yaw += look[0] * dt * 30.0f;
        }
        CHECK(NEAR(last_out, 0.05f * 0.4f, 1e-5f));   /* input * (1 - friction), no adhesion */
    }
}

/* Magnetism velocity is per tick (aim_assist.c:694-711, object_get_velocities), so a constant 0.05 wu per tick must give the same
 * adhesion at 60, 30 and 15 fps. A jump (teleport, stall) is first sight: no one-frame kick. */
static void test_magnetism_rate_independent(void) {
    const float rates[3] = { 1.0f / 60.0f, 1.0f / 30.0f, 1.0f / 15.0f };
    float out[3];
    for (int r = 0; r < 3; r++) {
        float ticks = rates[r] * 30.0f;
        aim_tracker_t tr;
        aim_tracker_reset(&tr);
        aim_target_t t;
        memset(&t, 0, sizeof(t));
        t.actor = 0; t.magnetism = 1.0f; t.autoaim = 1.0f;
        t.position[0] = 10.0f; t.vector[0] = 10.0f; t.actor_pos[0] = 10.0f;
        float eye[3] = { 0, 0, 0 }, look[2] = { 0, 0 };
        aim_magnetism(&control, &tr, &t, eye, look, rates[r]);   /* first sight */
        t.actor_pos[1] = 0.05f * ticks; t.position[1] = t.actor_pos[1]; t.vector[1] = t.actor_pos[1];
        look[0] = 0.0f; look[1] = 0.0f;
        aim_magnetism(&control, &tr, &t, eye, look, rates[r]);
        out[r] = look[0];
    }
    CHECK(out[0] > 0.0f && NEAR(out[1], out[0], 1e-4f) && NEAR(out[2], out[0], 1e-4f));
    for (int j = 0; j < 2; j++) {   /* the actor teleports 5 wu, then the eye does */
        aim_tracker_t tr;
        aim_tracker_reset(&tr);
        aim_target_t t;
        memset(&t, 0, sizeof(t));
        t.actor = 0; t.magnetism = 1.0f; t.autoaim = 1.0f;
        t.position[0] = 10.0f; t.vector[0] = 10.0f; t.actor_pos[0] = 10.0f;
        float eye[3] = { 0, 0, 0 }, look[2] = { 0, 0 };
        aim_magnetism(&control, &tr, &t, eye, look, 1.0f / 30.0f);
        if (j == 0) { t.actor_pos[1] = 5.0f; t.position[1] = 5.0f; t.vector[1] = 5.0f; }
        else eye[1] = -5.0f, t.vector[1] = 5.0f;
        look[0] = 0.0f; look[1] = 0.0f;
        aim_magnetism(&control, &tr, &t, eye, look, 1.0f / 30.0f);
        CHECK(look[0] == 0.0f && look[1] == 0.0f);
    }
}

/* Ammo and compass digits (level.c numeric_entry): 37 of 60 rounds is "37", a full magazine "60", an empty one "00". */
static void test_numeric_counter(void) {
    CHECK(numeric_counter(60, 37.0f / 60.0f, 0, 10) == 7 && numeric_counter(60, 37.0f / 60.0f, 1, 10) == 3);
    CHECK(numeric_counter(60, 1.0f, 0, 10) == 0 && numeric_counter(60, 1.0f, 1, 10) == 6);
    CHECK(numeric_counter(60, 0.0f, 0, 10) == 0 && numeric_counter(60, 0.0f, 1, 10) == 0);
    CHECK(numeric_counter(60, 2.0f, 1, 10) == 6 && numeric_counter(60, -1.0f, 0, 10) == 0);   /* clamped to 0..limit */
    CHECK(numeric_counter(8, 0.5f, 0, 8) == 4);   /* the compass: 8 bitmaps, limit 8, a half turn */
    CHECK(numeric_counter(8, 0.99f, 0, 8) == 0 && numeric_counter(8, 0.0f, 0, 8) == 0);   /* a full turn wraps to north */
    CHECK(numeric_counter(60, 0.5f, 0, 0) == 0);
}

int main(int argc, char **argv) {
    const char *path = argc > 1 ? argv[1] : "assets_build/a10/tags.pak";
    FILE *f = fopen(path, "rb");
    if (f) {
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        pak = malloc((size_t)n);
        if (!pak || fread(pak, 1, (size_t)n, f) != (size_t)n || memcmp(pak, "DCTG", 4)) { printf("FAIL bad pak\n"); return 1; }
        fclose(f);
        memcpy(&pak_count, pak + 4, 4);
        load_tags();
    } else {
        printf("SKIP tag checks: %s missing\n", path);
    }
    test_zoom();
    test_look();
    test_numeric_counter();
    test_target();
    test_unit_flags();
    test_projectile();
    test_autolevel();
    test_magnetism();
    test_magnetism_no_feedback();
    test_magnetism_rate_independent();
    printf(failures ? "aim_test: %d FAILED\n" : "aim_test: ok\n", failures);
    return failures ? 1 : 0;
}
