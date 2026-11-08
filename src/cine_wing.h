/* The wingtip ribbons of a baked cutscene's Banshee (F-CINE-BANSHEE-RIBBON; host test tests/cine_wing_test.c, run by tests/test_cine_wing.py).
 *
 * OpenCE: a Banshee makes `vehicles\banshee\banshee wingtip contrail` from its own tag's attachments (objects.c:3416-3514 attachments_new), scaled by function C (the tag's
 * `wingtip contrail new` = _vehicle_function_boost, vehicles.c:598-775 + :1019-1033). A cutscene Banshee is a recorded animation with no thrust input, so no boost value exists.
 * DEPARTURE (her ask 2026-11-05, no retail evidence of the contrail in the cutscene): the boost is taken from the flight, the speed of the wingtips' centre over one scene tick
 * (CINE_WING_SPEED_LO .. + CINE_WING_SPEED_RANGE wu/s -> 0 .. 1), and a step longer than CINE_WING_TELEPORT_WU per scene tick (a MOVE, a cut, a loop back) restarts the history.
 * The ribbon is the gameplay one (energy_glow.h ENERGY_SPEC_WING, level.c draw_trail_quads): 8 quads a wing, 2 wings, 64 vertices a Banshee, CINE_WING_SLOTS Banshees at once.
 * Cost: 3 x sizeof(cine_wing_t) of BSS, no resident data, no bake. All the math is SH4ZAM through energy_glow.h. */
#ifndef DCE_CINE_WING_H
#define DCE_CINE_WING_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#include "energy_glow.h"

#define CINE_WING_SLOTS 3               /* Banshees with a ribbon at once (the gameplay WING_SLOTS) */
#define CINE_WING_SPEED_LO 3.0f         /* wu/s: below this the wings leave no smoke (HYPOTHESIS: the gameplay boost is 0.1 .. 0.3 of full thrust, no cutscene number exists) */
#define CINE_WING_SPEED_RANGE 9.0f      /* wu/s above LO to the full ribbon */
#define CINE_WING_TELEPORT_WU 3.0f      /* wu per scene tick: a longer step is not flight */

typedef struct {
    uint32_t object;                    /* the scene actor that owns the slot */
    uint8_t used, seen;                 /* seen: the actor was a flying Banshee this frame; a slot not seen is released */
    uint32_t tick, last[2];             /* the scene tick of the last step, the tick of each wing's newest history point */
    float centre[3], c;                 /* the tips' middle at that tick, the boost 0 .. 1 */
    float head[2][3];                   /* each wingtip now */
    float pt[2][ENERGY_TRAIL_MAX_SEGS + 1][3];
} cine_wing_t;

static inline float cine_wing_boost(float speed_wu_s) { return shz_saturatef((speed_wu_s - CINE_WING_SPEED_LO) * (1.0f / CINE_WING_SPEED_RANGE)); }

static inline void cine_wing_restart(cine_wing_t *w, uint32_t tick, const float tips[2][3], const float centre[3]) {
    w->tick = tick; w->c = 0.0f;
    for (int t = 0; t < 2; t++) {
        w->last[t] = tick;
        for (int c = 0; c < 3; c++) w->head[t][c] = tips[t][c];
        for (int k = 0; k <= ENERGY_TRAIL_MAX_SEGS; k++) for (int c = 0; c < 3; c++) w->pt[t][k][c] = tips[t][c];
    }
    for (int c = 0; c < 3; c++) w->centre[c] = centre[c];
}

/* One scene frame: `fresh` is a slot just taken (or a scene that restarted: tick went back). Returns the boost now. */
static inline float cine_wing_step(cine_wing_t *w, int fresh, uint32_t tick, const float tips[2][3]) {
    float centre[3];
    for (int c = 0; c < 3; c++) centre[c] = 0.5f * (tips[0][c] + tips[1][c]);
    if (fresh || tick < w->tick) { cine_wing_restart(w, tick, tips, centre); return 0.0f; }
    const uint32_t dt = tick - w->tick;
    if (!dt) return w->c;   /* the same scene tick drawn twice (a frame between two ticks): nothing moved */
    const float dx = centre[0] - w->centre[0], dy = centre[1] - w->centre[1], dz = centre[2] - w->centre[2];
    const float step = shz_sqrtf(shz_mag_sqr3f(dx, dy, dz));
    if (step > CINE_WING_TELEPORT_WU * (float)dt) { cine_wing_restart(w, tick, tips, centre); return 0.0f; }
    w->c = cine_wing_boost(step * 30.0f / (float)dt);
    for (int t = 0; t < 2; t++) {
        for (int c = 0; c < 3; c++) w->head[t][c] = tips[t][c];
        energy_trail_sample_spec(&ENERGY_SPEC_WING, w->pt[t], &w->last[t], tick, tips[t]);
    }
    w->tick = tick;
    for (int c = 0; c < 3; c++) w->centre[c] = centre[c];
    return w->c;
}

#endif
