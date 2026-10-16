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

    def test_pack_parts_door(self):
        self.assertEqual(cparts.PART.size, 56)
        self.assertEqual(cparts.PART_DOOR.size, 88)
        ident = [[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0]]
        end = 8 + 2 * 88
        table, pad, body = cparts.pack_parts([(ident, b"x" * 5, 3, 0, -1, -2, -3, 1, 2, 3), (ident, b"y" * 16, 4, 0, 0, 0, 0, 1, 1, 1)],
                                             end, cparts.PART_DOOR)
        self.assertEqual(len(table), 176)
        at = (end + 15) & ~15
        self.assertEqual(len(pad), at - end)
        self.assertEqual(struct.unpack_from("<2IiI6f", table, 48), (at, 5, 3, 0, -1, -2, -3, 1, 2, 3))
        self.assertEqual(struct.unpack_from("<2I", table, 88 + 48), (at + 16, 16))
        t56, _, _ = cparts.pack_parts([(ident, b"z")], 8)
        self.assertEqual(len(t56), 56)

    def test_baked_layout(self):
        pak = ROOT / "assets_build/a10/campaign/doorcoll.pak"
        if not pak.exists():
            self.skipTest("doorcoll.pak not baked")
        data = pak.read_bytes()
        self.assertEqual(data[:4], b"DCD2")
        count, = struct.unpack_from("<I", data, 4)
        rows = [struct.unpack_from("<3I", data, 8 + 12 * i) for i in range(count)]
        total = sum(r[2] for r in rows)
        for i in range(total):
            offset, size = struct.unpack_from("<2I", data, 8 + 12 * count + 88 * i + 48)
            self.assertEqual(offset % 16, 0)
            self.assertEqual(data[offset:offset + 4], b"DCCB")
            self.assertLessEqual(offset + size, len(data))
            node, _pad, *bounds = struct.unpack_from("<iI6f", data, 8 + 12 * count + 88 * i + 56)
            self.assertGreaterEqual(node, 0)
            self.assertTrue(all(bounds[k] <= bounds[k + 3] for k in range(3)))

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
