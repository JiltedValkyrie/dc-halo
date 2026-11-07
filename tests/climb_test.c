/* The player climbing onto things (her report: "jumping on top of things must work as in CE").
 *
 * level.c's pipeline as it is: pm_desired / pm_velocity_step (OpenCE bipeds.c :3775-3864), the jump (biped_jump :1879-1907, the tag's jump_velocity), amove_player_step_aim over the
 * map's collision (OpenCE collision_move_pill: sphere / edge cylinder features, no step-up code anywhere), 30 Hz ticks. The world is a hand built room with a box in it
 * (tests/bipmove_fixtures.py room_scene: the box spans x 1..2.5, the whole width; its top is `h` high), so every height is the same edge.
 * usage: climb_test <dir> <h centi>...   expects <dir>/step_<centi>.dcc/.dcm.  CLIMB_OLD=1: the pre-tags feel (jump 1.4 wu/s, near-instant acceleration, gravity 3.2) for comparison.
 * Prints per height: W = walked into the edge at run speed ends on top; S = a standing jump (forward held after take-off) from some gap lands on top, with the widest gap (wu);
 * R = a running jump from some take-off distance lands on top, with how many of the 11 take-off distances (0 .. 1.0 wu before the edge, step 0.1) do. Exit 0 always (a measurement).
 * Needs src/actor_mover.c src/bipmove.c src/collision.c. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "actor_mover.h"
#include "collision.h"
#include "player_motion.h"

static bipmove_player_info_t PI;
static const float DT = 1.0f / 30.0f;
static int old_feel;

typedef struct { float feet[3], vel[2], fall; int grounded; float grounded_ticks; int top; float h; } body_t;

static void tick(body_t *b, float throttle_f, int jump, amove_player_out_t *out) {
    float des_f, des_s, accel;
    pm_desired(&PI, throttle_f, 0.0f, 0.0f, &des_f, &des_s, &accel);
    const float desired[2] = { des_f, 0.0f };   /* facing +x */
    const float acc = old_feel ? 60.0f : (b->grounded ? accel : pm_accel_air(&PI));
    pm_velocity_step(b->vel, desired, acc, DT);
    if (b->grounded) b->grounded_ticks += 1.0f;
    if (jump && b->grounded && pm_can_jump(b->grounded_ticks, 0)) {
        b->fall = old_feel ? -1.4f : -2.1f;
        b->grounded = 0; b->grounded_ticks = 0.0f;
    }
    amove_player_in_t in = { { b->vel[0] * DT, b->vel[1] * DT }, { 1.0f, 0.0f }, DT, 0.0f, b->fall, !b->grounded, 0, 0.0f, 0.0f, { 0.0f, 0.0f } };
    const float aim[3] = { 1.0f, 0.0f, 0.0f };
    amove_player_step_aim(&in, aim, b->feet, out);
    b->fall = out->fall_speed; b->grounded = out->grounded;
    if (b->h > 0.0f && b->grounded && b->feet[0] > 1.3f && b->feet[0] < 6.0f && b->feet[2] > b->h + 0.15f) b->top = 1;   /* stood on the box top */
    if (getenv("CLIMB_TRACE") && b->feet[0] > 0.3f && b->feet[0] < 1.6f) printf("   x %.3f z %.3f g %d fall %.2f vel %.2f\n", b->feet[0], b->feet[2], b->grounded, b->fall, b->vel[0]);
}

static void settle(body_t *b, float x) {
    memset(b, 0, sizeof *b);
    b->feet[0] = x; b->feet[1] = 0.0f; b->feet[2] = 0.45f;   /* centre of the lower sphere, dropped onto the floor */
    amove_reset_all();
    amove_player_out_t out;
    for (int i = 0; i < 40; i++) tick(b, 0.0f, 0, &out);
    b->grounded_ticks = 20.0f;
}

static int on_top(const body_t *b, float h) { (void)h; return b->top; }

static float H;
static int walk_into(float h) {
    body_t b; amove_player_out_t out;
    settle(&b, -1.0f);
    b.h = H;
    for (int i = 0; i < 150; i++) tick(&b, 1.0f, 0, &out);
    if (getenv("CLIMB_DEBUG")) printf("  walk end feet %.3f %.3f %.3f grounded %d fall %.3f vel %.3f\n", b.feet[0], b.feet[1], b.feet[2], b.grounded, b.fall, b.vel[0]);
    return on_top(&b, h);
}

/* a jump from rest `gap` before the edge (the sphere's front at the edge when gap = 0), forward held from the take-off */
static int stand_jump(float h, float gap) {
    body_t b; amove_player_out_t out;
    settle(&b, 1.0f - gap - 0.2f);
    b.h = H;
    tick(&b, 0.0f, 1, &out);
    for (int i = 0; i < 90; i++) tick(&b, 1.0f, 0, &out);
    return on_top(&b, h);
}

/* run up, jump when the sphere is `dist` before the edge, forward held */
static int run_jump(float h, float dist) {
    body_t b; amove_player_out_t out;
    settle(&b, -2.2f);
    b.h = H;
    for (int i = 0; i < 400 && b.feet[0] + 0.2f < 1.0f - dist; i++) tick(&b, 1.0f, 0, &out);
    tick(&b, 1.0f, 1, &out);
    for (int i = 0; i < 90; i++) tick(&b, 1.0f, 0, &out);
    return on_top(&b, h);
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage\n"); return 2; }
    old_feel = getenv("CLIMB_OLD") != NULL;
    memset(&PI, 0, sizeof PI);
    PI.run_forward_speed = 2.25f; PI.run_backward_speed = 2.0f; PI.run_sideways_speed = 2.0f; PI.run_acceleration = 0.32f;
    PI.sneak_forward_speed = 0.9f; PI.sneak_backward_speed = 0.65f; PI.sneak_sideways_speed = 0.6f; PI.sneak_acceleration = 0.16f; PI.airborne_acceleration = 0.035f;
    amove_set_enabled(1);
    printf("%s feel\n", old_feel ? "OLD" : "TAG");
    for (int a = 2; a < argc; a++) {
        const int centi = atoi(argv[a]);
        char dcc[1024], dcm[1024];
        snprintf(dcc, sizeof dcc, "%s/step_%02d.dcc", argv[1], centi);
        snprintf(dcm, sizeof dcm, "%s/step_%02d.dcm", argv[1], centi);
        if (coll_load(dcc)) { fprintf(stderr, "cannot load %s\n", dcc); return 3; }
        if (amove_load(dcm)) { fprintf(stderr, "cannot load %s\n", dcm); return 4; }
        const float h = (float)centi / 100.0f;
        H = h;
        const int w = walk_into(h);
        float widest = -1.0f;
        for (int g = 0; g <= 12; g++) if (stand_jump(h, (float)g * 0.05f)) widest = (float)g * 0.05f;
        int runs = 0;
        for (int d = 0; d <= 10; d++) runs += run_jump(h, (float)d * 0.1f);
        printf("h %.2f  W %c  S %s (gap %.2f)  R %2d/11\n", h, w ? 'Y' : '-', widest >= 0.0f ? "Y" : "-", widest, runs);
    }
    return 0;
}
