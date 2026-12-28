/* Halo CE PC flamethrower stream physics, particles, burn DoT, heat, and dynamic light.
 * Standalone, pointer-free, zero-malloc runtime module for host and Dreamcast SH-4.
 * Retail tag numbers come from assets_build/pc_specs/flamethrower.json (pc_flamethrower.py).
 * Coordinates use Halo world units (Z up, 1 wu = 3.048 m); vector maths uses SH4ZAM. */
#ifndef PC_FLAME_H
#define PC_FLAME_H

#include <stdint.h>

/* ---- Retail PC flamethrower tag constants (weapons\flamethrower\flamethrower) ---- */
#define PC_FLAME_MAG_INITIAL 300
#define PC_FLAME_MAG_LOADED 100
#define PC_FLAME_MAG_RESERVE_MAX 600
#define PC_FLAME_AMMO_PICKUP 100
#define PC_FLAME_RELOAD_TIME 3.4f

#define PC_FLAME_ROF 12.0f
#define PC_FLAME_ROUNDS_PER_SHOT 2
#define PC_FLAME_PROJ_PER_SHOT 2
#define PC_FLAME_HEAT_PER_ROUND 0.072f
#define PC_FLAME_ERR_LO_RAD 0.034907f
#define PC_FLAME_ERR_HI_RAD 0.139626f

#define PC_FLAME_HEAT_RECOVERY 0.30f
#define PC_FLAME_HEAT_OVERHEAT 1.00f
#define PC_FLAME_HEAT_LOSS_RATE 0.44f

#define PC_FLAME_PROJ_SPEED_WU_S 3.6f
#define PC_FLAME_PROJ_MAX_RANGE 16.0f
#define PC_FLAME_PROJ_RADIUS 0.50f
#define PC_FLAME_PROJ_TIMER_LO 1.30f
#define PC_FLAME_PROJ_TIMER_HI 8.00f

#define PC_FLAME_DMG_IMPACT_MIN 18.0f
#define PC_FLAME_DMG_IMPACT_LO 20.0f
#define PC_FLAME_DMG_IMPACT_HI 23.0f
#define PC_FLAME_DMG_IMPACT_RADIUS 0.50f
#define PC_FLAME_DMG_EXPLOSION_MIN 10.0f
#define PC_FLAME_DMG_EXPLOSION_LO 12.0f
#define PC_FLAME_DMG_EXPLOSION_HI 13.0f
#define PC_FLAME_DMG_MELEE_MIN 60.0f
#define PC_FLAME_DMG_MELEE_LO 70.0f
#define PC_FLAME_DMG_MELEE_HI 80.0f

/* Derived OpenCE pctl / pphy constants (defoliant, defoliant2, fp_defoliant2, fp_defoliant3). */
#define PC_FLAME_JET_SPEED_TP 5.50f
#define PC_FLAME_JET_SPEED_FP 5.333333f
#define PC_FLAME_JET_SPEED_FP_CORE 3.333333f
#define PC_FLAME_DRAG_FUEL 1.1959f
#define PC_FLAME_DRAG_FIRE 0.7806f
#define PC_FLAME_DRAG_SMOKE 0.2676f
#define PC_FLAME_SURFACE_FRICTION 0.10f
#define PC_FLAME_WALL_OFFSET 0.005f
#define PC_FLAME_MAX_COLLISIONS 3

/* Retail Halo CE/PC 4:3 viewmodel focal length: 320 / (tan(70 deg / 2) * 0.85) = 537.656 px (61.52 deg H-FOV).
 * Clamping DCE's 60 deg Balanced focal to <= this value during FP flamethrower draw prevents right-edge clipping of "100". */
#define PC_FLAME_VM_FOCAL_4X3 537.65576f

/* Retail burning dynamic light (weapons\flamethrower\effects\burning ligh) and char decal radius bounds. */
#define PC_FLAME_LIGHT_COLOR_R 1.0000f
#define PC_FLAME_LIGHT_COLOR_G 0.7961f
#define PC_FLAME_LIGHT_COLOR_B 0.1765f
#define PC_FLAME_SCORCH_RADIUS_LO 0.15f
#define PC_FLAME_SCORCH_RADIUS_HI 0.30f

/* Sprite counts in bitmap 0 of each flamethrower sheet (identical across all 6 retail PC maps). */
#define PC_FLAME_CLOUD_BM0_SPRITES 49u
#define PC_FLAME_WISP_SPRITES 9u
#define PC_FLAME_VENT_SPRITES 12u

/* HUD cutoffs and reticle sequence (weapons\flamethrower\flame thrower wphi). */
#define PC_FLAME_HUD_TOTAL_CUTOFF 100
#define PC_FLAME_HUD_LOADED_CUTOFF 20
#define PC_FLAME_HUD_HEAT_CUTOFF 60
#define PC_FLAME_HUD_RETICLE_SEQ 10

/* Material types that quench flame into steam (weapon.h WPN_MAT_* indices). */
#define PC_FLAME_MAT_SNOW 3u
#define PC_FLAME_MAT_WATER 28u
#define PC_FLAME_MAT_ICE 31u
#define PC_FLAME_MAT_NONE 255u

/* Static pool dimensions (fixed memory, zero malloc per frame). */
#define PC_FLAME_MAX_PARTICLES 96u
#define PC_FLAME_MAX_ACTORS 34u
#define PC_FLAME_PLAYER_SLOT 32u
#define PC_FLAME_MAX_SCORCHES 8u
#define PC_FLAME_CLOUD_FRAMES 49u

/* Continuous burn DoT parameters (effe burning + proj flame detonation). */
#define PC_FLAME_BURN_DURATION_S 3.5f
#define PC_FLAME_BURN_MAX_TIME_S 5.0f
#define PC_FLAME_BURN_TICK_S 0.25f
#define PC_FLAME_BURN_TICK_DMG 3.25f
#define PC_FLAME_BURN_BURNOUT_DMG 11.5f
#define PC_FLAME_BURN_MAX_STACK 2.0f

enum {
    PC_FLAME_KIND_STREAM = 0,
    PC_FLAME_KIND_CLING = 1,
    PC_FLAME_KIND_BURN = 2,
    PC_FLAME_KIND_STEAM = 3,
    PC_FLAME_KIND_VENT = 4
};

enum {
    PC_FLAME_SHEET_CLOUD_FIRE = 0, /* weapons\flamethrower\bitmaps\cloud fire (ARGB4444, SRCALPHA/ONE) */
    PC_FLAME_SHEET_SMOKE_WISP = 1, /* effects\particles\air\bitmaps\smoke warthog gun (soft wisp, alpha blend) */
    PC_FLAME_SHEET_VENT = 2,       /* effects\particles\energy\bitmaps\smoke white c generic (FX_SHEET_VENT, add) */
    PC_FLAME_SHEET_FLASH = 3       /* effects\particles\flash\bitmaps\flash h generic muzzle (FX_SHEET_FLASH, add) */
};

enum {
    PC_FLAME_STAGE_IGNITE = 0,
    PC_FLAME_STAGE_CORE = 1,
    PC_FLAME_STAGE_ROAR = 2,
    PC_FLAME_STAGE_ORANGE = 3,
    PC_FLAME_STAGE_SMOKE = 4
};

enum {
    PC_FLAME_PFLAG_LIVE = 1u << 0,
    PC_FLAME_PFLAG_FIRST_PERSON = 1u << 1,
    PC_FLAME_PFLAG_DIE_ON_GROUND = 1u << 2,
    PC_FLAME_PFLAG_CLINGING = 1u << 3,
    PC_FLAME_PFLAG_HAS_SMOKE = 1u << 4
};

enum {
    PC_FLAME_HEAT_EV_NONE = 0u,
    PC_FLAME_HEAT_EV_OVERHEAT_START = 1u << 0,
    PC_FLAME_HEAT_EV_VENTING = 1u << 1,
    PC_FLAME_HEAT_EV_RECOVERED = 1u << 2
};

enum {
    PC_FLAME_STEP_EV_NONE = 0u,
    PC_FLAME_STEP_EV_WALL_HIT = 1u << 0,
    PC_FLAME_STEP_EV_QUENCH = 1u << 1
};

/* Structure BSP collision result (mirrors src/collision.h coll_trace_t). */
typedef struct {
    float fraction;
    float normal[3];
    uint8_t material;
    uint8_t pad[3];
} pc_flame_hit_t;

/* Callback matching coll_trace_structure(a, b, radius, &hit). Returns 1 on hit before b. */
typedef int (*pc_flame_ray_fn)(const float a[3],
                               const float b[3],
                               float radius,
                               pc_flame_hit_t *hit,
                               void *user);

/* One nozzle, wall-cling, actor-burn, or steam particle in the static pool. */
typedef struct {
    float pos[3];
    float vel[3];
    float normal[3];
    float age;
    float life;
    float rot;
    float frame;
    float base_scale;
    float cling_time;
    uint8_t kind;
    uint8_t flags;
    uint8_t frac;
    uint8_t cfrac;
} pc_flame_particle_t;

/* Evaluated billboard state ready for PVR / fx draw submission. */
typedef struct {
    float pos[3];
    float half_size;
    float rot;
    float rgb[3];
    float alpha;
    uint8_t additive;
    uint8_t first_person;
    uint8_t kind;
    uint8_t stage;
    uint8_t sprite_frame;
    uint8_t sheet;
    uint8_t pad[2];
} pc_flame_quad_t;

/* Pilot flame glow state at the weapon's pilot marker. */
typedef struct {
    float pos[3];
    float rgb[3];
    float radius;
    float alpha;
    float phase;
    uint8_t active;
    uint8_t pad[3];
} pc_flame_pilot_t;

/* Per-actor continuous burn / ignition DoT slot. */
typedef struct {
    float pos[3];
    float time_left;
    float tick_accum;
    float smoke_accum;
    float intensity;
    int16_t attacker;
    uint8_t active;
    uint8_t burnout_pending;
} pc_flame_burn_t;

/* Emitted burn tick or burnout detonation event for gameplay damage application. */
typedef struct {
    float pos[3];
    float damage;
    uint16_t actor_slot;
    int16_t attacker;
    uint8_t is_burnout;
    uint8_t pad[3];
} pc_flame_burn_event_t;

/* Recorded wall/floor scorch event (for level.c fx_decal char placement). */
typedef struct {
    float pos[3];
    float normal[3];
    float radius;
} pc_flame_scorch_t;

/* Weapon heat and overheat state tracker (matches PC weap heat fields). */
typedef struct {
    float heat;
    float vent_accum;
    uint8_t overheated;
    uint8_t pad[3];
} pc_flame_heat_t;

/* Dynamic warm orange point light output (compatible with dynlight_frame_light_t). */
typedef struct {
    float pos[3];
    float rgb[3];
    float radius;
    float intensity;
    uint8_t active;
    uint8_t pad[3];
} pc_flame_light_t;

/* Whole flamethrower FX & physics runtime state (fixed-size, pointer-free). */
typedef struct {
    pc_flame_particle_t particles[PC_FLAME_MAX_PARTICLES];
    pc_flame_burn_t burns[PC_FLAME_MAX_ACTORS];
    pc_flame_scorch_t scorches[PC_FLAME_MAX_SCORCHES];
    pc_flame_pilot_t pilot;
    pc_flame_heat_t heat;
    float clock_s;
    float stream_accum;
    uint32_t rng;
    uint16_t next_slot;
    uint16_t cap;
    uint8_t scorch_count;
    uint8_t firing_active;
    uint8_t pad[2];
} pc_flame_system_t;

/* Initialize/reset the system with full particle cap (zeroes everything via dce_memset). */
void pc_flame_init(pc_flame_system_t *sys);

/* Set active particle pool cap (clamped to 1..PC_FLAME_MAX_PARTICLES); extra live slots die. */
void pc_flame_set_cap(pc_flame_system_t *sys, unsigned cap);

/* Count currently live particles in the pool. */
unsigned pc_flame_live_count(const pc_flame_system_t *sys);

/* Exact constant-drag advance for a 3D point/velocity using KOSMOS Maths ksma_expf + SH4ZAM. */
void pc_flame_advance_drag(float pos[3], float vel[3], float drag, float dt);

/* Project velocity to slide along surface normal with friction (SH4ZAM dot/fma/norm). */
void pc_flame_slide_velocity(float vel[3], const float normal[3], float surface_friction);

/* Emit continuous nozzle flame stream particles while trigger is held.
 * first_person: 1 uses FP jet speeds & spread (fp_defoliant2/3), 0 uses TP (defoliant/2).
 * inherited_vel may be NULL (zero carrier velocity). Returns count of particles spawned. */
unsigned pc_flame_emit_stream(pc_flame_system_t *sys,
                              const float muzzle_pos[3],
                              const float muzzle_dir[3],
                              const float inherited_vel[3],
                              float dt,
                              int first_person);

/* Emit one discrete nozzle burst (e.g. per trigger shot event, 12 Hz). */
unsigned pc_flame_emit_shot(pc_flame_system_t *sys,
                            const float muzzle_pos[3],
                            const float muzzle_dir[3],
                            const float inherited_vel[3],
                            int first_person);

/* Emit overheat vent steam puffs (effe flamethrower_overheated, compact additive vent wisps). */
unsigned pc_flame_emit_overheat_steam(pc_flame_system_t *sys,
                                      const float vent_pos[3],
                                      const float vent_dir[3]);

/* Emit overheat vent steam from both FP vent markers (steam vent01 r=0.02..0.0325, steam vent02 r=0.0325..0.0625). */
unsigned pc_flame_emit_overheat_vents(pc_flame_system_t *sys,
                                      const float vent01_pos[3],
                                      const float vent02_pos[3],
                                      const float vent_dir[3]);

/* Update pilot flame glow at the pilot marker. active: 1 when ready, loaded, and not overheated. */
void pc_flame_update_pilot(pc_flame_system_t *sys,
                           const float pilot_pos[3],
                           int active,
                           float dt);

/* Step weapon heat buildup, cooling, overheat lock, and vent cadence.
 * fired_shots: number of trigger shots fired this step (0 when idle).
 * Returns PC_FLAME_HEAT_EV_* bitmask. */
unsigned pc_flame_heat_step(pc_flame_heat_t *h, unsigned fired_shots, float dt);

/* Synchronize heat/overheat tracker to authoritative weapon.c state while preserving 12 Hz vent cadence. */
unsigned pc_flame_sync_heat(pc_flame_heat_t *h,
                            float weapon_heat,
                            int weapon_overheated,
                            float dt);

/* Compute retail weapon function c_out for ft heat_display UV animation (weap.functions[2] flags=5 invert). */
float pc_flame_heat_gauge_cout(float heat);

/* Query whether heat state currently allows trigger firing. */
int pc_flame_heat_can_fire(const pc_flame_heat_t *h);

/* Look up exact retail PC sprite UV rectangle (u0, v0, u1, v1) for a PC_FLAME_SHEET_* and frame. */
void pc_flame_sprite_uv(uint8_t sheet, uint8_t frame, float uv[4]);

/* Advance all live flame particles with drag, buoyancy, and BSP collision + wall-slide.
 * ray_fn may be NULL (free-flight without structure collision).
 * Returns PC_FLAME_STEP_EV_* bitmask (wall hits / water quench). */
unsigned pc_flame_step_particles(pc_flame_system_t *sys,
                                 float dt,
                                 pc_flame_ray_fn ray_fn,
                                 void *ray_user);

/* Drain queued structure scorch hits from the last step into out (returns count copied). */
unsigned pc_flame_drain_scorches(pc_flame_system_t *sys,
                                 pc_flame_scorch_t *out,
                                 unsigned max_out);

/* Ignite or refresh continuous burn DoT on actor_slot (0..PC_FLAME_MAX_ACTORS - 1). */
void pc_flame_ignite_actor(pc_flame_system_t *sys,
                           unsigned actor_slot,
                           int attacker_slot,
                           const float pos[3],
                           float intensity);

/* Update a burning actor's world position (call each frame while actor moves). */
void pc_flame_burn_set_pos(pc_flame_system_t *sys,
                           unsigned actor_slot,
                           const float pos[3]);

/* Extinguish an actor slot immediately (death, respawn, water immersion). */
void pc_flame_extinguish_actor(pc_flame_system_t *sys, unsigned actor_slot);

/* Return 1 if actor_slot is currently burning. */
int pc_flame_actor_is_burning(const pc_flame_system_t *sys, unsigned actor_slot);

/* Advance all burning actor DoT timers, spawn burn fire/smoke, and output damage events.
 * Returns number of events written to out_events (up to max_events). */
unsigned pc_flame_step_burns(pc_flame_system_t *sys,
                             float dt,
                             pc_flame_burn_event_t *out_events,
                             unsigned max_events);

/* Evaluate a live particle into billboard render parameters (returns 1 if visible, 0 skip). */
int pc_flame_eval_quad(const pc_flame_particle_t *p, pc_flame_quad_t *out);

/* Compute the flickering warm orange dynamic point light for active flames and burns.
 * Returns 1 when light is active (out->radius > 0), 0 when inactive. */
int pc_flame_eval_light(const pc_flame_system_t *sys, pc_flame_light_t *out);

#endif
