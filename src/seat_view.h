/* What the seated player sees and may do (in-gameplay cutscene audit, c10 opening ride). Portable, host tested by tests/seat_view_test.c (tests/test_seat_view.py).
 * OpenCE:
 * - camera/director.c :328-375 director_desired_perspective: the follow (third person) camera only when the seat has the third person camera flag (unit_definitions.h bit 4);
 *   third person on enter (bit 6) follows while the unit is entering (perspective 1) or exiting (3) and not once it sits (2); every other seat is the FIRST PERSON camera
 *   (first_person_camera_update at units.c :7377 unit_get_camera_position: the seat's camera marker). The Pelican's passenger seats are 0x420: first person.
 * - game/player_control.c :1972-2018 player_control_modify_desired_angles: a seat with a yaw range (yaw_minimum, yaw_maximum not both 0) keeps the player's world yaw inside
 *   [marker yaw + minimum, marker yaw + maximum]; the marker is the seat's marker, so the arc turns with the vehicle. Outside the arc the yaw goes to the nearer end.
 * - units/bipeds.c :4251 biped_update: the action bit calls unit_try_and_exit_seat; game/players.c :893-901 player_input_enable(FALSE) (cinematic_start) clears the player's
 *   controls, so nothing exits during a cinematic; units.c :4855-4871 refuses while unit_animation_busy.
 * - interface/hud.c :426 shows "exit_vehicle" for _player_action_result_exit_vehicle, which game/players.c never sets (only enter / evict / flip / swap / touch): the port's prompt is its
 *   own, and it is shown exactly when the press would exit (seat_exit_ok), never when the press does nothing. */
#ifndef DCE_SEAT_VIEW_H
#define DCE_SEAT_VIEW_H

#include <math.h>
#include <sh4zam/shz_sh4zam.h>

#define SEAT_FLAG_THIRD_PERSON_CAMERA (1u << 4)
#define SEAT_FLAG_THIRD_PERSON_ON_ENTER (1u << 6)

/* The follow camera of a seat: `settled` = the unit sits (not entering, not exiting). */
static inline int seat_view_follows(unsigned seat_flags, int settled) {
    if (seat_flags & SEAT_FLAG_THIRD_PERSON_CAMERA) return 1;
    return (seat_flags & SEAT_FLAG_THIRD_PERSON_ON_ENTER) && !settled;
}

/* signed_angular_difference: b - a wrapped to [-pi, pi] */
static inline float seat_view_angle_diff(float a, float b) {
    float d = shz_fmodf(b - a, 6.2831853f);   /* approximate (fsrra divide): continuous at the wrap, the two steps below fix either side */
    if (d > 3.1415927f) d -= 6.2831853f;
    else if (d < -3.1415927f) d += 6.2831853f;
    return d;
}

/* The yaw kept inside the seat's arc around the marker's yaw (player_control_modify_desired_angles :1981-2018). A range of 0 / 0 leaves the yaw alone. */
static inline float seat_view_clamp_yaw(float yaw, float marker_yaw, float yaw_min, float yaw_max) {
    if (yaw_min == 0.0f && yaw_max == 0.0f) return yaw;
    const float lo = marker_yaw + yaw_min, hi = marker_yaw + yaw_max;
    float arc = seat_view_angle_diff(lo, hi);
    const float to_max = seat_view_angle_diff(yaw, hi), to_min = seat_view_angle_diff(lo, yaw);
    if (arc < 0.0f) arc += 6.2831853f;
    if ((to_max >= 0.0f && to_max < arc) || (to_min >= 0.0f && to_min < arc)) return yaw;
    return shz_fabsf(to_min) < shz_fabsf(to_max) ? lo : hi;
}

/* The press of the action button exits the seat: seated (no enter / exit clip running, unit_animation_busy), the player alive, his input on (no cinematic, player_enable_input),
 * no scripted camera holding the picture. The exit_vehicle prompt uses the same answer. */
static inline int seat_exit_ok(int seated, int dead, int input_off, int cinematic, int scripted_camera) {
    return seated && !dead && !input_off && !cinematic && !scripted_camera;
}

#endif
