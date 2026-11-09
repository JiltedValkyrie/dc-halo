/* #153 the Flood's death pop (option C, Cortana FLOOD153_OPTIONS_v2.md; Gouache's look call 2026-11-08; the 2026-11-09 spec changes: ONE cloud per death,
 * sized from the popped body's own bounding radius per form, the lifetimes, the colour and the alpha below). Pure logic, no PVR and no fx pool:
 * level.c flood_fx_event starts a pop, draw_flood_pop draws its items.
 *
 * Items are computed, not stored: a death slot is 28 B (origin, age, body radius, seed, kind, tier, live). A bit, a skin sheet or a big piece is
 * evaluated from the slot with the closed form of constant air drag (x(t) = o + v (1 - e) / k + g (t / k - (1 - e) / k^2), e = exp(-k t), SH4ZAM
 * shz_expf) and its roll from a hash of (seed, index). The roll is the sprite's own rotation (fx_particle_t.rot in the draw path: the corners turned by
 * shz_sincosf), so it costs no vertices.
 *
 * Sources (OpenCE, relative to OPENCE_SOURCE): objects/damage.c object_deplete_body :555-581 (the death effect), object_destroy :629-650 (the pop, one per carrier),
 * object_damage_body :1407-1418 (the explosion's effect). Body radii: Cortana's measured d20 biped tag bounding radii. The counts and sizes below are
 * the port's DEPARTURES: FEATURE_GAPS row F-FLOOD-POP-C. */
#ifndef HALO_FLOOD_POP_H
#define HALO_FLOOD_POP_H

#include <stdint.h>
#include "fx.h"   /* FX_SHEET_*: the sheets every map already has resident (fx_sheet_ready gates the draw) */

enum { FP_KIND_INFECTION = 0, FP_KIND_CARRIER = 1, FP_KIND_GUN = 2, FP_KIND_COMBAT = 3 };

#define FP_SLOTS 8                 /* death slots (MATFX_DEATH_LIVE 2 today): the 9th pop replaces the oldest */
#define FP_VEL_N 32                /* the velocity table: one entry per bit index (wraps) */
#define FP_DRAG 2.0f               /* 1/s, air drag of the bits and skins (FLOOD153 section 4) */
#define FP_GRAVITY 3.27f           /* wu/s^2: 9.8 m/s^2 over 3 m per wu (Halo world units) */

/* body bounding radii handed to flp_start (Cortana's measured d20 biped tags) */
#define FP_BODY_R_INFECTION 0.20f
#define FP_BODY_R_COMBAT 0.40f     /* floodcombat human; the elite form 0.44 (FP_BODY_R_ELITE) */
#define FP_BODY_R_ELITE 0.44f
#define FP_BODY_R_CARRIER 0.70f

/* the cloud: ONE soft sprite per death. Final radius = body radius x the form's size factor (Lead's call 2026-11-09; one named constant per form).
 * It starts at FP_CLOUD_START of that, grows to it over FP_CLOUD_GROW, rises FP_CLOUD_RISE wu/s, holds, then fades. */
#define FP_SIZE_INFECTION 1.3f
#define FP_SIZE_COMBAT 1.3f        /* Gouache 2026-11-09: 1.3 for the combat form (gun / melee kill) */
#define FP_SIZE_CARRIER 1.2f
#define FP_CLOUD_START 0.75f
#define FP_CLOUD_GROW 0.4f         /* s */
#define FP_CLOUD_RISE 0.2f         /* wu/s */
#define FP_CLOUD_MAX_HALF_PX 120.0f   /* the cloud's on-screen half side is capped near the camera (px, 640 wide): a cloud closer than this shrinks */
/* colour and peak alpha: one tint for all clouds, one alpha per form (Gouache: raise the infection alpha alone to 0.45 if it reads too faint) */
/* colour and peak alpha per form: the baked tag values, unchanged (Cortana board v3c, tag order A R G B; export_matfx.py copies them).
 * Combat alpha 0.23 is the tag value: Gouache finds it near invisible on red walls; it goes to 0.35 only if the boot shows nothing (her ruling). */
#define FP_TINT_INFECTION_R 0.56f   /* smoke h generic animated2 */
#define FP_TINT_INFECTION_G 0.55f
#define FP_TINT_INFECTION_B 0.27f
#define FP_ALPHA_INFECTION 0.50f
#define FP_TINT_COMBAT_R 0.49f      /* smoke h generic animated */
#define FP_TINT_COMBAT_G 0.57f
#define FP_TINT_COMBAT_B 0.23f
#define FP_ALPHA_COMBAT 0.23f       /* see the note above: 0.35 only if the boot shows nothing */
#define FP_TINT_CARRIER_R 0.82f     /* pctl body destroyed, steam cloud gas burst (gas smoke alpha 0.10-0.17 is not used: the tag's 0.30) */
#define FP_TINT_CARRIER_G 0.84f
#define FP_TINT_CARRIER_B 0.36f
#define FP_ALPHA_CARRIER 0.30f
/* hold then fade, seconds (gone by hold + fade) */
#define FP_INF_HOLD 0.2f           /* infection: gone by 0.5 s */
#define FP_INF_FADE 0.3f
#define FP_COMBAT_HOLD 1.0f        /* combat / gun kill: gone by 1.8 s */
#define FP_COMBAT_FADE 0.8f
#define FP_CARRIER_HOLD 2.0f       /* carrier: gone by 3.0 s */
#define FP_CARRIER_FADE 1.0f

/* infection / combat-type pop (option C): no flash */
#define FP_BIT_R 0.065f            /* punch-through bit radius, wu (12 px at 5 m) */
#define FP_BIT_LIFE 0.6f           /* s, the bits' linear fade (ESTIMATE, not in the design) */
#define FP_BITS_TIER0 8            /* per-tier counts, NOT matfx roll_counts (0.34 scale): Performance 8, Balanced 16, Fidelity 24, Xtreme 32 */
#define FP_BITS_TIER1 16
#define FP_BITS_TIER2 24
#define FP_BITS_TIER3 32

/* carrier pop: a flare, blood bits, skin sheets, one cloud */
#define FP_CARRIER_CLOUDS 1        /* ONE large soft cloud per death */
#define FP_FLARE_R 0.9f            /* the flare radius clamped to 0.9 wu (Xbox 2-3 wu; DEPARTURE) */
#define FP_FLARE_LIFE 0.25f        /* s, additive */
#define FP_CARRIER_BITS 30         /* blood bits, translucent (tag alpha 0.33) */
#define FP_CARRIER_BIT_ALPHA 0.33f
#define FP_CARRIER_BIT_R 0.045f    /* ESTIMATE (the tag radius .01-.085 wu, 2-16 px) */
#define FP_CARRIER_BIT_LIFE 1.0f   /* s (ESTIMATE) */
#define FP_CARRIER_SKINS_TIER0 6   /* skin sheets: 12 (Xbox 20-30; DEPARTURE), half the size, olive-brown, gone by 0.4 s; Performance 6 */
#define FP_CARRIER_SKINS 12
#define FP_SKIN_R_BIG 0.125f       /* the first half of the sheets */
#define FP_SKIN_R_SMALL 0.10f      /* the second half */
#define FP_SKIN_LIFE 0.4f
#define FP_CARRIER_LIVE 1          /* carrier pops live at once (FLOOD153 section 2); a 2nd pop replaces the oldest carrier, never fails */

/* gun / melee kill of a combat form (FLOOD153 section 4): its cloud is the combat cloud above */
#define FP_GUN_BIGS 2
#define FP_GUN_BIG_R 0.10f
#define FP_GUN_BITS 8
#define FP_GUN_BIT_R 0.03f
#define FP_GUN_PIECE_LIFE 1.5f     /* s, the gun kill's bits and big pieces */

/* the death fx's own fill budget (the on-screen area of every item of every pop in one frame): 0.25 screen, not draw_fx's FX_FILL_SCREENS 3.0 */
#define FP_FILL_SCREEN_FRACTION 0.25f
#define FP_FILL_MIN_SCALE 0.5f     /* a cloud never shrinks below half its radius; past that the newest cloud waits for the frame (the pop still draws) */

typedef struct {                   /* 28 B: a death slot (the pop's whole state, the rest is computed) */
    float o[3];                    /* origin, world */
    float age;                     /* s */
    float body_r;                  /* the popped body's bounding radius (FP_BODY_R_*) */
    uint32_t seed;                 /* per-death hash seed: the velocity picks, the rolls and the spins */
    uint8_t kind, tier, live, pad;
} fp_slot_t;

typedef struct {                   /* one drawable item, computed by flp_item */
    float pos[3];
    float r;                       /* half size, wu (the cloud's before the fill and near caps) */
    float rot;                     /* roll, radians (fx_particle_t.rot) */
    float rgb[3];
    float alpha;                   /* 0..1 (a cloud: times its form's peak alpha, already applied) */
    uint8_t sheet, add, cloud;     /* sheet: FX_SHEET_*; add: additive; cloud: 1 = the pop's cloud (the fill and near caps apply) */
} fp_item_t;

void flp_reset(void);
/* A pop: the slot index it took (never fails: the oldest slot is replaced). A carrier pop past FP_CARRIER_LIVE replaces the oldest carrier. kind FP_KIND_COMBAT
 * is the combat-type pop (an explosion's kill or hurt on a combat form): the infection-style bits with the combat cloud. */
int flp_start(unsigned kind, unsigned tier, const float origin[3], uint32_t seed, float body_r);
void flp_update(float dt);                       /* ages every slot, frees the spent ones */
unsigned flp_live(void);
unsigned flp_carriers_live(void);
const fp_slot_t *flp_slot(unsigned i);           /* NULL when not live */

unsigned flp_bit_count(unsigned kind, unsigned tier);
/* The items of a pop, the cloud first: carrier: cloud, flare, bits, skins. Gun: cloud, bits, big pieces. Infection / combat: cloud, bits. */
unsigned flp_item_count(unsigned kind, unsigned tier);
/* e = exp(-FP_DRAG * age), once per slot per frame. flp_item returns 0 when the item is spent. */
float flp_decay(const fp_slot_t *s);
int flp_item(const fp_slot_t *s, float e, unsigned idx, fp_item_t *out);

/* The death fill budget (0.25 screen = FP_FILL_SCREEN_FRACTION of the frame, px). flp_fill_scale: the radius scale of the clouds so base_px + their areas
 * fit cap_px (1 when they fit; the area goes with the square of the scale). flp_cloud_allot: base_px = every non-cloud item's area; full_px[] = each cloud's
 * area at full size, in the order the caller passes them (the LAST ones wait first); scale[] out = the radius scale (1 .. FP_FILL_MIN_SCALE), or 0 for a
 * cloud that waits this frame. Returns the number waiting. Never drops a pop's bits, skins or flare. */
float flp_fill_scale(float base_px, float cloud_px, float cap_px);
unsigned flp_cloud_allot(float base_px, const float *full_px, unsigned n, float cap_px, float *scale);

/* the cloud at age t: radius (before the fill and near caps), alpha (0..1), hold, life; kind FP_KIND_COMBAT is the combat cloud */
float flp_cloud_radius(unsigned kind, float body_r, float age);
float flp_cloud_alpha(unsigned kind, float age);
float flp_cloud_hold(unsigned kind);
float flp_life(unsigned kind);                   /* the pop's life, s (gone by) */
/* the cloud's radius capped so its half side on screen stays within FP_CLOUD_MAX_HALF_PX: depth (view z, wu), px_per_wu = focal * screen scale */
float flp_near_cap(float r, float depth, float px_per_wu);

/* the velocity table (rodata, FP_VEL_N x 3 wu/s, defined in flood_pop.c) and the hash the picks and rolls use */
extern const float flp_vel[FP_VEL_N][3];
uint32_t flp_hash(uint32_t seed, uint32_t idx);

#endif
