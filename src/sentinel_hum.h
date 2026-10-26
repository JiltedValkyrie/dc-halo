/* The sentinel's two hum loops (Halo: DCE port of the lsnd attachments of OpenCE's bipd characters\sentinel\sentinel). Portable, host tested by tests/sentinel_hum_test.c; level.c
 * vehicle_sound_frame hands the numbers to vehsound.c (DCVF actor rows, tools/assets/vehicle_audio.py actor_census).
 *
 * What OpenCE does (read from the tags of c10, c20, c40 and d40: the same four functions and two attachments on every sentinel bipd):
 *   lsnd sound\sfx\vehicles\sent_laser  -> function 1 `b out`: scale function by `b in`, linear, turned off with function 3. b in = unit function `aiming change`.
 *   lsnd sound\sfx\vehicles\sent_engine -> function 2 `c out`: scale function by `c in`, linear, `does not deactivate below lower bound`, turned off with function 3. c in = biped function `flying velocity`.
 *   function 3: scale by `d in` = object function `alive`. A dead sentinel turns both off (the lsnd's 1 s fade out); function 1 is inactive while the sentinel does not turn (output 0).
 *   snd sent_laser_loop: base gain 0.2, pitch 1.0 -> 1.5 by the scale, maximum distance 8 wu, minimum 1.4; sent_engine: gain 0.2, pitch 1.0 -> 1.3, 8 wu; both `vehicle engine` class, max bend 1.006.
 * The inputs (OpenCE source):
 *   objects/objects.c :2362 object_export_function_values: alive = 0 when the object's dead bit is set, else 1.
 *   units/units.c :5883 unit_update (:5468): aiming_change = (angle between the aiming vector and last tick's) / (aiming_velocity_maximum / 30) pinned 0..1, stored as a byte;
 *     :1154 unit_export_function_values: value = aiming_change / 255.
 *   units/bipeds.c :982 biped_export_function_values: flying speed = |translational velocity| / (biped flying_velocity / 30) pinned 0..1 (velocity in wu per tick).
 *   (the three write the same incoming slot in the order object, unit, biped; the sentinel's modes are on different slots).
 * Departures: the port has a yaw, not an aiming vector (a sentinel aims by turning), so the aiming change is the yaw change of the tick against the same limit: HYPOTHESIS, a sentinel that
 * only pitches its aim is silent here; the flying speed is the actor's velocity as the level keeps it (FIREFIGHT's flight, the campaign's hover = 0). Which hums are heard is the vehicle sound
 * path's: VEHSND_VOICES loop voices shared with the vehicles, the nearest and loudest win; only the SH_MAX_SOURCES nearest sentinels are handed over. */
#ifndef DCE_SENTINEL_HUM_H
#define DCE_SENTINEL_HUM_H

#include <stdint.h>
#include "sh4zam/shz_sh4zam.h"

#define SH_FLYING_VELOCITY 2.25f              /* wu / s: biped definition flying_velocity (the tag editor's `max velocity` of a flying biped), c10 c20 c40 d40 */
#define SH_AIMING_VELOCITY_MAX 6.2831855f     /* rad / s: unit definition aiming_velocity_maximum */
#define SH_TICKS_PER_SECOND 30.0f
#define SH_MAX_SOURCES 4                      /* the nearest sentinels handed to vehsound_update (each is two attachments; 2 voices play at most) */

/* flying speed 0..1 from the actor's velocity in wu per tick (bipeds.c :982). shz_sqrtf, not shz_vec3_magnitude: that is NaN at 0. */
static inline float sh_fly_speed(const float vel_per_tick[3]) {
    const shz_vec3_t v = shz_vec3_init(vel_per_tick[0], vel_per_tick[1], vel_per_tick[2]);
    const float s = shz_sqrtf(shz_vec3_dot(v, v)) * (SH_TICKS_PER_SECOND / SH_FLYING_VELOCITY);
    return s < 0.0f ? 0.0f : s > 1.0f ? 1.0f : s;
}

/* aiming change 0..1 from a turn of `radians` in one tick (units.c :5883). */
static inline float sh_aim_change(float radians_per_tick) {
    const float a = (radians_per_tick < 0.0f ? -radians_per_tick : radians_per_tick) * (SH_TICKS_PER_SECOND / SH_AIMING_VELOCITY_MAX);
    return a > 1.0f ? 1.0f : a;
}

/* One sentinel's yaw history: the aiming change over the ticks since the last call (a frame is not a tick: 60 Hz frames see 0 or 1 ticks). */
typedef struct { uint32_t id, tick; float yaw, aim; uint8_t live; } sh_track_t;

/* Returns the aiming change 0..1 of the actor `id` now at `yaw` on game tick `tick`. A new actor in the slot, a tick that went backwards (a new run) or the first sight restart it at 0;
 * a call on the same tick gives the last value again. */
static inline float sh_track(sh_track_t *t, uint32_t id, float yaw, uint32_t tick) {
    if (!t->live || t->id != id || tick < t->tick) {
        t->live = 1; t->id = id; t->tick = tick; t->yaw = yaw; t->aim = 0.0f;
        return 0.0f;
    }
    if (tick == t->tick) return t->aim;
    float d = shz_fmodf(yaw - t->yaw, 6.2831853f);   /* SH4ZAM: bounded for any yaw (a loop would not be) */
    if (d > 3.14159265f) d -= 6.2831853f;
    else if (d < -3.14159265f) d += 6.2831853f;
    t->aim = sh_aim_change(d * (1.0f / (float)(tick - t->tick)));
    t->tick = tick;
    t->yaw = yaw;
    return t->aim;
}

/* The `max` nearest of n candidates by squared distance d2[i] (ties: the lower index), written to out[] (indices); returns how many. Candidates at or beyond `limit2` are skipped. */
static inline int sh_nearest(const float *d2, int n, float limit2, int *out, int max) {
    int count = 0;
    for (int i = 0; i < n; i++) {
        if (!(d2[i] < limit2)) continue;
        int at = count < max ? count : max;
        while (at > 0 && d2[out[at - 1]] > d2[i]) at--;
        if (at >= max) continue;
        const int last = count < max ? count : max - 1;
        for (int k = last; k > at; k--) out[k] = out[k - 1];
        out[at] = i;
        if (count < max) count++;
    }
    return count;
}

#endif
