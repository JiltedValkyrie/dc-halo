/* Host test of src/mp_bot_inv.h (MULTIPLAYER bot inventory: F-MP-BOT-AMMO, F-MP-BOT-TAKE). Run by tests/test_mp_engine.py. */
#include <stdio.h>
#include "mp_bot_inv.h"
#include "mp_bot_fill.h"

static int failures;
#define CHECK(c, msg) do { if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } } while (0)

static mp_bot_gun_t guns[WPN_TYPES];

static void gun(unsigned kind, float rate, int automatic, int mag, int total, int reload, int cls, int per_round) {
    mp_bot_gun_t *g = &guns[kind];
    memset(g, 0, sizeof(*g));
    g->rate_of_fire = rate; g->automatic = (uint8_t)automatic; g->magazine = (int16_t)mag; g->total_max = (int16_t)total;
    g->rounds_per_shot = 1; g->reload_ticks = (int16_t)reload; g->cls = (uint8_t)cls; g->per_round = (uint8_t)per_round;
}

int main(void) {
    gun(WPN_RIFLE, 10.0f, 1, 60, 300, 44, MP_GUN_RIFLE, 0);
    gun(WPN_PISTOL, 5.0f, 0, 12, 72, 35, MP_GUN_PISTOL, 0);
    gun(WPN_ROCKET, 1.0f, 0, 2, 8, 90, MP_GUN_ROCKET, 0);
    gun(WPN_SHOTGUN, 1.0f, 0, 12, 48, 12, MP_GUN_SHOTGUN, 1);
    gun(WPN_PLASMA_RIFLE, 8.0f, 1, 100, 100, 40, MP_GUN_REFUSED, 0);
    guns[WPN_PLASMA_RIFLE].heat_per_round = 0.01f;
    gun(WPN_SNIPER, 1.0f, 0, 4, 20, 60, MP_GUN_SNIPER, 0);   /* #169 S4: its own class (mp_bot_fill.h) */
    guns[WPN_SNIPER].zoom_levels = 2;
    const unsigned K = WPN_TYPES;

    mp_bot_inv_t v; mp_bot_trigger_t hand;

    /* a dry gun in hand goes away for the holstered one, no shot during the swap, then the pistol fires */
    mp_inv_arm(&v, &hand, WPN_RIFLE, 0, 0, WPN_PISTOL, 12, 60);
    CHECK(mp_inv_dry(&hand, &guns[WPN_RIFLE]) && !mp_inv_dry(&v.other, &guns[WPN_PISTOL]), "rifle dry, pistol not");
    CHECK(mp_inv_low(&v, &hand, guns, K) == 0, "low 0: the pistol still has a magazine and a reserve");
    int shots = mp_inv_step(&v, &hand, guns, K, 1, 0);
    CHECK(shots == 0 && v.kind[0] == WPN_PISTOL && v.kind[1] == WPN_RIFLE && v.swap_left == MP_INV_SWAP_TICKS, "swap to the pistol");
    int swap_shots = 0, first = -1;
    for (int t = 1; t < 60; t++) { const int s = mp_inv_step(&v, &hand, guns, K, 1, t); if (t <= MP_INV_SWAP_TICKS) swap_shots += s; if (s && first < 0) first = t; }
    CHECK(swap_shots == 0 && first > MP_INV_SWAP_TICKS && first <= MP_INV_SWAP_TICKS + 2, "no shot while the swap runs, the first one right after it");

    /* both dry: low 2, no swap loop, no shot */
    mp_inv_arm(&v, &hand, WPN_RIFLE, 0, 0, WPN_PISTOL, 0, 0);
    CHECK(mp_inv_low(&v, &hand, guns, K) == 2, "both dry: low 2");
    shots = 0;
    for (int t = 0; t < 100; t++) shots += mp_inv_step(&v, &hand, guns, K, 1, t);
    CHECK(shots == 0 && v.kind[0] == WPN_RIFLE && v.swap_left == 0, "both dry: no shot, no swap");

    /* never dry for long: fires 20000 ticks, a pack (70 rifle rounds, 36 pistol) 25 ticks after both guns went dry: the longest stretch without a shot (25 walking + swap 15 + a reload) stays under 3 s */
    mp_inv_arm(&v, &hand, WPN_RIFLE, 60, 0, WPN_PISTOL, 12, 36);
    int total = 0, gap = 0, worst = 0, swaps = 0, walking = 0;
    for (int t = 0; t < 20000; t++) {
        if (mp_inv_low(&v, &hand, guns, K) == 2) walking++; else walking = 0;
        if (walking == 25) { mp_inv_take_ammo(&v, &hand, guns, K, WPN_RIFLE, 70); mp_inv_take_ammo(&v, &hand, guns, K, WPN_PISTOL, 36); walking = 0; }   /* both dry: the brain walks to a pack 25 ticks away */
        const uint8_t before = v.kind[0];
        const int s = mp_inv_step(&v, &hand, guns, K, t % 120 < 100, t);   /* 20 idle ticks in 4 s: the swap back to the rifle happens there */
        if (v.kind[0] != before) swaps++;
        total += s;
        if (s) gap = 0; else if (t % 120 < 100 && ++gap > worst) worst = gap;   /* ticks it wanted to fire and could not */
    }
    /* #97: at the guns' real rate (no backlog) the worst stretch is the walk, the pistol's reload, then the idle swap back to the rifle and its reload:
     * 25 + 35 + 15 + 44 = 119 ticks (it passed under 90 only while a stale trigger emptied a magazine 4 rounds a tick) */
    CHECK(worst <= 25 + 35 + MP_INV_SWAP_TICKS + 44, "never dry more than the walk, two reloads and a swap with ammo coming (longest stretch without a shot, ticks)");
    CHECK(total > 1500 && swaps >= 10, "it shoots all the time and swaps guns when one runs dry (shots, swaps)");
    printf("  inventory sim: %d shots in 20000 ticks, longest wait %d ticks, %d swaps\n", total, worst, swaps);

    /* ammo: only for a gun it carries, up to the total maximum, a full gun refuses (the spot stays) */
    mp_inv_arm(&v, &hand, WPN_RIFLE, 60, 230, WPN_PISTOL, 12, 60);
    CHECK(mp_inv_take_ammo(&v, &hand, guns, K, WPN_ROCKET, 4) == 0, "ammo of a gun it does not carry: refused");
    CHECK(mp_inv_take_ammo(&v, &hand, guns, K, WPN_RIFLE, 60) == 10 && hand.reserve == 240, "rifle ammo up to the 300 total: 10 of 60");
    CHECK(mp_inv_take_ammo(&v, &hand, guns, K, WPN_RIFLE, 60) == 0, "full: refused");
    CHECK(mp_inv_take_ammo(&v, &hand, guns, K, WPN_PISTOL, 24) == 0, "pistol at 72 of 72: refused");

    /* weapons: refused kinds never, a carried kind gives rounds, another kind replaces the lower scored gun */
    static const uint8_t rocket_fan[4] = { WPN_ROCKET, WPN_SHOTGUN, WPN_PISTOL, WPN_PLASMA_RIFLE };
    mp_inv_arm(&v, &hand, WPN_RIFLE, 60, 100, WPN_PISTOL, 12, 40);
    CHECK(mp_inv_take_weapon(&v, &hand, guns, K, rocket_fan, WPN_PLASMA_RIFLE, 100, 0) == 0, "plasma rifle (heat): refused");
    CHECK(mp_inv_take_weapon(&v, &hand, guns, K, rocket_fan, WPN_SNIPER, 4, 16) == 0, "#169 S4: the sniper, not in this pref: refused");
    CHECK(mp_inv_take_weapon(&v, &hand, guns, K, NULL, WPN_SHOTGUN, 12, 24) == 3 && v.kind[1] == WPN_SHOTGUN, "#230: a shotgun (2) beats the pistol (1) with no pref: a big gun is tried");
    mp_inv_arm(&v, &hand, WPN_RIFLE, 60, 100, WPN_PISTOL, 12, 40);
    CHECK(mp_inv_take_weapon(&v, &hand, guns, K, rocket_fan, WPN_PISTOL, 12, 20) == 1 && v.other.reserve == 60, "a second pistol: its rounds into the carried one, up to the 72 total (20 of 32)");
    CHECK(mp_inv_take_weapon(&v, &hand, guns, K, rocket_fan, WPN_ROCKET, 2, 6) == 2 && v.kind[0] == WPN_ROCKET && v.kind[1] == WPN_PISTOL && hand.rounds == 2 && hand.reserve == 6,
          "a rocket launcher (pref 1st, score 7) replaces the lowest scored gun: the rifle (2) under the pistol (3 by the pref)");
    CHECK(v.swap_left == MP_INV_SWAP_TICKS, "the new gun in hand is readied");
    mp_inv_arm(&v, &hand, WPN_RIFLE, 60, 100, WPN_PISTOL, 12, 40);
    CHECK(mp_inv_take_weapon(&v, &hand, guns, K, NULL, WPN_ROCKET, 2, 6) == 3 && v.kind[0] == WPN_RIFLE && v.kind[1] == WPN_ROCKET && v.swap_left == 0,
          "no pref: a rocket launcher (2) beats the pistol (1), goes to the holster, no swap");
    mp_inv_arm(&v, &hand, WPN_RIFLE, 0, 0, WPN_PISTOL, 12, 40);
    CHECK(mp_inv_take_weapon(&v, &hand, guns, K, NULL, WPN_SHOTGUN, 12, 24) == 2 && v.kind[0] == WPN_SHOTGUN && v.swap_left == MP_INV_SWAP_TICKS,
          "a dry rifle in hand is replaced by any usable gun, readied");
    mp_inv_arm(&v, &hand, WPN_PISTOL, 12, 40, WPN_SHOTGUN, 0, 0);
    CHECK(mp_inv_take_weapon(&v, &hand, guns, K, NULL, WPN_RIFLE, 60, 120) == 3 && v.kind[1] == WPN_RIFLE, "a dry holstered gun is replaced");

    /* #169 S4 (her order: Valkyrie / Tango uses the sniper): taken only with it in the pref; in hand only for a far target, never idle */
    {
        static const uint8_t valkyrie[4] = { WPN_ROCKET, WPN_SNIPER, 0xFF, 0xFF };   /* mp_bot.h MP_PREF_NONE */
        mp_inv_arm(&v, &hand, WPN_RIFLE, 60, 100, WPN_PISTOL, 12, 40);
        CHECK(mp_inv_take_weapon(&v, &hand, guns, K, NULL, WPN_SNIPER, 4, 16) == 0, "no pref: the sniper is left");
        CHECK(mp_inv_take_weapon(&v, &hand, guns, K, valkyrie, WPN_SNIPER, 4, 16) == 3 && v.kind[0] == WPN_RIFLE && v.kind[1] == WPN_SNIPER && v.swap_left == 0,
              "Valkyrie: the sniper (1 + pref 3) replaces the pistol (1), holstered");
        v.far = 0;
        int t = 100, swapped = 0;
        for (int k = 0; k < 30; k++) { mp_inv_step(&v, &hand, guns, K, 0, t++); swapped |= v.kind[0] == WPN_SNIPER; }
        CHECK(!swapped, "near or no target, idle: the sniper stays holstered (it ranks last)");
        v.far = 1;
        mp_inv_step(&v, &hand, guns, K, 1, t++);
        CHECK(v.kind[0] == WPN_SNIPER && v.swap_left == MP_INV_SWAP_TICKS, "a far target: the sniper to hand");
        for (int k = 0; k < 40; k++) mp_inv_step(&v, &hand, guns, K, 0, t++);
        CHECK(v.kind[0] == WPN_SNIPER, "far and idle (between shots): it stays in hand");
        v.far = 0;
        mp_inv_step(&v, &hand, guns, K, 1, t++);
        CHECK(v.kind[0] == WPN_RIFLE && v.kind[1] == WPN_SNIPER, "the target came near: back to the rifle");
        for (int k = 0; k < 20; k++) mp_inv_step(&v, &hand, guns, K, 0, t++);
        v.other.rounds = v.other.reserve = 0; v.far = 1;
        mp_inv_step(&v, &hand, guns, K, 1, t++);
        CHECK(v.kind[0] == WPN_RIFLE, "a dry sniper never comes out");
    }
    /* #230 (her b7 log): the gun by range, the persona's S3 style row (mp_bot_style.h); 0 band (no fight) = the old rules */
    {
        CHECK(mp_inv_band(0, 4.9f * 4.9f) == 1 + MP_BAND_CLOSE && mp_inv_band(0, 5.1f * 5.1f) == 1 + MP_BAND_MID && mp_inv_band(1 + MP_BAND_CLOSE, 6.4f * 6.4f) == 1 + MP_BAND_CLOSE &&
              mp_inv_band(1 + MP_BAND_CLOSE, 6.6f * 6.6f) == 1 + MP_BAND_MID && mp_inv_band(0, 20.1f * 20.1f) == 1 + MP_BAND_FAR && mp_inv_band(1 + MP_BAND_FAR, 18.6f * 18.6f) == 1 + MP_BAND_FAR &&
              mp_inv_band(1 + MP_BAND_FAR, 18.4f * 18.4f) == 1 + MP_BAND_MID, "bands: close < 5 wu (held to 6.5), far > 20 wu (held to 18.5)");
        const mp_bot_style_t *ultra = mp_bot_style_row(1), *bravo = mp_bot_style_row(3), *clown = mp_bot_style_row(13);
        mp_inv_arm(&v, &hand, WPN_RIFLE, 60, 100, WPN_PISTOL, 12, 40);
        v.band = 1 + MP_BAND_MID;
        CHECK(mp_inv_range(&v, &hand, guns, K, ultra->band, ultra->switch_t) == 1 && v.kind[0] == WPN_PISTOL && v.swap_left == MP_INV_SWAP_TICKS && v.range_cool == ultra->switch_t,
              "Ultra at mid range: its pistol out (the AR holstered)");
        CHECK(mp_inv_step(&v, &hand, guns, K, 0, 10) == 0 && v.kind[0] == WPN_PISTOL, "the swap runs, no shot; the idle swap waits for the fight's end");
        v.band = 1 + MP_BAND_CLOSE; v.swap_left = 0;
        int t = 0;
        while (v.kind[0] == WPN_PISTOL && t < 200) { mp_inv_range(&v, &hand, guns, K, ultra->band, ultra->switch_t); t++; }
        CHECK(v.kind[0] == WPN_PISTOL && t == 200, "Ultra close wants the pistol too: it keeps it");
        mp_inv_arm(&v, &hand, WPN_RIFLE, 60, 100, WPN_PISTOL, 12, 40);
        v.band = 1 + MP_BAND_MID;
        CHECK(mp_inv_range(&v, &hand, guns, K, bravo->band, bravo->switch_t) == 0 && v.kind[0] == WPN_RIFLE, "Bravo at mid: the AR (its row: not every bot is that smart)");
        v.band = 1 + MP_BAND_FAR;
        CHECK(mp_inv_range(&v, &hand, guns, K, bravo->band, bravo->switch_t) == 0 && v.kind[0] == WPN_RIFLE, "Bravo far: still its AR");
        CHECK(mp_inv_range(&v, &hand, guns, K, ultra->band, ultra->switch_t) == 1 && v.kind[0] == WPN_PISTOL, "Ultra far wants a sniper it lacks: the better far gun it carries, the pistol");
        v.swap_left = 0; v.band = 1 + MP_BAND_CLOSE;
        static const uint8_t zealot_band[3] = { WPN_SHOTGUN, WPN_ROCKET, WPN_PISTOL };
        CHECK(mp_inv_range(&v, &hand, guns, K, zealot_band, 45) == 0 && v.range_cool, "a range switch waits switch_t ticks");
        v.range_cool = 0;
        CHECK(mp_inv_range(&v, &hand, guns, K, zealot_band, 45) == 1 && v.kind[0] == WPN_RIFLE, "Zealot close, no shotgun: the AR beats the pistol up close");
        mp_inv_arm(&v, &hand, WPN_RIFLE, 60, 100, WPN_PISTOL, 12, 40);
        v.band = 1 + MP_BAND_FAR;
        CHECK(mp_inv_range(&v, &hand, guns, K, clown->band, clown->switch_t) == 0 && v.kind[0] == WPN_RIFLE, "the Clown far wants a shotgun: no fallback, the AR stays (wrong on purpose)");
        mp_inv_arm(&v, &hand, WPN_RIFLE, 60, 100, WPN_PISTOL, 0, 0);
        v.band = 1 + MP_BAND_MID;
        CHECK(mp_inv_range(&v, &hand, guns, K, ultra->band, ultra->switch_t) == 0 && v.kind[0] == WPN_RIFLE, "never to a dry gun");
        mp_inv_arm(&v, &hand, WPN_RIFLE, 60, 100, WPN_SNIPER, 4, 16);
        v.band = 1 + MP_BAND_MID;
        CHECK(mp_inv_range(&v, &hand, guns, K, ultra->band, ultra->switch_t) == 0, "never to or from the sniper (its own far rule)");
        mp_inv_arm(&v, &hand, WPN_PISTOL, 12, 40, WPN_RIFLE, 60, 100);
        CHECK(mp_inv_range(&v, &hand, guns, K, ultra->band, ultra->switch_t) == 0 && mp_inv_step(&v, &hand, guns, K, 0, 10) == 0 && v.kind[0] == WPN_RIFLE,
              "no fight (band 0): no range switch, the idle swap back to the AR as before");
    }
    /* #230 plasma: a battery gun (mp_bot_fill.h) is taken full, takes no rounds from a second one, dry at an empty battery: the other gun comes out */
    {
        mp_bot_gun_t keep = guns[WPN_PLASMA_RIFLE];
        gun(WPN_PLASMA_RIFLE, 8.0f, 1, MP_BOT_BATTERY, MP_BOT_BATTERY, 0, MP_GUN_PLASMA, 0);
        guns[WPN_PLASMA_RIFLE].battery = 1; guns[WPN_PLASMA_RIFLE].rounds_per_shot = 4;
        guns[WPN_PLASMA_RIFLE].heat_per_round = 0.04f; guns[WPN_PLASMA_RIFLE].heat_m = 40; guns[WPN_PLASMA_RIFLE].cool_m = 10; guns[WPN_PLASMA_RIFLE].over_m = 1000; guns[WPN_PLASMA_RIFLE].recover_m = 500;
        mp_inv_arm(&v, &hand, WPN_RIFLE, 60, 100, WPN_PISTOL, 12, 40);
        CHECK(mp_inv_take_weapon(&v, &hand, guns, K, NULL, WPN_PLASMA_RIFLE, 0, 0) == 3 && v.kind[1] == WPN_PLASMA_RIFLE && v.other.rounds == MP_BOT_BATTERY && v.other.reserve == 0,
              "no pref: the plasma rifle (2) replaces the pistol (1), its battery full");
        CHECK(mp_inv_take_weapon(&v, &hand, guns, K, NULL, WPN_PLASMA_RIFLE, 0, 0) == 0, "a second plasma rifle gives nothing (a battery takes no rounds)");
        v.other.rounds = 3;
        CHECK(mp_inv_dry(&v.other, &guns[WPN_PLASMA_RIFLE]), "under a shot of battery: dry");
        guns[WPN_PLASMA_RIFLE] = keep;
    }
    printf("mp_bot_inv: %d failures\n", failures);
    return failures ? 1 : 0;
}
