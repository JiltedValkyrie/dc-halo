"""Vehicles spec P-C5: the lifepod_entry placements and the in-level cutscene path (docs/VEHICLES.md "Lifepods and the a30 opening").

* The compiler: recording_play / _and_delete of a lifepod_entry compile to CAMP_VEH_RECORDING (mode 0 hold / 1 delete), camera_set_relative to CAMP_VEH_CAMERA (arg the
  camera point, the vehicle named in the aux), a transition other than 0 and a non-simulated object are skipped and logged; recording_play of a ship stays refused.
* The real a30: cutscene_intro is compiled (no longer a skipped static), the pods' ops are real, what stays skipped is the pilot attach, the custom animations, the Chief.
* The bake (tools/assets/recorded_paths.py pod_model / simulate_pod / bake_a30_pods): the seat power ramp of units.c unit_update, the unpowered tail, the five a30 paths.
* The host cinematic test tests/pod_route_test.c: the compiled package through the opening and mission_first with the real vehicle table: all five pods fly.
* The level wiring (src/level.c cannot be built on the host): source rules.
Nothing here touches a user directory: harnesses live in a temporary directory; assets_build is only read.
"""
import json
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
import campaign_maps  # noqa: E402
import convert_campaign as cc  # noqa: E402
import recorded_paths as rp  # noqa: E402
import test_vehicle_scripts as tvs  # noqa: E402

CC = shutil.which(os.environ.get("CC", "gcc"))
A30 = ROOT / "assets_build" / "a30"
POD, SHIP, CAMERA = ("ref", 36, 0), ("ref", 36, 1), ("ref", 13, 3)
FLAG = ("ref", 12, 5)
INVENTORY = {
    "globals": [], "trigger volumes": [], "scripts": [], "cutscene camera points": [{}, {}, {}, {}],
    "object names": [{"name": "pod", "object type": "vehicle"}, {"name": "ship", "object type": "vehicle"}, {"name": "chief", "object type": "biped"}],
    "vehicles": [{"name": 0, "type": 0}, {"name": 1, "type": 1}],
    "vehicle palette": [{"name": {"path": "vehicles\\lifepod_entry\\lifepod_entry"}}, {"name": {"path": "vehicles\\c_dropship\\c_dropship"}}],
}


def module(simulated=("lifepod_entry", "c_dropship")):
    return types.SimpleNamespace(threads=lambda inventory, scripts: (), SKIPPED_STATICS={}, MOVIES=(), SIMULATED_VEHICLES=simulated, DROPSHIP_INTERIM=False, SEAT_LABELS={})


class CompilerTests(unittest.TestCase):
    def compiler(self, *statements, mod=None):
        nodes, data = tvs.hs_nodes(*statements)
        c = cc.Compiler(INVENTORY, {"nodes": nodes, "expressions": []}, strict=False, module=mod or module())
        c.owner = "t"
        for d in data: c.statement(d)
        return c

    def events(self, c):
        return [tuple(r[2:]) for r in c.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["vehicle"]]

    def test_the_pods_recordings_are_real(self):
        c = self.compiler(["object_teleport", POD, FLAG], ["recording_play", POD, ("ref", 15, 54)], ["recording_play_and_delete", POD, ("ref", 15, 9)])
        self.assertEqual(c.skips, [])
        ev = self.events(c)
        self.assertEqual([e[1] & 255 for e in ev], [2, 9, 9])
        self.assertEqual([(e[0], e[2]) for e in ev if e[1] & 255 == 9], [(54, 0.0), (9, 1.0)])      # recording_play holds the last pose, play_and_delete deletes
        self.assertTrue(all(e[1] >> 8 == 0 for e in ev))                                               # all name the pod

    def test_recording_play_of_a_ship_is_still_refused(self):
        c = self.compiler(["recording_play", SHIP, ("ref", 15, 21)])
        self.assertEqual([k["op"] for k in c.skips], ["recording_play"])
        self.assertEqual(self.events(c), [])

    def test_camera_set_relative_compiles_to_the_vehicle_camera_op(self):
        c = self.compiler(["camera_set_relative", CAMERA, 0, POD])
        self.assertEqual(c.skips, [])
        self.assertEqual(self.events(c), [(3, 14 | 0 << 8, 0.0)])                                      # arg the camera point, op 14, the pod's object name, no transition
        self.assertEqual(cc.VEH_OPS["camera"], 14)

    def test_a_transition_or_an_unsimulated_object_is_skipped(self):
        c = self.compiler(["camera_set_relative", CAMERA, 30, POD])
        self.assertEqual([k["op"] for k in c.skips], ["camera_set_relative"])
        self.assertEqual(self.events(c), [])
        c = self.compiler(["camera_set_relative", CAMERA, 0, POD], mod=module(simulated=("c_dropship",)))
        self.assertEqual([k["op"] for k in c.skips], ["camera_set_relative"])
        c = self.compiler(["camera_set_relative", ("ref", 13, 9), 0, POD])                              # a camera point the scenario does not have
        self.assertEqual([k["op"] for k in c.skips], ["camera_set_relative"])

    def test_the_header_names_the_op(self):
        header = (ROOT / "src/campaign.h").read_text()
        self.assertIn("CAMP_VEH_CAMERA = 14", header)
        self.assertIn("op!=CAMP_VEH_CAMERA", (ROOT / "src/campaign.c").read_text())


@unittest.skipUnless((A30 / "campaign/inventory.json").exists(), "a30 campaign data not built")
class RealA30Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.module = campaign_maps.load("a30")
        cls.report = {}
        cc.package(A30, None, cls.module, dry_run=True, report=cls.report)
        cls.comp = cls.report["compiler"]
        cls.inv = json.loads((A30 / "campaign/inventory.json").read_text())

    def test_the_module_plays_cutscene_intro_and_skips_cutscene_bridge(self):
        self.assertEqual({"cutscene_bridge"}, set(self.module.SKIPPED_STATICS))
        self.assertIn("lifepod_entry", self.module.SIMULATED_VEHICLES)
        self.assertEqual(("lifeboat_1", "lifeboat_2", "lifeboat_3", "intro_pod", "intro_pod_2"), tuple(self.module.VEHICLE_PATH_OBJECTS[-5:]))
        self.assertEqual(set(self.module.VEHICLE_PATH_OBJECTS[-5:]), set(rp.A30_POD_CHAINS))

    def test_what_cutscene_intro_still_skips(self):
        names = {i: o["name"] for i, o in enumerate(self.inv["object names"])}
        mine = [k for k in self.comp.skips if k["script"] == "mission_a30"]
        self.assertEqual({"ai_allegiance", "objects_attach", "custom_animation", "objects_detach", "unit_enter_vehicle", "cinematic_set_near_clip_distance",
                          "camera_set_first_person", "recording_play"}, {k["op"] for k in mine})
        self.assertEqual(11, len(mine))                                   # ai_allegiance + 2 attaches + 3 animations + detach + the Chief's seat, near clip, first person, recording
        for k in self.comp.skips:                                          # nothing about a pod is skipped
            for n in ("lifeboat", "intro_pod"):
                self.assertNotIn(n, json.dumps(k))
        del names

    def test_every_pod_is_teleported_and_plays_exactly_one_recording(self):
        names = {o["name"]: i for i, o in enumerate(self.inv["object names"])}
        events = [r for r in self.comp.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["vehicle"]]
        for name, (path, flag, recording, mode, tail) in rp.A30_POD_CHAINS.items():
            mine = [r for r in events if r[3] >> 8 == names[name]]
            ops = sorted(r[3] & 255 for r in mine)
            self.assertIn(2, ops, name)                                    # teleport
            plays = [r for r in mine if r[3] & 255 == 9]
            self.assertEqual([(recording, 1.0 if mode == "delete" else 0.0)], [(r[2], r[4]) for r in plays], name)
        camera = [r for r in events if r[3] & 255 == 14]
        self.assertEqual([names["intro_pod"]], [r[3] >> 8 for r in camera])


def controls(throttle, facing=(1.0, 0.0, 0.0), flags=0):
    c = rp.Controls()
    c.state, c.aiming_speed, c.flags, c.weapon, c.throttle, c.facing, c.aiming, c.looking = 0, 0, flags, 0, (throttle, 0.0), facing, facing, facing
    return c


@unittest.skipUnless((A30 / "vehicles.json").exists(), "a30 vehicles.json not built")
class BakeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.vj = json.loads((A30 / "vehicles.json").read_text())["model"]
        cls.index = next(i for i, t in enumerate(cls.vj["types"]) if t["path"].endswith("lifepod_entry"))
        cls.type = cls.vj["types"][cls.index]
        cls.model = rp.pod_model(cls.vj, cls.index)

    def start(self, z=500.0):
        return rp.pose_state((0.0, 0.0, z), (1.0, 0.0, 0.0), np.float64)

    def test_the_plane_model_still_refuses_the_pods_powered_points(self):
        with self.assertRaises(ValueError): rp.plane_model(self.vj, self.index)
        self.assertEqual(2, len(self.model.powered))
        self.assertTrue(all(int(p["flags"]) & 64 for p in self.model.powered))                      # both rows are antigrav (flag bit 6)
        self.assertEqual((2.0, 1.0), (self.type["powered_seat_up"], self.type["powered_seat_down"]))

    def test_seat_power_ramps_up_two_seconds_and_down_one(self):
        """units.c :6082 / :6097: +1 / (powerup * 30) a tick while controlled, -1 / (powerdown * 30) after."""
        s = self.start()
        c = [controls(1.0)] * 70
        poses, s = rp.simulate_pod(self.model, c[:30], s, 2.0, 1.0, 0, np.float64)
        self.assertAlmostEqual(0.5, float(s.seat), places=6)
        poses, s = rp.simulate_pod(self.model, c[:30], s, 2.0, 1.0, 0, np.float64)
        self.assertAlmostEqual(1.0, float(s.seat), places=6)
        poses, s = rp.simulate_pod(self.model, c[:5], s, 2.0, 1.0, 0, np.float64)
        self.assertEqual(1.0, float(s.seat))                                                         # stays at 1
        poses, s = rp.simulate_pod(self.model, c[:1], s, 2.0, 1.0, 15, np.float64)
        self.assertAlmostEqual(0.5, float(s.seat), places=6)                                         # 15 uncontrolled ticks: half
        poses, s = rp.simulate_pod(self.model, c[:1], s, 2.0, 1.0, 20, np.float64)
        self.assertEqual(0.0, float(s.seat))

    def test_the_tail_is_an_unpowered_fall(self):
        s = self.start()
        poses, s = rp.simulate_pod(self.model, [controls(1.0)] * 90, s, 2.0, 1.0, 0, np.float64)
        tail, s = rp.simulate_pod(self.model, [controls(1.0)] * 1, s, 2.0, 1.0, 400, np.float64)
        self.assertEqual(0.0, float(s.seat))
        z = [p[0][2] for p in tail]
        self.assertLess(z[-1], z[40] - 20.0)                                                         # with no power left the pod sinks: gravity, no lift to speak of
        self.assertLess(z[-1] - z[-2], z[40] - z[41])                                                # and falls faster and faster
        self.assertLess(z[-1] - z[-2], -0.2)

    def test_a_powered_pod_cruises_and_gravity_alone_does_not(self):
        """lift = |speed / max| * mass * g * 1.05 and the thrust toward the throttle speed: it flies forward and holds its height far better than a fall."""
        s = self.start()
        poses, s = rp.simulate_pod(self.model, [controls(1.0)] * 300, s, 2.0, 1.0, 0, np.float64)
        end = poses[-1][0]
        self.assertGreater(end[0], 100.0)                                                            # went forward along +x
        self.assertLess(abs(end[1]), 5.0)
        fall = self.start()
        poses_fall, _ = rp.simulate_pod(self.model, [controls(0.0)] * 300, fall, 2.0, 1.0, 0, np.float64)
        self.assertLess(poses_fall[-1][0][2], end[2])

    def test_float32_and_float64_agree(self):
        c = [controls(1.0, (1.0, 0.0, 0.0))] * 50 + [controls(1.0, (0.8, 0.6, 0.0))] * 100
        a, _ = rp.simulate_pod(self.model, c, rp.pose_state((0, 0, 300), (1, 0, 0), np.float32), 2.0, 1.0, 30, np.float32)
        b, _ = rp.simulate_pod(self.model, c, rp.pose_state((0, 0, 300), (1, 0, 0), np.float64), 2.0, 1.0, 30, np.float64)
        pe, oe, _ = rp.compare(a, b)
        self.assertLess(pe, 0.5)
        self.assertLess(oe, 5.0)

    def test_the_antigrav_probe_pushes_up_near_the_ground_and_not_far_from_it(self):
        """physics.c :2050: a powered point within (radius + antigrav height) of a surface pushes along the plane normal; a ray that hits nothing pushes nothing."""
        s = self.start(10.0)
        s.seat = np.float64(1.0)
        s2 = s.copy()
        hits = []
        def floor_at(z0):
            def down(p, length):
                hits.append(length)
                t = (p[2] - z0) / length
                return (0.0 <= t <= 1.0, t if 0.0 <= t <= 1.0 else 1.0, np.array([0.0, 0.0, 1.0]))
            return down
        zero = np.zeros(3)
        rp._physics_update_old(self.model, s, zero, zero, np.float64, rp.math.sin, rp.math.cos, None, floor_at(9.0))     # floor 1 wu under the pod: inside the probe
        rp._physics_update_old(self.model, s2, zero, zero, np.float64, rp.math.sin, rp.math.cos, None, floor_at(-100.0))   # nothing within the probe
        self.assertGreater(s.vel[2], s2.vel[2])                                                       # the antigrav lifted the first one
        self.assertAlmostEqual(-rp.GRAVITY * 1.0 + 0.0, float(s2.vel[2]), delta=1e-4)                  # the second one only felt gravity (air friction is zero at rest)
        self.assertEqual({round(self.model.p_radius[i] + self.model.powered[self.model.p_powered[i]]["height"], 4) for i in range(len(self.model.p_radius)) if self.model.p_powered[i] >= 0},
                         {round(h, 4) for h in hits})

    @unittest.skipUnless((A30 / "campaign/inventory.json").exists() and (A30 / "bsp/a30_a.dcc").exists(), "a30 package not built")
    def test_the_five_free_flight_paths_start_at_their_flags_and_round_trip(self):
        baked = rp.bake_a30_pods(A30, ground=False)
        self.assertEqual({(n, spec[2]) for n, spec in rp.A30_POD_CHAINS.items()}, set(baked))
        import halotags as ht
        flags = ht.load_map("a30").find("scnr")[0].node["cutscene flags"]
        for (name, recording), (blob, poses) in baked.items():
            path, flag, _, mode, tail = rp.A30_POD_CHAINS[name]
            fl = flags[flag]
            self.assertLess(float(np.abs(poses[0][0] - np.array(fl["position"])).max()), 2.0, name)     # the first pose is one tick from the flag
            ref = rp.decode_path(blob)
            pe, oe, _ = rp.compare(poses, ref)
            self.assertLess(pe, 0.25, name)
            self.assertLess(oe, 3.0, name)
            head = rp.PATH_HEADER.unpack_from(blob, 0)
            self.assertEqual(head[3], len(poses), name)                                                 # ticks = the recording + the tail
            self.assertEqual(bool(head[5] & rp.PATH_FLAG_HOLD), mode == "play", name)

    @unittest.skipUnless(CC and (A30 / "vehpaths.bin").exists() and (A30 / "campaign/inventory.json").exists() and (A30 / "bsp/a30_a.dcc").exists(), "no host compiler or a30 not built")
    def test_the_packed_file_holds_the_ground_bake_of_the_pods(self):
        inventory = json.loads((A30 / "campaign/inventory.json").read_text())
        index = {row["name"]: i for i, row in enumerate(inventory["object names"])}
        packed = rp.unpack_paths((A30 / "vehpaths.bin").read_bytes())
        baked = rp.bake_a30_pods(A30, ground=True)                                                      # the probe DLL lives in the shared temp folder (a loaded DLL cannot be deleted on Windows)
        self.assertEqual(5, len(baked))
        for (name, recording), (blob, _) in baked.items():
            self.assertEqual(blob, packed[(index[name], recording)], name)                            # the file on disk is this bake (run recorded_paths.py --map a30 --pack)


@unittest.skipUnless(CC and (A30 / "vehicles.bin").exists() and (A30 / "vehpaths.bin").exists() and (A30 / "campaign/a30.dccp").exists(),
                     "a30 package / vehicles.bin / vehpaths.bin not built or no host compiler")
class PodRouteTests(unittest.TestCase):
    """tests/pod_route_test.c: the compiled a30 package through the opening and mission_first, with the real vehicle table (see its header comment)."""

    def test_all_five_pods_fly_their_recording(self):
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / "pod_route.exe"
            build = subprocess.run([CC, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"),
                                    "-I", str(ROOT / "third_party/sh4zam/include"), str(ROOT / "tests/pod_route_test.c"), str(ROOT / "src/campaign.c"), "-lm", "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe), str(A30 / "campaign/a30.dccp"), str(A30 / "vehicles.bin"), str(A30 / "vehpaths.bin")], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("pod route: passed", run.stdout)
            self.assertEqual(3, len(re.findall(r"^lifeboat\s+\d+: flag [678], recording (?:8|9|10),", run.stdout, re.M)), run.stdout)
            self.assertEqual(2, len(re.findall(r"^intro pod\s+\d+: flag (?:11|52), recording (?:54|61),", run.stdout, re.M)), run.stdout)
            self.assertIn("cutscene_intro: pod 1 recording", run.stdout)


class LevelWiringRules(unittest.TestCase):
    LEVEL = (ROOT / "src/level.c").read_text()

    def body(self, name):
        return re.search(rf"^static [^\n(]*\b{name}\([^\n]*\)\s*\{{[ \t]*\r?\n.*?^\}}", self.LEVEL, re.S | re.M).group()

    def test_the_camera_op_reaches_the_relative_camera(self):
        self.assertIn("if (op == CAMP_VEH_CAMERA) { script_camera_set_relative(e->arg, name); return; }", self.body("vehicle_script_event"))

    def test_the_relative_pose_follows_the_vehicle_by_name(self):
        body = self.body("script_camera_set_relative")
        self.assertIn("script_camera_set(index,0.0f);", body)                                        # the orientation and field of view of the point, no transition
        self.assertIn("scam.rel_name=name+1u;", body)
        follow = self.body("script_camera_follow")
        self.assertIn("vehicle_slot_of_name(scam.rel_name-1u)", follow)                               # by object name: a recycled slot does not capture the camera
        self.assertIn("focus[0]+scam.rel_off[0]", follow)   # the bounding sphere centre plus the point's offset (P-C6)
        self.assertIn("if(vi<0) return;", follow)                                                    # the object is gone: the camera stays
        self.assertTrue(self.body("render").lstrip().splitlines()[1].strip().startswith("script_camera_follow();"))

    def test_an_absolute_camera_set_ends_a_relative_one(self):
        self.assertIn("scam.rel_name=0;", self.body("script_camera_set"))

    def test_the_pods_are_loaded_through_the_kinematic_mask(self):
        self.assertIn("vehicle_type_kinematic(&vehicle_defs, t)", self.body("vehicle_models_load"))


if __name__ == "__main__":
    unittest.main()
