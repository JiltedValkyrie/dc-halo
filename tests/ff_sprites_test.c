/* Host test for src/ff_sprites.h (FIREFIGHT's loot and held weapons as sprites; tests/test_ff_sprites.py builds and runs it). */
#include <stdio.h>
#include "ff_sprites.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void) {
    /* every pickup kind has an opaque colour; the classes differ */
    for (unsigned k = 0; k < GP_PICKUP_KINDS; k++) CHECK((ffs_rgb(k) >> 24) == 0xffu, "kind %u opaque", k);
    CHECK(ffs_rgb(GP_PICKUP_HEALTH) != ffs_rgb(GP_PICKUP_AMMO) && ffs_rgb(GP_PICKUP_AMMO) != ffs_rgb(GP_PICKUP_WEAPON + WPN_RIFLE), "classes differ");
    CHECK(ffs_rgb(GP_PICKUP_GRENADE) != ffs_rgb(GP_PICKUP_GRENADE + 1), "frag and plasma grenade differ");
    /* a weapon pickup has its weapon's colour */
    for (unsigned w = 0; w < WPN_TYPES; w++) CHECK(ffs_rgb(GP_PICKUP_WEAPON + w) == ffs_weapon_rgb(w), "weapon %u", w);
    CHECK(ffs_weapon_rgb(WPN_PLASMA_RIFLE) == ffs_weapon_rgb(WPN_PLASMA_PISTOL) && ffs_weapon_rgb(WPN_RIFLE) == ffs_weapon_rgb(WPN_SNIPER) && ffs_weapon_rgb(WPN_RIFLE) != ffs_weapon_rgb(WPN_PLASMA_RIFLE) && ffs_weapon_rgb(WPN_NEEDLER) != ffs_weapon_rgb(WPN_RIFLE), "weapon families");
    /* sizes: a rifle is longer than a pistol, a grenade is the shortest, every sprite has a height */
    CHECK(ffs_default_len(GP_PICKUP_WEAPON + WPN_RIFLE) > ffs_default_len(GP_PICKUP_WEAPON + WPN_PISTOL), "rifle longer");
    CHECK(ffs_default_len(GP_PICKUP_GRENADE) < ffs_default_len(GP_PICKUP_AMMO), "grenade short");
    for (unsigned k = 0; k < GP_PICKUP_KINDS; k++) CHECK(ffs_default_len(k) > 0.05f && ffs_half_from_len(ffs_default_len(k)) >= 0.025f, "size %u", k);
    CHECK(ffs_half_from_len(0.01f) == 0.025f && ffs_half_from_len(0.8f) > 0.09f, "half");
    /* the top colour is brighter, clamped, alpha kept; the scale clamps */
    CHECK(ffs_top_rgb(0xff102030u) == 0xff18314au && ffs_top_rgb(0xffe0e0e0u) == 0xffffffffu && (ffs_top_rgb(0x80000000u) >> 24) == 0x80u, "top rgb %08x", ffs_top_rgb(0xff102030u));
    CHECK(ffs_scale(0xffffffffu, 0.5f) == 0xff7f7f7fu && ffs_scale(0xff102030u, 2.0f) == 0xff102030u, "scale");
    /* vertex use: 8 a sprite, the list holds the ring and the drops */
    CHECK(FFS_LIST >= 24 + 8 && FFS_VERTS >= 8 * 12, "numbers");
    printf(failures ? "FAILED (%d)\n" : "ff_sprites_test: ok\n", failures);
    return failures != 0;
}
