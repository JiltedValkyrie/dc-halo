/* The single player death-to-revert clock (M4), pure and header only so a host test runs it (tests/death_timer_test.c).
 *
 * OpenCE basis (CONFIRMED, paths relative to OpenCE/source):
 *  - game/players.c:5135-5143 players_update_after_game: once every player is dead (and no engine runs) main_lost_map() is called.
 *  - main/main.c:930 main_lost_map: when the map was not lost yet, loss_timer = 0 and the last-tick stamp = game_time_get(); lost_map = TRUE.
 *    A second call while lost does nothing, so the clock starts on the tick of the death and is never restarted by a later call.
 *  - main/main.c:2140 main_death_timer_expired: elapsed = game_time_get() - last_tick (a clock that went BACKWARDS, a checkpoint or core
 *    load, zeroes the timer and counts nothing); last_tick = now; when not advancing (game time paused) it returns FALSE, so a pause
 *    extends the wait; otherwise timer = min(92, timer + elapsed); expired when timer >= 92 ("the original post-increment test expires
 *    on its 92nd 30 Hz update"; render-only frames add nothing because they have no elapsed game ticks).
 *  - main/main.c:2169 main_lost_map_private: on expiry lost_map = FALSE, loss_timer = 0 and game_state_revert() (single player; the
 *    co-op branch is a "port:" addition and not modelled). game_state_revert reloads the last checkpoint, or resets the map when none was
 *    ever saved (level.c: restore_checkpoint, else campaign_begin_state): never a no-op.
 * DC adaptation: none. The tick is gameplay.tick (30 Hz game time); the pause menu is modal in level.c, so a pause never even sees a
 * tick pass, and `advance` is still honoured for any caller that knows the game is paused. */
#ifndef DEATH_TIMER_H
#define DEATH_TIMER_H

#include <stdint.h>

#define DEATH_TIMER_TICKS 92   /* main_death_timer_expired: 3.067 s of game time */

typedef struct {
    uint32_t last_tick;   /* game time at the last call (main_loss_last_tick) */
    uint16_t timer;       /* loss_timer, 0..DEATH_TIMER_TICKS */
    uint8_t active;       /* lost_map: the clock is running */
    uint8_t pad;
} death_timer_t;

/* Nothing running, as after a revert (lost_map FALSE, loss_timer 0). */
static inline void death_timer_reset(death_timer_t *t) {
    t->last_tick = 0;
    t->timer = 0;
    t->active = 0;
    t->pad = 0;
}

/* main_lost_map: starts the clock at `now` unless it already runs. */
static inline void death_timer_start(death_timer_t *t, uint32_t now) {
    if (t->active) return;
    t->last_tick = now;
    t->timer = 0;
    t->active = 1;
}

/* main_lost_map_private: call once per rendered frame. `advance` is 0 while the game time is paused. Returns 1 on the frame the wait is
 * over (the caller reverts and calls death_timer_reset); 0 while waiting and while the clock is not running. */
static inline int death_timer_expired(death_timer_t *t, uint32_t now, int advance) {
    if (!t->active) return 0;
    uint32_t elapsed = 0;
    if (now < t->last_tick) t->timer = 0;   /* the clock moved backwards (a checkpoint load): nothing counts */
    else elapsed = now - t->last_tick;
    t->last_tick = now;
    if (!advance) return 0;
    uint32_t sum = (uint32_t)t->timer + elapsed;
    t->timer = (uint16_t)(sum > DEATH_TIMER_TICKS ? DEATH_TIMER_TICKS : sum);
    return t->timer >= DEATH_TIMER_TICKS;
}

#endif
