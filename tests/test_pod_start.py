"""a30 start (user boot report 2026-10-19: "pod left of Chief, collision stays, cannot move anywhere but forward").

Finding: not stale collision. The scenario puts the player start (31.6467, -103.456, facing 94.8 degrees = north) INSIDE the hollow hull of the
scenery pod_of_death (lifepod_crashed, objcoll model 29): the hull is the only blocker, it is built from the same coll tag and the same placement
matrix the renderer uses, its open end faces the start's heading, and vehicles (the held intro pods) never block the player.
Needs assets_build/a30 (bsp/a30_a.dcc, campaign/objcoll.pak, placements.json) and host gcc; skips otherwise.
"""
import json
import math
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
A30 = ROOT / "assets_build" / "a30"
START = (31.646699905395508, -103.45600128173828, 58.71149826049805)   # inventory.json "player starting locations"[0]
FACING = 1.6545493602752686
POD = 29   # scenery\vehicles\lifepod_crashed\lifepod_crashed
HULL_LO, HULL_HI = (-1.37, -0.82, -0.15), (2.09, 0.82, 1.14)   # node 0 coll bsp, model space (bind pose), see docs/archive/feature/VEHICLES.md


def reach(mode, tmp):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    exe = Path(tmp) / "pod_start.exe"
    build = subprocess.run([cc, "-O1", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/pod_start_test.c"), str(ROOT / "src/objcoll.c"), str(ROOT / "src/collision.c"), str(ROOT / "src/actor_mover.c"), str(ROOT / "src/bipmove.c"), "-lm", "-o", str(exe)],
                           capture_output=True, text=True)
    assert build.returncode == 0, build.stderr
    rows = json.loads((A30 / "placements.json").read_text())
    pl = Path(tmp) / "scenery.txt"
    pl.write_text("".join("%d %f %f %f %f %f %f\n" % (e["model_tag"], *e["pos"], *e["rot"])
                          for e in rows if e["kind_id"] in (0, 6, 7) and e["model_tag"] is not None))
    run = subprocess.run([str(exe), str(A30 / "bsp/a30_a.dcc"), str(A30 / "campaign/objcoll.pak"), str(pl), str(mode), *map(str, START), str(A30 / "bsp/a30_a.dcm"), str(A30 / "campaign/objfeat.pak")],   # K2: the body is the player on OpenCE's mover, as the game runs it; stage 6: the scenery is a feature source of the same pass, no lip step
                         capture_output=True, text=True)
    assert run.returncode == 0, run.stdout + run.stderr
    return {float(l.split()[1]): float(l.split()[2]) for l in run.stdout.splitlines() if l.startswith("reach")}


class PodStart(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        need = [A30 / "bsp/a30_a.dcc", A30 / "bsp/a30_a.dcm", A30 / "campaign/objcoll.pak", A30 / "campaign/objfeat.pak", A30 / "placements.json"]
        if not all(p.exists() for p in need) or not shutil.which(os.environ.get("CC", "gcc")):
            raise unittest.SkipTest("a30 assets or host gcc missing")
        with tempfile.TemporaryDirectory() as tmp:
            cls.free, cls.all, cls.pod = reach(0, tmp), reach(1, tmp), reach(2, tmp)
        cls.rows = json.loads((A30 / "placements.json").read_text())

    def test_start_is_inside_the_pod_hull_box(self):
        pod = next(e for e in self.rows if e["name"] == "pod_of_death")
        self.assertEqual(pod["model_tag"], POD)
        yaw = pod["rot"][0]
        dx, dy = START[0] - pod["pos"][0], START[1] - pod["pos"][1]
        local = (dx * math.cos(yaw) + dy * math.sin(yaw), -dx * math.sin(yaw) + dy * math.cos(yaw))   # yaw only: pitch and roll are 0.8 and 5 degrees
        self.assertTrue(HULL_LO[0] < local[0] < HULL_HI[0] and HULL_LO[1] < local[1] < HULL_HI[1], local)

    def test_without_scenery_the_south_half_is_free(self):   # the pod is what closes it (22.5 degrees meets a terrain bank at 2.6 wu: BSP, not scenery)
        for d in (180.0, 202.5, 225.0, 247.5, 270.0, 292.5, 315.0):
            self.assertGreater(self.free[d], 7.0, d)

    def test_the_pod_alone_closes_all_but_the_open_end(self):
        closed = [d for d, v in self.pod.items() if v < 0.5]
        self.assertGreaterEqual(len(closed), 8, self.pod)   # the south half and both sides are hull wall
        facing = math.degrees(FACING) % 360
        ahead = min(self.pod, key=lambda d: min(abs(d - facing), 360 - abs(d - facing)))
        self.assertGreater(self.pod[ahead], 5.0, (ahead, self.pod))   # the heading of the start leads out
        for d in (202.5, 247.5, 270.0, 292.5):
            self.assertLess(self.pod[d], 0.5, d)
        # 180 deg leans 0.15 toward the open hatch (local -x): the pod's 5 smooth boxes (simple_collision.json, 5bf55df) let the body slide along the side wall for 8 wu * 0.15 = 1.2 wu,
        # where the full hull's seat pockets stopped it at once. The hatch is 2.27 wu from the start (hull x -1.37, start x 0.90): a slide short of 2.0 never reaches it, so no wall is open.
        self.assertLess(self.pod[180.0], 2.0, self.pod)

    def test_no_other_scenery_blocks_the_start(self):
        for d in self.all:   # all scenery together moves the body exactly as the pod alone does (trees and rocks start 8 wu and more away)
            self.assertAlmostEqual(self.all[d], self.pod[d], delta=0.35, msg=d)

    def test_vehicles_never_block_the_player(self):
        src = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
        self.assertEqual(src.count("coll_set_extra(objcoll_trace)"), 1)   # the only world hook is the scenery one: held pods are not solid
        self.assertNotIn("vehicle_solid", src)


class PodInterior(unittest.TestCase):
    """The interior of the pod is invisible when the low LOD draws: only the near geometry of lifepod_crashed carries the interior shaders
    (docs/archive/feature/VEHICLES.md "a30 start inside pod_of_death"), so level.c keeps the near mesh while the camera is inside the model's box."""

    def test_only_the_near_geometry_has_the_interior(self):
        import struct
        pak, info = A30 / "models.pak", A30 / "models.json"
        if not pak.exists() or not info.exists():
            self.skipTest("a30 models missing")
        shaders = next(r for r in json.loads(info.read_text()) if r["tag"] == POD)["shaders"]
        data = pak.read_bytes()
        count = struct.unpack_from("<I", data, 4)[0]
        row = next(struct.unpack_from("<III", data, 8 + 12 * i) for i in range(count) if struct.unpack_from("<I", data, 8 + 12 * i)[0] == POD)
        blob = data[row[1]:row[1] + row[2]]
        offs = struct.unpack_from("<9I", blob, 36)
        geoms = [struct.unpack_from("<HH", blob, offs[5] + 8 * g) for g in range(struct.unpack_from("<H", blob, 14)[0])]
        used = [{shaders[struct.unpack_from("<h", blob, offs[6] + 40 * p)[0]].rsplit("\\", 1)[-1] for p in range(f, f + c)} for f, c in geoms]
        near, far = used
        self.assertTrue({"interior_vinyl", "interior_metal", "interior_seats"} <= near, near)
        self.assertFalse(any(n.startswith("interior_") for n in far), far)

    def test_level_keeps_the_near_mesh_inside_the_box(self):
        src = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn("mode == IMPOSTOR_DRAW_FAR && far_scenery(pl) && impostor_camera_inside(", src)


if __name__ == "__main__":
    unittest.main()
