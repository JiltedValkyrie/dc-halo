"""Zanzibar's vehicles (#52): a Halo 2 map hosted in bloodgulch gets its own vehicles table, vehicles_zanzibar.bin, instead of Blood Gulch's spots on Zanzibar's geometry.

export_vehicles_h2.py reads the host's vehicles.bin back (export_vehicles.unpack, byte exact with pack), replaces the placements by the Halo 2 map's vehicle spawns swapped onto the host's
types (Scholar 2026-11-07: rocket Warthog if the host has it else the chain gun, the Warthog, three Ghosts, turrets dropped) and packs it. map_mp_t vehicles names the file, level.c
mp_vehicles_file loads it in a match (NULL: the folder's vehicles.bin, every CE map as before)."""
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
BS = chr(92)


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class Wiring(unittest.TestCase):
    def test_table_and_steps(self):
        import export_vehicles_h2 as ev2
        import mp_maps
        sw = ev2.H2_VEHICLE_SWAP
        self.assertEqual(sw[BS.join(("multiplayer", "single_vehicles", "h_turret_ap"))], None)   # turrets dropped
        self.assertEqual(sw[BS.join(("multiplayer", "single_vehicles", "ghost"))], (BS.join(("vehicles", "ghost", "ghost_mp")),))
        rocket, chain = sw[BS.join(("multiplayer", "single_vehicles", "warthog_gauss"))]
        self.assertEqual((rocket, chain), (BS.join(("vehicles", "rwarthog", "rwarthog")), BS.join(("vehicles", "warthog", "warthog"))))   # rocket if present, else chain
        self.assertEqual(mp_maps.MP_H2_VEHICLES, ("zanzibar", "burial_mounds"))
        cmd = mp_maps.mp_step_commands("bloodgulch")["vehicles-zanzibar"]
        self.assertEqual(cmd[1:], ["zanzibar", "assets_build/bloodgulch/vehicles.bin", "assets_build/bloodgulch/vehicles_zanzibar.bin"])
        self.assertNotIn("vehicles-zanzibar", mp_maps.mp_step_commands("hangemhigh"))
        self.assertIn("*(f\"vehicles_{h2}.bin\" for h2 in mp_maps.MP_H2_VEHICLES)", read("tools/assets/build_map.py"))   # staged with the map
        import verify_build_inputs as v
        self.assertEqual(v.MP_H2_VEHICLES, mp_maps.MP_H2_VEHICLES)

    def test_game_type_rides_the_flags(self):
        self.assertIn('"flags": types[0] << 8', read("tools/assets/export_vehicles_h2.py"))
        self.assertIn("static inline int mp_vehicle_game_type_ok(unsigned flags, int type) {", read("src/mp_vehicles.h"))
        self.assertIn("if (!mp_vehicle_game_type_ok(vehicle_defs.placements[pi].flags, mp_live ? mp_mode_start_type(mp_live->game.v.mode) : MP_GT_SLAYER)) continue;   /* #185 */",
                      read("src/level.c"))

    def test_source_pins(self):
        self.assertIn("const char *vehicles;", read("src/map_mp.h"))
        self.assertIn('"mpnav_zanzibar.bin", "vehicles_zanzibar.bin" }', read("src/map.c"))
        level = read("src/level.c")
        self.assertIn("vehicle_defs_load(VEHICLES_FILE(),map_file(\"vehicle_preview.flag\"),map_file(\"vehpaths.bin\"));", level)
        self.assertIn('#define VEHICLES_FILE() (mp_mode ? mp_vehicles_file() : map_file("vehicles.bin"))', level)
        self.assertIn("#define VEHICLES_FILE() map_file(\"vehicles.bin\")", level)   # the campaign build: the same file as before
        body = level[level.index("static const char *mp_vehicles_file(void) {"):][:260]
        self.assertIn('map_file(mm && mm->vehicles ? mm->vehicles : "vehicles.bin")', body)

    def test_the_match_start_loads_the_match_table(self):
        """#170 (her b8 Zanzibar match: 'MP vehicles: set 0, 8 of 8 placements (warthog 2, ghost 4, scorpion 2)', Blood Gulch's table): level_multiplayer_run loaded
        map_file("vehicles.bin") (the host folder's) before the BSP load, and the sound check asked the same file. Both go through mp_vehicles_file; no MP site names the folder file."""
        level = read("src/level.c")
        run = level[level.index("static int level_multiplayer_run("):]
        run = run[:run.index("\n}\n")]
        self.assertIn("vehicle_defs_load(mp_vehicles_file(), NULL, NULL);", run)
        self.assertNotIn('vehicle_defs_load(map_file("vehicles.bin")', run)
        present = level[level.index("static int mp_level_vehicles_present(void) {"):][:200]
        self.assertIn("fopen(mp_vehicles_file(), \"rb\")", present)
        # the folder file by name only in the VEHICLES_FILE macros and FIREFIGHT's host load (firefight_vehicles_load: not a match)
        self.assertEqual(level.count('map_file("vehicles.bin")'), 3)

    def test_a_disc_without_the_file_is_refused(self):
        import verify_build_inputs as v
        with tempfile.TemporaryDirectory() as tmp:
            disc = Path(tmp)
            files = ["bloodgulch/mpgame.bin", "bloodgulch/mpgame_zanzibar.bin", "bloodgulch/mpnav_zanzibar.bin"] + [f"bloodgulch/bsp/zanzibar{s}" for s in v.MP_HOSTED_BSP_FILES]
            for f in files:
                (disc / f).parent.mkdir(parents=True, exist_ok=True)
                (disc / f).write_bytes(b"DCPL" + bytes(4) if f.endswith(".pl") else b"x")
            bad, _ = v.check(disc, disc / "assets_build", ROOT)
            self.assertTrue(any("bloodgulch hosts zanzibar" in b and "vehicles_zanzibar.bin" in b for b in bad), bad)
            (disc / "bloodgulch" / "vehicles_zanzibar.bin").write_bytes(b"x")
            bad, _ = v.check(disc, disc / "assets_build", ROOT)
            self.assertFalse([b for b in bad if "bloodgulch hosts zanzibar" in b], bad)


class RealData(unittest.TestCase):
    def setUp(self):
        self.host = ROOT / "assets_build/bloodgulch/vehicles.bin"
        if not self.host.exists():
            self.skipTest("bloodgulch not built")
        try:
            import h2map
            self.h2map = h2map
            self.path = h2map.require_maps("zanzibar.map")["zanzibar.map"]
        except BaseException:
            self.skipTest("needs the Halo 2 zanzibar.map")

    def test_zanzibar_places_a_hog_a_hog_and_three_ghosts(self):
        import export_vehicles as ev
        import export_vehicles_h2 as ev2
        blob = self.host.read_bytes()
        self.assertEqual(ev.pack(ev.unpack(blob)), blob)   # the round trip is byte exact: the type, physics and seat tables below are the host's untouched
        with self.h2map.H2Map(self.path) as m:
            out, report = ev2.from_h2(m, blob)
        self.assertEqual(len(report), 5)   # 7 spawns, 2 turrets dropped
        old, new = ev.unpack(blob), ev.unpack(out)
        self.assertEqual({k: new[k] for k in ("types", "physics", "points", "seats")}, {k: old[k] for k in ("types", "physics", "points", "seats")})
        names = [new["types"][p["type"]]["path"].rsplit(BS, 1)[-1] for p in new["placements"]]
        self.assertEqual(sorted(names), ["ghost_mp"] * 3 + ["warthog"] * 2)   # bloodgulch has no rocket Warthog: the chain gun twice
        self.assertTrue(all(p["bsp_mask"] == 1 for p in new["placements"]))
        self.assertEqual([p["flags"] >> 8 for p in new["placements"]], [12, 13, 12, 1, 13])   # #185: gauss hog, hog, ghost, CTF ghost, ghost (H2 game type[0])
        self.assertTrue(all(p["flags"] & 0xff == 0 for p in new["placements"]))
        self.assertEqual([p["block_index"] for p in new["placements"]], [0, 1, 2, 3, 4])


if __name__ == "__main__":
    unittest.main()
