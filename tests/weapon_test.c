/* Host test for src/weapon.c:  gcc -Dmemalign\(a,n\)=malloc\(n\) -Isrc tests/weapon_test.c src/weapon.c src/collision.c -lm
 * ./weapon_test [assets_build/a10/bsp/a10a.dcc] */
#include <stdio.h>
#include "collision.h"
#include "weapon.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

int main(int argc, char **argv) {
    CHECK(coll_load(argc > 1 ? argv[1] : "assets_build/a10/bsp/a10a.dcc") == 0, "load collision");
    weapon_t w;
    weapon_init(&w);
    float eye[3] = { -55.4303f, 0.79953f, 0.60100f }, dir[3] = { -1, 0, 0 };   /* ray 0 of collision_test: wall about 3.6 wu away */
    int ev = weapon_update(&w, 0.016f, 1, 0, eye, dir);
    CHECK((ev & WPN_EV_FIRE) && (ev & WPN_EV_HIT), "first shot should fire and hit (ev=%d)", ev);
    CHECK(w.mag == WPN_MAG - 1, "mag %d", w.mag);
    float dx = w.impacts[0].pos[0] - eye[0];
    printf("impact %.2f wu away, normal %.2f %.2f %.2f\n", -dx, w.impacts[0].normal[0], w.impacts[0].normal[1], w.impacts[0].normal[2]);
    CHECK(dx < -1.0f && dx > -20.0f, "impact distance");
    CHECK(!(weapon_update(&w, 0.016f, 1, 0, eye, dir) & WPN_EV_FIRE), "fired inside the fire interval");
    weapon_init(&w);
    CHECK(weapon_update(&w, 1.0f / 30.0f, 1, 0, eye, dir) & WPN_EV_FIRE,
          "pistol should fire on first source tick");
    for (int tick = 1; tick < 9; tick++)
        CHECK(!(weapon_update(&w, 1.0f / 30.0f, 1, 0, eye, dir) & WPN_EV_FIRE),
              "pistol fired before source 9-tick gate at tick %d", tick);
    CHECK(weapon_update(&w, 1.0f / 30.0f, 1, 0, eye, dir) & WPN_EV_FIRE,
          "pistol should fire again on source tick 9");
    int shots = 2;
    for (int i = 0; i < 1200; i++)
        shots += (weapon_update(&w, 0.05f, 1, 0, eye, dir) & WPN_EV_FIRE) != 0;
    printf("shots fired in 60 s holding fire: %d (mag %d reserve %d)\n", shots, w.mag, w.reserve);
    CHECK(shots == WPN_MAG + WPN_RESERVE, "expected %d shots, got %d", WPN_MAG + WPN_RESERVE, shots);
    CHECK(weapon_update(&w, 0.5f, 1, 0, eye, dir) & WPN_EV_DRY, "dry fire when empty");
    weapon_init(&w);
    CHECK(!weapon_switch(&w), "cannot switch to unowned weapon");
    CHECK(weapon_ammo_room(&w, WPN_RIFLE) == 0 && weapon_pickup_room(&w, WPN_RIFLE) == 660,
          "unowned weapon accepts weapon pickup, rejects loose ammo");
    weapon_t rifle_rate;
    weapon_init(&rifle_rate);
    weapon_give(&rifle_rate, WPN_RIFLE, 120);
    weapon_select(&rifle_rate, WPN_RIFLE);
    rifle_rate.cooldown = 0; /* Isolate trigger cadence from switch animation. */
    CHECK(weapon_update(&rifle_rate, 1.0f / 30.0f, 1, 0, eye, dir) & WPN_EV_FIRE,
          "rifle should fire on first source tick");
    CHECK(!(weapon_update(&rifle_rate, 1.0f / 30.0f, 1, 0, eye, dir) & WPN_EV_FIRE),
          "rifle fired before source 2-tick gate");
    CHECK(weapon_update(&rifle_rate, 1.0f / 30.0f, 1, 0, eye, dir) & WPN_EV_FIRE,
          "rifle should fire again on source tick 2");
    CHECK(weapon_give(&w, WPN_RIFLE, 120) == 120, "rifle pickup grants rounds");
    CHECK(weapon_switch(&w) && w.kind == WPN_RIFLE && w.mag == 60 && w.reserve == 60, "switch restores rifle inventory");
    CHECK(weapon_mag_capacity(&w) == 60 && weapon_damage(&w) == 10.0f, "rifle characteristics");
    CHECK(weapon_update(&w, .3f, 1, 0, eye, dir) & WPN_EV_FIRE, "rifle fires");
    CHECK(w.mag == 59, "rifle round consumed");
    CHECK(weapon_update(&w, .1f, 0, 1, eye, dir) & WPN_EV_RELOAD, "rifle reload starts");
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
    printf(failures ? "FAILED\n" : "ok\n");
    return failures != 0;
}
