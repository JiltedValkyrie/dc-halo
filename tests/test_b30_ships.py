"""b30 scripted ships, work item K2 (docs/archive/campaign/CAMPAIGN_RUNTIME.md "b30 ships").

* The module and the build: VEHICLES, the simulated types, the seat labels equal assets_build/b30/vehicles.json, the vehicle path objects equal what the compiled scripts play, and
  every plane chain of recorded_paths.B30_PLANE_CHAINS has its baked path in vehpaths.bin.
* The compiler: the skipped vehicle ops of K1 (102 nodes, 21 ops) are real now; what is left is not a ship op.
* The route: tests/b30_ship_route_test.c drives the compiled package with the REAL src/vehicle.c over the built vehicles.bin + vehpaths.bin. Nothing is written into assets_build.
Run: python -m unittest tests.test_b30_ships
"""
import json
import shutil
import subprocess
import sys
import tempfile
import struct
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import campaign_maps
import convert_campaign as cc
import recorded_paths as rp

B30 = ROOT / "assets_build/b30"
SOURCE = B30 / "campaign"
CC = shutil.which("gcc") or shutil.which("cc")
NEEDS = unittest.skipUnless((SOURCE / "inventory.json").is_file() and (SOURCE / "scripts.json").is_file() and (B30 / "tags.pak").is_file() and (B30 / "vehicles.bin").is_file()
                            and (B30 / "vehpaths.bin").is_file() and (B30 / "vehicles.json").is_file(), "assets_build/b30 not built (vehicles, vehicle-paths)")

NAMES = ("insertion_pelican_1", "insertion_pelican_2", "hog_pelican", "jeep", "extraction_pelican", "extraction_pelican_2", "lid_cship", "shafta_cship", "shafta_inv_cship", "downed_hog")
# the scripts that fly the ships and the (object, recording) pairs they play, from the decoded b30 scripts (hsc_census.py --map b30 --dump <script>)
SCRIPT_RECORDINGS = {
    "cutscene_insertion": {"insertion_pelican_1": (15, 18), "insertion_pelican_2": (16, 17)},
    "mission_beach_lz": {"hog_pelican": (28, 29)},
    "obj_shafta_goal": {"extraction_pelican": (19, 20), "extraction_pelican_2": (22,)},
    "flavor_lid_cship": {"lid_cship": (9,)},
    "flavor_shafta_inv_cship": {"shafta_inv_cship": (33,)},
    "flavor_shafta_entrance_cship": {"shafta_cship": (26, 27)},
}


MOVIE_RECORDINGS = (("extraction_pelican", 20), ("extraction_pelican_2", 22))   # played by the baked scene extraction_exit (campaign_maps/b30.py), not by the campaign VM


class ModuleTests(unittest.TestCase):
    def test_the_module_declares_the_ships(self):
        m = campaign_maps.load("b30")
        self.assertTrue(m.VEHICLES)
        self.assertEqual(("warthog", "pelican", "c_dropship"), tuple(m.SIMULATED_VEHICLES))
        self.assertEqual({"warthog", "pelican", "c_dropship"}, set(m.SEAT_LABELS))
        self.assertTrue(m.RECORDING_PLAY_ENDS_IN_HOVER and m.PELICAN_SQUAD_LOADS and m.CAMERA_RELATIVE_JUMP)
        # every ship flies while b30a is loaded (campaign_maps/b30.py "No SHIP_EXTRA_BSPS"): no ship mask names b30b
        self.assertFalse(getattr(m, "SHIP_EXTRA_BSPS", None))
        self.assertEqual(tuple(f"falling_box_{i}" for i in range(1, 8)) + tuple(f"beach_ghost_{i}" for i in range(1, 5)) + ("temp_pelican", "ghost_cship"), tuple(m.NEVER_CREATED_VEHICLES))   # 2026-10-30: the two never created ships (tests/test_vehicle_routes.py)

    def test_the_build_runs_the_vehicle_steps_in_order(self):
        import build_map
        steps = list(build_map.steps("b30"))
        for a, b in (("anims", "vehicles"), ("vehicles", "vehicle-audio"), ("vehicle-audio", "sfx"), ("campaign", "vehicle-paths"), ("vehicle-paths", "campaign-runtime")):
            self.assertLess(steps.index(a), steps.index(b), (a, b))
        self.assertTrue(build_map.has_vehicles("b30") and build_map.has_vehicle_paths("b30"))
        table = build_map.steps("b30")
        self.assertIn("--vehicle-lod", table["models"])
        self.assertIn("--vehicles", table["anims"])

    def test_the_plane_chains_name_the_objects_of_the_module(self):
        m = campaign_maps.load("b30")
        self.assertEqual(set(m.VEHICLE_PATH_OBJECTS), {key.split("#")[0] for key in rp.B30_PLANE_CHAINS})
        self.assertEqual(13, sum(len(steps) for _, _, steps in rp.B30_PLANE_CHAINS.values()))
        # one (object, recording) names one path
        pairs = [(key.split("#")[0], index) for key, (_, _, steps) in rp.B30_PLANE_CHAINS.items() for index, _ in steps]
        self.assertEqual(len(pairs), len(set(pairs)))
        # the chains the extraction scripts end in a hold (recording_play with no end action, RECORDING_PLAY_ENDS_IN_HOVER); the flavor and insertion ones delete the ship
        for key, (_, _, steps) in rp.B30_PLANE_CHAINS.items():
            modes = [mode for _, mode in steps]
            self.assertEqual("hover" if key.startswith("extraction_pelican") else "delete", modes[-1], key)

    def test_every_chain_is_baked_over_b30a(self):
        """OpenCE collides a ship with the structure BSP that is loaded, and every b30 script that flies a ship runs while b30a is loaded (the player crosses the bsp1,0 switch volume on the
        shaft A walkway before obj_shafta_goal goes on). An earlier pass baked the three shaft A ships over b30b, which has no collision under the pickup platform."""
        for key in rp.B30_PLANE_CHAINS:
            self.assertEqual("b30a", rp.b30_ground_bsp(B30, key, (0, 0, 0)), key)
        self.assertFalse(hasattr(rp, "B30_GROUND"))

    def test_a30_and_a50_chain_tables_are_untouched(self):
        self.assertEqual(17, len(rp.A30_PLANE_CHAINS))
        self.assertEqual(10, len(rp.A50_PLANE_CHAINS))


@NEEDS
class BuiltAssetsTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.vehicles = json.loads((B30 / "vehicles.json").read_text())
        cls.inv = json.loads((SOURCE / "inventory.json").read_text())
        cls.module = campaign_maps.load("b30")
        cls.index = {n["name"]: i for i, n in enumerate(cls.inv["object names"])}

    def test_seat_labels_equal_the_tags(self):
        labels = {t["path"].replace("\\", "/").split("/")[-1]: [s["label"] for s in self.vehicles["model"]["seats"][t["first_seat"]:t["first_seat"] + t["seat_count"]]]
                  for t in self.vehicles["model"]["types"]}
        for name, expected in self.module.SEAT_LABELS.items():
            self.assertEqual(list(expected), labels[name], name)

    def test_the_palette_and_placements(self):
        types = [t["path"].replace("\\", "/").split("/")[-1] for t in self.vehicles["model"]["types"]]
        self.assertEqual(["warthog", "banshee", "lifepod", "pelican", "c_dropship", "b30_falling_box", "ghost"], types)
        self.assertEqual(27, len(self.vehicles["model"]["placements"]))
        by_name = {self.inv["object names"][p["name_index"]]["name"]: p for p in self.vehicles["model"]["placements"] if p["name_index"] >= 0}
        for name in ("extraction_pelican", "extraction_pelican_2", "shafta_inv_cship", "insertion_pelican_1", "insertion_pelican_2", "hog_pelican", "lid_cship", "shafta_cship", "jeep"):
            self.assertEqual(1, by_name[name]["bsp_mask"], name)           # b30a only: no ship is made while b30b is loaded
        for i in range(1, 8):                                              # the falling boxes are never created: no BSP (not made, no model loaded)
            self.assertEqual(0xFFFF, by_name[f"falling_box_{i}"]["bsp_mask"], i)
        for i in range(1, 5):                                              # 9c G: the not-placed beach Ghosts likewise (no Ghost model on b30a)
            self.assertEqual(0xFFFF, by_name[f"beach_ghost_{i}"]["bsp_mask"], i)

    def test_vehpaths_holds_every_recording_the_scripts_play(self):
        paths = rp.unpack_paths((B30 / "vehpaths.bin").read_bytes())
        expected = {(self.index[obj], rec) for per in SCRIPT_RECORDINGS.values() for obj, recs in per.items() for rec in recs}
        self.assertEqual(13, len(expected))
        self.assertEqual(expected, set(paths))
        for key, blob in paths.items():
            pose = rp.decode_path(blob)
            self.assertGreater(len(pose), 100, key)

    def test_the_compiled_scripts_play_exactly_the_chains(self):
        report = {}
        cc.package(B30, None, self.module, dry_run=True, report=report)
        comp = report["compiler"]
        played = {}
        for i in comp.code:
            if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["vehicle"] and (int(i[3]) & 255) == cc.VEH_OPS["recording"]:
                played.setdefault(int(i[3]) >> 8, set()).add(int(i[2]))
        want = {}
        for per in SCRIPT_RECORDINGS.values():
            for obj, recs in per.items():
                want.setdefault(self.index[obj], set()).update(recs)
        for obj, rec in MOVIE_RECORDINGS:   # 2026-10-30: cutscene_extraction_exit is a baked scene (cinematic_vpaths.bin); the VM no longer plays its two recordings
            want[self.index[obj]].discard(rec)
            if not want[self.index[obj]]: del want[self.index[obj]]
        self.assertEqual(want, played)

    def test_the_skip_census_lost_every_ship_op(self):
        report = {}
        cc.package(B30, None, self.module, dry_run=True, report=report)
        ops = {row["op"] for row in report["audit"]["skipped"]}
        for op in ("vehicle_hover", "recording_play_and_delete", "recording_play_and_hover", "recording_time", "vehicle_test_seat_list", "unit_set_enterable_by_player", "ai_go_to_vehicle",
                   "ai_going_to_vehicle", "vehicle_unload", "camera_set_relative"):
            self.assertNotIn(op, ops, op)
        # object_teleport left: one (the extraction Pelican's own flag, obj_shafta_goal; its movie start is the scene's `precreated`); the falling boxes and dust are the baked extraction_exit scene's
        skipped = {(row["script"], row["op"]): row["count"] for row in report["audit"]["skipped"]}
        self.assertNotIn(("flavor_cutscene_ledge", "recording_play"), skipped)   # the ledge cutscene is a baked scene (2026-10-30)
        self.assertEqual(0, sum(row["count"] for row in report["audit"]["skipped"] if row["op"] == "object_teleport"))   # the extraction Pelican flag is inside the baked cutscene_extraction_exit now (SKIPPABLE_BODIES, 2026-10-30)
        self.assertEqual([], report["audit"]["gated_waits"])

    # ---- the BSP a ship flies in (campaign_maps/b30.py "No SHIP_EXTRA_BSPS"): b30a, never b30b ----

    def test_the_switch_volumes_return_the_player_to_b30a_before_the_entrance(self):
        """players.c :5072-5114: bsp0,1 (source 0 -> 1) and bsp1,0 (1 -> 0) sit on the shaft A walkway. obj_shafta_goal waits for vol:shaftA_entrance, which lies past bsp1,0."""
        names = [v["name"] for v in self.inv["trigger volumes"]]
        switches = {names[s["trigger volume"]]: (s["source"], s["destination"]) for s in self.inv["bsp switch trigger volumes"]}
        self.assertEqual({"bsp0,1": (0, 1), "bsp1,0": (1, 0)}, switches)
        box = {v["name"]: np.array(v["starting corner"]) for v in self.inv["trigger volumes"]}
        self.assertLess(np.linalg.norm((box["bsp1,0"] - box["shaftA_entrance"])[:2]), 15.0)
        self.assertGreater(box["shaftA_entrance"][2], box["bsp1,0"][2])        # the entrance is above the switch volume: up the walkway, then out

    def test_no_baked_pose_lies_inside_b30b(self):
        """No tick of the 13 recordings is inside b30b's bounding box (bsp_index.json): nothing about the ships needs b30b."""
        box = json.loads((B30 / "bsp/bsp_index.json").read_text())["b30b"]
        lo, hi = np.array(box["lo"]), np.array(box["hi"])
        total = 0
        for key, blob in rp.unpack_paths((B30 / "vehpaths.bin").read_bytes()).items():
            pos = np.array([np.asarray(p[0], dtype=float) for p in rp.decode_path(blob)])
            self.assertFalse(((pos >= lo) & (pos <= hi)).all(axis=1).any(), key)
            total += len(pos)
        self.assertGreater(total, 12000)

    @unittest.skipUnless(CC, "no host compiler")
    def test_b30b_has_no_floor_under_the_pickup_platform(self):
        """A vertical ray over the pickup platform (src/collision.c coll_trace) hits the platform at z 9.0 in b30a and nothing in b30b: nobody can stand there while b30b is loaded."""
        def floor(bsp, x, y):
            hit, fraction, normal = rp.PlaneProbe(B30 / "bsp" / f"{bsp}.dcc").down((x, y, 14.0), 12.0)     # a probe replaces the loaded collision BSP: one at a time
            return 14.0 - fraction * 12.0 if hit and normal[2] > 0.5 else None
        for x, y in ((30.0, -24.0), (33.0, -18.0), (28.0, -28.0), (32.0, -26.0)):
            f = floor("b30a", x, y)
            self.assertIsNotNone(f)
            self.assertAlmostEqual(9.0, f, delta=0.2)
            self.assertIsNone(floor("b30b", x, y), (x, y))

    @unittest.skipUnless(CC, "no host compiler")
    def test_the_extraction_pelican_hovers_in_reach_of_the_platform(self):
        """The hover end of rec 19 (held until the player takes p-riderlf): the Pelican hangs over the platform and the entry points of p-riderlf / p-riderrf (units.c unit_find_nearby_seat,
        VEHICLE_ENTER_DISTANCE 1.0 wu to the player's bounding sphere centre; level.c vehicle_body_centre puts it about 0.35 wu over the sole, HYPOTHESIS) are within reach of a player standing on it.
        The marker maths mirrors level.c vehicle_markers_setup (bind[node] * marker), vehicle.c vframe_of / seat_points_in and path_eval; it is not the C code."""
        vj = json.loads((B30 / "vehicles.json").read_text())["model"]
        ti = next(i for i, t in enumerate(vj["types"]) if t["path"].endswith("pelican"))
        ty = vj["types"][ti]
        com_local = np.array(vj["physics"][ti]["com"], dtype=float)
        pak = (B30 / "models.pak").read_bytes()
        blob = next(pak[o:o + n] for tag, o, n in (struct.unpack_from("<III", pak, 8 + 12 * i) for i in range(struct.unpack_from("<I", pak, 4)[0])) if tag == ty["model_tag"])
        offs = struct.unpack_from("<9I", blob, 36)

        def axes(q, t):   # anim.c anim_mat_from: the rows of the result are the images of x, y, z (forward, left, up)
            x, y, z, w = q
            k = 2.0 / np.sqrt(x * x + y * y + z * z + w * w)
            X, Y, Z = k * x, k * y, k * z
            return np.array([[1 - (y * Y + z * Z), x * Y - w * Z, x * Z + w * Y], [x * Y + w * Z, 1 - (x * X + z * Z), y * Z - w * X], [x * Z - w * Y, y * Z + w * X, 1 - (x * X + y * Y)]]), np.array(t, float)

        def mul(a, b):    # anim_mat_mul(a, b): b's axes and origin seen through a
            return np.array([r @ a[0] for r in b[0]]), a[1] + b[1] @ a[0]

        def bind(node):
            chain = []
            while 0 <= node < 64:
                chain.append(node)
                parent = struct.unpack_from("<h", blob, offs[0] + 44 * node)[0]
                node = parent if 0 <= parent < node else -1
            out = (np.eye(3), np.zeros(3))
            for c in reversed(chain):
                out = mul(out, axes(struct.unpack_from("<4f", blob, offs[0] + 44 * c + 20), struct.unpack_from("<3f", blob, offs[0] + 44 * c + 8)))
            return out

        index = {n["name"]: i for i, n in enumerate(self.inv["object names"])}
        pose = rp.decode_path(rp.unpack_paths((B30 / "vehpaths.bin").read_bytes())[(index["extraction_pelican"], 19)])[-1]
        com = np.array(pose[0], float)
        w, x, y, z = pose[1]
        fwd = np.array([1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)])
        up = np.array([2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)])
        frame = np.array([fwd, np.cross(up, fwd), up]).T
        origin = com - frame @ com_local
        probe = rp.PlaneProbe(B30 / "bsp/b30a.dcc")

        def floor(p):
            hit, fraction, normal = probe.down((p[0], p[1], p[2] + 1.5), 6.0)
            return p[2] + 1.5 - fraction * 6.0 if hit and normal[2] > 0.5 else None
        self.assertAlmostEqual(9.0, floor(com), delta=0.2)                         # over the platform, not past its edge (the b30b bake ended at 36.8 -20.5, 4 wu beyond it)
        self.assertLess(com[2] - floor(com), 3.0)
        seats = vj["seats"][ty["first_seat"]:ty["first_seat"] + ty["seat_count"]]
        for label in ("P-riderLF", "P-riderRF"):
            seat = next(s for s in seats if s["label"] == label)
            row = offs[3] + 68 * seat["marker_index"]
            node = struct.unpack_from("<h", blob, row + 32)[0]
            marker = mul(bind(node), axes(struct.unpack_from("<4f", blob, row + 36), struct.unpack_from("<3f", blob, row + 52)))
            entry = origin + frame @ (marker[1] + marker[0].T @ np.array(seat["enter_offset"], float))
            f = floor(entry)
            self.assertIsNotNone(f, label)
            self.assertLess(abs(entry[2] - (f + 0.35)), 0.95, f"{label}: entry {entry.round(2)} floor {f}")   # a standing player reaches it without a jump (horizontal offset to spare)

    def test_nothing_creates_the_falling_boxes(self):
        """The seven b30_falling_box vehicles are only object_teleport'ed (cutscene_extraction_exit); no compiled script creates one, so their placements have no BSP and no model is loaded."""
        report = {}
        cc.package(B30, None, self.module, dry_run=True, report=report)
        boxes = {self.index[f"falling_box_{i}"] for i in range(1, 8)} | {self.index[f"beach_ghost_{i}"] for i in range(1, 5)} | {self.index["temp_pelican"], self.index["ghost_cship"]}
        created = {int(i[2]) for i in report["compiler"].code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["object"]}
        self.assertEqual(set(), boxes & created)
        self.assertTrue(created)                                                  # the census does see object events
        vj = json.loads((B30 / "vehicles.json").read_text())
        self.assertEqual(13, vj["report"]["placements_never_created"])
        budget = vj["report"]["budget"]
        self.assertEqual(["0"], sorted(budget["vram_per_bsp"]))                    # only b30a holds a vehicle model now
        box_type = next(i for i, t in enumerate(vj["model"]["types"]) if t["path"].endswith("b30_falling_box"))
        live = {p["type"] for p in vj["model"]["placements"] if p["bsp_mask"] != 0xFFFF}
        self.assertNotIn(box_type, live)
        unique = {}
        for t in live:
            unique.update({int(k): v for k, v in budget["per_type"][t]["bitmaps"].items()})
        self.assertEqual(sum(unique.values()), budget["vram_per_bsp"]["0"])       # the box's 23 KB texture is not in the b30a budget

    def test_the_vehicle_loops_live_in_b30a_only(self):
        """The ships' loops were resident in b30b's sound area too while the masks named b30b; now one block, b30a."""
        report = json.loads((B30 / "vehicle_audio/vehicle_audio_report.json").read_text())
        self.assertEqual(["b30a"], report["blocks"][0]["bsps"])   # the ships' block
        # 1bc9f9f adds a second block, the machine loops (doors, klaxons, lifts): b30's reach b30a and b30b (they are not the ships' loops)
        # the Halo 2 Warthog horn (her ruling 2026-10-29, vehicle_audio.py) adds two blocks with NO area (vehh1, vehh0: the `in` and the `loop`, played on the horn
        # key from any area, never part of an area's residency), after the two area blocks
        self.assertEqual([["b30a"], ["b30a", "b30b"], [], []], [b["bsps"] for b in report["blocks"]])
        self.assertEqual(["vehl0", "vehl1", "vehh1", "vehh0"], [b["name"] for b in report["blocks"]])
        self.assertEqual({("b30a",), ("b30a", "b30b")}, {tuple(areas) for areas in report["wanted_loops"].values()})
        self.assertEqual(1, sum(1 for areas in report["wanted_loops"].values() if areas == ["b30a", "b30b"]))

    def test_the_vehicle_audio_bank_has_the_b30_loops(self):
        import vehicle_audio as va
        bank = va.unpack((B30 / "sfx/vehsfx.bin").read_bytes())
        vehicles = [t for t in bank["types"] if t["vehicle_type"] != 255]
        self.assertEqual(7, len(vehicles))
        self.assertEqual(8, sum(t["att_count"] for t in vehicles))
        # DCVF version 3 (1bc9f9f): the machine rows (vehicle_type 255) follow the vehicles: b30 has 5 of them with 6 loops, 14 in all
        machines = bank["types"][len(vehicles):]
        self.assertEqual([255] * 5, [t["vehicle_type"] for t in machines])
        self.assertEqual(6, sum(t["att_count"] for t in machines))
        self.assertEqual(14, len(bank["atts"]))

    def test_b30_anims_keep_the_actor_palette_graphs(self):
        """convert_anims --vehicles must not drop the jackal / hunter graphs the actor palette adds (work item of the actor palette)."""
        anims = json.loads((B30 / "anims.json").read_text())
        for unit in ("jackal", "hunter"):
            self.assertIn(f"graph characters\\{unit}\\{unit}", anims)
            self.assertIn(f"damage characters\\{unit}\\{unit}", anims)
        for ship in ("pelican", "c_dropship", "warthog"):
            self.assertIn(f"graph vehicles\\{ship}\\{ship}", anims)
            self.assertIn(f"vehicle vehicles\\{ship}\\{ship}", anims)


@NEEDS
@unittest.skipUnless(CC, "no host compiler")
class ShipRouteTests(unittest.TestCase):
    def test_the_compiled_b30_scripts_fly_their_ships(self):
        inv = json.loads((SOURCE / "inventory.json").read_text())
        index = {n["name"]: i for i, n in enumerate(inv["object names"])}
        with tempfile.TemporaryDirectory() as folder:
            report = {}
            cc.package(B30, None, campaign_maps.load("b30"), dry_run=True, report=report)
            package = Path(folder) / "b30.dccp"
            package.write_bytes(report["files"]["b30.dccp"])
            exe = Path(folder) / "b30_ship_route.exe"
            build = subprocess.run([CC, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-I", str(ROOT / "src"),
                                    "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/b30_ship_route_test.c"), str(ROOT / "src/campaign.c"), "-lm", "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe), str(package), str(B30 / "vehicles.bin"), str(B30 / "vehpaths.bin"), *[f"{n}={index[n]}" for n in NAMES]], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("b30 ship route: passed", run.stdout)
            self.assertIn("cutscene_insertion:", run.stdout)
            self.assertIn("game_won 1", run.stdout)


if __name__ == "__main__":
    unittest.main()
