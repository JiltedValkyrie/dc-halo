/* tests/mp_bot_drive_test.c (#209): src/mp_bot_drive.h, a bot's pad at the wheel, then the guest's own mapping (src/net/mp_net_vehicles.c mp_nv_control) to the
 * vehicle's control. Run by tests/test_mp_engine.py MpBotDrive. */
#include <stdio.h>
#include "mp_bot_drive.h"
#include "mp_net_vehicles.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
static int near(float a, float b) { return shz_fabsf(a - b) < 1.0e-3f; }

int main(void) {
    const float com[3] = { 0.0f, 0.0f, 0.0f }, fwd[3] = { 1.0f, 0.0f, 0.0f };
    mp_bot_out_t o;
    net_action_t a;
    vehicle_control_t c;

    /* no goal, no aim: no throttle, it faces the hull's forward */
    memset(&o, 0, sizeof o);
    mp_bot_drive(com, fwd, &o, 0, &a);
    CHECK(a.throttle_i == 0.0f && a.throttle_j == 0.0f && near(a.yaw, 0.0f) && a.flags == 0 && a.weapon == NET_INPUT_NONE);

    /* a Warthog: faces the goal, full throttle far off, less near, never under MP_BOT_DRIVE_MIN */
    o.move = 1; o.move_to[0] = 0.0f; o.move_to[1] = 10.0f;
    mp_bot_drive(com, fwd, &o, 0, &a);
    CHECK(near(a.yaw, 1.5707963f) && a.throttle_i == 1.0f && a.throttle_j == 0.0f && a.pitch == 0.0f);
    o.move_to[1] = 2.0f;
    mp_bot_drive(com, fwd, &o, 0, &a);
    CHECK(near(a.throttle_i, 0.5f));
    o.move_to[1] = 0.2f;
    mp_bot_drive(com, fwd, &o, 0, &a);
    CHECK(near(a.throttle_i, MP_BOT_DRIVE_MIN));

    /* a Warthog in a fight still faces the road (its gunner aims); parked, it looks at the aim */
    o.move_to[1] = 10.0f; o.aim = 1; o.aim_at[0] = 10.0f; o.aim_at[1] = 0.0f; o.aim_at[2] = 10.0f;
    mp_bot_drive(com, fwd, &o, 0, &a);
    CHECK(near(a.yaw, 1.5707963f) && a.throttle_i == 1.0f);
    o.move = 0;
    mp_bot_drive(com, fwd, &o, 0, &a);
    CHECK(near(a.yaw, 0.0f) && near(a.pitch, 0.7853982f) && a.throttle_i == 0.0f);

    /* a Ghost in a fight faces its aim (east) and slides to the goal (north): the stick is all left */
    o.move = 1; o.aim_at[2] = 0.0f;
    mp_bot_drive(com, fwd, &o, 1, &a);
    CHECK(near(a.yaw, 0.0f) && near(a.throttle_i, 0.0f) && near(a.throttle_j, 1.0f));
    o.move_to[0] = -10.0f; o.move_to[1] = 0.0f;   /* behind it: the stick back */
    mp_bot_drive(com, fwd, &o, 1, &a);
    CHECK(near(a.throttle_i, -1.0f) && near(a.throttle_j, 0.0f));

    /* the guest's mapping: the facing from yaw / pitch, the throttle as pressed, a scout's diagonal to unit length */
    o.move_to[0] = 10.0f; o.move_to[1] = 10.0f; o.aim_at[0] = 10.0f; o.aim_at[1] = 0.0f;
    mp_bot_drive(com, fwd, &o, 1, &a);
    mp_nv_control(&a, 1, &c);
    CHECK(near(c.facing[0], 1.0f) && near(c.facing[1], 0.0f) && near(c.throttle_i, a.throttle_i) && near(c.throttle_j, a.throttle_j) && c.flags == 0);
    CHECK(c.throttle_i * c.throttle_i + c.throttle_j * c.throttle_j <= 1.0001f);

    /* The Banshee: the nose to the goal, MP_BOT_FLY_ALT_WU above it, the climb capped, the
     * throttle by distance, none while holding. */
    memset(&o, 0, sizeof o);
    o.move = 1;
    o.move_to[0] = 10.0f;
    o.move_to[1] = 0.0f;
    mp_bot_fly(com, &o, &a);
    CHECK(near(a.yaw, 0.0f) && near(a.pitch, shz_atan2f(MP_BOT_FLY_ALT_WU, 10.0f))
          && a.throttle_i == 1.0f);
    o.move_to[0] = 0.5f;
    o.move_to[2] = -MP_BOT_FLY_ALT_WU;
    mp_bot_fly(com, &o, &a);
    CHECK(near(a.pitch, 0.0f) && near(a.throttle_i, MP_BOT_FLY_MIN));
    o.move_to[0] = 1.0f;
    o.move_to[2] = 50.0f;
    mp_bot_fly(com, &o, &a);
    CHECK(near(a.pitch, MP_BOT_FLY_PITCH_MAX));
    o.move = 0;
    mp_bot_fly(com, &o, &a);
    CHECK(a.throttle_i == 0.0f && a.flags == 0);

    printf("mp_bot_drive: %d failures\n", failures);
    return failures != 0;
}
