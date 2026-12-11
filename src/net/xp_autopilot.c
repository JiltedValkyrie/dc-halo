/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* See xp_autopilot.h. */
#include "xp_autopilot.h"
#include <sh4zam/shz_sh4zam.h>
#include <stdio.h>
#include <string.h>
#include "../dce_mem.h"

static const char *const names[XPA_STEPS] = { "SPAWN_WAIT", "GOTO_RIDE", "WAIT_RIDE", "RIDE", "WAIT_OUT_RIDE",
    "GOTO_DRIVE", "WAIT_DRIVE", "DRIVE", "WAIT_OUT_DRIVE", "ROAM" };
const char *xpa_step_name(unsigned step) { return step < XPA_STEPS ? names[step] : "?"; }

static uint32_t rnd(xpa_t *a) { uint32_t x = a->rng ? a->rng : 0x9e3779b9u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; a->rng = x; return x; }
static float frand(xpa_t *a) { return (float)(rnd(a) >> 8) * (1.0f / 16777216.0f); }
static float dist2d(const float a[3], const float b[3]) { return shz_vec2_distance(shz_vec2_init(a[0], a[1]), shz_vec2_init(b[0], b[1])); }

void xpa_init(xpa_t *a, int mode, uint32_t seed, unsigned ride_seconds, unsigned drive_seconds) {
    dce_memset(a, 0, sizeof *a);
    a->mode = (uint8_t)(mode == XPA_WANDER ? XPA_WANDER : XPA_SCRIPT);
    a->rng = seed ? seed : 1u;
    a->want_vehicle = a->want_seat = -1;
    a->ride_ticks = (ride_seconds ? ride_seconds : 8u) * XPA_TICKS;
    a->drive_ticks = (drive_seconds ? drive_seconds : 12u) * XPA_TICKS;
}

static void step_to(xpa_t *a, unsigned s, uint32_t tick, char *log, size_t cap) {
    a->step = (uint8_t)s; a->step_tick = a->stuck_tick = tick; a->sidestep = 0;
    if (s == XPA_GOTO_RIDE || s == XPA_GOTO_DRIVE) a->presses = 0;
    if (log && cap && !log[0]) snprintf(log, cap, "XPQA step %s round %u tick %lu", names[s], (unsigned)a->round, (unsigned long)tick);
}
static void result(xpa_t *a, int pass, char *log, size_t cap, const char *what) {
    if (pass) a->pass++; else a->fail++;
    snprintf(log, cap, "XPQA %s %s (pass %u fail %u)", pass ? "PASS" : "FAIL", what, (unsigned)a->pass, (unsigned)a->fail);
}
/* walk at goal: face it, forward; a stall turns into a sidestep that alternates each second */
static void walk(xpa_t *a, const xpa_self_t *s, const float goal[3], xpa_cmd_t *cmd) {
    const float dx = goal[0] - s->pos[0], dy = goal[1] - s->pos[1];
    cmd->yaw = shz_atan2f(dy, dx);
    cmd->forward = 1.0f;
    if (dist2d(s->pos, a->progress) > XPA_STUCK_WU) { dce_memcpy(a->progress, s->pos, 12); a->stuck_tick = s->tick; }
    else if (s->tick - a->stuck_tick > XPA_STUCK_TICKS) cmd->strafe = ((s->tick - a->stuck_tick) / XPA_TICKS) & 1u ? 1.0f : -1.0f;
}
static int pick(const xpa_seat_t *seats, unsigned n, const float at[3], int driver) {
    int best = -1;
    float bd = 0.0f;
    for (unsigned i = 0; i < n; i++) {
        if (!seats[i].free || (seats[i].driver != 0) != (driver != 0)) continue;
        const float d = dist2d(seats[i].pos, at);
        if (best < 0 || d < bd) { best = (int)i; bd = d; }
    }
    return best;
}
static void roam(xpa_t *a, const xpa_self_t *s, xpa_cmd_t *cmd) {
    if (!a->home_set) { dce_memcpy(a->home, s->pos, 12); a->home_set = 1; }
    if (s->tick - a->press_tick > 6u * XPA_TICKS || dist2d(s->pos, a->goal) < 1.5f || (a->goal[0] == 0 && a->goal[1] == 0)) {
        const float ang = frand(a) * 6.2831853f, r = 4.0f + frand(a) * (XPA_WANDER_RADIUS - 4.0f);
        const shz_sincos_t sc = shz_sincosf(ang);
        a->goal[0] = a->home[0] + r * sc.cos; a->goal[1] = a->home[1] + r * sc.sin; a->goal[2] = a->home[2];
        a->press_tick = s->tick;   /* (the wander's own clock: no press happens while roaming on foot) */
    }
    walk(a, s, a->goal, cmd);
}

void xpa_tick(xpa_t *a, const xpa_self_t *s, const xpa_seat_t *seats, unsigned n, xpa_cmd_t *cmd, char *log, size_t cap) {
    if (log && cap) log[0] = 0;
    dce_memset(cmd, 0, sizeof *cmd);
    cmd->yaw = s->yaw;
    if (n > XPA_MAX_SEATS) n = XPA_MAX_SEATS;
    const uint32_t t = s->tick, in_step = t - a->step_tick;
    if (!s->alive) {
        if (a->step != XPA_SPAWN_WAIT) { snprintf(log, cap, "XPQA note dead during %s: waiting for the respawn", names[a->step]); a->step = XPA_SPAWN_WAIT; a->step_tick = t; }
        return;
    }
    switch (a->step) {
    case XPA_SPAWN_WAIT:
        dce_memcpy(a->home, s->pos, 12); a->home_set = 1; dce_memcpy(a->progress, s->pos, 12);
        step_to(a, a->mode == XPA_WANDER ? XPA_ROAM : XPA_GOTO_RIDE, t, log, cap);
        return;
    case XPA_GOTO_RIDE: case XPA_GOTO_DRIVE: {
        const int driver = a->step == XPA_GOTO_DRIVE;
        if (s->vehicle >= 0) {   /* seated without asking (a respawn in a seat, an earlier press answered late): out first */
            snprintf(log, cap, "XPQA note seated (vehicle %d seat %d) before %s: exit first", s->vehicle, s->seat, names[a->step]);
            a->press_tick = t; a->presses = 1; a->step = (uint8_t)(driver ? XPA_WAIT_OUT_DRIVE : XPA_WAIT_OUT_RIDE); a->step_tick = t;
            return;
        }
        const int i = pick(seats, n, s->pos, driver);
        if (i < 0 || in_step > XPA_GOTO_TICKS) {
            if (in_step > 10u * XPA_TICKS || i >= 0) {
                char what[96];
                snprintf(what, sizeof what, i < 0 ? "no free %s seat in 10 s" : "%s seat not reached in 40 s", driver ? "driver" : "passenger");
                result(a, 0, log, cap, what);
                a->step = (uint8_t)(driver ? XPA_ROAM : XPA_GOTO_DRIVE); a->step_tick = a->stuck_tick = t; a->presses = 0;
                return;
            }
            roam(a, s, cmd);   /* keep moving while none is free */
            return;
        }
        a->want_vehicle = seats[i].vehicle; a->want_seat = seats[i].seat;
        dce_memcpy(a->goal, seats[i].pos, 12);
        if (dist2d(s->pos, seats[i].pos) > XPA_REACH_WU) { walk(a, s, seats[i].pos, cmd); return; }
        a->presses++; a->press_tick = t;
        cmd->action = 1; cmd->yaw = shz_atan2f(seats[i].pos[1] - s->pos[1], seats[i].pos[0] - s->pos[0]);
        snprintf(log, cap, "XPQA enter-requested vehicle %d seat %d (%s) press %u tick %lu", seats[i].vehicle, seats[i].seat,
                 driver ? "driver" : "passenger", (unsigned)a->presses, (unsigned long)t);
        a->step = (uint8_t)(driver ? XPA_WAIT_DRIVE : XPA_WAIT_RIDE); a->step_tick = t;
        return;
    }
    case XPA_WAIT_RIDE: case XPA_WAIT_DRIVE: {
        const int driver = a->step == XPA_WAIT_DRIVE;
        cmd->action = (uint8_t)(t - a->press_tick < XPA_PRESS_TICKS);
        if (s->vehicle >= 0) {
            char what[128];
            snprintf(what, sizeof what, "host-seated vehicle %d seat %d driver %d (asked vehicle %d seat %d) after %lu ticks", s->vehicle, s->seat, s->driver,
                     a->want_vehicle, a->want_seat, (unsigned long)(t - a->press_tick));
            result(a, 1, log, cap, what);
            if (driver && !s->driver) {   /* the host chose another seat (the nearer one): out, then the driver seat again */
                a->wrong++;
                a->press_tick = t; a->presses = 1; a->step = XPA_WAIT_OUT_DRIVE; a->step_tick = t;
                return;
            }
            if (driver) a->wrong = 0;
            dce_memcpy(a->drive_from, s->pos, 12); a->yaw = s->yaw; a->drive_far = 0.0f;
            a->step = (uint8_t)(driver ? XPA_DRIVE : XPA_RIDE); a->step_tick = t; a->last_tick = t;
            return;
        }
        if (t - a->press_tick > XPA_ANSWER_TICKS) {
            if (a->presses < XPA_PRESSES) { snprintf(log, cap, "XPQA no host seat %lu ticks after press %u: again", (unsigned long)(t - a->press_tick), (unsigned)a->presses);
                a->step = (uint8_t)(driver ? XPA_GOTO_DRIVE : XPA_GOTO_RIDE); a->step_tick = t; return; }
            result(a, 0, log, cap, driver ? "no host seat (driver) after 3 presses" : "no host seat (passenger) after 3 presses");
            a->step = (uint8_t)(driver ? XPA_ROAM : XPA_GOTO_DRIVE); a->step_tick = a->stuck_tick = t; a->presses = 0;
        }
        return;
    }
    case XPA_RIDE: case XPA_DRIVE: {
        const int driver = a->step == XPA_DRIVE;
        if (s->vehicle < 0) {
            snprintf(log, cap, "XPQA note host unseated during %s after %lu ticks", names[a->step], (unsigned long)in_step);
            a->step = (uint8_t)(driver ? XPA_ROAM : XPA_GOTO_DRIVE); a->step_tick = a->stuck_tick = t; a->presses = 0;
            return;
        }
        a->yaw += 0.035f * (float)(t - a->last_tick); a->last_tick = t;
        cmd->yaw = a->yaw;                     /* riding: look round (input keeps changing); driving: the host steers toward it, a circle */
        if (driver) { cmd->forward = 1.0f; const float d = dist2d(s->pos, a->drive_from); if (d > a->drive_far) a->drive_far = d; }
        if (in_step < (driver ? a->drive_ticks : a->ride_ticks)) return;
        if (driver) {
            char what[96];
            const float moved = a->drive_far;
            snprintf(what, sizeof what, "drive moved %.1f wu (farthest) in %lu ticks (needs %.0f)", (double)moved, (unsigned long)in_step, (double)XPA_DRIVE_MOVED_WU);
            result(a, moved >= XPA_DRIVE_MOVED_WU, log, cap, what);
        } else snprintf(log, cap, "XPQA exit-requested after riding %lu ticks", (unsigned long)in_step);
        a->press_tick = t; a->presses = 1; a->step = (uint8_t)(driver ? XPA_WAIT_OUT_DRIVE : XPA_WAIT_OUT_RIDE); a->step_tick = t;
        cmd->action = 1;
        return;
    }
    case XPA_WAIT_OUT_RIDE: case XPA_WAIT_OUT_DRIVE: {
        const int driver = a->step == XPA_WAIT_OUT_DRIVE;
        cmd->action = (uint8_t)(t - a->press_tick < XPA_PRESS_TICKS);
        if (driver && s->vehicle >= 0 && s->driver) { cmd->forward = 1.0f; cmd->yaw = a->yaw; }   /* out at speed: the exit (and a tilt) under way, the case the flip fix covers */
        if (s->vehicle < 0) {
            char what[64];
            snprintf(what, sizeof what, "host-unseated after %lu ticks", (unsigned long)(t - a->press_tick));
            result(a, 1, log, cap, what);
            unsigned next = driver ? XPA_ROAM : XPA_GOTO_DRIVE;
            if (driver && a->wrong) {
                if (a->wrong < XPA_PRESSES) next = XPA_GOTO_DRIVE;
                else { a->wrong = 0; a->fail++; snprintf(log + strlen(log), cap - strlen(log), "; XPQA FAIL host gave a non-driver seat %u times", (unsigned)XPA_PRESSES); }
            }
            a->step = (uint8_t)next; a->step_tick = a->stuck_tick = t; a->presses = 0;
            dce_memcpy(a->progress, s->pos, 12);
            return;
        }
        if (t - a->press_tick > XPA_ANSWER_TICKS) {
            if (a->presses < XPA_PRESSES) { a->presses++; a->press_tick = t; cmd->action = 1;
                snprintf(log, cap, "XPQA exit-requested again press %u", (unsigned)a->presses); return; }
            result(a, 0, log, cap, "host kept the seat after 3 exit presses");
            a->step = XPA_ROAM; a->step_tick = t; a->presses = 0;
        }
        return;
    }
    case XPA_ROAM: default:
        if (s->vehicle >= 0) {   /* never roam seated */
            a->press_tick = t; a->presses = 1; a->step = XPA_WAIT_OUT_DRIVE; a->step_tick = t;
            snprintf(log, cap, "XPQA note seated while roaming: exit");
            return;
        }
        roam(a, s, cmd);
        if (a->mode == XPA_SCRIPT && in_step > XPA_ROAM_TICKS) { a->round++; step_to(a, XPA_GOTO_RIDE, t, log, cap); }
        return;
    }
}
