"""Vehicles spec P-C2: the Pelican's baked recording paths on the runtime side.

* tools/assets/recorded_paths.py pack_paths / unpack_paths (the vehpaths.bin 'DCVQ' container) round trip, and refuse damaged input.
* tests/vehicle_path_test.c links the REAL src/vehicle.c over the built assets_build/a30/vehicles.bin + vehpaths.bin: loader refusals, play / hover /
  delete / chain / offset / teleport, the cargo seat on a synthetic marker, and `dump <row>`: the runtime reader's pose per tick, which this file compares with
  `decode_path` + `quat_frame`, the reference reader, for ALL nine paths.
* the staged package carries vehpaths.bin and the a30 map module names the objects.
Nothing here touches a user directory: the harness is built in a temporary directory, assets_build is only read.
"""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
A30 = ROOT / "assets_build" / "a30"
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import recorded_paths as rp  # noqa: E402

CC = shutil.which(os.environ.get("CC", "gcc"))
BASE = ["-std=gnu17", "-O2", "-Wall", "-Wextra", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include")]


class ContainerTests(unittest.TestCase):
    def blobs(self):
        poses = [(np.array([float(t), 0.0, 1.0]), np.array([1.0, 0.0, 0.0, 0.0])) for t in range(10)]
        return rp.encode_path(poses, 4), rp.encode_path(poses[:6], 4, rp.PATH_FLAG_HOLD)

    def test_round_trip_and_order(self):
        a, b = self.blobs()
        data = rp.pack_paths([(7, 9, b), (7, 2, a), (3, 1, a)])
        out = rp.unpack_paths(data)
        self.assertEqual(sorted(out), [(3, 1), (7, 2), (7, 9)])
        self.assertEqual(out[(7, 2)], a)
        self.assertEqual(out[(7, 9)], b)

    def test_every_blob_is_four_byte_aligned(self):
        a, b = self.blobs()
        data = rp.pack_paths([(1, 1, a + b"\0"), (1, 2, b)])
        for i in range(2):
            name, recording, offset, size = rp.PATHS_ROW.unpack_from(data, rp.PATHS_HEADER.size + i * rp.PATHS_ROW.size)
            self.assertEqual(offset % 4, 0)

    def test_two_paths_for_one_key_are_refused(self):
        a, _ = self.blobs()
        with self.assertRaises(ValueError):
            rp.pack_paths([(1, 1, a), (1, 1, a)])

    def test_a_damaged_file_is_refused(self):
        a, _ = self.blobs()
        data = rp.pack_paths([(1, 1, a)])
        with self.assertRaises(ValueError):
            rp.unpack_paths(b"XXXX" + data[4:])
        with self.assertRaises(ValueError):
            rp.unpack_paths(data[:-1])


@unittest.skipUnless(CC and (A30 / "vehicles.bin").exists() and (A30 / "vehpaths.bin").exists(), "a30 vehicles.bin / vehpaths.bin not built or no host compiler")
class RuntimeReaderTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.directory = tempfile.TemporaryDirectory()
        cls.exe = Path(cls.directory.name) / "vehicle_path_test.exe"
        subprocess.run([CC, *BASE, "-ffast-math", "-ffp-contract=fast", "-fno-math-errno", str(ROOT / "tests/vehicle_path_test.c"), "-lm", "-o", str(cls.exe)],
                       check=True, capture_output=True, text=True)
        cls.data = (A30 / "vehpaths.bin").read_bytes()
        cls.paths = rp.unpack_paths(cls.data)

    @classmethod
    def tearDownClass(cls):
        cls.directory.cleanup()

    def run_exe(self, *args):
        run = subprocess.run([str(self.exe), str(A30 / "vehicles.bin"), str(A30 / "vehpaths.bin"), *args], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        return run.stdout

    def test_the_runtime_checks_pass(self):
        out = self.run_exe()
        self.assertIn("0 failures", out)
        self.assertIn("48 paths", out)   # 47 + the Chief's aim row (CE fidelity A2)

    def test_the_file_holds_the_four_foehammer_chains_and_the_thirteen_dropship_chains(self):
        import json
        inventory = json.loads((A30 / "campaign" / "inventory.json").read_text())
        names = {i: row["name"] for i, row in enumerate(inventory["object names"])}
        chains = {}
        for (name, recording) in self.paths:
            chains.setdefault(names[name], []).append(recording)
        # P-C2: the Pelicans; P-C3: the 13 scripted c_dropships (the SPEC P-C1 table), 29 paths, river_pipe_cship has none
        self.assertEqual({k: sorted(v) for k, v in chains.items()},
                         {"foehammer_first": [51, 52, 53], "foehammer_rubble": [0, 1], "foehammer_cliff": [5, 6], "foehammer_river": [48, 62],
                          "lz_cship": [21, 23, 24], "pass_cship": [15], "fort_cship": [27, 28, 29], "pipe_cship": [30, 31, 32], "back_cship": [13, 14, 15],
                          "rubble_rock_cship": [33, 34, 35], "rubble_middle_cship": [36, 37, 38], "rubble_boat_cship": [39, 40, 41], "river_boat_cship": [42, 43, 44],
                          "midcliff_cship_1": [57], "midcliff_cship_2": [56], "midriver_cship_1": [58], "midrubble_cship_1": [59],
                          "pass_banshee_1": [900, 902], "pass_banshee_2": [901, 902],   # P-C4: the Banshee flights (recording = 900 + the command list)
                          "lifeboat_1": [9], "lifeboat_2": [10], "lifeboat_3": [8], "intro_pod": [54], "intro_pod_2": [60, 61]})   # P-C5: the five lifepod_entry; A2: 60 = the aim of the Chief seated in intro_pod_2

    def test_the_runtime_pose_equals_the_reference_reader_on_every_path(self):
        """The runtime's key cursor, lerp and nlerp against decode_path (float64): the contract of the DCVP section of the spec."""
        rows = sorted(self.paths)                                   # the container is sorted the same way
        worst_pos = worst_dir = 0.0
        for row, key in enumerate(rows):
            ref = rp.decode_path(self.paths[key])
            lines = [l.split() for l in self.run_exe("dump", str(row)).splitlines() if l.startswith("POSE")]
            self.assertEqual(len(lines), len(ref), key)
            for t, (_, tick, *v) in enumerate(lines):
                self.assertEqual(int(tick), t)
                p, q = ref[t]
                m = rp.quat_frame(q)
                worst_pos = max(worst_pos, float(np.abs(np.array(v[0:3], dtype=float) - p).max()))
                worst_dir = max(worst_dir, float(np.abs(np.array(v[3:6], dtype=float) - m[0]).max()), float(np.abs(np.array(v[6:9], dtype=float) - m[2]).max()))
        self.assertLess(worst_pos, 0.01, "position against the reference reader")
        self.assertLess(worst_dir, 0.002, "forward / up against the reference reader")

    def test_staging_copies_the_file_and_the_module_names_the_objects(self):
        import build_map as bm
        import campaign_maps
        self.assertTrue(bm.has_vehicle_paths("a30"))
        self.assertEqual(campaign_maps.load("a30").VEHICLE_PATH_OBJECTS[:4], ("foehammer_first", "foehammer_rubble", "foehammer_cliff", "foehammer_river"))
        self.assertEqual(len(campaign_maps.load("a30").VEHICLE_PATH_OBJECTS), 22)   # 4 + 13 + the 5 pods of P-C5
        self.assertFalse(bm.has_vehicle_paths("a10") if "a10" in bm.MAPS else False)
        with tempfile.TemporaryDirectory() as disc:
            bm.stage_map("a30", Path(disc))
            self.assertTrue((Path(disc) / "a30" / "vehpaths.bin").exists())
            self.assertEqual((Path(disc) / "a30" / "vehpaths.bin").read_bytes(), self.data)


class SourceRuleTests(unittest.TestCase):
    """src/level.c cannot be built on the host: the wiring is checked as source rules."""
    LEVEL = (ROOT / "src/level.c").read_text()

    def test_the_level_loads_the_paths_models_and_answers_the_script(self):
        for needle in ('map_file("vehpaths.bin")', "vehicle_paths_load(", "vehicle_type_kinematic(", "vehicle_pop_gone(", "campaign_object_end(",
                       "CAMP_VQ_REC_TIME", "CAMP_VEH_RECORDING", "CAMP_VEH_HOVER", "CAMP_VEH_CARGO", "CAMP_VEH_LOAD_MAGIC", "vehicle_cargo_unload(", "vehicle_cargo_load("):
            self.assertIn(needle, self.LEVEL, needle)

    def test_the_seat_marker_table_is_handed_to_the_cargo_pose(self):
        self.assertIn("vehicle_defs.seat_markers = &vehicle_seat_marker[0][0];", self.LEVEL)


if __name__ == "__main__":
    unittest.main()
