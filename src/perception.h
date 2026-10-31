/* Enemy perception from the actor tags, stage 1 (docs/archive/feature/PERCEPTION.md, FEATURE_GAPS F21): vision distance by the angle off the look direction, the knowledge factor and the pitch gate.
 * Pure rules for the weapons.bin v14 perception rows (weapon.h wpn_percep_t); no KOS, no PVR. gameplay.c sense() uses them only behind its runtime flag (default OFF).
 *
 * OpenCE ai/actor_perception.c:
 *  - actor_get_vision_distances :1348 (the function below). The decompiled view struct names its fields by offset and misnames them; by the tag layout (actr: central vision angle +0x1c,
 *    max vision angle +0x20, peripheral vision angle +0x28, peripheral distance +0x2c) the function reads: past the PERIPHERAL angle nothing is seen; between the MAX angle and the peripheral
 *    angle only the peripheral distance; inside the max angle the distance runs from the maximum (inside the CENTRAL angle) to the peripheral distance (at the max angle).
 *  - actor_get_perception_knowledge :1298 -> {noncombat, guard, searching, definite}: the maximum distance is scaled by {0.4, 0.6, 0.8, 1.0} (actor_visibility_at_point :2398).
 *  - the variant's `modified vision range` (actv), when above 0, replaces the maximum vision distance (:2411-2415).
 *  - a target above +30 degrees or below -45 degrees of the look direction is not seen (:2530-2570).
 * Not here (stage 2): the lighting and fog factors, camouflage, the swarm / use-maximum-distance exceptions, hearing, the acquisition delay. Angles in radians, distances in wu. */
#ifndef PERCEPTION_H
#define PERCEPTION_H

#include <stdint.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "weapon.h"

enum { PERCEPTION_NONCOMBAT = 0, PERCEPTION_GUARD = 1, PERCEPTION_SEARCHING = 2, PERCEPTION_DEFINITE = 3 };   /* actor_perception.c knowledge types */

#define PERCEPTION_PITCH_UP 0.57735027f      /* tan 30 degrees: above it the target is not seen */
#define PERCEPTION_PITCH_DOWN 1.0f           /* tan 45 degrees: below minus it the target is not seen */
#define PERCEPTION_FULL_ANGLE 0.8f           /* the full sight angle is this fraction of the central angle */
#define PERCEPTION_FULL_DISTANCE 0.7f        /* the minimum full distance is this fraction of the maximum, the minimum partial one of the peripheral distance */
#define PERCEPTION_MIN_PARTIAL_CAP 3.5f      /* wu: the minimum partial distance never exceeds this */

static inline float perception_knowledge_factor(int knowledge) {
    static const float factor[4] = { 0.4f, 0.6f, 0.8f, 1.0f };
    return factor[knowledge < 0 ? 0 : knowledge > 3 ? 3 : knowledge];
}

/* The distance an actor with this row looks out to at a knowledge level, before the cone: the variant's modified range or the actr's maximum, times the knowledge factor. */
static inline float perception_max_distance(const wpn_percep_t *p, int knowledge) {
    return (p->modified_vision > 0.0f ? p->modified_vision : p->max_vision) * perception_knowledge_factor(knowledge);
}

/* (angle - lo) / (hi - lo), 0 when the span is empty (a tag whose central and max angles are equal, the c_dropship gun turret gunner: OpenCE would divide by zero there). */
static inline float perception_span(float angle, float lo, float hi) { return hi > lo ? (angle - lo) / (hi - lo) : 0.0f; }

/* actor_get_vision_distances: the full and the partial (visible) distance at |horizontal angle| off the look direction. factor = the lighting / fog perception factor (1 in stage 1). */
static inline void perception_vision_distances(const wpn_percep_t *p, float maximum, float factor, float angle, float *full, float *partial) {
    *full = *partial = 0.0f;
    if (angle > p->peripheral_angle) return;
    const float maximum_distance = maximum * factor, peripheral = factor * p->peripheral_distance;
    const float min_full = PERCEPTION_FULL_DISTANCE * maximum_distance;
    float min_partial = PERCEPTION_FULL_DISTANCE * peripheral;
    if (min_partial > PERCEPTION_MIN_PARTIAL_CAP) min_partial = PERCEPTION_MIN_PARTIAL_CAP;
    if (angle > p->max_angle) {   /* the function's `central` angle is the tag's max vision angle */
        *partial = peripheral;
        *full = min_partial;
        return;
    }
    const float central = p->central_angle;   /* the function's `maximum vision angle` */
    if (angle < central) *partial = maximum_distance;
    else {
        const float t = perception_span(angle, central, p->max_angle);
        *partial = (1.0f - t) * maximum_distance + peripheral * t;
    }
    const float full_angle = PERCEPTION_FULL_ANGLE * central;
    if (angle < full_angle) *full = min_full;
    else {
        const float t = perception_span(angle, full_angle, p->max_angle);
        *full = (1.0f - t) * min_full + min_partial * t;
    }
}

/* The pitch gate: dz = target height minus the eye, horizontal = the distance on the ground. 1 when the target is inside the -45 .. +30 degree band. */
static inline int perception_pitch_ok(float dz, float horizontal) {
    return dz <= PERCEPTION_PITCH_UP * horizontal && dz >= -PERCEPTION_PITCH_DOWN * horizontal;
}

/* Sightings (actor_perception.c:2576-2590): FULL = inside the full distance, the target is acknowledged at once; PARTIAL = between the full and the partial distance, the target is only noticed
 * after the actor has seen it for its perception time (perception_time) without a break. */
enum { PERCEPTION_NONE = 0, PERCEPTION_PARTIAL = 1, PERCEPTION_FULL = 2 };

/* The perception time (seconds of continuous partial sight) before the target is acknowledged: the actr's combat time once the actor knows a target (searching, definite), its guard time while
 * its encounter is alerted, its non combat time otherwise (a marine's is 0: it acknowledges at once). */
static inline float perception_time(const wpn_percep_t *p, int knowledge) {
    return knowledge >= PERCEPTION_SEARCHING ? p->time_combat : knowledge == PERCEPTION_GUARD ? p->time_guard : p->time_non_combat;
}

/* PERCEPTION_FULL / PARTIAL / NONE for an actor, looking along (cos yaw, sin yaw) from `eye`, and a target at `to` (stage 1: distances, the cone and the pitch gate; the caller adds the line of
 * sight and the acquisition delay for a partial sighting). */
static inline int perception_sight(const wpn_percep_t *p, int knowledge, float yaw, const float eye[3], const float to[3]) {
    const float dx = to[0] - eye[0], dy = to[1] - eye[1], dz = to[2] - eye[2];
    const float horizontal = shz_sqrtf(dx * dx + dy * dy);   /* shz_sqrtf: a zero length must not be NaN (tests/test_zero_vector.py) */
    if (!perception_pitch_ok(dz, horizontal)) return 0;
    float off = shz_atan2f(dy, dx) - yaw;
    uint32_t off_bits;
    memcpy(&off_bits, &off, sizeof(off_bits));   /* the bits: a -ffast-math (finite math only) build folds NaN and infinity tests away */
    if ((off_bits & 0x7f800000u) == 0x7f800000u || off > 1.0e6f || off < -1.0e6f) return PERCEPTION_NONE;   /* NaN, infinity or a yaw that is no heading: nothing is seen (and no loop to wrap it) */
    off -= 6.2831853f * shz_floorf((off + 3.14159265f) * 0.15915494f);   /* one wrap into -pi .. pi */
    if (off < 0.0f) off = -off;
    float full, partial;
    perception_vision_distances(p, perception_max_distance(p, knowledge), 1.0f, off, &full, &partial);
    const float distance2 = horizontal * horizontal + dz * dz;
    return distance2 < full * full ? PERCEPTION_FULL : distance2 <= partial * partial ? PERCEPTION_PARTIAL : PERCEPTION_NONE;
}
/* 1 when the target is seen at all (full or partial). */
static inline int perception_sees(const wpn_percep_t *p, int knowledge, float yaw, const float eye[3], const float to[3]) { return perception_sight(p, knowledge, yaw, eye, to) != PERCEPTION_NONE; }

#endif
