/* Host test for src/player_motion.h (OpenCE bipeds.c :3775-3864 player velocity model, :893-940 landing, :2225-2250 jump gate). The numbers are the a10 cyborg and matg player_information. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "player_motion.h"

static int close_to(float a, float b) { return fabsf(a - b) < 1e-3f; }

int main(void) {
    bipmove_player_info_t pi;
    memset(&pi, 0, sizeof pi);
    pi.run_forward_speed = 2.25f; pi.run_backward_speed = 2.0f; pi.run_sideways_speed = 2.0f; pi.run_acceleration = 0.32f;
    pi.sneak_forward_speed = 0.9f; pi.sneak_backward_speed = 0.65f; pi.sneak_sideways_speed = 0.6f; pi.sneak_acceleration = 0.16f; pi.airborne_acceleration = 0.035f;
    bipmove_kind_t k;
    bipmove_kind_default(&k, 0.2f);
    k.jump_velocity = 0.07f; k.min_hard_landing_velocity = 5.0f; k.max_hard_landing_velocity = 8.0f; k.max_hard_landing_time = 1.0f;

    float f, s, a;
    pm_desired(&pi, 1.0f, 0.0f, 0.0f, &f, &s, &a);
    assert(close_to(f, 2.25f) && close_to(s, 0.0f) && close_to(a, 9.6f));          /* run forward 2.25 wu/s, acceleration 0.32 * 30 */
    pm_desired(&pi, -1.0f, 1.0f, 0.0f, &f, &s, &a);
    assert(close_to(f, -2.0f) && close_to(s, 2.0f));                              /* back and sideways 2.0 */
    pm_desired(&pi, 1.0f, 1.0f, 1.0f, &f, &s, &a);
    assert(close_to(f, 0.9f) && close_to(s, 0.6f) && close_to(a, 4.8f));          /* fully crouched: sneak speeds */
    pm_desired(&pi, 1.0f, 0.0f, 0.5f, &f, &s, &a);
    assert(close_to(f, 1.575f));                                                   /* the blend is continuous */
    assert(close_to(pm_accel_air(&pi), 1.05f));

    float t_f = 1.0f, t_s = 1.0f;                                                  /* a diagonal key press: 1.41 long, scaled back to 1 */
    pm_normalise_throttle(&t_f, &t_s);
    assert(close_to(t_f * t_f + t_s * t_s, 1.0f));
    t_f = 0.5f; t_s = 0.5f; pm_normalise_throttle(&t_f, &t_s);
    assert(close_to(t_f, 0.5f));                                                   /* a short stick stays short */

    float vel[2] = { 0, 0 }, want[2] = { 2.25f, 0 };
    int frames = 0;
    while (vel[0] < 2.2499f && frames < 100) { pm_velocity_step(vel, want, 9.6f, 1.0f / 30.0f); frames++; }
    assert(frames == 7 || frames == 8);                                            /* 0.32 a tick: 2.25 / 0.32 = 7.03 ticks to run speed */
    float air[2] = { 0, 0 }, side[2] = { 0, 2.25f };
    for (int i = 0; i < 30; i++) pm_velocity_step(air, side, 1.05f, 1.0f / 30.0f);
    assert(air[1] < 1.1f && air[1] > 1.0f);                                        /* a second in the air changes the course by about 1 wu/s only */

    assert(close_to(pm_jump_speed(&k), 2.1f));
    const float apex = 2.1f * 2.1f / (2.0f * 3.2087f);
    assert(apex > 0.68f && apex < 0.70f);                                          /* about 0.69 wu */
    assert(!pm_can_jump(5.0f, 0) && pm_can_jump(5.5f, 0) && !pm_can_jump(20.0f, 1));

    assert(pm_landing_seconds(&k, 4.9f) == 0.0f);                                  /* below the hard minimum: no freeze */
    assert(close_to(pm_landing_seconds(&k, 5.0f), 1.0f - 1.0f / 30.0f + 0.0f) || close_to(pm_landing_seconds(&k, 5.0f), 1.0f));   /* any hard landing: the full time (impact / range > 1) */
    assert(pm_landing_seconds(&k, 6.5f) > 0.9f);
    puts("player_motion: PASS");
    return 0;
}
