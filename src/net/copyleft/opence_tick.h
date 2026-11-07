/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Native client simulation clock, independent of the current unit's life.
 * OpenCE899219cc source/game/game_time.c:176-185,393-524;
 * source/game/player_queues_new.c:709-715;
 * port/linux/game/network_distributed.c:2764-2797.
 * Planning time is not simulated time. No physics, weapon/life work or send.
 */
#ifndef DCE_OPENCE_TICK_H
#define DCE_OPENCE_TICK_H
#include "opence_clock.h"
#include "opence_player_state.h"

enum { OPENCE_TICK_MAX_FRAME = 30 };
typedef struct {
    uint32_t connection, revision;
    uint8_t player, slot;
    uint16_t reserved;
} opence_tick_identity_t;

typedef struct {
    opence_clock_t clock;
    opence_tick_identity_t identity;
    uint32_t epoch, tick, target;
    float fraction;
    uint8_t active, player_ready, reset_pending, correction;
    uint8_t due, reserved, padding[2];
} opence_tick_t;
_Static_assert(sizeof(opence_tick_t) <= 64, "native tick caller arena budget");

typedef struct {
    opence_tick_identity_t identity;
    uint32_t epoch, tick;
} opence_tick_token_t;

/* Fresh storage only. Do not reinitialize while a token can still exist. State
 * lives in existing native match-union storage; no globals/heap are allocated. */
void opence_tick_init(opence_tick_t *s);
/* Actual loader success/CLIENT_LOADED only, with its real initial local tick.
 * start/close preserve the monotonically increasing reset epoch. Epoch wrap
 * fails closed rather than making an old token current again. Invalid inputs
 * leave state unchanged. New session/content ALWAYS needs a fresh start. */
int opence_tick_start(opence_tick_t *s, uint32_t connection,
                      uint32_t revision, uint32_t loaded_tick);
void opence_tick_close(opence_tick_t *s);
/* Validated immutable session roster only. A local PLAYER continues ticking
 * before its unit arrives, while dead, and across respawn (player_control.c819,
 * player_queues_new.c703-715). Unit identity never changes this clock or clears
 * player input history. The owning runtime separately gates life-specific
 * motion/prediction/hits and rejects unsupported vehicle state.
 * Returns1 for a bound player; invalid session/content/roster returns-1 and
 * closes the scheduler. Changing the player/slot needs a fresh session start. */
int opence_tick_bind(opence_tick_t *s, const opence_player_state_t *players);
/* Real packet20 observation through existing clock handler. A forward jump is
 * staged, never applied before owning-thread rebase acknowledgment. Repeated/older
 * update-number semantics remain native; correction is NOT simulated work. */
opence_clock_decision_t opence_tick_observe(opence_tick_t *s,
                                          const opence_clock_update_t *update);
/* Acknowledge startup or real clock correction on the owning game thread.
 * Rebase the control completion guard/pending frame sample without erasing
 * completed buttons/latches; preserve unit position histories on a forward
 * clock jump, as native does. Session/content changes reset those separately.
 * Requires current nonzero epoch. Applies staged target and clears tick debt,
 * but completes no tick and grants no input/send. Caller synchronizes its own
 * game clock to s->tick before a fresh sample and the next actual simulation. */
int opence_tick_ack_reset(opence_tick_t *s, uint32_t epoch);
/* Native 30Hz/frame budget, at most30 actual ticks. A long frame discards
 * excess whole ticks, as game_time.c; it never advances s->tick by itself.
 * Clock-held frames retain only native fractional remainder, no tick backlog.
 * Startup/reset barriers discard all debt. No control-blocked/pause
 * parameter: online simulation must still run while controls are inhibited.
 * Caller drains every planned tick before another frame; otherwise -1 leaves
 * state unchanged. Bad/nonfinite/negative dt likewise returns -1 unchanged.
 * Ordinary ticks may exceed packet20's 0x3fffffff correction-admission bound.
 * At INT32_MAX no next signed post-tick header exists: returns-1, never wraps. */
int opence_tick_frame(opence_tick_t *s, float seconds);
/* One outstanding reservation. Token binds exact identity, epoch and native
 * tick BEFORE game_tick increments it (player_queues_new.c709-715). Begin is
 * not work. Complete only after ALL actual physics/weapon/life/game work for
 * that tick succeeded; never call for render, host correction or physics-only.
 * Complete consumes token once and advances clock exactly one. It does not
 * create control history, encode input, call sockets, or assert readiness.
 * This trust boundary cannot prove a caller executed the full game tick.
 * Any partial simulation failure requires close + full runtime teardown;
 * never retry the same tick against partially mutated world state. */
int opence_tick_begin(opence_tick_t *s, opence_tick_token_t *token);
int opence_tick_complete(opence_tick_t *s, const opence_tick_token_t *token);
#endif
