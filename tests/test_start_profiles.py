"""MAP_STARTS P2b: player_add_equipment gives the scenario profile the script names (players.c:4694).

The REAL level.c block (start_profile_t, start_profiles_load, give_start_profile) runs on the host with the real weapon.c and the maps' weapons.bin, on the
profiles.bin the converter writes: a10 bridge0_profile (no reset, an unarmed player: pistol 6/48 = 54 rounds, no grenades) and c20 easy_start (reset: shotgun
12/48, pistol 12/60, 4 frags). Skipped when the maps' source data is absent.
"""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import campaign_maps
import convert_campaign as cc

HARNESS = r'''
#include <stdio.h>
#include <string.h>
#include "campaign.h"
#include "gameplay.h"
#include "weapon.h"
#define NONE 0xFFFFFFFFu
static gameplay_t gameplay;
static weapon_t weapon;
%(block)s
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %%d: %%s\n", __LINE__, #c); fails++; } } while (0)
static int owned_count(void) { int n = 0; for (unsigned k = 0; k < WPN_TYPES; k++) n += weapon.slots[k].owned; return n; }

int main(int argc, char **argv) {   /* argv: a10 weapons.bin, a10 profiles.bin, c20 weapons.bin, c20 profiles.bin */
    (void)argc;
    CHECK(weapon_defs_load_file(argv[1]) == 0);
    start_profiles_load(argv[2]);
    CHECK(start_profile_count == 5);
    /* a10 cryo: unarmed, hidden pistol from weapon_init, bridge0_profile (index 3), no reset */
    weapon_init(&weapon);
    memset(&gameplay, 0, sizeof gameplay);
    give_start_profile(&start_profiles[3], 0, 0);
    CHECK(owned_count() == 1 && weapon.slots[WPN_PISTOL].owned && weapon.kind == WPN_PISTOL);
    CHECK(weapon.mag == 6 && weapon.reserve == 48);     /* players.c:4648 create_weapon: rounds raw, exactly 6/48 */
    CHECK(gameplay.player.grenades == 0 && gameplay.player.plasma_grenades == 0);
    /* an armed player, no reset: the weapon in hand keeps its ammo and stays in hand */
    weapon_init(&weapon);
    weapon.mag = 7; weapon.reserve = 30; gameplay.player.grenades = 2;
    give_start_profile(&start_profiles[3], 0, 1);
    CHECK(weapon.kind == WPN_PISTOL && weapon.mag == 7 && weapon.reserve > 30);       /* the pistol in hand keeps its magazine; the profile only adds ammo */
    CHECK(gameplay.player.grenades == 2);
    /* c20 */
    CHECK(weapon_defs_load_file(argv[3]) == 0);
    start_profiles_load(argv[4]);
    CHECK(start_profile_count == 3);
    weapon_init(&weapon);
    weapon_give(&weapon, WPN_RIFLE, 240);               /* the profile 0 weapons the player started with */
    weapon.kind = WPN_RIFLE; weapon.mag = 60; weapon.reserve = 180;
    gameplay.player.grenades = 4; gameplay.player.plasma_grenades = 1;
    give_start_profile(&start_profiles[2], 1, 1);       /* diff_control on Easy: easy_start, reset_equipment */
    CHECK(!weapon.slots[WPN_RIFLE].owned);
    CHECK(weapon.slots[WPN_SHOTGUN].owned && weapon.slots[WPN_PISTOL].owned && owned_count() == 2);
    CHECK(weapon.kind == WPN_SHOTGUN && weapon.mag == 12 && weapon.reserve == 48);
    CHECK(weapon.slots[WPN_PISTOL].mag == 12 && weapon.slots[WPN_PISTOL].reserve == 60);
    CHECK(gameplay.player.grenades == 4 && gameplay.player.plasma_grenades == 0);
    printf(fails ? "start profiles: FAILED\n" : "start profiles: ok\n");
    return fails ? 1 : 0;
}
'''


def sliced(source, start, end):
    a = source.index(start)
    return source[a:source.index(end, a)]


def data(name):
    base = ROOT / "assets_build" / name
    return all((base / p).is_file() for p in ("campaign/inventory.json", "campaign/scripts.json", "tags.pak", "weapons.bin"))


class StartProfiles(unittest.TestCase):
    def test_a10_and_c20_profiles_through_the_real_level_block(self):
        cc_exe = shutil.which(os.environ.get("CC", "gcc"))
        if not cc_exe:
            self.skipTest("host gcc unavailable")
        if not (data("a10") and data("c20")):
            self.skipTest("assets_build a10 / c20 not built: nothing checked")
        source = (ROOT / "src/level.c").read_text(encoding="utf8")
        block = sliced(source, "typedef struct { uint32_t primary; int16_t primary_loaded", "/* ai_spawn_actor (ai_script.c:3013")
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            blobs = {}
            for name in ("a10", "c20"):
                report = {}
                try:
                    cc.package(ROOT / "assets_build" / name, None, campaign_maps.load(name), dry_run=True, report=report)
                except SystemExit as error:   # a10's start_override reads the retail map (HALO_XISO)
                    self.skipTest(f"{name}: {error}")
                blobs[name] = tmp / f"{name}.profiles.bin"
                blobs[name].write_bytes(report["files"]["profiles.bin"])
            src = tmp / "profiles.c"
            exe = tmp / "profiles.exe"
            src.write_text(HARNESS % {"block": block}, encoding="utf8")
            build = subprocess.run([cc_exe, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Wno-unused-function", "-Werror", "-Dmemalign(a,n)=malloc(n)",
                            "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(src), str(ROOT / "src/weapon.c"),
                            str(ROOT / "src/collision.c"), "-lm", "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(0, build.returncode, build.stderr)
            run = subprocess.run([str(exe), str(ROOT / "assets_build/a10/weapons.bin"), str(blobs["a10"]), str(ROOT / "assets_build/c20/weapons.bin"),
                                  str(blobs["c20"])], capture_output=True, text=True, cwd=tmp)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertTrue(run.stdout.rstrip().endswith("ok"), run.stdout)


    def test_a50_start_needs_the_maps_weapon_table_and_gets_raw_rounds(self):
        """The b2 bug: the table is reset to the built-in a10 pair on a map change, so a50's sniper / rifle tags missed until weapons.bin loaded. Built-in table first,
        then the map's weapons.bin: the sniper is 4/64 (above its pickup cap of 24) and the rifle 60/360."""
        cc_exe = shutil.which(os.environ.get("CC", "gcc"))
        if not cc_exe:
            self.skipTest("host gcc unavailable")
        if not (ROOT / "assets_build/a50/weapons.bin").is_file():
            self.skipTest("assets_build a50 not built: nothing checked")
        harness = r'''
#include <stdio.h>
#include "weapon.h"
static weapon_t weapon;
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %%d: %%s\n", __LINE__, #c); fails++; } } while (0)
int main(int argc, char **argv) {
    (void)argc;
    weapon_defs_reset();
    CHECK(weapon_kind_for_tag(2142) < 0 && weapon_kind_for_tag(925) < 0);     /* built-in table: a10 tags only */
    CHECK(weapon_defs_load_file(argv[1]) == 0);
    int sniper = weapon_kind_for_tag(2142), rifle = weapon_kind_for_tag(925);
    CHECK(sniper >= 0 && rifle >= 0);
    weapon_init(&weapon);
    weapon.slots[WPN_PISTOL].owned = 0; weapon.mag = weapon.reserve = 0;
    weapon.kind = (unsigned)sniper;
    CHECK(weapon_give_raw(&weapon, (unsigned)sniper, 4, 64) == 68);
    CHECK(weapon_give_raw(&weapon, (unsigned)rifle, 60, 360) == 420);
    CHECK(weapon.mag == 4 && weapon.reserve == 64);
    CHECK(weapon.slots[rifle].mag == 60 && weapon.slots[rifle].reserve == 360);
    CHECK(weapon_add_ammo(&weapon, (unsigned)sniper, 10) == 0);              /* a pickup still stops at the cap */
    printf(fails ? "a50 start: FAILED\n" : "a50 start: ok\n");
    return fails ? 1 : 0;
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            src, exe = tmp / "a50.c", tmp / "a50.exe"
            src.write_text(harness.replace("%%", "%"), encoding="utf8")
            build = subprocess.run([cc_exe, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)",
                            "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(src), str(ROOT / "src/weapon.c"),
                            str(ROOT / "src/collision.c"), "-lm", "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(0, build.returncode, build.stderr)
            run = subprocess.run([str(exe), str(ROOT / "assets_build/a50/weapons.bin")], capture_output=True, text=True, cwd=tmp)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertTrue(run.stdout.rstrip().endswith("ok"), run.stdout)

    def test_level_campaign_loads_weapons_bin_before_the_start_state(self):
        source = (ROOT / "src/level.c").read_text(encoding="utf8")
        begin = source.index("begin_map:")
        load = source.index('weapon_defs_load_file(map_file("weapons.bin"))', begin)
        self.assertLess(load, source.index("campaign_begin_state(difficulty)", begin))
        self.assertLess(source.index("map_data_load()", begin), load)
        self.assertIn("Start profile: weapon tag", source)   # a missed tag is logged, never a silent pistol

    def test_a10_has_no_gift_left_at_the_end_of_x20(self):
        """The equipment event (mission_shoot, after the x20 movie) is the only source of a10's pistol: a watched x20 and a skipped one (unarmed save) must reach it in the same state."""
        source = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertNotIn("MAP_A10 && scene==1", source)
        self.assertNotRegex(source, r"campaign_armed=1;\s*weapon_give\(&weapon,WPN_PISTOL,60\);\s*\}\s*if\(campaign_ack")


if __name__ == "__main__":
    unittest.main()
