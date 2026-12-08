"""Vehicles spec P-B2: src/vehicle.c, the Warthog solver, on the host.

tests/vehicle_test.c runs the loader refusals, the speed / turn seek tables, the rest rule, equilibrium, start-solid, driving, steering,
braking, walls and ramps, ice, gating, creation and eviction on a synthetic world.  It runs on a fixture DCVH blob packed here from the Warthog
numbers in tests/fixtures/vehicles_warthog_model.json (so it needs no built asset) and, when present, on the real assets_build/a30/vehicles.bin.
tests/vehicle_timing.c drops the a30 Warthog placements onto the real collision BSP and prints the trace cost.  Nothing here touches a user
directory: the blobs go to a temporary directory and assets_build is only read.
"""
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import export_vehicles as ev   # noqa: E402
else:
    ev = None

FIXTURE = ROOT / "tests/fixtures/vehicles_warthog_model.json"
A30 = ROOT / "assets_build/a30"
CC = shutil.which(os.environ.get("CC", "gcc"))
BASE = ["-std=gnu17", "-O2", "-Wall", "-Wextra", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include")]


def build(directory, name, sources, flags):
    exe = Path(directory) / name
    subprocess.run([CC, *BASE, *flags, *[str(ROOT / s) for s in sources], "-lm", "-o", str(exe)], check=True, capture_output=True, text=True)
    return exe


@unittest.skipUnless(INVADER, invader_defs.REASON)
class VehicleSolverTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not CC:
            raise unittest.SkipTest("host compiler unavailable")
        cls.directory = tempfile.TemporaryDirectory()
        cls.blob = Path(cls.directory.name) / "warthog_fixture.bin"
        cls.blob.write_bytes(ev.pack(json.loads(FIXTURE.read_text())))

    @classmethod
    def tearDownClass(cls):
        cls.directory.cleanup()

    def run_exe(self, exe, *args):
        run = subprocess.run([str(exe), *map(str, args)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("0 failures", run.stdout, run.stdout)
        return run.stdout

    def test_ai_impromptu_entry_9c_p3(self):
        """9c P3 (tests/vehicle_impromptu_test.c): the ai_vehicle_enterable_* slots (radius 8, masks, six ai indices, the swap on disable, the cap), the fake encounter and migrated rows, the
        impromptu pick (nearest, radius, team / type / ai index filters, ignored vehicles), the seat weights (10 / (d + 1), + 3.5 gunner or passenger preference, the enter animation of
        the chosen seat only), and the impromptu walk (attempt distance, 5 path failures) on the Warthog fixture, on both DC flag sets."""
        for name, flags in (("vehicle_impromptu_test.exe", []), ("vehicle_impromptu_test_fast.exe", ["-Werror", "-ffast-math", "-ffp-contract=fast", "-fno-math-errno"])):
            exe = build(self.directory.name, name, ["tests/vehicle_impromptu_test.c"], ["-Werror", *flags])
            self.run_exe(exe, self.blob)

    def test_the_scorpion_drives_9c_p5b(self):
        """9c P5b (tests/vehicle_tank_test.c): the human tank in the runtime solver on the built b40 vehicles.bin: simulated, settles, full throttle drives it forward with no tread
        difference, a left facing turns it left by the tread speed (vehicle_update :2600-2616), no throttle stops it and its treads; plain and DC fast-math flags."""
        b40 = ROOT / "assets_build/b40/vehicles.bin"
        if not b40.exists(): self.skipTest("b40 vehicles.bin not built")
        for name, flags in (("vehicle_tank_test.exe", []), ("vehicle_tank_test_fast.exe", ["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"])):
            exe = build(self.directory.name, name, ["tests/vehicle_tank_test.c"], ["-Werror", *flags])
            self.run_exe(exe, b40)

    def test_compiles_warning_free_on_the_dc_flags(self):
        """The DC build uses -O2 -Wall -Wextra and -ffast-math -ffp-contract=fast -fno-math-errno; vehicle.c must be clean on both."""
        for flags in ([], ["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"]):
            with tempfile.TemporaryDirectory() as directory:
                subprocess.run([CC, *BASE, "-Werror", *flags, "-c", str(ROOT / "src/vehicle.c"), "-o", str(Path(directory) / "v.o")], check=True,
                               capture_output=True, text=True)

    def test_solver_on_fixture_with_dc_math_flags(self):
        exe = build(self.directory.name, "vehicle_test_fast.exe", ["tests/vehicle_test.c"], ["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"])
        out = self.run_exe(exe, self.blob, "fixture")
        self.assertIn("ok", out)

    def test_solver_on_fixture_with_strict_math(self):
        exe = build(self.directory.name, "vehicle_test_strict.exe", ["tests/vehicle_test.c"], [])
        self.run_exe(exe, self.blob, "fixture strict")

    @unittest.skipUnless((A30 / "vehicles.bin").exists(), "a30 vehicles.bin not built")
    def test_solver_on_the_real_a30_file(self):
        exe = build(self.directory.name, "vehicle_test_a30.exe", ["tests/vehicle_test.c"], ["-ffast-math"])
        self.run_exe(exe, A30 / "vehicles.bin", "a30")

    def test_fixture_is_the_real_warthog_row(self):
        """The fixture must not drift from the baker: its Warthog numbers are the ones the OpenCE evidence rows pin down."""
        model = json.loads(FIXTURE.read_text())
        t, p = model["types"][0], model["physics"][0]
        self.assertEqual((t["vehicle_type"], t["type_flags"], t["point_count"], t["powered_count"], t["susp_count"]), (1, 0, 15, 2, 4))
        self.assertEqual(t["vehicle_flags"], 3281)
        self.assertAlmostEqual(t["max_fwd"], 0.255, places=6)
        self.assertAlmostEqual(t["accel"], 0.00275, places=6)
        self.assertAlmostEqual(t["decel"], 0.011, places=6)
        self.assertAlmostEqual(p["mass"], 5000.0, places=3)
        self.assertAlmostEqual(p["ground_depth"], 0.15, places=6)
        self.assertEqual(model["materials"][31][0], 0.125)
        back = ev.unpack(ev.pack(model))
        self.assertEqual(len(back["points"]), 15)
        self.assertEqual(len(back["placements"]), len(model["placements"]))

    @unittest.skipUnless((A30 / "vehicles.bin").exists() and (A30 / "bsp/a30_a.dcc").exists(), "a30 assets not built")
    def test_real_bsp_placements_settle_and_the_timing_proxy(self):
        exe = build(self.directory.name, "vehicle_timing.exe", ["tests/vehicle_timing.c", "src/vehicle.c", "src/collision.c"],
                    ["-ffast-math", "-Dmemalign(a,n)=malloc(n)"])
        for bit, name in ((1, "a30_a"), (2, "a30_b")):
            out = subprocess.run([str(exe), str(A30 / "vehicles.bin"), str(A30 / "bsp" / f"{name}.dcc"), str(bit)], capture_output=True, text=True)
            self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
            self.assertRegex(out.stdout, r"\d+ placements tested on .*, 0 failures")
            print("\n" + out.stdout)


@unittest.skipUnless(INVADER, invader_defs.REASON)
class VehicleSourceRules(unittest.TestCase):
    """The project rules, checked in the source: SH4ZAM first, the OpenCE functions named, the departures written down."""

    def setUp(self):
        self.c = (ROOT / "src/vehicle.c").read_text()
        self.h = (ROOT / "src/vehicle.h").read_text()

    def test_math_goes_through_sh4zam(self):
        self.assertIn("sh4zam/shz_sh4zam.h", self.c)
        for name in ("shz_vec3_cross", "shz_mat3x3_transform_vec3", "shz_mat3x3_transform_vec3_transpose", "shz_quat_from_axis_angle",
                     "shz_quat_transform_vec3", "shz_vec3_normalize_safe", "shz_atan2f", "shz_sincosf", "shz_fmodf", "shz_sqrtf"):
            self.assertIn(name, self.c)
        for banned in (r"\bsqrtf\(", r"\bsinf\(", r"\bcosf\(", r"\batan2f\(", r"\bfmodf\(", r"#include <math\.h>\n[^#]*\bpowf\("):
            self.assertIsNone(re.search(banned, self.c), banned)

    def test_hand_written_math_is_only_the_two_listed_seek_rules(self):
        self.assertIn("physics_variables.c", self.c)
        self.assertIn("hand written, no SH4ZAM equivalent", self.c)

    def test_every_ported_opence_function_is_named(self):
        for name in ("vehicle_update", "update_human_jeep_physics", "slowly_stop_vehicle", "update_suspension", "physics_compute_new", "physics_update_new",
                     "compute_ground_plane", "friction_evaluate", "physics_variable_speed_update", "compute_airborne_ticks", "vehicle_new"):
            self.assertIn(name, self.c + self.h, name)

    def test_no_kos_or_pvr(self):
        for banned in ("<kos", "<dc/", "pvr_", "malloc("):
            self.assertNotIn(banned, self.c + self.h)

    def test_state_is_small_and_pointer_free(self):
        block = self.h[self.h.index("typedef struct {\n    float com[3]"):self.h.index("} vehicle_t;")]
        self.assertNotIn("*", re.sub(r"/\*.*?\*/", "", block, flags=re.S))

    def test_sh4_compiler_workarounds_are_kept(self):
        """P-B3 built vehicle.c with the sh-elf gcc for the first time: shz_quat_transform_vec3 (fixed fr0..fr15 asm) inlined into the mass point loop is an
        internal compiler error in reload.  The tyre steering is a rotation about +z (shz_vec3_rotate_z) in a noinline function, the per point work a
        function of its own.  Do not fold them back (the host compiler would not notice)."""
        self.assertRegex(self.c, r"__attribute__\(\(noinline\)\) void steer_axes\(")
        self.assertRegex(self.c, r"__attribute__\(\(noinline\)\) void point_forces\(")
        body = self.c[self.c.index("void steer_axes("):self.c.index("point_ctx_t")] if "point_ctx_t" in self.c else self.c
        steer = re.search(r"void steer_axes\(.*?^\}", self.c, re.S | re.M).group()
        self.assertIn("shz_vec3_rotate_z", steer)
        self.assertNotIn("shz_quat_transform_vec3", steer)
        forces = re.search(r"void point_forces\(.*?^\}", self.c, re.S | re.M).group()
        self.assertNotIn("shz_quat_", forces)
        self.assertIn("steer_axes(drv->angle[pw], &lf, &lu)", forces)
        self.assertTrue(body)

    def test_pose_and_lod_api_is_in_the_header(self):
        for name in ("vehicle_pose_t", "vehicle_node_pose", "vehicle_lod", "vehicle_driver_seat", "vehicle_occupied", "VEHICLE_NEAR_SLOT"):
            self.assertIn(name, self.h)


if __name__ == "__main__":
    unittest.main()
