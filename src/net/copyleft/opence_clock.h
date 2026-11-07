/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* OpenCE 899219cc packet20 / distributed-client clock prerequisite, unlinked.
 * source/networking/network_messages.c:459-473 (codec),
 * network_server_manager.c:2739-2764 (zero actions),
 * network_client_manager.c:1631-1681,1755-1790 (clock),
 * source/game/game_time.c:485-503 (hold). No simulation or wall-time source. */
#ifndef DCE_OPENCE_CLOCK_H
#define DCE_OPENCE_CLOCK_H
#include <stddef.h>
#include <stdint.h>

enum { OPENCE_CLOCK_MAX_TIME = 0x3fffffff, OPENCE_CLOCK_TICKS_PER_SECOND = 30,
       OPENCE_CLOCK_MAX_ACTIONS = 128, OPENCE_CLOCK_MIN_FRAME = 17,
       OPENCE_CLOCK_MAX_FRAME = 3857 };

typedef struct {
    uint32_t update_number;
    int32_t random_seed, game_time;
    uint16_t action_count;
} opence_clock_update_t;

/* Complete borrowed session event frame, network byte order; never retained.
 * Returns 1 only for exact packet20/version1/type3/flags0 framing, else 0;
 * failure leaves output unchanged. Count is one byte, max128; each action
 * occupies 30 wire bytes. Codec pad fields occupy decoded RAM ONLY, not wire.
 * Actions and seed are ignored by the native distributed clock handler. Actions
 * are bounded/skipped here, not simulated or rejected for unsupported content.
 * Host currently sends count0; accepting nonzero matches native ignored actions.
 * No validity/freshness restriction on time or update number in this decoder. */
int opence_clock_decode(opence_clock_update_t *out, const uint8_t *frame, size_t size);

typedef struct {
    uint32_t next_update_number;
    uint8_t active, pending;
} opence_clock_t;
_Static_assert(sizeof(opence_clock_t) <= 8, "native clock caller arena budget");

typedef enum {
    OPENCE_CLOCK_HOLD,      /* no gameplay tick while inactive / first time pending */
    OPENCE_CLOCK_UNCHANGED, /* clock can run normally; no correction */
    OPENCE_CLOCK_CORRECT    /* apply target without inventing simulated ticks */
} opence_clock_decision_t;

void opence_clock_reset(opence_clock_t *s);
/* Call only after real loader success and successful real CLIENT_LOADED send.
 * Caller owns game_time_start and latejoin16bit + actual loading elapsed (<60s)
 * bootstrap. Start always waits for first valid full host time, including an
 * ordinary match start. Restart/disconnect/content change requires reset. */
void opence_clock_start(opence_clock_t *s);
int opence_clock_held(const opence_clock_t *s);
/* Caller supplies actual nonnegative current client game tick, never render or
 * wall time. Active observations ALWAYS set next_update=update+1 modulo2^32,
 * even invalid time, repeat, older update or wrap: native has no freshness gate.
 * Host times outside0..MAX_TIME leave pending unchanged. First valid time clears
 * pending and corrects only forward. Later correction requires host>current+30
 * (exactly30 does nothing); backward/stalled host times never rewind/hold again.
 * No observation/no packet changes no state; caller may use held() each frame.
 * CORRECT writes target only: caller MUST discard control/prediction/hit clock
 * histories and fractional tick debt before applying it. Correction itself runs
 * no gameplay, creates no input and earns no completed-tick notification.
 * Other results leave target unchanged. NULL state/update/target fails HOLD
 * without mutation. Inactive observations are ignored until start(). */
opence_clock_decision_t opence_clock_observe(opence_clock_t *s,
    uint32_t current_tick, const opence_clock_update_t *update, uint32_t *target);
#endif
