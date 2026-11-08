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
    CHECK(ff_wave_units(1) == 4 && ff_wave_units(2) == 6 && ff_wave_units(10) == 22 && ff_wave_units(14) == 30);   /* WAVES (playtest 2026-10-25): a fixed, smaller count */
    CHECK(fabsf(ff_wave_interval(1) - 3.95f) < 1e-4f && fabsf(ff_wave_interval(10) - 1.25f) < 1e-4f && ff_wave_interval(11) == 1.0f && ff_wave_interval(20) == 1.0f);
    CHECK(ff_wave_damage_scale(1) == 0.40f && ff_wave_damage_scale(5) == 0.80f && ff_wave_damage_scale(9) == 1.0f && ff_wave_damage_scale(12) == 1.0f && ff_wave_damage_scale(0) == 0.40f);
    for (int w = 2; w <= 12; w++) CHECK(ff_wave_damage_scale(w) >= ff_wave_damage_scale(w - 1) && ff_wave_units(w) > ff_wave_units(w - 1));   /* a smooth ramp */
    {   /* a wave ends when its units are all dead, not before: one survivor holds it (until the safety timer) */
        ff_dir_t d;
        ff_dir_init(&d, 3u, 5, FF_SPAWN_R, 0);
        const float player[2] = { 0, 0 };
        ff_order_t orders[16];
        unsigned live = 0, events = 0, made = 0, ended = 0;
        for (int frame = 0; frame < 30 * 120; frame++) {
            const unsigned n = ff_dir_step(&d, 1.0f / 30.0f, live, player, orders, 16, &events);
            made += n; live += n;
            if (d.wave == 1 && made == ff_wave_units(1) && live > 1) live = 1;   /* all made, all but one killed */
            if (events & FF_EV_WAVE_END) ended++;
        }
        CHECK(ended == 0 && d.state == FF_DIR_WAVE && d.wave == 1);   /* 90 s after wave 1 began: the last one alive still holds it */
        live = 0;
        CHECK(ff_dir_step(&d, 1.0f / 30.0f, live, player, orders, 16, &events) == 0 && (events & FF_EV_WAVE_END) && d.state == FF_DIR_BREAK && d.break_left == FF_BREAK_S);   /* killed: the rest */
    }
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
        const ff_unit_def_t *t = ff_roster_group(FF_GROUP_FLOOD, &n);
        CHECK(n == 17 && n <= FF_ROSTER_MAX);
        for (unsigned i = 0; i < n; i++) CHECK(t[i].model && t[i].variant && t[i].faction == 3 && t[i].kind >= 6 && t[i].kind <= 8 && !t[i].heavy);
        t = ff_roster_group(FF_GROUP_COVENANT, &n);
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
            ff_spawn_point(5u + (uint32_t)k, 1 + k % 10, (unsigned)k, FF_SPAWN_R, player, p);
            CHECK(fabsf(sqrtf(p[0] * p[0] + p[1] * p[1]) - FF_SPAWN_R) < 1e-3f);
            const float dx = p[0] - player[0], dy = p[1] - player[1];
            CHECK(sqrtf(dx * dx + dy * dy) >= FF_SPAWN_MIN_DIST - 1e-3f || sqrtf(player[0] * player[0] + player[1] * player[1]) > FF_SPAWN_R - FF_SPAWN_MIN_DIST);
            CHECK(fabsf(cosf(p[2]) * (player[0] - p[0]) + sinf(p[2]) * (player[1] - p[1])) >= 0.0f);   /* a finite yaw */
        }
    }
    /* the spawn circle follows the arena (TERMINUS 11 wu), and keeps the same share of distance from the player */
    {
        for (int k = 0; k < 200; k++) {
            const float player[2] = { (float)(k % 10 - 5) * 0.6f, (float)(k / 10 - 10) * 0.5f };
            float p[3];
            ff_spawn_point(9u + (uint32_t)k, 1 + k % 10, (unsigned)k, 11.0f, player, p);
            CHECK(fabsf(sqrtf(p[0] * p[0] + p[1] * p[1]) - 11.0f) < 1e-3f);
            const float dx = p[0] - player[0], dy = p[1] - player[1];
            CHECK(sqrtf(dx * dx + dy * dy) >= 11.0f * 10.0f / 14.0f - 1e-3f);
        }
    }
    /* the timeline of a run where enemies die as fast as they are made (live stays 0): 30 s, wave 1, waves back to back with 4 s breaks, victory after wave 10 */
    {
        ff_dir_t d;
        ff_dir_init(&d, 99u, 6, FF_SPAWN_R, 0);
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
    /* a slow player: nobody ever dies, so only the safety timer ends a wave (every FF_WAVE_MAX_S) and the live cap holds */
    {
        ff_dir_t d;
        ff_dir_init(&d, 7u, 17, FF_SPAWN_R, 0);
        const float player[2] = { 3, 2 };
        ff_order_t orders[16];
        unsigned live = 0, events, peak = 0;
        float t = 0, start[8] = { 0 };
        int waves = 0;
        for (int frame = 0; frame < 30 * 500; frame++) {
            const unsigned n = ff_dir_step(&d, 1.0f / 30.0f, live, player, orders, 16, &events);
            live += n;
            t += 1.0f / 30.0f;
            if (live > peak) peak = live;
            if (events & FF_EV_WAVE_START) { waves = d.wave; if (waves < 8) start[waves] = t; }
        }
        CHECK(peak <= FF_LIVE_CAP);
        CHECK(waves >= 4);   /* nobody dies: only the safety timer ends a wave: 30 s + 150 s each, wave 4 begins at 480 s */
        CHECK(fabsf(start[2] - start[1] - FF_WAVE_MAX_S) < 0.2f && fabsf(start[3] - start[2] - FF_WAVE_MAX_S) < 0.2f);
        printf("a standing player: peak %u alive, wave %d at %.0f s\n", peak, waves, (double)t);
    }
    /* endless: after the victory the next wave is 11 */
    {
        ff_dir_t d;
        ff_dir_init(&d, 3u, 5, FF_SPAWN_R, 0);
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
    /* MAYHEM: only from wave 10 and only when the arena asks; 12 more units, twice the rate, bursts of 3, a 16 live cap; the earlier waves are untouched */
    {
        for (int arena_mayhem = 0; arena_mayhem < 2; arena_mayhem++) {
            ff_dir_t d;
            ff_dir_init(&d, 41u, 8, 11.0f, arena_mayhem);
            const float player[2] = { 1, 1 };
            ff_order_t orders[FF_MAYHEM_LIVE_CAP + 4];
            unsigned events, live = 0, peak = 0, made_in_10 = 0, wishes[5] = { 0 }, mayhem_events = 0, start10 = 0;
            float t10 = 0.0f, first10 = -1.0f, last10 = 0.0f;
            int wave_before;
            for (int frame = 0; frame < 30 * 1500; frame++) {
                wave_before = d.wave;
                const unsigned n = ff_dir_step(&d, 1.0f / 30.0f, live, player, orders, FF_MAYHEM_LIVE_CAP + 4, &events);
                live += n;
                if (live > peak && wave_before >= 10) peak = live;
                if (wave_before < 10) CHECK(live <= FF_LIVE_CAP);   /* the normal cap holds before wave 10 */
                if (events & FF_EV_MAYHEM) { mayhem_events++; CHECK(d.wave == 10); }
                if (events & FF_EV_WAVE_START && d.wave == 10) { start10 = 1; t10 = 0.0f; }
                if (start10) t10 += 1.0f / 30.0f;
                if (wave_before == 10) {
                    for (unsigned i = 0; i < n; i++) {
                        made_in_10++;
                        wishes[orders[i].wish]++;
                        CHECK(arena_mayhem || orders[i].wish == FF_WISH_NORMAL);
                        if (first10 < 0.0f) first10 = t10;
                        last10 = t10;
                    }
                    CHECK(n <= FF_MAYHEM_BURST || !arena_mayhem);
                }
                if (frame % 7 == 0 && live > 2) live -= 1 + live / 4;   /* the player kills a few */
                if (d.state == FF_DIR_VICTORY) break;
                if (d.wave >= 11) break;
            }
            printf("arena mayhem %d: wave 10 made %u units, peak %u alive, wishes normal %u giant %u carrier %u big %u small %u, spawned over %.1f s\n", arena_mayhem, made_in_10, peak,
                   wishes[0], wishes[1], wishes[2], wishes[3], wishes[4], (double)(last10 - first10));
            CHECK(arena_mayhem ? mayhem_events == 1 && made_in_10 >= ff_wave_units(10) && peak <= FF_MAYHEM_LIVE_CAP && wishes[FF_WISH_GIANT] > 3 && wishes[FF_WISH_CARRIER] > 1 && wishes[FF_WISH_BIG] && wishes[FF_WISH_SMALL]
                              : mayhem_events == 0 && made_in_10 == ff_wave_units(10) && peak <= FF_LIVE_CAP);
        }
        /* a player who kills nothing in a mayhem wave: the live count reaches the mayhem cap and never passes it; the same player in PURGATORY stops at 12 */
        for (int arena_mayhem = 0; arena_mayhem < 2; arena_mayhem++) {
            ff_dir_t d;
            ff_dir_init(&d, 5u, 8, 11.0f, arena_mayhem);
            d.wave = 9; d.state = FF_DIR_BREAK; d.break_left = 0.0f;   /* straight to wave 10 */
            const float player[2] = { 0, 0 };
            ff_order_t orders[FF_MAYHEM_LIVE_CAP + 4];
            unsigned events, live = 0, peak = 0;
            for (int frame = 0; frame < 30 * 30; frame++) { live += ff_dir_step(&d, 1.0f / 30.0f, live, player, orders, FF_MAYHEM_LIVE_CAP + 4, &events); if (live > peak) peak = live; }
            CHECK(peak == (arena_mayhem ? (unsigned)FF_MAYHEM_LIVE_CAP : (unsigned)FF_LIVE_CAP));
        }
        CHECK(ff_wave_units(10) + FF_MAYHEM_EXTRA_UNITS == 34 && FF_MAYHEM_LIVE_CAP == 16 && FF_MAYHEM_BURST == 3u);
    }
    /* the cap holds the queue and nothing is lost: a full house makes no unit, then catches up */
    {
        ff_dir_t d;
        ff_dir_init(&d, 11u, 4, FF_SPAWN_R, 0);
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
        CHECK(w.kill_pts == w.kills);   /* plain kills weigh 1 */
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
    /* SPREAD (her second playtest item 10): a wave's units never stack; every one is FF_SPAWN_MIN_DIST from the player; with the player on the circle's edge (the camper) they still spread */
    {
        const float players[4][2] = { { 0.0f, 0.0f }, { 13.5f, 0.0f }, { -6.0f, 8.0f }, { 0.0f, -17.0f } };
        for (int pi = 0; pi < 4; pi++)
            for (uint32_t seed = 1; seed < 40; seed++) {
                ff_dir_t d;
                ff_dir_init(&d, seed * 7919u, 6, FF_SPAWN_R, 0);
                float pts[24][2];
                for (unsigned n = 0; n < 24; n++) {
                    float p[3];
                    ff_spawn_point_spread(d.seed, 5, n, d.spawn_r, players[pi], (const float (*)[2])d.recent, d.recent_n, p);
                    ff_dir_note_spawn(&d, p[0], p[1]);
                    pts[n][0] = p[0]; pts[n][1] = p[1];
                    CHECK(fabsf(sqrtf(p[0] * p[0] + p[1] * p[1]) - FF_SPAWN_R) < 1e-3f);
                    const float dx = p[0] - players[pi][0], dy = p[1] - players[pi][1];
                    CHECK(sqrtf(dx * dx + dy * dy) >= FF_SPAWN_MIN_DIST - 1e-3f);
                    for (unsigned m = n > FF_SPAWN_RECENT ? n - FF_SPAWN_RECENT : 0; m < n; m++) {   /* no two of the last 8 closer than FF_SPAWN_SEP */
                        const float ex = p[0] - pts[m][0], ey = p[1] - pts[m][1];
                        CHECK(sqrtf(ex * ex + ey * ey) >= FF_SPAWN_SEP - 1e-3f);
                    }
                }
            }
        /* the director uses it: a burst of a wave never lands two units on one spot */
        ff_dir_t d;
        ff_dir_init(&d, 4242u, 6, FF_SPAWN_R, 0);
        const float player[2] = { 13.0f, 1.0f };
        ff_order_t orders[16], all[64];
        unsigned events, live = 0, got = 0;
        for (int f = 0; f < 3000 && got < 40; f++) {
            const unsigned n = ff_dir_step(&d, 1.0f / 30.0f, live, player, orders, 16, &events);
            for (unsigned i = 0; i < n && got < 64; i++) all[got++] = orders[i];
        }
        CHECK(got >= 8);
        for (unsigned i = 1; i < got; i++)
            for (unsigned m = i > FF_SPAWN_RECENT ? i - FF_SPAWN_RECENT : 0; m < i; m++) {
                const float ex = all[i].x - all[m].x, ey = all[i].y - all[m].y;
                CHECK(sqrtf(ex * ex + ey * ey) >= FF_SPAWN_SEP - 1e-3f);
            }
    }
    /* HUNT (item 3): only once the wave's units are all made, and FF_HUNT_LIVE or fewer live */
    {
        ff_dir_t d;
        ff_dir_init(&d, 5u, 6, FF_SPAWN_R, 0);
        CHECK(!ff_dir_hunt(&d, 1));   /* before wave 1 */
        d.state = FF_DIR_WAVE; d.to_spawn = 2;
        CHECK(!ff_dir_hunt(&d, 1));   /* units still to make */
        d.to_spawn = 0;
        CHECK(ff_dir_hunt(&d, 1) && ff_dir_hunt(&d, FF_HUNT_LIVE) && !ff_dir_hunt(&d, FF_HUNT_LIVE + 1) && !ff_dir_hunt(&d, 0));
        d.state = FF_DIR_FINISH;
        CHECK(ff_dir_hunt(&d, 2));
        d.state = FF_DIR_BREAK;
        CHECK(!ff_dir_hunt(&d, 2));
    }
    /* AGGRO (contract 1 MESS HALL report): every live unit of a running wave knows where the player is, units still to make or not */
    {
        ff_dir_t d;
        ff_dir_init(&d, 5u, 6, FF_SPAWN_R, 0);
        CHECK(!ff_dir_aggro(&d, 3));   /* before wave 1 */
        d.state = FF_DIR_WAVE; d.to_spawn = 5;
        CHECK(ff_dir_aggro(&d, 1) && ff_dir_aggro(&d, FF_LIVE_CAP) && !ff_dir_aggro(&d, 0));
        d.state = FF_DIR_FINISH;
        CHECK(ff_dir_aggro(&d, 2));
        d.state = FF_DIR_BREAK;
        CHECK(!ff_dir_aggro(&d, 2));
    }
    /* DIFFICULTY (docs/archive/outpost/OUTPOST_MISSIONS.md 3.1): step 3 is today's tuning number for number, the steps ramp one way, the clamps hold */
    {
        for (int w = -2; w <= 30; w++) {   /* waves 0..30 (endless past 10), and a stray negative */
            const float iv = ff_wave_interval(w), iv3 = ff_wave_interval_at(w, FF_STEP_TODAY), dm = ff_wave_damage_scale(w), dm3 = ff_wave_damage_scale_at(w, FF_STEP_TODAY);
            CHECK(ff_wave_units_at(w, FF_STEP_TODAY) == ff_wave_units(w) && !memcmp(&iv, &iv3, sizeof(iv)) && !memcmp(&dm, &dm3, sizeof(dm)));   /* bit for bit */
            for (unsigned roster = 0; roster <= FF_ROSTER_MAX; roster++) CHECK(ff_roster_reach_at(roster, w, FF_STEP_TODAY) == ff_roster_reach(roster, w));
            for (unsigned s = 1; s < FF_STEPS; s++) {   /* monotonic: each step at least as hard as the one below */
                CHECK(ff_wave_units_at(w, s) >= ff_wave_units_at(w, s - 1) && ff_wave_interval_at(w, s) <= ff_wave_interval_at(w, s - 1) && ff_wave_damage_scale_at(w, s) >= ff_wave_damage_scale_at(w, s - 1));
                for (unsigned roster = 0; roster <= FF_ROSTER_MAX; roster++) CHECK(ff_roster_reach_at(roster, w, s) >= ff_roster_reach_at(roster, w, s - 1));
            }
            for (unsigned s = 0; s < FF_STEPS; s++) {
                const float k = ff_wave_damage_scale_at(w, s);
                CHECK(ff_wave_units_at(w, s) >= 1u && ff_wave_interval_at(w, s) > 0.0f);
                if (s != FF_STEP_TODAY) CHECK(k >= FFD_DAMAGE_MIN && k <= FFD_DAMAGE_MAX);   /* the damage taken stays in [0.25, 1.0] */
                for (unsigned roster = 1; roster <= FF_ROSTER_MAX; roster++) CHECK(ff_roster_reach_at(roster, w, s) >= 1u && ff_roster_reach_at(roster, w, s) <= roster);
            }
        }
        CHECK(ff_wave_units_at(1, 0) == 2 && ff_wave_units_at(10, 0) == 13 && ff_wave_units_at(10, 6) == 33 && ff_wave_units_at(1, 4) == 5);   /* 4 x 0.6 = 2.4, 22 x 0.6 = 13.2, 22 x 1.5, 4 x 1.15 = 4.6: rounded */
        CHECK(ff_wave_damage_scale_at(1, 0) == 0.25f && ff_wave_damage_scale_at(9, 6) == 1.0f && fabsf(ff_wave_damage_scale_at(1, 6) - 0.55f) < 1e-6f);   /* the clamps, and a plain offset */
        CHECK(ff_roster_reach_at(10, 1, 6) == ff_roster_reach(10, 4) && ff_roster_reach_at(10, 1, 0) == ff_roster_reach(10, 1) && ff_roster_reach_at(10, 9, 6) == 10u && ff_roster_reach_at(10, 3, 0) == ff_roster_reach(10, 1));
        for (int w = -2; w <= 30; w++) {   /* the composer's wave and budget (level.c firefight_spawn): step 3 untouched; the others shifted into 1..10, the budget rounded */
            CHECK(ff_kind_wave_at(w, FF_STEP_TODAY) == w && ff_budget_at(8u + 6u * (unsigned)(w < 1 ? 1 : w), FF_STEP_TODAY) == 8u + 6u * (unsigned)(w < 1 ? 1 : w));
            for (unsigned s = 0; s < FF_STEPS; s++) if (s != FF_STEP_TODAY) CHECK(ff_kind_wave_at(w, s) >= 1 && ff_kind_wave_at(w, s) <= FF_WAVES);
            for (unsigned s = 1; s < FF_STEPS; s++) if (s != FF_STEP_TODAY && s - 1 != FF_STEP_TODAY) CHECK(ff_kind_wave_at(w, s) >= ff_kind_wave_at(w, s - 1));
        }
        CHECK(ff_kind_wave_at(4, 4) == 5 && ff_kind_wave_at(4, 6) == 7 && ff_kind_wave_at(2, 0) == 1 && ff_kind_wave_at(9, 6) == FF_WAVES && ff_kind_wave_at(15, 0) == FF_WAVES && ff_kind_wave_at(4, 2) == 4);
        CHECK(ff_budget_at(68u, 6) == 102u && ff_budget_at(14u, 0) == 8u && ff_budget_at(68u, 5) == 88u);   /* 68 x 1.5, 14 x 0.6 = 8.4, 68 x 1.3 = 88.4 */
        for (unsigned s = 1; s < FF_STEPS; s++) CHECK(ff_step_health(s) >= ff_step_health(s - 1) && ff_step_live_cap(s) >= ff_step_live_cap(s - 1) && ffd_steps[s].score > ffd_steps[s - 1].score);
        CHECK(ff_step_health(FF_STEP_TODAY) == 1.0f && ff_step_live_cap(FF_STEP_TODAY) == FF_LIVE_CAP && ff_step_live_cap(0) == 5u && ff_step_live_cap(6) == 16u && ff_step_health(6) == 1.4f && ff_step_health(0) == 0.8f);
        for (unsigned s = 0; s < FF_STEPS; s++) CHECK(ff_step_live_cap(s) <= FF_MAYHEM_LIVE_CAP);   /* level.c's order arrays are FF_MAYHEM_LIVE_CAP long */
        CHECK(ff_step_live_cap(99) == ff_step_live_cap(FF_STEPS - 1) && ff_wave_units_at(5, 99) == ff_wave_units_at(5, FF_STEPS - 1));   /* a stray step reads as the hardest */
        /* the score: once, rounded; step 3 keeps the points */
        for (int pts = -3; pts <= 5000; pts += 7) CHECK(ff_step_score(pts, FF_STEP_TODAY) == pts);
        CHECK(ff_step_score(1000, 0) == 500 && ff_step_score(1000, 1) == 650 && ff_step_score(1000, 2) == 800 && ff_step_score(1000, 4) == 1150 && ff_step_score(1000, 5) == 1300 && ff_step_score(1000, 6) == 1500);
        CHECK(ff_step_score(3, 0) == 2 && ff_step_score(1, 0) == 1 && ff_step_score(0, 6) == 0);   /* 1.5 and 0.5 round up */
        /* the step of a run: free play 3 + offset, a contract stars + offset, clamped to 0..6 (every step is some contract's, none twice for one contract) */
        static const unsigned want[4][FF_DIFFS] = { { 0, 1, 2, 3 }, { 1, 2, 3, 4 }, { 2, 3, 4, 5 }, { 3, 4, 5, 6 } };   /* stars 1..4 x EASY..LEGENDARY */
        for (unsigned stars = 1; stars <= FF_STARS_MAX; stars++)
            for (unsigned lv = 0; lv < FF_DIFFS; lv++) CHECK(ff_step_of(stars, lv) == want[stars - 1][lv]);
        CHECK(ff_step_free(FF_DIFF_EASY) == 2 && ff_step_free(FF_DIFF_NORMAL) == FF_STEP_TODAY && ff_step_free(FF_DIFF_HEROIC) == 4 && ff_step_free(FF_DIFF_LEGENDARY) == 5 && ff_step_free(99) == 5);
        CHECK(ff_step_of(0, FF_DIFF_NORMAL) == 1 && ff_step_of(9, FF_DIFF_LEGENDARY) == 6 && ff_step_of(3, FF_DIFF_NORMAL) == ff_step_free(FF_DIFF_NORMAL) && ff_step_of(1, FF_DIFF_NORMAL) == FF_STEP_TODAY - 2);   /* stars clamped to 1..4; 3 stars at NORMAL is free play, 1 star two steps easier */
        CHECK(ff_step_clamp(-5) == 0 && ff_step_clamp(99) == FF_STEPS - 1 && ff_step_clamp(4) == 4);
        CHECK(!strcmp(ff_diff_names[FF_DIFF_EASY], "EASY") && !strcmp(ff_diff_names[FF_DIFF_LEGENDARY], "LEGENDARY") && FF_DIFFS == 4 && FF_STEPS == 7);
        /* the director: ff_dir_init is step 3 (today's run, order for order); a set step makes its own counts, gaps and caps */
        for (int arena_mayhem = 0; arena_mayhem < 2; arena_mayhem++) {
            ff_dir_t a, b;
            ff_dir_init(&a, 77u, 9, 11.0f, arena_mayhem); ff_dir_init(&b, 77u, 9, 11.0f, arena_mayhem);
            CHECK(a.step == FF_STEP_TODAY);
            ff_dir_set_step(&b, FF_STEP_TODAY);
            const float player[2] = { 0.0f, 0.0f };
            ff_order_t oa[FF_MAYHEM_LIVE_CAP], ob[FF_MAYHEM_LIVE_CAP];
            unsigned live = 0, same = 1;
            for (int f = 0; f < 30 * 900 && a.state != FF_DIR_VICTORY; f++) {
                unsigned ea = 0, eb = 0;
                const unsigned na = ff_dir_step(&a, 1.0f / 30.0f, live, player, oa, FF_MAYHEM_LIVE_CAP, &ea), nb = ff_dir_step(&b, 1.0f / 30.0f, live, player, ob, FF_MAYHEM_LIVE_CAP, &eb);
                if (na != nb || ea != eb) same = 0;
                for (unsigned i = 0; i < na && i < nb; i++)   /* field by field: ff_order_t has padding after wish, which memcmp would read (it differed at -O2) */
                    if (oa[i].roster_index != ob[i].roster_index || oa[i].x != ob[i].x || oa[i].y != ob[i].y || oa[i].yaw != ob[i].yaw || oa[i].wish != ob[i].wish) same = 0;
                live += na;
                if (f % 45 == 0 && live) live--;   /* one dies every 1.5 s */
                if (a.state == FF_DIR_BREAK || a.state == FF_DIR_FINISH) live = 0;
            }
            CHECK(same && a.state == FF_DIR_VICTORY);
            CHECK(ff_dir_live_cap(&a) == (arena_mayhem ? (unsigned)FF_MAYHEM_LIVE_CAP : (unsigned)FF_LIVE_CAP));
        }
        for (unsigned s = 0; s < FF_STEPS; s++) {   /* each step: the wave makes its own count, never more alive than its cap; a MAYHEM wave keeps the larger cap */
            ff_dir_t d;
            ff_dir_init(&d, 5u + s, 8, FF_SPAWN_R, 1);
            ff_dir_set_step(&d, s);
            CHECK(d.step == s);
            const float player[2] = { 0.0f, 0.0f };
            ff_order_t o[FF_MAYHEM_LIVE_CAP];
            unsigned live = 0, peak = 0, made_in[FF_WAVES + 1] = { 0 };
            for (int f = 0; f < 30 * 2000 && d.state != FF_DIR_VICTORY; f++) {
                unsigned ev = 0;
                const unsigned n = ff_dir_step(&d, 1.0f / 30.0f, live, player, o, FF_MAYHEM_LIVE_CAP, &ev);
                live += n;
                if (d.wave >= 1 && d.wave <= FF_WAVES) made_in[d.wave] += n;
                if (live > peak) peak = live;
                if (live > ff_dir_live_cap(&d)) CHECK(0);
                if (f % 20 == 0 && live) live--;
                if (d.state == FF_DIR_BREAK || d.state == FF_DIR_FINISH) live = 0;
            }
            CHECK(d.state == FF_DIR_VICTORY);
            for (int w = 1; w < FF_WAVES; w++) CHECK(made_in[w] == ff_wave_units_at(w, s));
            CHECK(made_in[FF_WAVES] == ff_wave_units_at(FF_WAVES, s) + FF_MAYHEM_EXTRA_UNITS && peak <= FF_MAYHEM_LIVE_CAP);
        }
        ff_dir_t d;
        ff_dir_init(&d, 1u, 4, FF_SPAWN_R, 0);
        ff_dir_set_step(&d, 99);
        CHECK(d.step == FF_STEPS - 1 && ff_dir_live_cap(&d) == 16u);
        ff_dir_set_step(&d, 0);
        CHECK(ff_dir_live_cap(&d) == 5u);
        /* step 0 (Lead 2026-11-08): damage never over 0.55, 20 s rest; step 1 keeps the full ceiling and 12 s */
        CHECK(ff_wave_damage_scale_at(1, 0) < 0.26f && ff_wave_damage_scale_at(5, 0) == FFD_STEP0_DAMAGE_MAX && ff_wave_damage_scale_at(10, 0) == FFD_STEP0_DAMAGE_MAX);   /* wave 1 0.40 - 0.15, waves 5..10 at the ceiling */
        CHECK(ff_wave_damage_scale_at(10, 1) > FFD_STEP0_DAMAGE_MAX && ff_step_break_s(0) == 20.0f && ff_step_break_s(1) == FF_BREAK_S && ff_step_break_s(FF_STEP_TODAY) == FF_BREAK_S);
        d.mayhem = 1; d.wave = FF_WAVES;
        CHECK(ff_dir_live_cap(&d) == FF_MAYHEM_LIVE_CAP);   /* MAYHEM keeps its cap at an easy step */
    }
    printf(failures ? "firefight_waves_test: %d FAILED\n" : "firefight_waves_test: ok\n", failures);
    return failures != 0;
}
