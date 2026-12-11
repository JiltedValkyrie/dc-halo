/* OUTPOST O3, the bots' skills (docs/archive/outpost/OUTPOST.md 3.1 and 8). Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight, no bots, no roster and no skills.
 * A skill is a handful of numbers the bot AI already has (src/firefight_allies.h tactics, firefight_hog.h seats, the revive circle, gameplay.c's speed and aim scales):
 * nothing new is simulated. Portable (no KOS), host tested by tests/firefight_skills_test.c.
 *
 * One record per match slot (ffa_t.skill, set once a run after ffa_init by ffs_resolve). An all-zero record is today's FIREFIGHT bot: every getter falls back to the
 * firefight_allies.h constant, so a build without OUTPOST (OUTPOST_RELEASE 0) or a record nobody filled plays exactly as before.
 *
 * The capped stats (move speed, accuracy, turret aim, revive time) are not numbers of this file: they come from 03's src/outpost_caps.h (oc_bonus, one table, one clamp:
 * +10 % each, revive time -40 % at most). This file only says which OC_SK_* flag a skill holds and adds the marine rule, which is a penalty, not a bonus:
 * a marine who is not one of the three main companions walks at 0.9 and has 0.8 of the health and shield (3.1; the companions keep today's numbers, section 8). */
#ifndef DCE_FIREFIGHT_ALLIES_SKILLS_H
#define DCE_FIREFIGHT_ALLIES_SKILLS_H

#include <stdint.h>
#include <string.h>
#include "outpost_caps.h"
#include "dce_mem.h"

enum { FFS_NONE, FFS_DRIVER, FFS_GUNNER, FFS_SNIPER, FFS_MEDIC, FFS_SHOTGUN, FFS_RUNNER, FFS_ANCHOR, FFS_SCOUT, FFS_DEMO, FFS_ENGINEER, FFS_RIFLEMAN, FFS_MARKSMAN, FFS_SKILLS };
enum { FFS_SPARTAN, FFS_MARINE };
/* weapon kinds, the order of weapon.h WPN_* (level.c asserts it): the bot's preference picks the stand-in actor variant that carries it, when the host has one */
enum { FFS_W_PISTOL, FFS_W_RIFLE, FFS_W_PLASMA_PISTOL, FFS_W_PLASMA_RIFLE, FFS_W_SNIPER, FFS_W_SHOTGUN, FFS_W_ROCKET, FFS_W_NEEDLER, FFS_WEAPONS };
#define FFS_NO_WEAPON 0xFFu
#define FFS_W_SMG FFS_W_PLASMA_RIFLE   /* the plan's "SMG-class": Halo CE has no SMG; the plasma rifle is its automatic short-range gun */

/* what a skill does beyond the numbers below */
#define FFS_F_REVIVE_BOTS    0x01u   /* MEDIC: goes to a downed bot's body too (the others leave a downed bot to the player) */
#define FFS_F_TURRET_FIRST   0x02u   /* GUNNER: takes the gunner seat before a REFUSES bot (firefight_hog.h ffh_rank) */
#define FFS_F_FLANK          0x04u   /* RUNNER: keeps sidestepping round the enemy, never the crouched stand */
#define FFS_F_HOLD_POINT     0x08u   /* ANCHOR: a short leash and short steps: it holds where the squad is */
#define FFS_F_CALLOUT_HIDDEN 0x10u   /* ANCHOR: calls out hidden enemies (a chat hook for 83: ffs_has) */
#define FFS_F_SPOTTER        0x20u   /* SCOUT: the first sighting call-out (a chat hook for 83) */
#define FFS_F_REFILL         0x40u   /* ENGINEER: refills the player's ammo when idle (ffs_refill_step), and the MOTOR POOL discount (outpost_base.h) */

#define FFS_MARINE_SPEED 0.9f
#define FFS_MARINE_HEALTH 0.8f
#define FFS_REFILL_NEAR_WU 3.0f      /* ENGINEER: within this of the player ... */
#define FFS_REFILL_CALM_WU 15.0f     /* ... with no enemy within this of it ... */
#define FFS_REFILL_SECONDS 4.0f      /* ... for this long: one refill, at most once a wave */

/* The 12 skills (3.1). Distances in wu; 0 = the firefight_allies.h default (fight 10, too close 4, leash +12, strafe 2.5). drive_skill 0..3 breaks a tie between bots
 * of the same driving rank (the higher drives); drive_pref is the roster row's, not the skill's. The plan's "holds back 12 wu" (SNIPER) is its fight range 10 + 12. */
typedef struct {
    const char *word;            /* the card's skill word */
    uint8_t weapon;              /* the weapon a bot of this skill prefers when its roster row names none */
    uint8_t drive_skill, flags, oc_skill, grenades_add;
    float fight_wu, too_close_wu, leash_extra_wu, strafe_wu;
} ffs_skill_t;
static const ffs_skill_t ffs_skills[FFS_SKILLS] = {
    [FFS_NONE]     = { "",         FFS_NO_WEAPON,   0, 0, 0, 0, 0.0f, 0.0f, 0.0f, 0.0f },
    [FFS_DRIVER]   = { "DRIVER",   FFS_W_RIFLE,     3, 0, 0, 0, 0.0f, 0.0f, 0.0f, 0.0f },
    [FFS_GUNNER]   = { "GUNNER",   FFS_W_RIFLE,     1, FFS_F_TURRET_FIRST, OC_SK_GUNNER, 0, 0.0f, 0.0f, 0.0f, 0.0f },
    [FFS_SNIPER]   = { "SNIPER",   FFS_W_SNIPER,    0, 0, 0, 0, 22.0f, 10.0f, 18.0f, 0.0f },
    [FFS_MEDIC]    = { "MEDIC",    FFS_W_PISTOL,    1, FFS_F_REVIVE_BOTS, OC_SK_MEDIC, 0, 0.0f, 0.0f, 0.0f, 0.0f },
    [FFS_SHOTGUN]  = { "SHOTGUN",  FFS_W_SHOTGUN,   1, 0, 0, 0, 4.5f, 1.5f, 16.0f, 0.0f },
    [FFS_RUNNER]   = { "RUNNER",   FFS_W_SMG,       1, FFS_F_FLANK, OC_SK_RUNNER, 0, 7.0f, 0.0f, 0.0f, 5.0f },
    [FFS_ANCHOR]   = { "ANCHOR",   FFS_W_RIFLE,     1, FFS_F_HOLD_POINT | FFS_F_CALLOUT_HIDDEN, 0, 0, 0.0f, 0.0f, 4.0f, 1.2f },
    [FFS_SCOUT]    = { "SCOUT",    FFS_W_RIFLE,     1, FFS_F_SPOTTER, 0, 0, 0.0f, 0.0f, 0.0f, 0.0f },
    [FFS_DEMO]     = { "DEMO",     FFS_W_ROCKET,    1, 0, 0, 1, 0.0f, 0.0f, 0.0f, 0.0f },
    [FFS_ENGINEER] = { "ENGINEER", FFS_W_RIFLE,     2, FFS_F_REFILL, 0, 0, 0.0f, 0.0f, 0.0f, 0.0f },
    [FFS_RIFLEMAN] = { "RIFLEMAN", FFS_W_RIFLE,     1, 0, 0, 0, 0.0f, 0.0f, 0.0f, 0.0f },
    [FFS_MARKSMAN] = { "MARKSMAN", FFS_W_PISTOL,    1, 0, 0, 0, 14.0f, 0.0f, 0.0f, 0.0f },
};

/* One match slot, resolved. Factors are multipliers on today's number (0 reads as 1). */
typedef struct {
    uint8_t skill, kind, weapon, drive_pref, drive_skill, flags, grenades_add, oc_skill;
    float fight_wu, too_close_wu, leash_extra_wu, strafe_wu;
    float speed, health;          /* the actor's walk speed and its health / shield maxima */
    float revive_time;            /* the time this bot takes to revive a body (OC_REVIVE_TIME: MEDIC, MED BAY, affinity T4) */
    float aim_error, turret_error;/* the burst / projectile error on foot (OC_ACCURACY) and from a vehicle gun (OC_TURRET_AIM): smaller is better */
} ffs_bot_t;

/* What a slot is: the roster row's skill, kind and weapon (FFS_NO_WEAPON: the skill's), drive_pref and drive_skill (0xFF: the skill's); companion 1 for REEF / KILN / QUILL
 * (no marine penalty); affinity the bot's tier 0..4 (83's O7); medbay the MED BAY level 0..3 (outpost_base.h); outpost 0 = an all-zero record (today's bot). */
typedef struct { uint8_t skill, kind, weapon, drive_pref, companion, affinity, medbay, drive_skill; } ffs_row_t;
#define FFS_NO_DRIVE_SKILL 0xFFu
/* A row from the roster's numbers (src/outpost_roster_data.h: skill OPR_SKILL_* = this file's FFS_* - 1, the weapon in WPN_ order, drive_pref FFB_PREF_*, drive_skill 0..3). */
static inline ffs_row_t ffs_row_from_roster(unsigned opr_skill, int marine, unsigned weapon, unsigned drive_pref, unsigned drive_skill, int companion) {
    ffs_row_t r;
    dce_memset(&r, 0, sizeof(r));
    r.skill = (uint8_t)(opr_skill + 1u < FFS_SKILLS ? opr_skill + 1u : FFS_NONE);
    r.kind = (uint8_t)(marine ? FFS_MARINE : FFS_SPARTAN);
    r.weapon = (uint8_t)(weapon < FFS_WEAPONS ? weapon : FFS_NO_WEAPON);
    r.drive_pref = (uint8_t)drive_pref; r.drive_skill = (uint8_t)(drive_skill <= 3u ? drive_skill : FFS_NO_DRIVE_SKILL);
    r.companion = (uint8_t)(companion != 0);
    return r;
}

static inline float ffs_or(float v, float dflt) { return v > 0.0f ? v : dflt; }

static inline void ffs_resolve(int outpost, const ffs_row_t *r, ffs_bot_t *out) {
    dce_memset(out, 0, sizeof(*out));
    if (!outpost || !r || r->skill >= FFS_SKILLS) return;
    const ffs_skill_t *s = &ffs_skills[r->skill];
    out->skill = r->skill; out->kind = r->kind; out->drive_pref = r->drive_pref;
    out->weapon = r->weapon != FFS_NO_WEAPON ? r->weapon : s->weapon;
    out->drive_skill = r->drive_skill <= 3u ? r->drive_skill : s->drive_skill; out->flags = s->flags; out->grenades_add = s->grenades_add; out->oc_skill = s->oc_skill;
    out->fight_wu = s->fight_wu; out->too_close_wu = s->too_close_wu; out->leash_extra_wu = s->leash_extra_wu; out->strafe_wu = s->strafe_wu;
    const oc_levels_t lv = { 0, r->medbay, r->affinity, s->oc_skill };
    const int marine = r->kind == FFS_MARINE && !r->companion;
    out->speed = oc_factor(OC_MOVE_SPEED, oc_bonus(1, OC_MOVE_SPEED, OC_WHO_BOT, &lv)) * (marine ? FFS_MARINE_SPEED : 1.0f);
    out->health = marine ? FFS_MARINE_HEALTH : 1.0f;
    out->revive_time = oc_factor(OC_REVIVE_TIME, oc_bonus(1, OC_REVIVE_TIME, OC_WHO_BOT, &lv));
    out->aim_error = 1.0f / oc_factor(OC_ACCURACY, oc_bonus(1, OC_ACCURACY, OC_WHO_BOT, &lv));      /* +10 % accuracy = the error / 1.1 */
    out->turret_error = 1.0f / oc_factor(OC_TURRET_AIM, oc_bonus(1, OC_TURRET_AIM, OC_WHO_BOT, &lv));
}
/* The player's own revive time (MED BAY only: the player has no skill and no affinity of his own). 1 outside OUTPOST. */
static inline float ffs_player_revive_time(int outpost, unsigned medbay) {
    const oc_levels_t lv = { 0, (uint8_t)medbay, 0, 0 };
    return oc_factor(OC_REVIVE_TIME, oc_bonus(outpost, OC_REVIVE_TIME, OC_WHO_PLAYER, &lv));
}

static inline int ffs_has(const ffs_bot_t *b, unsigned flag) { return b && (b->flags & flag) != 0; }
static inline float ffs_fight_wu(const ffs_bot_t *b, float dflt) { return b ? ffs_or(b->fight_wu, dflt) : dflt; }
static inline float ffs_too_close_wu(const ffs_bot_t *b, float dflt) { return b ? ffs_or(b->too_close_wu, dflt) : dflt; }
static inline float ffs_leash_extra_wu(const ffs_bot_t *b, float dflt) { return b ? ffs_or(b->leash_extra_wu, dflt) : dflt; }
static inline float ffs_strafe_wu(const ffs_bot_t *b, float dflt) { return b ? ffs_or(b->strafe_wu, dflt) : dflt; }
static inline float ffs_revive_time(const ffs_bot_t *b) { return b ? ffs_or(b->revive_time, 1.0f) : 1.0f; }

/* The stand-in actor variant that carries a weapon kind: the tag name's suffix (floodcombat_human has assault rifle, pistol, shotgun, rocket launcher (c40), needler,
 * plasma pistol, plasma rifle; b30's marine_armored only the assault rifle; no FIREFIGHT host has a sniper variant, so a SNIPER keeps the slot's own and its range). */
static inline const char *ffs_variant_suffix(unsigned weapon) {
    static const char *const s[FFS_WEAPONS] = { " pistol", " assault rifle", " plasma pistol", " plasma rifle", " sniper rifle", " shotgun", " rocket launcher", " needler" };
    return weapon < FFS_WEAPONS ? s[weapon] : NULL;
}

/* ENGINEER: seconds near the player with no enemy about; 1 the tick a refill is due (then not again until ffs_refill_wave). */
typedef struct { float calm; uint8_t done; } ffs_refill_t;
static inline int ffs_refill_step(ffs_refill_t *r, const ffs_bot_t *b, float dt, float to_player_wu, float enemy_wu) {
    if (!ffs_has(b, FFS_F_REFILL) || r->done) { r->calm = 0.0f; return 0; }
    if (to_player_wu > FFS_REFILL_NEAR_WU || enemy_wu < FFS_REFILL_CALM_WU) { r->calm = 0.0f; return 0; }
    r->calm += dt;
    if (r->calm < FFS_REFILL_SECONDS) return 0;
    r->calm = 0.0f; r->done = 1;
    return 1;
}
static inline void ffs_refill_wave(ffs_refill_t *r) { r->done = 0; r->calm = 0.0f; }

#endif
