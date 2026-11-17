/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* QA autopilot for the LOCAL player of a native crossplay match (XP_QA_AUTOPILOT, test images only: needs NET_MODEM_DIAG=1; never in a
 * player disc). Pure and portable: the level gives it the player and the vehicles' seats each frame and applies the command it returns
 * (sticks, facing, the action button) where the pad's would go; every seat change comes from the host (the client never seats itself).
 * Script (XPA_SCRIPT): walk to the nearest free passenger or gunner seat, press action, wait for the host's seat, ride, exit; walk to a free
 * driver seat, press action, wait, drive a circle, exit; wander a while, then again. XPA_WANDER: alive and moving, nothing else (a second
 * player that keeps the server's AFK kick away). Steering is straight at the goal with an unstick sidestep: the MP bots' own rule when a map
 * has no nav graph (mp_bot.h mp_bot_go), and a native match loads none (level.c: the nav graph only with bots).
 * Every step and every seat change is one serial row "XPQA ...", a result "XPQA PASS ..." or "XPQA FAIL ...". */
#ifndef DCE_XP_AUTOPILOT_H
#define DCE_XP_AUTOPILOT_H
#include <stddef.h>
#include <stdint.h>

enum { XPA_SCRIPT = 1, XPA_WANDER = 2 };
enum xpa_step {
    XPA_SPAWN_WAIT = 0, XPA_GOTO_RIDE, XPA_WAIT_RIDE, XPA_RIDE, XPA_WAIT_OUT_RIDE,
    XPA_GOTO_DRIVE, XPA_WAIT_DRIVE, XPA_DRIVE, XPA_WAIT_OUT_DRIVE, XPA_ROAM, XPA_STEPS
};
#define XPA_TICKS 30u
#define XPA_REACH_WU 0.6f          /* press action this close (2-D) to the seat marker: the enter test is the seat's, the host's (vehicle_examine_player_for) */
#define XPA_PRESS_TICKS 4u         /* a tap, not a hold (a hold past minimum_swap_ticks is a weapon swap) */
#define XPA_ANSWER_TICKS (5u * XPA_TICKS)   /* the host's seat (or exit) inside this after a press, else press again */
#define XPA_PRESSES 3u             /* presses for one seat before FAIL and the next step */
#define XPA_GOTO_TICKS (40u * XPA_TICKS)    /* walking to a seat longer than this: FAIL, next step */
#define XPA_STUCK_TICKS 45u        /* 1.5 s with under XPA_STUCK_WU of progress: sidestep */
#define XPA_STUCK_WU 0.4f
#define XPA_DRIVE_MOVED_WU 10.0f   /* a drive that took the seat this far from its start PASSes */
#define XPA_ROAM_TICKS (20u * XPA_TICKS)    /* script: wander this long between rounds */
#define XPA_WANDER_RADIUS 20.0f
#define XPA_MAX_SEATS 32u

typedef struct {
    float pos[3], yaw;
    uint8_t alive;
    int8_t vehicle, seat;          /* the host's seat as this client applied it, -1 on foot */
    uint8_t driver;                /* the seat is the driver's */
    uint32_t tick;                 /* the game tick */
} xpa_self_t;
typedef struct {
    float pos[3];                  /* the seat marker in the world */
    int8_t vehicle, seat;
    uint8_t driver, free;
} xpa_seat_t;
typedef struct {
    float forward, strafe;         /* -1..1 */
    float yaw;                     /* radians, absolute */
    uint8_t action;                /* the action button down this frame */
} xpa_cmd_t;
typedef struct {
    uint8_t mode, step, presses, round;
    int8_t want_vehicle, want_seat;
    uint32_t step_tick, press_tick, last_tick, stuck_tick, rng;
    float goal[3], home[3], progress[3], drive_from[3], yaw, drive_far;   /* drive_far: the farthest the seat got from where the drive began (a circle comes back) */
    uint8_t home_set, sidestep, wrong;   /* wrong: the host seated a driver press in another seat (out, then the driver seat again, 3 times) */
    uint16_t pass, fail;
    uint32_t ride_ticks, drive_ticks;
} xpa_t;

void xpa_init(xpa_t *a, int mode, uint32_t seed, unsigned ride_seconds, unsigned drive_seconds);
/* One frame. Fills *cmd; writes at most one log row into log (empty string when none). */
void xpa_tick(xpa_t *a, const xpa_self_t *self, const xpa_seat_t *seats, unsigned n, xpa_cmd_t *cmd, char *log, size_t cap);
const char *xpa_step_name(unsigned step);
#endif
