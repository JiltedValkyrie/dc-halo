/* tests/mp_loadout_test.c (F15, her b3 note 15): the match's spawn loadout through the real weapon.c, over a multiplayer map's weapons.bin (argv[1], Blood Gulch).
 * The two-slot cycle (units.c:7732 unit_inventory_next_weapon) returns to the primary; the old loadout (weapon.kind set by hand) is shown to lose the rifle.
 * Run by tests/test_mp_engine.py MpLoadout. */
#include <stdio.h>
#include <stdlib.h>
#include "weapon.h"
#include "mp_loadout.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

int main(int argc, char **argv) {
    if (argc < 2) { printf("mp_loadout: needs a weapons.bin\n"); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { printf("mp_loadout: cannot open %s\n", argv[1]); return 2; }
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    void *blob = malloc((size_t)n);
    if (!blob || fread(blob, 1, (size_t)n, f) != (size_t)n) { printf("mp_loadout: read failed\n"); return 2; }
    fclose(f);
    CHECK(weapon_defs_load(blob, (uint32_t)n) == 0);

    static weapon_t w;
    /* the old loadout (level.c before the fix): the rifle in hand but its slot never owned */
    weapon_init(&w);
    w.kind = WPN_RIFLE;
    CHECK(!weapon_has(&w, WPN_RIFLE));
    CHECK(weapon_switch(&w) && w.kind == WPN_PISTOL);
    CHECK(!weapon_switch(&w) && w.kind == WPN_PISTOL);   /* her bug: no way back to the rifle */

    /* the fix: primary the assault rifle, secondary the pistol (game_engine.c:4264-4265) */
    CHECK(mp_loadout_give(&w, WPN_RIFLE, WPN_PISTOL) == 2);
    CHECK(w.kind == WPN_RIFLE && weapon_has(&w, WPN_RIFLE) && weapon_has(&w, WPN_PISTOL) && w.cooldown == 0.0f);
    const wpn_def_t *rifle = weapon_def(WPN_RIFLE), *pistol = weapon_def(WPN_PISTOL);
    CHECK(w.mag + w.reserve == rifle->rounds_total_initial && w.mag <= rifle->rounds_loaded_maximum && w.mag > 0);   /* weapons.c:870-871 weapon_new */
    CHECK(w.slots[WPN_PISTOL].mag + w.slots[WPN_PISTOL].reserve == pistol->rounds_total_initial && w.slots[WPN_PISTOL].mag <= pistol->rounds_loaded_maximum);
    for (int k = 0; k < 6; k++) {   /* the two-slot cycle: rifle -> pistol -> rifle ... */
        CHECK(weapon_switch(&w));
        CHECK(w.kind == ((k & 1) ? WPN_RIFLE : WPN_PISTOL));
    }
    CHECK(w.kind == WPN_RIFLE && weapon_count(&w) == 2);
    /* a picked up weapon takes the one in hand's place and the cycle still has two (weapon_can_swap, units.c:1943) */
    CHECK(weapon_can_swap(&w, WPN_SNIPER, 0.0f) || weapon_def(WPN_SNIPER)->tag == WPN_NONE);

    /* neither is the pistol: two weapons, no pistol */
    if (weapon_def(WPN_SNIPER)->tag != WPN_NONE) {
        CHECK(mp_loadout_give(&w, WPN_SNIPER, WPN_RIFLE) == 2);
        CHECK(w.kind == WPN_SNIPER && !weapon_has(&w, WPN_PISTOL) && weapon_has(&w, WPN_RIFLE));
        CHECK(weapon_switch(&w) && w.kind == WPN_RIFLE);
        CHECK(weapon_switch(&w) && w.kind == WPN_SNIPER);
    }

    /* the female Spartan mask: bit p per player, bots by persona row (Echo 4, Kilo 5, Tango 6), NONE and past the table male, the human by the flag */
    {
        const uint8_t persona[7] = { 0, 1, 2, 3, 4, 5, 6 };
        CHECK(mp_loadout_female_mask(0, persona, 7) == ((1u << 5) | (1u << 6) | (1u << 7)));
        CHECK(mp_loadout_female_mask(1, persona, 7) == ((1u << 0) | (1u << 5) | (1u << 6) | (1u << 7)));
        CHECK(mp_loadout_female_mask(0, persona, 5) == (1u << 5));   /* only the bots in the match */
        CHECK(mp_loadout_female_mask(0, persona, 0) == 0);
        const uint8_t none[7] = { 0xFF, 0xFF, 14, 15, 0xFF, 8, 13 };   /* past the table, Major, Grunt: male */
        const uint8_t new_rows[3] = { 9, 10, 7 };   /* #169 S0: Yankee, Delta female, Foxtrot male (Scholar 2026-11-09) */
        CHECK(mp_loadout_female_mask(0, new_rows, 3) == ((1u << 1) | (1u << 2)));
        CHECK(mp_loadout_female_mask(0, none, 7) == 0);
        const uint8_t all[7] = { 4, 5, 6, 4, 5, 6, 4 };
        CHECK(mp_loadout_female_mask(0, all, 9) == 0xFE);   /* never past 7 bots */
    }
    printf("mp_loadout: %d failures\n", failures);
    return failures != 0;
}
