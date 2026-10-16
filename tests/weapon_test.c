/* Host test for src/weapon.c:  gcc -Dmemalign\(a,n\)=malloc\(n\) -Isrc tests/weapon_test.c src/weapon.c src/collision.c -lm
 * ./weapon_test [assets_build/a10/bsp/a10a.dcc [assets_build/a10/weapons.bin]]
 * Without weapons.bin the built-in a10 pistol and rifle are tested; with it, the file must match them and the plasma weapons
 * follow OpenCE items/weapons.c (heat, battery, charging). */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "collision.h"
#include "weapon.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)
#define TICK (1.0f / 30.0f)

static float eye[3] = { -55.4303f, 0.79953f, 0.60100f }, dir[3] = { -1, 0, 0 };   /* ray 0 of collision_test: wall about 3.6 wu away */

static int step(weapon_t *w, int held) { return weapon_update(w, TICK, held, 0, eye, dir); }

static void magazine_weapons(void) {
    weapon_t w;
    weapon_init(&w);
    int ev = weapon_update(&w, 0.016f, 1, 0, eye, dir);
    CHECK((ev & WPN_EV_FIRE) && (ev & WPN_EV_HIT), "first shot should fire and hit (ev=%d)", ev);
    CHECK(w.mag == WPN_MAG - 1, "mag %d", w.mag);
    float dx = w.impacts[0].pos[0] - eye[0];
    printf("impact %.2f wu away, normal %.2f %.2f %.2f\n", -dx, w.impacts[0].normal[0], w.impacts[0].normal[1], w.impacts[0].normal[2]);
    CHECK(dx < -1.0f && dx > -20.0f, "impact distance");
    CHECK(!(weapon_update(&w, 0.016f, 1, 0, eye, dir) & WPN_EV_FIRE), "fired inside the fire interval");
    weapon_init(&w);
    CHECK(step(&w, 1) & WPN_EV_FIRE, "pistol should fire on first source tick");
    for (int tick = 1; tick < 9; tick++)
        CHECK(!(step(&w, 1) & WPN_EV_FIRE), "pistol fired before source 9-tick gate at tick %d", tick);
    CHECK(step(&w, 1) & WPN_EV_FIRE, "pistol should fire again on source tick 9");
    int shots = 2;
    for (int i = 0; i < 1200; i++)
        shots += (weapon_update(&w, 0.05f, 1, 0, eye, dir) & WPN_EV_FIRE) != 0;
    printf("shots fired in 60 s holding fire: %d (mag %d reserve %d)\n", shots, w.mag, w.reserve);
    CHECK(shots == WPN_MAG + WPN_RESERVE, "expected %d shots, got %d", WPN_MAG + WPN_RESERVE, shots);
    CHECK(!(weapon_update(&w, 0.5f, 1, 0, eye, dir) & WPN_EV_DRY), "one dry fire per trigger pull (:2843 locked)");
    weapon_update(&w, TICK, 0, 0, eye, dir);
    CHECK(weapon_update(&w, TICK, 1, 0, eye, dir) & WPN_EV_DRY, "dry fire when empty after a new pull");
    CHECK(weapon_empty_sound(&w) == 2199, "pistol empty sound");

    /* weapons.c:1713/1524: the reload lasts the empty-reload animation's frames minus one (pistol 67 -> 66 ticks) */
    weapon_init(&w);
    w.mag = 0;
    weapon_update(&w, TICK, 0, 0, eye, dir);
    int ticks = 0;
    while (w.mag == 0 && ticks < 200) { weapon_update(&w, TICK, 0, 0, eye, dir); ticks++; }
    CHECK(ticks == 66 && w.mag == 12 && w.reserve == 36, "pistol reload took %d ticks (mag %d)", ticks, w.mag);
    /* :3277 auto reload once the 5-tick recoil is over, no trigger press */
    weapon_init(&w);
    w.mag = 1;
    step(&w, 1);
    int waited = 0;
    while (w.reload_t <= 0 && waited < 20) { step(&w, 0); waited++; }
    CHECK(waited == 5, "auto reload after the recoil (%d ticks)", waited);

    weapon_init(&w);
    CHECK(!weapon_switch(&w), "cannot switch to unowned weapon");
    CHECK(weapon_ammo_room(&w, WPN_RIFLE) == 0 && weapon_pickup_room(&w, WPN_RIFLE) == 660,
          "unowned weapon accepts weapon pickup, rejects loose ammo");
    weapon_t rifle_rate;
    weapon_init(&rifle_rate);
    weapon_give(&rifle_rate, WPN_RIFLE, 120);
    weapon_select(&rifle_rate, WPN_RIFLE);
    rifle_rate.cooldown = 0; /* Isolate trigger cadence from switch animation. */
    CHECK(step(&rifle_rate, 1) & WPN_EV_FIRE, "rifle should fire on first source tick");
    CHECK(!(step(&rifle_rate, 1) & WPN_EV_FIRE), "rifle fired before source 2-tick gate");
    CHECK(step(&rifle_rate, 1) & WPN_EV_FIRE, "rifle should fire again on source tick 2");
    CHECK(weapon_fire_sound(&rifle_rate) == 1366 && weapon_empty_sound(&rifle_rate) == 1382, "rifle sounds from its tag");
    CHECK(weapon_range(&rifle_rate) == 40.0f && weapon_hitscan(&rifle_rate), "rifle projectile: range 40, hitscan");
    CHECK(weapon_give(&w, WPN_RIFLE, 120) == 120, "rifle pickup grants rounds");
    CHECK(weapon_switch(&w) && w.kind == WPN_RIFLE && w.mag == 60 && w.reserve == 60, "switch restores rifle inventory");
    CHECK(weapon_mag_capacity(&w) == 60 && weapon_damage(&w) == 10.0f, "rifle characteristics");
    CHECK(weapon_update(&w, .3f, 1, 0, eye, dir) & WPN_EV_FIRE, "rifle fires");
    CHECK(w.mag == 59, "rifle round consumed");
    CHECK(weapon_update(&w, .1f, 0, 1, eye, dir) & WPN_EV_RELOAD, "rifle reload starts");
    CHECK(weapon_reload_sound(&w) == 1209, "rifle reload sound");
    CHECK(weapon_switch(&w) && w.kind == WPN_PISTOL && w.mag == 12 && w.reserve == 48, "switch cancels reload, preserves pistol");
    CHECK(weapon_select(&w, WPN_RIFLE) && w.mag == 59 && w.reserve == 60 && w.reload_t == 0, "cancelled reload duplicates no ammo");
    CHECK(weapon_add_ammo(&w, WPN_RIFLE, 1000) == 540 && w.reserve == 600, "reserve capacity enforced");
    CHECK(weapon_ammo_room(&w, WPN_RIFLE) == 0, "full reserve rejects pickup");
    weapon_update(&w, .3f, 0, 1, eye, dir);
    weapon_t checkpoint = w;
    weapon_update(&w, 3.0f, 0, 0, eye, dir);
    CHECK(w.mag == 60 && w.reserve == 599, "reload transfers only missing round");
    w = checkpoint;
    weapon_update(&w, 3.0f, 0, 0, eye, dir);
    CHECK(w.mag == 60 && w.reserve == 599, "checkpoint restores pending reload");
    CHECK(!weapon_select(&w, 99) && !weapon_give(&w, 99, 10), "invalid weapon rejected");
}

/* The file's pistol and rifle are the built-in ones (the built-in table is what the port ran with before weapons.bin). */
static void file_matches_builtin(const char *path) {
    wpn_def_t builtin[2]; wpn_trigger_def_t builtin_t[2];
    for (int k = 0; k < 2; k++) { builtin[k] = *weapon_def((unsigned)k); builtin_t[k] = *weapon_trigger((unsigned)k, 0); }
    CHECK(weapon_variant(2406) == NULL && weapon_item(29) == NULL, "nothing but the built-in weapons before loading");
    CHECK(weapon_defs_load_file(path) == 0 && weapon_defs_loaded(), "load %s", path);
    for (int k = 0; k < 2; k++) {
        const wpn_def_t *d = weapon_def((unsigned)k);
        const wpn_trigger_def_t *t = weapon_trigger((unsigned)k, 0);
        CHECK(d->tag == builtin[k].tag && d->model_tag == builtin[k].model_tag && d->fp_model == builtin[k].fp_model &&
              d->hud_interface == builtin[k].hud_interface && d->rounds_loaded_maximum == builtin[k].rounds_loaded_maximum &&
              d->rounds_total_maximum == builtin[k].rounds_total_maximum && d->recoil_ticks == builtin[k].recoil_ticks &&
              d->fp_ticks[WFP_RELOAD_EMPTY] == builtin[k].fp_ticks[WFP_RELOAD_EMPTY] &&
              d->fp_sound[WFP_RELOAD_EMPTY] == builtin[k].fp_sound[WFP_RELOAD_EMPTY] &&
              d->ammo_equipment == builtin[k].ammo_equipment && d->ammo_rounds == builtin[k].ammo_rounds, "weapon %d record", k);
        CHECK(t->rof_initial == builtin_t[k].rof_initial && t->hitscan && t->maximum_range == builtin_t[k].maximum_range &&
              t->damage_lo == builtin_t[k].damage_lo && t->effects[0].fire_sound == builtin_t[k].effects[0].fire_sound &&
              t->effects[0].empty_sound == builtin_t[k].effects[0].empty_sound &&
              fabsf(t->rof_accel - builtin_t[k].rof_accel) < 1e-5f && fabsf(t->error_hi - builtin_t[k].error_hi) < 1e-5f, "weapon %d trigger", k);
    }
    CHECK(weapon_def(WPN_PLASMA_PISTOL)->tag == 2747 && weapon_def(WPN_PLASMA_RIFLE)->tag == 2512, "plasma weapons in record order");
    CHECK(weapon_kind_for_tag(2747) == WPN_PLASMA_PISTOL && weapon_kind_for_tag(1485) < 0, "kind by tag; vehicle weapons absent");
    const wpn_variant_t *v = weapon_variant(2406);
    CHECK(v && v->weapon_tag == 2136 && !strcmp(v->hand_marker, "right hand") && v->drop_ammo_lo == 90, "crewman security pistol");
    v = weapon_variant(2412);
    CHECK(v && v->weapon_tag == 2512 && !strcmp(v->hand_marker, "right hand elite") && v->grenade_type == 1, "elite minor");
    CHECK(weapon_variant(2404) && weapon_variant(2404)->weapon_tag == WPN_NONE, "crewman tech unarmed");
    const wpn_item_t *it = weapon_item(2128);
    CHECK(it && it->kind == WPN_ITEM_AMMO && it->weapon_kind == WPN_PISTOL && it->amount == 120, "pistol ammo box: 120 rounds");
    it = weapon_item(2113);
    CHECK(it && it->kind == WPN_ITEM_GRENADE && it->grenade_type == 0 && it->amount == 1, "frag grenade pickup");
    it = weapon_item(2103);
    CHECK(it && it->kind == WPN_ITEM_SHIELD, "over shield");
    const wpn_grenade_def_t *g = weapon_grenade(0);
    CHECK(g && g->projectile == 3023 && g->arming_time == 1.5f && g->radius_hi == 2.5f && g->explosion_sound == 1617, "frag grenade");
    g = weapon_grenade(1);
    CHECK(g && g->projectile == 3053 && g->timer_lo == 2.0f && g->attached_damage == 3061, "plasma grenade");
    static unsigned char junk[64];
    CHECK(weapon_defs_load(junk, sizeof(junk)) < 0 && weapon_defs_loaded() && weapon_def(WPN_PLASMA_RIFLE)->tag == 2512,
          "a bad blob is refused and the table kept");
}

static int fires(int ev) { return ev & (WPN_EV_FIRE | WPN_EV_FIRE2); }

static void plasma(void) {
    weapon_t w;
    /* plasma pistol: a tap fires one bolt on release (weapons.c:3325: charging, let go early) */
    weapon_init(&w);
    CHECK(weapon_give(&w, WPN_PLASMA_PISTOL, 0) == 1 && weapon_select(&w, WPN_PLASMA_PISTOL), "plasma pistol in hand");
    CHECK(weapon_mag_capacity(&w) == 0 && weapon_ammo_room(&w, WPN_PLASMA_PISTOL) == 0, "a battery weapon takes no ammo");
    w.cooldown = 0;
    CHECK(!fires(step(&w, 1)), "pressing starts a charge, no shot");
    int ev = step(&w, 0);
    CHECK((ev & WPN_EV_FIRE) && !weapon_hitscan(&w), "release fires a bolt, a projectile not hitscan");
    CHECK(fabsf(w.heat - 0.16f) < 0.01f && fabsf(w.age - 0.002f) < 1e-5f, "heat .16 / battery .002 per shot (%f %f)", w.heat, w.age);
    CHECK(weapon_fire_sound(&w) == 2596, "plasma fire sound");
    /* heat .16 per shot, overheated at 1.0, and it cools .65/s every tick (weapons.c:3085): a tap every 2 ticks nets .117, so
     * the 9th tap overheats; then nothing fires until it cools below .25 */
    weapon_init(&w); weapon_give(&w, WPN_PLASMA_PISTOL, 0); weapon_select(&w, WPN_PLASMA_PISTOL); w.cooldown = 0;
    int shots = 0, overheat_at = 0;
    for (int tap = 0; tap < 10; tap++) {
        step(&w, 1);
        ev = step(&w, 0);
        shots += fires(ev) != 0;
        if ((ev & WPN_EV_OVERHEAT) && !overheat_at) overheat_at = tap + 1;
    }
    CHECK(overheat_at == 9 && shots == 9 && w.overheated, "overheat on tap %d, %d shots", overheat_at, shots);
    int cool = 0;
    while (w.overheated && cool < 300) { step(&w, 0); cool++; }
    printf("plasma pistol cooled in %d ticks\n", cool);
    CHECK(cool > 15 && cool < 60, "recovers in about (heat - .25) / .65 s (%d ticks)", cool);
    step(&w, 1);
    CHECK(fires(step(&w, 0)), "fires again once recovered");
    /* held 18 ticks: charged; release fires trigger 2, which overheats it at once */
    weapon_init(&w); weapon_give(&w, WPN_PLASMA_PISTOL, 0); weapon_select(&w, WPN_PLASMA_PISTOL); w.cooldown = 0;
    int charged = 0;
    for (int t = 0; t < 30; t++) charged |= step(&w, 1) & WPN_EV_CHARGED;
    CHECK(charged && w.trigger_state == WPN_TRIGGER_CHARGED, "18-tick charge");
    ev = step(&w, 0);
    CHECK((ev & WPN_EV_FIRE2) && (ev & WPN_EV_OVERHEAT) && w.overheated, "overcharged bolt from trigger 2 overheats (ev %d)", ev);
    /* a flat battery cannot fire (weapon flag 11) */
    weapon_init(&w); weapon_give(&w, WPN_PLASMA_PISTOL, 0); weapon_select(&w, WPN_PLASMA_PISTOL); w.cooldown = 0;
    w.age = 1.0f;
    step(&w, 1);
    CHECK(!fires(step(&w, 0)) && weapon_battery(&w) == 0.0f, "no shots on an empty battery");

    /* plasma rifle: 7 -> 10 shots/s as the rate of fire ramps (5 ticks, then 3), stretched by the battery (age .005 per shot,
     * rate of fire penalty .2: 3 ticks become 3.03, and weapon_trigger_can_fire_again's idle_ticks + 1 >= required makes that 4);
     * heat .08 per shot against .3/s cooling: overheated on the 25th shot */
    weapon_init(&w); weapon_give(&w, WPN_PLASMA_RIFLE, 0); weapon_select(&w, WPN_PLASMA_RIFLE); w.cooldown = 0;
    int last = -1, first_gap = 0, late_gap = 0, n = 0, overheated = 0;
    for (int t = 0; t < 200 && !overheated; t++) {
        ev = step(&w, 1);
        if (fires(ev)) {
            if (last >= 0) { if (!first_gap) first_gap = t - last; late_gap = t - last; }
            last = t; n++;
        }
        overheated = (ev & WPN_EV_OVERHEAT) != 0;
    }
    printf("plasma rifle: first gap %d ticks, late gap %d, %d shots to overheat\n", first_gap, late_gap, n);
    CHECK(first_gap == 5 && late_gap == 4 && n == 25, "plasma rifle cadence %d/%d, %d shots", first_gap, late_gap, n);
    CHECK(weapon_fire_sound(&w) == 2596, "plasma rifle fire sound");
}

int main(int argc, char **argv) {
    CHECK(coll_load(argc > 1 ? argv[1] : "assets_build/a10/bsp/a10a.dcc") == 0, "load collision");
    magazine_weapons();
    if (argc > 2) {
        file_matches_builtin(argv[2]);
        magazine_weapons();   /* the file's pistol and rifle behave as the built-in ones */
        plasma();
    } else printf("SKIP weapons.bin tests: no file given\n");
    printf(failures ? "FAILED\n" : "ok\n");
    return failures != 0;
}
