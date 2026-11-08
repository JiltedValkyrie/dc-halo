/* Material effects: the effect half of OpenCE effects/material_effects.c material_effect_new (:114-129). A foot event in water
 * (units/bipeds.c biped_make_footstep -> material_effect_new_from_point) and a slipping vehicle mass point (units/vehicles.c
 * create_slipping_effects :1820) start the effect tag their foot table names for (event, material); this module runs that effect
 * the way effects/effects.c does (events with delay, duration and skip fraction: effect_update :2182; particle rows spread over the
 * event by their distribution function: effect_generate_particles :1900) and spawns its particles into the fx pool (fx.h
 * fx_spawn_sprite) with the part tag's sprite, life, fade, radius animation and point physics.
 * Data: sfx/matfx.bin (tools/assets/export_matfx.py). docs/archive/campaign/CAMPAIGN_PRESENTATION.md "Material effects": the trace, every departure.
 * Cosmetic: no state of this module is ever checkpointed. Pointer-free state; the loaded tables are one buffer, read by offset.
 *
 * Who makes them (VIDEO PARTICLES, DREAMCAST ADAPTATION: the Dreamcast pool is 32..128 sprites, OpenCE draws hundreds):
 *   index 0 (32):     the player's feet only (in Halo CE only water has a foot effect)
 *   index 1 (64):     + the tyres of the vehicle the player rides
 *   index 2 (128):    + every actor's feet and every vehicle within MATFX_CULL_DISTANCE of the camera
 *   index 3 (Xtreme): every vehicle, and every particle count as the effect tag has it
 * Below Xtreme each particle row's count is scaled by matfx_count_scale (rounded at random, so the average holds). */
#ifndef HALO_MATFX_H
#define HALO_MATFX_H

#include <stdint.h>
#include "fx.h"

#define MATFX_EVENTS 11              /* foot events 0..5 (bipeds), 9 / 10 (vehicles.c create_slipping_effects) */
#define MATFX_MATERIALS 32
#define MATFX_EMITTERS 8             /* particle rows per event: OpenCE effect->particle_counts (effects.c :2430 port cap) */
#define MATFX_LIVE 24                /* live effects (DREAMCAST ADAPTATION: OpenCE's effect pool is shared with every other effect) */
#define MATFX_MAX_EVENTS_PER_UPDATE 8   /* effects.c:194 MAXIMUM_EFFECT_EVENTS_PER_UPDATE */
#define MATFX_CULL_DISTANCE 10.0f    /* material_effects.c material_effect_visible: 10 wu; the tier 2 vehicle reach too */
#define MATFX_TIERS 4
#define MATFX_DEATH_LIVE 2           /* live vehicle death effects (matfx_effect): the third replaces the oldest (DREAMCAST ADAPTATION, lead's cap) */
#define MATFX_EVENT_SLIP 9           /* vehicles.c :1866 a mass point without the `metallic` flag (HYPOTHESIS: names of 9 / 10) */
#define MATFX_EVENT_SLIP_METALLIC 10 /* ... with it */
/* Default tyre dust (Halo: DCE DEPARTURE, her ask 2026-10-27: "if there is no specific particle for vehicles, just add the DEFAULT DUST one"). OpenCE
 * material_effects.c material_effect_new :104-116 makes nothing for a material the foot tag has no effect for, or for NONE; matfx_vehicle instead runs
 * the vehicle foot's dirt row (material 0), else its sand row (1) on a matfx.bin baked before export_matfx.py kept dirt, at the same scale (speed) and
 * gating (tier, ground, speed > 0.03). Water (28) keeps OpenCE's answer: no dust on water. Feet (matfx_foot) are untouched. */
#define MATFX_MATERIAL_DUST 0        /* game_globals.h _material_dirt */
#define MATFX_MATERIAL_DUST_SAND 1   /* _material_sand */
#define MATFX_MATERIAL_WATER 28      /* _material_water */

typedef struct {
    uint32_t requests;    /* matfx_foot / matfx_vehicle calls */
    uint32_t tier_skip;   /* left out by the PARTICLES tier */
    uint32_t no_recipe;   /* the foot table has no effect for (event, material): OpenCE makes nothing either (a tyre: not even the default dust) */
    uint32_t dust_default;   /* tyre slips on a material without a row of its own that ran the default dust (MATFX_MATERIAL_DUST) */
    uint32_t started;     /* effects started */
    uint32_t recycled;    /* the live table was full: the oldest effect made room (effects.c effect_allocate :1515 deletes one too) */
    uint32_t invisible;   /* deleted outside the camera's PVS (effect_update :2297-2324) */
    uint32_t particles;   /* sprites spawned into the fx pool */
    uint32_t water_tests; /* underwater queries (one per foot event probe hit and one per effect started) */
    uint32_t under;       /* of them under water (the VERBOSE WATER row) */
    uint32_t mat28;       /* a foot event whose floor material was replaced by 28 (water) because the hit point is under water */
    uint32_t env_air;     /* particle rows left out: `air only` under water */
    uint32_t env_water;   /* particle rows left out: `water only` in air */
    uint32_t deaths;      /* vehicle death effects started (matfx_effect) */
    uint32_t death_recycled;   /* a third death effect started: the oldest was replaced (MATFX_DEATH_LIVE) */
} matfx_stats_t;

int matfx_load(const char *path);     /* sfx/matfx.bin; 0 ok, -1 missing or bad (no material effects) */
void matfx_free(void);
int matfx_loaded(void);
void matfx_reset(void);               /* live effects and counters; keeps the tables */
void matfx_set_tier(int tier);        /* VIDEO PARTICLES index 0..3, clamped */
int matfx_tier(void);
float matfx_count_scale(int tier);    /* the particle count factor of a tier (1 at Xtreme) */
/* The camera's potentially visible set: fn(p) != 0 when a point's cluster is in it (scenario_location_potentially_visible_local).
 * NULL: every point is visible. */
void matfx_set_visible_fn(int (*fn)(const float p[3]));
/* Under water (scenario_location_underwater, src/water.h): fn(p) != 0 when a point is under water. NULL: every point is in air (the maps with no
 * water fog, and the host tests). Used once per foot event (matfx_foot_material) and once per effect started (the environment of its
 * particle rows, effects.c effect_allowed_by_environment :2595: air only / water only). */
void matfx_set_water_fn(int (*fn)(const float p[3]));
int matfx_underwater(const float p[3]);
/* material_effect_new_from_point :179-184: the material a foot event uses at hit point `hit`: 28 (water) when the point is under water, else the
 * floor surface's. */
unsigned matfx_foot_material(const float hit[3], unsigned material);
/* Once per frame: the camera position (tier distance test) and whether the view is first person (a row made `only in third person`
 * is not drawn in first person and the other way round: effects.c :2153-2156). */
void matfx_frame(const float eye[3], int first_person);

/* The foot table of a vehi tag (its `material effects`), -1 none. */
int matfx_vehicle_foot(uint32_t vehi_tag);

/* A foot event of footsteps.bin foot `foot` (the same order) on `material` at `point` (the hit point + 0.01 normal, as
 * material_effect_new places it) with the surface normal; player 1 for the player's feet. Scale 0 (biped_make_footstep :2006). */
void matfx_foot(int foot, int event, unsigned material, const float point[3], const float normal[3], int player);
/* A vehicle mass point slipping (create_slipping_effects): foot from matfx_vehicle_foot, event 9 / 10, the contact point and the
 * effect forward, scale = PIN((speed - 0.03) * 4.545). ridden: the player sits in it. */
void matfx_vehicle(int foot, int event, unsigned material, const float point[3], const float forward[3], float scale, int ridden);

/* A vehicle death effect (objects/damage.c object_deplete_body :549 body_depleted_effect, effect_new_from_object): the effect tag `effect_tag` (the key of its
 * foot in matfx.bin, tools/assets/export_matfx.py: event 0, material 0) runs at `point` with `forward` as its marker direction. Not gated by the PARTICLES tier (a
 * death is rare; the particle counts still follow matfx_count_scale), at most MATFX_DEATH_LIVE at once. Returns 1 when it started, 0 when there is no recipe. */
int matfx_effect(uint32_t effect_tag, const float point[3], const float forward[3]);
/* #111 the Flood's death effects (tools/assets/export_matfx.py FLOOD_KEYS: the infection form's death, the carrier's pop, an explosion's hit on a combat form or carrier):
 * as matfx_effect, keyed by these, counted as death effects (MATFX_DEATH_LIVE), the PARTICLES counts (not VEHICLE PARTICLES'). */
#define MATFX_FLOOD_INFECTION 0xF1000001u
#define MATFX_FLOOD_CARRIER   0xF1000002u
#define MATFX_FLOOD_AREA      0xF1000003u
int matfx_body_effect(uint32_t key, const float point[3], const float forward[3]);

/* Advance the live effects by dt and spawn their particles into fx. An effect started since the last call first runs the zero step
 * effect_new_unattached_from_markers runs at creation (effect_update(index, 0)). */
void matfx_update(fx_t *fx, float dt);

unsigned matfx_live(void);
const matfx_stats_t *matfx_stats(void);

/* OpenCE helpers, exposed for the host test */
float matfx_distribution_integral(int function, float fraction);                       /* effect_evaluate_function_integral */
void matfx_tint(int mode, const float lower[3], const float upper[3], float t, float out[3]);   /* rgb_colors_interpolate */

#endif
