/* Where an armed actor's shot starts (Halo: DCE, held weapons piece b).
 * OpenCE items/weapons.c:2452 trigger_create_projectiles: a shot starts at the weapon's `primary trigger` marker (position, forward), the weapon object
 * being attached to the hand marker of its holder (units.c:7675 unit_ready_desired_weapon, objects.c:4126 object_attach_to_marker); actor_aim_projectile
 * (:2480) then only aims the ray. The port draws the weapon at the hand (level.c capture_held: hand world matrix) and composes the weapon model's own
 * `primary trigger` marker (bind[node] * marker, model space) onto it: the muzzle. level.c hands the point to gameplay (gameplay_set_actor_muzzle) every
 * frame the armed body is drawn; gameplay.c actor fire uses it while it is fresh and near the body, else the ready-hands point (held_ready_point, below).
 * Seated actors keep the seat's hand (9c P2) and vehicles their own markers: neither goes through here. */
#ifndef DCE_HELD_MUZZLE_H
#define DCE_HELD_MUZZLE_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#include <string.h>
#include "anim.h"
#include "dce_mem.h"

#define HELD_MUZZLE_MAX_AGE 4u         /* gameplay ticks a captured muzzle stays valid (the body was drawn within the last 4 ticks) */
#define HELD_MUZZLE_MAX_FROM_EYE 1.5f  /* wu: a muzzle farther than this from the old fire point is a bad pose (a clip root, a stale hand): not used */

/* the muzzle in the world: the weapon's world matrix (hand) times the trigger marker's matrix in the weapon model */
static inline void held_muzzle_world(const anim_mat_t *weapon_world, const anim_mat_t *trigger_local, float pos[3]) {
    anim_mat_t m;
    anim_mat_mul(weapon_world, trigger_local, &m);
    dce_memcpy(pos, m.elem + 9, 3 * sizeof(float));
}

/* Halo: DCE DEPARTURE / Dreamcast port fallback (2026-10-27: "don't fall back to the hip ... just past the hands in aim/ready posture"). OpenCE always has the
 * `primary trigger` marker (weapons.c:2452); the port can lack it: a weapon model without the marker, a body drawn as a card (bind-pose hand, arms down), a body not
 * drawn this tick. Then the shot leaves a point just past the hands of the aim pose, never the hip or the bare body axis. */
#define HELD_READY_HANDS 0.80f        /* share of the body height now (crouch included): the hands in the aim / ready pose */
#define HELD_READY_REACH 0.30f        /* wu from the body axis along the aim: arms out plus a gun's length */
#define HELD_MUZZLE_PAST_HAND 0.20f   /* wu along the weapon's forward past the posed hand, a weapon model without the marker */

/* the muzzle of a posed hand whose weapon has no trigger marker: the hand plus the weapon's forward (its x axis, column 0) times HELD_MUZZLE_PAST_HAND */
static inline void held_muzzle_past_hand(const anim_mat_t *weapon_world, float pos[3]) {
    for (int k = 0; k < 3; k++) pos[k] = weapon_world->elem[9 + k] + weapon_world->elem[k] * HELD_MUZZLE_PAST_HAND;
}

/* the ready-hands point: feet + HELD_READY_HANDS of the body height, then HELD_READY_REACH along the aim (toward `aim`, a world point); `yaw` when the aim is degenerate */
static inline void held_ready_point(const float feet[3], float body_height, const float aim[3], float yaw, float out[3]) {
    const float base[3] = { feet[0], feet[1], feet[2] + body_height * HELD_READY_HANDS };
    shz_vec3_t d = shz_vec3_init(aim[0] - base[0], aim[1] - base[1], aim[2] - base[2]);
    const float l2 = shz_vec3_magnitude_sqr(d);
    if (l2 > 1.0e-6f) {
        const float s = shz_inv_sqrtf(l2) * HELD_READY_REACH;
        d = shz_vec3_init(d.x * s, d.y * s, d.z * s);
    } else {
        const shz_sincos_t y = shz_sincosf(yaw);
        d = shz_vec3_init(y.cos * HELD_READY_REACH, y.sin * HELD_READY_REACH, 0.0f);
    }
    out[0] = base[0] + d.x; out[1] = base[1] + d.y; out[2] = base[2] + d.z;
}

/* may the captured muzzle replace the actor's old fire point `eye` now: stamped within HELD_MUZZLE_MAX_AGE ticks (0: never captured), for the weapon the actor
 * holds now, and close to the body */
static inline int held_muzzle_usable(uint32_t now, uint32_t stamp, unsigned captured_weapon, unsigned weapon, const float muzzle[3], const float eye[3]) {
    if (!stamp || now < stamp || now - stamp > HELD_MUZZLE_MAX_AGE || captured_weapon != weapon) return 0;
    const float dx = muzzle[0] - eye[0], dy = muzzle[1] - eye[1], dz = muzzle[2] - eye[2];
    return shz_mag_sqr3f(dx, dy, dz) <= HELD_MUZZLE_MAX_FROM_EYE * HELD_MUZZLE_MAX_FROM_EYE;
}

#endif
