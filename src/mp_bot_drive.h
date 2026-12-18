/* src/mp_bot_drive.h (#209 MP bots drive, a bot feature: 2026-11-09, bots are ours): a bot at the wheel presses the pad as a guest does. The level turns
 * this net_action_t into the vehicle's control by the guest's own mapping (mp_net_vehicles.c mp_nv_control: throttle, facing; units.c:5546-5568 unit_control), so the
 * vehicle obeys the player's rules. Its brain gives where to go (move_to: the route's next node) and where it looks (aim_at).
 * HYPOTHESIS (no bots in OpenCE): the facing is the way to the goal (a Warthog and a Scorpion steer to it); a Ghost in a fight faces its aim and slides toward the goal
 * (the scout's throttle is in the facing frame, a player's stick, +left); full throttle from MP_BOT_DRIVE_SLOW_WU out, falling to MP_BOT_DRIVE_MIN nearer.
 * Pure (no KOS), host tested by tests/mp_bot_drive_test.c. */
#ifndef MP_BOT_DRIVE_H
#define MP_BOT_DRIVE_H
#include <string.h>
#include "sh4zam/shz_sh4zam.h"
#include "mp_bot.h"
#include "net_input.h"
#include "dce_mem.h"

#define MP_BOT_DRIVE_SLOW_WU 4.0f
#define MP_BOT_DRIVE_MIN 0.35f

static inline void mp_bot_drive(const float com[3], const float forward[3], const mp_bot_out_t *o, int scout, net_action_t *a) {
    dce_memset(a, 0, sizeof *a);
    a->weapon = a->grenade = a->zoom = NET_INPUT_NONE;
    const shz_vec2_t to = o->move ? shz_vec2_init(o->move_to[0] - com[0], o->move_to[1] - com[1]) : shz_vec2_init(0.0f, 0.0f);
    const float len = shz_vec2_magnitude(to);
    const int look = o->aim && (scout || !o->move);   /* a Ghost fights facing its aim; parked, any driver looks at it */
    shz_vec2_t f = len > 1.0e-3f ? to : shz_vec2_init(forward[0], forward[1]);
    if (look) {
        const shz_vec3_t aim = shz_vec3_init(o->aim_at[0] - com[0], o->aim_at[1] - com[1], o->aim_at[2] - com[2]);
        f = shz_vec2_init(aim.x, aim.y);
        a->pitch = shz_atan2f(aim.z, shz_vec2_magnitude(f));
    }
    a->yaw = shz_atan2f(f.y, f.x);
    if (len <= 1.0e-3f) return;
    const float thr = shz_clampf(len * (1.0f / MP_BOT_DRIVE_SLOW_WU), MP_BOT_DRIVE_MIN, 1.0f);
    if (!look) { a->throttle_i = thr; return; }
    const float fl2 = shz_vec2_magnitude_sqr(f);
    if (fl2 < 1.0e-6f) { a->throttle_i = thr; return; }
    const shz_vec2_t m = shz_vec2_scale(to, thr * shz_invf(len)), u = shz_vec2_scale(f, shz_inv_sqrtf(fl2));
    a->throttle_i = shz_vec2_dot(m, u);                                    /* forward */
    a->throttle_j = shz_vec2_dot(m, shz_vec2_init(-u.y, u.x));             /* +left */
}

/* A bot flies the Banshee. The fighter turns its nose to the brain's goal and holds
 * MP_BOT_FLY_ALT_WU above it, so the ship clears the floor. It climbs or dives at most
 * MP_BOT_FLY_PITCH_MAX and throttles up with the distance. The fighter's own flight law
 * (vehicle.c player_fighter_pass, fly_step) does the rest. A brain that holds (move 0) sends
 * no throttle, so the ship slows where it is. */
#define MP_BOT_FLY_ALT_WU 3.0f          /* the nose aims this far above the goal */
#define MP_BOT_FLY_PITCH_MAX 0.6f       /* the steepest climb or dive, in radians */
#define MP_BOT_FLY_SLOW_WU 6.0f         /* the throttle is full from this distance on */
#define MP_BOT_FLY_MIN 0.35f            /* the least throttle while a goal is set */

static inline void mp_bot_fly(const float com[3], const mp_bot_out_t *o, net_action_t *a) {
    a->flags = 0;
    a->weapon = NET_INPUT_NONE;
    a->grenade = NET_INPUT_NONE;
    a->zoom = NET_INPUT_NONE;
    a->yaw = 0.0f;
    a->pitch = 0.0f;
    a->throttle_i = 0.0f;
    a->throttle_j = 0.0f;
    a->trigger = 0.0f;
    if (!o->move) {
        return;
    }
    const float dx = o->move_to[0] - com[0];
    const float dy = o->move_to[1] - com[1];
    const float dz = o->move_to[2] + MP_BOT_FLY_ALT_WU - com[2];
    const float horiz = shz_vec2_magnitude(shz_vec2_init(dx, dy));
    const float dist = shz_vec2_magnitude(shz_vec2_init(horiz, dz));
    a->yaw = shz_atan2f(dy, dx);
    a->pitch = shz_clampf(shz_atan2f(dz, horiz), -MP_BOT_FLY_PITCH_MAX, MP_BOT_FLY_PITCH_MAX);
    a->throttle_i = shz_clampf(dist * (1.0f / MP_BOT_FLY_SLOW_WU), MP_BOT_FLY_MIN, 1.0f);
}

#endif
