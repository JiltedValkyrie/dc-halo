/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Actual hitscan observations only, OpenCE899219cc. No game hook binding,
 * sockets, allocation, static storage or per-frame content reads. */
#ifndef DCE_OPENCE_HIT_H
#define DCE_OPENCE_HIT_H
#include "opence_content.h"
#include "opence_player_state.h"
#include "../../gameplay.h"

#if DCE_MULTIPLAYER
#define OPENCE_HIT_QUEUE 48u
#define OPENCE_HIT_NATIVE_PER_TICK 256u

typedef struct {
    uint32_t projectile_tag, impact_damage_id;
} opence_hit_mapping_t;

typedef struct {
    uint32_t connection_generation, content_generation, revision;
    int32_t host_tick, client_tick;
    uint32_t collision_serial; /* unique increasing actual callback token; no wrap */
    uint8_t native_authority; /* 0 ONLY outside native client authority */
} opence_hit_context_t;

/* Resolver runs synchronously on the actual game thread. Return1 only when
 * the ENTIRE DCE observation identities (including actor salts and vehicle
 * kind) resolve to successfully constructed, live host-owned native objects.
 * Full native IDs/definition IDs and nonzero local generations are mandatory.
 * Owner must be this accepted local life. target_position is actual current
 * object origin, NOT collision point or an extrapolated host pose. Seat origin
 * needs a real seat resolver; unsupported targets must fail. No I/O/reentry.
 * Resolving a guessed ID, a create notification alone or a reused DCE slot is
 * forbidden. Adapter checks owner against accepted inbox; target's live world
 * identity remains this resolver's responsibility, rechecked before take(). */
typedef struct {
    int32_t owner_id, owner_definition_id, target_id, target_definition_id;
    uint32_t owner_generation, target_generation;
    float target_position[3];
    int16_t owner_team;
} opence_hit_binding_t;
typedef int (*opence_hit_resolve_fn)(void *, const gameplay_native_hit_t *,
                                    opence_hit_binding_t *);
/* Queue contains encoded records plus local target life receipts. These let
 * take reject destroyed/reused targets without retaining borrowed pointers. */
typedef struct {
    uint8_t entry[OPENCE_DIST_HIT_BYTES];
    int32_t target_id;
    uint32_t target_generation;
} opence_hit_entry_t;
typedef int (*opence_hit_current_fn)(void *, int32_t target_id, uint32_t generation);
typedef struct {
    uint32_t connection_generation, content_generation, local_generation, epoch;
    int32_t local_id, client_tick;
    uint8_t count;
} opence_hit_receipt_t;

typedef struct {
    opence_hit_mapping_t mapping[OPENCE_CONTENT_MAX_PROJECTILES];
    opence_hit_entry_t queue[OPENCE_HIT_QUEUE];
    uint32_t connection_generation, content_generation, revision;
    uint32_t local_generation, collision_serial;
    int32_t local_id, host_tick, client_tick, peek_tick;
    uint32_t epoch;
    uint16_t observed;
    uint8_t mappings, head, count, loaded, life, clock, peek_count;
} opence_hit_t;

/* Loader only. ticket/content must be from the actual verified immutable
 * OCCT/staged weapons bundle. content_generation identifies that retained
 * bundle and MUST never be reused after release/replacement. Projectile record
 * number is weapons.bin's verified projectile index (exporter checks identity
 * AND all four damage dependencies). Keep only tag + impact damage per record.
 * A ticket alone is not native readiness or gameplay capability acceptance.
 * Failure clears output. No callback or sidecar pointer survives begin(). */
int opence_hit_begin(opence_hit_t *, const opence_load_ticket_t *, uint32_t content_generation,
                      const opence_content_t *, opence_content_read_fn, void *);
void opence_hit_close(opence_hit_t *);
/* Drop pending reports/history; retain verified content map. Call on pause,
 * transport failure, life destruction and before releasing any world storage.
 * New connections/content require close+begin, not cancel alone. */
void opence_hit_cancel(opence_hit_t *);
/* Actual borrowed gameplay collision only. Exact GP_HIT_* outcome: native
 * reported and ALL native failures suppress local harm. Only explicit context
 * native_authority=0 returns NOT_NATIVE. No moving projectiles/melee/explosions.
 * Context host_tick is latest ACTUALLY accepted host tick, never wall time or
 * local clock; client_tick is actual simulation tick containing the collision.
 * Calls from one native authority thread, no reentry. Duplicate tokens fail.
 * Distinct real pellets may have identical geometry and must have distinct
 * tokens. Serial scope is the ENTIRE connection, including cancel/new life;
 * serial wrap/clock discontinuity requires a NEW connection and close+begin.
 * Native source allows256/tick; DC arena holds48 pending (15 shotgun pellets x
 * 3 bodies fits45). Overflow drops newest
 * while preserving client non-authority. Pending reports remain until reliable
 * commit, including across completed ticks: these48 slots also supply bounded
 * reliable staging for the transport's350B retained TX. Native :2872-2901 moves
 * its tick's reports into reliable transport before clearing them. This shared
 * smaller tick/staging queue is a RAM-bound departure; a slow link / second
 * shotgun can overflow. Per-tick observed limit remains native256. */
int opence_hit_observe(opence_hit_t *, const opence_player_state_t *,
                        const opence_hit_context_t *, const gameplay_native_hit_t *,
                        opence_hit_resolve_fn, void *);
/* Reliable TCP kind11 frame. Caller supplies current accepted life/context and
 * confirms each target generation via actual world lookup. Stale life/clock
 * cancels all; stale targets alone are discarded, preserving other reports.
 * Short buffer leaves pending reports unchanged. Success PEEKS only and fills
 * receipt. Only commit AFTER retained native transport has accepted all bytes.
 * Failed enqueue leaves queue unchanged; retry in same tick yields same bytes. Keep take /
 * enqueue / commit synchronous, with no state mutation or callback in between.
 * After successful enqueue, commit failure requires link close, never resend.
 * Each successful take invalidates ALL earlier receipts, even if bytes match.
 * Pending hits from a now-dead SAME bound life may flush at an actual tick end
 * (native clears only at tick/new-game, network_damage.c:2901,2957). New-life /
 * disconnect/content changes cancel. No send/readiness/acceptance occurs here.
 * Call ONLY at an actual completed simulation-tick boundary, never per render
 * or wall tick. Frame stamp is that ACTUAL completed flush tick; embedded host
 * stamps remain EXACT collision observations, never replaced during flush.
 * Frame/receipt storage must not alias state/player/context/each other.
 * Native :2872-2901 splits reliable frames, never UDP. */
size_t opence_hit_take(opence_hit_t *, const opence_player_state_t *,
                       const opence_hit_context_t *, opence_hit_current_fn, void *,
                       void *frame, size_t capacity, opence_hit_receipt_t *);
int opence_hit_commit(opence_hit_t *, const opence_hit_receipt_t *);

_Static_assert(sizeof(opence_hit_mapping_t)==8, "hit content projection budget");
_Static_assert(sizeof(opence_hit_entry_t)==116, "hit queue receipt budget");
_Static_assert(sizeof(opence_hit_t)<=5888, "hit match-arena budget");
#endif
#endif
