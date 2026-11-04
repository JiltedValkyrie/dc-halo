/* Native on-foot tick prerequisite; deliberately UNLINKED.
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
    uint32_t connection, revision, life;
    int32_t unit;
    uint8_t player, slot;
    uint16_t reserved;
} opence_tick_identity_t;

typedef struct {
    opence_clock_t clock;
    opence_tick_identity_t identity;
    uint32_t epoch, tick, target;
    float fraction;
    uint8_t active, life_ready, reset_pending, correction;
    uint8_t due, reserved, unsupported_life, padding;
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
/* Validated world inbox only. Changed full object/local-generation/roster life
 * invalidates pending ticks and requests a history reset. Missing/dead/riding
 * life is an explicit unsupported-lifecycle BLOCKER, not a native network
 * pause: complete native death/respawn/vehicle work before runtime integration.
 * Returns 1 for supported bound life, 0 for the lifecycle blocker, -1 for an
 * invalid session/content. Invalid session/content closes the scheduler. */
int opence_tick_bind(opence_tick_t *s, const opence_player_state_t *players);
/* Real packet20 observation through existing clock handler. A forward jump is
 * staged, never applied before history reset acknowledgment. Repeated/older
 * update-number semantics remain native; correction is NOT simulated work. */
opence_clock_decision_t opence_tick_observe(opence_tick_t *s,
                                          const opence_clock_update_t *update);
/* Call only AFTER actually resetting controls/prediction/hit histories and
 * interpolation snapshots. Requires current nonzero epoch. Applies staged
 * target and clears barrier, but completes no tick and grants no input/send.
 * The future caller must then synchronize its own game clock to s->tick. */
int opence_tick_ack_reset(opence_tick_t *s, uint32_t epoch);
/* Native 30Hz/frame budget, at most30 actual ticks. A long frame discards
 * excess whole ticks, as game_time.c; it never advances s->tick by itself.
 * Clock-held frames retain only native fractional remainder, no tick backlog.
 * Unsupported life/reset barrier discard all debt. No control-blocked/pause
 * parameter: online simulation must still run while controls are inhibited.
 * Caller drains every planned tick before another frame; otherwise -1 leaves
 * state unchanged. Bad/nonfinite/negative dt likewise returns -1 unchanged. */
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
