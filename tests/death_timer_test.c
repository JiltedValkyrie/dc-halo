/* Host test of src/death_timer.h: the single player death-to-revert clock (main/main.c:main_lost_map, main_death_timer_expired). */
#include <stdint.h>
#include <stdio.h>
#include "death_timer.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main(void) {
    death_timer_t t;
    death_timer_reset(&t);
    CHECK(t.timer == 0 && !t.active);
    CHECK(!death_timer_expired(&t, 1000, 1));   /* not running: never expires, whatever the tick */
    CHECK(!death_timer_expired(&t, 5000, 1));

    /* the wait is 92 game ticks from the tick of the death: 91 are not enough, the 92nd ends it */
    death_timer_start(&t, 100);
    CHECK(t.active && t.timer == 0 && t.last_tick == 100);
    CHECK(!death_timer_expired(&t, 100, 1));    /* the death tick itself: render only, no elapsed ticks */
    for (uint32_t now = 101; now <= 191; now++) CHECK(!death_timer_expired(&t, now, 1));
    CHECK(t.timer == 91);
    CHECK(death_timer_expired(&t, 192, 1));
    CHECK(t.timer == DEATH_TIMER_TICKS);
    death_timer_reset(&t);
    CHECK(!t.active && t.timer == 0 && !death_timer_expired(&t, 300, 1));

    /* render-only frames (the same game tick again and again) add nothing */
    death_timer_start(&t, 10);
    for (int i = 0; i < 500; i++) CHECK(!death_timer_expired(&t, 10, 1));
    CHECK(t.timer == 0);
    for (int i = 0; i < 500; i++) CHECK(!death_timer_expired(&t, 60, 1));
    CHECK(t.timer == 50);

    /* a frame that spans many ticks adds them all (a slow frame), and the sum saturates at 92 */
    death_timer_reset(&t);
    death_timer_start(&t, 0);
    CHECK(!death_timer_expired(&t, 40, 1) && t.timer == 40);
    CHECK(!death_timer_expired(&t, 91, 1) && t.timer == 91);
    CHECK(death_timer_expired(&t, 92, 1));
    death_timer_reset(&t);
    death_timer_start(&t, 0);
    CHECK(death_timer_expired(&t, 100000, 1) && t.timer == DEATH_TIMER_TICKS);   /* saturates, no 16 bit wrap */

    /* a pause extends it: ticks that pass while the game time is paused are not counted, and the stamp moves on */
    death_timer_reset(&t);
    death_timer_start(&t, 1000);
    CHECK(!death_timer_expired(&t, 1030, 1) && t.timer == 30);
    CHECK(!death_timer_expired(&t, 1530, 0) && t.timer == 30 && t.last_tick == 1530);   /* 500 paused ticks */
    CHECK(!death_timer_expired(&t, 1530, 0));
    CHECK(!death_timer_expired(&t, 1591, 1) && t.timer == 91);                          /* 61 more: 30 + 61 */
    CHECK(death_timer_expired(&t, 1592, 1));
    /* paused all the way: never */
    death_timer_reset(&t);
    death_timer_start(&t, 0);
    for (uint32_t now = 1; now < 1000; now++) CHECK(!death_timer_expired(&t, now, 0));
    CHECK(t.timer == 0);

    /* the clock went backwards (a checkpoint load): the timer restarts at 0 and that call counts nothing */
    death_timer_reset(&t);
    death_timer_start(&t, 500);
    CHECK(!death_timer_expired(&t, 560, 1) && t.timer == 60);
    CHECK(!death_timer_expired(&t, 100, 1) && t.timer == 0 && t.last_tick == 100);
    CHECK(!death_timer_expired(&t, 191, 1) && t.timer == 91);
    CHECK(death_timer_expired(&t, 192, 1));

    /* main_lost_map is a no-op while already lost: a second start does not restart the clock */
    death_timer_reset(&t);
    death_timer_start(&t, 10);
    CHECK(!death_timer_expired(&t, 50, 1) && t.timer == 40);
    death_timer_start(&t, 50);
    CHECK(t.timer == 40 && t.last_tick == 50);
    death_timer_start(&t, 70);   /* still running: unchanged */
    CHECK(t.timer == 40 && t.last_tick == 50);
    CHECK(death_timer_expired(&t, 102, 1));

    /* a wrap of the 32 bit game time never happens in play; the stamp arithmetic stays unsigned */
    death_timer_reset(&t);
    death_timer_start(&t, 0xFFFFFFF0u);
    CHECK(!death_timer_expired(&t, 0xFFFFFFFFu, 1) && t.timer == 15);

    if (fails) return 1;
    puts("death timer: ok");
    return 0;
}
