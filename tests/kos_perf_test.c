/* Host test for src/kos_perf_core.h: the pair rotation, the per frame values and the dead-counter flag, against a stub of the three kp_hw_* calls. */
#include <stdio.h>
#include "kos_perf_core.h"

static unsigned hw_ev[2], hw_started, hw_stopped;
static uint64_t hw_count[2];
/* The model of the clocks (KOS kernel/perfctr.c, kernel/timer.c): PRFC0 is either KOS's elapsed-time counter (prfc0_timer) or an event; kp_hw_start takes it
 * and clears it, kp_hw_stop gives it back cleared (perf_cntr_timer_enable). TMU2 is the game's clock (timer_*_gettime64) and nothing here touches it. */
static int prfc0_timer = 1;
static uint64_t prfc0_cycles, tmu2_ns;
static uint64_t game_clock_ns(void) { return tmu2_ns; }   /* timer_ns_gettime64 -> timer_gettimespec -> __dreamcast_get_ticks (TMU2) */
static uint64_t model_perf_cntr_timer_ns(void) { return prfc0_timer ? prfc0_cycles * 5u : tmu2_ns; }   /* KOS perf_cntr_timer_ns: the game never calls it */
static void model_run(uint64_t ns) { tmu2_ns += ns; prfc0_cycles += ns / 5u; }
void kp_hw_start(unsigned e0, unsigned e1) { hw_ev[0] = e0; hw_ev[1] = e1; hw_started++; hw_count[0] = hw_count[1] = 0; prfc0_timer = 0; prfc0_cycles = 0; }
void kp_hw_stop(void) { hw_stopped++; prfc0_timer = 1; prfc0_cycles = 0; }
void kp_hw_read(uint64_t out[2]) { out[0] = hw_count[0]; out[1] = hw_count[1]; }

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

int main(void) {
    int failures = 0;
    kp_t k;
    uint64_t now = 1000;
    kp_begin(&k, now);
    CHECK(hw_started == 1 && hw_ev[0] == 0x13 && hw_ev[1] == 0x15 && k.running);
    for (int f = 0; f < KP_PAIR_FRAMES - 1; f++) { now += 33333333u; kp_frame(&k, now); }
    CHECK(!k.res[0].valid && k.cur == 0);   /* not yet */
    hw_count[0] = 3000000; hw_count[1] = 150000;
    now += 33333333u; kp_frame(&k, now);
    CHECK(k.res[0].valid && k.cur == 1 && hw_started == 2 && hw_ev[0] == 0x08 && hw_ev[1] == 0x0f);
    CHECK(kp_per_frame_x100(&k.res[0], 0, 0) == 3000000u * 100u / KP_PAIR_FRAMES);   /* 100000 instructions a frame */
    CHECK(k.res[0].ns == 33333333u * KP_PAIR_FRAMES);
    CHECK(!kp_dead(&k.res[0]));

    /* the rotation wraps after KP_PAIRS pairs and the stall pairs read as cycles */
    for (int p = 1; p < KP_PAIRS; p++) {
        hw_count[0] = 0; hw_count[1] = 0;
        if (p == 3) { hw_count[0] = 2u * KP_CYCLES_PER_MS * KP_PAIR_FRAMES; hw_count[1] = 0; }   /* 2 ms a frame */
        for (int f = 0; f < KP_PAIR_FRAMES; f++) { now += 20000000u; kp_frame(&k, now); }
        if (p == 3) CHECK(kp_per_frame_x100(&k.res[3], 0, 1) == 200u);
    }
    CHECK(k.cur == 0 && hw_ev[0] == 0x13);
    CHECK(kp_share_pct(&k.res[3], 0) == 10u);   /* 2 ms of every 20 ms frame */
    CHECK(kp_dead(&k.res[1]));   /* counters stayed zero over a whole pair */

    /* a restart keeps the stored results and re-arms the current pair */
    const unsigned started = hw_started;
    kp_restart_pair(&k, now);
    CHECK(hw_started == started + 1 && k.frames == 0 && k.res[3].valid);

    kp_end(&k);
    CHECK(hw_stopped == 1 && !k.running);
    kp_frame(&k, now + 1); kp_end(&k);   /* after the end: no read, no second stop */
    CHECK(hw_stopped == 1 && hw_started == started + 1);

    /* start / stop / start with the clock model: the game clock never goes back and every stored pair's time is positive; the PRFC0 timer does go back,
     * which is why nothing in the game may read it (test_perf_window pins that no src file calls perf_cntr_timer_ns) */
    {
        kp_t c;
        uint64_t last = game_clock_ns(), prfc0_before = 0;
        int prfc0_went_back = 0;
        model_run(1000000u);
        kp_begin(&c, game_clock_ns());
        for (int round = 0; round < 3; round++) {
            for (int f = 0; f < KP_PAIR_FRAMES * 2; f++) {
                model_run(16666667u);
                CHECK(game_clock_ns() > last);
                last = game_clock_ns();
                kp_frame(&c, game_clock_ns());
            }
            CHECK(c.res[round * 2 % KP_PAIRS].valid && c.res[round * 2 % KP_PAIRS].ns > 0);
            prfc0_before = model_perf_cntr_timer_ns();
            kp_end(&c);   /* the view is left, frozen or paused, or the level ends (perf_close) */
            CHECK(!c.running && prfc0_timer);
            prfc0_went_back |= model_perf_cntr_timer_ns() < prfc0_before;
            model_run(500000000u);   /* half a second on another view */
            CHECK(game_clock_ns() > last);
            last = game_clock_ns();
            kp_resume(&c, game_clock_ns());
            CHECK(c.running && !prfc0_timer && c.base_ns == game_clock_ns());
        }
        kp_end(&c);
        kp_end(&c);   /* perf_close after the view already stopped them: safe */
        CHECK(prfc0_timer && !c.running);
        CHECK(prfc0_went_back);
    }
    printf(failures ? "FAILED\n" : "kos_perf_test: ok\n");
    return failures != 0;
}
