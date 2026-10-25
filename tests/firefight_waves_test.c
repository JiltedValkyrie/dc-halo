/* Host test of src/firefight_waves.h (FIREFIGHT piece B): the director's timing, the spawn orders, the style and the score.
 * gcc -std=c11 -Wall -Wextra -Werror -I src tests/firefight_waves_test.c -lm */
#include <stdio.h>
#include <string.h>
#include "firefight_waves.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

/* A run: the player stands still, every enemy made lives `life` seconds after it spawned (a simple model of a fight). */
typedef struct { float born, die; } unit_t;

int main(void) {
    /* the numbers of a wave */
    CHECK(ff_wave_units(1) == 9 && ff_wave_units(10) == 36 && ff_wave_units(14) == 48);
    CHECK(ff_wave_interval(1) == 2.75f && ff_wave_interval(9) == 0.8f && ff_wave_interval(20) == 0.8f);
    CHECK(ff_wave_burst(5) == 1 && ff_wave_burst(6) == 2 && ff_wave_burst(12) == 2);
    for (unsigned roster = 1; roster <= FF_ROSTER_MAX; roster++) {
        unsigned last = 0;
        for (int w = 1; w <= 14; w++) {
            const unsigned r = ff_roster_reach(roster, w);
            CHECK(r >= 1 && r <= roster && r >= last);
            last = r;
        }
        CHECK(ff_roster_reach(roster, 10) == roster && ff_roster_reach(roster, 11) == roster);
    }
    CHECK(ff_roster_reach(0, 5) == 0);
    /* the pick favours the newest of the reach and stays inside it */
    {
        unsigned count[8] = { 0 };
        for (unsigned n = 0; n < 4000; n++) {
            const unsigned j = ff_roster_pick(77u, 3, n, 5);
            CHECK(j < 5);
            count[j]++;
        }
        CHECK(count[4] > count[0] * 2);
        CHECK(ff_roster_pick(1u, 1, 0, 1) == 0 && ff_roster_pick(1u, 1, 0, 0) == 0);
    }
    /* the roster tables: names, kinds, factions, heavy only the hunter */
    {
        unsigned n;
        const ff_unit_def_t *t = ff_roster_table(FF_SIDE_FLOOD, &n);
        CHECK(n == 17 && n <= FF_ROSTER_MAX);
        for (unsigned i = 0; i < n; i++) CHECK(t[i].model && t[i].variant && t[i].faction == 3 && t[i].kind >= 6 && t[i].kind <= 8 && !t[i].heavy);
        t = ff_roster_table(FF_SIDE_COVENANT, &n);
        CHECK(n == 13 && n <= FF_ROSTER_MAX);
        unsigned heavy = 0;
        for (unsigned i = 0; i < n; i++) { CHECK(t[i].faction == 2 && t[i].kind >= 2 && t[i].kind <= 5); heavy += t[i].heavy; }
        CHECK(heavy == 1 && t[n - 1].heavy && t[n - 1].kind == 5);
    }
    /* the spawn point: on the circle, far from the player when it can be, facing him */
    {
        for (int k = 0; k < 400; k++) {
            const float player[2] = { (float)(k % 20 - 10) * 0.9f, (float)(k / 20 - 10) * 0.9f };
            float p[3];
            ff_spawn_point(5u + (uint32_t)k, 1 + k % 10, (unsigned)k, player, p);
            CHECK(fabsf(sqrtf(p[0] * p[0] + p[1] * p[1]) - FF_SPAWN_R) < 1e-3f);
            const float dx = p[0] - player[0], dy = p[1] - player[1];
            CHECK(sqrtf(dx * dx + dy * dy) >= FF_SPAWN_MIN_DIST - 1e-3f || sqrtf(player[0] * player[0] + player[1] * player[1]) > FF_SPAWN_R - FF_SPAWN_MIN_DIST);
            CHECK(fabsf(cosf(p[2]) * (player[0] - p[0]) + sinf(p[2]) * (player[1] - p[1])) >= 0.0f);   /* a finite yaw */
        }
    }
    /* the timeline of a run where enemies die as fast as they are made (live stays 0): 30 s, wave 1, waves back to back with 4 s breaks, victory after wave 10 */
    {
        ff_dir_t d;
        ff_dir_init(&d, 99u, 6);
        const float player[2] = { 0, 0 };
        ff_order_t orders[16];
        unsigned live = 0, events, total_made = 0;
        float t = 0, wave_start[12] = { 0 };
        int victory = 0, last_wave = 0;
        unsigned made_in_wave[12] = { 0 };
        const float dt = 1.0f / 30.0f;
        for (int frame = 0; frame < 30 * 1500 && !victory; frame++) {
            const int wave_before = d.wave;
            const unsigned n = ff_dir_step(&d, dt, live, player, orders, 16, &events);
            t += dt;
            if (events & FF_EV_WAVE_START) {
                CHECK(d.wave == last_wave + 1);
                last_wave = d.wave;
                if (d.wave < 12) wave_start[d.wave] = t;
            }
            total_made += n;
            if (wave_before >= 1 && wave_before < 12) made_in_wave[wave_before] += n;   /* the order belongs to the wave that made it, even when it ended in the same frame */
            for (unsigned i = 0; i < n; i++) { CHECK(orders[i].roster_index < 6); }
            live = 0;   /* they die at once */
            if (events & FF_EV_VICTORY) victory = 1;
        }
        CHECK(victory && last_wave == 10);
        CHECK(fabsf(wave_start[1] - FF_PRE_WAVE_S) < 0.1f);
        for (int w = 1; w <= 10; w++) CHECK(made_in_wave[w] == ff_wave_units(w));
        unsigned expect = 0;
        for (int w = 1; w <= 10; w++) expect += ff_wave_units(w);
        CHECK(total_made == expect);
        for (int w = 2; w <= 10; w++) CHECK(wave_start[w] - wave_start[w - 1] >= FF_BREAK_S);
        printf("a perfect run: 10 waves, %u units, victory at %.0f s\n", total_made, (double)t);
    }
    /* a slow player: nobody ever dies, so the waves come every 40 s and the live cap holds */
    {
        ff_dir_t d;
        ff_dir_init(&d, 7u, 17);
        const float player[2] = { 3, 2 };
        ff_order_t orders[16];
        unsigned live = 0, events, peak = 0;
        float t = 0, start[8] = { 0 };
        int waves = 0;
        for (int frame = 0; frame < 30 * 330; frame++) {
            const unsigned n = ff_dir_step(&d, 1.0f / 30.0f, live, player, orders, 16, &events);
            live += n;
            t += 1.0f / 30.0f;
            if (live > peak) peak = live;
            if (events & FF_EV_WAVE_START) { waves = d.wave; if (waves < 8) start[waves] = t; }
        }
        CHECK(peak <= FF_LIVE_CAP);
        CHECK(waves >= 8);   /* 30 s + 40 s each: wave 8 begins at 310 s */
        CHECK(fabsf(start[2] - start[1] - FF_WAVE_MAX_S) < 0.2f && fabsf(start[3] - start[2] - FF_WAVE_MAX_S) < 0.2f);
        printf("a standing player: peak %u alive, wave %d at %.0f s\n", peak, waves, (double)t);
    }
    /* endless: after the victory the next wave is 11 */
    {
        ff_dir_t d;
        ff_dir_init(&d, 3u, 5);
        const float player[2] = { 0, 0 };
        ff_order_t orders[16];
        unsigned events;
        int victory = 0;
        for (int frame = 0; frame < 30 * 1500 && !victory; frame++) {
            ff_dir_step(&d, 1.0f / 30.0f, 0, player, orders, 16, &events);
            victory = (events & FF_EV_VICTORY) != 0;
        }
        CHECK(victory && d.state == FF_DIR_VICTORY && d.wave == 10);
        ff_dir_go_endless(&d);
        int started = 0;
        for (int frame = 0; frame < 30 * 20 && !started; frame++) {
            ff_dir_step(&d, 1.0f / 30.0f, 0, player, orders, 16, &events);
            if (events & FF_EV_WAVE_START) started = d.wave;
        }
        CHECK(started == 11);
    }
    /* the cap holds the queue and nothing is lost: a full house makes no unit, then catches up */
    {
        ff_dir_t d;
        ff_dir_init(&d, 11u, 4);
        const float player[2] = { 0, 0 };
        ff_order_t orders[16];
        unsigned events, made = 0;
        for (int frame = 0; frame < 30 * 32; frame++) made += ff_dir_step(&d, 1.0f / 30.0f, FF_LIVE_CAP, player, orders, 16, &events);
        CHECK(made == 0 && d.to_spawn == ff_wave_units(1));
        for (int frame = 0; frame < 30 * 40; frame++) made += ff_dir_step(&d, 1.0f / 30.0f, 0, player, orders, 16, &events);
        CHECK(made >= ff_wave_units(1));
    }
    /* score: her formula and worked example (wave 3, 14 kills, 80 health at the end, 12 style: 3 * 14 + 80 * 12 * 0.14 = 176.4 -> 176) */
    {
        CHECK(ff_wave_score(3, 14, 80.0f, 12) == 176);
        CHECK(ff_wave_score(1, 0, 100.0f, 0) == 0 && ff_wave_score(10, 36, 0.0f, 50) == 360);
        CHECK(ff_wave_score(2, 5, 250.0f, 10) == ff_wave_score(2, 5, 100.0f, 10) && ff_wave_score(2, 5, -5.0f, 10) == 10);
        ff_wave_t w;
        ff_wave_reset(&w);
        unsigned c;
        float now = 10.0f;
        CHECK(ff_wave_kill(&w, now, FF_K_PLAIN | FF_K_HEADSHOT, &c) == 3 && c == FF_C_HEADSHOT);   /* the first: no multikill */
        now += 1.0f;
        CHECK(ff_wave_kill(&w, now, FF_K_PLAIN | FF_K_MELEE, &c) == 3 && c == (FF_C_MELEE | FF_C_MULTIKILL));   /* melee 2 + multi 1 */
        now += 1.0f;
        CHECK(ff_wave_kill(&w, now, FF_K_PLAIN, &c) == 1 && c == FF_C_MULTIKILL);   /* a plain bullet in the chain: +1 */
        now += 5.0f;
        CHECK(ff_wave_kill(&w, now, FF_K_PLAIN | FF_K_GRENADE | FF_K_LOOTED, &c) == 3 && c == (FF_C_GRENADE | FF_C_LOOTED));   /* a new run */
        CHECK(ff_wave_kill(&w, now + 0.5f, 0, &c) == 0 && c == 0);   /* not the player's: counts a kill, no style, the chain is untouched */
        CHECK(w.kills == 5 && w.style == 10);
        CHECK(ff_wave_kill(&w, now + 1.0f, FF_K_PLAIN | FF_K_AIRBORNE | FF_K_ROADKILL, &c) == 2 + 4 + 1 && (c & FF_C_MULTIKILL));
        const unsigned style_before = w.style;
        const int s = ff_wave_close(&w, 4, 90.0f, &c);   /* no damage taken: +10 */
        CHECK(c == FF_C_NO_DAMAGE && w.style == style_before + FF_STYLE_NO_DAMAGE);
        CHECK(s == ff_wave_score(4, 6, 90.0f, style_before + 10));
        ff_wave_reset(&w);
        w.damaged = 1;
        CHECK(ff_wave_close(&w, 1, 50.0f, &c) == 0 && c == 0);
    }
    printf(failures ? "firefight_waves_test: %d FAILED\n" : "firefight_waves_test: ok\n", failures);
    return failures != 0;
}
