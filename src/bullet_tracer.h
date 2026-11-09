/* Which hitscan rounds leave a bullet tracer in the campaign (FEATURE_GAPS #172, F-BULLET-TRACERS). Portable, host tested by tests/bullet_tracer_test.c (tests/test_tracers.py).
 * OpenCE (items/weapons.c weapon_trigger_fire :2574-2586, read in the source checkout):
 *     if (trigger->rate_of_fire==0.0f || trigger->sequential_non_tracer_rounds++>=trigger_definition->rounds_between_tracers) { tracer = TRUE; sequential_non_tracer_rounds = 0; }
 * and a round that is not a tracer has its projectile killed of its contrail (projectiles.c :368-375 projectile_kill_tracer, :686-691). The tag's `projectiles between
 * contrails` is rounds_between_tracers (the assault rifle: 3, read from a30 weap `assault rifle`, trigger 0): three rounds with no streak, then one with, so every 4th round.
 * N = 0 is a tracer every round (0 >= 0 is true), as in OpenCE. A zero rate (the trigger does not ramp) is a tracer too; the counter is not touched then.
 * The count lives per trigger (OpenCE: the trigger's own state), kept in level.c. Visual only: nothing here touches damage, aim, ammunition or the projectile. */
#ifndef DCE_BULLET_TRACER_H
#define DCE_BULLET_TRACER_H

#define BT_LIFE_S 0.35f         /* a tracer's life in seconds (Gouache v2, 2026-11-08: 0.5 s stacked two lines at 10 rounds/s, every 4th = 2.5 lines/s; the cont tag gives no streak life) */
#define BT_BRIGHTNESS 0.65f     /* the colour scale at birth: faint, additive (#193 her b9 boot "a little more visible", Gouache B: was 0.45; v2 0.35 drowned on bright outdoor ground); fades linearly to 0 over BT_LIFE_S */
#define BT_SIZE_WU 0.016f       /* the streak's width in wu (#193 Gouache B: was 0.012; the Xbox tag's 0.05 wu read as a laser at our brightness) */
#define BT_MIN_PX 0.8f          /* the least half width in output pixels (#193 Gouache B: the frame's 0.6; past ~9 wu the line IS this floor) */
#define BT_RGB 0xfffff2dcu      /* 0xAARRGGBB: warm white (Gouache v2: not pure white, not the old yellow 0xffffe0a0) */

/* seq: the trigger's round counter (persistent, starts at 0). between: the tag's rounds_between_tracers (0..255). rate: the trigger's rate of fire (its tag rate, > 0 when it fires). */
static inline int bullet_tracer_round(unsigned *seq, unsigned between, float rate) {
    if (rate == 0.0f) return 1;
    if ((*seq)++ >= between) { *seq = 0; return 1; }
    return 0;
}

/* how far the muzzle end has withdrawn toward the hit at age s, 0..1 (Gouache v2: the line fades from the muzzle end first): the tail end moves to the hit over the life. */
static inline float bullet_tracer_retreat(float age, float life) {
    if (life <= 0.0f || age >= life) return 1.0f;
    return age / life;
}

/* the colour scale of a tracer at age s (seconds): BT_BRIGHTNESS at birth, 0 at its life, 0 past it. */
static inline float bullet_tracer_scale(float age, float life) {
    if (life <= 0.0f || age >= life) return 0.0f;
    return BT_BRIGHTNESS * (1.0f - age / life);
}

#endif
