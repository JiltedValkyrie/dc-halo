"""The baked OpenCE door collision: a crouched body passes under the half-closed gate, a standing one does not."""
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))
from test_object_collision_convert import coll_tag, dcmd  # noqa: E402
sys.path.insert(0, str(ROOT / "tools/assets"))
import collision_parts as cparts  # noqa: E402


class DoorCollisionTests(unittest.TestCase):
    def test_one_part_per_node(self):
        """OpenCE collision_models.c collision_model_test_vector: one bsp per node (bsps[0] on the DC), region NONE skipped."""
        raw, nodes = coll_tag([(0, [1, 2]), (-1, [1]), (0, [3, 1, 1])])
        parts = cparts.node_parts(raw, nodes, cparts.node_world(dcmd([(0, 0, 0)] * 3)))
        self.assertEqual([p[0] for p in parts], [0, 2])
        self.assertEqual([struct.unpack_from("<I", p[2], 8)[0] for p in parts], [1, 3])

    def test_baked_layout(self):
        pak = ROOT / "assets_build/a10/campaign/doorcoll.pak"
        if not pak.exists():
            self.skipTest("doorcoll.pak not baked")
        data = pak.read_bytes()
        self.assertEqual(data[:4], b"DCDC")
        count, = struct.unpack_from("<I", data, 4)
        rows = [struct.unpack_from("<3I", data, 8 + 12 * i) for i in range(count)]
        total = sum(r[2] for r in rows)
        for i in range(total):
            offset, size = struct.unpack_from("<2I", data, 8 + 12 * count + 56 * i + 48)
            self.assertEqual(offset % 16, 0)
            self.assertEqual(data[offset:offset + 4], b"DCCB")
            self.assertLessEqual(offset + size, len(data))

    def test_runtime(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host compiler unavailable")
        pak = ROOT / "assets_build/a10/campaign/doorcoll.pak"
        if not pak.exists():
            self.skipTest("doorcoll.pak not baked (tools/assets/convert_door_collision.py)")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "door_collision_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Dmemalign(a,n)=malloc(n)",
                            "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/sh4zam/include"),
                            str(ROOT / "tests/door_collision_test.c"), str(ROOT / "src/devices.c"),
                            str(ROOT / "src/collision.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe), str(pak)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("passed", run.stdout)
