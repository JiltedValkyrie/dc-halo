/* tests/mp_vehicles_test.c (F15.v): src/mp_vehicles.h against OpenCE game/game_engine.c:7750-7790 (the type by name) and :7617-7648 (placement allowed), with Blood
 * Gulch's 8 placements (2 vehicles\warthog\warthog, 4 vehicles\ghost\ghost_mp, 2 vehicles\scorpion\scorpion_mp). Run by tests/test_mp_engine.py MpVehicles. */
#include <stdio.h>
#include "mp_vehicles.h"
#include "mp_types.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static unsigned placed(int set, const char *const *names, unsigned n, unsigned per[MP_VEH_TYPES + 1]) {
    unsigned kept = 0;
    for (unsigned k = 0; k <= MP_VEH_TYPES; k++) per[k] = 0;
    for (unsigned i = 0; i < n; i++) {
        const int t = mp_vehicle_type_of_name(names[i]);
        if (!mp_vehicle_placement_allowed(set, t)) continue;
        kept++;
        per[t >= 0 ? t : MP_VEH_TYPES]++;
    }
    return kept;
}

int main(void) {
    /* the name rule, in OpenCE's order (a rocket warthog is not a warthog) */
    CHECK(mp_vehicle_type_of_name("vehicles\\warthog\\warthog") == MP_VEH_WARTHOG);
    CHECK(mp_vehicle_type_of_name("vehicles\\ghost\\ghost_mp") == MP_VEH_GHOST);
    CHECK(mp_vehicle_type_of_name("vehicles\\scorpion\\scorpion_mp") == MP_VEH_SCORPION);
    CHECK(mp_vehicle_type_of_name("vehicles\\rwarthog\\rwarthog") == MP_VEH_ROCKET_WARTHOG);
    CHECK(mp_vehicle_type_of_name("vehicles\\warthog\\rocket warthog") == MP_VEH_ROCKET_WARTHOG);
    CHECK(mp_vehicle_type_of_name("vehicles\\banshee\\banshee_mp") == MP_VEH_BANSHEE);
    CHECK(mp_vehicle_type_of_name("vehicles\\c gun turret\\c gun turret_mp") == MP_VEH_GUN_TURRET);
    CHECK(mp_vehicle_type_of_name("vehicles\\pelican\\pelican") == MP_VEH_NONE);
    CHECK(mp_vehicle_type_of_name("vehicles\\wraith\\wraith") == MP_VEH_SCORPION);   /* F-MMP-WRAITH (DEPARTURE): placed with the tank's set */
    CHECK(mp_vehicle_type_of_name(NULL) == MP_VEH_NONE);

    /* the sets (game_engine.c:7837-7850) */
    CHECK(mp_vehicle_placement_allowed(MP_VEH_SET_WARTHOG, MP_VEH_WARTHOG) && !mp_vehicle_placement_allowed(MP_VEH_SET_WARTHOG, MP_VEH_GHOST));
    CHECK(mp_vehicle_placement_allowed(MP_VEH_SET_GHOST, MP_VEH_GHOST) && !mp_vehicle_placement_allowed(MP_VEH_SET_GHOST, MP_VEH_SCORPION));
    CHECK(mp_vehicle_placement_allowed(MP_VEH_SET_TANK, MP_VEH_SCORPION) && !mp_vehicle_placement_allowed(MP_VEH_SET_TANK, MP_VEH_WARTHOG));
    CHECK(!mp_vehicle_placement_allowed(MP_VEH_SET_NONE, MP_VEH_WARTHOG) && !mp_vehicle_placement_allowed(MP_VEH_SET_NONE, MP_VEH_NONE));
    CHECK(mp_vehicle_placement_allowed(MP_VEH_SET_DEFAULT, MP_VEH_SCORPION));
    /* F-MMP-BANSHEE (DEPARTURE): Default places a Banshee (Containment); every one-type set and none still do not */
    CHECK(mp_vehicle_placement_allowed(MP_VEH_SET_DEFAULT, MP_VEH_BANSHEE) && !mp_vehicle_placement_allowed(MP_VEH_SET_NONE, MP_VEH_BANSHEE));
    CHECK(!mp_vehicle_placement_allowed(MP_VEH_SET_WARTHOG, MP_VEH_BANSHEE) && !mp_vehicle_placement_allowed(MP_VEH_SET_GHOST, MP_VEH_BANSHEE) && !mp_vehicle_placement_allowed(MP_VEH_SET_TANK, MP_VEH_BANSHEE));
    CHECK(mp_vehicle_placement_allowed(MP_VEH_SET_DEFAULT, MP_VEH_NONE) && mp_vehicle_placement_allowed(MP_VEH_SET_WARTHOG, MP_VEH_NONE));
    CHECK(!mp_vehicle_placement_allowed(MP_VEH_SET_WARTHOG, MP_VEH_ROCKET_WARTHOG));
    CHECK(mp_vehicle_set_slayer(0) == MP_VEH_SET_WARTHOG && mp_vehicle_set_slayer(1) == MP_VEH_SET_WARTHOG);

    /* F-NET-VEH-ALL: a Warthog-only retail type stands every vehicle; a type with its own set keeps it (Accumulation none) */
    { mp_variant_t v; mp_type_variant(&v, MP_TYPE_SLAYER); CHECK(v.vehicle_set == MP_VEH_SET_DEFAULT && v.vehicle_set_team[1] == MP_VEH_SET_DEFAULT); }
    { mp_variant_t v; mp_variant_preset(&v, MP_PRESET_IRON_CTF); CHECK(v.vehicle_set == MP_VEH_SET_TANK); }

    /* Blood Gulch: the retail Slayer set places the 2 Warthogs, the Default set all 8 */
    static const char *const bg[8] = { "vehicles\\warthog\\warthog", "vehicles\\warthog\\warthog", "vehicles\\ghost\\ghost_mp", "vehicles\\ghost\\ghost_mp",
                                       "vehicles\\ghost\\ghost_mp", "vehicles\\ghost\\ghost_mp", "vehicles\\scorpion\\scorpion_mp", "vehicles\\scorpion\\scorpion_mp" };
    unsigned per[MP_VEH_TYPES + 1];
    CHECK(placed(mp_vehicle_set_slayer(0), bg, 8, per) == 2 && per[MP_VEH_WARTHOG] == 2 && per[MP_VEH_GHOST] == 0 && per[MP_VEH_SCORPION] == 0);
    CHECK(placed(MP_VEH_SET_DEFAULT, bg, 8, per) == 8 && per[MP_VEH_GHOST] == 4 && per[MP_VEH_SCORPION] == 2);
    CHECK(placed(MP_VEH_SET_NONE, bg, 8, per) == 0);

    /* #185 Zanzibar's spawns (game type in flags bits 8..11, game_engine.c:3670 match_game_type): 12 every game, 13 every game but CTF, 1 CTF only; 0 a CE placement */
    CHECK(mp_vehicle_game_type_ok(0u, MP_GT_CTF) && mp_vehicle_game_type_ok(1u, MP_GT_SLAYER));   /* bit 0 (not placed) is no game type */
    CHECK(mp_vehicle_game_type_ok(12u << 8, MP_GT_CTF) && mp_vehicle_game_type_ok(12u << 8, MP_GT_KING));
    CHECK(!mp_vehicle_game_type_ok(13u << 8, MP_GT_CTF) && mp_vehicle_game_type_ok(13u << 8, MP_GT_SLAYER) && mp_vehicle_game_type_ok(13u << 8, MP_GT_ODDBALL));
    CHECK(mp_vehicle_game_type_ok(1u << 8, MP_GT_CTF) && !mp_vehicle_game_type_ok(1u << 8, MP_GT_SLAYER) && !mp_vehicle_game_type_ok(1u << 8, MP_GT_KING));
    { static const unsigned zz[5] = { 12u << 8, 13u << 8, 12u << 8, 1u << 8, 13u << 8 };   /* gauss hog, hog, ghost, ghost (CTF), ghost */
      unsigned ctf = 0, slayer = 0;
      for (unsigned i = 0; i < 5; i++) { ctf += (unsigned)mp_vehicle_game_type_ok(zz[i], MP_GT_CTF); slayer += (unsigned)mp_vehicle_game_type_ok(zz[i], MP_GT_SLAYER); }
      CHECK(ctf == 3 && slayer == 4); }

    /* the gun turret: Default set on a Halo 2 arena only; a Halo CE map keeps OpenCE's set */
    {
        static const char turret[] = "objects\\vehicles\\h_turret_ap\\h_turret_ap";
        const int t = mp_vehicle_type_of_name(turret);
        CHECK(t == MP_VEH_GUN_TURRET);
        CHECK(mp_vehicle_arena_allowed(MP_VEH_SET_DEFAULT, t, 1));
        CHECK(!mp_vehicle_arena_allowed(MP_VEH_SET_DEFAULT, t, 0));
        CHECK(!mp_vehicle_arena_allowed(MP_VEH_SET_WARTHOG, t, 1));
        CHECK(!mp_vehicle_arena_allowed(MP_VEH_SET_NONE, t, 1));
        CHECK(mp_vehicle_arena_allowed(MP_VEH_SET_DEFAULT, MP_VEH_GHOST, 0));
        CHECK(mp_vehicle_arena_allowed(MP_VEH_SET_GHOST, MP_VEH_GHOST, 1));
    }

    printf("mp_vehicles: %d failures\n", failures);
    return failures != 0;
}
