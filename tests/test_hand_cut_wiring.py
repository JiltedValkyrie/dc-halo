"""Her approved hand cuts of 2026-10-30 wired into the bake (docs/archive/graphics/PROP_REDUCTIONS.md "Hand cuts of 2026-10-30"):
the a10 hold (import_3d.HELD_CUTS), the cut rules sidecar (<name>.cut.json: drop a part, draw a part's shader two sided) and what the
built maps carry.  The rules run in temp import roots (i3.IMPORT patched); the built numbers skip when a map is not built."""
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "assets_build"
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import import_3d as i3  # noqa: E402

TRI = "v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 0 1\nvn 0 0 1\nf 1/1/1 2/2/1 3/3/1\n"
RED = "levels\\c10\\scenery\\red point light\\red point light"
# tag path -> (triangles, vertices) in models.json (the tag's every geometry, as stored)
WANT = {
    RED: (40, 86),
    "levels\\c10\\scenery\\cyan point light\\cyan point light": (40, 86),
    "levels\\a50\\devices\\light_ground\\light_ground": (46, 114),
    "levels\\b30\\devices\\light fixtures\\light fixture wall3\\light fixture wall3": (52, 136),
    "scenery\\plants\\plant fern\\plant fern": (96, 288),          # her 32 triangle fern in all three permutations
    "levels\\c10\\scenery\\c10_smallplant\\c10_smallplant": (60, 140),   # lean: stem + one two sided top, Halo's bottom layer dropped
    "levels\\c10\\scenery\\c10_bigplant\\c10_bigplant": (66, 154),
    "levels\\c10\\scenery\\c10_plantclump\\c10_plantclump": (90, 210),
    "levels\\c10\\scenery\\c10_lilypadcluster\\c10_lilypadcluster": (2, 4),
    "levels\\c10\\scenery\\c10_lilypadclusterb\\c10_lilypadclusterb": (2, 4),
    "scenery\\c_storage_large\\c_storage_large": (146, 278),   # her primitive box (approved 2026-10-30, re-exported with fixed UVs), flat shaded: 122 / 230 near + the far cut 24 / 48 (2026-11-08)
    "levels\\b30\\devices\\doors\\door small\\door small": (244, 392),   # door small v2 (approved 2026-10-30), six rigid pieces on nodes 1..6, 392 after the value weld; the OBJ has 248, the converter drops its 4 no-area triangles (#439 RT audit, 2026-11-18)
}
PLANTS = ("c10_smallplant", "c10_bigplant", "c10_plantclump")


class Temp(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        p = mock.patch.object(i3, "IMPORT", self.tmp / "import" / "3d")
        p.start()
        self.addCleanup(p.stop)

    def fake(self, key, parts=2):
        tag = mock.Mock(index=7)
        tag.node = {"base map u scale": 1.0, "base map v scale": 1.0, "shaders": [], "nodes": [{}],
                    "geometries": [{"parts": [{"vertex count": 3, "triangle count": 1, "shader index": -1} for _ in range(parts)]}]}
        return tag, {7: key}

    def write(self, map_id, key, body, rules=None):
        f = i3.model_file(map_id, key)
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text(body)
        if rules is not None:
            i3.cut_rules_file(f).write_text(rules if isinstance(rules, str) else json.dumps(rules))
        return f


class HeldCuts(Temp):
    def test_a10_holds_the_red_point_light(self):
        """Her ruling 2026-10-30: a10's x10 cutscenes stay unchanged; the red point light cut in the flat a10 root never applies there, c10's does."""
        self.assertTrue(i3.cut_held("a10", "scenery/red_point_light"))
        self.assertFalse(i3.cut_held("c10", "scenery/red_point_light"))
        tag, names = self.fake("scenery/red_point_light", 1)
        self.write("a10", "scenery/red_point_light", "o G0_P0\n" + TRI)
        self.write("c10", "scenery/red_point_light", "o G0_P0\n" + TRI)
        i3.set_override("a10", "model", "scenery/red_point_light", True)   # not even an explicit manifest entry releases it
        self.assertEqual(i3.model_overrides(None, tag, names, "a10"), {})
        self.assertEqual(i3.model_overrides(None, tag, names, "a10", far=True), {})
        self.assertEqual(set(i3.model_overrides(None, tag, names, "c10")), {(0, 0)})

    def test_door_small_is_held_on_a10_only(self):
        """door small v2 (approved 2026-10-30) applies on b30, b40, c10, c40 (the b30-path tag); a10 (and d40) carry a10's own door, another model."""
        self.assertTrue(i3.cut_held("a10", "devices/door_small"))
        for mp in ("b30", "b40", "c10", "c40"):
            self.assertFalse(i3.cut_held(mp, "devices/door_small"), mp)

    def test_c_storage_large_is_released_on_c10(self):
        """Her approval 2026-10-30 (the 122 triangle primitive box, re-exported with fixed UVs): no hold on c10, the only map whose tags carry it."""
        self.assertFalse(i3.cut_held("c10", "scenery/c_storage_large"))
        self.assertNotIn("scenery/c_storage_large", i3.HELD_CUTS.get("c10", ()))

    def test_no_new_cut_reaches_a10(self):
        """The only a10 hold is the cut that also sits in the flat a10 root; every other cut of 2026-10-30 is under a map folder (never a10's)."""
        self.assertEqual(i3.HELD_CUTS["a10"], frozenset({"scenery/red_point_light", "devices/door_small"}))
        for key in ("scenery/plant_fern", "scenery/c10_smallplant", "scenery/c10_bigplant", "scenery/c10_plantclump", "scenery/c10_lilypadcluster",
                    "scenery/c10_lilypadclusterb", "scenery/cyan_point_light", "devices/light_ground", "devices/light_fixture_wall3"):
            self.assertFalse((ROOT / "import" / "3d" / key).exists(), key)


class CutRules(Temp):
    def test_drop_and_two_sided(self):
        tag, names = self.fake("scenery/plant")
        self.write("c10", "scenery/plant", "o G0_P0\n" + TRI, {"drop": ["G0_P1"], "two_sided": ["G0_P0"]})
        res = i3.model_overrides(None, tag, names, "c10")
        self.assertEqual(set(res), {(0, 0), (0, 1)})
        self.assertIs(res[(0, 1)], i3.drop_part)
        self.assertTrue(res[(0, 1)].dropped)
        self.assertTrue(res[(0, 0)].two_sided)
        rows = {r["part"]: r for r in i3.REPORTS[("c10", 7, "model")]}
        self.assertTrue(rows["G0_P1"]["dropped"])
        self.assertEqual(rows["G0_P1"]["triangles"], 0)
        self.assertTrue(rows["G0_P0"]["two_sided"])

    def test_without_rules_a_missing_part_keeps_halos(self):
        tag, names = self.fake("scenery/plant")
        self.write("c10", "scenery/plant", "o G0_P0\n" + TRI)
        res = i3.model_overrides(None, tag, names, "c10")
        self.assertEqual(set(res), {(0, 0)})
        self.assertFalse(res[(0, 0)].two_sided)

    def test_rule_faults_stop_the_build(self):
        tag, names = self.fake("scenery/plant")
        for rules, msg in (({"drop": ["G0_P0"]}, "has that part"), ({"drop": ["G0_P5"]}, "does not have"), ({"two_sided": ["G0_P1"]}, "not a part of"),
                           ({"drop": ["P1"]}, "not a part name"), ({"keep": []}, "only the keys"), ("{bad", "not valid JSON")):
            self.write("c10", "scenery/plant", "o G0_P0\n" + TRI, rules)
            with self.assertRaisesRegex(ValueError, msg):
                i3.model_overrides(None, tag, names, "c10")

    def test_clear_override_takes_the_rules_along(self):
        f = self.write("c10", "scenery/plant", "o G0_P0\n" + TRI, {"drop": ["G0_P1"]})
        with mock.patch.object(Path, "unlink") as unlink:
            i3.clear_override("c10", "model", "scenery/plant", delete_file=True)
        self.assertGreaterEqual(unlink.call_count, 2)   # the OBJ and its cut.json (the test never deletes for real)
        self.assertTrue(f.exists())

    def test_the_converter_honours_the_rules(self):
        text = (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf-8")
        self.assertIn('if getattr(cut, "dropped", False):', text)
        self.assertIn("cut_two_sided.add(p[\"shader index\"])", text)
        self.assertIn("or sh in cut_two_sided)))", text)
        self.assertIn("or i in cut_two_sided or weak", text)


class SeamRows(unittest.TestCase):
    """Skin sidecar rows of two rigid pieces of ONE part that touch at a seam (door small v2: nodes 1 and 3 on 4 shared positions): each vertex takes
    the row its own piece agrees on (import_3d.skin_row_of with mesh_pieces); without pieces, or a duplicate inside one piece, it raises as before."""
    # two quads side by side, each written with its own `v` rows; they share the seam x = 1 by position only
    pos = np.array([[0, 0, 0], [1, 0, 0], [1, 1, 0], [0, 1, 0], [1, 0, 0], [2, 0, 0], [2, 1, 0], [1, 1, 0]], np.float32)
    tris = np.array([[0, 1, 2], [0, 2, 3], [4, 5, 6], [4, 6, 7]])
    vi = np.arange(8)
    rows = np.array([[x, y, 0, node, node, 1.0] for x, y, node in
                     ((0, 0, 1), (1, 0, 1), (1, 1, 1), (0, 1, 1), (1, 0, 3), (2, 0, 3), (2, 1, 3), (1, 1, 3))], np.float64)

    def test_two_pieces_sharing_a_seam_take_exact_nodes(self):
        pieces = i3.mesh_pieces(self.tris, self.vi)
        self.assertEqual(len(set(pieces[:4].tolist())), 1)
        self.assertNotEqual(pieces[0], pieces[4])
        i3.check_skin_rows(self.pos, self.rows, 7, "seam", pieces)
        out = np.zeros(8, [("n0", "u1"), ("n1", "u1"), ("w", "<u2")])
        i3.skin_blends(out, self.pos, self.rows, "seam", pieces)
        self.assertEqual(out["n0"].tolist(), [1, 1, 1, 1, 3, 3, 3, 3])
        self.assertEqual(out["w"].tolist(), [32767] * 8)

    def test_without_pieces_it_raises_as_before(self):
        with self.assertRaisesRegex(ValueError, "one vertex takes one row"):
            i3.check_skin_rows(self.pos, self.rows, 7, "seam")

    def test_a_duplicate_inside_one_piece_still_raises(self):
        vi = np.array([0, 1, 2, 3, 1, 5, 6, 2])   # the right quad reuses the left one's seam `v`: one piece, no vote can pick
        with self.assertRaisesRegex(ValueError, "one vertex takes one row"):
            i3.check_skin_rows(self.pos, self.rows, 7, "seam", i3.mesh_pieces(self.tris, vi))


class ValueWeld(unittest.TestCase):
    """weld(values=True): corners a writer listed as separate vt / vn rows but with equal values are one vertex (door small: 744 -> 392); the
    triangles draw the same; a UV seam, a hard edge or two touching pieces stay apart."""

    def obj(self, faces, vt, vn):
        v = np.array([[0, 0, 0], [1, 0, 0], [1, 1, 0], [0, 1, 0], [1, 0, 0], [2, 0, 0], [2, 1, 0], [1, 1, 0]], np.float32)
        return dict(v=v, vt=np.array(vt, np.float32), vn=np.array(vn, np.float32), faces=faces)

    def corners(self, pos, uv, nrm, tris):
        return sorted(tuple(np.round(np.concatenate([pos[i], uv[i], nrm[i]]), 5).tolist()) for t in tris for i in t)

    def test_per_corner_rows_weld_and_draw_the_same(self):
        # one quad (two triangles) written with a vt / vn row for each of its six corners: 6 corners, 4 vertices
        vt = [[0, 0], [1, 0], [1, 1], [0, 0], [1, 1], [0, 1]]
        vn = [[0, 0, 1]] * 6
        o = self.obj([((0, 0, 0), (1, 1, 1), (2, 2, 2)), ((0, 3, 3), (2, 4, 4), (3, 5, 5))], vt, vn)
        raw = i3.weld(o)
        welded = i3.weld(o, values=True)
        self.assertEqual((len(raw[0]), len(welded[0])), (6, 4))
        self.assertEqual(len(welded[3]), 2)
        self.assertEqual(self.corners(*raw), self.corners(*welded))

    def test_uv_seams_hard_edges_and_pieces_stay_apart(self):
        vt = [[0, 0], [1, 0], [1, 1], [0, 0], [1, 1], [0, 1], [0.5, 0], [0.5, 1]]
        vn = [[0, 0, 1]] * 3 + [[0, 1, 0]] * 3 + [[0, 0, 1]] * 2
        # left quad: the second triangle has another normal (hard edge); right quad: its own `v` rows on the seam x = 1 (another piece)
        faces = [((0, 0, 0), (1, 1, 1), (2, 2, 2)), ((0, 3, 3), (2, 4, 4), (3, 5, 5)),
                 ((4, 1, 0), (5, 6, 6), (6, 7, 7)), ((4, 1, 0), (6, 7, 7), (7, 2, 1))]
        o = self.obj(faces, vt, vn)
        raw, welded = i3.weld(o), i3.weld(o, values=True)
        self.assertEqual(len(welded[0]), len(raw[0]))   # nothing equal inside one piece: no weld
        self.assertEqual(self.corners(*raw), self.corners(*welded))

    def test_a10_keeps_its_baked_weld(self):
        self.assertIn("a10", i3.VALUE_WELD_OFF)


class RepoFiles(unittest.TestCase):
    def test_the_plants_are_the_lean_cuts(self):
        """Her ruling 'under 100 tris each' (departure, SH4 vertex cost): stem + top only, the bottom layer dropped, the top drawn two sided."""
        for p in PLANTS:
            f = ROOT / "import" / "3d" / "c10" / "scenery" / p / f"{p}.obj"
            if not f.exists():
                self.skipTest(f"{f.name} not present")
            names = {g["name"] for g in i3.parse_obj_groups(f)[3]}
            self.assertEqual(names, {"G0_P0", "G0_P1"}, p)
            self.assertEqual(i3.load_cut_rules(f), {"drop": {(0, 2)}, "two_sided": {(0, 1)}})

    def test_the_bake_record_names_the_lily_baker(self):
        sys.path.insert(0, str(ROOT / "tools"))
        import verify_build_inputs as vbi
        self.assertIn("tools/assets/lily_quads.py", vbi.STEP_SOURCES["models"])
        self.assertIn("tools/assets/lily_quads.py", vbi.STEP_SOURCES["bitmaps"])


def models_of(map_id):
    f = BUILD / map_id / "models.json"
    return {m["name"]: m for m in json.loads(f.read_text())} if f.exists() else None


class BuiltMaps(unittest.TestCase):
    def test_every_wired_cut_is_in_the_built_models(self):
        seen = 0
        for map_id in ("a50", "b30", "c10"):
            models = models_of(map_id)
            if models is None:
                continue
            for path, (tris, verts) in WANT.items():
                m = models.get(path)
                if m is None or "error" in m:
                    continue
                if "import_3d" not in m:
                    self.skipTest(f"{map_id} models.json is older than the wiring (rebuild: build_map.py --map {map_id} --only models)")
                seen += 1
                self.assertEqual((m["triangles"], m["vertices"]), (tris, verts), f"{map_id} {path}")
                self.assertTrue(m["prop_lod"]["hand_cut"], f"{map_id} {path}")
        if not seen:
            self.skipTest("no built map with the cuts")

    def test_the_plants_draw_their_top_two_sided(self):
        models = models_of("c10")
        if models is None or "import_3d" not in models.get("levels\\c10\\scenery\\c10_smallplant\\c10_smallplant", {}):
            self.skipTest("c10 not built with the cuts")
        for p in PLANTS:
            m = models[f"levels\\c10\\scenery\\{p}\\{p}"]
            self.assertEqual(m["cut_two_sided"], ["scenery\\plants\\plant_broadleaf_tall\\shaders\\broadleaf top"])
            dropped = [r for r in m["import_3d"]["model"] if r.get("dropped")]
            self.assertEqual([r["part"] for r in dropped], ["G0_P2"])

    def test_a10_carries_no_new_cut(self):
        """a10 is not rebaked for this work (her ruling): its red point light stays Halo's 184 triangle mesh, no import row."""
        models = models_of("a10")
        if models is None:
            self.skipTest("a10 not built")
        red = models.get(RED)
        if red is None:
            self.skipTest("a10 has no red point light")
        self.assertNotIn("import_3d", red)
        self.assertEqual(red["triangles"], 184)


if __name__ == "__main__":
    unittest.main()
