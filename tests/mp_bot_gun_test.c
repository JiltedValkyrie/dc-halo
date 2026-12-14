/* Host test of src/mp_bot_gun.h (MULTIPLAYER bot trigger, B7; docs/archive/multiplayer/MP_PORT_PLAN.md). Run by tests/test_mp_engine.py. */
#include <stdio.h>
#include "mp_bot_gun.h"
#include "mp_bot_fill.h"

static int failures;
#define CHECK(c, msg) do { if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } } while (0)

static mp_bot_gun_t gun(float rate, int automatic, int mag, int reload, int cls) {
    mp_bot_gun_t g = { 0 };
    g.rate_of_fire = rate; g.automatic = (uint8_t)automatic; g.magazine = (int16_t)mag; g.rounds_per_shot = 1; g.reload_ticks = (int16_t)reload;
    g.cls = (uint8_t)cls;
    return g;
}

/* shots over n ticks with the trigger wanted every tick */
static int hold(mp_bot_trigger_t *t, const mp_bot_gun_t *g, int32_t from, int n) {
    int shots = 0;
    for (int32_t k = from; k < from + n; k++) shots += mp_bot_trigger(t, g, 1, k);
    return shots;
}

int main(void) {
    const mp_bot_gun_t rifle = gun(10.0f, 1, 60, 45, MP_GUN_RIFLE);    /* 10 a second: one every 3 ticks */
    const mp_bot_gun_t pistol = gun(5.0f, 0, 12, 36, MP_GUN_PISTOL);   /* semi, 5 a second: one every 6 ticks */
    mp_bot_trigger_t t;

    /* refusals: heat, charge, sniper, no magazine */
    mp_bot_gun_t g = rifle; g.heat_per_round = 0.05f;
    CHECK(mp_bot_gun_class(&g) == MP_GUN_REFUSED, "heat weapon refused (plasma rifle / pistol)");
    g = pistol; g.charging_ticks = 20;
    CHECK(mp_bot_gun_class(&g) == MP_GUN_REFUSED, "charge trigger refused");
    g = pistol; g.zoom_levels = 2;
    CHECK(mp_bot_gun_class(&g) == MP_GUN_REFUSED, "sniper (two zoom levels) refused");
    g = pistol; g.zoom_levels = 1;
    CHECK(mp_bot_gun_class(&g) == MP_GUN_PISTOL, "the pistol's one zoom level is kept");
    g = rifle; g.magazine = 0;
    CHECK(mp_bot_gun_class(&g) == MP_GUN_REFUSED, "no magazine refused");
    CHECK(mp_bot_gun_class(NULL) == MP_GUN_REFUSED, "no gun");
    CHECK(MP_GUN_RIFLE > MP_GUN_PISTOL && MP_GUN_PISTOL > MP_GUN_ROCKET && MP_GUN_ROCKET > MP_GUN_SHOTGUN && MP_GUN_SHOTGUN > MP_GUN_REFUSED,
          "pick order rifle, pistol, rocket, shotgun (Senior 2026-11-03)");
    g = rifle; g.heat_per_round = 1.0f;
    mp_bot_trigger_arm(&t, 60, 0);
    CHECK(hold(&t, &g, 0, 30) == 0 && t.rounds == 60, "a refused gun never fires");

    /* automatic: held trigger at the gun's rate */
    mp_bot_trigger_arm(&t, 60, 120);
    CHECK(hold(&t, &rifle, 0, 30) == 10 && t.rounds == 50, "rifle 10 a second: 10 shots in 30 ticks");
    {   /* 45 a second (above the tick rate): two shots some ticks, rate kept */
        mp_bot_gun_t fast = gun(45.0f, 1, 200, 30, MP_GUN_RIFLE);
        mp_bot_trigger_arm(&t, 200, 0);
        int two = 0, shots = 0;
        for (int32_t k = 0; k < 30; k++) { const int s = mp_bot_trigger(&t, &fast, 1, k); shots += s; two += s == 2; }
        CHECK(shots == 45 && two > 0, "45 a second: 45 shots in 30 ticks, some ticks two");
    }

    {   /* #97: a trigger armed (spawn, pickup) or swapped back in late owes no shots: the AR's 15 a second from the first tick, not 4 a tick */
        const mp_bot_gun_t ar = gun(15.0f, 1, 60, 45, MP_GUN_RIFLE);
        mp_bot_trigger_arm(&t, 60, 0);
        CHECK(mp_bot_trigger(&t, &ar, 1, 5000) == 1, "armed at tick 0, fired at 5000: one shot");
        CHECK(hold(&t, &ar, 5001, 29) == 14 && t.rounds == 45, "AR 15 a second: 15 shots in 30 ticks from a stale trigger");
        mp_bot_trigger_t other = t;   /* put away (a swap), back 300 ticks later still held */
        CHECK(hold(&other, &ar, 5330, 30) == 15, "swapped back in: 15 in 30 ticks, no catch-up");
    }

    /* reload: empty starts it, rounds come from the reserve, no shot while it runs */
    mp_bot_trigger_arm(&t, 2, 100);
    CHECK(hold(&t, &rifle, 0, 4) == 2 && t.rounds == 0, "two rounds: two shots (ticks 0, 3)");
    CHECK(mp_bot_trigger(&t, &rifle, 1, 4) == 0 && t.reload_left == 45, "empty: a 45 tick reload starts");
    CHECK(hold(&t, &rifle, 5, 44) == 0 && t.reload_left == 1, "no shot during the reload");
    CHECK(mp_bot_trigger(&t, &rifle, 1, 49) == 0 && t.reload_left == 0 && t.rounds == 60 && t.reserve == 40, "reload done after 45 ticks: 60 in, 40 left");
    CHECK(mp_bot_trigger(&t, &rifle, 1, 50) == 1, "fires the tick after");
    mp_bot_trigger_arm(&t, 0, 20);
    hold(&t, &rifle, 0, 46);
    CHECK(t.rounds == 20 && t.reserve == 0, "a short reserve: all of it");
    mp_bot_trigger_arm(&t, 0, 0);
    CHECK(hold(&t, &rifle, 0, 100) == 0 && t.reload_left == 0, "dry: nothing, no reload");
    mp_bot_trigger_arm(&t, 0, 60); mp_bot_trigger(&t, &rifle, 1, 0); mp_bot_trigger_arm(&t, 12, 24);
    CHECK(t.reload_left == 0 && mp_bot_trigger(&t, &pistol, 1, 1) == 1, "a swap during a reload drops it (Senior 2026-11-03)");
    {   /* the shotgun: one shell at a time, shells missing x per-shell ticks; the rocket: magazine 2, about 3 s */
        mp_bot_gun_t shotgun = gun(1.5f, 0, 12, 15, MP_GUN_SHOTGUN);
        shotgun.per_round = 1;
        mp_bot_trigger_arm(&t, 0, 60);
        mp_bot_trigger(&t, &shotgun, 1, 0);
        CHECK(t.reload_left == 12 * 15, "shotgun empty: 12 shells x 15 ticks");
        mp_bot_trigger_arm(&t, 0, 5);
        mp_bot_trigger(&t, &shotgun, 1, 0);
        CHECK(t.reload_left == 5 * 15, "shotgun, 5 left in reserve: 5 shells");
        const mp_bot_gun_t rocket = gun(1.0f, 0, 2, 90, MP_GUN_ROCKET);
        mp_bot_trigger_arm(&t, 2, 6);
        CHECK(hold(&t, &rocket, 0, 32) == 2 && t.reload_left == 90, "rocket: two (ticks 0, 30), then a 90 tick reload");
    }

    /* semi: a press a shot, let go between, never above the gun's rate */
    mp_bot_trigger_arm(&t, 12, 0);
    CHECK(hold(&t, &pistol, 0, 30) == 5, "pistol 5 a second: 5 shots in 30 ticks");
    {
        mp_bot_gun_t quick = gun(30.0f, 0, 50, 30, MP_GUN_PISTOL);   /* a semi gun as fast as the ticks: the release halves it */
        mp_bot_trigger_arm(&t, 50, 0);
        CHECK(hold(&t, &quick, 0, 30) == 15, "semi at 30 a second: 15 (press, let go)");
    }
    mp_bot_trigger_arm(&t, 12, 0);
    int idle = 0;
    for (int32_t k = 0; k < 60; k++) idle += mp_bot_trigger(&t, &pistol, 0, k);
    CHECK(idle == 0 && t.rounds == 12, "no want: no shot");
    CHECK(mp_bot_trigger(&t, &pistol, 1, 60) == 1, "a press after waiting fires at once");

    {   /* the fill from weapons.bin records (mp_bot_fill.h): sustained rate, latched = semi, the reload animation, the shotgun's shells */
        wpn_def_t d; wpn_trigger_def_t tr; mp_bot_gun_t f;
        memset(&d, 0, sizeof(d)); memset(&tr, 0, sizeof(tr));
        d.rounds_loaded_maximum = 60; d.fp_ticks[WFP_RELOAD_EMPTY] = 58; tr.rof_initial = 9.0f; tr.rof_final = 15.0f; tr.rounds_per_shot = 1;
        CHECK(mp_bot_gun_fill(&f, WPN_RIFLE, &d, &tr) == 0 && f.rate_of_fire == 15.0f && f.automatic && f.magazine == 60 && f.reload_ticks == 57 &&
              !f.per_round && mp_bot_gun_class(&f) == MP_GUN_RIFLE, "AR: the ramp's end, automatic, 57 tick reload");
        tr.flags = WPN_TRIGGER_LATCHED; tr.rof_final = 0.0f; tr.rof_initial = 3.0f; d.fp_ticks[WFP_RELOAD_EMPTY] = 0; d.rounds_loaded_maximum = 12;
        CHECK(mp_bot_gun_fill(&f, WPN_PISTOL, &d, &tr) == 0 && !f.automatic && f.rate_of_fire == 3.0f && f.reload_ticks == 66 && mp_bot_gun_class(&f) == MP_GUN_PISTOL,
              "pistol: latched = semi, rof_initial when no final, no animation = 66");
        d.type = MP_BOT_FILL_SHOTGUN_TYPE; tr.projectiles_per_shot = 15; d.fp_ticks[WFP_RELOAD_EMPTY] = 16;
        CHECK(mp_bot_gun_fill(&f, WPN_SHOTGUN, &d, &tr) == 0 && f.per_round && f.rounds_per_shot == 1 && f.reload_ticks == 15 && mp_bot_gun_class(&f) == MP_GUN_SHOTGUN,
              "shotgun: one shell a cycle, one round a shot (15 pellets are fire_as_actor's)");
        tr.heat_per_round = 0.04f;
        CHECK(mp_bot_gun_fill(&f, WPN_PLASMA_RIFLE, &d, &tr) == 0 && mp_bot_gun_class(&f) == MP_GUN_PLASMA && f.heat_m == 40, "#230: the plasma rifle, a heat gun bots fire");
        CHECK(mp_bot_gun_fill(&f, WPN_NEEDLER, &d, &tr) == 0 && mp_bot_gun_class(&f) == MP_GUN_REFUSED, "another heat gun: still refused");
        d.rounds_loaded_maximum = 0; d.rounds_total_maximum = 0; d.heat_overheated = 1.0f; d.heat_recovery = 0.5f; d.heat_loss_per_second = 0.6f; tr.age_per_round = 0.0045f; tr.charging_ticks = 30;
        CHECK(mp_bot_gun_fill(&f, WPN_PLASMA_PISTOL, &d, &tr) == 0 && mp_bot_gun_class(&f) == MP_GUN_PLASMA && f.battery && f.magazine == MP_BOT_BATTERY && f.rounds_per_shot == 5 &&
              f.over_m == 1000 && f.recover_m == 500 && f.cool_m == 20, "#230: the plasma pistol: a battery (age a shot in thousandths), its charge trigger tapped");
        {   /* the heat: 0.04 a shot to 1.0 overheats; no shot until under the recovery (0.02 a tick falls) */
            mp_bot_trigger_t h; mp_bot_trigger_arm(&h, MP_BOT_BATTERY, 0);
            f.heat_m = 40; f.rounds_per_shot = 1; f.automatic = 1; f.rate_of_fire = 30.0f;
            int shots = 0, hot_at = -1;
            for (int32_t k = 0; k < 200; k++) { shots += mp_bot_trigger(&h, &f, 1, k); if (h.hot && hot_at < 0) hot_at = k; }
            CHECK(hot_at > 20 && hot_at < 60 && shots > hot_at, "held, it overheats");
            mp_bot_trigger_arm(&h, MP_BOT_BATTERY, 0); h.heat = 1000; h.hot = 1;
            int first = -1;
            for (int32_t k = 0; k < 100 && first < 0; k++) if (mp_bot_trigger(&h, &f, 1, k)) first = k;
            CHECK(first >= 24 && first <= 26, "overheated: the first shot once the heat fell under 0.5 (25 ticks at 0.02)");
            mp_bot_trigger_arm(&h, 2, 0);
            CHECK(mp_bot_trigger(&h, &f, 1, 0) == 1 && mp_bot_trigger(&h, &f, 1, 1) == 1 && mp_bot_trigger(&h, &f, 1, 2) == 0 && !h.reload_left, "an empty battery: no shot, no reload");
        }
        tr.age_per_round = 0.0f; tr.charging_ticks = 0; d.rounds_loaded_maximum = 12;
        tr.heat_per_round = 0.0f; d.zoom_levels = 2;
        CHECK(mp_bot_gun_fill(&f, WPN_SNIPER, &d, &tr) == 0 && mp_bot_gun_class(&f) == MP_GUN_SNIPER, "#169 S4: the sniper (two zoom levels) is its own class, a far gun");
        CHECK(mp_bot_gun_fill(&f, WPN_RIFLE, &d, &tr) == 0 && mp_bot_gun_class(&f) == MP_GUN_REFUSED, "another gun with two zoom levels: still refused");
        CHECK(mp_bot_gun_rank(MP_GUN_SNIPER) < mp_bot_gun_rank(MP_GUN_SHOTGUN) && mp_bot_gun_rank(MP_GUN_RIFLE) == MP_GUN_RIFLE, "#169 S4: the sniper ranks last when idle");
        {   /* the sword: a swing a press, the next once the swing has run, never dry */
            CHECK(mp_bot_gun_fill(&f, WPN_H2_ENERGY_SWORD, &d, NULL) == 0,
                  "sword: no trigger needed");
            CHECK(mp_bot_gun_class(&f) == MP_GUN_REFUSED, "sword: no swing length yet");
            mp_bot_gun_swing(&f, 32);
            CHECK(mp_bot_gun_class(&f) == MP_GUN_MELEE && f.reload_ticks == 24,
                  "sword: 32 tick clip, 24 tick swing");
            mp_bot_trigger_t sw;
            mp_bot_trigger_arm(&sw, MP_BOT_BATTERY, 0);
            CHECK(hold(&sw, &f, 0, 240) == 10, "sword: 10 swings in 240 ticks");
            CHECK(sw.rounds == MP_BOT_BATTERY, "sword: the battery stays full");
        }
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        CHECK(mp_bot_kind_class(WPN_H2_BATTLE_RIFLE) == MP_GUN_RIFLE
              && mp_bot_kind_class(WPN_H2_MAGNUM) == MP_GUN_PISTOL
              && mp_bot_kind_class(WPN_H2_BEAM_RIFLE) == MP_GUN_SNIPER
              && mp_bot_kind_class(WPN_H2_ROCKET_LAUNCHER) == MP_GUN_ROCKET
              && mp_bot_kind_class(WPN_H2_PLASMA_PISTOL) == MP_GUN_REFUSED,
              "Halo 2 guns: the class of the gun each plays like, the plasma pistol refused");
#endif
#if WPN_H2_KINDS
        {   /* a Halo 2 gun's rate from its Halo 2 row */
            const wpn_h2_t burst = { WPN_H2_BURST, 3, 8, 0, 0, 0 };
            const wpn_h2_t semi = { WPN_H2_SEMI, 1, 3, 0, 0, 0 };
            mp_bot_gun_t h;
            dce_memset(&h, 0, sizeof h);
            h.rate_of_fire = 15.0f;
            mp_bot_gun_h2(&h, &burst);
            CHECK(h.rate_of_fire > 6.4f && h.rate_of_fire < 6.5f,
                  "burst: 3 rounds over their 0.2 s and the 8 tick recovery");
            h.rate_of_fire = 0.0f;
            mp_bot_gun_h2(&h, &semi);
            CHECK(h.rate_of_fire > 9.99f && h.rate_of_fire < 10.01f,
                  "no trigger rate: one round each 3 tick recovery");
        }
#endif
        CHECK(mp_bot_gun_fill(&f, WPN_RIFLE, NULL, &tr) == -1 && mp_bot_gun_class(&f) == MP_GUN_REFUSED, "no record: refused");
    }

    printf("mp_bot_gun: %d failures (mp_bot_trigger_t %u B, mp_bot_gun_t %u B)\n", failures, (unsigned)sizeof(mp_bot_trigger_t), (unsigned)sizeof(mp_bot_gun_t));
    return failures != 0;
}
