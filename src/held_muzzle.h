/* Where an armed actor's shot starts (Halo: DCE, held weapons piece b).
 * OpenCE items/weapons.c:2395 trigger_create_projectiles: a shot starts at the weapon's `primary trigger` marker (position, forward), the weapon object
 * being attached to the hand marker of its holder (units.c:7639 unit_ready_desired_weapon, objects.c:3969 object_attach_to_marker); actor_aim_projectile
 * (:2480) then only aims the ray. The port draws the weapon at the hand (level.c capture_held: hand world matrix) and composes the weapon model's own
 * `primary trigger` marker (bind[node] * marker, model space) onto it: the muzzle. level.c hands the point to gameplay (gameplay_set_actor_muzzle) every
 * frame the armed body is drawn; gameplay.c actor fire uses it while it is fresh and near the body, else the old point (0.7 of the body's height).
 * Seated actors keep the seat's hand (9c P2) and vehicles their own markers: neither goes through here. */
#ifndef DCE_HELD_MUZZLE_H
#define DCE_HELD_MUZZLE_H

#include <stdint.h>
#include <string.h>
#include "anim.h"

#define HELD_MUZZLE_MAX_AGE 4u         /* gameplay ticks a captured muzzle stays valid (the body was drawn within the last 4 ticks) */
#define HELD_MUZZLE_MAX_FROM_EYE 1.5f  /* wu: a muzzle farther than this from the old fire point is a bad pose (a clip root, a stale hand): not used */

/* the muzzle in the world: the weapon's world matrix (hand) times the trigger marker's matrix in the weapon model */
static inline void held_muzzle_world(const anim_mat_t *weapon_world, const anim_mat_t *trigger_local, float pos[3]) {
    anim_mat_t m;
    anim_mat_mul(weapon_world, trigger_local, &m);
    memcpy(pos, m.elem + 9, 3 * sizeof(float));
}

/* may the captured muzzle replace the actor's old fire point `eye` now: stamped within HELD_MUZZLE_MAX_AGE ticks (0: never captured), for the weapon the actor
 * holds now, and close to the body */
static inline int held_muzzle_usable(uint32_t now, uint32_t stamp, unsigned captured_weapon, unsigned weapon, const float muzzle[3], const float eye[3]) {
    if (!stamp || now < stamp || now - stamp > HELD_MUZZLE_MAX_AGE || captured_weapon != weapon) return 0;
    const float dx = muzzle[0] - eye[0], dy = muzzle[1] - eye[1], dz = muzzle[2] - eye[2];
    return dx * dx + dy * dy + dz * dz <= HELD_MUZZLE_MAX_FROM_EYE * HELD_MUZZLE_MAX_FROM_EYE;
}

#endif
