/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Native client authority, OpenCE899219cc network_objects.c:2880-3260,
 * network_distributed.c:2608-2650, network_damage.c:2678-2788.
 * Synchronous game-thread adapter. No allocation, sockets or borrowed frames. */
#ifndef DCE_OPENCE_AUTHORITY_H
#define DCE_OPENCE_AUTHORITY_H
#include "opence_player_state.h"

#define OPENCE_AUTH_PLAYERS OPENCE_XP_PLAYERS
#define OPENCE_AUTH_RETRIES 128u /* native MAXIMUM_TRACKED_PLAYERS */
enum { OPENCE_AUTH_IGNORED=0, OPENCE_AUTH_APPLIED=1, OPENCE_AUTH_DEFERRED=2,
       OPENCE_AUTH_INVALID=-1, OPENCE_AUTH_CALLBACK=-2, OPENCE_AUTH_UNSUPPORTED=-3 };
enum { OPENCE_AUTH_BIPED=1, OPENCE_AUTH_WEAPON=2, OPENCE_AUTH_EQUIPMENT=3,
       OPENCE_AUTH_VEHICLE=4, OPENCE_AUTH_STATIC=5 };

/* Successful REAL construction only. Never resolve a create notification or
 * the low16 index alone. A reused local handle has a new nonzero generation. */
typedef struct {
    int32_t id, definition_id;
    uint32_t generation;
    uint16_t local_unit;
    uint8_t kind, player, alive, reserved;
} opence_authority_object_t;
typedef struct {
    opence_inventory_t inventory;
    int32_t fired_tick[4];
    uint8_t reloading[4][2];
} opence_authority_inventory_state_t;
typedef struct {
    int16_t total[2], loaded[2]; /* total=max(initial,maximum), loaded=maximum */
    uint8_t magazines;
} opence_authority_weapon_limits_t;
typedef struct {
    opence_inventory_t inventory;
    uint32_t weapon_generation[4];
    uint8_t slot_mask, ammo_mask, grenade_mask, select_weapon;
} opence_authority_inventory_plan_t;

typedef struct {
    /* resolve/read/limits:1 actual result,0 absent/inapplicable,-1 failure.
     * All callbacks synchronous and non-reentrant. A mutating callback failure
     * poisons adapter; caller tears down entire runtime, never retries partial
     * gameplay changes. Callback may not poll network/change roster/content. */
    int (*resolve)(void *, int32_t, opence_authority_object_t *);
    int (*inventory_read)(void *, const opence_authority_object_t *,
                          opence_authority_inventory_state_t *);
    int (*weapon_limits)(void *, const opence_authority_object_t *,
                         opence_authority_weapon_limits_t *);
    /* Apply only marked fields. Slot changes use actual object generations;
     * drop/release/add native objects, never grant a guessed local loadout.
     * Ammo mask includes age; NEVER reset reload/heat/charge/fire timers.
     * select_weapon requests desired selection; it does not skip ready timing. */
    int (*inventory_apply)(void *, const opence_authority_object_t *,
                           const opence_authority_inventory_plan_t *);
    int (*statistics)(void *, unsigned, const opence_player_statistics_t *);
    int (*rules)(void *, unsigned, const opence_slayer_player_t *);
    int (*pickup)(void *, unsigned, const opence_pickup_t *);
    /* Content-map validation/replay required. Target NULL only player-effect
     * or static damage, whose actual static target belongs to integration.
     * Return1 applied,0 natively inapplicable,-1 failed. AFTERMATH cannot kill
     * or change health/shields; KILL must be idempotent and host-scored. */
    int (*damage)(void *, const opence_damage_event_t *, const opence_authority_object_t *);
    int (*fallback_kill)(void *, unsigned, const opence_authority_object_t *);
    int (*notice)(void *, const opence_host_notice_t *);
    /* #542: the whole CTF state (rules context OPENCE_RULES_CTF): 1 applied, 0 dropped, -1 failed */
    int (*ctf)(void *, const opence_ctf_state_t *);
    /* #542: each inventory as it arrives, before it is applied (who holds a CTF flag); optional, read only */
    void (*held)(void *, const opence_inventory_t *);
    int (*king)(void *, const opence_king_state_t *);   /* #544: the host's King state (scores by roster slot, the hill) */
    int (*oddball)(void *, const opence_oddball_state_t *);   /* #543: the host's Oddball state (scores by roster slot, the balls) */
    int (*race)(void *, const opence_race_state_t *);   /* #545: the host's Race state (flags, laps and lap times by roster slot) */
} opence_authority_ops_t;

typedef struct {
    opence_inventory_t inventory;
    uint32_t generation;
    int32_t received_tick;
    uint8_t used;
} opence_authority_retry_t;
typedef struct {
    opence_authority_inventory_state_t previous;
    uint32_t generation;
    int32_t grenade_tick[2], weapon_tick[4];
    uint8_t valid;
} opence_authority_own_t;
typedef struct {
    int32_t unit, dead_since, unit_host_tick;
    uint32_t generation;
    opence_relayed_action_t action;
    opence_player_statistics_t statistics;
    opence_slayer_player_t rules;
    uint16_t pending, latched, ping;
    uint8_t action_valid, statistics_valid, rules_valid, death_pending;
} opence_authority_player_t;
typedef struct {
    int32_t unit, definition, tick;
    uint32_t generation;
} opence_authority_pickup_t;
typedef struct {
    opence_authority_ops_t ops;
    void *user;
    opence_authority_retry_t retry[OPENCE_AUTH_RETRIES];
    opence_authority_player_t player[OPENCE_AUTH_PLAYERS];
    opence_authority_own_t own;
    opence_authority_pickup_t picked;
    uint32_t connection, revision;
    int32_t kind_tick[20], completed_tick;
    uint32_t kind_valid;
    uint16_t retry_count, aim_block_mouse, shield_effects;
    uint8_t roster[OPENCE_AUTH_PLAYERS], team[OPENCE_AUTH_PLAYERS], count, local_slot, active, tick_valid, policy_valid;
    int8_t failure;
    uint8_t rules_context;   /* enum opence_rules_context after begin; 0 (left by begin): the standard Slayer */
} opence_authority_t;

/* New connection/content only. A roster of count players (2..OPENCE_AUTH_PLAYERS), one local player. */
int opence_authority_begin(opence_authority_t *, uint32_t connection,
    uint32_t revision, const uint8_t *roster, const uint8_t *team, unsigned count,
    unsigned local_slot, const opence_authority_ops_t *, void *);
void opence_authority_close(opence_authority_t *);
/* The player the unit inbox just appended (opence_player_state_add): same roster index, its host team. 1 added or already
 * there at that index, 0 refused. */
int opence_authority_add(opence_authority_t *, unsigned native, unsigned team);
/* Complete peer/sender-window/codec-validated view. local_tick is actual game
 * clock, round_trip is measured native own-prediction RTT (<=0 -> native6).
 * Inventory receipt applies available slots immediately and retains a copy
 * when any referenced object is absent (native partial application).
 * batched is crucial: native permits older STANDALONE damage messages while
 * batch damage follows per-kind stale rejection. No retained frame pointers. */
int opence_authority_take(opence_authority_t *, const opence_dist_view_t *,
    int32_t local_tick, float round_trip, int batched);
/* Call from each accepted kind2 unit callback, with validated entire inbox.
 * Starts/cancels native death wait. A repeated host dead observation after15
 * LOCAL ticks invokes no-statistics fallback; no packet/render counter timer.
 * Alive life changes reset unit histories, NEVER player action/button history. */
int opence_authority_units(opence_authority_t *, const opence_player_state_t *,
    unsigned changed_slot, int32_t local_tick);
/* Exactly once at actual completed post-tickT+1, after local inventory work.
 * Retries only whole now-constructed inventories, readies actual pickup,
 * records own firing/reload/grenade history. Never advances any game clock. */
int opence_authority_tick(opence_authority_t *, const opence_player_state_t *,
    int32_t completed_tick, float round_trip);
/* Actual forward clock correction only. Does NOT simulate/complete work or
 * clear native unit timer timestamps; following tick may start at new clock. */
int opence_authority_rebase(opence_authority_t *, int32_t actual_tick);
/* Caller accepted a far reliable sender-clock rebase (network_distributed.c
 * 3930-3975). Clear ONLY per-kind receive floors, not gameplay timestamps,
 * player action-update history or unit generations. No clock/work advance. */
void opence_authority_stream_rebase(opence_authority_t *);
/* Once per actual remote-player simulation tick. Pending history recovered
 * from unseen host updates, one-shot flags latched exactly as native. Local
 * player must use its own controls; return0 for local/no relayed action. */
int opence_authority_action(opence_authority_t *, unsigned slot,
    opence_relayed_action_t *, uint16_t *effective_buttons);

#endif
