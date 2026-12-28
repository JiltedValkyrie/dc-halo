/* Halo CE Retail PC Fuel Rod Gun (weapons\plasma_cannon\plasma_cannon): standalone projectile,
 * neon-green plasma FX, dynamic light, battery/heat state, and bot ballistic aim module.
 * Constants match PC retail cache tags (tools/assets/pc_fuelrod.py -> fuelrod.json) and OpenCE.
 * Pure C11 with SH4ZAM + KOSMOS Maths + dce_mem (no KOS/PVR calls, zero per-frame malloc). */
#ifndef PC_FUELROD_H
#define PC_FUELROD_H

#include <stdint.h>

/* ---- Fixed pool sizes (static/caller-owned, zero malloc) ---- */
#define PC_FRG_MAX_PROJS 16u
#define PC_FRG_TRAIL_POINTS 6u
#define PC_FRG_MAX_PUFFS 64u
#define PC_FRG_MAX_BLASTS 8u
#define PC_FRG_MAX_LIGHTS 12u

/* ---- Timing ---- */
#define PC_FRG_TICKS_PER_SEC 30.0f
#define PC_FRG_TICK_DT (1.0f / 30.0f)

/* ---- PC retail weapon / battery / heat / trigger constants ---- */
#define PC_FRG_ROF_INITIAL 2.2f
#define PC_FRG_ROF_FINAL 2.2f
#define PC_FRG_COOLDOWN_TICKS 14u
#define PC_FRG_HEAT_PER_ROUND 0.30f
#define PC_FRG_AGE_PER_ROUND 0.036f
#define PC_FRG_HEAT_OVERHEAT 1.0f
#define PC_FRG_HEAT_RECOVERY 0.30f
#define PC_FRG_HEAT_LOSS_PER_SEC 0.18f
#define PC_FRG_HEAT_DISPLAY_MIN 0.10f
#define PC_FRG_ERROR_LO_RAD 0.0f
#define PC_FRG_ERROR_HI_RAD 0.1308997f
#define PC_FRG_ERROR_ACCEL_TICK 0.33333334f
#define PC_FRG_ERROR_DECEL_TICK 0.03333334f
#define PC_FRG_MAX_SHOTS 28u
#define PC_FRG_HUD_HEAT_CUTOFF_PCT 75u
#define PC_FRG_HUD_AGE_CUTOFF_PCT 10u
#define PC_FRG_PICKUP_MSG_INDEX 46u
#define PC_FRG_ITMC_RESPAWN_S 120u
#define PC_FRG_CAMO_DING 0.65f
#define PC_FRG_CAMO_REGROWTH 0.015f

/* ---- PC retail projectile kinematics (weapons\plasma_cannon\plasma_cannon.proj) ---- */
#define PC_FRG_GLOBAL_GRAVITY 0.0035651792f
#define PC_FRG_V0_TICK 0.53333336f
#define PC_FRG_VF_TICK 0.33333334f
#define PC_FRG_V0_WU_S 16.0f
#define PC_FRG_VF_WU_S 10.0f
#define PC_FRG_AIR_GRAV_SCALE 1.1f
#define PC_FRG_WATER_GRAV_SCALE 0.4f
#define PC_FRG_GRAV_TICK2 0.00392169712f
#define PC_FRG_WATER_GRAV_TICK2 0.00142607168f
#define PC_FRG_AIR_RANGE_HI 120.0f
#define PC_FRG_WATER_RANGE_HI 10.0f
#define PC_FRG_DECEL_TICK2 0.0007222223f
#define PC_FRG_WATER_DECEL_TICK2 0.0086666675f
#define PC_FRG_BOUNDING_RADIUS 0.25f
#define PC_FRG_COLLISION_RADIUS 0.0f
#define PC_FRG_MAX_LIFE_TICKS 300u

/* ---- PC retail damage, shock wave, shake, rumble & decal constants (jpt!, deca) ---- */
#define PC_FRG_BLAST_FALLOFF_WU 0.5f
#define PC_FRG_BLAST_CUTOFF_WU 2.0f
#define PC_FRG_BLAST_DMG_MIN 60.0f
#define PC_FRG_BLAST_DMG_LO 85.0f
#define PC_FRG_BLAST_DMG_HI 90.0f
#define PC_FRG_BLAST_ACCEL 4.0f
#define PC_FRG_IMPACT_DMG_MIN 20.0f
#define PC_FRG_IMPACT_DMG_LO 28.0f
#define PC_FRG_IMPACT_DMG_HI 30.0f
#define PC_FRG_SHOCK_RADIUS_LO 3.5f
#define PC_FRG_SHOCK_RADIUS_HI 8.0f
#define PC_FRG_SHOCK_SHAKE_S 1.50f
#define PC_FRG_SHOCK_SHAKE_TRANS 0.10f
#define PC_FRG_MELEE_DMG_MIN 40.0f
#define PC_FRG_MELEE_DMG_LO 50.0f
#define PC_FRG_MELEE_DMG_HI 60.0f
#define PC_FRG_FIRE_SHAKE_S 0.50f
#define PC_FRG_FIRE_SHAKE_TRANS 0.010f
#define PC_FRG_FIRE_SHAKE_ROT 0.0087266f
#define PC_FRG_FIRE_VIB_LO_F 0.40f
#define PC_FRG_FIRE_VIB_LO_S 0.30f
#define PC_FRG_FIRE_VIB_HI_F 1.00f
#define PC_FRG_FIRE_VIB_HI_S 0.25f
#define PC_FRG_BLAST_VIB_LO_F 1.00f
#define PC_FRG_BLAST_VIB_LO_S 1.00f
#define PC_FRG_BLAST_VIB_HI_F 0.50f
#define PC_FRG_BLAST_VIB_HI_S 0.50f
#define PC_FRG_BLAST_DECAL_WU 0.80f

/* ---- PC retail visual / lighting palette (ligh, cont, mgs2, pctl, effe) ---- */
#define PC_FRG_ROD_LIGHT_R 0.618f
#define PC_FRG_ROD_LIGHT_G 0.998f
#define PC_FRG_ROD_LIGHT_B 0.478f
#define PC_FRG_ROD_LIGHT_RADIUS 1.0f
#define PC_FRG_BLAST_LIGHT_R 0.141f
#define PC_FRG_BLAST_LIGHT_G 1.000f
#define PC_FRG_BLAST_LIGHT_B 0.120f
#define PC_FRG_BLAST_LIGHT_RADIUS 8.0f
#define PC_FRG_BLAST_FLASH_LIFE 0.24f
#define PC_FRG_BLAST_LIGHT_LIFE 0.85f
#define PC_FRG_BOLT_CORE_WU 0.085f
#define PC_FRG_BOLT_RGB 0x52ff4au
#define PC_FRG_TRAIL_RGB 0x00ff30u
#define PC_FRG_TRAIL_WIDTH_WU 0.15f
#define PC_FRG_MUZZLE_FLASH_R0 0.036f
#define PC_FRG_MUZZLE_FLASH_R1 0.062f
#define PC_FRG_TRAIL_STEP_TICKS 1u
#define PC_FRG_PUFF_STEP_TICKS 2u

/* ---- Material indices with special PC projectile/damage responses ---- */
#define PC_FRG_MAT_ENGINEER_FF 18u
#define PC_FRG_MAT_FLOOD_COMBAT 19u
#define PC_FRG_MAT_FLOOD_CARRIER 20u
#define PC_FRG_MAT_WATER 28u
#define PC_FRG_MAT_LEAVES 29u
#define PC_FRG_MAT_HUNTER_SHIELD 32u

/* ---- Bot AI combat range & pacing constants ---- */
#define PC_FRG_BOT_MIN_SAFE_WU 4.5f
#define PC_FRG_BOT_PREF_MIN_WU 5.5f
#define PC_FRG_BOT_OPTIMAL_WU 14.0f
#define PC_FRG_BOT_MAX_RANGE_WU 38.0f
#define PC_FRG_BOT_OVERHEAT_GUARD 0.72f
#define PC_FRG_BOT_MAX_PITCH_RAD 1.2217305f

enum {
    PC_FRG_EV_NONE = 0u,
    PC_FRG_EV_FIRE = 1u << 0,
    PC_FRG_EV_OVERHEAT = 1u << 1,
    PC_FRG_EV_DRY = 1u << 2,
    PC_FRG_EV_VENT_PUFF = 1u << 3,
    PC_FRG_EV_COOLED = 1u << 4
};

enum {
    PC_FRG_PUFF_TRAIL = 0u,
    PC_FRG_PUFF_FIRE = 1u,
    PC_FRG_PUFF_SMOKE = 2u,
    PC_FRG_PUFF_VENT = 3u,
    PC_FRG_PUFF_MUZZLE = 4u
};

enum {
    PC_FRG_RESP_DETONATE = 0u,
    PC_FRG_RESP_OVERPENETRATE = 1u,
    PC_FRG_RESP_REFLECT = 2u
};

/* Weapon battery / heat / overheat / trigger state (pointer-free, checkpoint-safe). */
typedef struct {
    float heat;
    float age;
    float error;
    float cooldown;
    float vent_timer;
    uint8_t overheated;
    uint8_t trigger_locked;
    uint8_t shots_fired;
    uint8_t pad;
} pc_frg_state_t;

/* Ray collision hit returned by caller's structure/actor/vehicle trace callback.
 * Caller receives `owner` pre-populated (-1 local player, >=0 actor slot) to ignore shooter. */
typedef struct {
    float fraction;
    float pos[3];
    float normal[3];
    int32_t target_id;
    int16_t owner;
    uint16_t material;
    uint8_t hit_water;
    uint8_t hit_vehicle;
    uint8_t pad[2];
} pc_frg_hit_t;

/* Callback: trace segment a -> b. Return non-zero if hit (filling *hit). */
typedef int (*pc_frg_ray_fn)(void *user, const float a[3], const float b[3], pc_frg_hit_t *hit);

/* Callback: invoked when a fuel rod detonates (for AoE damage, decals, shake, SFX). */
typedef void (*pc_frg_detonate_cb_fn)(void *user, const float pos[3], const float normal[3],
                                      int32_t direct_target, int16_t owner, int8_t team);

/* One active flying neon-green plasma fuel rod projectile. */
typedef struct {
    float pos[3];
    float vel[3];
    float dir[3];
    float trail[PC_FRG_TRAIL_POINTS][3];
    float odometer;
    float speed;
    float roll;
    uint32_t spawn_tick;
    uint32_t last_trail_tick;
    uint32_t last_puff_tick;
    uint16_t age_ticks;
    int16_t owner;
    int8_t team;
    uint8_t trail_count;
    uint8_t underwater;
    uint8_t active;
} pc_frg_proj_t;

/* One glowing plasma trail, detonation fireball, energy cloud, vent, or muzzle puff (64 B). */
typedef struct {
    float pos[3];
    float vel[3];
    float age;
    float life;
    float size0;
    float size1;
    float alpha;
    float rot;
    float spin;
    float lift;
    float drag;
    uint8_t kind;
    uint8_t additive;
    uint8_t active;
    uint8_t pad;
} pc_frg_puff_t;

/* One active neon-green plasma detonation flash + point light. */
typedef struct {
    float pos[3];
    float normal[3];
    float age;
    float flash_life;
    float light_life;
    float core_r0;
    float core_r1;
    float light_radius;
    uint8_t active;
    uint8_t pad[3];
} pc_frg_blast_t;

/* Evaluated render sample for one puff (sprite billboard). */
typedef struct {
    float size;
    float alpha;
    float rgb[3];
    float rot;
    uint8_t additive;
    uint8_t kind;
    uint8_t pad[2];
} pc_frg_puff_sample_t;

/* Evaluated render sample for one detonation (core flash + light). */
typedef struct {
    float flash_radius;
    float flash_alpha;
    float light_intensity;
    float light_radius;
} pc_frg_blast_sample_t;

/* Dynamic green point light output (unscaled base rgb + separate intensity). */
typedef struct {
    float pos[3];
    float rgb[3];
    float radius;
    float intensity;
    uint8_t is_blast;
    uint8_t pad[3];
} pc_frg_light_t;

/* Bot AI ballistic arc solver result. */
typedef struct {
    float aim_dir[3];
    float pitch_rad;
    float flight_ticks;
    float range_wu;
    uint8_t in_range;
    uint8_t splash_safe;
    uint8_t clamped;
    uint8_t pad;
} pc_frg_ai_aim_t;

/* Fixed-size pool holding all live fuel rods, puffs, and detonation FX. */
typedef struct {
    pc_frg_proj_t projs[PC_FRG_MAX_PROJS];
    pc_frg_puff_t puffs[PC_FRG_MAX_PUFFS];
    pc_frg_blast_t blasts[PC_FRG_MAX_BLASTS];
    float gravity_scale;
    float last_det_speed;
    uint32_t tick;
    uint32_t rng;
    uint16_t puff_cursor;
    uint16_t blast_cursor;
} pc_frg_pool_t;

/* ---- Pool lifecycle ---- */
void pc_frg_pool_init(pc_frg_pool_t *pool, uint32_t seed);
void pc_frg_pool_clear(pc_frg_pool_t *pool);
void pc_frg_pool_set_gravity(pc_frg_pool_t *pool, float gravity_scale);
float pc_frg_next_rand01(pc_frg_pool_t *pool);

/* ---- Spawning & simulation ---- */
int pc_frg_spawn(pc_frg_pool_t *pool, const float origin[3], const float dir[3],
                 int16_t owner, int8_t team);
int pc_frg_spawn_ex(pc_frg_pool_t *pool, const float origin[3], const float dir[3],
                    int16_t owner, int8_t team, uint8_t underwater);
void pc_frg_detonate_at(pc_frg_pool_t *pool, const float pos[3], const float normal[3]);
void pc_frg_spawn_vent_puff(pc_frg_pool_t *pool, const float pos[3], const float dir[3]);
void pc_frg_spawn_muzzle_fx(pc_frg_pool_t *pool, const float pos[3], const float dir[3]);
void pc_frg_pool_step(pc_frg_pool_t *pool, float dt, pc_frg_ray_fn ray_fn,
                      pc_frg_detonate_cb_fn det_cb, void *user);
unsigned pc_frg_material_response(uint16_t material, float rand01);

/* ---- Render / lighting / damage evaluation ---- */
unsigned pc_frg_collect_lights(const pc_frg_pool_t *pool, const float cam_pos[3],
                               pc_frg_light_t *out, unsigned max_lights);
void pc_frg_puff_eval(const pc_frg_puff_t *puff, pc_frg_puff_sample_t *out);
void pc_frg_blast_eval(const pc_frg_blast_t *blast, pc_frg_blast_sample_t *out);
float pc_frg_blast_damage(float dist_wu, float rand01);
float pc_frg_impact_damage(float speed_tick, float rand01);
float pc_frg_explosion_mat_mod(uint16_t material);
float pc_frg_blast_impulse(float dist_wu);
float pc_frg_shock_scale(float dist_wu);
unsigned pc_frg_live_projs(const pc_frg_pool_t *pool);
unsigned pc_frg_live_puffs(const pc_frg_pool_t *pool);
unsigned pc_frg_live_blasts(const pc_frg_pool_t *pool);

/* ---- Battery / heat / overheat state helpers ---- */
void pc_frg_state_init(pc_frg_state_t *st);
int pc_frg_can_fire(const pc_frg_state_t *st);
unsigned pc_frg_state_step(pc_frg_state_t *st, float dt, int trigger_held);
unsigned pc_frg_state_sync(pc_frg_state_t *st, float heat, float age,
                           int overheated, float dt);
float pc_frg_error_rad(const pc_frg_state_t *st);
unsigned pc_frg_battery_pct(const pc_frg_state_t *st);
float pc_frg_heat_display_val(float heat);
float pc_frg_ammo_display_val(float age);
float pc_frg_heat_display(const pc_frg_state_t *st);
int pc_frg_hud_low_battery(const pc_frg_state_t *st);
int pc_frg_hud_high_heat(const pc_frg_state_t *st);

/* ---- Bot AI ballistic arc aim solver (SH4ZAM maths) ---- */
int pc_frg_solve_ballistic_aim(const float from[3], const float to[3],
                               const float target_vel_wu_s[3], float gravity_scale,
                               float lead_fraction, pc_frg_ai_aim_t *out);
int pc_frg_bot_should_fire(const pc_frg_state_t *st, const pc_frg_ai_aim_t *aim,
                           int avoid_overheat);

#endif
