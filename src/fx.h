/* Weapon/impact/explosion particles: fixed pool, pointer-free, no KOS/PVR calls (drawing lives in level.c).
 * Sprites come from the Dreamcast-converted Halo particle sheets in bitmaps.pak, the cheap pooled-emitter model from
 * halo-64 (16 sprites of one blob each, fade and grow over a short life) and Halo's own effect data for look and timing.
 * Units are Halo world units (Z up, 1 wu ~ 3 m). Cosmetic only: never copied into checkpoints. */
#ifndef FX_H
#define FX_H

#include <stdint.h>

#define FX_MAX 128

/* One bitmaps.pak sheet each (tag, data index 0). Smoke is blended, the rest add light. Decal is the plasma-burn scorch. */
/* NEEDLE: weapons\needler\bitmaps\needler contrail (the needle's contrail map, additive; one 32 px picture, no sprites). */
enum { FX_SHEET_FLASH, FX_SHEET_SPARK, FX_SHEET_SMOKE, FX_SHEET_FIRE, FX_SHEET_DECAL, FX_SHEET_NEEDLE, FX_SHEETS };
enum { FX_VARIANTS = 3 };   /* sprites cut from each sheet */
enum { FX_ADDITIVE = 1, FX_FP = 2 /* first-person muzzle: drawn right on the camera plane, not depth tested by the world */ };
enum { FX_DECAL_MAX = 128 };
enum { FX_DECAL_QUALITY_COUNT = 3 };   /* Performance, Balanced, Fidelity (VIDEO presets / particles row) */

typedef struct {
    float pos[3], vel[3];
    float age, life;
    float size0, size1;      /* half-size at birth and death, world units */
    float grav, drag;        /* downward wu/s^2, fraction of velocity lost per second */
    float rot, spin;         /* radians, radians/s */
    float rgb[3];            /* tint, 0..1 */
    uint8_t sheet, variant, flags, live;
} fx_particle_t;

/* World-stuck scorch: OpenCE decals.c (decal_new_from_collision + decal_update). One bitmap for every weapon.
 * Lifetime 0 in OpenCE means stay forever; here the VIDEO quality sets a finite life + decay (Dreamcast pool). */
typedef struct {
    float pos[3], n[3];      /* hit point and surface normal (world, Z up) */
    float radius, rot;       /* half-size wu, random yaw about the normal */
    float age, life, decay;  /* seconds; OpenCE fades intensity while remaining < decay_time */
    uint8_t live;
} fx_decal_t;

typedef struct {
    fx_particle_t p[FX_MAX];
    unsigned next;           /* ring cursor: oldest particle is recycled when the pool is full */
    unsigned cap;            /* particles in use, 1..FX_MAX: the ring wraps here (VIDEO MORE particles, a Dreamcast option) */
    fx_decal_t d[FX_DECAL_MAX];
    unsigned decal_next, decal_cap;
    uint8_t decal_quality;   /* 0 Performance, 1 Balanced, 2 Fidelity */
    uint32_t rng;
} fx_t;

void fx_init(fx_t *fx);      /* cap = FX_MAX, Balanced decals */
/* Pool size (clamped to 1..FX_MAX). Particles at or past the new cap die; the ring restarts inside it. */
void fx_set_cap(fx_t *fx, unsigned cap);
/* 0 Performance / 1 Balanced / 2 Fidelity: visible count and lifetime. Clamped. Extra stamps die. */
void fx_set_decal_quality(fx_t *fx, int level);
void fx_update(fx_t *fx, float dt);
unsigned fx_live(const fx_t *fx);
unsigned fx_decal_live(const fx_t *fx);
/* OpenCE intensity 255 until remaining < decay, then remaining/decay. 0 at/after death. */
float fx_decal_fade(const fx_decal_t *d);

/* pos: muzzle (world), right/up: camera axes so the flash faces the player. */
void fx_muzzle(fx_t *fx, const float pos[3], int plasma);
/* Bullet hit on a surface: sparks fly along the normal, a puff of dust/smoke stays. */
void fx_impact(fx_t *fx, const float pos[3], const float normal[3]);
/* A rocket's exhaust: one grey puff, born at the rocket and left behind. */
void fx_trail(fx_t *fx, const float pos[3]);
/* Grenade / rocket blast: flash, fireball puffs, smoke, large scorch. radius in wu. */
void fx_explosion(fx_t *fx, const float pos[3], float radius);
/* One plasma-burn scorch on a hit surface. radius is half-size in wu. */
void fx_decal(fx_t *fx, const float pos[3], const float normal[3], float radius);

/* bitmaps.pak tag of a sheet, and the sprite rectangle (u0, v0, u1, v1) of a variant inside it. */
uint32_t fx_sheet_tag(unsigned sheet);
/* The sheets are per map tags (the index of the same particle bitmap differs between maps): level.c resolves them by path at load. */
void fx_set_sheet_tag(unsigned sheet, uint32_t tag);
void fx_sprite_uv(unsigned sheet, unsigned variant, float uv[4]);
/* 0..1 fade for drawing: 1 at birth, 0 at death. */
float fx_fade(const fx_particle_t *p);
float fx_size(const fx_particle_t *p);

#endif
