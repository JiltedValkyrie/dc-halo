/* MULTIPLAYER bots: the trigger finger of one bot (B7, docs/archive/multiplayer/MP_PORT_PLAN.md; tracker F15). Pure and portable (no KOS), host tested
 * by tests/mp_bot_gun_test.c (tests/test_mp_engine.py).
 *
 * DEPARTURE, no OpenCE source (OpenCE has no bots). Lead ruling 2026-11-03, shape per Senior: a bot fires through fire_as_actor (gameplay.c, S5b: weapon
 * tag, trigger, origin, direction, owner slot), which reuses ONLY the trigger's projectile spawn. NOT the player's singleton weapon path (view model, HUD,
 * recoil, camera, listener): this header keeps the per-bot rounds / reserve / reload counters that path would have kept. Damage is the player's 1.0;
 * the match's one multiplier is gameplay_mp_t.damage_scale (applied once, gameplay.c). Aim error and reaction come from the skill table (mp_bot.h).
 * Guns a bot uses: rifle class (automatic), pistol, rocket launcher, shotgun; #169 S4 (Valkyrie / Tango): the sniper rifle, a far gun only (mp_bot_inv.h
 * mp_inv_step: in hand only for a target past MP_BOT_SNIPER_FAR_WU, taken only by a persona that prefers it; a bot has no view, so no zoom state: the zoom levels
 * only name the class). #230 (her 'if they find a big gun, try it'): the plasma rifle and plasma pistol are MP_GUN_PLASMA, the player's heat rules (weapon.c fire,
 * weapons.c:2648 / :3077 / :3142): heat per round up to the overheat, then no shot until it falls under heat_recovery, heat_loss_per_second each tick in hand; their
 * battery (no magazine) is rounds in thousandths of age (age_per_round a shot, weapons.c:2677 no shot at full age), no reload. A bot taps the plasma pistol (never a charged
 * shot). DEPARTURE: no age heat-recovery penalty or misfire. Refused (never picked up, never fired): other heat weapons, other charge triggers, any other gun with two or more zoom levels. The level fills mp_bot_gun_t from weapons.bin (weapon.h trigger / magazine rows); mp_bot_gun_t and
 * mp_bot_trigger_t live beside the bot (mp_bot_t keeps its size).
 * The Halo 2 energy sword is MP_GUN_MELEE: a press is a swing (mp_bot_swing), the next once the
 * swing has run; the level lands the blow, a lunge or a slice. Each landed blow spends
 * MP_BOT_SWORD_HIT of the battery (the trigger's rounds, thousandths); a spent sword does not
 * swing and is put away like a dry gun (mp_bot_inv.h). */
#ifndef MP_BOT_GUN_H
#define MP_BOT_GUN_H

#include <stdint.h>
#include <string.h>
#include "dce_mem.h"

/* Higher is picked first (rifle, pistol, rocket, shotgun); the sniper ranks last when idle
 * (mp_bot_gun_rank). */
enum {
    MP_GUN_REFUSED,
    MP_GUN_SHOTGUN,
    MP_GUN_ROCKET,
    MP_GUN_PISTOL,
    MP_GUN_RIFLE,
    MP_GUN_SNIPER,
    MP_GUN_PLASMA,
    MP_GUN_MELEE,
    MP_GUN_CLASSES
};
static inline int mp_bot_gun_rank(unsigned cls) { return cls == MP_GUN_SNIPER ? 0 : cls == MP_GUN_PLASMA ? MP_GUN_PISTOL : (int)cls; }   /* the idle swap's order: the sniper never comes out for nothing; #230 plasma as the pistol */
#define MP_BOT_BATTERY 1000   /* #230: a battery gun's rounds: thousandths of its age left */
#define MP_BOT_SWORD_HIT 100  /* thousandths of battery one landed sword blow spends */

typedef struct {   /* one weapon as a bot sees it: the level's numbers from weapons.bin */
    float rate_of_fire;          /* trigger shots a second: the SUSTAINED rate (a ramping trigger, the AR: its maximum; the fill code says which it took) */
    float heat_per_round;        /* > 0: a heat weapon (refused) */
    uint16_t charging_ticks;     /* > 0: a charge trigger (refused) */
    uint8_t zoom_levels;         /* >= 2: the sniper rifle (refused) */
    uint8_t automatic;           /* 1: held trigger repeats (rifle class); 0: a press a shot */
    int16_t magazine;            /* rounds loaded maximum; 0: no magazine (refused) */
    int16_t rounds_per_shot;     /* 1 for every gun a bot keeps (the shotgun too: fire_as_actor spawns its projectiles-per-shot pellets with spread for one round) */
    /* reload_ticks: the sword's swing, ticks (MP_GUN_MELEE) */
    int16_t reload_ticks;        /* a reload, ticks; per_round: a shell, ticks (the shotgun: shells missing x this) */
    int16_t total_max;           /* rounds_total_maximum: loaded + reserve never above this (mp_bot_inv.h ammo take) */
    uint8_t cls;                 /* MP_GUN_*: the level's kind table (the AR / pistol / rocket launcher / shotgun rows; the rocket: magazine 2, about 3 s) */
    uint8_t per_round;           /* 1: the reload loads one round at a time (the shotgun) */
    uint8_t battery;             /* #230: 1 a plasma gun's battery (magazine MP_BOT_BATTERY, rounds_per_shot its age a shot, no reserve) */
    int16_t heat_m, cool_m, over_m, recover_m;   /* #230 heat, thousandths: a round's heat, the fall a tick in hand, the overheat, the recovery (0 heat_m: no heat) */
} mp_bot_gun_t;

typedef struct {   /* one bot's trigger: 12 B a bot, 84 B for 7 */
    int16_t rounds, reserve;
    float next;                  /* the tick the next shot is allowed (fractional: 30 / rate) */
    int16_t reload_left;         /* ticks left of a running reload (0: none); the level calls mp_bot_trigger every tick of a live bot */
    uint8_t held, hot;           /* held: the trigger was down last tick (a semi gun needs one release per shot); hot: #230 overheated */
    int16_t heat;                /* #230: thousandths */
} mp_bot_trigger_t;

/* The gun a bot will carry: refused guns score 0 (a heat or charge gun, or a zoom gun that is not the sniper class, is never picked up or fired). */
static inline int mp_bot_gun_class(const mp_bot_gun_t *g) {
    if (g && g->cls == MP_GUN_MELEE)
        return g->reload_ticks > 0 ? MP_GUN_MELEE : MP_GUN_REFUSED;
    if (!g || (g->cls != MP_GUN_PLASMA && (g->heat_per_round > 0.0f || g->charging_ticks)) || (g->zoom_levels >= 2 && g->cls != MP_GUN_SNIPER) || g->magazine <= 0 || g->rounds_per_shot <= 0 ||
        g->rate_of_fire <= 0.0f) return MP_GUN_REFUSED;
    return g->cls;
}

static inline void mp_bot_trigger_arm(mp_bot_trigger_t *t, int rounds, int reserve) {   /* a new gun in hand (spawn loadout, pickup or swap): a running reload is dropped */
    dce_memset(t, 0, sizeof(*t));
    t->rounds = (int16_t)rounds;
    t->reserve = (int16_t)reserve;
}

/* A landed sword blow spends one hit of the battery. */
static inline void mp_bot_sword_hit(mp_bot_trigger_t *t) {
    t->rounds = (int16_t)(t->rounds > MP_BOT_SWORD_HIT ? t->rounds - MP_BOT_SWORD_HIT : 0);
}

static inline int mp_bot_sword_spent(const mp_bot_trigger_t *t) {
    return t->rounds <= 0;
}

/* A sword press: 1 a swing starts this tick; a spent sword never swings. */
static inline int mp_bot_swing(mp_bot_trigger_t *t, const mp_bot_gun_t *g, int want,
                               int32_t tick) {
    t->held = (uint8_t)(want != 0);
    if (!want || t->next > (float)tick || mp_bot_sword_spent(t))
        return 0;
    t->next = (float)(tick + g->reload_ticks);
    return 1;
}

/* One tick of a bot's trigger (call it every tick the bot is alive). want: mp_bot_out_t.fire this tick. Returns the shots to spawn this tick through
 * fire_as_actor (0 or more: above 30 shots a second a rifle fires two in some ticks). Empty: a reload starts, out of reserve: nothing. A semi gun fires on the press only, so the
 * bot lets go a tick between shots (its fastest rate is half the tick rate, never faster than the gun). */
static inline int mp_bot_trigger(mp_bot_trigger_t *t, const mp_bot_gun_t *g, int want, int32_t tick) {
    if (mp_bot_gun_class(g) == MP_GUN_REFUSED) { t->held = 0; return 0; }
    if (g->cls == MP_GUN_MELEE)
        return mp_bot_swing(t, g, want, tick);
    if (g->heat_m) {   /* #230: the heat falls every tick in hand (weapon.c:1215-1219, weapons.c:3142); overheated, no shot until under the recovery */
        t->heat = (int16_t)(t->heat > g->cool_m ? t->heat - g->cool_m : 0);
        if (t->hot && t->heat < g->recover_m) t->hot = 0;
        if (t->hot) { t->held = 0; return 0; }
    }
    if (t->reload_left > 0) {
        t->held = 0;
        if (--t->reload_left > 0) return 0;
        const int16_t take = (int16_t)(g->magazine - t->rounds < t->reserve ? g->magazine - t->rounds : t->reserve);
        t->rounds = (int16_t)(t->rounds + take); t->reserve = (int16_t)(t->reserve - take);
        t->next = (float)tick;
        return 0;   /* the magazine is in: the next tick may fire */
    }
    if (t->rounds < g->rounds_per_shot) {   /* empty: reload when the reserve can fill a shot */
        t->held = 0;
        if (t->reserve >= g->rounds_per_shot) {
            const int missing = g->magazine - t->rounds < t->reserve ? g->magazine - t->rounds : t->reserve;
            const int ticks = g->per_round ? missing * g->reload_ticks : g->reload_ticks;
            t->reload_left = (int16_t)(ticks > 0 ? (ticks < 0x7fff ? ticks : 0x7fff) : 1);
        }
        return 0;
    }
    const int was = t->held;
    t->held = (uint8_t)(want != 0);
    if (!want) { if (t->next < (float)tick) t->next = (float)tick; return 0; }
    if (!g->automatic && was) { t->held = 0; return 0; }   /* semi: one press, one shot; this tick it lets go */
    const float step = 30.0f / g->rate_of_fire;
    if (t->next < (float)tick) t->next = (float)tick;   /* #97: no backlog. A trigger armed at spawn (next 0) or swapped back in (its old tick) owed every shot since then and
                                                           * fired them 4 a tick (120 a second) until the magazine was empty; weapons.c:1960-1990 counts the idle ticks since the last shot only */
    int shots = 0;
    while (t->next < (float)tick + 0.999f && t->rounds >= g->rounds_per_shot && shots < 4) {
        shots++;
        t->rounds = (int16_t)(t->rounds - g->rounds_per_shot);
        t->next += step;
        if (g->heat_m) {   /* #230: weapon.c:1165 heat a round, :1181 the overheat */
            const int h = t->heat + g->heat_m;
            t->heat = (int16_t)(h < MP_BOT_BATTERY ? h : MP_BOT_BATTERY);
            if (t->heat >= g->over_m) { t->hot = 1; break; }
        }
        if (!g->automatic) break;
    }
    if (!g->automatic && !shots) t->held = 0;   /* pressed before the gun was ready: the press is not spent */
    return shots;
}

#endif
