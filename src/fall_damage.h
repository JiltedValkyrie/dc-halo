#include <sh4zam/shz_sh4zam.h>
/* The player's falling damage (OpenCE units/bipeds.c biped_falling_damage :803-870, matg `falling damage` block and its jpt `globals\falling`; the same numbers in every map's matg).
 * A landing faster than the harmful falling velocity's lower bound hurts: damage.scale = (v - min) / (max - min) pinned 0..1, the damage ((1 - scale) x minimum + scale x random)
 * with minimum 10 and the random range 155 .. 155 (cyborg armor and shield modifiers 1.0, so the shield and body of a campaign cyborg, 75 + 75, are gone at scale 1). A landing
 * above the harmful velocity is always the capped `globalsalling` damage (155 at most, a campaign cyborg's 75 + 75 are gone at scale 1); `globals\distance` (lower and upper 105) is only the else branch (impact not harmful but the falling velocity past 0.343 wu a tick, e.g. through a hole), which the port does not reach. The port killed any landing past 0.343 (invented). Velocities are wu per TICK in the tag
 * ((3, 6) wu of falling distance: 0.14626 and 0.20684); the port's landing impact is wu per SECOND (level.c player_walk_bip), so x30. The port had none for the player (only the
 * actors' amove_fell): hardware boot report 2026-10-29, b40 lift shaft: she jumped down 58 wu and lived, stuck in the pit under the lift. */
#ifndef FALL_DAMAGE_H
#define FALL_DAMAGE_H

#define FALL_MIN_SPEED (0.14625687f * 30.0f)        /* wu/s: harmful falling velocity, lower bound */
#define FALL_MAX_SPEED (0.20683894f * 30.0f)        /* upper bound */
#define FALL_KILL_SPEED (0.3430028f * 30.0f)        /* maximum falling velocity: the distance damage */
#define FALL_DAMAGE_MINIMUM 10.0f
#define FALL_DAMAGE_MAXIMUM 155.0f

/* The damage in tag units of landing at `impact` wu/s downwards; 0 when it is not harmful. */
static inline float fall_damage_amount(float impact) {
    if (!(impact > FALL_MIN_SPEED)) return 0.0f;
    float scale = (impact - FALL_MIN_SPEED) / (FALL_MAX_SPEED - FALL_MIN_SPEED);
    scale = shz_saturatef(scale);
    return shz_lerpf(FALL_DAMAGE_MINIMUM, FALL_DAMAGE_MAXIMUM, scale);
}

/* #530 a Halo 2 arena: the Halo 2 globals' falling block (matg +0x140, read from the arena maps; same in each). Velocities in wu/s (one gravity, 3.209 wu/s^2, fits all three).
 * Faster than the maximum falling velocity: the `globals\distance` damage, 125 (Halo 2 bipeds.cpp function_e3700, CONFIRMED). Between the harmful bounds: `globalsalling`, minimum 0 and
 * the range 125 .. 125, scaled as the Halo CE landing above (LIKELY: the Halo 2 landing function is not in the decomp). The collision damage group is 1.0 on the Spartan's shield and body. */
#define FALL_H2_MIN_SPEED 6.20515f      /* 6 wu of fall */
#define FALL_H2_MAX_SPEED 8.01082f      /* 10 wu */
#define FALL_H2_KILL_SPEED 9.47853f     /* 14 wu */
#define FALL_H2_DAMAGE 125.0f
static inline float fall_damage_h2_amount(float impact) {
    if (impact > FALL_H2_KILL_SPEED) return FALL_H2_DAMAGE;
    if (!(impact > FALL_H2_MIN_SPEED)) return 0.0f;
    return shz_saturatef((impact - FALL_H2_MIN_SPEED) / (FALL_H2_MAX_SPEED - FALL_H2_MIN_SPEED)) * FALL_H2_DAMAGE;
}
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
static int fall_h2_arena __attribute__((unused));   /* level.c sets it at each map load (mp_level_vitals) */
#endif
/* The landing damage of the map being played. */
static inline float fall_damage_for_map(float impact) {
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (fall_h2_arena) return fall_damage_h2_amount(impact);
#endif
    return fall_damage_amount(impact);
}

#endif
