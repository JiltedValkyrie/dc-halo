"""Closed-door portal gate (src/portal_door.h, docs/archive/graphics/CULLING.md "Closed doors"): the host unit test, the wiring in level.c, and the real a10a
data. The data tests build the real header into a shared library (tests/portal_door_test.c, -DPORTAL_DOOR_LIB), find the door that covers each
portal of the converted BSPs, replay the visibility flood (tests/bsp_replay.py) with those portals closed and ray trace the image the chunk sets draw
(BSP triangles with back face culling and the door models at their placements), so the gate and its leak rule are judged in pixels. They skip without assets_build."""
import ctypes
import json
import math
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))
A10 = ROOT / "assets_build" / "a10"
BSP = A10 / "bsp"
CC = shutil.which(os.environ.get("CC", "gcc"))
FLAGS = ["-std=gnu17", "-O2", "-Wall", "-Wextra", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include")]


class DecisionLogic(unittest.TestCase):
    @unittest.skipUnless(CC, "host compiler unavailable")
    def test_header_unit_test(self):
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "portal_door_test.exe"
            subprocess.run([CC, *FLAGS, "-ffast-math", str(ROOT / "tests/portal_door_test.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            subprocess.run([CC, *FLAGS, str(ROOT / "tests/portal_door_test.c"), "-lm", "-o", str(exe)], check=True)   # and without fast-math
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)


class LevelWiring(unittest.TestCase):
    """The run time half lives in level.c; its rules are asserted on the source (the pure half is the header above)."""
    @classmethod
    def setUpClass(cls):
        cls.src = (ROOT / "src/level.c").read_text(encoding="utf-8")

    def function(self, signature):
        start = self.src.index(signature)
        return self.src[start:self.src.index("\n}\n", start)]

    def test_walk_skips_a_gated_portal_before_it_recurses(self):
        walk = self.function("static void portal_walk(")
        gate = walk.index("door_gates_portal(portal_adj_items[li])")
        self.assertLess(walk.index("screen_rect("), gate, "only a portal the flood would have taken is counted")
        self.assertLess(gate, walk.rindex("portal_walk(other"))

    def test_gate_is_the_header_state_not_a_private_copy(self):
        gate = self.function("static int door_gates_portal(uint32_t portal) {")
        for needle in ("cinema_mode", "portal_door_closed(", "portal_door_in_reach(", "portal_door_eye_at(", "device_posable(", "DEVICE_F_REVERSED",
                       "->hidden", "->absent", "dev->valid", "dev->absent", "device_power_anim", "shz_vec3_magnitude_sqr(", "door_drawn[", "door_stamp",
                       "door_gate_seen |=", "portal_door_side("):
            self.assertIn(needle, gate)
        self.assertLess(gate.index("door_drawn["), gate.index("door_gate_seen |="), "a door not drawn whole last frame floods: the gate remembers nothing")
        posed = self.function("static int device_posed(")
        self.assertIn("dev->position != device_bind_position(dev) || dev->position_velocity != 0.0f", posed, "the gate mirrors device_posed")
        self.assertIn("dev->position", gate)
        self.assertIn("dev->position_velocity", gate)

    def test_build_runs_after_devices_and_reach_and_is_freed_with_the_bsp(self):
        load = self.function("static int load_models(const char *name) {")
        self.assertLess(load.index("devices_refresh_poses(1)"), load.index("portal_doors_build()"))
        self.assertLess(load.index("placement_visibility(&placements[i])"), load.index("portal_doors_build()"))
        self.assertIn("free(portal_door)", self.function("static void unload_bsp(void) {"))
        build = self.function("static void portal_doors_build(void) {")
        self.assertIn("campaign_mode", build)
        self.assertIn("cinema_mode", build)
        self.assertIn("portal_door_pick(", build)
        for needle in ("portal_door_plane_init(", "portal_door_leak_chunk(", "portal_door_leak_sphere(", "PORTAL_DOOR_SLOTS", "chunk_group_first", "placement_count"):
            self.assertIn(needle, build)

    def test_leak_rule_is_applied_to_the_chunk_list_and_to_objects(self):
        order = self.function("static void build_chunk_order(void) {")
        for needle in ("chunk_gate[i] & door_gate_seen", "vis_pvs_bits", "group_gate[g] & door_gate_seen", "door_leak_chunks"):
            self.assertIn(needle, order)
        self.assertIn("if (!wanted && !leak)", order)
        self.assertLess(order.index("if (!wanted && !leak)"), order.index("chunk_in_view("), "a leaked chunk still passes the frustum test")
        self.assertLess(order.index("chunk_cone"), order.index("chunk_in_view("), "and the facing cone")
        view = self.function("static int chunk_in_view(const bsp_chunk *c, uint32_t index, int leak) {")
        self.assertLess(view.index("if (!portal_rects_on || leak)"), view.index("screen_rect((const float (*)[3])q, 8, r)"), "the portal rectangle does not apply to it")
        self.assertLess(view.index("out[k] == 8"), view.index("if (!portal_rects_on || leak)"), "the plain frustum test does")
        walk = self.function("static void compute_visibility(void) {")
        self.assertLess(walk.index("memcpy(pvs_set, visible, sizeof(pvs_set));"), walk.index("vis_pvs_bits[c >> 5]"))
        self.assertLess(walk.index("vis_pvs_bits[c >> 5]"), walk.index("portal_walk(home, screen, 0, pvs_set)"), "the PVS bits are taken before the walk narrows it")
        models = self.function("static void draw_models(int translucent) {")
        self.assertIn("placement_gate[k] & door_gate_seen", models)
        self.assertEqual(models.count("!leaked"), 2, "a leaked static object skips the cluster test and the rectangle test, nothing else")

    def test_a_door_counts_as_drawn_only_when_every_part_was(self):
        models = self.function("static void draw_models(int translucent) {")
        regions = self.function("static void draw_regions(")
        self.assertIn("draw_part_missing = 1", regions)
        record = models[models.index("draw_part_missing = 0;"):]
        self.assertLess(record.index("draw_regions(sx_dm, mode == IMPOSTOR_DRAW_FAR, translucent, pl_variant_key(pl));"), record.index("door_drawn[placement_order[k].i] = door_stamp"))
        guard = record[record.index("draw_regions(sx_dm, mode == IMPOSTOR_DRAW_FAR"):record.index("door_drawn[placement_order[k].i] = door_stamp")]
        for needle in ("!translucent", "pl->kind == 5", "!draw_part_missing", "verts_left > 6"):
            self.assertIn(needle, guard)
        self.assertIn("door_stamp++", models[:models.index("for (uint32_t k = 0; k < placement_count; k++)")], "one stamp per opaque pass")

    def test_verbose_vis_row_shows_the_gates_and_fits(self):
        row = re.search(r'snprintf\(line,sizeof\(line\),"(VIS home[^"]*)"', self.src)
        self.assertIsNotNone(row)
        text = row.group(1)
        self.assertIn("clu ", text)       # clusters left by the portal rectangles: not "portals", which sit beside the gate counts
        self.assertIn("doors ", text)
        self.assertIn("leak ", text)
        self.assertNotIn("portals", text)
        shown = re.sub(r"%l?u|%d", "000", text)   # three digits each: a busy BSP
        self.assertLessEqual(len(shown), 96, shown)


# ---------------------------------------------------------------- real a10 data

def build_library(directory):
    ext = ".dll" if sys.platform == "win32" else ".so"
    lib = Path(directory) / ("portal_door_lib" + ext)
    subprocess.run([CC, "-shared", "-O2", "-ffast-math", "-DPORTAL_DOOR_LIB", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I" + str(ROOT / "third_party/SH4DER-PVR/include"),
                    str(ROOT / "tests/portal_door_test.c"), "-lm", "-o", str(lib)] + (["-static-libgcc"] if sys.platform == "win32" else []), check=True)
    return ctypes.CDLL(str(lib))


def rotation(yaw, pitch, roll):
    """level.c rotation(): Rz(yaw) Ry(pitch) Rx(roll), row major."""
    cy, sy, cp, sp, cr, sr = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch), math.cos(roll), math.sin(roll)
    return [cy * cp, cy * sp * sr - sy * cr, cy * sp * cr + sy * sr, sy * cp, sy * sp * sr + cy * cr, sy * sp * cr - cy * sr, -sp, cp * sr, cp * cr]


class Models:
    def __init__(self):
        self.pak = (A10 / "models.pak").read_bytes()
        count = struct.unpack_from("<I", self.pak, 4)[0]
        self.table = {}
        for k in range(count):
            tag, offset, size = struct.unpack_from("<III", self.pak, 8 + 12 * k)
            self.table[tag] = (offset, size)
        self.names = {m["tag"]: m["name"] for m in json.loads((A10 / "models.json").read_text())}
        self.cache = {}

    def blob(self, tag):
        if tag not in self.cache:
            offset, size = self.table[tag]
            self.cache[tag] = ctypes.create_string_buffer(self.pak[offset:offset + size], size)
        return self.cache[tag]

    def radius(self, tag):
        """level.c load_model: the bounding radius is the farthest vertex from the model origin, at least 0.1 wu."""
        offset, size = self.table[tag]
        d = self.pak[offset:offset + size]
        vc = struct.unpack_from("<I", d, 20)[0]
        vertex_off = struct.unpack_from("<9I", d, 36)[7]
        rows = [struct.unpack_from("<3f", d, vertex_off + 24 * k) for k in range(vc)]
        return max(0.1, max(math.sqrt(x * x + y * y + z * z) for x, y, z in rows))

    def kinds(self, tag):
        offset, size = self.table[tag]
        d = self.pak[offset:offset + size]
        shaders = struct.unpack_from("<8H", d, 4)[4]
        shader_off = struct.unpack_from("<9I", d, 36)[4]
        return [struct.unpack_from("<H", d, shader_off + 16 * i + 6)[0] for i in range(shaders)]


def machines(models, name):
    """The kind 5 rows of a10X.pl whose model is in models.pak: (row, tag, pos, rotation)."""
    pl = (BSP / (name + ".pl")).read_bytes()
    count = struct.unpack_from("<I", pl, 4)[0]
    out = []
    for k in range(count):
        row = pl[8 + 48 * k:8 + 48 * k + 48]
        tag = struct.unpack_from("<I", row, 0)[0]
        if row[28] == 5 and tag in models.table:
            out.append((k, tag, struct.unpack_from("<3f", row, 4), rotation(*struct.unpack_from("<3f", row, 16))))
    return out


def reach(lib, bsp, home, pos, rad):
    """level.c clusters_in_sphere with the real sphere_meets_portal (portal_sphere_meets): the clusters a sphere reaches from its home cluster, through every portal it meets."""
    lib.pd_meets.argtypes = [ctypes.POINTER(ctypes.c_float), ctypes.c_uint, ctypes.POINTER(ctypes.c_float), ctypes.c_float]
    lib.pd_meets.restype = ctypes.c_int
    if home < 0:
        return set()
    out, stack = {home}, [home]
    pos = (ctypes.c_float * 3)(*pos)
    while stack:
        ci = stack.pop()
        for portal in bsp.portals:
            other = portal["back"] if portal["front"] == ci else portal["front"] if portal["back"] == ci else -1
            if other < 0 or other in out:
                continue
            verts = bsp.pverts[portal["fv"]:portal["fv"] + portal["vc"]].astype("float32").flatten().tolist()
            if lib.pd_meets((ctypes.c_float * len(verts))(*verts), portal["vc"], pos, rad):
                out.add(other)
                stack.append(other)
    return out


def gated_portals(lib, models, bsp, rows, guard=True):
    """portal index -> (row, tag) of its covering door, by the same pick the engine runs at BSP load (nearest covering candidate). guard: level.c
    portal_doors_build also refuses a door that is not drawn from both clusters of the portal (the placement's cluster reach, placement_visibility:
    cluster_at + clusters_in_sphere with the model's bounding radius), so the real gated set is the picks that pass it."""
    lib.pd_covers.argtypes = [ctypes.POINTER(ctypes.c_float), ctypes.c_uint, ctypes.POINTER(ctypes.c_float), ctypes.c_void_p,
                              ctypes.POINTER(ctypes.c_float), ctypes.POINTER(ctypes.c_float), ctypes.c_float, ctypes.c_int]
    lib.pd_covers.restype = ctypes.c_int
    import bsp_replay
    out = {}
    reaches = {}
    for index, portal in enumerate(bsp.portals):
        verts = bsp.pverts[portal["fv"]:portal["fv"] + portal["vc"]].astype("float32").flatten().tolist()
        pv = (ctypes.c_float * len(verts))(*verts)
        centre = (ctypes.c_float * 3)(*portal["cen"])
        best = None
        for row, tag, pos, rot in rows:
            d = math.dist(pos, portal["cen"])
            if d > 0.8 or (best is not None and d >= best[0]):
                continue
            if lib.pd_covers(pv, portal["vc"], centre, ctypes.addressof(models.blob(tag)), (ctypes.c_float * 3)(*pos), (ctypes.c_float * 9)(*rot), 1.0,
                             int(models.names[tag].split("\\")[-1].startswith("door blast"))) >= 0:   # level.c model_t.blast_gate
                best = (d, row, tag, pos)
        if not best:
            continue
        if guard:
            key = best[1]
            if key not in reaches:
                reaches[key] = reach(lib, bsp, bsp_replay.cluster_at(bsp, best[3]), best[3], models.radius(best[2]))
            if portal["front"] not in reaches[key] or portal["back"] not in reaches[key]:
                continue
        out[index] = (best[1], best[2])
    return out


def leak_table(lib, replay, bsp, portals):
    """The replay.Leak the C leak rule (portal_door_leak_chunk) gives for the given gated portals: per chunk the (portal, side) pairs that keep it."""
    import numpy as np
    fp = ctypes.POINTER(ctypes.c_float)
    lib.pd_plane.argtypes = [fp, ctypes.c_uint, fp]
    lib.pd_plane.restype = ctypes.c_int
    lib.pd_leak_chunk.argtypes = [fp, fp, fp, ctypes.c_void_p, ctypes.c_uint, ctypes.c_uint, ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_int]
    lib.pd_leak_chunk.restype = ctypes.c_uint
    version = struct.unpack_from("<I", bsp.raw, 4)[0]
    verts = np.ascontiguousarray(bsp.verts, dtype=np.float32)
    idx = np.ascontiguousarray(bsp.idx, dtype=np.uint16)
    pairs = {}
    for p in sorted(portals):
        portal = bsp.portals[p]
        flat = bsp.pverts[portal["fv"]:portal["fv"] + portal["vc"]].astype("float32").flatten().tolist()
        plane = (ctypes.c_float * 12)()
        assert lib.pd_plane((ctypes.c_float * len(flat))(*flat), portal["vc"], plane)
        for i, ch in enumerate(bsp.chunks):
            culled = version >= 3 and not bsp.mats[ch["material"]][5]
            bits = lib.pd_leak_chunk(plane, (ctypes.c_float * 3)(*ch["lo"]), (ctypes.c_float * 3)(*ch["hi"]), verts.ctypes.data + ch["fv"] * 32, 8, ch["vc"],
                                     idx.ctypes.data + ch["fi"] * 2, ch["ic"], int(version >= 4), int(culled))
            for side in (0, 1):
                if bits >> side & 1:
                    pairs.setdefault(i, set()).add((p, side))
    return replay.Leak(bsp, {i: frozenset(v) for i, v in pairs.items()})


def door_scene(models, rows, gates, portals, geometry=0):
    """The triangles of the covering door of each given gated portal at its placement (DCMD geometry `geometry`), as a replay scene (owner -1000)."""
    import numpy as np
    by_row = {row[0]: row for row in rows}
    out = {k: [] for k in ("A", "B", "C", "cull", "opaque", "owner")}
    for row, tag in sorted({gates[p] for p in portals}):
        offset, size = models.table[tag]
        d = models.pak[offset:offset + size]
        shaders, geoms, parts, version = struct.unpack_from("<4H", d, 12)
        vc, ic = struct.unpack_from("<2I", d, 20)
        off = struct.unpack_from("<9I", d, 36)
        pos = np.array(by_row[row][2], float)
        rot = np.array(by_row[row][3], float).reshape(3, 3)
        verts = np.frombuffer(d, dtype=np.uint8, count=vc * 24, offset=off[7]).reshape(vc, 24)[:, :12].copy().view("<f4").reshape(vc, 3).astype(float)
        index = np.frombuffer(d, dtype="<u2", count=ic, offset=off[8]).astype(int)
        world = pos + verts @ rot.T
        first, count = struct.unpack_from("<2H", d, off[5] + 8 * geometry)
        for part in range(first, first + count):
            shader, flags, fv, pvc, fi, pic = struct.unpack_from("<hHIIII", d, off[6] + 40 * part)
            if flags & 0x8000:
                continue
            sflags = struct.unpack_from("<I", d, off[4] + 16 * shader + 12)[0]
            kind = struct.unpack_from("<H", d, off[4] + 16 * shader + 6)[0]
            tri = index[fi:fi + pic // 3 * 3].reshape(-1, 3) + fv
            out["A"].append(world[tri[:, 0]]); out["B"].append(world[tri[:, 1]]); out["C"].append(world[tri[:, 2]])
            out["cull"].append(np.full(len(tri), version >= 1 and not (sflags & 1), bool))
            out["opaque"].append(np.full(len(tri), kind == 0, bool))
            out["owner"].append(np.full(len(tri), -1000, int))
    return {k: np.concatenate(v) for k, v in out.items()}


START = (-55.43, 0.80, 0.62)
START_POSES = (("yaw -0.25 pit 0.16", -0.25, 0.16), ("yaw -0.90 pit -0.03", -0.90, -0.03))
CRYO = {13, 17, 18, 20}


@unittest.skipUnless(CC and (A10 / "models.pak").exists() and (BSP / "a10a.dcb").exists(), "a10 assets_build or a host compiler is missing")
class RealA10(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import bsp_replay
        cls.replay = bsp_replay
        cls.directory = tempfile.TemporaryDirectory(ignore_cleanup_errors=True)
        cls.lib = build_library(cls.directory.name)
        cls.models = Models()

    @classmethod
    def tearDownClass(cls):
        cls.directory.cleanup()

    def gates(self, name):
        bsp = self.replay.load(str(BSP) + "/", name)
        return bsp, gated_portals(self.lib, self.models, bsp, machines(self.models, name))

    def a10a(self):
        """bsp, gates, rows, leak table, door triangles of every gated door (geometry 0): built once."""
        cls = type(self)
        if not hasattr(cls, "_a10a"):
            bsp, gates = self.gates("a10a")
            rows = machines(self.models, "a10a")
            cls._a10a = (bsp, gates, rows, leak_table(self.lib, self.replay, bsp, gates), door_scene(self.models, rows, gates, sorted(gates), 0))
        return cls._a10a

    def pixels(self, closed, pose, gx, gy, use_leak=True):
        """(differing pixels of the gated image against the ungated flood's, chunk orders) at a pose with the given portals closed. The door models of
        every gated portal are in both images; what differs is only which BSP chunks the flood let through."""
        r = self.replay
        bsp, gates, rows, leak, doors = self.a10a()
        camera = r.camera(pose[1], pose[2], pose[0], xsq=0.75)
        ungated = r.chunk_order(bsp, camera, r.visibility(bsp, camera))
        flood = r.visibility(bsp, camera, blocked=closed)
        gated = r.chunk_order(bsp, camera, flood, leak if use_leak else None)
        image = lambda order: r.render(camera, r.join_scenes(r.chunk_scene(bsp, order), doors), gx, gy)
        return int(r.image_difference(image(ungated), image(gated)).sum()), ungated, gated

    def near_a_door(self, portal, side, dist, lateral, yaw_off):
        """A camera `dist` wu from a gated portal's centre along its normal (side +-1), lateral wu along it, looking at the centre turned by yaw_off."""
        import math
        import numpy as np
        bsp = self.a10a()[0]
        p = bsp.portals[portal]
        centre = np.array(bsp.pverts[p["fv"]:p["fv"] + p["vc"]], float).mean(0)
        n, _ = self.replay.portal_plane(bsp, portal)
        lat = np.cross(n, [0, 0, 1.0])
        lat /= np.linalg.norm(lat)
        cam = centre + side * n * dist + lat * lateral
        cam[2] = centre[2] + 0.2
        d = centre - cam
        return (tuple(cam), math.atan2(d[1], d[0]) + yaw_off, math.atan2(d[2], math.hypot(d[0], d[1])))

    def test_the_four_cryo_exits_are_gated_by_opaque_cryo_doors(self):
        bsp, gates = self.gates("a10a")
        for portal in (13, 17, 18, 20):
            self.assertIn(portal, gates)
            self.assertEqual(self.models.names[gates[portal][1]], "levels\\a10\\devices\\doors\\door cryo chamber\\door cryo chamber")

    def test_the_gated_set_of_a10a_is_the_engines_after_the_reach_guard(self):
        # portal_doors_build refuses a door that is not drawn from both clusters of its portal (cluster_at + clusters_in_sphere with sphere_meets_portal). Before
        # sphere_meets_portal used Newell's normal, portals 17 and 18 (first three corners on a line) were refused here and the engine gated 12 portals, not 17.
        bsp, gates = self.gates("a10a")
        _, picked = bsp, gated_portals(self.lib, self.models, bsp, machines(self.models, "a10a"), guard=False)
        # her blast doors (2026-10-28): door blast / door blast closed gate too (glass_ok for a blast door's window), so portals 1-8 join the 17
        self.assertEqual(sorted(gates), [1, 2, 3, 4, 5, 6, 7, 8, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 22, 23, 24, 25, 27, 30, 32])
        self.assertEqual(sorted(picked), sorted(gates), "the guard refuses no a10a door")

    def test_gated_portal_counts_of_every_a10_map(self):
        # docs/PERF_NOTES.md "Shut blast doors block what is behind them" (2026-10-28): the blast doors gate too (17 / 17 / 5 / 6 / 3 / 10 / 4 before): a10a 25, a10b 28, a10c 14, a10d 16, a10e 35, a10f 15, a10g 10, 0 x10hangar
        expected = {"a10a": 25, "a10b": 28, "a10c": 14, "a10d": 16, "a10e": 35, "a10f": 15, "a10g": 10, "x10hangar": 0}
        for name, count in expected.items():
            if not (BSP / (name + ".dcb")).exists():
                continue
            bsp, gates = self.gates(name)
            self.assertEqual(len(gates), count, name)

    def test_every_portal_is_reached_by_a_sphere_on_its_middle(self):
        # the object cluster reach: a sphere centred in a portal meets it, whatever its first three corners are (the old test said no for a third of all portals)
        import numpy as np
        self.lib.pd_meets.argtypes = [ctypes.POINTER(ctypes.c_float), ctypes.c_uint, ctypes.POINTER(ctypes.c_float), ctypes.c_float]
        self.lib.pd_meets.restype = ctypes.c_int
        checked = collinear = 0
        for path in sorted((ROOT / "assets_build").glob("*/bsp/*.dcb")):
            try:
                bsp = self.replay.load(str(path.parent) + "/", path.stem)
            except Exception:   # older converted maps the replay loader does not read
                continue
            for index, portal in enumerate(bsp.portals):
                if portal["vc"] < 3:
                    continue
                pv = bsp.pverts[portal["fv"]:portal["fv"] + portal["vc"]].astype("float32")
                flat = (ctypes.c_float * pv.size)(*pv.flatten().tolist())
                if np.linalg.norm(np.cross(pv[1] - pv[0], pv[2] - pv[0])) < 1e-6:
                    collinear += 1
                mean = pv.astype(float).mean(0)   # (b30a 148 is planar, only its stored centroid is 0.5 wu off the corners' mean: the mean is the probe)
                self.assertTrue(self.lib.pd_meets(flat, portal["vc"], (ctypes.c_float * 3)(*mean), 0.1), (path.stem, index))
                self.assertFalse(self.lib.pd_meets(flat, portal["vc"], (ctypes.c_float * 3)(*(mean + 50.0)), 0.1), (path.stem, index))
                checked += 1
        self.assertGreater(checked, 100)
        self.assertGreater(collinear, 0, "the data still has portals that start with three collinear corners (a10a 17 and 18)")

    def test_only_all_opaque_doors_ever_gate(self):
        for name in ("a10a", "a10b", "a10c", "a10d", "a10e", "a10f", "a10g"):
            if not (BSP / (name + ".dcb")).exists():
                continue
            bsp, gates = self.gates(name)
            for portal, (row, tag) in gates.items():
                kinds = set(self.models.kinds(tag))
                blast = self.models.names[tag].split("\\")[-1].startswith("door blast")
                self.assertEqual(kinds, {0, 4} if blast and 4 in kinds else {0}, (name, portal, self.models.names[tag]))   # only a blast door may gate with its window (glass_ok)
                self.assertNotIn("jeff tube", self.models.names[tag])

    def test_a_door_that_leaves_a_gap_never_gates(self):
        # door blast half leaves the gap under the gate (the coverage test measured it); door blast and door blast closed pass it since her blast door cut (2026-10-28)
        for name in ("a10d", "a10e", "a10f", "a10g"):
            if not (BSP / (name + ".dcb")).exists():
                continue
            bsp, gates = self.gates(name)
            for portal, (row, tag) in gates.items():
                self.assertNotIn("blast half", self.models.names[tag], (name, portal))

    def test_closed_cryo_doors_cut_the_start_view_and_an_open_door_floods_again(self):
        r = self.replay
        bsp, gates = self.gates("a10a")
        camera = r.camera(-0.25, 0.16, (-55.43, 0.80, 0.62), xsq=0.75)

        def chunks(blocked):
            vis = r.visibility(bsp, camera, blocked=blocked)
            return r.chunk_order(bsp, camera, vis)

        cryo = {p for p in gates if "cryo chamber" in self.models.names[gates[p][1]] and p in (13, 17, 18, 20)}
        self.assertEqual(cryo, {13, 17, 18, 20})
        leak = self.a10a()[3]
        open_all = chunks(())
        self.assertGreater(len(open_all), 200, "the replay still reproduces the user's VERBOSE count")
        closed_plain = chunks(cryo)
        closed = r.chunk_order(bsp, camera, r.visibility(bsp, camera, blocked=cryo), leak)
        self.assertLess(len(closed_plain), len(closed), "the leak rule keeps chunks the flood dropped")
        self.assertEqual((len(open_all), len(closed)), (241, 163), "the VERBOSE numbers of docs/archive/graphics/CULLING.md: 241 chunks, 163 with the four cryo doors shut and the leak rule (10-29 converter changes; was 244/165)")
        self.assertLess(len(closed), 0.8 * len(open_all))
        self.assertGreaterEqual(len(closed), 100)
        self.assertGreater(len(chunks(cryo - {13})), len(closed_plain) + 10, "door 13 open: its room floods again")
        self.assertGreater(len(chunks(cryo - {17})), len(closed_plain) + 10, "door 17 open: its room floods again")
        self.assertEqual(len(chunks(cryo - cryo)), len(open_all), "no door closed: the flood is OpenCE's")
        vertices = lambda order: sum(bsp.chunks[i]["vc"] for i in order)
        self.assertLess(vertices(closed), 0.85 * vertices(open_all), "the saving survives the leak rule: at least 15% of the BSP vertices")

    def test_the_start_view_is_pixel_identical_with_all_four_cryo_doors_shut(self):
        for label, yaw, pit in START_POSES:
            for gx, gy in ((128, 96), (96, 72)):
                differing, ungated, gated = self.pixels(CRYO, (START, yaw, pit), gx, gy)
                self.assertEqual(differing, 0, (label, gx, gy))
            self.assertLess(len(gated), len(ungated))

    def test_near_a_shut_door_the_plain_gate_loses_its_frame_and_the_leak_rule_keeps_it(self):
        # one wu in front of a door (camera on its normal's +n side), every gated door shut: the frame and the wall around the doorway belong to
        # the rooms behind, and are seen directly. The plain gate drops them (hundreds of pixels), the leak rule keeps them (none change).
        closed = set(self.a10a()[1])
        plain_total = 0
        for portal in (11, 12, 16, 18, 20):
            pose = self.near_a_door(portal, 1, 1.0, 0.0, 0.0)
            leaked, _, _ = self.pixels(closed, pose, 96, 72)
            plain, _, _ = self.pixels(closed, pose, 96, 72, use_leak=False)
            self.assertEqual(leaked, 0, ("leak rule", portal))
            plain_total += plain
        self.assertGreater(plain_total, 1500, "the test has power: without the rule these views change")

    def test_plane_side_of_the_replay_is_the_headers(self):
        import numpy as np
        bsp, gates, rows, leak, doors = self.a10a()
        self.lib.pd_plane.argtypes = [ctypes.POINTER(ctypes.c_float), ctypes.c_uint, ctypes.POINTER(ctypes.c_float)]
        self.lib.pd_side.argtypes = [ctypes.POINTER(ctypes.c_float), ctypes.POINTER(ctypes.c_float)]
        self.lib.pd_side.restype = ctypes.c_int
        rng = np.random.default_rng(7)
        for p in sorted(gates):
            portal = bsp.portals[p]
            flat = bsp.pverts[portal["fv"]:portal["fv"] + portal["vc"]].astype("float32").flatten().tolist()
            plane = (ctypes.c_float * 12)()
            self.assertTrue(self.lib.pd_plane((ctypes.c_float * len(flat))(*flat), portal["vc"], plane))
            for point in portal["cen"] + rng.normal(0, 5, (20, 3)):
                eye = (ctypes.c_float * 3)(*point.tolist())
                self.assertEqual(self.lib.pd_side(plane, eye), self.replay.portal_side(bsp, p, point), (p, point))


if __name__ == "__main__":
    unittest.main()
