/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Native OpenCE two-human unit inbox; NOT linked into a game image.
 * Source: OpenCE 899219cc port/linux/game/network_distributed.c:2608-2740.
 * This receives host facts. It never simulates damage, kills, scores or timers.
 */
#ifndef DCE_OPENCE_PLAYER_STATE_H
#define DCE_OPENCE_PLAYER_STATE_H

#include "opence_distributed.h"
#include "opence_players.h"

#define OPENCE_PLAYER_SLOTS OPENCE_XP_PLAYERS
#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
#define OPENCE_PLAYER_STATE_MAX 4096u /* 32 inboxes: about 3.6 KB */
#else
#define OPENCE_PLAYER_STATE_MAX 2048u /* 16 inboxes (OPENCE_XP_PLAYERS): 1,820 B on a 64-bit host and on the SH-4 (8 were 916 B, 2 fitted 512) */
#endif
/* Unit entries one view may carry: the host's whole game (a Halo CE game holds 16 players), the roster's and any player who joined after the
 * load (skipped, opence_player_state_take). The entries are parsed against the view's size either way. */
#define OPENCE_PLAYER_VIEW_MAX OPENCE_XP_PLAYERS

enum opence_player_result {
    OPENCE_PLAYER_INVALID = -1, OPENCE_PLAYER_OBJECT = -2,
    OPENCE_PLAYER_AMBIGUOUS = -3, OPENCE_PLAYER_UNSUPPORTED = -4
};
enum opence_player_valid {
    OPENCE_PLAYER_CLOCK = 1, OPENCE_PLAYER_BOUND = 2,
    OPENCE_PLAYER_POSE = 4, OPENCE_PLAYER_VITALITY = 8,
    OPENCE_PLAYER_PREDICTION = 16, OPENCE_PLAYER_DEATH = 32,
    OPENCE_PLAYER_WIRE = 64
};

/* A resolver returns this ONLY for a successfully created, content-verified,
 * live local unit matching the ENTIRE native ID. Receipt of a create message
 * is insufficient. local_generation changes whenever a local slot is reused.
 * creation_tick is the host tick of its first successful native object create;
 * repeated create notifications for that same binding do not change it.
 * Return exactly 1 for success, any other value for failure.
 * Callback must be read-only: a later entry may invalidate the whole message.
 */
typedef struct {
    uint32_t content_revision, creation_tick, local_generation;
    int32_t native_id, definition_id;
    uint16_t local_unit;
} opence_player_object_t;
typedef int (*opence_player_resolve_fn)(void *user, int32_t native_id,
                                       opence_player_object_t *out);

typedef struct {
    opence_unit_state_t unit;
    uint32_t host_tick, pose_tick, vitality_tick, prediction_tick;
    uint32_t life_tick, creation_tick, local_generation, death_tick;
    int32_t native_id, definition_id, retired_id;
    uint16_t local_unit;
    uint8_t valid, reserved;
} opence_player_inbox_t;

typedef struct {
    opence_player_inbox_t player[OPENCE_PLAYER_SLOTS];
    uint32_t content_revision, unit_tick;
    uint8_t roster[OPENCE_PLAYER_SLOTS], count, local_slot, active, unit_clock; /* roster[0..count); the rest 255 */
} opence_player_state_t;

/* Start only after the exact content/settings revision was really validated.
 * local_slot explicitly identifies the controlled slot in the caller's chosen
 * order. Revision must be >0.
 * Native roster slots may be any DISTINCT indices 0..127. Failure changes none.
 * A new match/settings revision requires a fresh init, never live roster edits.
 */
int opence_player_state_init(opence_player_state_t *state, uint32_t revision,
                              const uint8_t *roster, unsigned count,
                              unsigned local_slot);
void opence_player_state_close(opence_player_state_t *state);
/* A player the host added to the running match (ADD_PLAYER_INGAME): appended to the roster, its inbox empty until its unit
 * arrives. Returns its roster index, or the index it already has, or OPENCE_PLAYER_INVALID (inactive, full, bad slot). */
int opence_player_state_add(opence_player_state_t *state, unsigned native);

/* Consume one host kind2 view AFTER transport peer and sender tick-window
 * checks. One kind2 stream clock rejects older chunks across all players,
 * matching native's per-kind stale rule; other kinds keep their own clocks.
 * A clock discontinuity requires a fresh session, not an invented timestamp.
 * Per-player stamps also prevent a delayed old unit/death from
 * crossing a new-life boundary; equal-tick chunks for different players work.
 * The pinned host sends each player's frozen state once per recipient/tick.
 * An identical same-player/tick repeat is ignored; contradictory repeats are
 * ambiguous and cannot cancel a pending death or replace a pose by reordering.
 * A strictly newer ALIVE entry for the same ID may cancel pending death only
 * when the real object resolver still confirms that unit is live (as native).
 * Return changed-player count 0..2 or a negative result. Every negative result
 * leaves the ENTIRE inbox unchanged. Missing objects are retryable: do not send
 * objects-synchronized/readiness based on this API alone.
 *
 * On-foot subset only: riding and another player's prediction ack are refused.
 * New native life clears pose/prediction history. A dead packet has no unit ID;
 * death at the same tick as first binding a life is ambiguous and deferred.
 * A later dead tick resolves it. DEATH is a pending host-death observation:
 * death_tick retains its FIRST observed host stamp, not the death's exact time;
 * repetitions do not restart it. Begin the local wait once per such transition.
 * the runtime waits for the native killing blow (15 LOCAL ticks in OpenCE)
 * before any no-statistics fallback. This core does not start a timer or kill.
 * Missing weapon/reload/respawn timers are never invented.
 *
 * POSE/PREDICTION are the latest KNOWN values at their separate stamps, possibly
 * older than host_tick. unit.flags/parts describe the latest wire entry, not
 * freshness of retained pose/ack fields. VITALITY is invalid while dead.
 */
int opence_player_state_take(opence_player_state_t *state, uint32_t revision,
                              const opence_dist_view_t *view,
                              opence_player_resolve_fn resolve, void *user);

/* Notify only after the actual bound local object was destroyed. Full native
 * ID AND local generation must match. Clears its usable state without inventing
 * a death or statistics; keeps an ordering floor and last retired life ID.
 * Return number invalidated, or INVALID for a wrong session/revision.
 */
int opence_player_state_forget(opence_player_state_t *state, uint32_t revision,
                                int32_t native_id, uint32_t local_generation);

_Static_assert(sizeof(opence_player_state_t) <= OPENCE_PLAYER_STATE_MAX,
               "native player inbox exceeds its integration budget");
#endif
