/* The sentinel's beam (Halo: DCE port of OpenCE's `characters\sentinel\beam` projectile and its contrail). Portable, host tested by tests/sentinel_beam_test.c; level.c draws it.
 *
 * What OpenCE does (read from the tags of c40 / d40, tag indices of c40; tools/assets/probe_actor_kinds.py reads the same):
 *   weap characters\sentinel\sentinel (145): one trigger, maximum rate of fire 30 / s, projectile characters\sentinel\beam, NO firing effect and no firing sound.
 *   proj characters\sentinel\beam (146): initial = final velocity 40 wu / tick (1,200 wu / s: past its 30 wu range inside one tick, so it is a hitscan), impact damage jpt!
 *     characters\sentinel\beam (1 per round, bullet category), material responses `disappear` with the impact effects characters\sentinel\effects\impact dirt / grunt /
 *     hunter / elite / human (each one sound\sfx\vehicles\sent_laser_impact), and ONE attachment: the contrail cont characters\sentinel\beam (147).
 *   cont characters\sentinel\beam (147): `viewer facing`, additive (`add`), bitmap characters\sentinel\bitmaps\sentinel contrail (a 32 x 32 map: black outside, an orange body with a
 *     white-hot core line), point generation rate 1500 / s, two point states: the point starts 0.095 wu wide, opaque white, and over its transition duration of 0.2 s
 *     it narrows to 0.002 wu and fades to black. A projectile that crosses its whole range in one tick leaves a point at the muzzle and a point at the impact, both of one age:
 *     a straight additive ribbon from the muzzle to the hit, 0.095 wu wide, narrowing and fading over 0.2 s. At 30 shots a second a burst is a steady beam, and it dies away
 *     0.2 s after the last shot.
 * What the port does (Dreamcast departures): the shot is a hitscan whose endpoint gameplay.c emits (GP_EVENT_ACTOR_BEAM: from = the muzzle, to = the first body or wall, else the
 * range); the level keeps the LAST beam of each sentinel (a burst's shots are the same line to a pixel: one ribbon a sentinel instead of six) and draws it for 0.2 s as two additive
 * streaks of the flash sprite: the orange body (the map's body colour) at the contrail's width, and a white-hot core a third as wide (the map's core line); the map itself
 * is not uploaded (VRAM). 8 vertices a live beam. */
#ifndef DCE_SENTINEL_BEAM_H
#define DCE_SENTINEL_BEAM_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>

#define SBM_SLOTS 32                  /* >= GP_MAX_ACTORS (level.c static-asserts it): one beam a actor slot */
#define SBM_LIFE_TICKS 6              /* the contrail's transition duration, 0.2 s at 30 Hz */
#define SBM_WIDTH 0.095f              /* wu: point state 0 width */
#define SBM_END_WIDTH 0.002f          /* wu: point state 1 width */
#define SBM_CORE_SHARE 0.35f          /* the white-hot core line's width as a share of the body's */
#define SBM_BODY_RGB 0xffff6a10u      /* the orange body of the contrail map (its mean over the lit rows) */
#define SBM_CORE_RGB 0xffffe0b0u      /* its hot core line */
#define SBM_MIN_PX 1.6f               /* the least half width on the screen, in output pixels (a far beam stays a line) */
#define SBM_VERTS 400                 /* beams are drawn while more than this many vertices are left in the frame's list (the world and the fights come first) */
#define SBM_VERTS_PER_BEAM 8

typedef struct { float from[3], to[3]; uint32_t tick; uint8_t live; } sbm_beam_t;
typedef struct { sbm_beam_t b[SBM_SLOTS]; } sbm_pool_t;

static inline void sbm_clear(sbm_pool_t *p) { for (int i = 0; i < SBM_SLOTS; i++) p->b[i].live = 0; }

/* The latest beam of actor slot `slot`, fired at `tick`. A bad slot is ignored. */
static inline void sbm_add(sbm_pool_t *p, int slot, const float from[3], const float to[3], uint32_t tick) {
    if (slot < 0 || slot >= SBM_SLOTS) return;
    sbm_beam_t *b = &p->b[slot];
    for (int i = 0; i < 3; i++) { b->from[i] = from[i]; b->to[i] = to[i]; }
    b->tick = tick;
    b->live = 1;
}

/* The age in ticks of the beam of `slot` at `tick`, -1 when it has none or it is older than SBM_LIFE_TICKS (it is then dropped). A tick that went backwards (a new run) drops it. */
static inline int sbm_age(sbm_pool_t *p, int slot, uint32_t tick) {
    if (slot < 0 || slot >= SBM_SLOTS || !p->b[slot].live) return -1;
    if (tick < p->b[slot].tick || tick - p->b[slot].tick >= SBM_LIFE_TICKS) { p->b[slot].live = 0; return -1; }
    return (int)(tick - p->b[slot].tick);
}

/* The contrail's point state at `age` ticks (plus `frac` of the next, 0..1): the transition from state 0 to state 1 over SBM_LIFE_TICKS. */
static inline float sbm_progress(int age, float frac) {
    const float k = ((float)age + frac) * (1.0f / (float)SBM_LIFE_TICKS);
    return shz_saturatef(k);
}
static inline float sbm_width(float progress) { return shz_lerpf(SBM_WIDTH, SBM_END_WIDTH, progress); }   /* total width, wu */
static inline float sbm_strength(float progress) { return 1.0f - progress; }                              /* colour x this (opaque to black) */

/* an RGB scaled by s (0..1), alpha kept (the flash sprite is additive: black adds nothing) */
static inline uint32_t sbm_scale_rgb(uint32_t argb, float s) {
    if (s < 0.0f) s = 0.0f;
    if (s > 1.0f) s = 1.0f;
    return (argb & 0xff000000u) | (uint32_t)((float)(argb >> 16 & 255u) * s) << 16 | (uint32_t)((float)(argb >> 8 & 255u) * s) << 8 | (uint32_t)((float)(argb & 255u) * s);
}

#endif
