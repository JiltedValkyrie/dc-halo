"""MULTIPLAYER bot waypoint bake (tools/assets/mp_nav_bake.py -> mpnav.bin -> src/mp_nav.h mp_nav_parse; docs/archive/multiplayer/MP_PORT_PLAN.md S4).
A synthetic world through arena_bake's own floor / standable / ray code: a yard, a wall with one gap, a raised block reached only by a teleporter and left by a
drop. Checks the graph, the bin round trip and the C reader's routes. Run: python -m unittest tests.test_mp_nav_bake"""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
try:
    import arena_bake  # noqa: E402
    import mp_nav_bake as nb  # noqa: E402
except ImportError as e:   # numpy missing: the bake needs Windows Python with numpy
    arena_bake = nb = None
    IMPORT_ERROR = e

CC = shutil.which(os.environ.get("CC", "gcc"))


def sh4zam_include():
    for candidate in (ROOT / "third_party/sh4zam/include", Path(os.environ.get("SH4ZAM", "")) / "include"):
        if (candidate / "sh4zam/shz_sh4zam.h").exists():
            return candidate
    return None


if arena_bake:
    class World(arena_bake.Coll):
        """Yard 40 x 20 wu, floor z 0; wall x 19-21, y 0-14 (gap y 14-20), 5 high; block x 29.1-38.9, y 2.9-9.1, top z 2."""
        def __init__(self):
            pass

        def solid(self, p):
            x, y, z = p
            if not (0.0 <= x <= 40.0 and 0.0 <= y <= 20.0) or z < 0.0:
                return True
            if 19.0 <= x <= 21.0 and 0.0 <= y <= 14.0 and z < 5.0:
                return True
            return 29.1 <= x <= 38.9 and 2.9 <= y <= 9.1 and z < 2.0

SEEDS = [(2.0, 2.0, 0.0), (34.0, 6.0, 2.0)]
TELEPORT = [((6.0, 6.0, 0.0), (34.0, 6.0, 2.0))]


@unittest.skipIf(nb is None, "tools/assets/arena_bake.py needs numpy")
class Bake(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.nodes, cls.out, cls.step = nb.build(World(), SEEDS, arena_bake.standable, TELEPORT)

    def test_graph(self):
        self.assertEqual(self.step, 2.0, "the finest step fits")
        self.assertLessEqual(len(self.nodes), nb.MP_NAV_MAX)
        tops = [n for n in self.nodes if abs(n[2] - 2.0) < 0.05]
        self.assertEqual(len(tops), 5 * 3, "the block top: x 30..38, y 4..8")
        kinds = [k for row in self.out for _, k, _ in row]
        self.assertEqual(kinds.count(nb.LINK_TELEPORT), 1)
        self.assertGreater(kinds.count(nb.LINK_DROP), 0, "drops off the block")
        for i, row in enumerate(self.out):   # no walk link climbs the block; no link through the wall
            for to, kind, _ in row:
                a, b = self.nodes[i], self.nodes[to]
                if kind == nb.LINK_WALK:
                    self.assertLessEqual(abs(b[2] - a[2]), nb.STEP_UP + 1e-6)
                if kind != nb.LINK_TELEPORT and b[1] < 14.0:
                    self.assertFalse(a[0] < 19.0 < b[0] or b[0] < 19.0 < a[0], f"link {a} -> {b} through the wall")

    def test_cap_coarsens(self):
        nodes, _, step = nb.build(World(), SEEDS, arena_bake.standable, TELEPORT, max_nodes=80)
        self.assertLessEqual(len(nodes), 80)
        self.assertGreater(step, 2.0)

    def test_round_trip_and_reader(self):
        data = nb.pack(self.nodes, self.out)
        nodes, out = nb.unpack(data)
        self.assertEqual(len(nodes), len(self.nodes))
        self.assertEqual([[(t, k) for t, k, _ in r] for r in out], [[(t, k) for t, k, _ in r] for r in self.out])
        inc = sh4zam_include()
        if not CC or not inc:
            self.skipTest("needs a host compiler and SH4ZAM")
        with tempfile.TemporaryDirectory() as tmp:
            exe, f = Path(tmp) / "n.exe", Path(tmp) / "mpnav.bin"
            subprocess.run([CC, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(inc), str(ROOT / "tests/mp_navbin_test.c"),
                            "-lm", "-o", str(exe)], check=True)
            f.write_bytes(data)
            pts = ["6", "6", "0", "34", "6", "2",      # onto the block: the teleporter
                   "34", "6", "2", "34", "14", "0"]    # off it: a drop
            lines = subprocess.run([str(exe), str(f), *pts], capture_output=True, text=True, check=True).stdout.splitlines()
            self.assertEqual(lines[0], f"nodes {len(self.nodes)} links {sum(len(r) for r in self.out)}")
            tele = lines[1].split()
            self.assertTrue(int(tele[3]) & (1 << nb.LINK_TELEPORT), "the teleporter")
            drop = lines[2].split()
            self.assertTrue(int(drop[3]) & (1 << nb.LINK_DROP), "a drop")
            # no teleporter: round the wall by the gap, walks only (with it, teleport + drop is shorter than the straight line)
            nodes, out, _ = nb.build(World(), SEEDS, arena_bake.standable, ())
            f.write_bytes(nb.pack(nodes, out))
            walk = subprocess.run([str(exe), str(f), "2", "2", "0", "26", "2", "0"], capture_output=True, text=True, check=True).stdout.splitlines()[1].split()
            self.assertGreater(int(walk[1]), 0)
            self.assertGreater(float(walk[2]), 24.0 + 1.0, "longer than straight: by the gap")
            self.assertEqual(int(walk[3]), 1 << nb.LINK_WALK)
            f.write_bytes(data)
            f.write_bytes(data[:-1])
            self.assertEqual(subprocess.run([str(exe), str(f)], capture_output=True, text=True, check=True).stdout.strip(), "parse -1")
            f.write_bytes(b"MPN2" + data[4:])
            self.assertEqual(subprocess.run([str(exe), str(f)], capture_output=True, text=True, check=True).stdout.strip(), "parse -1")


if __name__ == "__main__":
    unittest.main()
