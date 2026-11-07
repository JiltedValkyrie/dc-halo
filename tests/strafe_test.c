/* The player's walk over real floors, tick by tick (her report, c10: strafing is JERKY, forward / back is fine).
 *
 * level.c's per frame pipeline, as it is: the throttle (pm_normalise_throttle), the desired velocity (pm_desired: the tag speeds, run 2.25 forward, 2.0 sideways), the velocity step
 * (pm_velocity_step: ground acceleration 9.6 wu/s^2 on the ground, 1.05 in the air), the step across and along the facing, amove_player_step_aim over the map's real collision (.dcc / .dcm),
 * the grounded flag and the hard-landing freeze. The same walk is made in eight facings, forward then strafing, from many start points of the map's floor, and the step the body really made
 * each tick is measured along its direction: a smooth walk keeps it at speed * dt.
 * usage: strafe_test <map.dcc> <map.dcm> <start x y z> <points> [dt]   Needs src/actor_mover.c src/bipmove.c src/collision.c. Prints the worst runs and a summary; exit 1 when a strafe is rougher than 1.5x the forward walk of the same place. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "actor_mover.h"
#include "collision.h"
#include "player_motion.h"

typedef struct {
    float step[600];        /* the distance along the walking direction made each tick (wu) */
    int grounded[600];
    float vel_len[600], fall_speed[600], impact[600], freeze[600];   /* per tick: the velocity state, the fall speed, the landing impact and the freeze left */
    int n;
    float rough;            /* the largest change of the step between two ticks once the speed is up */
    float mean;             /* the mean step once the speed is up */
    unsigned flicker;       /* grounded changes (a landing or a leave of the ground) after the first 20 ticks */
    unsigned freezes;       /* hard landing freezes */
    float end[3];
} walk_t;

static void walk(const float start[3], float yaw, float throttle_f, float throttle_s, float dt, unsigned ticks, walk_t *w) {
    bipmove_player_info_t pi;
    bipmove_kind_t kind;
    memset(w, 0, sizeof(*w));
    if (!amove_player_tags(&pi, &kind)) return;
    float feet[3] = { start[0], start[1], start[2] }, vel[2] = { 0, 0 }, fall = 0.0f, land_freeze = 0.0f;
    int grounded = 0;
    amove_reset_all();
    float hx = cosf(yaw), hy = sinf(yaw), rx = sinf(yaw), ry = -cosf(yaw);
    const float yaw_rate = getenv("STRAFE_YAWRATE") ? (float)atof(getenv("STRAFE_YAWRATE")) : 0.0f;   /* rad/s: the player looks round while he walks */
    const int grace = getenv("STRAFE_GRACE") != NULL;
    unsigned air_ticks = 0;
    float yaw_now = yaw;
    float dir[2] = { hx * throttle_f + rx * throttle_s, hy * throttle_f + ry * throttle_s };
    const float dl = sqrtf(dir[0] * dir[0] + dir[1] * dir[1]);
    dir[0] /= dl; dir[1] /= dl;
    for (unsigned t = 0; t < 40; t++) {   /* land on the floor first, standing still */
        amove_player_in_t in = { { 0, 0 }, { hx, hy }, dt, 0.0f, fall, !grounded, 0, 0.0f, 0.0f, { 0.0f, 0.0f } };
        amove_player_out_t out;
        const float aim[3] = { hx, hy, 0.0f };
        if (amove_player_step_aim(&in, aim, feet, &out)) return;
        fall = out.fall_speed; grounded = out.grounded;
    }
    float tf = throttle_f, ts = throttle_s;
    const unsigned subs = getenv("STRAFE_SUBSTEP") ? (unsigned)ceilf(dt * 30.0f - 0.05f) : 1u;   /* OpenCE's physics is a fixed 30 Hz tick: a longer frame is several ticks */
    for (unsigned t = 0; t < ticks && t < 600; t++) {
        const float before[2] = { feet[0], feet[1] };
        amove_player_out_t out = { 0 };
        if (!getenv("STRAFE_NOSPLIT")) {   /* as level.c player_walk_bip: the velocity once a frame, the mover in 30 Hz pieces of the frame's step (STRAFE_NOSPLIT: one long step, the old walk) */
            const unsigned pieces = (unsigned)ceilf(dt * 30.0f - 0.05f);
            yaw_now += yaw_rate * dt; hx = cosf(yaw_now); hy = sinf(yaw_now); rx = sinf(yaw_now); ry = -cosf(yaw_now);
            pm_normalise_throttle(&tf, &ts);
            float des_f, des_s, accel;
            pm_desired(&pi, tf, ts, 0.0f, &des_f, &des_s, &accel);
            if (land_freeze > 0.0f) { des_f = des_s = 0.0f; land_freeze -= dt; }
            const float desired[2] = { hx * des_f + rx * des_s, hy * des_f + ry * des_s };
            const int ground_accel = grounded || (grace && air_ticks < 4 && fabsf(fall) < 1.0f);
            pm_velocity_step(vel, desired, ground_accel ? accel : pm_accel_air(&pi), dt);
            const float fwd = (vel[0] * hx + vel[1] * hy) * dt, strafe = (vel[0] * rx + vel[1] * ry) * dt;
            for (unsigned q = 0; q < pieces; q++) {
                float move[2] = { (hx * fwd + rx * strafe) / (float)pieces, (hy * fwd + ry * strafe) / (float)pieces };
                amove_player_in_t in = { { move[0], move[1] }, { hx, hy }, dt / (float)pieces, 0.0f, fall, !grounded, 0, 0.0f, 0.0f, { 0.0f, 0.0f } };
                const float aim[3] = { hx, hy, 0.0f };
                const int was = grounded;
                if (amove_player_step_aim(&in, aim, feet, &out)) return;
                fall = out.fall_speed; grounded = out.grounded;
                air_ticks = grounded ? 0 : air_ticks + 1;
                if (!was && grounded) {
                    const float seconds = pm_landing_seconds(&kind, out.impact);
                    if (seconds > 0.0f) { land_freeze = seconds; w->freezes++; }
                }
            }
        } else
        for (unsigned q = 0; q < subs; q++) {
            const float sdt = dt / (float)subs;
            yaw_now += yaw_rate * sdt; hx = cosf(yaw_now); hy = sinf(yaw_now); rx = sinf(yaw_now); ry = -cosf(yaw_now);
            pm_normalise_throttle(&tf, &ts);
            float des_f, des_s, accel;
            pm_desired(&pi, tf, ts, 0.0f, &des_f, &des_s, &accel);
            if (land_freeze > 0.0f) { des_f = des_s = 0.0f; land_freeze -= sdt; }
            const float desired[2] = { hx * des_f + rx * des_s, hy * des_f + ry * des_s };
            const int ground_accel = grounded || (grace && air_ticks < 4 && fabsf(fall) < 1.0f);   /* a hop of a tick or two over a bump is not an air stretch */
            pm_velocity_step(vel, desired, ground_accel ? accel : pm_accel_air(&pi), sdt);
            const float fwd = (vel[0] * hx + vel[1] * hy) * sdt, strafe = (vel[0] * rx + vel[1] * ry) * sdt;
            float move[2] = { hx * fwd + rx * strafe, hy * fwd + ry * strafe };   /* level.c: heading * fwd + right_axis * strafe */
            amove_player_in_t in = { { move[0], move[1] }, { hx, hy }, sdt, 0.0f, fall, !grounded, 0, 0.0f, 0.0f, { 0.0f, 0.0f } };
            const float aim[3] = { hx, hy, 0.0f };
            const int was = grounded;
            if (amove_player_step_aim(&in, aim, feet, &out)) return;
            fall = out.fall_speed; grounded = out.grounded;
            air_ticks = grounded ? 0 : air_ticks + 1;
            if (!was && grounded) {
                const float seconds = pm_landing_seconds(&kind, out.impact);
                if (seconds > 0.0f) { land_freeze = seconds; w->freezes++; }
            }
        }
        (void)dir;
        w->step[t] = hypotf(feet[0] - before[0], feet[1] - before[1]);   /* the distance made (the path bends when he turns) */
        w->grounded[t] = grounded;
        w->vel_len[t] = sqrtf(vel[0] * vel[0] + vel[1] * vel[1]); w->fall_speed[t] = fall; w->impact[t] = out.impact; w->freeze[t] = land_freeze;
        w->n = (int)t + 1;
    }
    memcpy(w->end, feet, sizeof(w->end));
    const int settle = 30;   /* the first second: the acceleration */
    float sum = 0.0f;
    for (int t = settle; t < w->n; t++) {
        sum += w->step[t];
        if (t > settle) { const float d = fabsf(w->step[t] - w->step[t - 1]); if (d > w->rough) w->rough = d; }
        if (t > 20 && w->grounded[t] != w->grounded[t - 1]) w->flicker++;
    }
    w->mean = w->n > settle ? sum / (float)(w->n - settle) : 0.0f;
}

int main(int argc, char **argv) {
    if (argc < 7) { fprintf(stderr, "usage\n"); return 2; }
    if (coll_load(argv[1])) return 3;
    amove_set_enabled(1);
    if (amove_load(argv[2])) return 4;
    const float start[3] = { (float)atof(argv[3]), (float)atof(argv[4]), (float)atof(argv[5]) };
    const int points = atoi(argv[6]);
    const float dt = argc > 7 ? (float)atof(argv[7]) : 1.0f / 30.0f;
    if (getenv("STRAFE_DUMP")) {   /* STRAFE_DUMP="x y yaw_index side(-1 left, 1 right, 0 forward)": every tick of one walk */
        float x, y; int yaw_index, side;
        if (sscanf(getenv("STRAFE_DUMP"), "%f %f %d %d", &x, &y, &yaw_index, &side) != 4) return 2;
        const float s[3] = { x, y, start[2] };
        walk_t w;
        walk(s, (float)yaw_index * 0.7853982f, side == 0 ? 1.0f : 0.0f, (float)side, dt, 150, &w);
        for (int t = 0; t < w.n; t++) printf("tick %3d step %.4f grounded %d vel %.3f fall %.3f impact %.3f freeze %.3f\n", t, w.step[t], w.grounded[t], w.vel_len[t], w.fall_speed[t], w.impact[t], w.freeze[t]);
        printf("end z %.3f\n", w.end[2]);
        return 0;
    }
    unsigned seed = 12345u;
    unsigned bad = 0, runs = 0, flickers = 0;
    float worst_strafe = 0.0f, worst_forward = 0.0f;
    for (int p = 0; p < points; p++) {
        float s[3] = { start[0], start[1], start[2] };
        if (p) {   /* a spread of points around the start: the map's own floor */
            seed = seed * 1664525u + 1013904223u; const float a = (float)(seed >> 8) / 16777216.0f * 6.2831853f;
            seed = seed * 1664525u + 1013904223u; const float r = 2.0f + (float)(seed >> 8) / 16777216.0f * 30.0f;
            s[0] += cosf(a) * r; s[1] += sinf(a) * r;
        }
        for (int d = 0; d < 8; d++) {
            const float yaw = (float)d * 0.7853982f;
            walk_t left, right, fl, fr;
            walk(s, yaw, 0.0f, -1.0f, dt, 150, &left);
            walk(s, yaw, 0.0f, 1.0f, dt, 150, &right);
            walk(s, (float)((d + 2) & 7) * 0.7853982f, 1.0f, 0.0f, dt, 150, &fl);   /* forward along the very line strafing left walks: the facing turned a quarter round */
            walk(s, (float)((d + 6) & 7) * 0.7853982f, 1.0f, 0.0f, dt, 150, &fr);
            for (int k = 0; k < 2; k++) {
                const walk_t *w = k ? &right : &left, *f = k ? &fr : &fl;
                if (w->n < 100 || f->n < 100 || w->mean < 0.9f * 2.0f * dt || f->mean < 0.9f * 2.25f * dt) continue;   /* a run that did not walk at speed met a wall */
                runs++;
                flickers += w->flicker;
                if (w->rough > worst_strafe) worst_strafe = w->rough;
                if (f->rough > worst_forward) worst_forward = f->rough;
                /* the same line, forward and sidestep: the sidestep may not be rougher than the forward walk (the speeds differ by 2.25 / 2.0, so the step change is scaled) */
                if (w->rough > 0.12f * 2.0f * dt && w->rough > 1.5f * f->rough * (2.0f / 2.25f) + 0.06f * dt) {
                    bad++;
                    if (bad <= 8) printf("ROUGH strafe %s at (%.2f %.2f) facing %d: step change %.4f (forward along the same line %.4f), mean %.4f, grounded changes %u (forward %u)\n",
                                         k ? "right" : "left", s[0], s[1], d, w->rough, f->rough, w->mean, w->flicker, f->flicker);
                }
            }
        }
    }
    printf("strafe: %u runs, %u rough, worst strafe step change %.4f wu, worst forward %.4f wu, %u grounded changes, dt %.4f\n", runs, bad, worst_strafe, worst_forward, flickers, dt);
    const float rate = runs ? (float)flickers / (float)runs : 0.0f;
    printf("strafe: %.2f ground changes a run, %.2f%% rough\n", (double)rate, runs ? 100.0 * (double)bad / (double)runs : 0.0);
    if (rate > 1.6f || (runs && (double)bad / (double)runs > 0.02)) return 1;   /* the unsplit walk at 66 ms: 3.0 a run */
    return 0;

}
