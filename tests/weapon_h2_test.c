/* Host test for the Halo 2 weapon kind (#530): the multiplayer weapons.bin that tools/assets/mp_h2_weapons.py writes, read by src/weapon.c with the kinds on.
 * cc -DDCE_MULTIPLAYER=1 -DWPN_H2_ON=1 -Dmemalign\(a,n\)=malloc\(n\) -Isrc tests/weapon_h2_test.c src/weapon.c src/collision.c -lm
 * ./weapon_h2_test <weapons.bin with a Halo 2 gun> <weapons.bin of a map without one> <armor multiplier of the shield> <armor multiplier of the body> */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "weapon.h"

static int failures, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)
#define TICK (1.0f / 30.0f)

static const float eye[3] = { 0.0f, 0.0f, 1.0f }, dir[3] = { 1.0f, 0.0f, 0.0f };

/* holds fire for `ticks` ticks, returns the number of rounds fired and the tick of each */
static int hold(weapon_t *w, int ticks, int held, int *fired_at, int cap, int *clock) {
    int n = 0;
    for (int i = 0; i < ticks; i++, (*clock)++)
        if (weapon_update(w, TICK, held, 0, eye, dir) & WPN_EV_FIRE) { if (n < cap) fired_at[n] = *clock; n++; }
    return n;
}

int main(int argc, char **argv) {
    if (argc < 5) { printf("usage: weapon_h2_test h2.bin plain.bin shield_mult body_mult\n"); return 2; }
    const float shield_mult = (float)atof(argv[3]), body_mult = (float)atof(argv[4]);
    CHECK((int)WPN_TYPES == (int)WPN_CE_TYPES + (int)WPN_H2_KINDS && (int)WPN_H2_BATTLE_RIFLE == (int)WPN_CE_TYPES && (int)WPN_H2_MAGNUM == (int)WPN_CE_TYPES + 1 && (int)WPN_H2_SMG == (int)WPN_CE_TYPES + 2, "the kind range");
    CHECK(weapon_defs_load_file(argv[1]) == 0, "the Halo 2 file loads");
    const wpn_def_t *d = weapon_def(WPN_H2_BATTLE_RIFLE);
    CHECK(d->tag != WPN_NONE && d->trigger_count == 1 && d->rounds_loaded_maximum == 36 && d->rounds_total_maximum == 108, "record 8 is the gun (tag %u, mag %d)", d->tag, d->rounds_loaded_maximum);
    CHECK(weapon_h2(WPN_PISTOL) == NULL && weapon_h2(WPN_H2_BATTLE_RIFLE) && weapon_h2(WPN_H2_BATTLE_RIFLE)->fire_mode == WPN_H2_BURST &&
          weapon_h2(WPN_H2_BATTLE_RIFLE)->burst_shots == 3 && weapon_h2(WPN_H2_BATTLE_RIFLE)->recovery_ticks == 8, "the Halo 2 row");
    CHECK(weapon_h2(WPN_H2_BATTLE_RIFLE)->drop_sound == 7 && weapon_h2(WPN_H2_BATTLE_RIFLE)->drop_soft_sound == 8, "the drop sounds");
    CHECK(d->pickup_sound == 10 && weapon_trigger(WPN_H2_BATTLE_RIFLE, 0)->effects[0].empty_sound == 9, "the pickup and the empty-trigger sounds");
    CHECK(weapon_melee(WPN_H2_BATTLE_RIFLE)->anim_sound == 11 && weapon_melee(WPN_H2_BATTLE_RIFLE)->fp_ticks == 30 && weapon_melee(WPN_H2_BATTLE_RIFLE)->key_frame == 5 &&
          weapon_melee(WPN_H2_BATTLE_RIFLE)->sound_frame == 1, "the melee swing");
    const wpn_trigger_def_t *t = weapon_trigger(WPN_H2_BATTLE_RIFLE, 0);
    CHECK(t && (t->flags & WPN_TRIGGER_LATCHED) && fabsf(t->rof_initial - 15.0f) < 1e-3f && t->hitscan && t->projectile_def != WPN_NO_PROJECTILE, "the trigger: one press, 15 rounds a second, hitscan");
    const wpn_projectile_def_t *p = weapon_projectile(t->projectile_def);
    const wpn_damage_def_t *dm = p ? wpn_projectile_damage(p, WPN_DAMAGE_IMPACT) : NULL;
    CHECK(p && fabsf(p->impact_lo - 6.0f) < 1e-3f && dm, "the bullet does 6.0");
    if (dm) {   /* the armor table is resolved at bake time: the shield and the body of the Spartan, 1.0 for every other material */
        CHECK(dm->flags & WPN_DAMAGE_CAN_CAUSE_HEADSHOTS, "a head hit can kill");
        CHECK(fabsf(dm->material_modifier[WPN_MAT_CYBORG_ENERGY_SHIELD] - shield_mult) < 1e-4f, "shield multiplier %f, wanted %f", dm->material_modifier[WPN_MAT_CYBORG_ENERGY_SHIELD], shield_mult);
        CHECK(fabsf(dm->material_modifier[WPN_MAT_CYBORG] - body_mult) < 1e-4f, "body multiplier %f, wanted %f", dm->material_modifier[WPN_MAT_CYBORG], body_mult);
        CHECK(fabsf(dm->material_modifier[WPN_MAT_STONE] - 1.0f) < 1e-4f, "other materials 1.0");
    }
    for (unsigned i = 0; i < wpn_mount_count(); i++) {   /* the vehicle guns moved up by one record */
        const wpn_mount_t *m = wpn_mount_at(i);
        CHECK(m && m->weapon >= WPN_TYPES && weapon_def_any(m->weapon) && weapon_def_any(m->weapon)->tag != WPN_NONE, "mount %u names a vehicle weapon", i);
    }

    /* one press, three rounds two ticks apart, then the gun waits; a later press fires three more */
    weapon_t w;
    weapon_init(&w);
    w.slots[WPN_H2_BATTLE_RIFLE].owned = 1; w.slots[WPN_H2_BATTLE_RIFLE].mag = 36; w.slots[WPN_H2_BATTLE_RIFLE].reserve = 72;
    CHECK(weapon_select(&w, WPN_H2_BATTLE_RIFLE), "select the gun");
    int at[16], clock = 0;
    hold(&w, 60, 0, at, 16, &clock);   /* the ready time passes */
    int n = hold(&w, 90, 1, at, 16, &clock);
    CHECK(n == 3, "held trigger fires one burst of 3, got %d", n);
    CHECK(n == 3 && at[1] - at[0] == 2 && at[2] - at[1] == 2, "rounds %d, %d, %d ticks", at[0], at[1], at[2]);
    CHECK(w.mag == 33, "magazine %d", w.mag);
    hold(&w, 2, 0, at, 16, &clock);
    n = hold(&w, 1, 1, at, 16, &clock);
    n += hold(&w, 1, 0, at, 16, &clock);   /* let go straight after the press: the burst still runs on */
    n += hold(&w, 60, 0, at, 16, &clock);
    CHECK(n == 3 && w.mag == 30, "a tap fires the whole burst: %d rounds, magazine %d", n, w.mag);
    /* a burst that meets an empty magazine ends there */
    w.mag = 2; hold(&w, 20, 0, at, 16, &clock);
    n = hold(&w, 60, 1, at, 16, &clock);
    CHECK(n == 2 && w.mag == 0, "two rounds left give two shots, got %d (mag %d)", n, w.mag);

    /* a semi gun has no rate of fire: the barrel's recovery (3 ticks) spaces the presses, a held trigger fires once */
    weapon_init(&w);
    w.slots[WPN_H2_MAGNUM].owned = 1; w.slots[WPN_H2_MAGNUM].mag = 12; w.slots[WPN_H2_MAGNUM].reserve = 36;
    CHECK(weapon_h2(WPN_H2_MAGNUM)->fire_mode == WPN_H2_SEMI && weapon_h2(WPN_H2_MAGNUM)->recovery_ticks == 3 && weapon_select(&w, WPN_H2_MAGNUM), "the semi gun");
    clock = 0;
    hold(&w, 60, 0, at, 16, &clock);
    CHECK(hold(&w, 30, 1, at, 16, &clock) == 1, "a held trigger fires a semi gun once");
    hold(&w, 1, 0, at, 16, &clock);
    n = 0;
    for (int i = 0; i < 12; i++) { n += hold(&w, 1, 1, at, 16, &clock); hold(&w, 1, 0, at, 16, &clock); }   /* a press every two ticks for 24 ticks */
    CHECK(n >= 3 && n <= 9, "presses every two ticks fire about one in two, got %d", n);

    /* #530 dual wield: a second Magnum goes to the left hand on the swap button (a walk-over
     * never puts it there), and fires, reloads and drops on its own */
    weapon_init(&w);
    w.slots[WPN_PISTOL].owned = 0;
    CHECK(weapon_dual_kind(WPN_H2_MAGNUM) && weapon_dual_kind(WPN_H2_SMG) && weapon_dual_kind(WPN_H2_NEEDLER) && weapon_dual_kind(WPN_H2_PLASMA_PISTOL) && weapon_dual_kind(WPN_H2_PLASMA_RIFLE) && !weapon_dual_kind(WPN_H2_BATTLE_RIFLE) && !weapon_dual_kind(WPN_RIFLE), "which kinds are dual wieldable");
    CHECK(weapon_take(&w, WPN_H2_MAGNUM, 12, 36, 0.0f) && w.kind == WPN_H2_MAGNUM && !weapon_dual_active(&w), "the first Magnum is the right hand");
    CHECK(weapon_room_weapon(&w, WPN_H2_MAGNUM) == 0 && weapon_room_carried(&w, WPN_H2_MAGNUM),
          "a walk-over second Magnum gives rounds only");
    CHECK(weapon_room_weapon(&w, WPN_H2_BATTLE_RIFLE) > 0, "a walk-over rifle fills the free slot");
    {
        weapon_t walk = w;
        CHECK(!weapon_take_walk(&walk, WPN_H2_MAGNUM, 10, 20, 0.0f) && !weapon_dual_active(&walk),
              "a walk-over never puts the second Magnum in the left hand");
    }
    CHECK(weapon_take(&w, WPN_H2_MAGNUM, 10, 20, 0.0f) && weapon_dual_active(&w) && weapon_count(&w) == 1 && w.off.kind == WPN_H2_MAGNUM && w.off.mag == 10 && w.off.reserve == 20, "the second goes to the left hand");
    CHECK(weapon_room_weapon(&w, WPN_H2_MAGNUM) == 0 && weapon_room_carried(&w, WPN_H2_MAGNUM) && !weapon_switch(&w) && !weapon_select(&w, WPN_H2_SMG), "both hands full: no pickup, no switch");
    CHECK(!weapon_can_autopick(&w, WPN_H2_PLASMA_RIFLE) && !weapon_can_autopick(&w, WPN_H2_BATTLE_RIFLE), "#550: both hands full: a walk-over takes no third gun");
    w.mag = 12; w.off.cooldown = 0.0f;
    {
        weapon_t *o = weapon_off_begin(&w);
        CHECK(o && o->kind == WPN_H2_MAGNUM && o->mag == 10, "the left gun lent as a weapon");
        const int ev = weapon_update(o, TICK, 1, 0, eye, dir);
        weapon_off_end(&w);
        CHECK((ev & WPN_EV_FIRE) && w.off.mag == 9 && w.mag == 12, "the left gun fires alone: left %d, right %d", w.off.mag, w.mag);
    }
    w.off.mag = 3;   /* the emptier magazine takes the one reload button */
    CHECK(weapon_dual_reload_hand(&w) == 1, "the reload goes to the left hand (3 of 12 against 12 of 12)");
    w.mag = 2; w.off.mag = 9;
    CHECK(weapon_dual_reload_hand(&w) == 0, "and to the right hand when it is the emptier");
    {
        unsigned dk = 99; int dl = 0, dr = 0; float da = 0.0f;
        CHECK(weapon_drop_current(&w, &dk, &dl, &dr, &da) == 1 && dk == WPN_H2_MAGNUM && dl == 9 && dr == 20 && !weapon_dual_active(&w), "the left gun is dropped first, with its own rounds");
    }
    CHECK(w.kind == WPN_H2_MAGNUM && w.mag == 2 && weapon_has(&w, WPN_H2_MAGNUM), "the right gun stays in hand");
    /* #553: with a weapon holstered the walk-over leaves a second gun on the floor, the swap button puts it in the left hand and the holstered weapon stays */
    CHECK(weapon_take(&w, WPN_H2_BATTLE_RIFLE, 36, 108, 0.0f) && weapon_select(&w, WPN_H2_MAGNUM) && weapon_count(&w) == 2, "a Magnum in hand, the rifle holstered");
    CHECK(weapon_room_weapon(&w, WPN_H2_MAGNUM) == 0 && weapon_can_swap(&w, WPN_H2_MAGNUM, 0.0f) && weapon_take(&w, WPN_H2_MAGNUM, 12, 36, 0.0f) &&
          weapon_dual_active(&w) && w.off.kind == WPN_H2_MAGNUM && weapon_has(&w, WPN_H2_BATTLE_RIFLE) && weapon_count(&w) == 2, "#553: a second Magnum to the left hand, the rifle still holstered");

    CHECK(weapon_defs_load_file(argv[2]) == 0, "a map without a Halo 2 gun loads");
    CHECK(weapon_def(WPN_H2_BATTLE_RIFLE)->tag == WPN_NONE && weapon_def(WPN_H2_BATTLE_RIFLE)->trigger_count == 0 && weapon_h2(WPN_H2_BATTLE_RIFLE) != NULL, "kind 8 is empty there");
    CHECK(weapon_defs_load_file(argv[1]) == 0, "and the Halo 2 file loads again");
    printf("%d checks, %d failures; %s\n", checks, failures, failures ? "FAILED" : "ok");
    return failures != 0;
}
