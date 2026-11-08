/* FIREFIGHT, the wave side (docs/archive/firefight/FIREFIGHT.md; piece B). Portable (no KOS), host tested by tests/firefight_waves_test.c; level.c level_firefight runs it.
 *
 * DEPARTURE, not OpenCE: OpenCE has no Firefight. Nothing here has an OpenCE counterpart; what the waves SPAWN is the real game's units (the actors the campaigns place,
 * by their own character and variant tags), and how they fight, die and drop their weapons is the campaign's own code.
 *
 * The director is a pure state machine: it is told how long a frame took, how many enemies live and where the player stands, and it answers with spawn orders
 * (which roster entry, where, facing). The roster is the side's list of units from weakest to strongest as the HOST map really has them (level.c resolves the names
 * against the host's tag index and models.pak; an entry the host lacks is dropped), and a wave draws from a growing prefix of it, so the enemies get stronger, and
 * what they carry and drop gets better, as the waves go on.
 *
 * Timing (user 2026-10-24, changed after her first playtest 2026-10-25): 30 s before wave 1, then wave w makes 2 + 2 w units, a burst every max(1.0, 4.25 - 0.3 w) s (two units a burst from wave 6), never
 * more than 12 alive at once. A wave ends when its units are all made and all dead; FF_BREAK_S of rest (the ring resupplied) follow; FF_WAVE_MAX_S is a safety only. The player takes ff_wave_damage_scale of the enemies'
 * damage (0.4 in wave 1 to 1.0 from wave 9). Wave 10 cleared is VICTORY; in free play the player may then go on (ENDLESS: wave 11 and up, the same rules); a contract ends there (level.c firefight_tick).
 * DIFFICULTY (2026-10-25, docs/archive/outpost/OUTPOST_MISSIONS.md 3.1) moves these numbers by a step (the _at functions below, firefight_difficulty.h's table); NORMAL in free play is step 3, these numbers exactly. */
#ifndef DCE_FIREFIGHT_WAVES_H
#define DCE_FIREFIGHT_WAVES_H

#include <stdint.h>
#include <stddef.h>
#include <math.h>
#include <string.h>
#include "sh4zam/shz_sh4zam.h"
#include "firefight.h"
#include "firefight_difficulty.h"   /* DIFFICULTY: the step (FF_STEPS, FF_STEP_TODAY, ff_step_free / ff_step_of) */

#define FF_PRE_WAVE_S 30.0f
#define FF_WAVES 10
#define FF_LIVE_CAP 12
/* WAVES (the user's first playtest, 2026-10-25: "only spawn so many enemies per wave; once they are beaten, wave ends and can reset and loot stuff"; "the difficulty in wave 1 is crazy"): a wave makes a fixed
 * number of units and ENDS when they are all dead (FF_CLEAR_LIVE 0), then FF_BREAK_S of rest with the ring of pickups put out again (level.c firefight_wave_end), then the next. FF_WAVE_MAX_S is only a safety:
 * a unit stuck where nobody can reach it does not hold the run forever (the next wave starts over the stragglers). The last wave of a run that ends has no such timer (ff_dir_step): there a unit LOST
 * for 45 s is moved to a spawn spot, or killed (level.c firefight_lost_tick). Halo: DCE DEPARTURE. */
#define FF_WAVE_MAX_S 150.0f
#define FF_CLEAR_LIVE 0
#define FF_BREAK_S 12.0f
#define FF_SPAWN_R 14.0f        /* PURGATORY's circle for units to appear on (the arena table has each arena's) ... */
#define FF_SPAWN_MIN_DIST 10.0f /* ... at least this far from the player when the circle allows it */
/* SPREAD (her second playtest 2026-10-25, item 10: "a lot of enemies seem to spawn all in the same spot so you can spawn camp them--disperse if close to a spawner"; Halo: DCE DEPARTURE): FF_SPAWN_TRIES spots round
 * the circle, visited in a hashed order (not walked from the start: that piled the units on the edge of the spots too close to the player), the first FF_SPAWN_MIN_DIST from the player AND FF_SPAWN_SEP from each
 * of the last FF_SPAWN_RECENT spawn points wins; else the allowed spot farthest from those; else the spot farthest from the player. The distances scale with the circle (TERMINUS). */
#define FF_SPAWN_TRIES 32
#define FF_SPAWN_SEP 4.0f
#define FF_SPAWN_RECENT 8
/* HUNT (the same playtest, item 3: "takes a while to find the last enemy in the waves"; Halo: DCE DEPARTURE): when every unit of the wave is made and FF_HUNT_LIVE or fewer live, the survivors are told where
 * the player is (level.c firefight_hunt_tick: his position as their last known target, every FF_HUNT_PERIOD) and close in; they still shoot only what they see. */
#define FF_HUNT_LIVE 3u
#define FF_HUNT_PERIOD 0.5f
/* MAYHEM (TERMINUS's wave 10 and every wave after it; DEPARTURE, not OpenCE; user 2026-10-25): more units, twice the spawn rate, bursts of three, a higher live cap. The cap is ONE constant (the lead lowers it
 * after the boot if the frame rate asks): FF_MAYHEM_LIVE_CAP applies only in a mayhem wave, every other wave keeps FF_LIVE_CAP. */
#define FF_MAYHEM_LIVE_CAP 16
#define FF_MAYHEM_EXTRA_UNITS 12
#define FF_MAYHEM_BURST 3u
#define FF_MAYHEM_INTERVAL_K 0.5f
#define FF_GIANTS_MAX 4          /* giants alive at once */
#define FF_CARRIERS_MAX 4        /* carriers alive at once in a mayhem wave */
#define FF_ROSTER_MAX 36       /* QUARANTINE resolves the Covenant, the Flood and the sentinels together: 13 + 17 + 5 at most (firefight_mix.h FFM_ENTRIES is the same number) */
#define FF_HEAVY_LIVE_MAX 2     /* a Hunter is heavy: two at a time */

/* QUARANTINE (her name and her mix, docs/archive/outpost/OUTPOST_MISSIONS.md section 11, 2026-10-25; Halo: DCE DEPARTURE for the mode): Covenant, Flood and a few sentinels in the same wave, the sentinels flying
 * (firefight_sentinel.h). It took the slot of the old sentinel-only third side (value 2), so HALOFIRE rows, menu indices and the chain's side code keep their numbers. Offered only with OUTPOST_RELEASE
 * (level.c level_firefight_sides). Its rosters are the three groups below (ff_side_groups); the make-up of a wave is firefight_mix.h's (ffm_quar_share: per wave from the seed in free play; a contract's
 * fixed row, outpost_chain.h opc_contract_t.mix). */
enum { FF_SIDE_FLOOD, FF_SIDE_COVENANT, FF_SIDE_QUARANTINE, FF_SIDES };
static const char *const ff_side_names[FF_SIDES] = { "FLOOD", "COVENANT", "QUARANTINE" };

/* One unit the waves can make: the character's model and the actor variant, by tag name (class "mode" and "vtca"), the port's actor kind and faction (gameplay.h
 * GP_*: kind GRUNT 2, JACKAL 3, ELITE 4, HUNTER 5, FLOODCOMBAT 6, INFECTION 7, CARRIER 8, SENTINEL_K 9; faction COVENANT 2, FLOOD 3, SENTINEL 4; level.c asserts them). */
typedef struct { const char *model, *variant; uint8_t kind, faction, heavy; } ff_unit_def_t;

/* From weakest to strongest. FLOOD: the infection forms, the human and elite combat forms with the guns the campaign hands them (the guns they drop are what the
 * player finds: pistol, plasma pistol, assault rifle, needler, plasma rifle, shotgun, rocket launcher), the carrier (it bursts into infection forms). The names are
 * d40's (the Maw hosts disc 2, and disc 1 from its FIREFIGHT-only copy /cd/ffmaw). */
#define FF_FL_INF  "characters\\flood_infection\\flood_infection"
#define FF_FL_CAR  "characters\\floodcarrier\\floodcarrier"
#define FF_FL_HUM  "characters\\floodcombat_human\\floodcombat_human"
#define FF_FL_ELI  "characters\\floodcombat elite\\floodcombat elite"
static const ff_unit_def_t ff_roster_flood[] = {
    { FF_FL_INF, FF_FL_INF, 7, 3, 0 },
    { FF_FL_HUM, FF_FL_HUM " unarmed", 6, 3, 0 },
    { FF_FL_CAR, FF_FL_CAR, 8, 3, 0 },
    { FF_FL_HUM, FF_FL_HUM " pistol", 6, 3, 0 },
    { FF_FL_HUM, FF_FL_HUM " plasma pistol", 6, 3, 0 },
    { FF_FL_HUM, FF_FL_HUM " assault rifle", 6, 3, 0 },
    { FF_FL_ELI, FF_FL_ELI " unarmed", 6, 3, 0 },
    { FF_FL_HUM, FF_FL_HUM " needler", 6, 3, 0 },
    { FF_FL_HUM, FF_FL_HUM " plasma rifle", 6, 3, 0 },
    { FF_FL_ELI, FF_FL_ELI " pistol", 6, 3, 0 },
    { FF_FL_ELI, FF_FL_ELI " assault rifle", 6, 3, 0 },
    { FF_FL_HUM, FF_FL_HUM " shotgun", 6, 3, 0 },
    { FF_FL_ELI, FF_FL_ELI " needler", 6, 3, 0 },
    { FF_FL_ELI, FF_FL_ELI " plasma pistol", 6, 3, 0 },
    { FF_FL_ELI, FF_FL_ELI " plasma rifle", 6, 3, 0 },
    { FF_FL_ELI, FF_FL_ELI " shotgun", 6, 3, 0 },
    { FF_FL_ELI, FF_FL_ELI " rocket launcher", 6, 3, 0 },
};
#define FF_ROSTER_FLOOD_COUNT (sizeof(ff_roster_flood) / sizeof(ff_roster_flood[0]))

/* COVENANT: the grunts, jackals and elites, the hunter last. d40 has the specops grunts and elites, b30 the minor ones and the commander: each name is tried on
 * the host and only the ones it has stay (d40: 5 units, b30: 8, d20: 9). */
static const ff_unit_def_t ff_roster_covenant[] = {
    { "characters\\grunt\\grunt", "characters\\grunt\\grunt minor plasma pistol", 2, 2, 0 },
    { "characters\\grunt\\grunt", "characters\\grunt\\grunt minor needler", 2, 2, 0 },
    { "characters\\grunt\\grunt", "characters\\grunt\\grunt major plasma pistol", 2, 2, 0 },
    { "characters\\grunt\\grunt", "characters\\grunt\\grunt specops needler", 2, 2, 0 },
    { "characters\\jackal\\jackal", "characters\\jackal\\jackal minor plasma pistol", 3, 2, 0 },
    { "characters\\elite\\elite", "characters\\elite\\elite minor\\elite minor needler", 4, 2, 0 },
    { "characters\\elite\\elite", "characters\\elite\\elite minor\\elite minor plasma rifle", 4, 2, 0 },
    { "characters\\elite\\elite_special\\elite_special", "characters\\elite\\elite specops\\elite specops needler", 4, 2, 0 },
    { "characters\\grunt\\grunt", "characters\\grunt\\grunt specops fuel rod", 2, 2, 0 },
    { "characters\\elite\\elite_special\\elite_special", "characters\\elite\\elite specops\\elite specops plasma rifle", 4, 2, 0 },
    { "characters\\elite\\elite_special\\elite_special", "characters\\elite\\elite stealth\\stealth elite plasma rifle", 4, 2, 0 },
    { "characters\\elite\\elite_special\\elite_special", "characters\\elite\\elite commander\\elite commander energy sword", 4, 2, 0 },
    { "characters\\hunter\\hunter", "characters\\hunter\\hunter", 5, 2, 1 },
};
#define FF_ROSTER_COVENANT_COUNT (sizeof(ff_roster_covenant) / sizeof(ff_roster_covenant[0]))

/* SENTINELS (QUARANTINE's third group): the sentinel's variants, weakest first (actv body / shield vitality: sentinel and sentinel_defensive 80 / 0, shielded 60 / 60, major 120 / 0, shielded major 80 / 80; all fire the
 * beam, 12 wu). c40 has sentinel, sentinel_defensive, major and shielded major; d40 (and ffmaw, its copy) sentinel_defensive, shielded, major and shielded major; c20 hosts no FIREFIGHT. */
#define FF_SE "characters\\sentinel\\sentinel"
static const ff_unit_def_t ff_roster_sentinel[] = {
    { FF_SE, FF_SE, 9, 4, 0 },
    { FF_SE, FF_SE "_defensive", 9, 4, 0 },
    { FF_SE, FF_SE "_shielded", 9, 4, 0 },
    { FF_SE, FF_SE " major", 9, 4, 0 },
    { FF_SE, FF_SE "_shielded major", 9, 4, 0 },
};
#define FF_ROSTER_SENTINEL_COUNT (sizeof(ff_roster_sentinel) / sizeof(ff_roster_sentinel[0]))

/* The roster groups (firefight_mix.h FFM_G_* in the same order): a side is one group (FLOOD, COVENANT) or all three (QUARANTINE). */
enum { FF_GROUP_COVENANT, FF_GROUP_FLOOD, FF_GROUP_SENTINEL, FF_GROUPS };
static const char *const ff_group_names[FF_GROUPS] = { "COVENANT", "FLOOD", "SENTINEL" };
static inline const ff_unit_def_t *ff_roster_group(int group, unsigned *count) {
    if (group == FF_GROUP_FLOOD) { *count = (unsigned)FF_ROSTER_FLOOD_COUNT; return ff_roster_flood; }
    if (group == FF_GROUP_SENTINEL) { *count = (unsigned)FF_ROSTER_SENTINEL_COUNT; return ff_roster_sentinel; }
    *count = (unsigned)FF_ROSTER_COVENANT_COUNT;
    return ff_roster_covenant;
}
/* The groups a side's waves are made of, one bit each (FF_GROUP_*). */
static inline unsigned ff_side_groups(int side) {
    return side == FF_SIDE_FLOOD ? 1u << FF_GROUP_FLOOD : side == FF_SIDE_QUARANTINE ? (1u << FF_GROUP_COVENANT) | (1u << FF_GROUP_FLOOD) | (1u << FF_GROUP_SENTINEL) : 1u << FF_GROUP_COVENANT;
}
_Static_assert(FF_ROSTER_COVENANT_COUNT + FF_ROSTER_FLOOD_COUNT + FF_ROSTER_SENTINEL_COUNT <= FF_ROSTER_MAX, "QUARANTINE's three groups fit the resolved roster");

/* QUARANTINE's sentinels (her section 11: "sentinels are VERY hard to kill ... should be fewer of them/more points"; Halo: DCE DEPARTURE, tuned after a boot): how many may be alive is the SPECIAL cap they
 * share with the sword commanders (firefight_mix.h FF_SPECIAL_CAP_BY_DIFFICULTY). A contract whose fixed make-up has no sentinel share (KEYES) loads none. Each sentinel kill counts FF_SENTINEL_SCORE_K kills
 * in the wave's score (3x a unit of the same roster weight: a wave's points are wave x kills). */
#define FF_SENTINEL_SCORE_K 3u

/* 1 when `model` (a model tag name) is the character model of a unit of any side's roster: an OUTPOST / FIREFIGHT enemy. The allies (the Chief bots, the marine recruits) are on no roster.
 * level.c model_row loads such a model at its lowest tier (her ruling 2026-10-27: "All enemies should be lowest tier on Outpost"). */
static inline int ff_roster_enemy_model(const char *model) {
    if (!model) return 0;
    for (int group = 0; group < FF_GROUPS; group++) {
        unsigned n;
        const ff_unit_def_t *r = ff_roster_group(group, &n);
        for (unsigned i = 0; i < n; i++)
            if (!strcmp(r[i].model, model)) return 1;
    }
    return 0;
}

/* ---- the numbers of a wave ---- */
static inline unsigned ff_wave_units(int wave) { return 2u + 2u * (unsigned)(wave > 0 ? wave : 0); }   /* 4, 6, 8 .. 22 at wave 10; endless goes on by 2 */
static inline float ff_wave_interval(int wave) { const float s = 4.25f - 0.3f * (float)wave; return s < 1.0f ? 1.0f : s; }   /* wave 1 one unit every 3.95 s, wave 10 every 1.25 s */
static inline unsigned ff_wave_burst(int wave) { return wave >= 6 ? 2u : 1u; }
/* The player takes this share of the enemies' damage in wave `wave` (wave 1 clearly forgiving, the full damage from wave 9; level.c sets it at each wave start: gameplay_set_player_damage_scale). */
static inline float ff_wave_damage_scale(int wave) {
    static const float k[FF_WAVES] = { 0.40f, 0.50f, 0.60f, 0.70f, 0.80f, 0.85f, 0.90f, 0.95f, 1.0f, 1.0f };
    return wave < 1 ? k[0] : wave > FF_WAVES ? 1.0f : k[wave - 1];
}
/* How many roster entries (from the weakest) wave `wave` may draw: all of them by wave 10, at least one, growing evenly. */
static inline unsigned ff_roster_reach(unsigned roster, int wave) {
    if (!roster) return 0;
    const unsigned w = wave < 1 ? 1u : wave > FF_WAVES ? (unsigned)FF_WAVES : (unsigned)wave;
    const unsigned r = (roster * w + FF_WAVES - 1u) / FF_WAVES;
    return r < 1u ? 1u : r > roster ? roster : r;
}

/* ---- DIFFICULTY: the numbers of a wave at a step (the one table is firefight_difficulty.h ffd_steps; Halo: DCE DEPARTURE). At FF_STEP_TODAY every function takes today's untouched path, so its numbers are today's bit for bit. ---- */
_Static_assert(FFD_STEP_TODAY_LIVE_CAP == FF_LIVE_CAP && FFD_STEP_TOP_LIVE_CAP <= FF_MAYHEM_LIVE_CAP, "firefight_difficulty.h ffd_steps: step 3's cap is FF_LIVE_CAP; no step above MAYHEM's (level.c's order arrays)");
static inline unsigned ff_wave_units_at(int wave, unsigned step) {
    if (step == FF_STEP_TODAY) return ff_wave_units(wave);
    const float n = (float)ff_wave_units(wave) * ffd_step(step)->units + 0.5f;
    return n < 1.0f ? 1u : (unsigned)n;
}
static inline float ff_wave_interval_at(int wave, unsigned step) { return step == FF_STEP_TODAY ? ff_wave_interval(wave) : ff_wave_interval(wave) * ffd_step(step)->interval; }
static inline float ff_wave_damage_scale_at(int wave, unsigned step) {
    if (step == FF_STEP_TODAY) return ff_wave_damage_scale(wave);
    const float k = ff_wave_damage_scale(wave) + ffd_step(step)->damage_add, top = step == 0 ? FFD_STEP0_DAMAGE_MAX : FFD_DAMAGE_MAX;
    return k < FFD_DAMAGE_MIN ? FFD_DAMAGE_MIN : k > top ? top : k;
}
/* The wave whose kinds and weapons a wave of this step gets: wave + the step's reach shift, clamped to 1..10 (every kind and weapon is open by wave 10, so endless loses nothing). The composer
 * (firefight_mix.h ffm_compose_at, level.c firefight_spawn) and the director's fallback pick (ff_roster_reach_at) both use it. */
static inline int ff_kind_wave_at(int wave, unsigned step) {
    if (step == FF_STEP_TODAY) return wave;
    int w = (wave < 1 ? 1 : wave) + ffd_step(step)->reach_shift;
    return w < 1 ? 1 : w > FF_WAVES ? FF_WAVES : w;
}
/* The composer's threat budget at this step: the wave's budget x the step's units (rounded), so the extra units are of the wave's mix and not all of the cheapest kind; step 3 keeps it. */
static inline unsigned ff_budget_at(unsigned budget, unsigned step) { return step == FF_STEP_TODAY ? budget : (unsigned)((float)budget * ffd_step(step)->units + 0.5f); }
static inline unsigned ff_roster_reach_at(unsigned roster, int wave, unsigned step) { return step == FF_STEP_TODAY ? ff_roster_reach(roster, wave) : ff_roster_reach(roster, ff_kind_wave_at(wave, step)); }
static inline float ff_step_health(unsigned step) { return step == FF_STEP_TODAY ? 1.0f : ffd_step(step)->health; }
static inline float ff_step_break_s(unsigned step) { return step == 0 ? FFD_STEP0_BREAK_S : FF_BREAK_S; }   /* the rest between two waves (FFD_STEP0_BREAK_S on step 0) */
static inline unsigned ff_step_live_cap(unsigned step) { return step == FF_STEP_TODAY ? (unsigned)FF_LIVE_CAP : (unsigned)ffd_step(step)->live_cap; }
/* A closed wave's points at this step: once, where level.c adds them (rounded to the nearest point); step 3 keeps them as they are. */
static inline int ff_step_score(int points, unsigned step) {
    if (step == FF_STEP_TODAY || points <= 0) return points;
    return (int)((float)points * ffd_step(step)->score + 0.5f);
}
/* One unit of a wave: an index into the first `reach` entries, the newest weighted most (entry j weighs j + 1), from (seed, wave, n). */
static inline unsigned ff_roster_pick(uint32_t seed, int wave, unsigned n, unsigned reach) {
    if (reach <= 1u) return 0;
    const unsigned total = reach * (reach + 1u) / 2u;
    unsigned u = ff_hash(seed ^ 0x51ed270bu, wave, (int32_t)n) % total, j = 0;
    while (u > j) { u -= j + 1u; j++; }
    return j < reach ? j : reach - 1u;
}

/* ---- the director ---- */
enum { FF_DIR_PRE, FF_DIR_WAVE, FF_DIR_BREAK, FF_DIR_FINISH, FF_DIR_VICTORY };
enum { FF_EV_WAVE_START = 1, FF_EV_WAVE_END = 2, FF_EV_VICTORY = 4, FF_EV_MAYHEM = 8 };   /* MAYHEM: this wave start is a mayhem wave */
typedef struct {
    uint32_t seed;
    unsigned roster;        /* resolved roster entries */
    int state, wave;        /* wave 0: before the first */
    int endless;
    float clock;            /* seconds since the run began */
    float pre_left;         /* PRE: seconds to wave 1 */
    float wave_t;           /* seconds since this wave began */
    float next_spawn;       /* seconds to the next burst */
    float break_left;
    unsigned to_spawn, made; /* this wave's units still to make, made so far */
    int ended_wave;         /* the wave a FF_EV_WAVE_END is about (valid with the event) */
    int ended_by_timer;     /* ... it ended because 40 s passed, not because it was beaten */
    float spawn_r;          /* the arena's spawn circle */
    int mayhem;             /* the arena's wave 10 is MAYHEM (ff_arena_t.mayhem) */
    float recent[FF_SPAWN_RECENT][2];   /* SPREAD: the last spawn points (a ring) */
    unsigned recent_n, recent_at;
    unsigned step;          /* DIFFICULTY: the run's step, 0..6 (FF_STEP_TODAY from ff_dir_init; ff_dir_set_step) */
} ff_dir_t;
static inline int ff_dir_is_mayhem(const ff_dir_t *d) { return d->mayhem && d->wave >= FF_WAVES; }
static inline unsigned ff_dir_live_cap(const ff_dir_t *d) {
    const unsigned cap = ff_step_live_cap(d->step);
    return ff_dir_is_mayhem(d) ? (cap > (unsigned)FF_MAYHEM_LIVE_CAP ? cap : (unsigned)FF_MAYHEM_LIVE_CAP) : cap;
}

/* What a MAYHEM unit is made into (level.c firefight_spawn applies it, within its caps): a GIANT (the side's weakest unit, 2.4 to 5 times its size, slow, tough), a CARRIER, BIG (1.3x) or SMALL (0.7x). */
enum { FF_WISH_NORMAL, FF_WISH_GIANT, FF_WISH_CARRIER, FF_WISH_BIG, FF_WISH_SMALL };
typedef struct { unsigned roster_index; float x, y, yaw; uint8_t wish; } ff_order_t;
static inline uint8_t ff_mayhem_wish(uint32_t seed, int wave, unsigned n) {
    const unsigned u = ff_hash(seed ^ 0x3a7c15d1u, wave, (int32_t)n) % 100u;
    return u < 22u ? FF_WISH_GIANT : u < 37u ? FF_WISH_CARRIER : u < 57u ? FF_WISH_BIG : u < 77u ? FF_WISH_SMALL : FF_WISH_NORMAL;
}

static inline void ff_dir_init(ff_dir_t *d, uint32_t seed, unsigned roster, float spawn_r, int mayhem) {
    d->spawn_r = spawn_r;
    d->mayhem = mayhem;
    d->seed = seed; d->roster = roster; d->state = FF_DIR_PRE; d->wave = 0; d->endless = 0; d->clock = 0.0f;
    d->pre_left = FF_PRE_WAVE_S; d->wave_t = 0.0f; d->next_spawn = 0.0f; d->break_left = 0.0f; d->to_spawn = d->made = 0; d->ended_wave = 0; d->ended_by_timer = 0;
    d->recent_n = d->recent_at = 0;
    d->step = FF_STEP_TODAY;
}
/* DIFFICULTY: the run's step (ff_step_free for free play, ff_step_of for a contract), set once after ff_dir_init. */
static inline void ff_dir_set_step(ff_dir_t *d, unsigned step) { d->step = step < FF_STEPS ? step : (unsigned)(FF_STEPS - 1); }
/* HUNT: the wave's last few, nothing left to make: the survivors close in on the player. */
static inline int ff_dir_hunt(const ff_dir_t *d, unsigned live) {
    return (d->state == FF_DIR_WAVE || d->state == FF_DIR_FINISH) && d->to_spawn == 0 && live > 0 && live <= FF_HUNT_LIVE;
}
/* AGGRO (her OUTPOST contract 1 report 2026-10-27, MESS HALL on a10: "enemies do not run to the player unless the player runs around to find them"; Halo: DCE DEPARTURE): every live wave unit, from its
 * spawn on, knows where the player (or the nearest ally) is, refreshed every FF_HUNT_PERIOD, in every wave and with any number alive (HUNT, above, is the old rule: only the last FF_HUNT_LIVE). */
static inline int ff_dir_aggro(const ff_dir_t *d, unsigned live) {
    return (d->state == FF_DIR_WAVE || d->state == FF_DIR_FINISH) && live > 0;
}

/* Where unit n of wave w appears: on the spawn circle, away from the player; of 8 spots round a hashed start the first that is FF_SPAWN_MIN_DIST away, else the farthest. */
static inline void ff_spawn_point(uint32_t seed, int wave, unsigned n, float spawn_r, const float player[2], float out[3]) {
    const float min_dist = spawn_r * FF_SPAWN_MIN_DIST * (1.0f / FF_SPAWN_R);   /* the same share of the circle in every arena (10 of 14) */
    const float start = (float)(ff_hash(seed, wave * 131 + 7, (int32_t)n) & 0xffffu) * (6.2831853f / 65536.0f);
    float best = -1.0f, bx = spawn_r, by = 0.0f;
    for (int k = 0; k < 8; k++) {
        const shz_sincos_t sc = shz_sincosf(start + (float)k * (6.2831853f / 8.0f));
        const float x = spawn_r * sc.cos, y = spawn_r * sc.sin;
        const float d = shz_sqrtf(shz_vec2_distance_sqr(shz_vec2_init(x, y), shz_vec2_init(player[0], player[1])));   /* shz_sqrtf: 0 stays 0 */
        if (d >= min_dist) { best = d; bx = x; by = y; break; }
        if (d > best) { best = d; bx = x; by = y; }
    }
    out[0] = bx; out[1] = by;
    out[2] = shz_atan2f(player[1] - by, player[0] - bx);   /* the yaw: facing the player */
}

/* SPREAD: where unit n of wave w appears, away from the player and from the last spawn points (recent, n_recent of them). */
static inline void ff_spawn_point_spread(uint32_t seed, int wave, unsigned n, float spawn_r, const float player[2], const float (*recent)[2], unsigned n_recent, float out[3]) {
    const float k_r = spawn_r * (1.0f / FF_SPAWN_R);
    const float min_dist2 = (FF_SPAWN_MIN_DIST * k_r) * (FF_SPAWN_MIN_DIST * k_r), sep2 = (FF_SPAWN_SEP * k_r) * (FF_SPAWN_SEP * k_r);
    const uint32_t h = ff_hash(seed, wave * 131 + 7, (int32_t)n);
    const float start = (float)(h & 0xffffu) * (6.2831853f / 65536.0f);
    const unsigned first = (h >> 16) % FF_SPAWN_TRIES, step = 2u * ((h >> 20) % (FF_SPAWN_TRIES / 2u)) + 1u;   /* odd: every spot once */
    float ok_sep = -1.0f, ok_x = 0.0f, ok_y = 0.0f, far = -1.0f, far_x = spawn_r, far_y = 0.0f;
    int done = 0;
    for (unsigned i = 0; i < FF_SPAWN_TRIES && !done; i++) {
        const unsigned k = (first + i * step) % FF_SPAWN_TRIES;
        const shz_sincos_t sc = shz_sincosf(start + (float)k * (6.2831853f / (float)FF_SPAWN_TRIES));
        const float x = spawn_r * sc.cos, y = spawn_r * sc.sin;
        const float dp = shz_vec2_distance_sqr(shz_vec2_init(x, y), shz_vec2_init(player[0], player[1]));
        if (dp > far) { far = dp; far_x = x; far_y = y; }
        if (dp < min_dist2) continue;
        float s = 1e30f;
        for (unsigned r = 0; r < n_recent; r++) {
            const float dr = shz_vec2_distance_sqr(shz_vec2_init(x, y), shz_vec2_init(recent[r][0], recent[r][1]));
            if (dr < s) s = dr;
        }
        if (s > ok_sep) { ok_sep = s; ok_x = x; ok_y = y; }
        if (s >= sep2) done = 1;
    }
    const float bx = ok_sep >= 0.0f ? ok_x : far_x, by = ok_sep >= 0.0f ? ok_y : far_y;
    out[0] = bx; out[1] = by;
    out[2] = shz_atan2f(player[1] - by, player[0] - bx);
}
static inline void ff_dir_note_spawn(ff_dir_t *d, float x, float y) {
    d->recent[d->recent_at][0] = x; d->recent[d->recent_at][1] = y;
    d->recent_at = (d->recent_at + 1u) % FF_SPAWN_RECENT;
    if (d->recent_n < FF_SPAWN_RECENT) d->recent_n++;
}

static inline void ff_dir_begin_wave(ff_dir_t *d, int wave, unsigned *events) {
    d->wave = wave; d->wave_t = 0.0f; d->next_spawn = 0.5f; d->made = 0;
    d->to_spawn += ff_wave_units_at(wave, d->step) + (ff_dir_is_mayhem(d) ? (unsigned)FF_MAYHEM_EXTRA_UNITS : 0u);   /* units the safety timer left unmade are carried into the next wave */
    d->state = FF_DIR_WAVE;
    *events |= FF_EV_WAVE_START;
    if (ff_dir_is_mayhem(d)) *events |= FF_EV_MAYHEM;
}

/* One frame. live: enemies alive now (every unit made and not yet dead). Orders are appended to out (at most cap); returns their count; *events gets FF_EV_*. */
static inline unsigned ff_dir_step(ff_dir_t *d, float dt, unsigned live, const float player[2], ff_order_t *out, unsigned cap, unsigned *events) {
    unsigned n = 0;
    *events = 0;
    if (dt < 0.0f) dt = 0.0f;
    d->clock += dt;
    if (d->state == FF_DIR_PRE) {
        d->pre_left -= dt;
        if (d->pre_left <= 0.0f) ff_dir_begin_wave(d, 1, events);
        return 0;
    }
    if (d->state == FF_DIR_BREAK) {
        d->break_left -= dt;
        if (d->break_left <= 0.0f) ff_dir_begin_wave(d, d->wave + 1, events);
        return 0;
    }
    if (d->state == FF_DIR_FINISH) {   /* wave 10 is over and it was the last: the rest must die */
        if (live == 0) { d->state = FF_DIR_VICTORY; *events |= FF_EV_VICTORY; }
        return 0;
    }
    if (d->state != FF_DIR_WAVE) return 0;
    d->wave_t += dt;
    d->next_spawn -= dt;
    const unsigned reach = ff_roster_reach_at(d->roster, d->wave, d->step);
    while (d->next_spawn <= 0.0f && d->to_spawn > 0 && n < cap) {
        unsigned burst = ff_dir_is_mayhem(d) ? FF_MAYHEM_BURST : ff_wave_burst(d->wave), made_now = 0;
        const unsigned live_cap = ff_dir_live_cap(d);
        while (burst-- && d->to_spawn > 0 && n < cap && live + n < live_cap) {
            ff_order_t *o = &out[n++];
            float p[3];
            o->roster_index = ff_roster_pick(d->seed, d->wave, d->made, reach);
            o->wish = ff_dir_is_mayhem(d) ? ff_mayhem_wish(d->seed, d->wave, d->made) : (uint8_t)FF_WISH_NORMAL;
            ff_spawn_point_spread(d->seed, d->wave, d->made, d->spawn_r, player, (const float (*)[2])d->recent, d->recent_n, p);
            ff_dir_note_spawn(d, p[0], p[1]);
            o->x = p[0]; o->y = p[1]; o->yaw = p[2];
            d->made++; d->to_spawn--; made_now++;
        }
        if (!made_now) { d->next_spawn = 0.0f; break; }   /* the live cap holds the queue: try again next frame */
        d->next_spawn += ff_wave_interval_at(d->wave, d->step) * (ff_dir_is_mayhem(d) ? FF_MAYHEM_INTERVAL_K : 1.0f);
    }
    const unsigned alive = live + n;
    const int beaten = d->to_spawn == 0 && alive <= FF_CLEAR_LIVE;
    /* LAST WAVE (her OUTPOST C01 boot 2026-10-27: "wave 10 said 43 enemies remain, I killed 3 and it ended"): the safety timer moved wave 10 to FINISH with its queue unmade, and FINISH makes nothing, so the
     * victory came when the few alive died. The last wave of a run that ends (not ENDLESS) has no timer: it ends only when every unit of it, the carried ones too, is made and dead. */
    const int timed = !(d->wave >= FF_WAVES && !d->endless) && d->wave_t >= FF_WAVE_MAX_S;
    if (beaten || timed) {
        d->ended_wave = d->wave;
        d->ended_by_timer = !beaten;
        *events |= FF_EV_WAVE_END;
        if (d->wave >= FF_WAVES && !d->endless) d->state = FF_DIR_FINISH;
        else if (alive == 0 && d->to_spawn == 0) { d->state = FF_DIR_BREAK; d->break_left = ff_step_break_s(d->step); }
        else ff_dir_begin_wave(d, d->wave + 1, events);
    }
    return n;
}

/* Orders the caller could not place (no free row): back into the queue, so a unit is never lost (made only seeds the hashes: it stays). */
static inline void ff_dir_refund(ff_dir_t *d, unsigned k) { d->to_spawn += k; if (k && d->next_spawn > 0.5f) d->next_spawn = 0.5f; }

/* After the victory screen: wave 11 and on, with a breather. */
static inline void ff_dir_go_endless(ff_dir_t *d) {
    d->endless = 1;
    d->state = FF_DIR_BREAK;
    d->break_left = ff_step_break_s(d->step);
}

/* ---- style and score (user 2026-10-24) ----
 * wave score = wave * kills in the wave (a QUARANTINE sentinel counts FF_SENTINEL_SCORE_K) + health at the end of the wave (0..100) * style points of the wave * 0.14, rounded; the run's score is the sum of the waves'.
 * Style per kill: headshot 3, melee 2, grenade 2, roadkill 4, airborne 2, a weapon taken from an enemy +1; a multikill (a kill within 3 s of the last) +1 each kill after
 * the first of the run of kills; a wave with no damage taken +10 at its end. */
#define FF_STYLE_HEADSHOT 3u
#define FF_STYLE_MELEE 2u
#define FF_STYLE_GRENADE 2u
#define FF_STYLE_ROADKILL 4u
#define FF_STYLE_AIRBORNE 2u
#define FF_STYLE_LOOTED 1u
#define FF_STYLE_MULTI 1u
#define FF_STYLE_NO_DAMAGE 10u
#define FF_MULTI_WINDOW_S 3.0f
enum { FF_K_HEADSHOT = 1, FF_K_MELEE = 2, FF_K_GRENADE = 4, FF_K_ROADKILL = 8, FF_K_AIRBORNE = 16, FF_K_LOOTED = 32,
       FF_K_PLAIN = 64 };   /* FF_K_PLAIN: the player made the kill, whatever else it was: the caller always sets it for his kills, so a plain bullet chains a multikill too */
/* the callouts a kill earns, as a bit set for the screen text */
enum { FF_C_MAYHEM = 256, FF_C_HEADSHOT = 1, FF_C_MELEE = 2, FF_C_GRENADE = 4, FF_C_ROADKILL = 8, FF_C_AIRBORNE = 16, FF_C_LOOTED = 32, FF_C_MULTIKILL = 64, FF_C_NO_DAMAGE = 128 };

typedef struct {
    unsigned kills, style;
    unsigned kill_pts;      /* the kills the score counts: a QUARANTINE sentinel FF_SENTINEL_SCORE_K, every other kill 1 */
    unsigned run;           /* kills in the current multikill run */
    float last_kill;        /* clock of the last kill, negative: none */
    int damaged;
} ff_wave_t;

static inline void ff_wave_reset(ff_wave_t *w) { w->kills = w->style = w->run = w->kill_pts = 0; w->last_kill = -100.0f; w->damaged = 0; }

/* A kill at clock `now`. flags: FF_K_*, 0 when the player did not make it (it still counts as a kill of the wave, with no style). Returns the style points earned
 * and sets *callouts (FF_C_* bits). */
static inline unsigned ff_wave_kill_weighted(ff_wave_t *w, float now, unsigned flags, unsigned weight, unsigned *callouts) {
    unsigned pts = 0, c = 0;
    w->kills++;
    w->kill_pts += weight;
    if (flags & FF_K_HEADSHOT) { pts += FF_STYLE_HEADSHOT; c |= FF_C_HEADSHOT; }
    if (flags & FF_K_MELEE) { pts += FF_STYLE_MELEE; c |= FF_C_MELEE; }
    if (flags & FF_K_GRENADE) { pts += FF_STYLE_GRENADE; c |= FF_C_GRENADE; }
    if (flags & FF_K_ROADKILL) { pts += FF_STYLE_ROADKILL; c |= FF_C_ROADKILL; }
    if (flags & FF_K_AIRBORNE) { pts += FF_STYLE_AIRBORNE; c |= FF_C_AIRBORNE; }
    if (flags & FF_K_LOOTED) { pts += FF_STYLE_LOOTED; c |= FF_C_LOOTED; }
    if (flags) {   /* the multikill chain is the player's: a run of his kills each within 3 s of the one before */
        if (now - w->last_kill <= FF_MULTI_WINDOW_S) w->run++; else w->run = 1;
        w->last_kill = now;
        if (w->run >= 2) { pts += FF_STYLE_MULTI; c |= FF_C_MULTIKILL; }
    }
    w->style += pts;
    *callouts = c;
    return pts;
}
static inline unsigned ff_wave_kill(ff_wave_t *w, float now, unsigned flags, unsigned *callouts) { return ff_wave_kill_weighted(w, now, flags, 1u, callouts); }
static inline int ff_wave_score(int wave, unsigned kills, float health_end, unsigned style) {
    if (health_end < 0.0f) health_end = 0.0f;
    if (health_end > 100.0f) health_end = 100.0f;
    return (int)((float)wave * (float)kills + health_end * (float)style * 0.14f + 0.5f);
}
/* The end of a wave: the no damage bonus joins the style, the wave's score is returned (and *callouts says NO DAMAGE). */
static inline int ff_wave_close(ff_wave_t *w, int wave, float health_end, unsigned *callouts) {
    *callouts = 0;
    if (!w->damaged) { w->style += FF_STYLE_NO_DAMAGE; *callouts = FF_C_NO_DAMAGE; }
    return ff_wave_score(wave, w->kill_pts, health_end, w->style);
}

#endif
