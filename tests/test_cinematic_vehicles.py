"""Cutscene vehicles: the recorded Pelicans, Warthogs and Scorpion of the x10 hangar (and the space bombers) baked offline and replayed by cinematic.c.

* tools/assets/cinematic_vehicles.py: the DCCV container (pack / unpack, refusals), the model origin pose, the baker on the REAL a10 vehicle tags and the REAL
  collision BSP of the hangar: sample count == recording length, finite poses inside the BSP, determinism, the OpenCE vehicle rules (speed limit, steering), the
  external checks (the Warthog of one run ends where the next run's flag is, the Scorpion drives to where the Pelican lands).
* tools/assets/build_cinematics.py: the wake of x10_hog_* / x10_tankpel / tank_run_* compiled inline with the right timing, VPATH after RECORDING, the driver
  ATTACH, play_and_delete / script destroys at the end of the recording, a vehicle teleported while its recording runs is baked again from the controls that remain.
* src/cinematic.c: tests/cinematic_test.c `vpath` mode reads a synthetic DCVP timeline and compares every tick with the python reference reader, plus damaged
  cinematic_vpaths.bin / VPATH events are all refused.
Nothing here writes into assets_build: the compile test works on a copy in a temporary directory.
"""
import json
import math
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import cinematic_vehicles as cv   # noqa: E402
else:
    cv = None
import recorded_paths as rp  # noqa: E402

A10 = ROOT / "assets_build" / "a10"
CC = shutil.which(os.environ.get("CC", "gcc"))
B = chr(92)
PELICAN, WARTHOG, SCORPION, BOMBER = (B.join(("vehicles", a, b)) for a, b in (("pelican", "pelican_astral"), ("warthog", "warthog"),
                                                                                ("scorpion", "scorpion_cinematic"), ("fighterbomber", "fighterbomber")))
HANGAR = "x10hangar"


def event(tick, op, arg=0, aux=0, values=()):
    return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))


def euler_quat(yaw, pitch, roll):
    """The unit quaternion (w >= 0) of the frame whose axes are the columns of Rz(yaw) Ry(pitch) Rx(roll), level.c rotation()'s convention."""
    def rz(a): return np.array([[math.cos(a), -math.sin(a), 0], [math.sin(a), math.cos(a), 0], [0, 0, 1]])
    def ry(a): return np.array([[math.cos(a), 0, math.sin(a)], [0, 1, 0], [-math.sin(a), 0, math.cos(a)]])
    def rx(a): return np.array([[1, 0, 0], [0, math.cos(a), -math.sin(a)], [0, math.sin(a), math.cos(a)]])
    r = rz(yaw) @ ry(pitch) @ rx(roll)
    q = np.array(rp._matrix_to_quaternion(rp._rotation_rows(r[:, 0], r[:, 2]), np.float64))
    q /= np.sqrt(q @ q)
    return -q if q[0] < 0 else q


def euler_of(q):
    """yaw, pitch, roll as level.c cinematic_mount extracts them: yaw = atan2(forward.y, forward.x), pitch = asin(-forward.z), roll = atan2(left.z, up.z)."""
    f = rp.quat_frame(q)
    return math.atan2(f[0][1], f[0][0]), math.asin(max(-1.0, min(1.0, -f[0][2]))), math.atan2(f[1][2], f[2][2])


def pose_at(blob, t):
    """The DCVP contract at a continuous tick (vehicles spec P-C1 appendix): lerp of the two keys' positions, nlerp of their quaternions."""
    magic, version, stride, ticks, count, flags, x, y, z = rp.PATH_HEADER.unpack_from(blob, 0)
    prev, keys = np.array([x, y, z], dtype=np.float64), []
    for n in range(count):
        v = rp.PATH_KEY.unpack_from(blob, rp.PATH_HEADER.size + n * rp.PATH_KEY.size)
        prev = prev + np.array(v[:3], dtype=np.float64) * rp.PATH_POS_UNIT
        q = np.array(v[3:], dtype=np.float64) / 32767.0
        keys.append((prev.copy(), q / np.sqrt(q @ q)))
    t = min(max(t, 0.0), ticks - 1.0)
    n = min(int(t // stride), count - 2)
    t0, t1 = n * stride, (ticks - 1 if n + 2 == count else (n + 1) * stride)
    u = (t - t0) / (t1 - t0)
    (p0, q0), (p1, q1) = keys[n], keys[n + 1]
    if q0 @ q1 < 0:
        q1 = -q1
    q = q0 * (1 - u) + q1 * u
    return p0 * (1 - u) + p1 * u, q / np.sqrt(q @ q)


def vpath_fixture():
    """-> (cinematics.bin bytes, cinematic_vpaths.bin bytes, expectation text, [the two DCVP blobs]).

    Path 0: 41 ticks, yaw 2.4 -> 4.0 (through pi, where w crosses 0 and the keys change sign), pitch and roll swinging, the origin moving through negative coordinates.
    Path 1: 5 ticks.  Actor 7: CREATE tick 0, RECORDING + VPATH 0 at tick 3, recording_kill at 30, MOVE (object_teleport) at 40, RECORDING + VPATH 1 at 45."""
    poses0 = []
    for t in range(41):
        poses0.append((np.array([-20.0 + 0.7 * t, 15.0 - 0.45 * t, 3.0 + 0.1 * t]),
                       euler_quat(2.4 + 1.6 * t / 40, 0.25 * math.sin(t / 7.0), 0.4 * math.cos(t / 9.0))))
    poses1 = [(np.array([9.0 + 0.2 * t, 8.0, 7.0 - 0.05 * t]), euler_quat(0.5 + 0.1 * t, 0.1, 0.2)) for t in range(5)]
    blobs = [rp.encode_path(poses0, 4, cv.PATH_FLAG_ORIGIN), rp.encode_path(poses1, 2, cv.PATH_FLAG_ORIGIN | rp.PATH_FLAG_HOLD)]
    events = [event(0, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0)), event(0, 3, 7, 77, (100, 100, 100, 0, 0, 0, 1, 2)),
              event(3, 16, 7, 1, (3,)), event(3, 22, 7, 0),
              event(30, 16, 7, 0),
              event(40, 5, 7, 0, (9, 8, 7, 0.5, 0.1, 0.2)),
              event(45, 16, 7, 2, (4,)), event(45, 22, 7, 1)]
    header = struct.pack("<4s5I", b"DCCI", 1, 3, len(events) * 3, 48, 0)
    timeline = header + b"".join(struct.pack("<4I", i * len(events), len(events), 60, 0) for i in range(3)) + b"".join(events) * 3
    lines = []
    for k in range(5, 119):
        t = 0.25 + k * 0.5
        if t < 3:
            p, e = np.array([100.0, 100, 100]), (0.0, 0.0, 0.0)
        elif t < 40:
            p, q = pose_at(blobs[0], min(t, 30.0) - 3.0)       # the kill at tick 30 freezes the pose it had there
            e = euler_of(q)
        elif t < 45:
            p, e = np.array([9.0, 8.0, 7.0]), (0.5, 0.1, 0.2)
        else:
            p, q = pose_at(blobs[1], t - 45.0)
            e = euler_of(q)
        lines.append("%.6f " % t + " ".join("%.9f" % v for v in (*p, *e)))
    return timeline, cv.pack_vpaths(blobs), "\n".join(lines) + "\n", blobs


@unittest.skipUnless(INVADER, invader_defs.REASON)
class ContainerTests(unittest.TestCase):
    def test_round_trip_alignment_and_refusals(self):
        _, side, _, blobs = vpath_fixture()
        self.assertEqual(cv.unpack_vpaths(side), blobs)
        self.assertEqual(len(side) % 4, 0)
        odd = cv.pack_vpaths([blobs[0] + b"\0", blobs[1]])                 # a path padded to 4 bytes keeps the next one aligned
        self.assertEqual(len(cv.unpack_vpaths(odd)), 2)
        for broken in (b"XXXX" + side[4:], side[:4] + struct.pack("<I", 2) + side[8:], side[:-1], side + b"\0"):
            with self.assertRaises(ValueError):
                cv.unpack_vpaths(broken)

    def test_model_origin_is_the_centre_of_mass_minus_its_offset_in_the_vehicle_frame(self):
        q = euler_quat(math.pi / 2, 0.0, 0.0)              # facing +y: forward = +y, left = -x, up = +z
        origin, qq = cv.pose_from_axes((10.0, 20.0, 30.0), (0, 1, 0), (0, 0, 1), (1.0, 2.0, 3.0))
        np.testing.assert_allclose(origin, (10.0 + 2.0, 20.0 - 1.0, 30.0 - 3.0), atol=1e-9)
        np.testing.assert_allclose(qq, q, atol=1e-9)
        # a path pose read back through quat_frame gives the same origin
        o2 = cv.origin_pose((np.array([10.0, 20.0, 30.0]), qq), (1.0, 2.0, 3.0))[0]
        np.testing.assert_allclose(o2, origin, atol=1e-9)

    def test_flag_axes_follow_hs_object_orient(self):
        pos, fwd, up = cv.flag_axes((1.0, 2.0, 3.0), (math.pi / 2, 0.0))
        np.testing.assert_allclose(fwd, (0, 1, 0), atol=1e-12)
        np.testing.assert_allclose(up, (0, 0, 1), atol=1e-12)
        _, fwd, up = cv.flag_axes((0, 0, 0), (0.0, 0.3))            # a flag's pitch is up; up = cross(right, forward) stays perpendicular
        self.assertAlmostEqual(float(fwd @ up), 0.0, places=12)
        self.assertGreater(fwd[2], 0.0)

    def test_the_codec_bound_is_enforced(self):
        wild = [(np.array([float(t % 2) * 5, 0, 0]), euler_quat(0.0, 0.0, 0.0)) for t in range(30)]
        self.assertEqual(cv.encode_origin_path(wild)[1], 1)             # a zig-zag every tick: only every tick keeps 0.25 wu
        with self.assertRaises(ValueError):
            cv.encode_origin_path(wild[:1])                              # a path needs two poses
        with self.assertRaises(ValueError):
            cv.encode_origin_path([(np.array([t * 400.0, 0, 0]), euler_quat(0, 0, 0)) for t in range(8)])   # keys more than 255 wu apart
        blob, stride = cv.encode_origin_path([(np.array([t * 0.1, 0, 0]), euler_quat(0.0, 0.0, 0.0)) for t in range(30)], rp.PATH_FLAG_HOLD)
        self.assertEqual(stride, 4)                                      # a straight line takes the longest stride
        self.assertEqual(rp.PATH_HEADER.unpack_from(blob)[5], rp.PATH_FLAG_HOLD | cv.PATH_FLAG_ORIGIN)


@unittest.skipUnless(CC, "no host compiler")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class RuntimeTests(unittest.TestCase):
    """src/cinematic.c over a synthetic timeline and DCVP files."""
    @classmethod
    def setUpClass(cls):
        (ROOT / "build").mkdir(exist_ok=True)
        cls.temp = tempfile.TemporaryDirectory(dir=ROOT / "build")
        cls.dir = Path(cls.temp.name)
        cls.exe = cls.dir / "cinematic_test.exe"
        subprocess.run([CC, "-std=gnu17", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/cinematic_test.c"),
                        str(ROOT / "src/cinematic.c"), str(ROOT / "src/map.c"), "-lm", "-o", str(cls.exe)], check=True)
        cls.timeline, cls.side, cls.expected, cls.blobs = vpath_fixture()

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def place(self, timeline, side):
        (self.dir / "cinematics.bin").write_bytes(timeline)
        if side is None:
            (self.dir / "cinematic_vpaths.bin").unlink(missing_ok=True)
        else:
            (self.dir / "cinematic_vpaths.bin").write_bytes(side)
        return self.dir / "cinematics.bin"

    def run_exe(self, *args):
        return subprocess.run([str(self.exe), *map(str, args)], capture_output=True, text=True)

    def test_the_actor_follows_the_python_reference_reader_tick_by_tick(self):
        path = self.place(self.timeline, self.side)
        expected = self.dir / "expected.txt"
        expected.write_text(self.expected)
        run = self.run_exe(path, "vpath", expected)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    def test_a_missing_sidecar_leaves_the_actor_where_it_was_created(self):
        path = self.place(self.timeline, None)      # the loader accepts a timeline with VPATH events and no cinematic_vpaths.bin (older packs, no baker)
        run = self.run_exe(path, "novpath")
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    def test_damaged_sidecars_and_events_are_refused(self):
        blob0 = self.blobs[0]
        def head(**kw):
            magic, version, stride, ticks, keys, flags, x, y, z = rp.PATH_HEADER.unpack_from(blob0)
            d = dict(magic=magic, version=version, stride=stride, ticks=ticks, keys=keys, flags=flags, x=x, y=y, z=z)
            d.update(kw)
            return rp.PATH_HEADER.pack(d["magic"], d["version"], d["stride"], d["ticks"], d["keys"], d["flags"], d["x"], d["y"], d["z"]) + blob0[rp.PATH_HEADER.size:]
        zero_q = bytearray(blob0)
        zero_q[rp.PATH_HEADER.size + 6:rp.PATH_HEADER.size + 14] = bytes(8)       # key 0 loses its quaternion
        cases = {
            "bad magic": b"XXXX" + self.side[4:],
            "version 2": self.side[:4] + struct.pack("<I", 2) + self.side[8:],
            "no paths": cv.pack_vpaths([]),
            "too many paths": cv.pack_vpaths([self.blobs[1]] * 49),
            "trailing byte": self.side + b"\0",
            "truncated": self.side[:-5],
            "dcvp magic": cv.pack_vpaths([head(magic=b"DCVQ")]),
            "dcvp version": cv.pack_vpaths([head(version=2)]),
            "dcvp stride 0": cv.pack_vpaths([head(stride=0)]),
            "dcvp stride 65": cv.pack_vpaths([head(stride=65)]),
            "dcvp ticks 1": cv.pack_vpaths([head(ticks=1)]),
            "dcvp ticks past the limit": cv.pack_vpaths([head(ticks=2049)]),
            "dcvp key count": cv.pack_vpaths([head(keys=struct.unpack_from("<I", blob0, 12)[0] + 1)]),
            "dcvp unknown flag": cv.pack_vpaths([head(flags=4)]),
            "dcvp NaN start": cv.pack_vpaths([head(x=float("nan"))]),
            "dcvp start out of range": cv.pack_vpaths([head(x=1.0e6)]),
            "dcvp zero quaternion": cv.pack_vpaths([bytes(zero_q)]),
            "dcvp size": self.side[:12] + struct.pack("<I", len(blob0) - 4) + self.side[16:],
        }
        for name, side in cases.items():
            with self.subTest(name):
                path = self.place(self.timeline, side)
                self.assertEqual(self.run_exe(path, "reject").returncode, 0, name)
        # a VPATH event past the path table limit (48) or with a huge object is refused with the timeline itself
        for field, value in ((12, 48), (12, 0xFFFFFFFF), (8, 65536)):
            damaged = bytearray(self.timeline)
            vpath_event = next(i for i in range(8) if struct.unpack_from("<4I", self.timeline, 72 + i * 48)[1] == 22)
            struct.pack_into("<I", damaged, 72 + vpath_event * 48 + field, value)
            with self.subTest(f"event field {field}={value}"):
                path = self.place(bytes(damaged), self.side)
                self.assertEqual(self.run_exe(path, "reject").returncode, 0)
        # the unmodified pair still loads
        path = self.place(self.timeline, self.side)
        expected = self.dir / "expected.txt"
        expected.write_text(self.expected)
        self.assertEqual(self.run_exe(path, "vpath", expected).returncode, 0)


class FakeBaker:
    """What build_cinematics.Compiler asks of cinematic_vehicles.Baker; records the calls."""
    def __init__(self):
        self.model = {"types": [{"vehi_tag": 77, "path": WARTHOG}]}
        self.calls = []

    def vehicle_type(self, kind):
        return {WARTHOG: 1, PELICAN: 3}[kind]

    def bake(self, kind, controls, position, facing, bsp, mode, skip):
        self.calls.append((kind, len(controls), tuple(position), tuple(facing), bsp, mode, skip))
        return b"DCVP" + bytes(len(self.calls)), [(np.array([1.0, 2.0, 3.0]), np.array([1.0, 0, 0, 0]))] * (len(controls) - skip), {"stride": 4}


@unittest.skipUnless(INVADER, invader_defs.REASON)
class CompilerUnitTests(unittest.TestCase):
    """build_cinematics.Compiler.simulate_vehicle and the teleport rule, with a fake baker and a fake decoder."""
    def compiler(self, baker, recordings=((100, 4, 10, 4, b""),)):
        import build_cinematics as bc
        c = bc.Compiler.__new__(bc.Compiler)
        c.baker, c.recordings = baker, list(recordings)
        c.vpaths, c.vpath_keys, c.vpath_report, c.bake_errors = [], {}, [], []
        c.teleported, c.live_vehicle = {}, {}
        c.templates = {5: (1441, [0, 0, 0, 0, 0, 0, 1.0, 2.0], 0)}
        c.object_tags = {5: 77}
        c.vehicle_kinds = {77: WARTHOG}
        c.approximations = __import__("collections").Counter()
        c.bsp = 8
        c.inventory = {"structure bsps": [{}] * 8 + [{"structure bsp": {"path": B.join(("levels", "a10", HANGAR))}}], "object names": [{}] * 5 + [{"name": "x10_warthog_9"}],
                       "cutscene flags": [{"position": [1.0, 2.0, 3.0], "facing": [0.5, 0.0]}, {"position": [4.0, 5.0, 6.0], "facing": [1.5, 0.0]}]}
        c.events, c.tick, c.exists, c.active, c.active_models, c.recording_end = [], 100, set(), {}, {}, {}
        return c

    @staticmethod
    def controls(n, throttle=1.0):
        out = []
        for _ in range(n):
            ctl = rp.Controls()
            ctl.state, ctl.aiming_speed, ctl.flags, ctl.weapon = 0, 0, 0, 0
            ctl.throttle, ctl.facing = (throttle, 0.0), (1.0, 0.0, 0.0)
            ctl.aiming = ctl.looking = ctl.facing
            out.append(ctl)
        return out

    def test_a_vehicle_needs_the_flag_it_was_teleported_to(self):
        c = self.compiler(FakeBaker())
        with mock.patch.object(rp, "decode", return_value=(self.controls(100), 99)):
            self.assertIsNone(c.simulate_vehicle(5, 0, "play"))           # on its scenario placement: not baked
            self.assertEqual(c.approximations["recorded_vehicle_without_teleport_flag"], 1)
            c.teleported[5] = ((1.0, 2.0, 3.0), (0.5, 0.0))
            self.assertEqual(c.simulate_vehicle(5, 0, "play"), 0)
            self.assertEqual(c.simulate_vehicle(5, 0, "play"), 0)         # the same flag, recording and BSP: one path
            self.assertEqual(len(c.vpaths), 1)
            self.assertEqual(c.baker.calls, [(WARTHOG, 100, (1.0, 2.0, 3.0), (0.5, 0.0), HANGAR, "play", 0)])
            c.teleported[5] = ((4.0, 5.0, 6.0), (1.5, 0.0))
            self.assertEqual(c.simulate_vehicle(5, 0, "hover"), 1)        # another flag: another path
            self.assertEqual(c.baker.calls[-1][5], "hover")
        self.assertEqual([r["recording"] for r in c.vpath_report], [0, 0])

    def test_no_baker_idle_ground_vehicles_and_failures_hold_the_pose(self):
        c = self.compiler(None)
        c.teleported[5] = ((1.0, 2.0, 3.0), (0.5, 0.0))
        with mock.patch.object(rp, "decode", return_value=(self.controls(100), 99)):
            self.assertIsNone(c.simulate_vehicle(5, 0, "play"))
        c = self.compiler(FakeBaker())
        c.teleported[5] = ((1.0, 2.0, 3.0), (0.5, 0.0))
        with mock.patch.object(rp, "decode", return_value=(self.controls(100, throttle=0.0), 99)):
            self.assertIsNone(c.simulate_vehicle(5, 0, "play"))            # scorpion_idle: zero throttle all through, a ground vehicle stands still
            self.assertEqual(c.approximations["recorded_ground_vehicle_idle_not_baked"], 1)
        failing = FakeBaker()
        failing.bake = mock.Mock(side_effect=RuntimeError("no collision BSP"))
        c = self.compiler(failing)
        c.teleported[5] = ((1.0, 2.0, 3.0), (0.5, 0.0))
        with mock.patch.object(rp, "decode", return_value=(self.controls(100), 99)):
            self.assertIsNone(c.simulate_vehicle(5, 0, "play"))
        self.assertEqual(c.approximations["recorded_vehicle_bake_failed"], 1)
        self.assertIn("x10_warthog_9 recording 0: no collision BSP", c.bake_errors[0])

    def test_a_teleport_during_a_running_recording_bakes_the_remaining_controls_from_the_new_flag(self):
        import build_cinematics as bc
        NONE = bc.NONE
        c = self.compiler(FakeBaker(), recordings=[(100, 4, 10, 4, b"")])
        c.nodes = {
            0: {"flags": 0, "child": 1},
            1: {"text": "object_teleport", "next": 2},
            2: {"flags": 1, "data": 5, "type_id": 0, "next": 3},
            3: {"flags": 1, "data": 1, "type_id": 0, "next": NONE},
        }
        c.active[5] = [0, 0, 0, 0, 0, 0, 1.0, 2.0]
        c.live_vehicle[5] = (0, 60, "play")                                # recording 0 started at tick 60 ...
        c.recording_end[5] = (160, 1, False)                                # ... and runs to 160; now it is tick 100
        with mock.patch.object(rp, "decode", return_value=(self.controls(100), 99)):
            c.eval(0)
        ops = [(e[0], e[1], e[2], e[3]) for e in c.events]
        self.assertEqual(ops, [(100, bc.MOVE, 5, 0), (100, bc.VPATH, 5, 0)])
        self.assertEqual(c.baker.calls[0][5:], ("play", 40), c.baker.calls)   # 40 of the 100 ticks were already played
        self.assertEqual(c.baker.calls[0][2:4], ((4.0, 5.0, 6.0), (1.5, 0.0)))
        self.assertEqual(c.approximations["recorded_vehicle_teleported_mid_recording"], 1)
        # a teleport after the recording ended does not start a path (the vehicle just moves)
        c.events.clear(); c.recording_end[5] = (90, 1, False); c.baker.calls.clear()
        with mock.patch.object(rp, "decode", return_value=(self.controls(100), 99)):
            c.eval(0)
        self.assertEqual([e[1] for e in c.events], [bc.MOVE])
        self.assertEqual(c.baker.calls, [])


def skip_without_assets(test):
    needed = [A10 / "bsp" / f"{HANGAR}.dcc", A10 / "tags.pak", A10 / "models.pak", A10 / "campaign" / "inventory.json"]
    return unittest.skipUnless(CC and all(p.exists() for p in needed), "converted a10 assets or the host compiler are not available")(test)


@skip_without_assets
@unittest.skipUnless(INVADER, invader_defs.REASON)
class HangarBakeTests(unittest.TestCase):
    """cinematic_vehicles.Baker on the a10 vehicle tags and the collision BSP of the hangar."""
    @classmethod
    def setUpClass(cls):
        from inspect_campaign import load_scenario
        scn, _, _ = load_scenario(A10)
        cls.rows = scn["recorded animations"]
        cls.inv = json.loads((A10 / "campaign" / "inventory.json").read_text())
        cls.flags = cls.inv["cutscene flags"]
        cls.baker = cv.Baker(A10)

    def controls(self, recording):
        r = self.rows[recording]
        return rp.decode(r["recorded animation event stream"].bytes(), r["unit control data version"], r["length of animation"])[0]

    def bake(self, kind, flag, recording, bsp=HANGAR):
        f = self.flags[flag]
        return self.baker.bake(kind, self.controls(recording), f["position"], f["facing"], bsp)

    # (kind, cutscene flag, recording, what the script is: x10_pelican_1, x10_pelican_2, x10_pelican_3, the five hogs, the tank)
    RUNS = ((PELICAN, 68, 0), (PELICAN, 75, 1), (PELICAN, 157, 56), (WARTHOG, 76, 44), (WARTHOG, 145, 50), (WARTHOG, 144, 49), (WARTHOG, 148, 53),
            (WARTHOG, 149, 54), (SCORPION, 150, 55))

    def test_every_path_has_as_many_poses_as_its_recording_has_ticks_and_stays_finite(self):
        for kind, flag, recording in self.RUNS:
            with self.subTest(kind=kind.split(B)[-1], flag=flag, recording=recording):
                blob, poses, end = self.bake(kind, flag, recording)
                length = self.rows[recording]["length of animation"]
                self.assertEqual(len(poses), length)
                header = rp.PATH_HEADER.unpack_from(blob)
                self.assertEqual((header[3], header[5] & cv.PATH_FLAG_ORIGIN), (length, cv.PATH_FLAG_ORIGIN))
                decoded = rp.decode_path(blob)
                self.assertEqual(len(decoded), length)
                self.assertTrue(all(np.isfinite(p).all() and np.isfinite(q).all() for p, q in decoded))
                pe, oe, _ = rp.compare(poses, decoded)
                self.assertLessEqual(pe, cv.BOUND_POSITION)
                self.assertLessEqual(oe, cv.BOUND_ORIENTATION)
                self.assertTrue(all(abs(float(np.linalg.norm(q)) - 1.0) < 1e-6 for _, q in poses))

    def test_the_vehicle_starts_at_its_flag_and_ends_inside_the_hangar_bsp(self):
        probe = self.baker.probe(HANGAR)
        for kind, flag, recording in self.RUNS:
            with self.subTest(kind=kind.split(B)[-1], flag=flag):
                _, poses, end = self.bake(kind, flag, recording)
                com = np.array(self.baker.com_offset(kind))
                f = np.array(self.flags[flag]["position"])
                start_com = poses[0][0] + rp.quat_frame(poses[0][1]).T @ com           # origin + frame * center_of_mass
                self.assertLess(float(np.linalg.norm(start_com - f)), 0.5)                # one tick of physics from the teleport pose
                self.assertTrue(probe.inside(*end["pos"]), f"end centre of mass {end['pos']} is outside the BSP")

    def test_the_bake_is_deterministic(self):
        for kind, flag, recording in ((PELICAN, 68, 0), (WARTHOG, 145, 50), (SCORPION, 150, 55)):
            self.assertEqual(self.bake(kind, flag, recording)[0], self.bake(kind, flag, recording)[0])

    def test_the_warthog_obeys_its_tag(self):
        """vehicles.c: the speed seeks the recorded throttle through the tag's acceleration and never passes maximum forward speed; the ground holds it up."""
        t = self.baker.model["types"][self.baker.index[WARTHOG]]
        for flag, recording in ((76, 44), (145, 50), (144, 49), (148, 53), (149, 54)):
            with self.subTest(flag=flag):
                _, _, end = self.bake(WARTHOG, flag, recording)
                rows = end["rows"]
                self.assertLessEqual(float(rows[:, 15].max()), t["max_fwd"] * 1.0001)         # speed
                self.assertGreater(float(rows[:, 15].max()), t["max_fwd"] * 0.99)              # and it does reach it
                self.assertGreaterEqual(float(np.mean(rows[40:, 17])), 2.5)                     # tyres on the ground most of the time
                ground = [self.baker.probe(HANGAR).floor(r[0], r[1], r[2] + 0.5, 6.0) for r in rows[::10]]
                clearance = [r[2] - g[0] for r, g in zip(rows[::10], ground) if g]
                self.assertGreater(min(clearance), 0.0)                                         # the centre of mass is never under the floor
                self.assertLess(max(clearance), 1.5)                                            # and the vehicle never flies

    def test_external_checks_the_runs_continue_each_other(self):
        """hog_2's run ends where hog_3's flag is (the designer's loop through the hangar) and the Scorpion drives to where the Pelican of x10_tankpel lands."""
        _, _, hog2 = self.bake(WARTHOG, 145, 50)
        hog3_base = np.array(self.flags[144]["position"])
        self.assertLess(float(np.linalg.norm(hog2["pos"][:2] - hog3_base[:2])), 3.0)
        self.assertLess(abs(float(hog2["pos"][2] - hog3_base[2])), 1.0)
        _, tank_poses, tank = self.bake(SCORPION, 150, 55)
        _, pel_poses, pel = self.bake(PELICAN, 157, 56)
        self.assertLess(float(np.linalg.norm(tank["pos"][:2] - pel["pos"][:2])), 4.0)
        self.assertLess(pel_poses[-1][0][2], pel_poses[0][0][2] - 4.0)                         # the Pelican came down
        _, _, hog1 = self.bake(WARTHOG, 76, 44)
        self.assertLess(float(np.linalg.norm(hog1["pos"][:2] - tank["pos"][:2])), 12.0)      # hog_1 ends near the tank / Pelican area

    def test_the_tank_turns_toward_the_look_vector_and_drives_straight_without_steering(self):
        """vehicle_update (units/vehicles.c :2604): a standing tank has no turn; a moving one seeks PIN(steering angle * 2/pi) * maximum forward speed."""
        f = self.flags[149]                                            # an open stretch of floor, facing +x
        def run(yaw_offset, ticks=120):
            controls = []
            for _ in range(ticks):
                c = rp.Controls()
                c.state, c.aiming_speed, c.flags, c.weapon = 0, 0, 0, 0
                c.throttle = (1.0, 0.0)
                a = f["facing"][0] + yaw_offset
                c.facing = (math.cos(a), math.sin(a), 0.0)
                c.aiming = c.looking = c.facing
                controls.append(c)
            return self.baker.bake(SCORPION, controls, f["position"], f["facing"], HANGAR)[2]["rows"]
        straight = run(0.0)
        heading = lambda r: math.atan2(r[4], r[3])
        self.assertLess(abs(heading(straight[-1]) - f["facing"][0]), 0.05)
        left = run(0.6, 80)
        self.assertGreater(heading(left[-1]) - f["facing"][0], 0.2)              # a positive angle is to the left
        right = run(-0.6, 80)
        self.assertLess(heading(right[-1]) - f["facing"][0], -0.2)
        self.assertGreater(float(straight[:, 15].max()), 0.1)

    def test_the_resulting_paths_survive_the_container(self):
        blobs = [self.bake(k, fl, rec)[0] for k, fl, rec in self.RUNS]
        self.assertEqual(cv.unpack_vpaths(cv.pack_vpaths(blobs)), blobs)


@skip_without_assets
@unittest.skipUnless(INVADER, invader_defs.REASON)
class HangarCompileTests(unittest.TestCase):
    """build_cinematics.py on a copy of the a10 assets (the real campaign directory is never written)."""
    @classmethod
    def setUpClass(cls):
        pin = ROOT / "assets_build" / "cutscene-profile-build.json"
        audio = ROOT / "assets_build" / "audio" / "audio_manifest.json"
        needed = ["tags.pak", "tagindex.bin", "models.pak", "models.json", "anims.pak", "campaign/inventory.json", "campaign/scripts.json", "campaign/slice.json",
                  "bsp/x10hangar.dcc", "bsp/a10_space.dcc"]
        if not pin.exists() or not audio.exists() or any(not (A10 / n).exists() for n in needed):
            raise unittest.SkipTest("pin snapshot, audio manifest or converted assets unavailable")
        cls.temp = tempfile.TemporaryDirectory()
        cls.scratch = Path(cls.temp.name) / "a10"
        for n in needed:
            (cls.scratch / n).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(A10 / n, cls.scratch / n)
        run = subprocess.run([sys.executable, str(ROOT / "tools/assets/build_cinematics.py"), "--assets", str(cls.scratch), "--profile", str(pin)],
                             capture_output=True, text=True)
        if run.returncode:
            raise RuntimeError(run.stdout + run.stderr)
        cls.output = run.stdout
        campaign = cls.scratch / "campaign"
        blob = (campaign / "cinematics.bin").read_bytes()
        count = struct.unpack_from("<I", blob, 12)[0]
        scene_count = struct.unpack_from("<I", blob, 8)[0]
        cls.scenes = [struct.unpack_from("<4I", blob, 24 + 16 * i) for i in range(scene_count)]
        cls.events = [struct.unpack_from("<4I8f", blob, 24 + 16 * scene_count + i * 48) for i in range(count)]
        cls.x10 = cls.events[cls.scenes[0][0]:cls.scenes[0][0] + cls.scenes[0][1]]
        cls.report = json.loads((campaign / "cinematics_report.json").read_text())
        cls.vpaths = cv.unpack_vpaths((campaign / "cinematic_vpaths.bin").read_bytes())
        data = (campaign / "cinematic_paths.bin").read_bytes()                      # DCRP: samples, clip count, clip names (48 bytes), 8 byte samples
        magic, version, count = struct.unpack_from("<4sII", data)
        assert (magic, version) == (b"DCRP", 1)
        cls.biped_paths, at = [], 12
        for _ in range(count):
            samples, clips = struct.unpack_from("<2I", data, at)
            at += 8
            names = [data[at + 48 * k:at + 48 * (k + 1)].split(bytes(1))[0].decode() for k in range(clips)]
            at += 48 * clips + 8 * samples
            cls.biped_paths.append((samples, names))
        cls.names = [n["name"] for n in json.loads((campaign / "inventory.json").read_text())["object names"]]
        cls.index = {n: i for i, n in enumerate(cls.names)}

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def of(self, name, *ops):
        return [e for e in self.x10 if e[2] == self.index[name] and e[1] in ops]

    def test_no_vehicle_baking_failed(self):
        self.assertEqual(self.report["vehicle_paths"]["errors"], [])
        self.assertNotIn("WARNING", self.output)

    def test_the_hangar_timeline_follows_the_scripts(self):
        from build_cinematics import ATTACH, CREATE, DESTROY, MOVE, RECORDING, VPATH
        first = min(e[0] for e in self.of("x10_pelican_1", CREATE))                          # hangar_1 starts here
        # hangar_1: sleep 120, teleport + recording_play_and_delete x10_pelican_1 (660), sleep 100, wake x10_tankpel, sleep 125, wake hog_2, hog_3, pelican_2
        self.assertEqual([e[0] for e in self.of("x10_pelican_1", VPATH)], [first + 120])
        self.assertEqual([e[0] for e in self.of("x10_pelican_3", VPATH)], [first + 220])
        self.assertEqual([e[0] for e in self.of("x10_tank_3a", VPATH)], [first + 220])
        for name in ("x10_warthog_2", "x10_warthog_3", "x10_pelican_2"):
            self.assertIn(first + 345, [e[0] for e in self.of(name, VPATH)], name)
        for name in ("x10_pelican_1", "x10_pelican_3", "x10_tank_3a", "x10_warthog_1", "x10_warthog_2", "x10_warthog_3", "x10_pelican_2"):
            with self.subTest(name):
                v = self.of(name, VPATH)[0]
                m = [e for e in self.of(name, MOVE) if e[0] == v[0]]
                r = [e for e in self.of(name, RECORDING) if e[0] == v[0]]
                self.assertTrue(m and r, "teleport, RECORDING and VPATH on one tick")
                order = [e[1] for e in self.x10 if e[0] == v[0] and e[2] == self.index[name] and e[1] in (MOVE, RECORDING, VPATH)]
                self.assertEqual(order, [MOVE, RECORDING, VPATH])
                self.assertLess(v[3], len(self.vpaths))
        # every recording ends on the tick its declared length says: the script destroys the vehicle (hogs, pelican_3 and the tank: sleep recording_time) or
        # recorded_animations_update does (pelicans 1 and 2: play_and_delete, one tick after the last control)
        for name, recording_length, extra in (("x10_pelican_1", 660, 1), ("x10_pelican_3", 453, 0), ("x10_tank_3a", 550, 0), ("x10_warthog_3", 445, 0),
                                              ("x10_pelican_2", 327, 1)):
            start = self.of(name, VPATH)[0][0]
            if name == "x10_tank_3a":
                recording_length = 453                                                           # x10_tankpel destroys the tank when the Pelican's recording ends
            destroys = [e[0] for e in self.of(name, DESTROY) if e[0] > start]
            self.assertIn(start + recording_length + extra, destroys, name)
        # drivers: vehicle_load_magic attaches a seated biped on the CREATE tick of its vehicle
        # and plays the idle clip of its seat (a constant two sample DCRP path), not the stand idle
        from build_cinematics import PATH
        seat_clip = {"hog_1_driver": "W-driver unarmed idle", "hog_1_passenger": "W-passenger rifle idle", "hog_1_gunner": "W-gunner fixed idle",
                     "hog_3_driver": "W-driver unarmed idle"}
        for hog, drivers in (("x10_warthog_1", ("hog_1_driver", "hog_1_passenger", "hog_1_gunner")), ("x10_warthog_3", ("hog_3_driver",))):
            create = self.of(hog, CREATE)[0][0]
            for d in drivers:
                attach = [e for e in self.x10 if e[1] == ATTACH and e[2] == self.index[d] and e[3] == self.index[hog]]
                self.assertTrue(attach and attach[0][0] == create, (hog, d))
                pose = [e for e in self.of(d, PATH) if e[0] == create]
                self.assertTrue(pose, d)
                self.assertEqual(self.biped_paths[pose[0][3]], (2, [seat_clip[d]]), d)

    def test_the_marines_running_through_the_hangar_walk(self):
        from build_cinematics import PATH
        for name in ("hangar_marine_1", "hangar_marine_3", "x10_run_1a", "x10_run_1b", "x10_run_1c", "x10_run_1d", "x10_run_2a", "x10_run_2b", "x10_run_2c", "x10_run_2d"):
            self.assertTrue(self.of(name, PATH), name)

    def test_every_vpath_event_resolves_and_the_sidecar_is_sound(self):
        from build_cinematics import VPATH
        used = {e[3] for e in self.events if e[1] == VPATH}
        self.assertTrue(used and max(used) < len(self.vpaths))
        self.assertEqual(self.report["vehicle_paths"]["count"], len(self.vpaths))
        total = 0
        for blob in self.vpaths:
            magic, version, stride, ticks, keys, flags, x, y, z = rp.PATH_HEADER.unpack_from(blob)
            self.assertEqual((magic, version, flags & ~3), (b"DCVP", 1, 0))
            self.assertTrue(flags & cv.PATH_FLAG_ORIGIN)
            self.assertEqual(len(blob), rp.PATH_HEADER.size + keys * rp.PATH_KEY.size)
            self.assertLessEqual(ticks, 2048)
            total += len(blob)
        self.assertLess(total, 128 * 1024)                                                      # the RAM and disc budget of the sidecar
        self.assertLessEqual(len(self.vpaths), 48)

    def test_the_report_counts_what_was_replayed(self):
        a = self.report["scenes"][0]["approximations"]
        from build_cinematics import VPATH
        self.assertEqual(a["recorded_vehicle_path_replayed"] + a.get("recorded_vehicle_teleported_mid_recording", 0), sum(1 for e in self.x10 if e[1] == VPATH))
        self.assertEqual(a.get("recorded_vehicle_without_teleport_flag"), 2)                    # x10_scorpion_1 / _2 keep their scenario placement
        self.assertNotIn("wake", a)                                                             # every wake of x10 is compiled inline


if __name__ == "__main__":
    unittest.main()
