/* F125 host check: the cyborg's jump height and air time from the port's own constants against OpenCE. OpenCE units/bipeds.c biped_jump sets the biped's translational velocity to the tag's
 * jump_velocity (0.07 wu a tick, the a10 cyborg player_information, tests/player_motion_test.c); physics/physics.c global_gravity 0.0035651792 wu a tick^2 (src/bipmove.h BIPMOVE_GRAVITY)
 * takes it down. The port's pm_jump_speed (wu/s) and bipmove's per-tick gravity must give apex about 0.69 wu and about 39 ticks in the air (the F125 JUMP row's expected values). The
 * Euler order (move then gravity: 0.723 wu, 41 ticks; gravity then move: 0.653 wu, 39 ticks) brackets the continuous 0.687 wu, so the check is the bracket: both orders within 0.04 wu
 * and 2 ticks of OpenCE's 0.69 / 39. Which order the engine's tick has is not settled here (the boot JUMP row decides). Host only. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "player_motion.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "jump_height_test failed at line %d: %s\n", __LINE__, #c); return 2; } } while (0)

static void fly(float v_tick, float g, int gravity_first, float *apex, int *ticks) {
    float z = 0.0f, v = v_tick;
    *apex = 0.0f; *ticks = 0;
    for (int t = 1; t < 400; t++) {
        if (gravity_first) v -= g;
        z += v;
        if (!gravity_first) v -= g;
        if (z > *apex) *apex = z;
        if (z <= 0.0f) { *ticks = t; return; }
    }
}

int main(void) {
    bipmove_kind_t k;
    bipmove_kind_default(&k, 0.2f);
    k.jump_velocity = 0.07f;   /* the a10 cyborg and matg */
    const float v_tick = pm_jump_speed(&k) / PM_TICKS;
    CHECK(fabsf(v_tick - 0.07f) < 1e-6f);
    CHECK(fabsf(bipmove_gravity_scale() - 1.0f) < 1e-6f);   /* campaign / MP: OpenCE's one gravity */
    const float g = BIPMOVE_G;
    CHECK(fabsf(g - 0.0035651792f) < 1e-9f);
    const float analytic = v_tick * v_tick / (2.0f * g);   /* 0.687 wu */
    CHECK(fabsf(analytic - 0.69f) < 0.01f);
    CHECK(fabsf(2.0f * v_tick / g - 39.3f) < 0.2f);        /* up and down in ticks */
    for (int order = 0; order < 2; order++) {
        float apex; int ticks;
        fly(v_tick, g, order, &apex, &ticks);
        printf("order %s: apex %.3f wu, %d ticks\n", order ? "gravity first" : "position first", (double)apex, ticks);
        CHECK(fabsf(apex - 0.69f) < 0.04f);
        CHECK(ticks >= 38 && ticks <= 41);
    }
    /* a jump needs 5+ grounded ticks: holding the button does not bunny-hop faster than every 6 ticks (bipeds.c biped_update_jumping) */
    CHECK(!pm_can_jump(5.0f, 0) && pm_can_jump(5.5f, 0));
    printf("jump_height_test: ok\n");
    return 0;
}
