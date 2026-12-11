#include <string.h>
#include <stdint.h>
#include "chasecam.h"
#include "dce_mem.h"

/* -ffast-math (the DC build) folds v == v to true, so test the exponent bits instead (same as deadcam.c). */
static int finite_f(float v) {
    uint32_t u;
    dce_memcpy(&u, &v, sizeof u);
    return (u & 0x7F800000u) != 0x7F800000u;
}

static const int param_first[CHASECAM_PARAMS] = { 0, 3, 6 };
static const int param_count[CHASECAM_PARAMS] = { 3, 3, 1 };            /* observer_parameter_derivative_real_counts (the three here are all plain reals) */
static const float param_max_acc[CHASECAM_PARAMS] = { 1500.0f, 1500.0f, 100000.0f };   /* observer_maximum_accelerations */

static float min_f(float a, float b) { return a < b ? a : b; }
static float max_f(float a, float b) { return a > b ? a : b; }

static void pack(const chasecam_cmd_t *cmd, float out[CHASECAM_REALS]) {
    for (int i = 0; i < 3; i++) { out[i] = cmd->focus[i]; out[3 + i] = cmd->offset[i]; }
    out[6] = cmd->distance;
}

static int cmd_ok(const chasecam_cmd_t *cmd) {
    float all[CHASECAM_REALS];
    pack(cmd, all);
    for (int i = 0; i < CHASECAM_REALS; i++) if (!finite_f(all[i])) return 0;
    for (int i = 0; i < 3; i++) if (!finite_f(cmd->velocity[i])) return 0;
    return 1;
}

static void unpack(const float in[CHASECAM_REALS], chasecam_cmd_t *out) {
    for (int i = 0; i < 3; i++) { out->focus[i] = in[i]; out->offset[i] = in[3 + i]; }
    out->distance = in[6];
}

void chasecam_reset(chasecam_t *c) {
    dce_memset(c, 0, sizeof *c);
}

void chasecam_foot(chasecam_t *c, const float eye[3]) {
    if (c->active || !finite_f(eye[0]) || !finite_f(eye[1]) || !finite_f(eye[2])) return;
    dce_memset(c->foot, 0, sizeof c->foot);
    dce_memcpy(c->foot, eye, 12);
    c->have_foot = 1;
}

int chasecam_busy(const chasecam_t *c) {
    return c->active && c->pause > 0.0f;
}

static int settled(const chasecam_t *c) {
    if (c->pause > 0.0f) return 0;
    for (int i = 0; i < CHASECAM_PARAMS; i++) if (c->timer[i] != 0.0f) return 0;
    return 1;
}

/* observer_update_polynomial + accelerations + velocities + positions + the timers, one frame of dt > 0. */
static void pass_time(chasecam_t *c, float dt) {
    float disp[CHASECAM_REALS];
    for (int k = 0; k < CHASECAM_REALS; k++) disp[k] = c->target[k] - c->p[k];   /* observer_find_displacement */

    for (int i = 0; i < CHASECAM_PARAMS; i++) {                                  /* observer_update_polynomial (the command is always valid) */
        if (!(c->timer[i] > dt)) continue;
        float it = 1.0f / c->timer[i], it2 = it * it, it3 = it2 * it, it4 = it3 * it, it5 = it4 * it;
        for (int j = 0; j < param_count[i]; j++) {
            int k = param_first[i] + j;
            c->a[k] = c->acc[k] * it3 * 0.5f - (c->vel[k] * it4 * 3.0f + disp[k] * it5 * 6.0f);
            c->b[k] = c->vel[k] * it3 * 7.0f + disp[k] * it4 * 15.0f - c->acc[k] * it2;
            c->c[k] = c->acc[k] * it * 0.5f - (c->vel[k] * it2 * 4.0f + disp[k] * it3 * 10.0f);
            c->d[k] = 0.0f;
            c->e[k] = 0.0f;
            c->f[k] = disp[k];
            if (i == 0) {                                                        /* the focus moves on at the unit's own velocity */
                float final_velocity = c->focus_velocity[j] * CHASECAM_TICKS_PER_SECOND;
                c->a[k] -= 3.0f * final_velocity * it4;
                c->b[k] += 8.0f * final_velocity * it3;
                c->c[k] -= 6.0f * final_velocity * it2;
                c->e[k] += final_velocity;
            }
        }
    }

    for (int i = 0; i < CHASECAM_PARAMS; i++) {                                  /* observer_update_accelerations */
        float r = c->timer[i] - dt;
        if (r > 0.0f) {
            float r2 = r * r, r3 = r2 * r;
            for (int j = 0; j < param_count[i]; j++) {
                int k = param_first[i] + j;
                c->acc[k] = 20.0f * c->a[k] * r3 + 12.0f * c->b[k] * r2 + 6.0f * c->c[k] * r + 2.0f * c->d[k];
                if (c->acc[k] > param_max_acc[i] || c->acc[k] < -param_max_acc[i]) {
                    float own = c->timer[i];
                    for (int o = 0; o < CHASECAM_PARAMS; o++)
                        if (o != i && c->timer[o] == own) c->timer[o] = 0.0f;
                    c->timer[i] = 0.0f;
                }
            }
        } else {
            for (int j = 0; j < param_count[i]; j++) c->acc[param_first[i] + j] = 0.0f;
        }
    }

    for (int i = 0; i < CHASECAM_PARAMS; i++) {                                  /* observer_update_velocities */
        float r = c->timer[i] - dt;
        for (int j = 0; j < param_count[i]; j++) {
            int k = param_first[i] + j;
            if (r > 0.0f) {
                float r2 = r * r, r3 = r2 * r, r4 = r3 * r;
                c->vel[k] = 5.0f * c->a[k] * r4 + 4.0f * c->b[k] * r3 + 3.0f * c->c[k] * r2 + 2.0f * c->d[k] * r + c->e[k];
            } else if (c->force[i]) {
                c->vel[k] = 0.0f;
            } else {
                c->vel[k] = -disp[k] * (1.0f / dt);
            }
        }
    }

    for (int i = 0; i < CHASECAM_PARAMS; i++) {                                  /* observer_update_positions */
        float r = c->timer[i] - dt;
        for (int j = 0; j < param_count[i]; j++) {
            int k = param_first[i] + j;
            if (r > 0.0f) {
                float r2 = r * r, r3 = r2 * r, r4 = r3 * r, r5 = r4 * r;
                c->p[k] += c->a[k] * r5 + c->b[k] * r4 + c->c[k] * r3 + c->d[k] * r2 + c->e[k] * r + c->f[k];
            } else {
                c->p[k] = c->target[k];                                          /* snapped_to_target */
            }
        }
        c->timer[i] = r > 0.0f ? r : 0.0f;                                       /* observer_pass_time */
    }
}

int chasecam_update(chasecam_t *c, float dt, int following, int crouched, const chasecam_cmd_t *cmd, chasecam_cmd_t *out) {
    *out = *cmd;
    if (!cmd_ok(cmd)) return c->active;       /* a bad command moves nothing; the caller still gets its own cmd back */
    if (!finite_f(dt) || dt < 0.0f) dt = 0.0f;
    if (dt > CHASECAM_MAX_DT) dt = CHASECAM_MAX_DT;

    float target[CHASECAM_REALS];
    pack(cmd, target);

    if (!c->active) {
        if (!following) return 0;                          /* the plain first person view */
        c->active = 1;                                     /* following_camera_new + director_set_camera(interpolate) */
        c->following = 1;
        c->crouched = 0;
        dce_memset(c->vel, 0, sizeof c->vel);
        dce_memset(c->acc, 0, sizeof c->acc);
        dce_memset(c->timer, 0, sizeof c->timer);
        dce_memset(c->force, 0, sizeof c->force);
        if (c->have_foot) {
            dce_memcpy(c->p, c->foot, sizeof c->p);            /* the observer is still where the first person view left it */
            c->pause = CHASECAM_PAUSE;
        } else {
            dce_memcpy(c->p, target, sizeof c->p);             /* nothing to ease from: the camera cuts, as before the smoothing */
            c->pause = 0.0f;
        }
    } else if ((following != 0) != c->following) {
        c->following = following != 0;
        c->crouched = 0;                                   /* following_camera_new */
        c->pause = CHASECAM_PAUSE;                         /* director_set_camera(interpolate) */
    }

    /* director_update: the command's per-parameter timers and flags */
    float command_timer = 0.0f, pending[CHASECAM_PARAMS] = { 0.0f, 0.0f, 0.0f };
    uint8_t valid[CHASECAM_PARAMS] = { 0, 0, 0 }, force[CHASECAM_PARAMS] = { 0, 0, 0 };
    if (following) {
        int now = crouched != 0;
        if (now != c->crouched) {                          /* following_camera_update: parameter 1, 0.5 s */
            valid[1] = 1;
            pending[1] = max_f(CHASECAM_CROUCH_TIME, pending[1]);
            c->crouched = now;
        }
    }
    if (c->pause != 0.0f) {
        if (c->pause < CHASECAM_RELEASE && !following) {
            c->pause = 0.0f;
            pending[0] = 0.0f; valid[0] = force[0] = 1;
            pending[2] = 0.0f; valid[2] = force[2] = 1;
        } else {
            command_timer = max_f(command_timer, c->pause);
        }
        c->pause = max_f(0.0f, c->pause - dt);
    }

    /* observer_set_camera + observer_update_command: the pending timers against the running ones, then the command becomes the last command */
    for (int i = 0; i < CHASECAM_PARAMS; i++) {
        float *timer = &pending[i], last = c->timer[i];
        if (valid[i]) {
            if (!force[i] && *timer < last) *timer = min_f(last, 2.0f);
        } else if (command_timer < last) {
            *timer = min_f(last, 2.0f);
        } else {
            *timer = command_timer;
        }
        c->timer[i] = *timer;
        c->force[i] = force[i];
    }
    dce_memcpy(c->target, target, sizeof c->target);
    dce_memcpy(c->focus_velocity, cmd->velocity, sizeof c->focus_velocity);

    if (dt > 0.0f) pass_time(c, dt);                       /* observer_update skips it at dtime 0 */

    if (!following && settled(c)) {                        /* the ease is over: p equals the target (snapped); back to the plain view */
        c->active = 0;
        return 0;
    }
    unpack(c->p, out);
    dce_memcpy(out->velocity, cmd->velocity, sizeof out->velocity);
    return 1;
}
