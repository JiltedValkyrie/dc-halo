/* GitHub #19: crouching in the air lifts the feet (OpenCE units/bipeds.c:3915-3953 crouch_velocity, :2612 added before the pill move, :3042 taken off after; Parity PASS on the issue).
 *
 * level.c's pipeline as player_walk_bip / the crouch block run it, at 30 Hz: the crouch blend moves 1/6 a tick toward its target (COLL_CROUCH_TIME 0.2 s), the pill and the mover get the blend, and
 * while airborne a blend change over 0.01 a tick calls amove_player_crouch_lift((standing - crouching pill height) * change). Standing up in the air is the same with the sign the other way.
 * usage: crouch_lift_test <dir>   expects <dir>/step_{10,70,80,90}.dcc/.dcm (a box x 1..6.5 of that many centi wu in a room 4 wu high) and <dir>/ceil.dcc/.dcm (an empty room 1.2 wu high).
 * Prints "crouch_lift: N failures". Needs src/actor_mover.c src/bipmove.c src/collision.c. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "actor_mover.h"
#include "collision.h"
#include "player_motion.h"

static bipmove_player_info_t PI;
static const float DT = 1.0f / 30.0f;
static int failures;
#define APEX 20
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

typedef struct { float feet[3], vel[2], fall; int grounded; float grounded_ticks, crouch; int top; float h; } body_t;

/* one level.c frame: the blend toward `target`, the lift while airborne, the mover step; forward = throttle along +x */
static void tick(body_t *b, float throttle_f, int jump, float target, int lift_on, amove_player_out_t *out) {
    float des_f, des_s, accel;
    pm_desired(&PI, throttle_f, 0.0f, 0.0f, &des_f, &des_s, &accel);
    const float desired[2] = { des_f, 0.0f };
    pm_velocity_step(b->vel, desired, b->grounded ? accel : pm_accel_air(&PI), DT);
    if (b->grounded) b->grounded_ticks += 1.0f;
    if (jump && b->grounded && pm_can_jump(b->grounded_ticks, 0)) { b->fall = -2.1f; b->grounded = 0; b->grounded_ticks = 0.0f; }
    const float was = b->crouch, step = DT / 0.2f;
    b->crouch = was < target ? fminf(was + step, target) : fmaxf(was - step, target);
    const float change = b->crouch - was;
    if (lift_on && !b->grounded && (change > 0.01f || change < -0.01f)) amove_player_crouch_lift((amove_player_height(0.0f) - amove_player_height(1.0f)) * change);
    amove_player_in_t in = { { b->vel[0] * DT, b->vel[1] * DT }, { 1.0f, 0.0f }, DT, b->crouch, b->fall, !b->grounded, 0, 0.0f, 0.0f, { 0.0f, 0.0f } };
    const float aim[3] = { 1.0f, 0.0f, 0.0f };
    amove_player_step_aim(&in, aim, b->feet, out);
    b->fall = out->fall_speed; b->grounded = out->grounded;
    if (b->h > 0.0f && b->grounded && b->feet[0] > 1.3f && b->feet[2] > b->h + 0.15f) b->top = 1;
}

static void settle(body_t *b, float x, float crouch) {
    memset(b, 0, sizeof *b);
    b->feet[0] = x; b->feet[2] = 0.45f; b->crouch = crouch;
    amove_reset_all();
    amove_player_out_t out;
    for (int i = 0; i < 40; i++) tick(b, 0.0f, 0, crouch, 0, &out);
    b->grounded_ticks = 20.0f;
}

/* a jump in place from x = -2 (free air); the blend goes to `target` from air tick `from` (-1 never); returns feet z / fall speed at air tick `at` */
static void free_jump(float start_crouch, float target, int from, int lift_on, int at, float *z, float *fall, float *z_peak) {
    body_t b; amove_player_out_t out;
    settle(&b, -2.0f, start_crouch);
    float want = start_crouch;
    tick(&b, 0.0f, 1, want, lift_on, &out);
    *z_peak = b.feet[2];
    for (int t = 1; t <= at; t++) {
        if (from >= 0 && t >= from) want = target;
        tick(&b, 0.0f, 0, want, lift_on, &out);
        if (b.feet[2] > *z_peak) *z_peak = b.feet[2];
    }
    *z = b.feet[2]; *fall = b.fall;
}

/* a standing jump from `gap` before the box edge (x = 1), forward held; crouching from air tick `from`; 1 when it ends on top */
static int box_jump(float h, float gap, int from, int lift_on) {
    body_t b; amove_player_out_t out;
    settle(&b, 1.0f - gap - 0.2f, 0.0f);
    b.h = h;
    float want = 0.0f;
    tick(&b, 0.0f, 1, want, lift_on, &out);
    for (int t = 1; t < 90; t++) {
        if (from >= 0 && t >= from) want = 1.0f;
        tick(&b, 1.0f, 0, want, lift_on, &out);
    }
    return b.top;
}
static int box_any(float h, int from, int lift_on) {
    for (int g = 0; g <= 12; g++) if (box_jump(h, (float)g * 0.05f, from, lift_on)) return 1;
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage\n"); return 2; }
    memset(&PI, 0, sizeof PI);
    PI.run_forward_speed = 2.25f; PI.run_backward_speed = 2.0f; PI.run_sideways_speed = 2.0f; PI.run_acceleration = 0.32f;
    PI.sneak_forward_speed = 0.9f; PI.sneak_backward_speed = 0.65f; PI.sneak_sideways_speed = 0.6f; PI.sneak_acceleration = 0.16f; PI.airborne_acceleration = 0.035f;
    amove_set_enabled(1);
    char dcc[1024], dcm[1024];
    #define LOAD(name) do { snprintf(dcc, sizeof dcc, "%s/%s.dcc", argv[1], name); snprintf(dcm, sizeof dcm, "%s/%s.dcm", argv[1], name); \
        if (coll_load(dcc) || amove_load(dcm)) { fprintf(stderr, "cannot load %s\n", name); return 3; } } while (0)

    /* free air: the lift is the pill height difference, once, and the velocity is unchanged */
    LOAD("step_10");
    const float full = amove_player_height(0.0f) - amove_player_height(1.0f);
    CHECK(fabsf(full - 0.2f) < 1.0e-4f);   /* the cyborg row: standing 0.70, crouching 0.50 */
    float z0, f0, p0, z1, f1, p1;
    free_jump(0.0f, 1.0f, -1, 1, 20, &z0, &f0, &p0);   /* no crouch: the control */
    free_jump(0.0f, 1.0f, 8, 1, 20, &z1, &f1, &p1);    /* crouch from air tick 8 on */
    CHECK(fabsf((z1 - z0) - full) < 2.0e-3f);          /* the feet rose by the whole difference over the six ticks */
    CHECK(fabsf(f1 - f0) < 1.0e-3f);                   /* the velocity is the same: the displacement was taken off it again (bipmove.c:1895) */
    free_jump(0.0f, 1.0f, 8, 0, 20, &z1, &f1, &p1);    /* the old behaviour, no lift: the feet do not move */
    CHECK(fabsf(z1 - z0) < 1.0e-3f);
    /* on the ground the crouch lifts nothing */
    {
        body_t b; amove_player_out_t out;
        settle(&b, -2.0f, 0.0f);
        const float rest = b.feet[2];
        for (int t = 0; t < 12; t++) tick(&b, 0.0f, 0, 1.0f, 1, &out);
        CHECK(b.grounded && fabsf(b.feet[2] - rest) < 1.0e-3f);
    }
    /* standing up in the air lowers the feet by the same amount (the sign stays) */
    free_jump(1.0f, 1.0f, -1, 1, 20, &z0, &f0, &p0);   /* crouched all the way: the control */
    free_jump(1.0f, 0.0f, 8, 1, 20, &z1, &f1, &p1);
    CHECK(fabsf((z0 - z1) - full) < 2.0e-3f);
    CHECK(fabsf(f1 - f0) < 1.0e-3f);

    /* reach: a standing jump tops a box of 0.70 wu and not 0.80; a crouch at the apex (air tick 20: 2.1 / 3.2087 s) gains about 0.10 (Junior: 0.80), one on the way up (tick 8) up to the whole 0.20 */
    LOAD("step_70");  CHECK(box_any(0.70f, -1, 1));
    LOAD("step_80");  CHECK(!box_any(0.80f, -1, 1)); CHECK(box_any(0.80f, APEX, 1)); CHECK(!box_any(0.80f, APEX, 0)); CHECK(box_any(0.80f, 8, 1));
    LOAD("step_90");  CHECK(!box_any(0.90f, -1, 1)); CHECK(!box_any(0.90f, APEX, 1));
    /* a ceiling: the lift goes through the collision, the head never ends above it (the pill top = the feet + 0.5 standing, + 0.3 crouched) */
    LOAD("ceil");
    {
        body_t b; amove_player_out_t out;
        settle(&b, -2.0f, 0.0f);
        float want = 0.0f, worst = 0.0f;
        tick(&b, 0.0f, 1, want, 1, &out);
        for (int t = 1; t < 40; t++) {
            if (t >= 2) want = 1.0f;
            tick(&b, 0.0f, 0, want, 1, &out);
            const float top = b.feet[2] + amove_player_height(b.crouch) + 0.2f;
            if (top > worst) worst = top;
        }
        CHECK(worst <= 1.2f + 2.0e-3f);
        CHECK(b.grounded);
    }

    printf("crouch_lift: %d failures\n", failures);
    return failures != 0;
}
