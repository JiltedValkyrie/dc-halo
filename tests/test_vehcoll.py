"""VEHICLES B piece 1: ship hulls are solid to the player and the actors (docs/archive/feature/VEHICLES.md "Ship collision").

* The bake (tools/assets/convert_vehicle_collision.py): vehcoll.pak / vehfeat.pak on disk match a fresh bake, one row per DCVH type, parts only for the SOLID families
  (Banshee, Warthogs, Ghost, Wraith, Scorpion, gun turret; NOT the Pelican and c_dropship since 2026-10-29), nothing for the lifepod and prop rows.
* The runtime (tests/vehcoll_test.c over src/vehcoll.c, src/bipmove.c, src/vehicle.c): every built vehicle map, real files.
* The level wiring (src/level.c cannot be built on the host): source rules.
Nothing here touches a user directory: the harness lives in a temporary directory; assets_build is only read.
"""
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import collision_parts as cparts  # noqa: E402
import convert_vehicle_collision as cvc  # noqa: E402
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import export_vehicles as ev   # noqa: E402
else:
    ev = None

CC = shutil.which(os.environ.get("CC", "gcc"))
MAPS = ("a30", "a50", "b30", "b40", "c40", "d40")
BASE = ["-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/sh4zam/include"), "-I" + str(ROOT / "third_party/sh4der-core/include"), "-I" + str(ROOT / "third_party/sh4dow-dc/include"),
        "-Dmemalign(a,n)=malloc(n)"]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def built(name):
    d = ROOT / "assets_build" / name
    return d if (d / "vehicles.bin").exists() and (d / "vehcoll.pak").exists() and (d / "tags.pak").exists() else None


def marker_lines(directory):
    """'seat <type> <seat> pos r[9]' per DCVH seat whose marker the type's DCMD model has (level.c vehicle_markers_setup: bind[node] * marker), 'jeep <type>' per Warthog (human jeep class, warthog / rwarthog tag)."""
    model = ev.unpack((directory / "vehicles.bin").read_bytes())
    pak = (directory / "models.pak").read_bytes()
    report = __import__("json").loads((directory / "vehicles.json").read_text())["report"]["types"]
    count, = struct.unpack_from("<I", pak, 4)
    blobs = {}
    for i in range(count):
        tag, offset, size = struct.unpack_from("<III", pak, 8 + 12 * i)
        blobs[tag] = pak[offset:offset + size]
    lines = []
    for t, (row, rep) in enumerate(zip(model["types"], report)):
        if row["vehicle_type"] == ev.VEHICLE_TYPES.index("human jeep") and rep["path"].lower().startswith(("vehicles\\warthog\\", "vehicles\\rwarthog\\")):
            lines.append(f"jeep {t}")   # piece 2: the Warthogs are baked solid (b30_falling_box is a jeep-class prop and stays without parts)
        blob = blobs[rep["model_tag"]]
        world = cparts.node_world(blob)
        nmarkers, = struct.unpack_from("<H", blob, 6)
        markers_at = struct.unpack_from("<9I", blob, 36)[3]
        for s in range(row["seat_count"]):
            seat = model["seats"][row["first_seat"] + s]
            k = seat["marker_index"]
            if k < 0 or k >= nmarkers:
                continue
            node, = struct.unpack_from("<h", blob, markers_at + 68 * k + 32)
            q = struct.unpack_from("<4f", blob, markers_at + 68 * k + 36)
            p = struct.unpack_from("<3f", blob, markers_at + 68 * k + 52)
            if node < 0 or node >= len(world):
                continue
            m = cparts.matmul(world[node], cparts.local_matrix(q, p))
            cols = [m[r][c] for c in range(3) for r in range(3)]
            lines.append(f"seat {t} {s} " + " ".join(f"{x:.6f}" for x in [m[0][3], m[1][3], m[2][3], *cols]))
    return "\n".join(lines) + "\n"


@unittest.skipUnless(INVADER, invader_defs.REASON)
class BakeTests(unittest.TestCase):
    def test_paks_match_a_fresh_bake(self):
        ran = 0
        for name in MAPS:
            d = built(name)
            if not d:
                continue
            ran += 1
            types = cvc.collect(d)
            pak, feat = cvc.build(types)
            self.assertEqual(pak, (d / "vehcoll.pak").read_bytes(), f"{name}: vehcoll.pak is stale (python tools/assets/convert_vehicle_collision.py --map {name})")
            self.assertEqual(feat, (d / "vehfeat.pak").read_bytes(), name)
            model = ev.unpack((d / "vehicles.bin").read_bytes())
            self.assertEqual(len(types), len(model["types"]), f"{name}: one vehcoll row per DCVH type")
            for (label, _, found), row in zip(types, model["types"]):
                solid = label.lower().startswith(cvc.SOLID)
                if not solid:
                    self.assertEqual(found, [], f"{name} {label}: not staged as solid, must have no parts")
                if label.lower().startswith(("vehicles\\warthog\\", "vehicles\\rwarthog\\")):
                    self.assertTrue(found, f"{name} {label}: the Warthog hull is solid since piece 2 (bipeds collide with it, exit spots test it)")
            self.assertTrue(any(found for *_, found in types), f"{name}: no solid ship")
        if not ran:
            self.skipTest("no built vehicle map with vehcoll.pak")

    def test_header_layout(self):
        pak, feat = cvc.build([("a", 0, []), ("b", 0, [])])
        self.assertEqual(pak[:4], b"DCVC")
        self.assertEqual(struct.unpack_from("<3I", pak, 4), (1, 2, 0))
        self.assertEqual(struct.unpack_from("<4I", pak, 16), (0, 0, 0, 0))
        self.assertEqual(feat[:4], b"DCOF")


@unittest.skipUnless(CC, "no host C compiler")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class RuntimeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = Path(cls.tmp.name) / ("vehcoll_test.exe" if os.name == "nt" else "vehcoll_test")
        cls.env = dict(os.environ, PATH=str(Path(CC).parent) + os.pathsep + os.environ.get("PATH", ""))
        subprocess.run([CC, *BASE, str(ROOT / "tests/vehcoll_test.c"), str(ROOT / "src/vehcoll.c"), str(ROOT / "src/bipmove.c"), str(ROOT / "src/collision.c"),
                        str(ROOT / "src/objcoll.c"), "-lm", "-o", str(cls.exe)], cwd=ROOT, env=cls.env, check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_ships_are_solid(self):
        ran = 0
        for name in MAPS:
            d = built(name)
            bsp = sorted((d / "bsp").glob("*.dcc")) if d else []
            if not d or not bsp or not bsp[0].with_suffix(".dcm").exists():
                continue
            ran += 1
            markers = Path(self.tmp.name) / f"{name}_markers.txt"
            markers.write_text(marker_lines(d))
            args = [str(self.exe), str(d / "vehicles.bin"), str(d / "vehcoll.pak"), str(d / "vehfeat.pak"), str(bsp[0]), str(bsp[0].with_suffix(".dcm")), str(markers)]
            if (d / "campaign/objfeat.pak").exists():
                args += [str(d / "campaign/objcoll.pak"), str(d / "campaign/objfeat.pak")]
            run = subprocess.run(args, cwd=ROOT, env=self.env, capture_output=True, text=True)
            print(f"\n[{name}]\n" + "\n".join(line for line in run.stdout.splitlines() if not line.startswith("ENTRY")))
            self.assertEqual(run.returncode, 0, name + "\n" + run.stdout + run.stderr)
            self.assertIn("0 failures", run.stdout, name)
        if not ran:
            self.skipTest("no built vehicle map")


@unittest.skipUnless(CC, "no host C compiler")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class GroundProbeTests(unittest.TestCase):
    """tests/ship_ground_probe.c: every baked path of a solid ship measured against the real collision BSPs (a report, docs/archive/feature/VEHICLES.md "Ship collision")."""

    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = Path(cls.tmp.name) / ("ship_ground_probe.exe" if os.name == "nt" else "ship_ground_probe")
        cls.env = dict(os.environ, PATH=str(Path(CC).parent) + os.pathsep + os.environ.get("PATH", ""))
        subprocess.run([CC, *BASE, str(ROOT / "tests/ship_ground_probe.c"), str(ROOT / "src/vehcoll.c"), str(ROOT / "src/bipmove.c"), str(ROOT / "src/collision.c"),
                        "-lm", "-o", str(cls.exe)], cwd=ROOT, env=cls.env, check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_every_ship_path_is_measured(self):
        ran = 0
        for name in MAPS:
            d = built(name)
            if not d or not (d / "vehpaths.bin").exists():
                continue
            ran += 1
            run = subprocess.run([str(self.exe), str(d / "vehicles.bin"), str(d / "vehpaths.bin"), str(d / "vehcoll.pak"), str(d / "vehfeat.pak"),
                                  *map(str, sorted((d / "bsp").glob("*.dcc")))], cwd=ROOT, env=self.env, capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, name + "\n" + run.stdout + run.stderr)
            print(f"\n[{name}]\n{run.stdout}")
            measured = int(re.search(r"MEASURED (\d+)", run.stdout).group(1))   # the Pelican and the dropship have no hull since 2026-10-29: a map with only those (a50) measures none
            self.assertGreaterEqual(measured, 0, name)
            self.assertNotIn("UNPLACED", run.stdout, name)
            for line in run.stdout.splitlines():   # the baked Banshee flights (recording 900+) never touch the world
                if line.startswith("PATH") and int(line.split()[5]) >= 900:
                    self.assertIn("PEN 0.000", line, name)
        if not ran:
            self.skipTest("no built map with vehpaths.bin")


def level_function(name):
    """The text of level.c's `static ... name(...) { ... }` (brace matched)."""
    m = re.search(r"^static [^\n(]*\b" + name + r"\(", LEVEL, re.M)
    i = LEVEL.index("{", m.start())
    depth = 0
    for j in range(i, len(LEVEL)):
        depth += {"{": 1, "}": -1}.get(LEVEL[j], 0)
        if depth == 0:
            return LEVEL[m.start():j + 1] + "\n"
    raise AssertionError(name)


@unittest.skipUnless(CC, "no host C compiler")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class ExitSpotTests(unittest.TestCase):
    """#284 (her b40 boot 2026-11-13, after 5e1c104f: leaving the Warthog left the Chief in its hull, stuck): tests/exit_spot_test.c runs level.c's own exit spot
    (vehicle_exit_fit / vehicle_exit_spot_of, pasted here) on every built map's real hulls and seat markers, each solid type parked on a flat floor. Every seat's spot is
    outside the hull and the mover walks off it, and no spot vehicle_exit_fit accepts on a 0.1 wu grid around the hull has the mover's pill in a part (the radial sphere
    sweep of 5e1c104f passed spots beside a fender or a wheel arch: 6 types on b40 failed before vehicle_hull_pill)."""

    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        tmp = Path(cls.tmp.name)
        (tmp / "exit_spot_level.inc").write_text("".join(level_function(n) for n in (
            "vehicle_hull_solid", "vehicle_hull_inside", "vehicle_hull_pill", "vehicle_exit_sphere_touches", "vehicle_exit_fit", "vehicle_exit_spot_of")))
        cls.exe = tmp / ("exit_spot_test.exe" if os.name == "nt" else "exit_spot_test")
        cls.env = dict(os.environ, PATH=str(Path(CC).parent) + os.pathsep + os.environ.get("PATH", ""))
        subprocess.run([CC, *BASE, "-I" + str(tmp), str(ROOT / "tests/exit_spot_test.c"), str(ROOT / "src/vehcoll.c"), str(ROOT / "src/bipmove.c"),
                        str(ROOT / "src/collision.c"), str(ROOT / "src/objcoll.c"), "-lm", "-o", str(cls.exe)], cwd=ROOT, env=cls.env, check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_exit_spots_are_free_to_the_mover(self):
        ran = 0
        for name in MAPS:
            d = built(name)
            bsp = sorted((d / "bsp").glob("*.dcc")) if d else []
            if not d or not bsp or not bsp[0].with_suffix(".dcm").exists():
                continue
            ran += 1
            markers = Path(self.tmp.name) / f"{name}_markers.txt"
            markers.write_text(marker_lines(d))
            run = subprocess.run([str(self.exe), str(d / "vehicles.bin"), str(d / "vehcoll.pak"), str(d / "vehfeat.pak"), str(bsp[0]), str(bsp[0].with_suffix(".dcm")),
                                  str(markers)], cwd=ROOT, env=self.env, capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, name + "\n" + run.stdout + run.stderr)
            self.assertIn(" 0 failures", run.stdout, name)
        if not ran:
            self.skipTest("no built vehicle map")

    def test_exit_fit_runs_the_mover_test(self):
        fit = level_function("vehicle_exit_fit")
        self.assertIn("if (vehicle_hull_pill(c->vi, pos)) return 0;", fit)
        self.assertLess(fit.index("vehicle_exit_sphere_touches(c, head)"), fit.index("vehicle_hull_pill(c->vi, pos)"))
        self.assertIn("vehcoll_pill_inside(&vehicle_coll, &vehicles, &vehicle_defs, vi, base, COLL_HEAD, COLL_RADIUS)", level_function("vehicle_hull_pill"))


@unittest.skipUnless(INVADER, invader_defs.REASON)
class LevelGlueTests(unittest.TestCase):
    def test_level_loads_the_hulls_and_feeds_the_mover(self):
        for symbol in ("vehcoll_load(", "vehcoll_gather(", "vehcoll_free("):
            self.assertTrue(symbol in LEVEL, f"level.c does not call {symbol}")

    def test_boarding_and_riding_units_skip_their_vehicle(self):
        for symbol in ("bipmove_set_ignore_object(", "VEHCOLL_IGNORE_BASE"):
            self.assertTrue(symbol in LEVEL, f"level.c has no {symbol}")


if __name__ == "__main__":
    unittest.main()
