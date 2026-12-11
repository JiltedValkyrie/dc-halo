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
 * Stage 2 (F21-S2A/B/C): the acknowledgement table and awareness (:1105, :6480-6540), the sphere for an acknowledged target (:4213-4250), unmistakable inside 6 wu (:2581-2585).
 * Stage 3 (F21-S3): hearing a shot, perception_hears_shot below (:2602-2705, :3466-3500, :4256).
 * Not here: the lighting and fog factors, camouflage, the swarm exception (:2547), ineffability (bump, flashlight), the biped's constant sound (a walking unit's noise). Angles in radians, distances in wu. */
#ifndef PERCEPTION_H
#define PERCEPTION_H

#include <stdint.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "weapon.h"
#include "dce_mem.h"

enum { PERCEPTION_NONCOMBAT = 0, PERCEPTION_GUARD = 1, PERCEPTION_SEARCHING = 2, PERCEPTION_DEFINITE = 3 };   /* actor_perception.c knowledge types */

#define PERCEPTION_PITCH_UP 0.57735027f      /* tan 30 degrees: above it the target is not seen */
#define PERCEPTION_PITCH_DOWN 1.0f           /* tan 45 degrees: below minus it the target is not seen */
#define PERCEPTION_FULL_ANGLE 0.8f           /* the full sight angle is this fraction of the central angle */
#define PERCEPTION_FULL_DISTANCE 0.7f        /* the minimum full distance is this fraction of the maximum, the minimum partial one of the peripheral distance */
#define PERCEPTION_MIN_PARTIAL_CAP 3.5f      /* wu: the minimum partial distance never exceeds this */

/* F21-DIFF (2026-11-06, Lead yes; Halo: DCE DEPARTURE, OpenCE has no switch: the tag perception is its only one): the tag perception runs on EASY only, until the
 * knowledge states and the encounter alert of OpenCE are in and booted; NORMAL, HEROIC and LEGENDARY keep the flat range and instant sight. debug_row: the session row
 * ENEMY EYES FROM TAGS (forces it on), image_on: PERCEPTION_ON, match: a multiplayer match (never), difficulty: gameplay_t.difficulty (0 easy .. 3 legendary). */
static inline int perception_starts_on(int debug_row, int image_on, int match, unsigned difficulty) {
    return debug_row || (image_on && !match && difficulty == 0u);
}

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
        *partial = shz_lerpf(maximum_distance, peripheral, t);
    }
    const float full_angle = PERCEPTION_FULL_ANGLE * central;
    if (angle < full_angle) *full = min_full;
    else {
        const float t = perception_span(angle, full_angle, p->max_angle);
        *full = shz_lerpf(min_full, min_partial, t);
    }
}

/* The pitch gate: dz = target height minus the eye, horizontal = the distance on the ground. 1 when the target is inside the -45 .. +30 degree band. */
static inline int perception_pitch_ok(float dz, float horizontal) {
    return dz <= PERCEPTION_PITCH_UP * horizontal && dz >= -PERCEPTION_PITCH_DOWN * horizontal;
}

/* Sightings (actor_perception.c:2576-2590, stage 2): PARTIAL = between the full and the partial distance, FULL = inside the full distance, UNMISTAKABLE = inside the full distance and closer than
 * 6 wu (distance^2 < 36, :2581-2585). How fast a sighting becomes an acknowledged target is the table below (stage 2a), not the sighting alone. */
enum { PERCEPTION_NONE = 0, PERCEPTION_PARTIAL = 1, PERCEPTION_FULL = 2, PERCEPTION_UNMISTAKABLE = 3 };
#define PERCEPTION_UNMISTAKABLE_D2 36.0f

/* global_acknowledgement_speeds[knowledge][perception] (actor_perception.c:1105): which of the actr's awareness times the sighting runs on. */
enum { PERCEPTION_SPEED_NEVER = 0, PERCEPTION_SPEED_NONCOMBAT = 1, PERCEPTION_SPEED_GUARD = 2, PERCEPTION_SPEED_COMBAT = 3, PERCEPTION_SPEED_INSTANT = 4 };
static inline int perception_ack_speed(int knowledge, int perception) {
    static const uint8_t speed[4][4] = { { 0, 0, 1, 3 }, { 0, 1, 2, 3 }, { 0, 2, 3, 4 }, { 0, 3, 4, 4 } };
    return speed[knowledge < 0 ? 0 : knowledge > 3 ? 3 : knowledge][perception < 0 ? 0 : perception > 3 ? 3 : perception];
}
/* Awareness gained a tick (:6515-6540, awareness >= 1 acknowledges): 1 / (the actr's time x 30); a time of 0 (a marine's non combat time) or the instant speed is 1, at once; never is 0. */
static inline float perception_awareness_delta(const wpn_percep_t *p, int speed) {
    float seconds;
    switch (speed) {
    case PERCEPTION_SPEED_NONCOMBAT: seconds = p->time_non_combat; break;
    case PERCEPTION_SPEED_GUARD: seconds = p->time_guard; break;
    case PERCEPTION_SPEED_COMBAT: seconds = p->time_combat; break;
    case PERCEPTION_SPEED_INSTANT: return 1.0f;
    default: return 0.0f;
    }
    return seconds > 1.0f / 30.0f ? 1.0f / (seconds * 30.0f) : 1.0f;
}

/* The sighting for an actor looking along (cos yaw, sin yaw) from `eye` at a target at `to` (distances, the cone and the pitch gate; the caller adds the line of sight and the awareness clock).
 * acknowledged: the target is the one the actor already fights. OpenCE (actor_perception.c:4213-4250) then asks without the cone (use_maximum_distance FALSE, :2547-2574): a sphere of the
 * knowledge-scaled maximum, full inside 0.7 of it, no pitch gate, 360 degrees; and a partial sighting of an acknowledged prop is a full one (:4276-4286). */
static inline int perception_sight_ack(const wpn_percep_t *p, int knowledge, float yaw, const float eye[3], const float to[3], int acknowledged) {
    const float dx = to[0] - eye[0], dy = to[1] - eye[1], dz = to[2] - eye[2];
    const float horizontal = shz_sqrtf(shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy)));   /* shz_sqrtf: a zero length must not be NaN (tests/test_zero_vector.py) */
    const float distance2 = shz_vec2_magnitude_sqr(shz_vec2_init(horizontal, dz));
    float full, partial;
    if (acknowledged) {
        partial = perception_max_distance(p, knowledge);
        full = PERCEPTION_FULL_DISTANCE * partial;
    } else {
        if (!perception_pitch_ok(dz, horizontal)) return 0;
        float off = shz_atan2f(dy, dx) - yaw;
        uint32_t off_bits;
        dce_memcpy(&off_bits, &off, sizeof(off_bits));   /* the bits: a -ffast-math (finite math only) build folds NaN and infinity tests away */
        if ((off_bits & 0x7f800000u) == 0x7f800000u || off > 1.0e6f || off < -1.0e6f) return PERCEPTION_NONE;   /* NaN, infinity or a yaw that is no heading: nothing is seen (and no loop to wrap it) */
        off -= 6.2831853f * shz_floorf((off + 3.14159265f) * 0.15915494f);   /* one wrap into -pi .. pi */
        if (off < 0.0f) off = -off;
        perception_vision_distances(p, perception_max_distance(p, knowledge), 1.0f, off, &full, &partial);
    }
    if (distance2 < full * full) return distance2 < PERCEPTION_UNMISTAKABLE_D2 ? PERCEPTION_UNMISTAKABLE : PERCEPTION_FULL;
    if (distance2 <= partial * partial) return acknowledged ? PERCEPTION_FULL : PERCEPTION_PARTIAL;
    return PERCEPTION_NONE;
}
static inline int perception_sight(const wpn_percep_t *p, int knowledge, float yaw, const float eye[3], const float to[3]) { return perception_sight_ack(p, knowledge, yaw, eye, to, 0); }
/* 1 when the target is seen at all (full or partial). */
static inline int perception_sees(const wpn_percep_t *p, int knowledge, float yaw, const float eye[3], const float to[3]) { return perception_sight(p, knowledge, yaw, eye, to) != PERCEPTION_NONE; }

/* Stage 3, hearing a shot (OpenCE: weapons.c:2870 ai_handle_unit_effect(owner, shooting, the trigger's firing_noise) -> ai.c:1433 -> actors.c:4041 actors_handle_unit_effect ->
 * :3466 actor_handle_unit_effect: a listener that hears it makes the shooter's prop UNMISTAKABLE (:3501-3507 prop->perception; actor_perception.c:4256 audibility for a shooting prop), which the
 * acknowledgement table above turns into awareness like a sighting. The shooter must be heard twice, actor_audibility_at_point (actor_perception.c:2602-2705) at the unit's origin and at the
 * prop's body (actors.c:4094-4121): hearing_distance of the actr, x 0.8 when the source is behind the facing, x 0.7 for an alert listener (state.mode 2) / x 0.4 asleep (mode 1, the macro
 * actor_perception_audibility_combat_status is INFERRED from the bytes, :394: HYPOTHESIS), x 0.2 quiet / 0.45 medium / 0.7 shout (loud x 1); silent never (ai.c:1444 volume > 0).
 * The effect lasts 30 ticks (ai.c:262 AI_UNIT_EFFECT_TIMEOUT, prop decay :3485). The same rule drives the MP bots (mp_bot.h mp_bot_hear_distance).
 * ADAPTATIONS (F21-D-HEAR): the straight distance stands for the BSP cluster sound table (OpenCE takes the larger of the two, so a shot behind a wall can be heard a little farther here, and only
 * the 40 wu cluster gate :4080-4087 is kept as a straight 40 wu); no deafening locations (x 0.25, scenario data not exported); no line of sight factor (x 0.7, the caller keeps the sight ray); mode:
 * the port has no actor state, a listener that perceives its target (knowledge searching or definite) is in combat (x 1), else alert (x 0.7), asleep is a dormant actor that never senses. */
enum { PERCEPTION_NOISE_SILENT = 0, PERCEPTION_NOISE_MEDIUM = 1, PERCEPTION_NOISE_LOUD = 2, PERCEPTION_NOISE_SHOUT = 3, PERCEPTION_NOISE_QUIET = 4 };   /* ai sound volumes (weapon firing_noise) */
enum { PERCEPTION_MODE_ASLEEP = 1, PERCEPTION_MODE_ALERT = 2, PERCEPTION_MODE_COMBAT = 3 };   /* actor_perception.c:282-283 */
#define PERCEPTION_NOISE_TICKS 30        /* how long a shot stays an unmistakable prop effect */
#define PERCEPTION_HEAR_CLUSTER 40.0f    /* wu: actors.c:4080-4087, only clusters within 40 wu sound distance of the source hear it */

/* The farthest a shot of `volume` is heard by the row's actor. */
static inline float perception_hearing_range(const wpn_percep_t *p, int behind, int mode, int volume) {
    if (volume <= PERCEPTION_NOISE_SILENT || volume > PERCEPTION_NOISE_QUIET || !(p->hearing_distance > 0.0f)) return 0.0f;
    float d = p->hearing_distance;
    if (behind) d *= 0.8f;
    if (mode == PERCEPTION_MODE_ALERT) d *= 0.7f;
    else if (mode == PERCEPTION_MODE_ASLEEP) d *= 0.4f;
    if (volume == PERCEPTION_NOISE_QUIET) d *= 0.2f;
    else if (volume == PERCEPTION_NOISE_MEDIUM) d *= 0.45f;
    else if (volume == PERCEPTION_NOISE_SHOUT) d *= 0.7f;
    return d;
}
/* UNMISTAKABLE when a shot at squared distance d2 is heard (inside the range and the 40 wu gate), else NONE. */
static inline int perception_hears_shot(const wpn_percep_t *p, float d2, int behind, int mode, int volume) {
    const float range = perception_hearing_range(p, behind, mode, volume);
    return d2 < range * range && d2 < PERCEPTION_HEAR_CLUSTER * PERCEPTION_HEAR_CLUSTER ? PERCEPTION_UNMISTAKABLE : PERCEPTION_NONE;
}

#endif
