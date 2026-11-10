/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Optional Chupathingy/OpenCE v42 lifecycle (v32 for the older host profile), composed with opence_session.
 * No second codec, sockets, allocation, simulation, or DCE v7 changes.
 * Compile/link this unit only in an explicit MP_CHUPATHINGY=1 image.
 */
#ifndef DCE_CHUPATHINGY_FLOW_H
#define DCE_CHUPATHINGY_FLOW_H
#include "opence_session.h"

#define CHUPA_FLOW_STORAGE_MAX 192u
#define CHUPA_VERIFY_MS 60000u
#define CHUPA_LOAD_MS 150000u
#define CHUPA_SYNC_MS 15000u
#define CHUPA_LOBBY_MS 120000u

enum chupa_phase {
    CHUPA_OFF, CHUPA_ADMITTING, CHUPA_ROSTER, CHUPA_VERIFY,
    CHUPA_WAIT_BEGIN, CHUPA_LOAD, CHUPA_SYNC, CHUPA_PLAY,
    CHUPA_ENDED, CHUPA_FAILED
};
enum chupa_reason {
    CHUPA_OK, CHUPA_UNAVAILABLE, CHUPA_ARGUMENT, CHUPA_BUSY,
    CHUPA_PROTOCOL, CHUPA_HOST_REFUSED, CHUPA_CONTENT,
    CHUPA_GAME_BINDING, CHUPA_STALE, CHUPA_TIMEOUT,
    CHUPA_DISCONNECTED, CHUPA_UNSUPPORTED_EVENT, CHUPA_CANCELLED,
    CHUPA_TICK_ORDER
};
enum chupa_world_status {
    CHUPA_WORLD_FAILED = -1, CHUPA_WORLD_WAIT = 0,
    CHUPA_WORLD_SYNCED = 1, CHUPA_WORLD_ENDED = 2
};
/* Returned by poll; next_request is an existing OPENCE_REQUEST value, or -1.
 * Request preparation and commit remain owned by the existing transport.
 */
typedef struct {
    uint32_t generation, revision;
} chupa_receipt_t;

/* All callbacks are synchronous, bounded and non-reentrant. The binding owns
 * content, object generations, native clocks and gameplay. No callback may
 * poll/close transport or mutate the session. A callback error requires full
 * session + map teardown; this controller never retries a partial mutation.
 *
 * verify: 0 pending, 1 REAL map/rules/assets verified, -1 failed. Use the existing
 * opence_content_profile/ticket and verified sidecar; a map name is NOT proof.
 * load: 0 pending, 1 actual successful map/world construction, -1 failed.
 * event: decode/apply the native frame, including real host clocks, before
 * returning 1; 0 means unsupported (fail closed), -1 means invalid/failure.
 * world: synchronized means actual objects AND first native clock accepted.
 * tick: perform one actual simulation tick (not a wall-clock approximation).
 *       Return 1 only after movement/weapons/authority bookkeeping completes.
 * cancel: invalidate outstanding verify/load tickets and destroy constructed
 *         objects before any referenced loader/model memory is freed.
 *
 * NO production binding is implied by installing these callbacks. Synthetic
 * tests supply synthetic callbacks; that never earns real gameplay acceptance.
 */
typedef struct {
    int (*verify)(void *, const opence_session_t *, chupa_receipt_t);
    int (*load)(void *, const opence_session_t *, chupa_receipt_t);
    int (*event)(void *, unsigned, const opence_session_event_t *, chupa_receipt_t);
    int (*world)(void *, chupa_receipt_t);
    int (*tick)(void *, int32_t, chupa_receipt_t);
    void (*cancel)(void *, chupa_receipt_t);
} chupa_flow_ops_t;

typedef struct {
    opence_session_t *session;
    const chupa_flow_ops_t *ops;
    void *context;
    chupa_receipt_t receipt;
    uint32_t entered_ms, last_generation, last_tick;
    uint16_t rejection;
    uint8_t phase, reason, busy, owned, has_tick, admission_only;
} chupa_flow_t;

/* Zero-initialize once. Reuse only after stop; last_generation survives stop.
 * OFF returns 0 BEFORE inspecting native pointers, invokes no callbacks, and
 * never selects native transport. A live connection cannot switch modes.
 * admission_only=1 permits a safe real-host handshake without a game binding:
 * no PRECACHE, START, LOADED, gameplay or ticks can ever be produced in it.
 */
int chupa_flow_begin(chupa_flow_t *, int enabled, int available,
    opence_session_t *, const chupa_flow_ops_t *, void *, uint32_t generation,
    uint32_t now_ms, int admission_only);
int chupa_flow_event(chupa_flow_t *, unsigned medium,
    const opence_session_event_t *, uint32_t now_ms);
int chupa_flow_poll(chupa_flow_t *, uint32_t now_ms, int *next_request);
int chupa_flow_tick(chupa_flow_t *, chupa_receipt_t, int32_t completed_tick);
/* Forward native-clock correction; no fabricated ticks. Caller must first
 * apply the correction and invalidate/rebase relevant simulation histories.
 * Only the NEXT tick at this explicit clock is allowed after rebase. */
int chupa_flow_rebase(chupa_flow_t *, chupa_receipt_t, int32_t next_tick);
void chupa_flow_stop(chupa_flow_t *, unsigned reason);
const char *chupa_flow_reason(unsigned reason);
int chupa_flow_current(const chupa_flow_t *, chupa_receipt_t);
_Static_assert(sizeof(chupa_flow_t) <= CHUPA_FLOW_STORAGE_MAX,
               "Chupathingy lifecycle control budget");
#endif
