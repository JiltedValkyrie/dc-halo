/* Halo CE Retail PC Rocket Warthog & multiplayer vehicle spawn rules.
 *
 * Pure, portable, host-testable header (no KOS, no PVR, no malloc). Every numeric constant
 * below is audited from Halo CE Retail PC v7 tags across all 6 PC-exclusive MP maps
 * (tools/assets/pc_vehicles_audit.py -> assets_build/pc_specs/vehicles_audit.json):
 *   - vehicles\rwarthog\rwarthog (vehi, mod2, coll) + shared warthog antr & phys
 *   - vehicles\rwarthog\rwarthog_gun (weap, wphi) + weapons\rocket launcher\rocket (proj)
 *   - ScenarioVehicleMultiplayerSpawnFlags (16-bit scnr['vehicles'] spawn mask)
 */
#ifndef DCE_PC_RWARTHOG_H
#define DCE_PC_RWARTHOG_H

#include <stdint.h>
#include <string.h>
#include "mp_vehicles.h"

/* ---- Rocket Warthog 3-rocket magazine, ROF, and burst/reload timing (30 Hz ticks) ---- */
#define PC_RWARTHOG_MAG_CAPACITY 3
#define PC_RWARTHOG_ROUNDS_RELOADED 3
#define PC_RWARTHOG_ROUNDS_PER_SHOT 1
#define PC_RWARTHOG_MAG_FLAGS 0u
#define PC_RWARTHOG_ROF_SPS 1.2f
#define PC_RWARTHOG_SHOT_INTERVAL_TICKS 25u
#define PC_RWARTHOG_CHAMBER_SECONDS 4.0f
#define PC_RWARTHOG_CHAMBER_TICKS 120u
#define PC_RWARTHOG_INV_CHAMBER_TICKS (1.0f / 120.0f)
#define PC_RWARTHOG_BURST_SPAN_TICKS 50u
#define PC_RWARTHOG_CYCLE_TICKS 171u
#define PC_RWARTHOG_ERROR_ANGLE_MIN_RAD 0.0f
#define PC_RWARTHOG_ERROR_ANGLE_MAX_RAD 0.05235988f
#define PC_RWARTHOG_ERROR_ACCEL_PER_TICK 0.33333334f
#define PC_RWARTHOG_ERROR_DECEL_PER_TICK 0.00680272f

/* ---- Rocket projectile (weapons\rocket launcher\rocket) & blast specs ---- */
#define PC_RWARTHOG_PROJ_V0 0.40f
#define PC_RWARTHOG_PROJ_VF 0.33333334f
#define PC_RWARTHOG_PROJ_ACCEL_TICK2 (-0.00024444f)
#define PC_RWARTHOG_PROJ_MAX_RANGE 128.0f
#define PC_RWARTHOG_PROJ_COLL_RADIUS 0.10f
#define PC_RWARTHOG_BLAST_FALLOFF 0.50f
#define PC_RWARTHOG_BLAST_CORE 0.60f
#define PC_RWARTHOG_BLAST_CUTOFF 2.00f
#define PC_RWARTHOG_BLAST_DMG_MIN 80.0f
#define PC_RWARTHOG_BLAST_DMG_LO 300.0f
#define PC_RWARTHOG_BLAST_DMG_HI 330.0f
#define PC_RWARTHOG_BLAST_IMPULSE 6.0f

/* ---- Turret aiming screen, bind-pose trigger marker, seats, HUD, and trigger feedback ---- */
#define PC_RWARTHOG_AIM_YAW_MIN_RAD (-3.14159265f)
#define PC_RWARTHOG_AIM_YAW_MAX_RAD 3.14159265f
#define PC_RWARTHOG_AIM_PITCH_MIN_RAD (-0.26179940f)
#define PC_RWARTHOG_AIM_PITCH_MAX_RAD 0.61086524f
#define PC_RWARTHOG_AIM_VEL_RAD_TICK 0.10471976f
#define PC_RWARTHOG_AIM_ACCEL_RAD_TICK2 0.01163553f
#define PC_RWARTHOG_GUN_NODE 8
#define PC_RWARTHOG_TRIGGER_POS_X 0.118540f
#define PC_RWARTHOG_TRIGGER_POS_Y 0.0f
#define PC_RWARTHOG_TRIGGER_POS_Z 0.930134f
#define PC_RWARTHOG_TRIGGER_FWD_X 1.0f
#define PC_RWARTHOG_TRIGGER_FWD_Y 0.0f
#define PC_RWARTHOG_TRIGGER_FWD_Z 0.0f
#define PC_RWARTHOG_PRIMARY_MARKERS 1u
#define PC_RWARTHOG_SECONDARY_MARKERS 0u

enum {
    PC_RWARTHOG_SEAT_DRIVER = 0,
    PC_RWARTHOG_SEAT_PASSENGER = 1,
    PC_RWARTHOG_SEAT_GUNNER = 2,
    PC_RWARTHOG_SEAT_COUNT = 3
};

/* ui\hud\hud_icon_messages indices on rwarthog vehi & seats */
#define PC_RWARTHOG_ICON_TEXT_DRIVER 13
#define PC_RWARTHOG_ICON_TEXT_GUNNER 14
#define PC_RWARTHOG_ICON_TEXT_PASSENGER 15
#define PC_RWARTHOG_ICON_TEXT_VEHICLE 16

/* vehicles\rwarthog\rwarthog_gun wphi crosshair overlays & ui\hud\master rwarthog */
#define PC_RWARTHOG_HUD_AIM_SEQ 16u
#define PC_RWARTHOG_HUD_AIM_SCALE 0.8f
#define PC_RWARTHOG_HUD_RELOAD_SEQ 9u
#define PC_RWARTHOG_HUD_RELOAD_FRAMES 5u
#define PC_RWARTHOG_HUD_RELOAD_FPS 1u
#define PC_RWARTHOG_HUD_RELOAD_OFFSET_Y 32
#define PC_RWARTHOG_HUD_LOW_AMMO_SEQ 1u
#define PC_RWARTHOG_HUD_LOADED_CUTOFF 1
#define PC_RWARTHOG_HUD_RESERVE 9999
#define PC_RWARTHOG_HUD_COLOR_R 255u
#define PC_RWARTHOG_HUD_COLOR_G 150u
#define PC_RWARTHOG_HUD_COLOR_B 40u

/* vehicles\rwarthog\effects\trigger jpt! camera shake & rumble (src/objfunc.h transitions) */
#define PC_RWARTHOG_SHAKE_SECONDS 0.70f
#define PC_RWARTHOG_SHAKE_TRANS_WU 0.01f
#define PC_RWARTHOG_SHAKE_ROT_RAD 0.01745329f
#define PC_RWARTHOG_RUMBLE_FREQ 0.10f
#define PC_RWARTHOG_RUMBLE_SECONDS 0.70f
#define PC_RWARTHOG_RUMBLE_LOW_FADE 5   /* OBJFUNC_TRANSITION_COSINE */
#define PC_RWARTHOG_RUMBLE_HIGH_FADE 2  /* OBJFUNC_TRANSITION_VERY_EARLY */

/* ---- Halo PC ScenarioVehicleMultiplayerSpawnFlags (16-bit scnr['vehicles'] field) ---- */
#define PC_VEH_MSF_SLAYER_DEFAULT (1u << 0)
#define PC_VEH_MSF_CTF_DEFAULT (1u << 1)
#define PC_VEH_MSF_KING_DEFAULT (1u << 2)
#define PC_VEH_MSF_ODDBALL_DEFAULT (1u << 3)
#define PC_VEH_MSF_DEFAULT_MASK 0x000Fu

#define PC_VEH_MSF_SLAYER_ALLOWED (1u << 8)
#define PC_VEH_MSF_CTF_ALLOWED (1u << 9)
#define PC_VEH_MSF_KING_ALLOWED (1u << 10)
#define PC_VEH_MSF_ODDBALL_ALLOWED (1u << 11)
#define PC_VEH_MSF_ALLOWED_MASK 0x0F00u

/* PC variant vehicle_set_team sentinels (src/mp_engine.h mp_variant_t.vehicle_set_team) */
#define PC_VEH_SET_MAP_DEFAULT 0xFEu
#define PC_VEH_SET_CUSTOM 0xFFu
#define PC_VEH_CUSTOM_MAX_PER_TEAM 4u
#define PC_VEH_MAX_DEFAULT_LIVE 18u
#define PC_VEH_FILTER_MAX_PLACEMENTS 64u

/* vehweapon_t mag_state values mirrored for header-only HUD / pod helpers */
enum {
    PC_RWARTHOG_MAG_NONE = 0,
    PC_RWARTHOG_MAG_IDLE = 1,
    PC_RWARTHOG_MAG_CHAMBERING = 2
};

enum {
    PC_RWARTHOG_EV_FIRED = 1u << 0,
    PC_RWARTHOG_EV_RELOAD_START = 1u << 1,
    PC_RWARTHOG_EV_RELOAD_DONE = 1u << 2
};

typedef struct {
    int mag;
    int mag_max;
    uint8_t reloading;
    uint8_t can_fire;
    uint8_t reload_ticks;
    uint8_t pad;
    float reload_progress;
} pc_rwarthog_pod_hud_t;

typedef struct {
    int16_t rounds;
    uint8_t mag_state;
    uint8_t mag_timer;
    uint8_t idle_ticks;
    uint8_t pad[3];
} pc_rwarthog_burst_t;

typedef struct {
    int8_t type;
    int8_t team;
    uint16_t mp_spawn_flags;
    uint16_t placement_flags;
    uint16_t pad;
} pc_vehicle_placement_info_t;

/* Tag path checks for Rocket Warthog hull and turret gun. */
static inline int pc_rwarthog_is_vehicle_name(const char *path) {
    return mp_vehicle_type_of_name(path) == MP_VEH_ROCKET_WARTHOG;
}

/* Load-time bitmask test (safe after asset_tag_names_drop clears vehicle tag names). */
static inline int pc_rwarthog_mask_has(uint32_t mask, unsigned type_index) {
    return type_index < 32u && ((mask >> type_index) & 1u) != 0u;
}

static inline int pc_rwarthog_is_gun_name(const char *path) {
    if (!path)
        return 0;
    return strstr(path, "rwarthog_gun") != NULL;
}

/* Compute HUD magazine & reload state from a vehweapon_t's magazine fields.
 * While chambering after an empty 3-rocket salvo (mag_state == CHAMBERING), report
 * mag = 0, reloading = 1, can_fire = 0 so wphi reload warnings render properly. */
static inline void pc_rwarthog_pod_hud(int rounds, int mag_max, unsigned mag_state,
                                       unsigned mag_timer, unsigned chamber_ticks,
                                       int overheated, pc_rwarthog_pod_hud_t *out) {
    if (!out)
        return;
    dce_memset(out, 0, sizeof(*out));
    out->mag_max = mag_max > 0 ? mag_max : 0;
    if (mag_state == PC_RWARTHOG_MAG_CHAMBERING && mag_timer > 0u) {
        const float inv = chamber_ticks == PC_RWARTHOG_CHAMBER_TICKS
            ? PC_RWARTHOG_INV_CHAMBER_TICKS
            : (chamber_ticks > 0u ? shz_invf((float)chamber_ticks) : 0.0f);
        const float done = (float)(chamber_ticks > mag_timer ? chamber_ticks - mag_timer : 0u);
        out->mag = 0;
        out->reloading = 1u;
        out->can_fire = 0u;
        out->reload_ticks = (uint8_t)(mag_timer > 255u ? 255u : mag_timer);
        out->reload_progress = shz_clampf(done * inv, 0.0f, 1.0f);
        return;
    }
    out->mag = rounds > 0 ? rounds : 0;
    out->reloading = 0u;
    out->can_fire = (!overheated && (mag_max <= 0 || out->mag > 0)) ? 1u : 0u;
    out->reload_ticks = 0u;
    out->reload_progress = 1.0f;
}

/* OpenCE items/weapons.c:1307-1312 + hud_weapon.c:722: report the weapon's reserve (9999)
 * so ui\hud\master rwarthog's low-ammo warning (XH_FLASH_AMMO, cutoff 1) flashes at 1 rocket
 * left, while reporting rounds_loaded == mag_max (3) during _magazine_chambering so only the
 * 5-frame reload progress bar (XH_RELOAD, seq 9) displays during the 4.0 s chamber reload. */
static inline void pc_rwarthog_hud_rounds(int rounds, int mag_max, unsigned mag_state,
                                          int rounds_total_initial,
                                          int *out_mag, int *out_reserve) {
    const int cap = mag_max > 0 ? mag_max : PC_RWARTHOG_MAG_CAPACITY;
    if (out_mag)
        *out_mag = (mag_state == PC_RWARTHOG_MAG_CHAMBERING)
            ? cap : (rounds > 0 ? rounds : 0);
    if (out_reserve)
        *out_reserve = rounds_total_initial > 0
            ? rounds_total_initial : PC_RWARTHOG_HUD_RESERVE;
}

/* 1 on the exact 30 Hz tick a Rocket Warthog enters its 4.0 s chamber reload (trigger
 * sound\sfx\weapons\rocket launcher\reload via fp_sound[WFP_RELOAD_EMPTY]). */
static inline int pc_rwarthog_reload_started(unsigned prev_mag_state, unsigned cur_mag_state) {
    return prev_mag_state != PC_RWARTHOG_MAG_CHAMBERING
        && cur_mag_state == PC_RWARTHOG_MAG_CHAMBERING;
}

/* 1 when an unoccupied Rocket Warthog turret must keep ticking its magazine chamber timer
 * so the 4.0 s reload completes even if the gunner exits the seat mid-reload. */
static inline int pc_rwarthog_needs_chamber_tick(unsigned mag_state, int rounds, int mag_max) {
    if (mag_max <= 0)
        return 0;
    return mag_state == PC_RWARTHOG_MAG_CHAMBERING
        || (mag_state == PC_RWARTHOG_MAG_IDLE && rounds <= 0);
}

/* Initialise a standalone 3-rocket pod state (loaded and ready to fire). */
static inline void pc_rwarthog_burst_reset(pc_rwarthog_burst_t *b) {
    if (!b)
        return;
    dce_memset(b, 0, sizeof(*b));
    b->rounds = PC_RWARTHOG_MAG_CAPACITY;
    b->mag_state = PC_RWARTHOG_MAG_IDLE;
    b->mag_timer = 0u;
    b->idle_ticks = 127u;
}

/* Advance the 3-rocket pod by one 30 Hz tick, matching vehweapon.c / rwarthog_gun tag
 * cadence (25-tick shot interval, 120-tick post-empty chamber reload). Returns EV_* bits. */
static inline unsigned pc_rwarthog_burst_tick(pc_rwarthog_burst_t *b, int trigger_down) {
    unsigned ev = 0u;
    if (!b)
        return 0u;
    if (b->mag_state == PC_RWARTHOG_MAG_CHAMBERING) {
        if (b->mag_timer > 0u)
            b->mag_timer--;
        if (b->mag_timer == 0u) {
            b->mag_state = PC_RWARTHOG_MAG_IDLE;
            ev |= PC_RWARTHOG_EV_RELOAD_DONE;
        }
    }
    if (b->mag_state == PC_RWARTHOG_MAG_IDLE && b->rounds <= 0) {
        b->rounds = PC_RWARTHOG_ROUNDS_RELOADED;
        b->mag_state = PC_RWARTHOG_MAG_CHAMBERING;
        b->mag_timer = (uint8_t)PC_RWARTHOG_CHAMBER_TICKS;
        ev |= PC_RWARTHOG_EV_RELOAD_START;
    }
    if (trigger_down && b->mag_state == PC_RWARTHOG_MAG_IDLE
            && b->rounds >= PC_RWARTHOG_ROUNDS_PER_SHOT
            && (unsigned)b->idle_ticks + 1u >= PC_RWARTHOG_SHOT_INTERVAL_TICKS) {
        b->rounds = (int16_t)(b->rounds - PC_RWARTHOG_ROUNDS_PER_SHOT);
        if (b->rounds < 0)
            b->rounds = 0;
        b->idle_ticks = 0u;
        ev |= PC_RWARTHOG_EV_FIRED;
    } else if (b->idle_ticks < 127u) {
        b->idle_ticks++;
    }
    return ev;
}

/* ---- Halo PC multiplayer spawn-flag validation ---- */

/* Map MP_GT_* gametype enum to ScenarioVehicleMultiplayerSpawnFlags bit slot (0..3).
 * Race has no dedicated bit in Halo PC scnr['vehicles'] (Race spawns at netgame_flags
 * type 'race vehicle'); fallback to Slayer slot 0 when filtering scenario vehicles. */
static inline int pc_vehicle_msf_slot(int mp_gt) {
    switch (mp_gt) {
    case MP_GT_SLAYER:
    case MP_GT_RACE:
        return 0;
    case MP_GT_CTF:
        return 1;
    case MP_GT_KING:
        return 2;
    case MP_GT_ODDBALL:
        return 3;
    default:
        return -1;
    }
}

/* Map MP_MODE_* directly to MP_GT_* (preserving MP_GT_RACE distinct from MP_GT_SLAYER). */
static inline int pc_vehicle_mode_to_gt(int mode) {
    switch (mode) {
    case MP_MODE_CTF:
        return MP_GT_CTF;
    case MP_MODE_KING:
        return MP_GT_KING;
    case MP_MODE_ODDBALL:
        return MP_GT_ODDBALL;
    case MP_MODE_RACE:
        return MP_GT_RACE;
    default:
        return MP_GT_SLAYER;
    }
}

static inline uint16_t pc_vehicle_msf_default_bit(int mp_gt) {
    const int slot = pc_vehicle_msf_slot(mp_gt);
    if (slot < 0)
        return 0u;
    return (uint16_t)(1u << slot);
}

static inline uint16_t pc_vehicle_msf_allowed_bit(int mp_gt) {
    const int slot = pc_vehicle_msf_slot(mp_gt);
    if (slot < 0)
        return 0u;
    return (uint16_t)(1u << (8 + slot));
}

/* Validate Halo PC retail 16-bit multiplayer spawn flags for one placement.
 * - set == MP_VEH_SET_NONE: never spawned.
 * - msf == 0: legacy Xbox/H2 bin without PC spawn flags -> pass through (1).
 * - set == MP_VEH_SET_DEFAULT or PC_VEH_SET_MAP_DEFAULT: requires gametype's *_default bit.
 * - single-type or custom set: requires gametype's *_allowed bit. */
static inline int pc_vehicle_spawn_flags_ok(uint16_t msf, int set, int mp_gt) {
    if (set == MP_VEH_SET_NONE)
        return 0;
    if (msf == 0u)
        return 1;
    if (set == MP_VEH_SET_DEFAULT || (unsigned)set == PC_VEH_SET_MAP_DEFAULT)
        return (msf & pc_vehicle_msf_default_bit(mp_gt)) != 0u;
    return (msf & pc_vehicle_msf_allowed_bit(mp_gt)) != 0u;
}

/* Full per-placement check combining vehicle set, arena/PC map rule, and PC spawn flags. */
static inline int pc_vehicle_placement_allowed(int set, int type, int h2_arena, int pc_map,
                                               uint16_t msf, int mp_gt) {
    if (!mp_vehicle_pc_allowed(set, type, h2_arena, pc_map))
        return 0;
    if (!pc_map)
        return 1;
    return pc_vehicle_spawn_flags_ok(msf, set, mp_gt);
}

/* Build a 64-bit placement mask matching Halo PC retail rules for both standard sets
 * and PC custom per-type counts (team_set[2] == PC_VEH_SET_CUSTOM with counts[6]).
 * When custom counts are active on a PC map, default-flagged slots for each (team, type)
 * fill before extra allowed-only slots so map balance matches retail PC. */
static inline uint64_t pc_vehicle_filter_placements(const pc_vehicle_placement_info_t *pl,
                                                    unsigned count, int set,
                                                    const uint8_t team_set[2],
                                                    const uint8_t custom_counts[MP_VEH_TYPES],
                                                    int h2_arena, int pc_map, int mp_gt) {
    uint64_t mask = 0ull;
    if (!pl || count == 0u)
        return 0ull;
    if (count > PC_VEH_FILTER_MAX_PLACEMENTS)
        count = PC_VEH_FILTER_MAX_PLACEMENTS;

    const int use_custom = pc_map && team_set && custom_counts
        && (team_set[0] == PC_VEH_SET_CUSTOM || team_set[1] == PC_VEH_SET_CUSTOM);
    if (!use_custom) {
        for (unsigned i = 0u; i < count; i++) {
            const int eff_set = (pc_map && team_set && (pl[i].team == 0 || pl[i].team == 1))
                ? (int)team_set[pl[i].team] : set;
            const int norm_set = (unsigned)eff_set == PC_VEH_SET_MAP_DEFAULT
                ? MP_VEH_SET_DEFAULT : eff_set;
            if (!pc_vehicle_placement_allowed(norm_set, pl[i].type, h2_arena, pc_map,
                                              pl[i].mp_spawn_flags, mp_gt))
                continue;
            if (!mp_vehicle_game_type_ok(pl[i].placement_flags, mp_gt))
                continue;
            mask |= 1ull << i;
        }
        return mask;
    }

    uint8_t used[2][MP_VEH_TYPES];
    dce_memset(used, 0, sizeof(used));
    const uint16_t def_bit = pc_vehicle_msf_default_bit(mp_gt);
    const uint16_t ok_bit = pc_vehicle_msf_allowed_bit(mp_gt);

    /* Pass 0: default-flagged placements first; pass 1: remaining allowed placements. */
    for (int pass = 0; pass < 2; pass++) {
        for (unsigned i = 0u; i < count; i++) {
            if ((mask >> i) & 1ull)
                continue;
            const int tm = (pl[i].team == 1) ? 1 : 0;
            const uint8_t tset = team_set[tm];
            if (tset != PC_VEH_SET_CUSTOM) {
                if (pass == 0) {
                    const int norm = tset == PC_VEH_SET_MAP_DEFAULT
                        ? MP_VEH_SET_DEFAULT : (int)tset;
                    if (pc_vehicle_placement_allowed(norm, pl[i].type, h2_arena, pc_map,
                                                     pl[i].mp_spawn_flags, mp_gt)
                            && mp_vehicle_game_type_ok(pl[i].placement_flags, mp_gt))
                        mask |= 1ull << i;
                }
                continue;
            }
            const int ty = pl[i].type;
            if (ty < 0 || ty >= MP_VEH_TYPES)
                continue;
            uint8_t limit = custom_counts[ty];
            if (limit > PC_VEH_CUSTOM_MAX_PER_TEAM)
                limit = PC_VEH_CUSTOM_MAX_PER_TEAM;
            if (used[tm][ty] >= limit)
                continue;
            const uint16_t msf = pl[i].mp_spawn_flags;
            if (msf != 0u) {
                if (!(msf & ok_bit))
                    continue;
                if (pass == 0 && !(msf & def_bit))
                    continue;
            } else if (pass != 0) {
                continue;
            }
            mask |= 1ull << i;
            used[tm][ty]++;
        }
    }
    return mask;
}

#endif
