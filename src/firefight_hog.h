/* FIREFIGHT / OUTPOST, the bots and the Warthog (HOGDRV). Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight and no bots, and its Warthog has no AI
 * driver (ai/actors.c :1588-1636: the driver kind is `unknown`, a passenger; the campaign keeps that). In FIREFIGHT a bot at the wheel drives
 * (src/vehicle_ai.c vehicle_ai_move_directional, installed by level_firefight through vehicle_ai_dce_kind_hook), as Halo 2's marines do.
 *
 * This is the seat choice only: who boards which seat, who gets out. Portable (no KOS, no level state), host tested by tests/firefight_hog_test.c.
 * The level fills one ffh_in_t a check (every VEHICLE_IMPROMPTU_PERIOD ticks is enough) and acts on the plans: BOARD walks the bot to the seat
 * (vehicle_board_impromptu, 9c P3, or vehicle_enter_actor when it stands at the door), EXIT gets it out (vehicle_exit_actor), driver_hold stops the bot
 * driver (vehicle_ai_go_to to its own position). The player takes any seat he likes: one a bot holds is freed by 9c P1 (vehicle_evict_request), and
 * the plan answers EXIT for that bot.
 *
 * Rules (docs/archive/firefight/FIREFIGHT_BOTS.md, the drive trait; 83's chat orders FFB_DRIVE_*):
 *   - bots board only while the player rides (any seat), or when an order sends one to the wheel (DRIVE, PICK_UP);
 *   - the driver seat, if the player does not hold it: an ordered DRIVE / PICK_UP bot first, then LOVES, then IF_NOBODY; REFUSES never takes it unordered;
 *   - the gunner seat, if the player does not hold it: an ordered GUNNER bot first, then REFUSES (rides the gun and is happy), then IF_NOBODY, then LOVES;
 *   - then the passenger seat (9c P2: a passenger fires its own weapon) for the nearest bot left;
 *   - ties: the nearer bot (9c P3's seat weight 10 / (d + 1) orders them the same way); only bots within FFH_BOARD_WU board;
 *   - a hurt bot gets out for a health or shield pack near the stopped vehicle and boards again after (heal, firefight_heal.h ffhl_seat);
 *   - a seated bot keeps its seat (no musical chairs); it gets out on GET_OUT, when it is the chosen reviver of the downed player (the revive needs a new
 *     plan, not ffa_steer), when the vehicle is dead or upside down, when the player takes its seat, or when the player has left and no DRIVE / PICK_UP
 *     order keeps it at the wheel;
 *   - STOP: the bot driver holds where it is (driver_hold).
 * Death in a seat (FFVEH0): level.c vehicle_riders_frame frees the seat of a GP_DEAD rider, bot rows included (combat_event skips bots). A bot or the
 * player downed in a vehicle keeps the revive circle where it died: ffa_bot_died / ffa_player_died copy the position once, so the body is revivable
 * there only, not where the vehicle goes on to (accepted for v1). */
#ifndef DCE_FIREFIGHT_HOG_H
#define DCE_FIREFIGHT_HOG_H

#include <stdint.h>
#include <string.h>
#include "firefight_allies.h"   /* FFA_BOTS, FFB_DRIVE_* */
#include "firefight_bots.h"     /* FFB_PREF_* */
#include "dce_mem.h"

#define FFH_BOARD_WU 25.0f
enum { FFH_ROLE_DRIVER, FFH_ROLE_GUNNER, FFH_ROLE_PASSENGER, FFH_ROLES };
enum { FFH_STAY, FFH_BOARD, FFH_EXIT };
typedef struct {
    uint8_t alive;          /* FFA_ALIVE with an actor */
    int8_t role;            /* the role it holds now, -1 on foot */
    uint8_t drive_pref;     /* ffb_person_t.drive_pref: FFB_PREF_* */
    uint8_t order;          /* ffb_orders_t.vehicle: FFB_DRIVE_* */
    uint8_t reviver;        /* ffa_pick_reviver chose it for the downed player */
    float dist;             /* wu to the vehicle */
    uint8_t drive_skill;    /* OUTPOST O3 (ffs_bot_t): 0..3, the higher takes the wheel when two bots have the same rank; 0 for both = the nearer, as before */
    uint8_t turret_first;   /* OUTPOST O3 GUNNER (FFS_F_TURRET_FIRST): the gunner seat ranks it with a REFUSES bot, and first of those */
    uint8_t heal;           /* firefight_heal.h ffhl_seat: it gets out (or stays out) for a health or shield pack; boards again when it is done */
} ffh_bot_t;
typedef struct {
    int8_t player_role;     /* the player's role in this vehicle, -1 not in it */
    uint8_t has[FFH_ROLES]; /* the vehicle has that seat */
    uint8_t taken[FFH_ROLES];   /* a rider that is no bot holds it (a marine, a script) */
    uint8_t usable;         /* not dead, upright (vehicle_t: not VEH_F_DEAD, up.k > 0) */
} ffh_in_t;
typedef struct { uint8_t act; int8_t role; } ffh_plan_t;
typedef struct { ffh_plan_t bot[FFA_BOTS]; uint8_t driver_hold; } ffh_out_t;

/* Riders do not leave a moving Warthog (hardware report 2026-10-26: "ally jumped out when I did while it was still rolling and got ran over").
 * OpenCE: physics.c:1136-1142 a biped the vehicle touches is hurt when the vehicle's speed is over 0.0667 wu a tick (2 wu a second) or the two move apart faster than
 * 0.033 wu a tick, unless it left THAT vehicle less than 90 ticks ago (units.c:3245-3246 last_vehicle_index / game_time_at_last_vehicle_exit). OpenCE's AI has no rule
 * against leaving a moving vehicle (ai/actions.c:4185 only wants out for an enemy player prop, the eviction stimulus, a delayed attached projectile); the port's
 * FIREFIGHT bots leave when the player does (ffh_assign), so this is a Halo: DCE DEPARTURE (FIREFIGHT / OUTPOST only): a bot's exit waits until the vehicle is at the
 * run-over speed or slower, unless the vehicle is unusable (destroyed, flipped: the rider is ejected there anyway), and never longer than FFH_EXIT_FORCE_TICKS (5 s: a hog
 * that cannot slow down, pinned or held at speed by its driver, must not keep a bot in it for good; the 90 tick grace of vehicle_exit_graced covers that exit). The driver
 * brakes meanwhile (level.c firefight_hog_seats). */
#define FFH_EXIT_STOP_WU 2.0f        /* wu a second: physics.c:1141 0.0667 wu a tick */
#define FFH_EXIT_FORCE_TICKS 150     /* 5 s at 30 Hz */
static inline int ffh_exit_ok(int usable, float speed_wu_s, int waited_ticks) { return !usable || speed_wu_s <= FFH_EXIT_STOP_WU || waited_ticks >= FFH_EXIT_FORCE_TICKS; }

/* lower first; 255 never */
static inline unsigned ffh_rank(const ffh_bot_t *b, int role) {
    if (role == FFH_ROLE_DRIVER) {
        if (b->order == FFB_DRIVE_DRIVE || b->order == FFB_DRIVE_PICK_UP) return 0;
        if (b->order == FFB_DRIVE_GUNNER) return 255;
        return b->drive_pref == FFB_PREF_LOVES ? 1 : b->drive_pref == FFB_PREF_IF_NOBODY ? 2 : 255;
    }
    if (role == FFH_ROLE_GUNNER) {
        if (b->order == FFB_DRIVE_GUNNER) return 0;
        if (b->turret_first) return 1;
        return b->drive_pref == FFB_PREF_REFUSES ? 1 : b->drive_pref == FFB_PREF_IF_NOBODY ? 2 : 3;
    }
    return 0;
}

static inline void ffh_assign(const ffh_in_t *in, const ffh_bot_t bot[FFA_BOTS], ffh_out_t *out) {
    dce_memset(out, 0, sizeof(*out));
    uint8_t held[FFH_ROLES] = { 0, 0, 0 };
    int ordered_wheel = 0;
    for (unsigned i = 0; i < FFA_BOTS; i++) {
        out->bot[i].role = -1;
        const ffh_bot_t *b = &bot[i];
        if (b->alive && (b->order == FFB_DRIVE_DRIVE || b->order == FFB_DRIVE_PICK_UP)) ordered_wheel = 1;
    }
    const int player_in = in->player_role >= 0;
    /* who gets out, who stays */
    for (unsigned i = 0; i < FFA_BOTS; i++) {
        const ffh_bot_t *b = &bot[i];
        if (!b->alive || b->role < 0 || b->role >= FFH_ROLES) continue;
        const int wheel_kept = b->role == FFH_ROLE_DRIVER && (b->order == FFB_DRIVE_DRIVE || b->order == FFB_DRIVE_PICK_UP);
        if (b->order == FFB_DRIVE_GET_OUT || b->reviver || b->heal || !in->usable || in->player_role == b->role || (!player_in && !wheel_kept)) {
            out->bot[i].act = FFH_EXIT;
            held[b->role] = 1;                                            /* still in it this check: the seat frees on the next */
            continue;
        }
        held[b->role] = 1;
        out->bot[i].act = FFH_STAY; out->bot[i].role = b->role;
        if (b->role == FFH_ROLE_DRIVER && b->order == FFB_DRIVE_STOP) out->driver_hold = 1;
    }
    if (!in->usable || (!player_in && !ordered_wheel)) return;
    /* the free seats, in the order driver, gunner, passenger */
    for (int role = 0; role < FFH_ROLES; role++) {
        if (!in->has[role] || in->taken[role] || held[role] || in->player_role == role) continue;
        if (!player_in && role != FFH_ROLE_DRIVER) continue;          /* an order to the wheel fills the wheel only */
        int best = -1;
        unsigned best_rank = 255;
        for (unsigned i = 0; i < FFA_BOTS; i++) {
            const ffh_bot_t *b = &bot[i];
            if (!b->alive || b->role >= 0 || b->reviver || b->heal || out->bot[i].act == FFH_BOARD || b->dist > FFH_BOARD_WU) continue;
            if (b->order == FFB_DRIVE_GET_OUT || b->order == FFB_DRIVE_STOP) continue;
            if (!player_in && b->order != FFB_DRIVE_DRIVE && b->order != FFB_DRIVE_PICK_UP) continue;
            const unsigned r = ffh_rank(b, role);
            if (r >= 255) continue;
            const unsigned pref = role == FFH_ROLE_DRIVER ? b->drive_skill : role == FFH_ROLE_GUNNER ? b->turret_first : 0u, best_pref = best < 0 ? 0u : role == FFH_ROLE_DRIVER ? bot[best].drive_skill : role == FFH_ROLE_GUNNER ? bot[best].turret_first : 0u;
            if (best < 0 || r < best_rank || (r == best_rank && (pref > best_pref || (pref == best_pref && b->dist < bot[best].dist)))) { best = (int)i; best_rank = r; }
        }
        if (best >= 0) { out->bot[best].act = FFH_BOARD; out->bot[best].role = (int8_t)role; held[role] = 1; }
    }
}

#endif
