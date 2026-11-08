#include <sh4zam/shz_sh4zam.h>
/* The player's falling damage (OpenCE units/bipeds.c biped_falling_damage :803-870, matg `falling damage` block and its jpt `globals\falling`; the same numbers in every map's matg).
 * A landing faster than the harmful falling velocity's lower bound hurts: damage.scale = (v - min) / (max - min) pinned 0..1, the damage ((1 - scale) x minimum + scale x random)
 * with minimum 10 and the random range 155 .. 155 (cyborg armor and shield modifiers 1.0, so the shield and body of a campaign cyborg, 75 + 75, are gone at scale 1). A landing
 * above the harmful velocity is always the capped `globalsalling` damage (155 at most, a campaign cyborg's 75 + 75 are gone at scale 1); `globals\distance` (lower and upper 105) is only the else branch (impact not harmful but the falling velocity past 0.343 wu a tick, e.g. through a hole), which the port does not reach. The port killed any landing past 0.343 (invented). Velocities are wu per TICK in the tag
 * ((3, 6) wu of falling distance: 0.14626 and 0.20684); the port's landing impact is wu per SECOND (level.c player_walk_bip), so x30. The port had none for the player (only the
 * actors' amove_fell): her boot report 2026-10-29, b40 lift shaft: she jumped down 58 wu and lived, stuck in the pit under the lift. */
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
    return (1.0f - scale) * FALL_DAMAGE_MINIMUM + scale * FALL_DAMAGE_MAXIMUM;
}

#endif
