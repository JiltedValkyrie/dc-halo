/* The player's shot goes where the reticle is: OpenCE's player_aim_projectile camera trace, portable (no KOS), host tested by tests/aim_line_test.c.
 *
 * OpenCE (D:/Workspace-Claude/game-decomps/xbox/OpenCE/source), CONFIRMED by reading the source 2026-10-25:
 *   items/weapons.c trigger_create_projectiles :2405-2481: the shot starts at the weapon's `primary trigger` marker with its forward; a unit with
 *     `fires from camera` (the cyborg: unit flags 0x448008, bit 3) moves that origin onto the camera line (units.c unit_adjust_projectile_ray :4974-5002:
 *     origin = camera + direction x ((origin - camera) . direction), camera = unit_get_camera_position :7377: the eye on foot, the seat's camera marker
 *     seated); the direction is the unit's aiming vector, except for a vehicle weapon that has a gunner: the marker's forward, the posed barrel
 *     (use_aiming_vector FALSE, :2440-2443). A player's shot then goes through game/aim_assist.c player_aim_projectile :542-638.
 *   game/aim_assist.c player_aim_projectile :542-638:
 *     - the camera is director_camera_deterministic (camera/director.c :1071): first_person_camera_deterministic on foot (the eye and the aiming vector),
 *       following_camera_deterministic seated in a third person seat (camera/following_camera.c :152-189: the seat's camera marker plus the camera track
 *       offset at the aim's pitch, looking along the aiming vector). That is the ray through the middle of the picture: observer.c observer_postcheck
 *       :1183-1200 puts the drawn camera on that same ray (focus - forward x distance); the reticle is centre anchored with offset (0, 0) (hud_weapon.c
 *       crosshairs_draw :1018, hud_draw.c hud_calculate_bitmap_bounds: the sprite centred on the point; every weapon's aim crosshair in the b40 tags is at 0, 0);
 *     - :600-606 the trace starts on that ray at the distance from the camera to the AIMING unit (units.c unit_get_aiming_unit_index :4026: the vehicle
 *       for a gunner seat, else the player's biped) and runs 128 world units (:607) with the projectile collision flags, ignoring the player's unit; nothing
 *       struck: the point is the far end (physics/collisions.c collision_test_vector :692-697, t = 1);
 *     - :611-615 the wanted direction is from the shot's ORIGIN (the muzzle) to that point (a zero vector keeps the weapon's direction);
 *     - :618-625 it is bent toward the autoaim target by the target's autoaim level (fast_normals_interpolate, math/real_math.c :2271) and pinned inside the
 *       cone of the deviation angle around the weapon's own direction (pin_normal_to_cone3d :2317); deviation = max(deviation, autoaim angle) / zoom
 *       magnification (unit_get_aim_assist_parameters :170-203). A weapon with no aim assist parameters at this zoom (the sniper unzoomed: `aim assists only
 *       when zoomed`) is not bent at all (:563).
 * The b40 tags (the weap aim assist block, aim.c aim_weapon_from_tag 0x3e4-0x3f4): assault rifle autoaim 6 deg, deviation 0 -> cone 6 deg; Warthog gun autoaim 6, deviation 10
 * -> 10 deg; Scorpion cannon 20; Ghost and Banshee guns 45; c gun turret 10; rocket launcher 0 (its shot never bends).
 * Dreamcast adaptation (the port's vehicle hulls are solid spheres, OpenCE's are collision model surfaces): the trace also skips the player's own vehicle and the units
 * seated in it, as the shot itself does (items/projectiles.c :541: a projectile ignores the ultimate parent of its owner; physics/collisions.c object_test_vector :1686-1768
 * skips that parent's children with it), so the point is never on a hull or a rider the shot cannot strike.
 * The trace's start is measured to the unit's object.position (level.c player_unit_origin: the biped's sole, the seat marker, a gunner's vehicle centre of mass). */
#ifndef DCE_AIM_LINE_H
#define DCE_AIM_LINE_H

#include <sh4zam/shz_sh4zam.h>

#define AIM_LINE_LENGTH 128.0f   /* aim_assist.c:607 */

/* aim_assist.c:600-606: where the camera ray's trace starts: the camera moved along its (unit) direction by the camera-to-unit distance. end: the far end. */
static inline void aim_line_segment(const float cam[3], const float dir[3], const float unit[3], float start[3], float end[3]) {
    const shz_vec3_t c = shz_vec3_init(cam[0], cam[1], cam[2]), d = shz_vec3_init(dir[0], dir[1], dir[2]);
    const float along = shz_sqrtf(shz_vec3_distance_sqr(shz_vec3_init(unit[0], unit[1], unit[2]), c));   /* shz_sqrtf: 0 stays 0 */
    const shz_vec3_t s = shz_vec3_add(c, shz_vec3_scale(d, along)), e = shz_vec3_add(s, shz_vec3_scale(d, AIM_LINE_LENGTH));
    start[0] = s.x; start[1] = s.y; start[2] = s.z;
    end[0] = e.x; end[1] = e.y; end[2] = e.z;
}

/* units.c unit_adjust_projectile_ray :4992-5002 (adjust_origin, `fires from camera`): the origin moved onto the line through `camera` along the unit dir. */
static inline void aim_line_origin_on_camera(const float camera[3], const float dir[3], const float origin[3], float out[3]) {
    const shz_vec3_t c = shz_vec3_init(camera[0], camera[1], camera[2]), d = shz_vec3_init(dir[0], dir[1], dir[2]);
    const float t = shz_vec3_dot(shz_vec3_sub(shz_vec3_init(origin[0], origin[1], origin[2]), c), d);
    const shz_vec3_t o = shz_vec3_add(c, shz_vec3_scale(d, t));
    out[0] = o.x; out[1] = o.y; out[2] = o.z;
}

/* aim_assist.c:611-625: the shot from `origin` toward `point` (the camera trace's point), bent toward `target` (NULL: none) by `level`, pinned inside the
 * `deviation` (radians) cone around the weapon's unit direction `dir`. out: unit. */
static inline void aim_line_converge(const float origin[3], const float dir[3], const float point[3], const float *target, float level, float deviation, float out[3]) {
    const shz_vec3_t o = shz_vec3_init(origin[0], origin[1], origin[2]), direction = shz_vec3_init(dir[0], dir[1], dir[2]);
    shz_vec3_t collision = direction, toward = direction;
    {
        const shz_vec3_t v = shz_vec3_sub(shz_vec3_init(point[0], point[1], point[2]), o);
        const float m2 = shz_vec3_magnitude_sqr(v);
        if (m2 > 0.0f) collision = shz_vec3_scale(v, shz_inv_sqrtf(m2));   /* :612-615 a zero vector keeps the direction */
    }
    if (target) {
        const shz_vec3_t v = shz_vec3_sub(shz_vec3_init(target[0], target[1], target[2]), o);
        const float m2 = shz_vec3_magnitude_sqr(v);
        if (m2 > 0.0f) toward = shz_vec3_scale(v, shz_inv_sqrtf(m2));   /* :580-584 */
        else level = 0.0f;
    } else level = 0.0f;
    shz_vec3_t desired = shz_vec3_add(shz_vec3_scale(toward, level), shz_vec3_scale(collision, 1.0f - level));   /* fast_normals_interpolate :2271 */
    const float dm2 = shz_vec3_magnitude_sqr(desired);
    desired = dm2 > 0.0f ? shz_vec3_scale(desired, shz_inv_sqrtf(dm2)) : direction;
    const shz_sincos_t dev = shz_sincosf(deviation);   /* pin_normal_to_cone3d :2317-2351 */
    shz_vec3_t r = desired;
    if (shz_vec3_dot(desired, direction) < dev.cos) {
        shz_vec3_t axis = shz_vec3_cross(direction, desired);
        float a2 = shz_vec3_magnitude_sqr(axis);
        if (!(a2 > 0.0f)) {   /* straight behind: any perpendicular (perpendicular3d) */
            axis = shz_vec3_cross(direction, shz_fabsf(dir[0]) < 0.9f ? shz_vec3_init(1.0f, 0.0f, 0.0f) : shz_vec3_init(0.0f, 1.0f, 0.0f));
            a2 = shz_vec3_magnitude_sqr(axis);
        }
        axis = shz_vec3_scale(axis, shz_inv_sqrtf(a2));
        r = shz_vec3_add(shz_vec3_scale(direction, dev.cos), shz_vec3_scale(shz_vec3_cross(axis, direction), dev.sin));   /* rotate_vector_about_axis: axis is normal to dir */
    }
    out[0] = r.x; out[1] = r.y; out[2] = r.z;
}

#endif
