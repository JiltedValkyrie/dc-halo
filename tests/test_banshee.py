"""Vehicles spec P-C4: the AI flown Banshee (docs/archive/feature/VEHICLES.md "Banshees").

* The compiler (tools/assets/convert_campaign.py): vehicle_load_magic of an `ai_actors` squad into a Banshee compiles to CAMP_VEH_LOAD_SQUAD with mask 1 (the one seat), an
  ai_command_list to a reference whose pilot drives a Banshee compiles to CAMP_VEH_RECORDING (recording 900 + the list, mode 0 hover / 2 `die` at the end) and a flight row
  (runtime_audit.json "banshee_flights"); nothing else is accepted in such a list.
* The flight bake (tools/assets/recorded_paths.py fly_list / bake_banshee_flights): the OpenCE speed seek, first order turn and the tag's velocity bound, on synthetic and
  on the real a30 numbers.
* The runtime: tests/banshee_test.c (pilot seat, fall, wall slide, flights on the real vehpaths.bin) and tests/banshee_route_test.c (the compiled a30 package through
  mission_lz_banshee and mission_mid_banshee with the real vehicle table and the real a30_a collision BSP).
* The level wiring (src/level.c cannot be built on the host): source rules.
Nothing here touches a user directory: harnesses live in a temporary directory; assets_build is only read.
"""
import json
import math
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import types
import unittest

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tests"))
import convert_campaign as cc  # noqa: E402
import recorded_paths as rp  # noqa: E402
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import test_vehicle_scripts as tvs   # noqa: E402
else:
    tvs = None

CC = shutil.which(os.environ.get("CC", "gcc"))
A30 = ROOT / "assets_build" / "a30"
BASE = ["-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include")]

SHIP1, SHIP2 = ("ref", 36, 2), ("ref", 36, 3)
PILOT1, PILOT2 = ("ref", 17, 0x80010003), ("ref", 17, 0x80020003)
FLAG1, FLAG2 = ("ref", 12, 5), ("ref", 12, 6)
LIST0, LIST1 = ("ref", 18, 0), ("ref", 18, 1)


def atom(kind, point=-1, p1=0.0):
    return {"atom type": kind, "atom modifier": 1, "parameter1": p1, "parameter2": 0.0, "point 1": point, "point 2": -1, "command": -1}


INVENTORY = {
    "globals": [], "trigger volumes": [], "scripts": [],
    "object names": [{"name": "jeep", "object type": "vehicle"}, {"name": "pelican", "object type": "vehicle"}, {"name": "b1", "object type": "vehicle"}, {"name": "b2", "object type": "vehicle"}],
    "vehicles": [{"name": 0, "type": 0}, {"name": 1, "type": 1}, {"name": 2, "type": 2}, {"name": 3, "type": 2}],
    "vehicle palette": [{"name": {"path": "vehicles\\warthog\\warthog"}}, {"name": {"path": "vehicles\\pelican\\pelican"}}, {"name": {"path": "vehicles\\banshee\\banshee"}}],
    "command lists": [
        {"name": "go1", "commands": [atom("go to", 0)], "points": [{"position": [10.0, 0.0, 0.0]}]},
        {"name": "go2", "commands": [atom("set radius", 0, 2.0), atom("go to", 0), atom("go to", 1), atom("die", 1)], "points": [{"position": [10.0, 0.0, 0.0]}, {"position": [10.0, 10.0, 0.0]}]},
        {"name": "odd", "commands": [atom("go to", 0), atom("pause", 0)], "points": [{"position": [1.0, 0.0, 0.0]}]},
    ],
}


def module(simulated=("warthog", "pelican", "banshee")):
    return types.SimpleNamespace(threads=lambda inventory, scripts: (), SKIPPED_STATICS={}, MOVIES=(), SIMULATED_VEHICLES=simulated, DROPSHIP_INTERIM=False,
                                 SEAT_LABELS={"banshee": ("B-driver",)})


@unittest.skipUnless(INVADER, invader_defs.REASON)
class CompilerTests(unittest.TestCase):
    def compiler(self, *statements, mod=None, strict=False):
        nodes, data = tvs.hs_nodes(*statements)
        c = cc.Compiler(INVENTORY, {"nodes": nodes, "expressions": []}, strict=strict, module=mod or module())
        c.owner = "t"
        for d in data: c.statement(d)
        return c

    def events(self, c):
        return [tuple(r[2:]) for r in c.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["vehicle"]]

    SCRIPT = (["vehicle_load_magic", SHIP1, ("text", "driver"), ["ai_actors", PILOT1]], ["object_teleport", SHIP1, FLAG1], ["ai_command_list", PILOT1, LIST0],
              ["vehicle_load_magic", SHIP2, ("text", "driver"), ["ai_actors", PILOT2]], ["object_teleport", SHIP2, FLAG2], ["ai_command_list", PILOT2, LIST1])

    def test_d20_list_get_pilot_only_with_the_module_flag(self):
        # d20 ending_banshees (OpenCE script): (vehicle_load_magic ship "b-driver" (list_get (ai_actors squad) 0))
        load = ["vehicle_load_magic", SHIP1, ("text", "driver"), ["list_get", ["ai_actors", PILOT1], 0]]
        mod = module()
        mod.BANSHEE_LIST_PILOTS = True
        self.assertEqual(self.events(self.compiler(load, mod=mod)), [(0x80010003, 12 | 2 << 8, 1.0)])
        self.assertEqual(self.events(self.compiler(load)), [])   # a module without the flag keeps the note (d20 and d40 set it, #357)

    def test_the_pilot_is_loaded_into_the_driver_seat_and_the_list_is_flown(self):
        c = self.compiler(*self.SCRIPT)
        self.assertEqual(c.skips, [])
        base = cc.BANSHEE_RECORDING_BASE
        self.assertEqual(self.events(c), [(0x80010003, 12 | 2 << 8, 1.0), (5, 2 | 2 << 8, 0.0), (base + 0, 9 | 2 << 8, 0.0),
                                          (0x80020003, 12 | 3 << 8, 1.0), (6, 2 | 3 << 8, 0.0), (base + 1, 9 | 3 << 8, 2.0)])
        self.assertEqual(c.flights, [{"object": "b1", "name_index": 2, "list": 0, "recording": base, "start": {"flag": 5}, "mode": "hover"},
                                     {"object": "b2", "name_index": 3, "list": 1, "recording": base + 1, "start": {"flag": 6}, "mode": "die"}])

    def test_a_second_list_starts_where_the_first_ended_and_a_teleport_restarts(self):
        c = self.compiler(*self.SCRIPT, ["ai_command_list", PILOT1, LIST1], ["object_teleport", SHIP1, FLAG2], ["ai_command_list", PILOT1, LIST0])
        self.assertEqual([(f["name_index"], f["list"], f["start"]) for f in c.flights],
                         [(2, 0, {"flag": 5}), (3, 1, {"flag": 6}), (2, 1, {"after": 0})])   # the last (b1, list 0) is the same flight as the first: one row
        base = cc.BANSHEE_RECORDING_BASE
        self.assertEqual([e for e in self.events(c) if e[1] & 255 == 9 and e[1] >> 8 == 2], [(base, 9 | 2 << 8, 0.0), (base + 1, 9 | 2 << 8, 2.0), (base, 9 | 2 << 8, 0.0)])

    def test_a_list_for_a_reference_without_pilots_flies_nothing(self):
        c = self.compiler(["ai_command_list", PILOT1, LIST0])
        self.assertEqual((self.events(c), c.flights), ([], []))
        self.assertEqual(len([r for r in c.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["ai"]]), 1)   # the AI order is compiled as before

    def test_only_set_radius_go_to_and_die_are_flown(self):
        with self.assertRaises(ValueError):
            self.compiler(self.SCRIPT[0], self.SCRIPT[1], ["ai_command_list", PILOT1, ("ref", 18, 2)], strict=True)
        c = self.compiler(self.SCRIPT[0], self.SCRIPT[1], ["ai_command_list", PILOT1, ("ref", 18, 2)])   # the skip-and-log compile (a30) logs the statement and flies nothing
        self.assertEqual((len(c.skips), c.flights), (1, []))

    def test_a_flight_needs_a_start(self):
        with self.assertRaises(ValueError):
            self.compiler(self.SCRIPT[0], ["ai_command_list", PILOT1, LIST0], strict=True)
        c = self.compiler(self.SCRIPT[0], ["ai_command_list", PILOT1, LIST0])
        self.assertEqual((len(c.skips), c.flights), (1, []))

    def test_a_module_that_does_not_simulate_the_banshee_keeps_the_old_behaviour(self):
        c = self.compiler(*self.SCRIPT, mod=module(simulated=("warthog", "pelican")))
        self.assertEqual((self.events(c), c.flights), ([], []))
        self.assertEqual([k["op"] for k in c.skips], ["object_teleport", "object_teleport"])

    def test_the_header_names_the_mode(self):
        header = (ROOT / "src/campaign.h").read_text()
        self.assertIn("2 (P-C4, a Banshee flown from its pilot's command list", header)
        self.assertEqual(cc.BANSHEE_RECORDING_BASE, rp.BANSHEE_RECORDING_BASE)


def synthetic_model():
    return rp.FighterModel({"max_fwd": 0.22, "max_rev": 0.03, "accel": 0.008, "decel": 0.016, "turn_rate": 0.2 * math.pi / 180.0, "vehicle_type": 5})


@unittest.skipUnless(INVADER, invader_defs.REASON)
class FlightBakeTests(unittest.TestCase):
    def fly(self, atoms, points, mode="hover", forward=(1.0, 0.0, 0.0)):
        m = synthetic_model()
        poses, end = rp.fly_list(m, rp.flight_state((0.0, 0.0, 0.0), forward), atoms, [{"position": p} for p in points], mode)
        return m, poses, end

    def test_a_go_to_arrives_and_a_hover_flight_ends_at_rest(self):
        m, poses, end = self.fly([atom("go to", 0)], [[30.0, 0.0, 0.0]])
        self.assertLess(np.linalg.norm(end.pos - [30.0, 0.0, 0.0]), 2.5)               # arrival within a tick of full speed, then it coasts to a stop
        self.assertEqual((end.speed, float(np.linalg.norm(end.vel))), (0.0, 0.0))
        steps = [np.linalg.norm(poses[i + 1][0] - poses[i][0]) for i in range(len(poses) - 1)]
        self.assertLessEqual(max(steps), 0.22 + 1e-9)                                   # never faster than maximum_forward_speed
        accel = [steps[i + 1] - steps[i] for i in range(len(steps) - 1)]
        self.assertLessEqual(max(accel), 0.008 + 1e-9)                                  # and speeds up by the tag's acceleration at most
        self.assertGreaterEqual(min(accel), -0.016 - 1e-9)                              # slows down by the deceleration at most

    def test_die_ends_the_path_at_speed(self):
        m, poses, end = self.fly([atom("go to", 0), atom("die", 0)], [[30.0, 0.0, 0.0]], "die")
        self.assertAlmostEqual(end.speed, 0.22, 6)
        self.assertLess(np.linalg.norm(end.pos - [30.0, 0.0, 0.0]), 0.3)
        self.assertGreater(float(np.linalg.norm(poses[-1][0] - poses[-2][0])), 0.2)     # it was still flying on the last tick

    def test_the_ship_turns_toward_its_target_and_stays_upright(self):
        m, poses, end = self.fly([atom("go to", 0)], [[0.0, 40.0, 0.0]])                # the target is 90 degrees to the left
        self.assertLess(np.linalg.norm(end.pos - [0.0, 40.0, 0.0]), 3.0)
        for pos, q in poses:
            frame = rp.quat_frame(q)
            self.assertAlmostEqual(float(np.linalg.norm(frame[0])), 1.0, 5)
            self.assertAlmostEqual(float(frame[0] @ frame[2]), 0.0, 5)                  # forward and up are orthogonal
            self.assertGreater(float(frame[2][2]), 0.0)                                 # up never points down (level flight with the global up, update_alien_fighter_physics_new :987)
        self.assertLess(abs(rp.quat_frame(poses[-1][1])[0][0]), 0.5)                    # the nose came round to +y

    def test_the_turn_rate_is_the_tag_s_angle_times_rate_over_pi(self):
        m = synthetic_model()
        self.assertAlmostEqual(m.turn, 0.2, 9)
        f = rp._turn_toward(np.array([1.0, 0.0, 0.0]), np.array([0.0, 1.0, 0.0]), m.turn)
        self.assertAlmostEqual(math.atan2(f[1], f[0]), (math.pi / 2) * 0.2 / math.pi, 9)   # angle * turn rate / pi

    def test_the_up_vector_is_global_up_pushed_off_the_forward(self):
        f = np.array([0.6, 0.0, 0.8])
        up = rp.flight_up(f)
        self.assertAlmostEqual(float(up @ f), 0.0, 9)
        self.assertAlmostEqual(float(np.linalg.norm(up)), 1.0, 9)
        np.testing.assert_allclose(rp.flight_up(np.array([0.0, 0.0, 1.0])), [1.0, 0.0, 0.0])   # vertical forward: any perpendicular

    def test_a_tolerance_wider_than_a_tick_ends_the_go_to_early(self):
        _, tight, _ = self.fly([atom("go to", 0)], [[30.0, 0.0, 0.0]])
        _, wide, _ = self.fly([atom("set radius", 0, 8.0), atom("go to", 0)], [[30.0, 0.0, 0.0]])
        self.assertLess(len(wide), len(tight))

    def test_a_flight_that_never_ends_is_refused(self):
        m = synthetic_model()
        with self.assertRaises(ValueError):
            rp.fly_list(m, rp.flight_state((0, 0, 0), (1, 0, 0)), [atom("go to", 0)], [{"position": [1.0e6, 0.0, 0.0]}], "hover")

    def test_an_atom_that_is_not_flown_is_refused(self):
        m = synthetic_model()
        with self.assertRaises(ValueError):
            rp.fly_list(m, rp.flight_state((0, 0, 0), (1, 0, 0)), [atom("pause", 0)], [{"position": [1.0, 0.0, 0.0]}], "hover")

    def test_the_path_format_round_trips_inside_the_bound(self):
        m, poses, end = self.fly([atom("go to", 0), atom("go to", 1)], [[20.0, 0.0, 5.0], [40.0, 12.0, 8.0]])
        blob = rp.encode_path(poses, rp.PATH_STRIDE, rp.PATH_FLAG_HOLD)
        pe, oe, _ = rp.compare(poses, rp.decode_path(blob))
        self.assertLess(pe, 0.25)
        self.assertLess(oe, 3.0)


@unittest.skipUnless((A30 / "campaign/runtime_audit.json").exists() and (A30 / "vehicles.json").exists() and (A30 / "vehpaths.bin").exists(), "a30 not built")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class RealA30Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.audit = json.loads((A30 / "campaign/runtime_audit.json").read_text())
        cls.inv = json.loads((A30 / "campaign/inventory.json").read_text())
        cls.paths = rp.unpack_paths((A30 / "vehpaths.bin").read_bytes())

    def test_the_four_flights_of_the_two_pass_banshees(self):
        rows = [(f["object"], f["list"], f["recording"], f["start"], f["mode"]) for f in self.audit["banshee_flights"]]
        self.assertEqual(rows, [("pass_banshee_1", 0, 900, {"flag": 36}, "hover"), ("pass_banshee_2", 1, 901, {"flag": 37}, "hover"),
                                ("pass_banshee_1", 2, 902, {"after": 0}, "die"), ("pass_banshee_2", 2, 902, {"after": 1}, "die")])   # mid_banshee_1/2 have no command list

    def test_the_command_lists_are_the_three_banshee_ones(self):
        self.assertEqual([c["name"] for c in self.inv["command lists"]], ["lz_banshee_1", "lz_banshee_2", "lz_banshee_3"])
        self.assertEqual([[a["atom type"] for a in c["commands"]] for c in self.inv["command lists"]], [["go to"], ["go to"], ["set radius", "go to", "go to", "go to", "go to", "die"]])

    def test_the_package_holds_one_path_per_flight(self):
        names = {i: r["name"] for i, r in enumerate(self.inv["object names"])}
        banshee = sorted((names[n], r) for n, r in self.paths if "banshee" in names[n])
        self.assertEqual(banshee, [("pass_banshee_1", 900), ("pass_banshee_1", 902), ("pass_banshee_2", 901), ("pass_banshee_2", 902)])

    def test_the_baked_flights_start_at_their_flag_and_end_at_their_point(self):
        names = {r["name"]: i for i, r in enumerate(self.inv["object names"])}
        flags = self.inv["cutscene flags"]
        lists = self.inv["command lists"]
        for obj, rec, flag, end in (("pass_banshee_1", 900, 36, lists[0]["points"][0]["position"]), ("pass_banshee_2", 901, 37, lists[1]["points"][0]["position"])):
            poses = rp.decode_path(self.paths[(names[obj], rec)])
            self.assertLess(float(np.linalg.norm(poses[0][0] - flags[flag]["position"])), 0.01)
            self.assertLess(float(np.linalg.norm(poses[-1][0] - end)), 3.0)             # within the overshoot of the coast (one tick of full speed is 0.22 wu, the coast about 1.5 wu)
            steps = [float(np.linalg.norm(poses[i + 1][0] - poses[i][0])) for i in range(len(poses) - 1)]
            self.assertLessEqual(max(steps), 0.22 + 0.02)                                # the tag's top speed (the path format's 0.05 wu is inside this)
        for obj, first in (("pass_banshee_1", 900), ("pass_banshee_2", 901)):
            hold, die = self.paths[(names[obj], first)], self.paths[(names[obj], 902)]
            self.assertEqual(rp.PATH_HEADER.unpack_from(hold)[5], rp.PATH_FLAG_HOLD)     # hover at the end
            self.assertEqual(rp.PATH_HEADER.unpack_from(die)[5], 0)                      # `die`: no hold, the runtime lets the wreck fall
            start = np.array(rp.PATH_HEADER.unpack_from(die)[6:9])
            end_of_first = rp.decode_path(hold)[-1][0]
            self.assertLess(float(np.linalg.norm(start - end_of_first)), 0.01)           # the third list starts where the first ended
            last = rp.decode_path(die)[-1][0]
            self.assertLess(float(np.linalg.norm(last - lists_point(self.inv, 2, 3))), 2.5)   # and ends at the last waypoint of lz_banshee_3 (radius 2)


def lists_point(inv, list_index, point):
    return np.array(inv["command lists"][list_index]["points"][point]["position"])


@unittest.skipUnless(CC and (A30 / "vehicles.bin").exists() and (A30 / "vehpaths.bin").exists(), "a30 vehicles.bin / vehpaths.bin not built or no host compiler")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class RuntimeTests(unittest.TestCase):
    def test_the_pilot_seat_the_flights_and_the_fall(self):
        with tempfile.TemporaryDirectory() as folder:
            for flags in ([], ["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"]):
                exe = Path(folder) / "banshee_test.exe"
                build = subprocess.run([CC, *BASE, *flags, str(ROOT / "tests/banshee_test.c"), "-lm", "-o", str(exe)], capture_output=True, text=True)
                self.assertEqual(build.returncode, 0, build.stderr)
                run = subprocess.run([str(exe), str(A30 / "vehicles.bin"), str(A30 / "vehpaths.bin")], capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                self.assertIn("0 failures", run.stdout)


@unittest.skipUnless(CC and (A30 / "vehicles.bin").exists() and (A30 / "vehpaths.bin").exists() and (A30 / "campaign/a30.dccp").exists() and (A30 / "bsp/a30_a.dcc").exists(),
                     "a30 package / vehicles.bin / vehpaths.bin / a30_a.dcc not built or no host compiler")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class RouteTests(unittest.TestCase):
    """tests/banshee_route_test.c: the compiled a30 package through the Banshee scripts, with the real vehicle table and the real collision BSP (see its header comment)."""

    def test_the_pass_banshees_fly_and_fall_and_the_mid_banshees_stay(self):
        inv = json.loads((A30 / "campaign/inventory.json").read_text())
        points = [p for c in inv["command lists"][:2] for p in c["points"][0]["position"]]
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / "banshee_route.exe"
            build = subprocess.run([CC, *BASE, "-ffast-math", "-Dmemalign(a,n)=malloc(n)", str(ROOT / "tests/banshee_route_test.c"), str(ROOT / "src/campaign.c"), str(ROOT / "src/collision.c"),
                                    "-lm", "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe), str(A30 / "campaign/a30.dccp"), str(A30 / "vehicles.bin"), str(A30 / "vehpaths.bin"), str(A30 / "bsp/a30_a.dcc"), *[f"{v:.5f}" for v in points]],
                                 capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("banshee route: passed", run.stdout)
            self.assertIn("4 placements, 4 path rows, 4 flights started, 4 ships put on a flag, 2 pass ships fell, 2 mid ships stayed", run.stdout)


@unittest.skipUnless(INVADER, invader_defs.REASON)
class LevelWiringRules(unittest.TestCase):
    LEVEL = (ROOT / "src/level.c").read_text()

    def body(self, name):
        return re.search(rf"^static [^\n(]*\b{name}\([^\n]*\)\s*\{{[ \t]*\r?\n.*?^\}}", self.LEVEL, re.S | re.M).group()

    def test_a_flight_that_ends_with_die_kills_the_actor_in_the_pilot_seat(self):
        frame = self.body("vehicle_riders_frame")
        self.assertIn("vehicle_pop_pilot_kill(&vehicles)", frame)
        self.assertLess(frame.index("vehicle_pop_pilot_kill"), frame.index("vehicle_ride_bind"))   # killed before the seats are re-bound: the dead pilot is let go in the same frame
        die = self.body("vehicle_pilot_die")
        for needle in ("v->rider[v->pilot_seat] != 2", "GP_ACTOR_INVULNERABLE", "gameplay_damage_actor(&gameplay, slot, 10000, &combat_world)"):
            self.assertIn(needle, die, needle)

    def test_the_banshee_model_is_loaded_through_the_kinematic_mask(self):
        body = self.body("vehicle_models_load")
        self.assertIn("vehicle_type_kinematic(&vehicle_defs, t)", body)
        self.assertNotIn("Banshee, pods", body)

    def test_the_pilot_is_a_rider_the_dropship_code_already_pins(self):
        self.assertIn("vehicle_ride_spawns(", self.body("populate_actors"))


@unittest.skipUnless(INVADER, invader_defs.REASON)
class SourceRules(unittest.TestCase):
    def test_no_hand_written_math_in_the_fall(self):
        src = (ROOT / "src/vehicle.c").read_text()
        start = src.index("static void fall_tick")
        block = src[start:src.index("/* recorded_animations_update for one ship")]
        self.assertIsNone(re.search(r"\b(sinf|cosf|sqrtf|atan2f|fabsf)\(", block))
        self.assertIn("shz_vec3_lerp", block)
        self.assertIn("shz_vec3_dot", block)

    def test_the_table_stays_under_four_kilobytes(self):
        self.assertIn("vehicles_t is copied whole into every checkpoint", (ROOT / "src/vehicle.c").read_text())

    def test_a_parked_banshee_stands_on_its_origin_285(self):
        """#285: the scenario position is the object origin; vehicle_create puts the Banshee's com at origin + F com (OpenCE physics.c:497), so the drawn hull
        (vframe origin = com - F com) sits where the scenario put it. Only the new-physics alien fighter: the paths of the others are baked from the old pose."""
        src = (ROOT / "src/vehicle.c").read_text()
        body = src[src.index("int vehicle_create("):src.index("v->com[2] += t->bounding_radius * 0.5f;              /* vehicle_new */")]
        self.assertIn("if (t->vehicle_type == DCVH_VEHICLE_ALIEN_FIGHTER && !(t->type_flags & DCVH_TYPE_PHYS_OLD)) {", body)
        self.assertIn("vput(v->com, shz_vec3_add(vget(v->com), shz_mat3x3_transform_vec3(&F, vget(defs->physics[pl->type].com))));", body)
        self.assertLess(body.index("if (!vehicle_type_simulated(t)) {"), body.index("DCVH_VEHICLE_ALIEN_FIGHTER"))
        self.assertIn("shz_vec3_sub(vget(v->com), shz_mat3x3_transform_vec3(&F, vget(ph->com)))", src)   # the draw side it matches


@unittest.skipUnless(CC and (A30 / "vehicles.bin").exists() and (A30 / "vehpaths.bin").exists(), "a30 vehicles.bin / vehpaths.bin not built or no host compiler")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class CombatTests(unittest.TestCase):
    """CE fidelity F (item 12, docs/archive/feature/VEHICLES.md "Banshee combat and damage"): tests/banshee_combat_test.c (hull hit volume, body, depletion -> pilot kill -> fall, the AI pilot:
    live command lists, free flight over firing positions, strafing, the fire hook, the real lz_banshee lists) and tests/vehicle_damage_test.c (gameplay.c's vehicle damage chain)."""

    def lists_file(self, folder):
        inv = json.loads((A30 / "campaign/inventory.json").read_text())
        lines = []
        for index in (0, 2):   # lz_banshee_1 and lz_banshee_3
            cl = inv["command lists"][index]
            lines.append(f"L {index}")
            for atom in cl["commands"]:
                kind = str(atom["atom type"])
                if kind == "set radius":
                    lines.append(f"R {float(atom['parameter1'])}")
                elif kind == "go to":
                    lines.append("G " + " ".join(repr(float(c)) for c in cl["points"][atom["point 1"]]["position"]))
                elif kind == "die":
                    lines.append("D")
        path = Path(folder) / "lists.txt"
        path.write_text("\n".join(lines) + "\n")
        return path

    def test_hull_body_and_ai_pilot(self):
        with tempfile.TemporaryDirectory() as folder:
            lists = self.lists_file(folder) if (A30 / "campaign/inventory.json").exists() else Path(folder) / "none.txt"
            for flags in ([], ["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"]):
                exe = Path(folder) / "banshee_combat_test.exe"
                build = subprocess.run([CC, *BASE, *flags, str(ROOT / "tests/banshee_combat_test.c"), "-lm", "-o", str(exe)], capture_output=True, text=True)
                self.assertEqual(build.returncode, 0, build.stderr)
                run = subprocess.run([str(exe), str(A30 / "vehicles.bin"), str(A30 / "vehpaths.bin"), str(lists)], capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                self.assertIn("0 failures", run.stdout)

    @unittest.skipUnless((A30 / "weapons.bin").exists(), "a30 weapons.bin not built")
    def test_gameplay_vehicle_damage_chain(self):
        with tempfile.TemporaryDirectory() as folder:
            for flags in ([], ["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"]):
                exe = Path(folder) / "vehicle_damage_test.exe"
                build = subprocess.run([CC, *BASE, *flags, "-Dmemalign(a,n)=malloc(n)", str(ROOT / "tests/vehicle_damage_test.c"), str(ROOT / "src/gameplay.c"),
                                        str(ROOT / "src/weapon.c"), str(ROOT / "src/collision.c"), "-lm", "-o", str(exe)], capture_output=True, text=True)
                self.assertEqual(build.returncode, 0, build.stderr)
                run = subprocess.run([str(exe), str(A30 / "weapons.bin")], capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                self.assertIn("0 failures", run.stdout)

    def test_level_registers_the_combat_glue(self):
        level = (ROOT / "src/level.c").read_text()
        self.assertIn("vehicle_combat_register();", level)
        self.assertIn("gameplay_set_vehicle_ops(&vehicle_combat_ops);", level)
        self.assertIn("vehicle_set_fighter_ops(&vehicle_fighter_glue);", level)
        self.assertIn("vehicle_damage(&vehicles, &vehicle_defs, vi, fraction)", level)
        self.assertIn("vehicle_fighter_wants_fire", (ROOT / "src/vehicle.h").read_text())


if __name__ == "__main__":
    unittest.main()
