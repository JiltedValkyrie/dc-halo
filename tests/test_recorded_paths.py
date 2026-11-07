"""Recorded unit controls (cutscene/recorded_animation_playback.c) decoded, and the biped's root motion under them."""
import json
import math
from pathlib import Path
import shutil
import struct
import sys
import unittest

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import recorded_paths as rp  # noqa: E402


def stream(events, facing_yaw=0.0):
    """A version 4 stream (unit control data version 4): the initial control, the three direction controllers, the events."""
    head = struct.pack("<BBHHH", 3, 0, 0, 0xffff, 0) + struct.pack("<2f", 0.0, 0.0)
    for _ in range(3):
        head += struct.pack("<3f", math.cos(facing_yaw), math.sin(facing_yaw), 0.0)
    head += struct.pack("<I2H", 0, 0, 0xffff)                 # the fields of control data versions 1 to 3
    controllers = struct.pack("<6h", *(int(round(facing_yaw / rp.ANGLE)), 0) * 3)
    return head + controllers + b"".join(events)


def event(kind, delta, data=b""):
    if delta == 0: header = bytes([kind << 2 | 0])
    elif delta == 1: header = bytes([kind << 2 | 1])
    elif delta < 256: header = bytes([kind << 2 | 2, delta])
    else: header = bytes([kind << 2 | 3]) + struct.pack("<H", delta)
    return header + data


class DecodeTests(unittest.TestCase):
    def test_throttle_and_facing_events_apply_when_due(self):
        s = stream([event(6, 3, struct.pack("<2f", 1.0, 0.0)),                  # tick 3: throttle forward
                    event(7 + 1, 5, struct.pack("<2b", 10, 0)),                 # 5 ticks later: facing yaw +10 units
                    event(1, 4)])                                               # the end, 4 ticks after that
        controls, finished = rp.decode(s, 4, 13)
        self.assertEqual(len(controls), 13)
        self.assertEqual([c.throttle[0] for c in controls[:5]], [0.0, 0.0, 0.0, 1.0, 1.0])
        self.assertAlmostEqual(math.atan2(controls[7].facing[1], controls[7].facing[0]), 0.0, places=6)
        self.assertAlmostEqual(math.atan2(controls[8].facing[1], controls[8].facing[0]), 10 * rp.ANGLE, places=6)
        self.assertEqual(finished, 12)

    def test_aiming_copies_facing_when_both_move(self):
        s = stream([event(7 + 3, 0, struct.pack("<2b", 20, 5)), event(1, 1)])
        controls, _ = rp.decode(s, 4, 2)
        self.assertEqual(controls[0].aiming, controls[0].facing)
        self.assertNotAlmostEqual(controls[0].facing[2], 0.0)

    def test_damaged_stream_is_refused(self):
        with self.assertRaises(ValueError): rp.decode(stream([event(6, 1, b"\x00")]), 4, 5)         # truncated throttle
        with self.assertRaises(ValueError): rp.decode(stream([event(30, 0)]), 4, 5)                # an event the table lacks
        with self.assertRaises(ValueError): rp.decode(b"\0" * 20, 4, 5)

    def test_every_a10_recording_ends_with_its_declared_length(self):
        assets = ROOT / "assets_build/a10"
        if not (assets / "tags.pak").exists(): self.skipTest("converted assets unavailable")
        from inspect_campaign import load_scenario
        scenario, _, _ = load_scenario(assets)
        rows = scenario["recorded animations"]
        self.assertEqual(len(rows), 99)
        for row in rows:
            controls, finished = rp.decode(row["recorded animation event stream"].bytes(), row["unit control data version"], row["length of animation"])
            self.assertEqual((len(controls), finished), (row["length of animation"], row["length of animation"] - 1), row["name"])


class SimulationTests(unittest.TestCase):
    clips = {
        "alert pistol idle": rp.Clip("alert pistol idle", 10, 0, [(0.0, 0.0, 0.0)] * 10),
        "alert pistol move-front": rp.Clip("alert pistol move-front", 4, 0, [(0.02, 0.0, 0.0)] * 4),
        "alert pistol turn-left": rp.Clip("alert pistol turn-left", 3, 0, [(0.0, 0.0, 0.5)] * 3),
        "alert pistol turn-right": rp.Clip("alert pistol turn-right", 3, 0, [(0.0, 0.0, -0.5)] * 3),
        "stand pistol idle": rp.Clip("stand pistol idle", 10, 0, [(0.0, 0.0, 0.0)] * 10),
    }

    @staticmethod
    def controls(count, throttle=(0.0, 0.0), yaw=0.0, flags=rp.CONTROL_FORCE_ALERT):
        out = []
        for _ in range(count):
            c = rp.Controls()
            c.state, c.aiming_speed, c.flags, c.weapon = 3, 0, flags, 0
            c.throttle, c.facing = throttle, (math.cos(yaw), math.sin(yaw), 0.0)
            c.aiming = c.looking = c.facing
            out.append(c)
        return out

    def run_sim(self, controls, yaw=0.0):
        return rp.simulate_biped(controls, 0.0, 0.0, yaw, self.clips, "pistol", 5.2359877, 0.0)

    def test_walking_moves_by_the_clip_root_motion_one_tick_after_the_throttle(self):
        path = self.run_sim(self.controls(10, throttle=(1.0, 0.0)))
        self.assertEqual(path[0][3], "alert pistol idle")      # the state only changes at the end of the tick the throttle arrives
        self.assertAlmostEqual(path[1][0], 0.0)
        self.assertEqual(path[1][3], "alert pistol move-front")
        self.assertAlmostEqual(path[9][0], 0.02 * 8, places=6)  # moved on ticks 2 to 9
        self.assertEqual([p[4] for p in path[1:7]], [0, 1, 2, 3, 0, 1])   # the loop wraps to the loop frame

    def test_the_body_follows_the_facing_at_the_turning_speed_while_moving(self):
        path = self.run_sim(self.controls(30, throttle=(1.0, 0.0), yaw=math.pi / 2))
        # 300 degrees a second = 0.1745 rad a tick: 90 degrees in 9 ticks of movement, then it holds
        yaws = [p[2] for p in path]
        self.assertAlmostEqual(yaws[0], 0.0)                      # standing on the first tick: the move state starts after it
        self.assertAlmostEqual(yaws[1], 5.2359877 / 30, places=5)
        self.assertAlmostEqual(yaws[3] - yaws[2], 5.2359877 / 30, places=5)
        self.assertAlmostEqual(yaws[-1], math.pi / 2, places=5)
        self.assertGreater(path[-1][1], 0.1)                     # and the path bends toward +y

    def test_standing_turns_only_past_the_threshold_with_the_turn_clip(self):
        near = self.run_sim(self.controls(20, yaw=math.radians(80)))
        self.assertTrue(all(p[3] == "alert pistol idle" or p[3] == "stand pistol idle" for p in near))
        far = self.run_sim(self.controls(20, yaw=math.radians(170)))
        self.assertIn("alert pistol turn-left", {p[3] for p in far})
        self.assertGreater(far[-1][2], math.radians(100))

    def test_a_custom_animation_holds_the_recording_until_its_last_frame(self):
        """x10_crew_salute_1/_2: stand_salute, then recording_play at once. units.c:8054 keeps the unit in the user animation until its last
        frame (units.c:10492); the held ticks neither walk nor turn (bipeds.c:3417, :3511) and move by the user clip's own root motion only."""
        free = self.run_sim(self.controls(20, throttle=(1.0, 0.0), yaw=math.radians(60)))
        salute = rp.Clip("stand_salute", 8, 0, [(0.0, 0.0, 0.0)] * 6 + [(0.01, 0.0, 0.0)] * 2)   # held 5 = 8 - 1 - 2: frames 2..6
        held = rp.simulate_biped(self.controls(20, throttle=(1.0, 0.0), yaw=math.radians(60)), 0.0, 0.0, 0.0, self.clips, "pistol", 5.2359877, 0.0,
                                 held=5, user=salute, user_frame=2)
        self.assertEqual(len(held), 20)
        self.assertTrue(all(p[2] == 0.0 and p[3] == "alert pistol idle" and p[4] == 0 for p in held[:5]))   # no turn, no walk
        self.assertAlmostEqual(held[5][0], 0.01)                           # the salute's frame 6 (2 + 4) moved it
        self.assertEqual(held[5][3], "alert pistol move-front")            # the throttle's state, at once when the clip ends
        self.assertEqual(held[5][4], 0)
        self.assertAlmostEqual(math.hypot(held[6][0] - held[5][0], held[6][1] - held[5][1]), 0.02, places=6)   # walking (and turning) now
        self.assertGreater(free[5][0], 0.05)                                # unheld, it has walked by then
        self.assertEqual(rp.simulate_biped(self.controls(6), 0.0, 0.0, 0.0, self.clips, "pistol", 5.2, 0.0, held=3)[3][3], "alert pistol idle")

    def test_a_unit_without_the_clips_is_not_simulated(self):
        self.assertIsNone(rp.simulate_biped(self.controls(3), 0, 0, 0, {}, "pistol", 5.2, 0.0))

    def test_permutation_only_clips_are_found_like_src_anim_c(self):
        """The captain's graph has 'stand unarmed idle%1' and 'alert unarmed idle%1/%2', no plain names: find_clip takes the permutation
        (src/anim.c find_name_or_permutation: exact first, '%0' preferred, else the first), and the path names the real clip."""
        clips = {n.replace("pistol", "unarmed") + suffix: rp.Clip(n.replace("pistol", "unarmed") + suffix, c.frames, c.loop, c.rows)
                 for n, c in self.clips.items() for suffix in (("%1", "%2") if "idle" in n else ("",))}
        self.assertIs(rp.find_clip(clips, "alert unarmed idle"), clips["alert unarmed idle%1"])
        self.assertIs(rp.find_clip(clips, "alert unarmed move-front"), clips["alert unarmed move-front"])
        self.assertIsNone(rp.find_clip(clips, "alert unarmed move-back"))
        clips["alert unarmed idle%0"] = rp.Clip("alert unarmed idle%0", 10, 0, [(0.0, 0.0, 0.0)] * 10)
        self.assertEqual(rp.find_clip(clips, "alert unarmed idle").name, "alert unarmed idle%0")
        path = rp.simulate_biped(self.controls(10, throttle=(1.0, 0.0)), 0.0, 0.0, 0.0, clips, "unarmed", 5.2359877, 0.0)
        self.assertEqual((path[0][3], path[1][3]), ("alert unarmed idle%0", "alert unarmed move-front"))
        self.assertAlmostEqual(path[9][0], 0.02 * 8, places=6)


class BakedPathTests(unittest.TestCase):
    def test_the_baked_paths_are_walkable(self):
        path = ROOT / "assets_build/a10/campaign/cinematic_paths.bin"
        if not path.exists(): self.skipTest("converted cinematic assets unavailable")
        data = path.read_bytes()
        magic, version, count = struct.unpack_from("<4sII", data)
        self.assertEqual((magic, version), (b"DCRP", 1))
        self.assertGreater(count, 20)
        offset = 12
        for _ in range(count):
            samples, clips = struct.unpack_from("<2I", data, offset); offset += 8
            names = [data[offset + 48 * k:offset + 48 * (k + 1)].split(b"\0")[0].decode() for k in range(clips)]; offset += 48 * clips
            rows = [struct.unpack_from("<3h2B", data, offset + 8 * k) for k in range(samples)]; offset += 8 * samples
            self.assertTrue(all(r[3] < clips for r in rows))
            self.assertTrue(all("idle" in n or "move" in n or "turn" in n for n in names), names)
            speed = max(math.hypot(rows[k + 1][0] - rows[k][0], rows[k + 1][1] - rows[k][1]) / 1024 for k in range(samples - 1))
            self.assertLess(speed, 0.2)                          # the fastest clip is about 0.09 wu a tick
        self.assertEqual(offset, len(data))

    def test_keyes_walks_are_replayed(self):
        """x10 keyes_x10 (object 206): all four recordings get a DCRP path (permutation-aware idle lookup), keyes_walk_1 covers ~3.59 wu and
        keyes_walk_2 ~2.45 wu, the walk on from the 2496 teleport is its own path, and no Keyes recording is left unreplayed."""
        campaign = ROOT / "assets_build/a10/campaign"
        if not (campaign / "cinematics_report.json").exists(): self.skipTest("converted cinematic assets unavailable")
        report = json.loads((campaign / "cinematics_report.json").read_text(encoding="utf-8"))
        self.assertFalse([r for r in report["recordings_not_replayed"] if r.startswith("keyes_x10")], report["recordings_not_replayed"])
        data = (campaign / "cinematic_paths.bin").read_bytes()
        paths, offset = [], 12
        for _ in range(struct.unpack_from("<I", data, 8)[0]):
            samples, clips = struct.unpack_from("<2I", data, offset); offset += 8
            names = [data[offset + 48 * k:offset + 48 * (k + 1)].split(b"\0")[0].decode() for k in range(clips)]; offset += 48 * clips
            rows = [struct.unpack_from("<3h2B", data, offset + 8 * k) for k in range(samples)]; offset += 8 * samples
            paths.append((names, rows))
        timeline = (campaign / "cinematics.bin").read_bytes()
        first, count = struct.unpack_from("<2I", timeline, 24)
        base = 24 + 16 * struct.unpack_from("<I", timeline, 8)[0]   # the rows follow the header and the scene table (a10 has 4 scenes since the x20 handover, not 3)
        keyes = [struct.unpack_from("<4I", timeline, base + i * 48) for i in range(first, first + count)]
        keyes = [(tick, aux) for tick, op, arg, aux in keyes if op == 19 and arg == 206]
        # 2496 / 3061 before camera_set ran in whole seconds (camera_scripting.c:283): the 200 tick transition at 2296 that x10 sleeps on takes 180
        self.assertEqual([tick for tick, _ in keyes], [1305, 1706, 2236, 2476, 3041])
        walked = {tick: math.hypot(paths[p][1][-1][0], paths[p][1][-1][1]) / 1024 for tick, p in keyes}
        self.assertAlmostEqual(walked[1706], 3.59, delta=0.05)   # keyes_walk_1
        self.assertAlmostEqual(walked[2236], 2.445, delta=0.05)  # keyes_walk_2 (its end; the teleport at 2476 cuts it short)
        self.assertEqual(len(paths[dict(keyes)[2476]][1]), 56)   # the 56 ticks of keyes_walk_2 left after the teleport (36 before the 20 tick earlier camera), from the flag
        self.assertTrue(all("unarmed idle%" in n or "move" in n or "turn" in n for _, p in keyes for n in paths[p][0]))


def plane_controls(count, throttle=0.0, yaw=0.0, pitch=0.0, flags=0):
    out = []
    for _ in range(count):
        c = rp.Controls()
        c.state, c.aiming_speed, c.flags, c.weapon = 0, 0, flags, 0
        c.throttle = (throttle, 0.0)
        c.facing = (math.cos(yaw) * math.cos(pitch), math.sin(yaw) * math.cos(pitch), math.sin(pitch))
        c.aiming = c.looking = c.facing
        out.append(c)
    return out


def small_plane():
    """A Pelican-shaped model with four mass points (vehicles.json layout); only the solver's own fields matter."""
    vtype = {"max_fwd": 0.5, "max_rev": 0.1, "accel": 0.03, "decel": 0.01, "vehicle_flags": 4}
    physics = {"mass": 10000.0, "moment_scale": 0.3, "radius": 4.0, "gravity_scale": 1.0, "air_friction": 0.02, "com": (0.0, 0.0, 0.0),
               "ground_friction": 0.2, "ground_depth": 0.2, "ground_damp": 0.05}
    points = [{"powered_index": -1, "mass": 2500.0, "radius": 0.8, "position": p, "forward": (1.0, 0.0, 0.0), "up": (0.0, 0.0, 1.0),
               "friction_type": 0, "friction_par": 1.0, "friction_perp": 1.0}
              for p in ((3.0, 0.0, 0.0), (-3.0, 0.0, 0.0), (0.0, 2.0, 0.0), (0.0, -2.0, 0.0))]
    return rp.PlaneModel(vtype, physics, points)


class PlaneSolverTests(unittest.TestCase):
    """update_human_plane_physics / physics_update_old ported (vehicles spec P-C1): behaviour of the free flight solver."""
    m = small_plane()

    def start(self, yaw=0.0, dtype=np.float32):
        return rp.pose_state((0.0, 0.0, 50.0), rp.euler_vector(yaw, 0.0), dtype)

    def test_idle_hover_settles_where_the_lift_meets_gravity(self):
        # hover ramps to 0.75 (factor of a vehicle that is not crouching or jumping) at 0.05 a tick; lift = hover * 1.3 * g
        s = self.start()
        rp.simulate_plane(self.m, plane_controls(400), s)
        self.assertAlmostEqual(float(s.hover), 0.75, places=5)
        self.assertLess(abs(float(s.vel[2])), 0.02)                  # 0.975 g of lift against 1 g settles to a slow sink
        self.assertLess(float(np.linalg.norm(s.vel[:2])), 1e-4)      # nothing pushes it sideways

    def test_the_throttle_ramps_the_speed_variable_to_the_maximum_and_the_body_follows(self):
        s = self.start()
        rp.simulate_plane(self.m, plane_controls(300, throttle=1.0), s)
        self.assertAlmostEqual(float(s.speed), 0.5, places=6)        # physics_variable_speed_update: capped at the maximum forward speed
        self.assertGreater(float(s.vel[0]), 0.3)
        self.assertLess(abs(float(s.vel[1])), 0.01)

    def test_a_recorded_facing_turns_the_body_toward_it(self):
        s = self.start()
        rp.simulate_plane(self.m, plane_controls(300, yaw=math.pi / 2), s)
        self.assertGreater(float(s.fwd[1]), math.cos(math.radians(10)))      # now facing +y, within 10 degrees
        self.assertAlmostEqual(float(s.fwd @ s.up), 0.0, places=4)           # the frame stays orthonormal

    def test_the_crouch_and_jump_bits_change_the_hover_target(self):
        for flags, hover in ((0, 0.75), (rp.CONTROL_CROUCH, 0.25), (rp.CONTROL_JUMP, 1.0)):
            s = self.start()
            rp.simulate_plane(self.m, plane_controls(40, flags=flags), s)
            self.assertAlmostEqual(float(s.hover), hover, places=5, msg=str(flags))

    def test_vehicle_hover_freezes_the_pose_and_keeps_the_velocity(self):
        s = self.start()
        poses, s = rp.simulate_plane(self.m, plane_controls(100, throttle=1.0), s, freeze_at=60)
        self.assertEqual(poses[59][0].tolist(), poses[99][0].tolist())
        self.assertGreater(float(s.vel[0]), 0.1)                     # the velocity is kept for the next recording
        before = s.copy()
        rp.hold(self.m, s, plane_controls(1)[0], 200)
        self.assertEqual(s.pos.tolist(), before.pos.tolist())
        self.assertEqual(s.vel.tolist(), before.vel.tolist())
        self.assertFalse(s.frozen)

    def test_float64_and_float32_runs_agree_to_a_hundredth_of_a_unit(self):
        a, _ = rp.simulate_plane(self.m, plane_controls(500, throttle=0.6, yaw=1.0), self.start())
        b, _ = rp.simulate_plane(self.m, plane_controls(500, throttle=0.6, yaw=1.0), self.start(dtype=np.float64), np.float64)
        pe, oe, _ = rp.compare(a, b)
        self.assertLess(pe, 0.01)
        self.assertLess(oe, 0.05)

    def test_the_sh4_trig_stand_in_changes_the_run_by_less_than_a_tenth_of_a_unit(self):
        a, _ = rp.simulate_plane(self.m, plane_controls(500, throttle=0.6, yaw=1.0), self.start())
        b, _ = rp.simulate_plane(self.m, plane_controls(500, throttle=0.6, yaw=1.0), self.start(), np.float32, rp.fsca_trig())
        pe, oe, _ = rp.compare(a, b)
        self.assertLess(pe, 0.1)
        self.assertLess(oe, 1.5)

    def test_a_powered_mass_point_or_a_fighter_physics_is_refused(self):
        with self.assertRaises(ValueError):
            rp.PlaneModel({"max_fwd": 1, "max_rev": 1, "accel": 1, "decel": 1, "vehicle_flags": 0},
                          {"mass": 1, "moment_scale": 1, "radius": -1.0, "gravity_scale": 1, "air_friction": 0, "com": (0, 0, 0),
                           "ground_friction": 0, "ground_depth": 0, "ground_damp": 0}, [])


class PathFormatTests(unittest.TestCase):
    """DCVP: the kinematic path of phases C2..C4."""
    @staticmethod
    def helix(ticks):
        poses = []
        for t in range(ticks):
            yaw = 0.01 * t
            q = np.array([math.cos(yaw / 2), 0.0, 0.0, math.sin(yaw / 2)])
            poses.append((np.array([100 * math.cos(0.01 * t) - 400, 100 * math.sin(0.01 * t) + 200, 60 + 0.01 * t]), q))
        return poses

    def test_round_trip_error_is_far_below_the_bound(self):
        poses = self.helix(1000)
        blob = rp.encode_path(poses, 4, rp.PATH_FLAG_HOLD)
        self.assertEqual(len(blob), rp.PATH_HEADER.size + rp.PATH_KEY.size * (len(range(0, 999, 4)) + 1))
        pe, oe, _ = rp.compare(poses, rp.decode_path(blob))
        self.assertLess(pe, 0.05)
        self.assertLess(oe, 0.1)
        self.assertEqual(struct.unpack_from("<4sHHIII", blob), (b"DCVP", 1, 4, 1000, 251, 1))

    def test_the_quaternion_gives_back_the_forward_left_up_rows(self):
        s = rp.pose_state((0.0, 0.0, 0.0), rp.euler_vector(0.7, 0.2), np.float64)
        s.up = np.array([0.1, -0.2, 0.97]); s.up /= np.linalg.norm(s.up)
        s.up -= (s.up @ s.fwd) * s.fwd; s.up /= np.linalg.norm(s.up)
        rows = rp.quat_frame(rp.pose_of(s)[1])
        self.assertLess(float(np.abs(rows[0] - s.fwd).max()), 1e-9)
        self.assertLess(float(np.abs(rows[2] - s.up).max()), 1e-9)
        self.assertLess(float(np.abs(rows[1] - np.cross(s.up, s.fwd)).max()), 1e-9)

    def test_the_first_and_last_ticks_are_exact_keys(self):
        poses = self.helix(10)
        dec = rp.decode_path(rp.encode_path(poses, 4))
        for t in (0, 8, 9):
            self.assertLess(float(np.linalg.norm(poses[t][0] - dec[t][0])), 0.01)

    def test_damaged_files_are_refused(self):
        blob = rp.encode_path(self.helix(20), 4)
        with self.assertRaises(ValueError): rp.decode_path(b"DCVQ" + blob[4:])
        with self.assertRaises(ValueError): rp.decode_path(blob[:-1])
        with self.assertRaises(ValueError): rp.encode_path(self.helix(1), 4)
        far = [(np.array([0.0, 0.0, 0.0]), np.array([1.0, 0, 0, 0])), (np.array([300.0, 0.0, 0.0]), np.array([1.0, 0, 0, 0]))]
        with self.assertRaises(ValueError): rp.encode_path(far, 4)           # a key may move at most 255 wu from the one before


A30 = ROOT / "assets_build/a30"


@unittest.skipUnless((A30 / "vehicles.json").exists() and (A30 / "tags.pak").exists(), "converted a30 assets unavailable")
class A30PlaneTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        from inspect_campaign import load_scenario
        import halotags as ht
        cls.vj = json.loads((A30 / "vehicles.json").read_text())["model"]
        cls.scenario, _, _ = load_scenario(A30)
        cls.rows = cls.scenario["recorded animations"]
        cls.flags = ht.load_map("a30").find("scnr")[0].node["cutscene flags"]

    def controls(self, index):
        r = self.rows[index]
        return rp.decode(r["recorded animation event stream"].bytes(), r["unit control data version"], r["length of animation"])[0]

    def test_the_chain_table_names_real_recordings_and_flags(self):
        self.assertEqual(len(rp.A30_PLANE_CHAINS), 17)
        uses = [index for _, _, steps in rp.A30_PLANE_CHAINS.values() for index, _ in steps]
        self.assertEqual((len(uses), len(set(uses))), (38, 37))              # recording 15 serves pass_cship AND back_cship
        names = {t["path"].replace("\\", "/").split("/")[-1] for t in self.vj["types"]}
        for name, (vehicle, flag, steps) in rp.A30_PLANE_CHAINS.items():
            self.assertIn(vehicle, names, name)
            self.assertTrue(0 <= flag < len(self.flags), name)
            self.assertTrue(all(0 <= i < len(self.rows) and mode in ("hover", "delete") for i, mode in steps), name)
            self.assertEqual(steps[-1][1], "delete", name)                   # every chain ends in play_and_delete
            self.assertTrue(all(mode == "hover" for _, mode in steps[:-1]), name)

    def test_every_plane_model_of_the_map_builds(self):
        for i, t in enumerate(self.vj["types"]):
            if t["vehicle_type"] == 3:
                m = rp.plane_model(self.vj, i)
                self.assertEqual((m.max_fwd, m.radius), (0.5, 4.0))

    def test_the_first_foehammer_recording_ends_at_the_jeep_drop_volume(self):
        # OpenCE ground truth that is not our own output: scenario trigger volume first_drop (2.2 x 3.1 x 2.4 wu) is where the script
        # waits for the jeep to be dropped; the Pelican's recorded flight, run through the ported solver from its flag, ends 0.41 wu above it.
        m = rp.plane_model(self.vj, 2)
        fl = self.flags[12]
        state = rp.pose_state(tuple(fl["position"]), rp.euler_vector(*fl["facing"]))
        poses, _ = rp.simulate_plane(m, self.controls(51), state)
        end = poses[-1][0]
        import halotags as ht
        vol = next(v for v in ht.load_map("a30").find("scnr")[0].node["trigger volumes"] if v["name"] == "first_drop")
        c, f, u = (np.array(vol[k]) for k in ("starting corner", "rotation vector forward", "rotation vector up"))
        e = np.array(vol["ending corner offset"])
        local = np.array([(end - c) @ f, (end - c) @ np.cross(u, f), (end - c) @ u])
        outside = np.linalg.norm(np.maximum(np.maximum(np.minimum(0, e) - local, 0), local - np.maximum(0, e)))
        self.assertLess(outside, 0.6)

    def test_the_stride_four_path_of_a_real_recording_is_within_the_bound(self):
        m = rp.plane_model(self.vj, 2)
        fl = self.flags[12]
        state = rp.pose_state(tuple(fl["position"]), rp.euler_vector(*fl["facing"]), np.float64)
        poses, _ = rp.simulate_plane(m, self.controls(52)[:361], state, np.float64)
        blob = rp.encode_path(poses, rp.PATH_STRIDE)
        pe, oe, _ = rp.compare(poses, rp.decode_path(blob))
        self.assertLess(pe, 0.5)
        self.assertLess(oe, 5.0)

    @unittest.skipUnless(shutil.which("gcc"), "host compiler unavailable")
    def test_the_ground_adapter_sees_the_real_collision_bsp(self):
        probe = rp.PlaneProbe(A30 / "bsp/a30_b.dcc")
        # the Foehammer of the rubble landing zone starts a metre or two over a pad whose floor is at z 103.5 to 104.2
        depth, normal = probe.ground([[-443.5, 218.0, 104.3], [-443.5, 218.0, 150.0]], [1.15, 1.15])
        self.assertGreater(depth[0], 0.0)
        self.assertGreater(normal[0][2], 0.9)
        self.assertLessEqual(depth[1], 0.0)                                 # 45 wu of air under it: no contact


if __name__ == "__main__":
    unittest.main()
