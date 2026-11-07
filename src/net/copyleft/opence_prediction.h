/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Actual local-unit prediction, OpenCE899219cc network_distributed.c1994-2144.
 * Match-owned storage; no allocation, simulation, sockets or readiness. */
#ifndef DCE_OPENCE_PREDICTION_H
#define DCE_OPENCE_PREDICTION_H
#include "opence_distributed.h"

#define OPENCE_PREDICTION_HISTORY 64u
typedef struct {
    int32_t tick, unit, elevator;
    uint32_t generation;
    float position[3];
} opence_prediction_entry_t;
typedef struct {
    opence_prediction_entry_t history[OPENCE_PREDICTION_HISTORY];
    int32_t last_tick;
    float round_trip;
    uint8_t clock, sent, reserved[2];
} opence_prediction_t;
typedef struct { float position[3], velocity[3], forward[3], up[3]; } opence_prediction_pose_t;
/* Apply actual reconciliation to this bound local unit, then return resulting
 * position. No network polling/reentry. Failure requires runtime teardown. */
typedef int (*opence_prediction_apply_fn)(void *, const opence_prediction_pose_t *, float actual_after[3]);

void opence_prediction_reset(opence_prediction_t *);
/* Actual completed post-tick only. NONE unit (-1),generation0 records a dead/
 * absent-unit tick with no pose; no fake prediction. Strictly increasing ticks,
 * including real forward clock correction gaps; no history filled for gaps.
 * Unit generations distinguish reuse of local storage, not player identity. */
int opence_prediction_note(opence_prediction_t *, int32_t post_tick,
                           int32_t unit, uint32_t generation, const float position[3], int32_t elevator);
/* Actual host pose for current full unit/local generation. Native3wu tolerance,
 * low16 predicted-time reconstruction, same-support elevator4wu exception.
 * Return1 applied,0 tolerated,-1 invalid/callback failure. Position history
 * shifts by actual applied delta only on matching predicted history. Fallback
 * host-pose reconciliation leaves history untouched. Does not note/send/tick.
 * Native forward clock corrections PRESERVE this history; session/content
 * teardown resets. Caller owns bound-unit validity, acceptance/stale ordering. */
int opence_prediction_correct(opence_prediction_t *, int32_t now,
                              const opence_unit_state_t *host, uint32_t generation,
                              const float current[3], int32_t elevator,
                              opence_prediction_apply_fn, void *);
/* Once per last actual note; same unit/generation and exact noted position.
 * Newest state supplies real quantized velocity/axes/vitality/powerups. No send
 * for dead unit, correction, duplicate take or insufficient output capacity. */
size_t opence_prediction_take(opence_prediction_t *, const opence_unit_state_t *,
                              uint32_t generation, void *frame, size_t capacity);
/* Native floor(clamp(component*scale,-32767,32767)+0.5), :920-941.
 * scale32767 for axes,1024 for velocity in world-units PER TICK. */
int opence_prediction_pack(int16_t out[3], const float vector[3], float scale);
_Static_assert(sizeof(opence_prediction_entry_t)==28,"prediction full-life history");
_Static_assert(sizeof(opence_prediction_t)==1804,"prediction bounded state");
#endif
