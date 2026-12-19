/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Native world ownership, OpenCE899219cc network_objects.c:2370-2520 and
 * network_distributed.c:2608-2740. No allocation, I/O, sockets or simulation.
 * Lives in level.c's mp_native_t (its own heap block with the POC, inside the match's mp_run_t without). All object handles come from
 * successful real game constructors, never receipt of a network create alone. */
#ifndef DCE_OPENCE_WORLD_H
#define DCE_OPENCE_WORLD_H
#include "opence_content.h"
#include "opence_player_state.h"

#define OPENCE_WORLD_OBJECTS 128u
#define OPENCE_COMPACT_UNITS_PER_VIEW 16u
#define OPENCE_COMPACT_OBJECTS_PER_VIEW 24u
#define OPENCE_WORLD_DEFINITIONS 64u
enum opence_world_kind { OPENCE_WORLD_BIPED=1, OPENCE_WORLD_WEAPON,
    OPENCE_WORLD_EQUIPMENT, OPENCE_WORLD_VEHICLE };
/* Nonzero means no local handle. Reclaimed corpses keep DROPPED and must
 * never be rebuilt by a repeated object list. Only a failed living player
 * biped constructor may be retried, on a reliable create replay. */
enum opence_world_drop { OPENCE_WORLD_DROPPED=1, OPENCE_WORLD_RETRY_CREATE=2 };
enum opence_world_soft { OPENCE_SOFT_FRAME, OPENCE_SOFT_CLOCK, OPENCE_SOFT_ROW, OPENCE_SOFT_DEFINITION,
    OPENCE_SOFT_CAPACITY, OPENCE_SOFT_CREATE, OPENCE_SOFT_CHANGE, OPENCE_SOFT_DESTROY, OPENCE_SOFT_STATE,
    OPENCE_SOFT_OWNER, OPENCE_SOFT_PLAYER, OPENCE_SOFT_UNIT, OPENCE_SOFT_RECORD, OPENCE_SOFT_KIND };
#define OPENCE_SOFT_RUN_MAX 200u   /* above one reliable message's worst legal burst of drops; a clean frame resets the run */
enum opence_world_result { OPENCE_WORLD_OK=1, OPENCE_WORLD_IGNORED=0,
    OPENCE_WORLD_INVALID=-1, OPENCE_WORLD_CAPACITY=-2,
    OPENCE_WORLD_CONTENT=-3, OPENCE_WORLD_CONSTRUCT=-4,
    OPENCE_WORLD_UNSUPPORTED=-5, OPENCE_WORLD_CLOCK=-6 };
typedef struct {
    int32_t native_id;
    uint32_t dce_tag;
    uint8_t kind, reserved[3];
} opence_world_definition_t;
typedef struct {
    int32_t native_id, definition_id;
    uint32_t generation, created_tick, changed_tick, state_tick;
    uint16_t local_unit;
    uint8_t kind, owner, flags, active, state_clock, dropped; /* 0: built; enum opence_world_drop otherwise */
} opence_world_object_t;
typedef struct {
    /* create returns1 ONLY after actual construction and full definition
     * validation. local_unit is the real local actor/item/vehicle handle.
     * It must undo any partial construction before returning another value. */
    int (*create)(void *, const opence_world_definition_t *,
                  const opence_object_change_t *, uint16_t *local_unit);
    int (*change)(void *, const opence_world_object_t *, const opence_object_change_t *);
    int (*destroy)(void *, const opence_world_object_t *);
    int (*state)(void *, const opence_world_object_t *, const opence_object_state_t *);
    int (*unit)(void *, unsigned slot, const opence_player_inbox_t *);
    /* Optional complete gameplay route. NULL keeps explicit probe omissions.
     * Called only after codec and sender-clock validation; no retained view. */
    int (*record)(void *, const opence_dist_view_t *, int batched);
    void (*stream_rebase)(void *);
} opence_world_ops_t;
#define OPENCE_WORLD_SCRATCH_UNITS (OPENCE_COMPACT_UNITS_PER_VIEW*OPENCE_COMPACT_UNIT_LEGACY_MAX)
#define OPENCE_WORLD_SCRATCH_OBJECTS (OPENCE_COMPACT_OBJECTS_PER_VIEW*OPENCE_COMPACT_OBJECT_LEGACY)
#define OPENCE_WORLD_SCRATCH_BYTES (OPENCE_WORLD_SCRATCH_UNITS>OPENCE_WORLD_SCRATCH_OBJECTS?OPENCE_WORLD_SCRATCH_UNITS:OPENCE_WORLD_SCRATCH_OBJECTS)
typedef struct {
    opence_load_ticket_t ticket;
    opence_player_state_t players;
    opence_world_object_t object[OPENCE_WORLD_OBJECTS];
    opence_world_definition_t definition[OPENCE_WORLD_DEFINITIONS];
    opence_world_ops_t ops;
    void *user;
    uint32_t next_generation, host_tick, object_tick, sender_tick;
    uint32_t unapplied[3]; /* explicit probe-only omissions, kinds0..95 */
    uint16_t definitions, objects;
    uint8_t active, synchronized, host_clock, object_clock;
    int8_t failure;
    /* soft_run: host facts dropped (soft) since the last clean frame (one that applied something and dropped nothing); at
     * OPENCE_SOFT_RUN_MAX the world fails (security review S3-4). Was the reserved pad byte: no size change. */
    uint8_t retry_objects, sender_clock, soft_run;
    /* One surprising host packet never ends a match: its fact is dropped, this
     * records which check (bit = enum opence_world_soft), and each logs once. A host that sends little else does end it:
     * OPENCE_SOFT_RUN_MAX drops (owner changes included, OPENCE_SOFT_OWNER) with no clean frame between. */
    uint32_t soft_mask, soft_count;
    /* Network version 42: what the host's compact object changes and game states build up (opence_distributed.h),
     * and counts of what was read (printed when the world closes, NET_MODEM_DIAG images). */
    opence_compact_t compact;
    uint32_t compact_messages, compact_records, compact_states, compact_bad;
    /* Network version 42 datagram chains (the last unit state held for each player, the last object state held for each
     * object slot; kept across stream generations, cleared when the world begins and when an object slot is freed) and
     * the resync flag: a delta was dropped, the next input asks for keys (cleared by the sender, opence_level_reports.inc). */
    struct dce_unit_chain unit_chain[OPENCE_COMPACT_UNIT_CHAINS];
    struct dce_object_chain object_chain[OPENCE_WORLD_OBJECTS];
    uint8_t need_keys;
    uint32_t dg_units, dg_unit_drops, dg_objects, dg_object_drops;
    /* C1-1: slot+1 of the object last found for each low byte of its 16-bit index (find_by_index verifies it). */
    uint8_t slot_hint[256];
    /* B-9 (rework, review of stack 06): the rebuilt legacy batches of take_view (units, object states). One buffer serves both
     * branches, which never run together. It lives here, so it is heap only while a native match is up (mp_native_t) and campaign
     * builds take 0 B. Stack relief is NOT a RAM saving: the worker stack is fixed-size. */
    uint8_t compact_scratch[OPENCE_WORLD_SCRATCH_BYTES];
} opence_world_t;

/* Loader-only: stream the verified immutable OCCT once, keeping only object
 * classes (Blood Gulch has34, not1806 rows). No FILE/callback retained.
 * Ticket must already be validated against the current admitted session.
 * Output is unusable on failure; no real objects exist until take(). */
int opence_world_begin(opence_world_t *, const opence_load_ticket_t *,
                       const opence_content_t *, opence_content_read_fn,
                       void *read_user, const opence_world_ops_t *, void *user);
/* After peer/admission validation, on the game thread, borrowed complete frame.
 * No reentry. A failed callback closes this world and blocks synchronization.
 * Unsupported gameplay records are explicit failures, never silently accepted.
 * A missing unit object is retryable: returns0 and clears synchronization. */
int opence_world_take(opence_world_t *, const void *, size_t,
                      enum opence_dist_transport);
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
/* Final host scores only; no object callbacks or new clock epoch. Stop at the
 * next settings/pregame transition so the next round cannot replace results. */
int opence_world_take_postgame(opence_world_t *, const void *, size_t,
                              enum opence_dist_transport);
#endif
/* Destroy actual objects before loader/model/session storage is released.
 * Returns0 if a destructor failed; caller must still tear down the whole map. */
int opence_world_close(opence_world_t *);
/* Full ID and generation remain visible to input/hit adapters. */
const opence_world_object_t *opence_world_find(const opence_world_t *, int32_t);
int opence_world_resolve(void *, int32_t, opence_player_object_t *);
#if DCE_XP_PC_MAPS
/* @pc trial (opence_content.h): after begin, keep one definition, the player biped, under the PC host's id for it (pc_biped); every
 * other PC object is a quiet placeholder, never bound through the Xbox tag index. Each unbound PC definition id is logged once (48 a
 * join at most). Returns 1, or 0 when the biped row is missing (the world stays Xbox). pc_family: 3 while such a world is up, else 0. */
int opence_world_pc_map(opence_world_t *, int32_t pc_biped, uint32_t dce_biped);
int opence_world_pc_family(void);
#endif

_Static_assert(sizeof(opence_world_object_t)==32, "native object binding budget");
_Static_assert(sizeof(opence_world_definition_t)==12, "native definition budget");
/* Budget, SH-4 (a 64-bit host measures 32 B more): 5248 B before network v42; v42 adds the compact stream state (opence_compact_t
 * 3632 B + 16 B of counters; 2448 B before Race's 2708 B state, #545), the datagram chains (16 unit chains 1152 B + 128 object chains 5120 B + flag and counters 20 B),
 * slot_hint (C1-1, 256 B) and compact_scratch (B-9, 1056 B): 15316 B, inside mp_native_t (96 KB ceiling with the POC, level.c). */
#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
_Static_assert(sizeof(opence_world_t) <= 20000, "native world budget, 32 player inboxes");
#else
_Static_assert(sizeof(opence_world_t)<=18336, "native world budget (5632 + the v42 compact stream state and datagram chains, + the slot hint, + 16 player inboxes, + Race's state: SH-4 18,124 B, a 64-bit host 18,160 B; 1536 B state buffer 16,940 B)");
#endif
#endif
