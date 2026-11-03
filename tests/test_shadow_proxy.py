"""The WORLD SERIES / CALIBUR shadow proxy (tools/assets/shadow_proxy.py, src/shadow_proxy.h, level.c ws_capture; docs/PERF_NOTES.md "WORLD SERIES proxy"):
the source shell, its winding, the retarget by node name, the row and the pak, the C parser on the host, the gate on the real crewman (when the converted a10 models exist),
and the converter / staging / loader wiring."""
import json
import os
import re
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import shadow_proxy as sp  # noqa: E402

A10_MODELS = Path(os.environ.get("DCE_A10_MODELS") or ROOT / "assets_build" / "a10" / "models.pak")   # the converted a10 models (a different tree can point at its own)
REQUIRED = {"bip01 pelvis", "bip01 spine1", "bip01 head", "bip01 l thigh", "bip01 r thigh", "bip01 l calf", "bip01 r calf", "bip01 l foot", "bip01 r foot",
            "bip01 l upperarm", "bip01 r upperarm", "bip01 l forearm", "bip01 r forearm", "bip01 l hand", "bip01 r hand"}


class SourceTests(unittest.TestCase):
    def setUp(self):
        self.pts, self.names, self.tris = sp.load_proxy()

    def test_the_numbers_dc_halo_4a_gave(self):
        self.assertEqual(len(self.pts), 78)
        self.assertEqual(len(self.tris), 152)   # 72 quads + 4 triangles + a hexagon cap, fanned (2026-11-03 F-WS-PROXY-TRIM: her Blender edit, Cortana's trim2; was 84 / 164)
        self.assertEqual(set(self.names), REQUIRED)
        self.assertEqual(len({tuple(np.round(p, 6)) for p in self.pts}), 78, "no two vertices share a position (the runtime welds by it)")
        self.assertAlmostEqual(float(self.pts[:, 2].min()), 0.0, places=6)   # the sole is the floor
        self.assertAlmostEqual(float(self.pts[:, 2].max()), 0.610, places=3)   # the trimmed head's top (the model is 0.634 tall)

    def test_the_lit_cap_holds_on_the_source(self):
        # F-WS-PROXY-TRIM: every light the runtime can give (straight down to OpenCE's 45 deg lean, 16 azimuths) lights at most SM_MAX_LIT triangles and
        # SM_MAX_EDGES wall edges, else sm_light gives up and the body takes FAIRY cones. Source shell at bind: worst 87 lit / 101 edges (the 84 v shell: 93 / 95).
        # The retargeted rows of every map and Junior's poses are the bake gate (worst 91 bind, 97 in motion); this is the floor under it.
        import math
        order = sorted(REQUIRED)
        node = np.array([order.index(n) for n in self.names])
        engine = sp.engine_triangles(self.tris)
        for tilt in range(0, 46, 5):
            for az in range(16):
                s, a = math.sin(math.radians(tilt)), math.radians(az * 22.5)
                light = np.array([s * math.cos(a), s * math.sin(a), -math.cos(math.radians(tilt))])
                _groups, lit, edges = sp._lit_groups(self.pts, node, engine, light)
                self.assertLessEqual(lit, 90, (tilt, az, lit))   # 10 of headroom under 100 for the other bodies' boxes
                self.assertLessEqual(edges, sp.CAPS["edges"], (tilt, az, edges))

    def test_one_closed_shell(self):
        edges = {}
        for a, b, c in self.tris:
            for u, v in ((a, b), (b, c), (c, a)):
                edges[(u, v)] = edges.get((u, v), 0) + 1
        for (u, v), n in edges.items():
            self.assertEqual(n, 1, "directed edge %d->%d used %d times" % (u, v, n))
            self.assertIn((v, u), edges, "edge %d->%d has no opposite: the shell is open" % (u, v))
        # one component
        parent = list(range(len(self.pts)))

        def find(x):
            while parent[x] != x:
                parent[x] = parent[parent[x]]
                x = parent[x]
            return x
        for a, b, c in self.tris:
            parent[find(a)] = find(b)
            parent[find(b)] = find(c)
        self.assertEqual(len({find(i) for i in range(len(self.pts))}), 1)

    def test_the_engine_winding_runs_into_the_solid(self):
        def volume(tris):
            return sum(float(np.dot(self.pts[a], np.cross(self.pts[b], self.pts[c]))) for a, b, c in tris) / 6.0
        self.assertGreater(volume(self.tris), 0.0, "the source is outward counter clockwise (a positive signed volume)")
        engine = sp.engine_triangles(self.tris)
        self.assertLess(volume(engine), 0.0, "the engine's triangles ((b - a) x (c - a) into the solid) have the opposite sign")
        down = np.array([0.0, 0.0, -1.0])
        lit = sum(1 for a, b, c in engine if float(np.dot(np.cross(self.pts[b] - self.pts[a], self.pts[c] - self.pts[a]), down)) > 1e-9)
        self.assertTrue(0.3 * len(engine) < lit < 0.7 * len(engine), "a light straight down lights about the top half: %d of %d" % (lit, len(engine)))

    def test_the_reference_has_every_bone(self):
        ref = json.loads(sp.REFERENCE_JSON.read_text(encoding="utf-8"))
        self.assertTrue(REQUIRED <= set(ref), sorted(REQUIRED - set(ref)))
        for name in REQUIRED:
            lo, hi = np.array(ref[name][0]), np.array(ref[name][1])
            self.assertTrue((hi > lo).all(), name)


class RetargetTests(unittest.TestCase):
    def setUp(self):
        self.pts, self.names, self.tris = sp.load_proxy()
        self.ref = {k: (np.array(v[0]), np.array(v[1])) for k, v in json.loads(sp.REFERENCE_JSON.read_text(encoding="utf-8")).items()}
        order = sorted(REQUIRED)
        self.name_index = {n: i + 3 for i, n in enumerate(order)}   # another skeleton: other indices
        self.parents = [-1] * (len(order) + 3)

    def target(self, scale):
        return {self.name_index[n]: (lo * scale, hi * scale) for n, (lo, hi) in self.ref.items() if n in self.name_index}

    def test_the_identity_keeps_the_proxy(self):
        out, node = sp.retarget(self.pts, self.names, self.ref, self.target(1.0), self.name_index, self.parents)
        self.assertLess(float(np.abs(out - self.pts).max()), 1e-5)
        self.assertEqual([int(node[i]) for i in range(len(node))], [self.name_index[n] for n in self.names], "by NAME, into the target's own indices")

    def test_a_bigger_body_scales_each_bone_about_its_box(self):
        out, _node = sp.retarget(self.pts, self.names, self.ref, self.target(2.0), self.name_index, self.parents)
        self.assertLess(float(np.abs(out - self.pts * 2.0).max()), 1e-4)   # every box doubled: every vertex doubled

    def test_the_ratio_is_clamped(self):
        out, _node = sp.retarget(self.pts, self.names, self.ref, self.target(10.0), self.name_index, self.parents)
        for i, name in enumerate(self.names):   # every box ten times as big about the origin: the centre moves ten times, the spread only by the clamp, 3
            lo, hi = self.ref[name]
            c = (lo + hi) / 2
            self.assertLess(float(np.abs(out[i] - (10.0 * c + (self.pts[i] - c) * 3.0)).max()), 1e-4)   # 0.4 .. 3

    def test_a_missing_bone_gives_no_proxy(self):
        index = dict(self.name_index)
        del index["bip01 l hand"]
        self.assertIsNone(sp.retarget(self.pts, self.names, self.ref, self.target(1.0), index, self.parents))

    def test_a_bone_with_no_box_takes_its_ancestors(self):
        tgt = self.target(1.0)
        hand, fore = self.name_index["bip01 l hand"], self.name_index["bip01 l forearm"]
        del tgt[hand]
        parents = list(self.parents)
        parents[hand] = fore
        out, _node = sp.retarget(self.pts, self.names, self.ref, tgt, self.name_index, parents)
        self.assertIsNotNone(out)
        # with no ancestor either: none
        parents[hand] = -1
        self.assertIsNone(sp.retarget(self.pts, self.names, self.ref, tgt, self.name_index, parents))


class RowTests(unittest.TestCase):
    def test_row_round_trip_sorted_by_node(self):
        pts, names, tris = sp.load_proxy()
        order = sorted(REQUIRED)
        node = np.array([order.index(n) for n in names], np.uint8)
        engine = sp.engine_triangles(tris)
        row = sp.encode_row(pts.astype(np.float32), node, engine)
        self.assertEqual(len(row), 4 + 78 * 16 + 152 * 8)
        verts, nodes, back = sp.decode_row(row)
        self.assertEqual(list(nodes), sorted(nodes), "sorted by node: one matrix load a node at run time")
        self.assertEqual(len(back), 152)
        # the same shell: each triangle's corners are the same points as before the sort
        key = lambda p: tuple(round(float(x), 4) for x in p)   # noqa: E731  (float32 in the row, float64 in the source)
        want = sorted(tuple(sorted(key(pts[i]) for i in t)) for t in engine)
        got = sorted(tuple(sorted(key(verts[i]) for i in t)) for t in back)
        self.assertEqual(want, got)
        self.assertTrue(all(max(t) < 78 for t in back))

    def test_over_the_limits_is_refused(self):
        with self.assertRaises(ValueError):
            sp.encode_row(np.zeros((161, 3), np.float32), np.zeros(161, np.uint8), [(0, 1, 2)])

    def test_pak_round_trip(self):
        pak = sp.write_pak([(1386, b"b" * 40), (402, b"a" * 24)])
        self.assertEqual(pak[:4], b"DCSP")
        rows = dict(sp.read_pak(pak))
        self.assertEqual(rows, {402: b"a" * 24, 1386: b"b" * 40})
        self.assertEqual(sp.read_pak(sp.write_pak([])), [])
        with self.assertRaises(ValueError):
            sp.read_pak(b"DCMT" + bytes(20))


class HostTests(unittest.TestCase):
    def test_c_parser(self):
        import shutil
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("host gcc unavailable")
        pts, names, tris = sp.load_proxy()
        order = sorted(REQUIRED)
        node = np.array([order.index(n) for n in names], np.uint8)
        row = sp.encode_row(pts.astype(np.float32), node, sp.engine_triangles(tris))
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            (tmp / "p.pak").write_bytes(sp.write_pak([(402, row), (1386, row)]))
            exe = tmp / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests" / "shadow_proxy_test.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe), str(tmp / "p.pak"), "1386", "78", "152"], capture_output=True, text=True)
            self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
            self.assertIn("shadow_proxy_test: ok", out.stdout)


CREWMAN_NODES = ["bip01 pelvis", "bip01 l thigh", "bip01 r thigh", "bip01 spine", "bip01 l calf", "bip01 r calf", "bip01 spine1", "bip01 l clavicle", "bip01 l foot", "bip01 neck",
                 "bip01 r clavicle", "bip01 r foot", "bip01 head", "bip01 l upperarm", "bip01 r upperarm", "bip01 l forearm", "bip01 ponytail1", "bip01 r forearm", "bip01 l hand", "bip01 r hand"]
CREWMAN_PARENTS = [-1, 0, 0, 0, 1, 2, 3, 6, 4, 6, 6, 5, 9, 7, 10, 13, 12, 14, 15, 17]   # the a10 crewman tag's skeleton (halotags)


@unittest.skipUnless(A10_MODELS.exists(), "the converted a10 models.pak is not built")
class GateTests(unittest.TestCase):
    """The gate on the real a10 crewman (the proxy's own model: it must win), and the same model with a bone taken away (no proxy)."""

    def blob(self):
        import custom_models as cu
        return dict(cu.read_models(A10_MODELS.read_bytes()))[208]   # characters\crewman\crewman

    def test_the_crewman_takes_its_own_proxy(self):
        row, report = sp.build_row("characters\\crewman\\crewman", CREWMAN_NODES, CREWMAN_PARENTS, self.blob())
        self.assertIsNotNone(row, report)
        self.assertTrue(report["used"] and report["proxy_iou"] >= sp.GATE_FLOOR and report["proxy_modifier_triangles"] <= 360, report)
        self.assertGreater(report["proxy_iou"], report["cluster_iou"], report)   # the crewman's far mesh is its 955 triangle near mesh squeezed to the caps

    def test_a_skeleton_without_the_hands_keeps_its_far_mesh(self):
        names = [("bip01 x hand" if n.endswith(" hand") else n) for n in CREWMAN_NODES]   # the grunt: no hand bones
        row, report = sp.build_row("characters\\grunt\\grunt", names, CREWMAN_PARENTS, self.blob())
        self.assertIsNone(row)
        self.assertEqual(sorted(report["missing"]), ["bip01 l hand", "bip01 r hand"])


class WiringTests(unittest.TestCase):
    def test_converter_and_staging(self):
        text = (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf-8")
        for needle in ("import shadow_proxy as sproxy", "sproxy.build_row(t.path,", "proxy_rows.append((t.index, proxy_row))", "sproxy.write_pak(proxy_rows)", "sproxy.read_pak("):
            self.assertIn(needle, text)
        text = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        for name, part in (("stage_a10_disc", text[text.index("def stage_a10_disc("):text.index("def main(")]), ("stage_map", text[text.index("def stage_map("):text.index("def built(")])):
            self.assertIn('"models.pak", "models_b.pak", "models_f.pak", "shadow_proxy.pak"', part, name)
        self.assertIn('"models_f.pak", "shadow_proxy.pak"', (ROOT / "tools/disc_sort.py").read_text(encoding="utf-8"))

    def test_campaign_floor_counts_the_bsp_rows(self):
        import campaign_floor
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp)
            self.assertEqual(campaign_floor.proxy_rows(src), {})                       # no pak: nothing
            pak = b"DCSP" + struct.pack("<II", 1, 2) + struct.pack("<3I", 402, 36, 2468) + struct.pack("<3I", 1386, 2504, 2468)
            (src / "shadow_proxy.pak").write_bytes(pak + bytes(2 * 2468))
            self.assertEqual(campaign_floor.proxy_rows(src), {402: 2468, 1386: 2468})
            (src / "shadow_proxy.pak").write_bytes(b"NOPE" + pak[4:])
            self.assertEqual(campaign_floor.proxy_rows(src), {})                       # a bad pak: nothing
        text = (ROOT / "tools/assets/campaign_floor.py").read_text(encoding="utf-8")
        self.assertIn("vehcoll + vehbin + proxy)", text)                                          # the floor includes the BSP's rows

    def test_the_loader_and_the_capture(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn('#include "shadow_proxy.h"', level)
        self.assertIn("shadow_proxy_t proxy;", level)
        self.assertIn('fopen(gallery_proxy ? "/cd/gallery_shadow_proxy.pak" : map_file("shadow_proxy.pak"), "rb")', level)
        self.assertIn("uint8_t *proxy_row;", level)
        self.assertEqual(level.count("shadow_proxy_attach(m);") + level.count("shadow_proxy_attach(nm);"), 3)   # both model loaders (F142: the BSP load's slot nm) and the pause menu sync
        self.assertNotIn("shadow_proxy_pak_open", level)   # no whole pak resident: one row per character model the level loads
        self.assertNotIn("shadow_proxy_buf", level)
        body = level[level.index("static void shadow_proxy_attach(model_t *m) {"):]
        body = body[:body.index("\n}\n")]
        self.assertIn("if ((!shadow_proxy_ready && !gallery_on) || !shadow_mesh_mode || !m->character) return;", body)   # WORLD SERIES / CALIBUR only, including the BSP-free viewer
        self.assertIn("m->proxy_tried = 1;", body)
        sync = level[level.index("static void shadow_proxy_sync(void) {"):]
        sync = sync[:sync.index("\n}\n")]
        self.assertIn("if (!m->proxy_tried) shadow_proxy_attach(m);", sync)   # onto the value: the loaded characters take their rows
        self.assertIn("free(m->proxy_row);", sync)                              # off it: the rows go back to the heap
        apply = level.index("video_apply_options(&pause_menu->video);\n    shadow_proxy_sync();   /* OBJECT SHADOWS may have moved")
        self.assertEqual(level.index("shadow_proxy_sync();", apply), level.index("shadow_proxy_sync();   /* OBJECT SHADOWS may have moved", apply))   # the pause menu resume, no reload (the FIREFIGHT overlay's settings page closes with its own call)
        self.assertLess(level.index("static uint8_t shadow_mesh_mode;"), level.index("static void shadow_proxy_attach(model_t *m) {"))
        self.assertIn("video_setup(video);   /* before load_assets", level)   # the value is applied before the models load (run time order, so no text order test)
        self.assertIn("hit = found[0] == (gallery_proxy ? gallery_proxy_catalog : m->tag);", body)
        self.assertIn("found[2] > (uint32_t)total - found[1]", body)        # the row lies inside the file
        self.assertIn("const size_t reserve = cinema_mode ? SHADOW_PROXY_RESERVE : AMOVE_RAM_RESERVE;", body)
        self.assertIn("if (sys_free_ram() < (size_t)found[2] + reserve) {", body)   # a short heap declines quietly
        self.assertLess(body.index("sys_free_ram()"), body.index("malloc(found[2])"))
        self.assertIn("shadow_proxy_parse(row, found[2], m->nodes, &m->proxy)", body)
        self.assertIn("free(m->proxy_row); m->proxy_row = NULL;\n    if (m->shared_mesh)", level)   # freed with the model, shared copies included
        self.assertIn("shadow_proxy_ready = 0;", level)
        mover = level.index('load_phase("mover");')
        self.assertLess(mover, level.index("shadow_proxy_attach_all();   /* the characters' shadow proxies: after the mover"))   # the mover takes its share first
        m = re.search(r"static int ws_capture\(.*?\n}\n", level, re.S)
        capture = m.group(0)
        self.assertIn("if (m->proxy.nv && draw_ctx.skinned) {", capture)
        self.assertIn("ws_proxy_walk(m);", capture)
        self.assertIn("while (!ok) {", capture)   # the clustered far mesh stays the fallback
        walk = re.search(r"static void ws_proxy_walk\(.*?\n}\n", level, re.S).group(0)
        for needle in ("shz_xmtrx_load_3x4(&c->node[n]);", "sm_vertex(ws_cur, pos, view)", "sm_triangle(ws_cur,"):
            self.assertIn(needle, walk)

    def test_docs(self):
        for doc, text in (("docs/CONTROLS.md", "shadow_proxy.pak"), ("docs/PERF_NOTES.md", "WORLD SERIES proxy")):
            self.assertIn(text, (ROOT / doc).read_text(encoding="utf-8"), doc)


if __name__ == "__main__":
    unittest.main()
