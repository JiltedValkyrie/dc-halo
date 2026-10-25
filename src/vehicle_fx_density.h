/* VEHICLE PARTICLES (Halo: DCE DEPARTURE, not OpenCE; her ruling 2026-10-25): the share of OpenCE's particle count that the vehicles' effects make, set by QUALITY (Performance 50 %, Balanced 70 %,
 * Fidelity 80 %, Xtreme 100 %) and by the VIDEO EFFECTS row VEHICLE PARTICLES (25 to 100 %). OpenCE's counts are visual only (effects.c / particle_systems.c spawn particles; no gameplay reads them), so this
 * touches no gameplay: a vehicle's damage, its sounds, its tyre slip events and its death all happen as before.
 * What is thinned, everywhere through THIS ONE function (vehicle_fx_density):
 *   - the tyre slip effects (tyre dust, dirt, water spray; src/matfx.c matfx_vehicle: the event's particle counts, vehicle_fx_count);
 *   - the vehicle death effect's burning particles (src/matfx.c matfx_effect, the effect the death blast starts);
 *   - the damaged vehicles' smoke (level.c vehicle_damage_smoke: one puff every 0.25 s, spaced 0.25 / density seconds apart: vehicle_fx_period);
 *   - the vehicles' attachment emitters (exhaust, engine steam, damage fire and smoke: level.c att_run, the emitter's rate scale x density; the particle system's own carry makes the thinning exact over time).
 * Not thinned: the one-shot fireball of a destroyed vehicle (fx_explosion_ex, 13 sprites) and bullet impacts on a hull (they are the weapon's effect, not the vehicle's).
 * Deterministic: no random number is drawn here (a count is rounded half up and never drops to 0 while OpenCE's count is above 0; the smoke's period is a division), so a replay and a checkpoint
 * make the same particles. Portable (no KOS), host tested by tests/vehicle_fx_density_test.c. */
#ifndef DCE_VEHICLE_FX_DENSITY_H
#define DCE_VEHICLE_FX_DENSITY_H

#define VEHICLE_FX_PERCENT_MIN 25    /* the slider's lowest step; the density never goes below this */
#define VEHICLE_FX_PERCENT_MAX 100   /* OpenCE's counts */

/* The video option's value (percent, VEHICLE_FX_PERCENT_MIN..MAX; anything else is clamped). Called by level.c video_apply_options. */
void vehicle_fx_set_percent(int percent);
int vehicle_fx_percent(void);
/* The share of OpenCE's vehicle particles to make now: 0.25 .. 1.0. Every vehicle emitter reads it. */
float vehicle_fx_density(void);
/* `base` particles of OpenCE (an effect event's count) at density `density`: rounded half up, at least 1 while base > 0, never more than base. */
unsigned vehicle_fx_count(unsigned base, float density);
/* The spacing of a periodic effect (a smoke puff every `base` seconds) at density `density`: base / density. */
float vehicle_fx_period(float base, float density);

#endif
