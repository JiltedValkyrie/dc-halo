/* Vehicle death data: sfx/vehfx.bin ('DCVD', tools/assets/export_vehfx.py). Halo: DCE (OpenCE objects/damage.c object_deplete_body :549 body_depleted_effect,
 * object_destroy :623 body_destroyed_effect, effects/effects.c :1739-1759 the effect's damage part -> area_of_effect_cause_damage): per vehicle type (vehi tag)
 * its depleted / destroyed effect and the body damaged threshold, per effect the blast (the damage part with the largest cutoff radius), the sound and the
 * flash size. Portable, host tested (tests/vehfx_test.c). A missing or bad file leaves every vehicle without a death effect. */
#ifndef HALO_VEHFX_H
#define HALO_VEHFX_H

#include <stdint.h>

#define VEHFX_NONE 0xFFFFu
#define VEHFX_NO_TAG 0xFFFFFFFFu

typedef struct {
    float falloff, cutoff;     /* the jpt's radius: full damage inside falloff, none past cutoff (damage.c :2369) */
    float lower, lo, hi;       /* damage lower bound, upper bound lo / hi (jpt) */
    uint32_t flags;            /* jpt damage flags: bit 0 does not hurt the owner, bit 3 does not hurt friends (0: both are hurt) */
    float accel;               /* instantaneous acceleration (not applied) */
} vehfx_blast_t;

typedef struct {
    uint32_t tag;              /* the effe tag index: also the foot key of its particles in matfx.bin (matfx_effect) */
    int has_blast;
    vehfx_blast_t blast;
    uint32_t sound;            /* snd! tag, VEHFX_NO_TAG none */
    float visual, shock;       /* the shock wave part's radii (3.5 / 8.0): the flash and fireball size, information */
} vehfx_effect_t;

typedef struct {
    uint32_t vehi_tag;
    uint16_t depleted, destroyed;   /* effect index, VEHFX_NONE none */
    float damaged_threshold;        /* coll `body damaged threshold`; 0 none */
    uint8_t damaged;                /* the coll names a `body damaged effect` */
} vehfx_vehicle_t;

int vehfx_load(const char *path);          /* 0 ok, -1 missing or bad (no death effects) */
int vehfx_load_memory(const uint8_t *data, uint32_t size);   /* a copy is kept; the host test's door */
void vehfx_free(void);
int vehfx_loaded(void);
unsigned vehfx_vehicle_count(void);
const vehfx_vehicle_t *vehfx_vehicle(uint32_t vehi_tag);   /* NULL: the type has no death or damage effect (the Warthog, the Scorpion) */
int vehfx_effect(unsigned index, vehfx_effect_t *out);     /* 1 ok */

#endif
