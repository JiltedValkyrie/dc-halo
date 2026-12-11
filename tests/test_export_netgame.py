"""MULTIPLAYER map data (tools/assets/export_netgame.py -> mpgame.bin -> src/mp_netgame.h; docs/archive/multiplayer/MP_PORT_PLAN.md S4).
Synthetic scenario rows: pack / unpack round trip, the C reader's view of the same file, the reader's refusals, the scenario walk over fake tag nodes.
The real-map check (her ISO through halotags) runs only with MP_ISO_TESTS=1 (it reads a 20 MB map). Run: python -m unittest tests.test_export_netgame"""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import export_netgame as ng  # noqa: E402

CC = shutil.which(os.environ.get("CC", "gcc"))


def sh4zam_include():
    for candidate in (ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include", Path(os.environ.get("SH4ZAM", "")) / "include"):
        if (candidate / "sh4zam/shz_sh4zam.h").exists():
            return candidate
    return None


ROWS = (
    [((1.0, 2.0, 3.0), 0.5, 0, 0, (12, 0, 0, 0)), ((-4.0, 5.5, 0.25), 3.0, 1, 0, (2, 13, 0, 0))],
    [((10.0, 0.0, 1.0), 0.0, 6, 3, ), ((20.0, 0.0, 1.0), 0.0, 7, 3), ((30.0, 0.0, 1.0), 0.0, 6, 4), ((0.0, 9.0, 0.0), 0.0, 0, 0)],
    [((7.0, 8.0, 9.0), 1.5, (12, 0, 0, 0), -1, 0, 0, 0), ((1.0, 1.0, 1.0), 0.0, (2, 0, 0, 0), 0, 45, 1, 1), ((2.0, 2.0, 2.0), 0.0, (12, 0, 0, 0), -1, 0, 0, -1)],
    [(0, [(1.0, 0)]), (120, [(0.5, 1), (0.5, 2)])],
    ["weapons\\assault rifle\\assault rifle", "weapons\\rocket launcher\\rocket launcher", "powerups\\active camouflage"],
)
IDENTITY = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0))


class PackFormat(unittest.TestCase):
    def test_round_trip(self):
        data = ng.pack(*ROWS)
        self.assertEqual(len(data), 24 + 2 * 28 + 4 * 20 + 3 * 32 + 2 * 8 + 3 * 8 + 3 * 64)
        starts, flags, items, colls, paths = ng.unpack(data)
        self.assertEqual(starts, ROWS[0])
        self.assertEqual(flags, ROWS[1])
        self.assertEqual([(i[0], i[1], tuple(i[2]), *i[3:]) for i in items], ROWS[2])
        self.assertEqual(colls, ROWS[3])
        self.assertEqual(paths, ROWS[4])

    def test_teleporter_pairs(self):
        self.assertEqual(ng.teleporter_pairs(ROWS[1]), [(0, 1)], "usage 3 pairs; usage 4 has no target")

    def test_refusals(self):
        with self.assertRaises(ValueError):
            ng.pack([], [], [], [], ["x" * 64])
        with self.assertRaises(ValueError):
            ng.unpack(b"MPG2" + bytes(16))


class Reader(unittest.TestCase):
    def setUp(self):
        inc = sh4zam_include()
        if not CC or not inc:
            self.skipTest("needs a host compiler and SH4ZAM")
        self.tmp = tempfile.TemporaryDirectory()
        self.exe = Path(self.tmp.name) / "r.exe"
        subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(inc), str(ROOT / "tests/mp_netgame_test.c"),
                        "-lm", "-o", str(self.exe)], check=True)

    def tearDown(self):
        self.tmp.cleanup()

    def read(self, data):
        f = Path(self.tmp.name) / "mpgame.bin"
        f.write_bytes(data)
        return subprocess.run([str(self.exe), str(f)], capture_output=True, text=True, check=True).stdout.splitlines()

    def test_reader_sees_the_rows(self):
        out = self.read(ng.pack(*ROWS))
        self.assertEqual(out[0], "counts 2 4 3 2 3 3")
        self.assertEqual(out[1], "start 1.000 2.000 3.000 0.500 0 0 12 0 0 0")
        self.assertEqual(out[2], "start -4.000 5.500 0.250 3.000 1 0 2 13 0 0")
        self.assertEqual(out[3:7], ["flag 10.000 0.000 1.000 6 3 -> 1", "flag 20.000 0.000 1.000 7 3 -> -1", "flag 30.000 0.000 1.000 6 4 -> -1",
                                    "flag 0.000 9.000 0.000 0 0 -> -1"])
        self.assertEqual(out[8], "item 1.000 1.000 1.000 2 0 0 0 0 45 1 1")
        self.assertEqual(out[10], "coll 0 1.000:weapons\\assault rifle\\assault rifle")
        self.assertEqual(out[11], "coll 120 0.500:weapons\\rocket launcher\\rocket launcher 0.500:powerups\\active camouflage")
        box, wedge = ((0, (1.0, 2.0, 3.0), (1.0, 2.0, 3.0), IDENTITY, (1.0, 1.0, 2.0), (0.0, 0.0, 1.0), 0, 0, 0, 0, 8, 4),   # #589 a Map Pack map's lifts
                      (2, (1.0, 2.0, 3.0), (0.0, 0.0, 1.0), IDENTITY, (1.0, 1.0, 2.0), (0.0, 0.0, 1.0), 0, 0, 0, 0, 8, 4))
        kill = ((10.0, 0.0, 0.0), (1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0),
                (2.0, 2.0, 2.0))   # a kill box: origin, forward, left, up, extent
        data = ng.pack(*ROWS, lifts=[box, wedge], kills=[kill])
        self.assertEqual(self.read(data)[12:], ["lift 0 1.000 2.000 3.000 in 1 up 1",
                                                "lift 2 1.000 2.000 3.000 in 1 up 0",
                                                "kill 10.000 0.000 0.000 in 1 out 0"])
        self.assertEqual(ng.unpack_kills(data), [kill])
        self.assertEqual(ng.unpack(data)[4], ROWS[4])
        self.assertEqual(ng.unpack_lifts(data)[1][:3], (2, (1.0, 2.0, 3.0), (0.0, 0.0, 1.0)))
        at = len(data) - ng.KILL.size - ng.LIFT.size
        bad = data[:at] + bytes([3]) + data[at + 1:]
        self.assertEqual(self.read(bad), ["parse -1"], "an unknown shape")

    def test_reader_refuses_bad_files(self):
        good = ng.pack(*ROWS)
        self.assertEqual(self.read(good[:-1]), ["parse -1"], "short")
        self.assertEqual(self.read(good + b"\0"), ["parse -1"], "long")
        self.assertEqual(self.read(b"MPG2" + good[4:]), ["parse -1"], "magic")
        bad_coll = ng.pack(ROWS[0], ROWS[1], [((0.0, 0.0, 0.0), 0.0, (12, 0, 0, 0), -1, 0, 0, 5)], ROWS[3], ROWS[4])
        self.assertEqual(self.read(bad_coll), ["parse -1"], "item collection out of range")
        bad_path = ng.pack(ROWS[0], ROWS[1], [], [(0, [(1.0, 7)])], ROWS[4])
        self.assertEqual(self.read(bad_path), ["parse -1"], "permutation path out of range")


class FakeDep:
    def __init__(self, path, node=None):
        self.path, self.tag = path, (type("T", (), {"node": node})() if node is not None else None)

    def __bool__(self):
        return self.path is not None


class ScenarioWalk(unittest.TestCase):
    def test_from_scenario(self):
        ar = FakeDep("weapons\\assault rifle\\assault rifle")
        coll = {"default spawn time": 0, "permutations": [{"weight": 1.0, "item": ar}]}
        scn = {
            "player starting locations": [{"position": (1.0, 2.0, 3.0), "facing": 0.5, "team index": 0xFFFF, "bsp index": 0,
                                           "type 0": "all except race and ctf", "type 1": "none", "type 2": "none", "type 3": "none"}],
            "netgame flags": [{"position": (0.0, 0.0, 0.0), "facing": 0.0, "type": "teleport from", "usage id": 1},
                              {"position": (5.0, 0.0, 0.0), "facing": 0.0, "type": "teleport to", "usage id": 1}],
            "netgame equipment": [{"position": (3.0, 3.0, 0.0), "facing": 0.0, "type 0": "all games", "type 1": "none", "type 2": "none", "type 3": "none",
                                   "team index": 0xFFFF, "spawn time": 0, "flags": 0, "item collection": FakeDep("ar coll", coll)},
                                  {"position": (4.0, 3.0, 0.0), "facing": 0.0, "type 0": "slayer", "type 1": "none", "type 2": "none", "type 3": "none",
                                   "team index": 1, "spawn time": 30, "flags": 1, "item collection": FakeDep("ar coll", coll)}],
        }
        starts, flags, items, colls, paths = ng.from_scenario(scn)
        self.assertEqual(starts, [((1.0, 2.0, 3.0), 0.5, -1, 0, (14, 0, 0, 0))])
        self.assertEqual([f[2] for f in flags], [6, 7])
        self.assertEqual(ng.teleporter_pairs(flags), [(0, 1)])
        self.assertEqual([i[-1] for i in items], [0, 0], "one collection, shared")
        self.assertEqual(items[0][2], (12, 0, 0, 0))
        self.assertEqual(colls, [(0, [(1.0, 0)])])
        self.assertEqual(paths, ["weapons\\assault rifle\\assault rifle"])
        ng.unpack(ng.pack(starts, flags, items, colls, paths))


class RealMaps(unittest.TestCase):
    """Her ISO, through halotags: the probe's counts of 2026-11-02 (plan section 1)."""

    def test_bloodgulch_and_hangemhigh(self):
        if os.environ.get("MP_ISO_TESTS") != "1":
            self.skipTest("MP_ISO_TESTS=1 reads the maps from her ISO (HALO_XISO)")
        import halotags
        for name, starts_slayer, items, pairs in (("bloodgulch", 16, 35, 2), ("hangemhigh", 28, 45, 0)):
            m = halotags.load_map(name)
            s, f, i, c, p = ng.from_scenario(m.tags[m.scenario_id & 0xFFFF].node)
            slayer = sum(1 for row in s if any(t in (2, 12, 13, 14) for t in row[4]))
            self.assertGreaterEqual(slayer, starts_slayer, name)   # the probe counted one type row; 'all games' rows may add to it
            self.assertEqual((len(i), len(ng.teleporter_pairs(f))), (items, pairs), name)
            ng.unpack(ng.pack(s, f, i, c, p))


if __name__ == "__main__":
    unittest.main()
