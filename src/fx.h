/* Weapon/impact/explosion particles: fixed pool, pointer-free, no KOS/PVR calls (drawing lives in level.c).
 * Sprites come from the Dreamcast-converted Halo particle sheets in bitmaps.pak, the cheap pooled-emitter model from
 * halo-64 (16 sprites of one blob each, fade and grow over a short life) and Halo's own effect data for look and timing.
 * Units are Halo world units (Z up, 1 wu ~ 3 m). Cosmetic only: never copied into checkpoints. */
#ifndef FX_H
#define FX_H

#include <stdint.h>

#define FX_MAX 256   /* PARTICLES Xtreme (index 3): attachment emitters at their OpenCE counts; lower tiers use fewer slots (fx_set_cap). The pool size is the DEPARTURE: a full pool drops the new particle in multiplayer (OpenCE particles.c particle_new :882-885) and recycles the oldest in the campaign */

/* One bitmaps.pak sheet each (tag, data index 0). Smoke is blended, the rest add light. Decal is the plasma-burn scorch. */
/* NEEDLE: weapons\needler\bitmaps\needler contrail (the needle's contrail map, additive; one 32 px picture, no sprites). */
enum { FX_SHEET_FLASH, FX_SHEET_SPARK, FX_SHEET_SMOKE, FX_SHEET_FIRE, FX_SHEET_DECAL, FX_SHEET_NEEDLE, FX_SHEET_VENT, FX_SHEETS };
enum { FX_VARIANTS = 3 };   /* sprites cut from each sheet */
#define FX_MUZZLE_PETAL0 0.06f   /* #182 fx_muzzle: the petal's radius start / end (wu) and the white core's */
#define FX_MUZZLE_PETAL1 0.11f
#define FX_MUZZLE_CORE 0.022f   /* Gouache b9: 0.045 read as a ball */
#define FX_MUZZLE_CORE1 0.014f
enum { FX_ADDITIVE = 1, FX_FP = 2 /* first-person muzzle: drawn right on the camera plane, not depth tested by the world */,
       FX_FADE_TIMES = 4 /* fade from fade_in / fade_out seconds (OpenCE render_particles.c :344-355), not the linear 1 - age/life */,
       FX_MIRROR_U = 8, FX_MIRROR_V = 16 /* emitter part particles: OpenCE random horizontal / vertical mirroring (uv already swapped) */,
       FX_PARALLEL = 32 /* #179 material effect part `parallel to direction`: the sprite's u axis lies along the velocity on screen (render_sprite.c :903-908) */ };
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
    /* Data-driven sprite (tag != 0): any bitmaps.pak tag, its bitmap data index (`bitmap`: a sheet's sub-bitmap) and the sprite
     * rectangle uv (u0, v0, u1, v1). tag 0 = the fixed FX_SHEETS path above. alpha multiplies the draw fade (1 = as before). */
    uint32_t tag;
    float uv[4];
    float alpha;
    uint8_t bitmap;
    uint8_t emitter_type;    /* attachment emitters: 1 + fx_gen_t index (the emitter data's generator) that animates this particle, 0 none */
    uint16_t owner;          /* attachment emitters: 1 + the fx_emitter_t that made it (its live count), 0 none */
    float frame, frame_rate; /* sprite index (OpenCE particle->sprite_index) and sprites per second */
    float fade_in, fade_out; /* seconds, read with FX_FADE_TIMES: OpenCE part `fade in time` / `fade out time` */
    float drag_k;            /* > 0: OpenCE point_physics.c :143-176 air drag, t = dt * drag_k / radius pinned 0..1, v -= v * t (radius = fx_size);
                              * drag_k = air friction / (mass scale + air density * 118613.34). Replaces `drag`. 0: the old `drag`. */
    /* attachment emitter particles only (emitter_type != 0, fx_update reads them) */
    float mult[4];           /* pctl: the type state's colour multiplier (a r g b) at birth */
    float smult, rmult;      /* pctl: the type state's scale and rotation / animation rate multipliers at birth */
    uint8_t seq;             /* part: current sequence, relative to its fx_gen_t seq_first; pctl: the key whose sprite is drawn */
    uint8_t seq_state;       /* part: particles.c sequence state 0 initial, 1 looping, 2 final */
    uint8_t frac, cfrac;     /* pctl: random fractions /255 inside the keys' lo..hi bounds (time and size; colour) */
} fx_particle_t;

/* World-stuck scorch: OpenCE decals.c (decal_new_from_collision + decal_update). One bitmap for every weapon.
 * Lifetime 0 in OpenCE means stay forever; here the VIDEO quality sets a finite life + decay (Dreamcast pool). */
typedef struct {
    float pos[3], n[3];      /* hit point and surface normal (world, Z up) */
    float radius, rot;       /* half-size wu, random yaw about the normal */
    float age, life, decay;  /* seconds; OpenCE fades intensity while remaining < decay_time */
    uint8_t live;
    uint8_t blood;           /* 0 the plasma-burn scorch; 1 a body hit's blood splat (fx_blood_decal): rgb tints it, level.c draws it alpha blended; 2 PC flamethrower char decal */
    uint8_t rgb[3];
} fx_decal_t;

typedef struct {
    fx_particle_t p[FX_MAX];
    unsigned next;           /* the slot the next search for a free particle starts at; fx.c spawn: a full pool drops (multiplayer) or recycles (campaign) */
    unsigned cap;            /* particles in use, 1..FX_MAX: no particle is made past here (VIDEO MORE particles, a Dreamcast option) */
    fx_decal_t d[FX_DECAL_MAX];
    unsigned decal_next, decal_cap;
    uint8_t decal_quality;   /* 0 Performance, 1 Balanced, 2 Fidelity */
    uint32_t rng;
    struct fx_emitters *emitters;   /* attachment emitters (fx_emitters_bind): the generator table emitter particles animate from; NULL none */
} fx_t;

void fx_init(fx_t *fx);      /* cap = FX_MAX, Balanced decals */
/* Pool size (clamped to 1..FX_MAX). Particles at or past the new cap die; new ones take the slots below it. */
void fx_set_cap(fx_t *fx, unsigned cap);
void fx_set_spark_scale(float scale);     /* FIREFIGHT only (DEPARTURE, src/ff_pickup_tags.h FFP_SPARK_SCALE): the bullet impact sparks' size, and a redder tint below 1; 1.0 (OpenCE's size and colour) elsewhere */
/* The campaign muzzle flashes' size share (player, vehicle, turret and AI): 1.0 the tag's size. */
void fx_set_flash_scale(float scale);
void fx_set_gravity_scale(float scale);   /* the arena's gravity (FIREFIGHT TERMINUS; DEPARTURE, OpenCE's global_gravity is a constant): casings, sparks, debris and dust fall at this share; 1.0 elsewhere */
/* 0 Performance / 1 Balanced / 2 Fidelity: visible count and lifetime. Clamped. Extra stamps die. */
void fx_set_decal_quality(fx_t *fx, int level);
void fx_update(fx_t *fx, float dt);
unsigned fx_live(const fx_t *fx);
unsigned fx_decal_live(const fx_t *fx);
/* OpenCE intensity 255 until remaining < decay, then remaining/decay. 0 at/after death. */
float fx_decal_fade(const fx_decal_t *d);

/* pos: muzzle (world), right/up: camera axes so the flash faces the player. */
void fx_muzzle(fx_t *fx, const float pos[3], int plasma);
/* OUTPOST FIREFIGHT (Halo: DCE DEPARTURE): the flash at an ENEMY's muzzle, big enough to see across an arena (her first playtest: "I can't see when the enemies are shooting"): 0.12 s,
 * about 5 times the player's muzzle flash, additive and depth tested (the world hides it), a white core, no smoke; plasma blue, bullets orange. */
void fx_enemy_flash(fx_t *fx, const float pos[3], int plasma);
void fx_ai_flash(fx_t *fx, const float pos[3], int plasma);   /* R1 (F-AI-TRACERS): a campaign AI shot's muzzle flash (fx.c) */
/* Bullet hit on a surface: sparks fly along the normal, a puff of dust/smoke stays. */
void fx_impact(fx_t *fx, const float pos[3], const float normal[3]);
/* A rocket's exhaust: one grey puff, born at the rocket and left behind. */
void fx_trail(fx_t *fx, const float pos[3]);
/* Bounded first-person vent: authored plasma-overheat sheet, one puff, no scorch. */
void fx_weapon_vent(fx_t *fx, const float pos[3]);
/* Grenade / rocket blast: flash, fireball puffs, smoke, large scorch. radius in wu. */
void fx_explosion(fx_t *fx, const float pos[3], float radius);
/* decal 0: no scorch (a hit on a vehicle hull, a door/machine panel or scenery (fx_scorch_on_structure): OpenCE decals.c decal_new tests only structure + media, never objects, so nothing may hang in the air). */
void fx_impact_ex(fx_t *fx, const float pos[3], const float normal[3], int decal);
/* F-DECAL-SIZES: the same with the hole's radius in wu (0 none; level.c bullet_decal_radius: the struck material's response decal); fx_impact_ex is radius FX_DECAL_BULLET. */
void fx_impact_r(fx_t *fx, const float pos[3], const float normal[3], float decal_radius);
#define FX_DECAL_BULLET 0.035f   /* the hole without a tag size (an older weapons.bin, a response with no decal) */
#define FX_NEEDLE_DECAL 0.07f    /* the needle's scorch without a tag size */
void fx_explosion_ex(fx_t *fx, const float pos[3], float radius, int decal);
/* The blast with its scorch on the surface (F-DECAL-SURFACE, OpenCE decals.c:2273-2330 decal_new): decal_at the point the decal's ray met (level.c fx_scorch_surface),
 * decal_n the plane's normal there; decal_at NULL: no scorch. The flash, fire and smoke stay at `pos` (the blast centre). fx_explosion_ex keeps the old scorch at the centre. */
void fx_explosion_at(fx_t *fx, const float pos[3], float radius, const float decal_at[3], const float decal_n[3]);
/* A needler needle's detonation with no super combine (OpenCE `needle detonate`, fx.c fx_needle_detonate): flash, 5-8 spike debris, smoke, scorch when decal. */
void fx_needle_detonate(fx_t *fx, const float pos[3], const float normal[3], int decal);   /* normal: the surface's, for the scorch (up on the floor) */
void fx_needle_detonate_r(fx_t *fx, const float pos[3], const float normal[3], float decal_radius);   /* F-DECAL-SIZES: the scorch radius in wu, 0 none */
/* One drifting grey smoke puff of about `radius` wu (53 VF1: the smoke of a badly damaged vehicle, the cheap stand-in of OpenCE's `partial damage` effect). */
void fx_smoke_plume(fx_t *fx, const float pos[3], float radius);
/* A plasma bolt's impact (53 VF2b, the cheap stand-in of its material effects): an additive flash and a few sparks thrown off the surface along `normal`, in the bolt's colour (r g b 0..1). */
void fx_plasma_impact(fx_t *fx, const float pos[3], const float normal[3], float r, float g, float b);
/* One plasma-burn scorch on a hit surface. radius is half-size in wu. */
void fx_decal(fx_t *fx, const float pos[3], const float normal[3], float radius);
/* F-DECAL-CENTRE: a blast's scorch is fitted (level.c) before it is placed, so its rotation is drawn first (fx_decal_angle, the same random draw fx_decal makes) and
 * handed in; fx_blast_decal_radius is the scorch half size fx_explosion_at gives a blast of `radius`. */
float fx_decal_angle(fx_t *fx);
float fx_blast_decal_radius(float radius);
void fx_decal_rot(fx_t *fx, const float pos[3], const float normal[3], float radius, float rot);
/* VERBOSE diagnostics only (level.c decal_dist_row, set while the verbose overlay is on): called with every new decal's point and normal. NULL: nothing. */
extern void (*fx_decal_hook)(const float pos[3], const float normal[3], int blood);
/* A body hit's blood (GP_EVENT_BODY_IMPACT, the struck material's response effect: weapons.bin wpn_spatter_t). rgb 0..1 the species colour.
 * Bursts: `bursts` short mists of radius burst_radius at the hit; trails: `trails` drops thrown along `dir` at trail_speed, falling, trail_life s.
 * Every particle takes a pool slot, so they count toward the PARTICLES cap (fx_set_cap); trails are held to cap / 8 so one hit never fills the pool. */
void fx_blood_spatter(fx_t *fx, const float pos[3], const float dir[3], const float rgb[3], unsigned bursts, float burst_radius,
                      unsigned trails, float trail_radius, float trail_speed, float trail_life);
/* A blood splat on the structure: the same ring, cap, life and decay as fx_decal (one pool for every decal), tinted rgb 0..1. */
void fx_blood_decal(fx_t *fx, const float pos[3], const float normal[3], float radius, const float rgb[3]);
/* Halo CE PC flamethrower char decal (impact flame thrower char, life=100s, decay=20s, double multiply). */
void fx_flame_decal_rot(fx_t *fx, const float pos[3], const float normal[3], float radius, float rot);

/* bitmaps.pak tag of a sheet, and the sprite rectangle (u0, v0, u1, v1) of a variant inside it. */
uint32_t fx_sheet_tag(unsigned sheet);
/* The sheets are per map tags (the index of the same particle bitmap differs between maps): level.c resolves them by path at load. */
void fx_set_sheet_tag(unsigned sheet, uint32_t tag);
void fx_sprite_uv(unsigned sheet, unsigned variant, float uv[4]);
/* 0..1 fade for drawing: 1 at birth, 0 at death. */
float fx_fade(const fx_particle_t *p);
float fx_size(const fx_particle_t *p);

/* One data-driven sprite particle: bitmaps.pak `tag`, bitmap data index `bitmap`, sprite rectangle uv, flags FX_ADDITIVE / FX_FP.
 * level.c draw_fx draws tag != 0 particles from that tag (header cache per tag, bitmap and blend). Returns the particle to tune, or NULL when the pool is full
 * (the sprite is then not made). */
fx_particle_t *fx_spawn_sprite(fx_t *fx, uint32_t tag, unsigned bitmap, const float uv[4], unsigned flags, const float pos[3], float life,
                               float size0, float size1);

/* ---- Attachment emitters (CE fidelity plan Phase B1, docs/archive/campaign/CAMPAIGN_PRESENTATION.md "Attachment emitters") ----
 * OpenCE objects.c attachments_new :3272-3370 makes, for every placed object, one particle system per `pctl` attachment
 * (particle_systems.c particle_system_new_attached :441-517) and one looping effect per `effe` attachment (effects.c effect_new_looping
 * :951-1016). tools/assets/export_attachments.py flattens both into the DCAT file bsp/<name>.att (layout below, little endian, every table
 * 4 byte aligned); fx_emitters_parse maps it, level.c places an fx_emitter_t on each owner object and calls fx_emitter_update for the
 * nearest visible ones (PARTICLES tier). Particles go into the ordinary pool as data-driven sprites (tag != 0, emitter_type != 0). */
#define FX_ATT_MAGIC 0x54414344u   /* 'DCAT' */
#define FX_ATT_VERSION 2   /* v2: the effect parts of every event (FX_ATT_PARTS) and the scripted instances (owner_kind 2 / 3) */
enum { FX_ATT_SPRITES, FX_ATT_SEQS, FX_ATT_KEYS, FX_ATT_TSTATES, FX_ATT_GENS, FX_ATT_EVENTS, FX_ATT_EFFECTS, FX_ATT_INSTS, FX_ATT_LOCS,
       FX_ATT_POINTS, FX_ATT_FUNCS, FX_ATT_PARTS, FX_ATT_SECTIONS };
enum { FX_EMIT_TYPES = 4,        /* pctl types per system the runtime keeps (a10/a30 use 1) */
       FX_EMIT_EVENT_GENS = 16,  /* effe particle blocks per event the runtime keeps (OpenCE 32, a10/a30 use at most 12) */
       FX_EMIT_PER_UPDATE = 8 }; /* effects.c MAXIMUM_EFFECT_EVENTS_PER_UPDATE */
typedef struct { uint32_t magic, version; struct { uint32_t offset, count; } section[FX_ATT_SECTIONS]; } fx_att_header_t;   /* 104 B */
typedef struct { uint32_t tag; uint8_t bitmap, pad[3]; float uv[4]; } fx_sprite_t;   /* 24 B: bitmaps.pak tag, bitmap data index, u0 v0 u1 v1 */
typedef struct { uint16_t first, count; } fx_seq_t;                                   /* a bitmap sequence: fx_sprite_t range */
#if !(defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER)
/* fx_muzzle and fx_ai_flash with a weapon's own flash sprite; NULL: the flash sheet. */
void fx_muzzle_sprite(fx_t *fx, const float pos[3], int plasma, const fx_sprite_t *sprite);
void fx_ai_flash_sprite(fx_t *fx, const float pos[3], int plasma, const fx_sprite_t *sprite);
/* fx_trail with a projectile's own smoke sprite (NULL: the smoke sheet); additive when the
   sprite's particle is. */
void fx_trail_sprite(fx_t *fx, const float pos[3], const fx_sprite_t *sprite, int additive);
#endif
/* A pctl particle state as a key of the particle's track (particle_systems.c :1250-1395): the state holds from t0 to t1, then its
 * transition blends linearly into the next key until that key's t0; the last key's t1 is the particle's death. lo/hi: the tag's random
 * bounds (durations summed at the lower and the upper bounds); one random fraction per particle picks inside every pair. */
typedef struct {
    float t0_lo, t0_hi, t1_lo, t1_hi;
    float size_lo, size_hi;        /* half extent, wu: state scale x bitmap pixels (render_sprite.c build_sprite_compute_scale) x sprite / 2 */
    float argb_lo[4], argb_hi[4];  /* `color 1` / `color 2` */
    float rot_lo, rot_hi;          /* rotation rate, rad/s */
    float anim_lo, anim_hi;        /* animation rate, sprites/s */
    float drag, grav;              /* point physics at the type radius: velocity fraction lost per second, downward wu/s^2 */
    uint16_t seq;                  /* fx_seq_t: the state's sequence (rotational: the face-on one) */
    uint8_t blend, pad;            /* 0 alpha blend, 1 add */
} fx_key_t;                        /* 84 B */
/* A pctl type state (particle_systems.c :1132-1226): duration, transition, and the type variables lerped between states. */
typedef struct {
    float dur_lo, dur_hi, trans_lo, trans_hi;
    float rate, min_count;         /* particle creation rate /s, minimum particle count */
    float scale, argb[4], anim, rot;   /* particle multipliers */
    uint8_t create, pad[3];        /* creation physics: 0 default, 1 explosion, 2 jet */
} fx_tstate_t;                     /* 56 B */
enum { FX_GEN_PART, FX_GEN_PCTL };
enum {   /* fx_gen_t.flags */
    FXG_SELF_ILLUM = 1 << 0,       /* part `self illuminated`: not multiplied by the emitter's light */
    FXG_RANDOM_ANGLE = 1 << 1,     /* effe particle `random initial angle` */
    FXG_RANDOM_FRAME = 1 << 2,     /* part `animation starts on random frame` */
    FXG_ANIM_BACK = 1 << 3,        /* part `can animate backwards` */
    FXG_ROTATIONAL = 1 << 4,       /* pctl complex sprite render mode rotational */
    FXG_TYPE_LOOP = 1 << 5,        /* pctl `type states loop` (attached systems only) */
    FXG_TYPE_BACK = 1 << 6,        /* pctl type states forward backward */
    FXG_ONCE_PER_FRAME = 1 << 7,   /* part `animate once per frame` (a 30 Hz tick here, particles.c :197-232) */
    FXG_ATTACHED = 1 << 8,         /* effe `stay attached to marker` */
    FXG_RATE_SCALES = 1 << 9, FXG_SCALE_SCALES = 1 << 10, FXG_INITIAL_SCALES = 1 << 11, FXG_MIN_SCALES = 1 << 12,
    FXG_DISABLED = 1 << 13,        /* pctl type `disabled` */
    FXG_MIRROR_U = 1 << 14, FXG_MIRROR_V = 1 << 15,   /* part random horizontal / vertical mirroring */
};
typedef struct {
    uint8_t kind, blend, location, dist;   /* FX_GEN_*; 0 alpha 1 add; effect location index; part: distribution function (effects.c :2666-2715),
                                            * pctl: the type's initial particle creation physics (0 default, 1 explosion, 2 jet) */
    uint8_t initial, n_initial, n_looping, n_final;   /* pctl initial particle count; part initial / looping / final sequence counts */
    uint16_t seq_first, key_first, key_count, tstate_first, tstate_count, pad;
    uint32_t flags;                        /* FXG_* */
    float count_lo, count_hi, drad_lo, drad_hi, vel_lo, vel_hi, cone, avel_lo, avel_hi, rad_lo, rad_hi;
    float tint_lo[4], tint_hi[4];          /* argb */
    float dir[3], offset[3];               /* effe relative direction (unit) and offset, marker space */
    float life_lo, life_hi, fade_in, fade_out, ranim_lo, ranim_hi, fps_lo, fps_hi;
    float drag_k, grav, lod_cutoff, size_k;   /* part point physics, `fade end size` pixels, sprite half extent per unit radius */
    float k[3];                            /* pctl creation constants: jet velocity, spread fraction, rotates up / explosion xy, z, intensity */
    uint32_t scale_a, scale_b;             /* effe particle `a / b scales values` bit masks (EffectParticleScalesValues, effects.c :2470-2510) */
} fx_gen_t;                                /* 192 B */
typedef struct { float skip, delay_lo, delay_hi, dur_lo, dur_hi; uint16_t gen_first, gen_count, part_first, part_count; } fx_event_t;   /* 28 B */
/* One effect part of an event (effects.c effect_generate_parts :1293-1898), made when the event's delay ends. kind FX_PART_PCTL: a particle system
 * (`effect`: its fx_effect_t; the scripted instance of owner_kind 3 that shows it) at the event's location; FX_PART_SOUND: an impulse sound (tag:
 * the snd! tag index); FX_PART_LIGHT / FX_PART_PROJ / FX_PART_OTHER: listed, made by nothing yet. fx.c hands each part to fx_emitters_t.part_fn. */
enum { FX_PART_PCTL, FX_PART_SOUND, FX_PART_LIGHT, FX_PART_PROJ, FX_PART_OTHER };
typedef struct { uint8_t kind, location; uint16_t effect; uint32_t tag, pad; } fx_part_t;   /* 12 B */
typedef struct {
    uint32_t tag;                          /* the effe / pctl tag index (reports) */
    uint8_t kind, flags;                   /* FX_GEN_PART: an effe, FX_GEN_PCTL: a particle system; effe flags */
    int8_t loop_start, loop_stop;
    uint16_t event_first, event_count, gen_first, gen_count, loc_count, pad;
} fx_effect_t;                             /* 20 B */
/* One attachment on one object. owner_kind 0: a static placement (.pl row pl_row at owner_pos, model tag owner_model); 1: every gameplay
 * vehicle of vehicles.bin type vehicle_type (a template, one fx_emitter_t per created vehicle); 2: an effect a script fires (hs effect_new at a cutscene
 * flag; no owner, an identity point per location: the caller places the emitter); 3: a particle system an effect part makes (no owner, one point);
 * 5: an attachment of a projectile tag in PROJECTILE_EMITTERS (owner_model: the proj tag index; one emitter per live projectile, level.c proj_att_update).
 *    pl_row then names the first of the tag's FX_LIGHT_ROWS points rows (its light volume, level.c draw_proj_light), 0xFFFF none. */
#define FX_LIGHT_ROWS 2   /* the points rows of one projectile light volume (owner_kind 5, pl_row); tools/assets/export_attachments.py writes them */
typedef struct {
    float owner_pos[3];
    uint32_t owner_model;
    uint16_t pl_row, effect, loc_first, func_first;
    uint8_t owner_kind, vehicle_type, func_count, template_ord;   /* template_ord (owner_kind 4): 1..15 the object tag's place among the tags with emitters that share this model, 0 the only one (#96) */
    int8_t function, function_b;           /* primary / secondary scale function: -1 none, 0..3 the object's a..d out */
    uint16_t attachment;                   /* index in the object tag's attachments block */
    uint8_t in_mode[4];                    /* incoming a..d: 0 the constant below, else a device function (objfunc_device_input mode) */
    float in_const[4];                     /* the object's own incoming value at rest (export_dynamic_lights.py incoming) */
} fx_inst_def_t;                           /* 52 B */
typedef struct { uint16_t point_first, point_count; } fx_loc_t;   /* an effect location: the owner model's markers of that name */
typedef struct { float pos[3], fwd[3], left[3], up[3]; } fx_point_t;   /* a marker at rest pose, model space (48 B) */

typedef struct { float time_left, length, carry; int8_t state, trans; uint8_t forward, pad; uint16_t live, pad2; } fx_emit_type_t;   /* pctl type */
typedef struct fx_emitter {
    float pos[3], r[9];                    /* owner world transform (row-major r: world = pos + r x local), set by level.c */
    float light[3];                        /* particles.c :959-985 light_particle at the emitter (level.c), white until set */
    float scale_a, scale_b;                /* function values (object_get_function_value), 1 without a function */
    float event_time, event_duration, last_fraction;   /* effe */
    float rate_scale;                      /* PARTICLES tier: creation rate / count multiplier */
    fx_emit_type_t type[FX_EMIT_TYPES];   /* pctl: per particle type, its state machine and live particle count */
    uint16_t def;                          /* fx_inst_def_t index */
    int8_t event;                          /* effe current event, -1 none */
    uint8_t flags;                         /* FXE_* */
    uint8_t counts[FX_EMIT_EVENT_GENS];    /* effe particle counts of the current event */
} fx_emitter_t;
enum { FXE_IN_DURATION = 1, FXE_STOPPED = 2, FXE_STOPPING = 4, FXE_STARTED = 8, FXE_ACTIVE = 16 };

typedef struct fx_emitters {
    const fx_sprite_t *sprites; const fx_seq_t *seqs; const fx_key_t *keys; const fx_tstate_t *tstates; const fx_gen_t *gens;
    const fx_event_t *events; const fx_effect_t *effects; const fx_inst_def_t *insts; const fx_loc_t *locs; const fx_point_t *points;
    const uint8_t *funcs;                  /* 64 B object function records (src/objfunc.h objfunc_def_read) */
    const fx_part_t *parts;
    /* Effect parts (set by the caller after fx_emitters_parse, kept by a reparse): called once per part of an event whose delay ended, with the
     * emitter that made it and the world position / rotation of the event's location. NULL: parts are not made (the B1 attachments). */
    void (*part_fn)(void *user, const fx_emitter_t *em, const fx_part_t *part, const float pos[3], const float r[9]);
    void *part_user;
    uint32_t count[FX_ATT_SECTIONS];
    fx_emitter_t *emitter;                 /* runtime emitters (level.c owns the array) */
    uint32_t emitter_count;
} fx_emitters_t;

/* Map a DCAT blob already in memory (the tables point into it). 0 ok, negative: bad magic, version, size or index (*e zeroed). */
int fx_emitters_parse(fx_emitters_t *e, const uint8_t *data, uint32_t size);
/* Attach the tables to the pool (particles already made by emitters die: their generator may change) or detach (e NULL). */
void fx_emitters_bind(fx_t *fx, fx_emitters_t *e);
/* A fresh runtime emitter for instance def (effect_new_looping / particle_system_initialize, after the owner transform is set). */
void fx_emitter_start(fx_t *fx, fx_emitter_t *em, unsigned def);
/* One update: OpenCE particle_system_update / effect_update for this emitter. active: the object's function is active (0 stops it). */
void fx_emitter_update(fx_t *fx, fx_emitter_t *em, unsigned index, float dt, int active);
/* The marker frame of a flight, row-major like fx_emitter_t.r: column 0 (forward) along fwd, column 1 (left) and column 2 (up) make a right-handed
 * frame with Z up. fwd need not be unit length. A zero vector gives the identity. A flight straight up or down takes its left from X. */
void fx_frame_from_forward(const float fwd[3], float r[9]);
/* A one-shot emitter (scripted effect / part system) has finished: the effect ran its last event, or the particle system's every type ended and its
 * particles died (particle_system_update :1085-1425 deletes it then). A looping attachment never is. */
int fx_emitter_done(const fx_t *fx, const fx_emitter_t *em);
/* OpenCE render_particles.c :321 `fade end size` lod cutoff (pixels) of an emitter particle; 0 for every other particle. */
float fx_particle_lod_cutoff(const fx_t *fx, const fx_particle_t *p);

#endif
