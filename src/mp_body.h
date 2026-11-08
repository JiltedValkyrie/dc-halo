/* MULTIPLAYER bot body (F15.h, her b3 note 4: "bots hold no weapon and run forward while strafing"). MP ELF only (level.c mp_level_bot_spawn / mp_level_bot_act). Pure, host tested by
 * tests/mp_body_test.c.
 * - The weapon in hand: OpenCE players.c:1363 player_spawn gives every match player's unit its loadout and units.c:7675 unit_ready_desired_weapon readies it at the weapon class's hand
 *   marker (objects.c:4126 object_attach_to_marker); the unit's animation is then that weapon class's (units.c:8192, anims.pak DCWC). The bot's actor row carries its gun's kind
 *   (mp_body_weapon), so level.c draws the held weapon (actor_held_model) and plays the rifle class's idle and move clips.
 * - The move clip: OpenCE units/bipeds.c:3597-3625 biped_update_moving takes the move state from the unit's THROTTLE in its own frame (i forward, j left): move-front when |i| >= |j| and
 *   i >= 0, move-back when i < 0, else move-left (j >= 0) or move-right. A bot faces its aim (the yaw mp_level_bot_act turns) while it walks toward move_to, so the throttle is the
 *   walk against the facing. mp_body_move_dir gives gameplay.h's GP_MOVE_* code that level.c move_dir_slot / move_dir_state read (GP_MOVE_FACE_RIGHT = the move-left clip,
 *   GP_MOVE_FACE_LEFT = the move-right clip, gameplay.h:65 and level.c move_dir_slot). */
#ifndef DCE_MP_BODY_H
#define DCE_MP_BODY_H

#include <stdint.h>
#include "sh4zam/shz_sh4zam.h"
#include "gameplay.h"   /* GP_MOVE_*, GP_NO_WEAPON */

/* bipeds.c:3597-3625: the move state of a walk (dx, dy: world step of this tick) by a body facing yaw (radians). No step: GP_MOVE_FRONT (the walk clip is not played, a->moving is 0). */
static inline uint8_t mp_body_move_dir(float dx, float dy, float yaw) {
    const shz_sincos_t sc = shz_sincosf(yaw);
    const float i = shz_vec2_dot(shz_vec2_init(dx, dy), shz_vec2_init(sc.cos, sc.sin));    /* throttle.i: along the facing */
    const float j = -dx * sc.sin + dy * sc.cos;   /* throttle.j: to the body's left (the facing turned +90 degrees) */
    const float ai = shz_fabsf(i), aj = shz_fabsf(j);
    if (ai >= aj) return i >= 0.0f ? (uint8_t)GP_MOVE_FRONT : (uint8_t)GP_MOVE_BACK;
    return j >= 0.0f ? (uint8_t)GP_MOVE_FACE_RIGHT : (uint8_t)GP_MOVE_FACE_LEFT;
}

/* The actor row's weapon: the gun's kind when this map's weapons.bin has it (tag_present), else unarmed (nothing drawn, the unarmed class, as before). */
static inline uint8_t mp_body_weapon(unsigned gun_kind, unsigned kinds, int tag_present) {
    return gun_kind < kinds && tag_present ? (uint8_t)gun_kind : (uint8_t)GP_NO_WEAPON;
}

#endif
