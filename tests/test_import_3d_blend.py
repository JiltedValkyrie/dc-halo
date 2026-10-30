"""import_3d skin blend sidecar (<name>.skin.json): a hand cut's new joint vertices take a two node blend, as Halo's own shoulder rows.

Pure functions first (sidecar format, row checks, build-time writes), then end-to-end model_overrides calls on a synthetic quad in a
temp import root: every sidecar fault must stop at override time (ImportMaterialError / ValueError raised by model_overrides itself,
before any callable is returned). Temp files only, the real import/ tree is never touched."""
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import import_3d as i3  # noqa: E402

VDT = np.dtype([("p", "<f4", 3), ("n", "i1", 3), ("pad", "u1"), ("uv", "<i2", 2), ("n0", "u1"), ("n1", "u1"), ("w", "<u2")])

# A unit quad, two triangles, one part G0_P0: the corners are the welded vertices the sidecar rows land on.
QUAD = ("o G0_P0\n"
        "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 1 1 0\n"
        "vt 0 0\nvt 1 0\nvt 0 1\nvt 1 1\n"
        "vn 0 0 1\nvn 0 0 1\nvn 0 0 1\nvn 0 0 1\n"
        "f 1/1/1 2/2/2 3/3/3\nf 2/2/2 4/4/4 3/3/3\n")
SOURCE_P = [[0, 0, 0], [1, 0, 0], [0, 1, 0], [1, 1, 0]]
SOURCE_N0 = [1, 7, 2, 9]          # the original skin of the quad's four corners
SOURCE_TRIS = [0, 1, 2, 1, 3, 2]


def source():
    v = np.zeros(4, VDT)
    v["p"] = SOURCE_P
    v["n0"] = SOURCE_N0
    v["n1"] = 0
    v["w"] = 32767
    return v


def by_pos(out):
    """position -> (node0, node1, weight) of the built vertices."""
    return {tuple(round(float(c), 3) for c in p): (int(a), int(b), int(w)) for p, a, b, w in zip(out["p"], out["n0"], out["n1"], out["w"])}


class Temp(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        for patch in (mock.patch.object(i3, "EXPORT", self.tmp / "export" / "3d"),
                      mock.patch.object(i3, "IMPORT", self.tmp / "import" / "3d")):
            patch.start()
            self.addCleanup(patch.stop)

    def model(self, name="marine", obj=QUAD, sidecar=None, raw=None):
        """Write <name>.obj (and its sidecar) under the temp import root; sidecar is a python value (json), raw is literal text."""
        d = i3.IMPORT / "characters" / "marine"
        d.mkdir(parents=True, exist_ok=True)
        (d / f"{name}.obj").write_text(obj, encoding="utf-8")
        if raw is not None:
            (d / f"{name}.skin.json").write_text(raw, encoding="utf-8")
        elif sidecar is not None:
            (d / f"{name}.skin.json").write_text(json.dumps(sidecar), encoding="utf-8")
        return d / f"{name}.obj"

    @staticmethod
    def tag(nodes=16):
        t = mock.Mock(index=7)
        t.node = {"base map u scale": 1.0, "base map v scale": 1.0, "shaders": [], "nodes": [{}] * nodes,
                  "geometries": [{"parts": [{"vertex count": 4, "triangle count": 2, "shader index": -1}]}]}
        return t, {7: "characters/marine"}


class SidecarFile(unittest.TestCase):
    def test_file_name_follows_each_obj(self):
        for obj, side in (("marine.obj", "marine.skin.json"), ("marine_far.obj", "marine_far.skin.json"),
                          ("marine_xfar.obj", "marine_xfar.skin.json"), ("marine_arena.obj", "marine_arena.skin.json")):
            self.assertEqual(i3.skin_blend_file(Path("a") / obj).name, side)

    def test_no_sidecar_is_empty(self):
        with tempfile.TemporaryDirectory() as d:
            self.assertEqual(i3.load_skin_blends(Path(d) / "x.obj"), {})

    def test_rows_are_keyed_by_geometry_and_part(self):
        with tempfile.TemporaryDirectory() as d:
            obj = Path(d) / "marine.obj"
            Path(d, "marine.skin.json").write_text(json.dumps({"G16_P0": [[0.1, 0.2, 0.3, 13, 15, 0.5]]}))
            got = i3.load_skin_blends(obj)
        self.assertEqual(list(got), [(16, 0)])
        self.assertEqual(got[(16, 0)].tolist(), [[0.1, 0.2, 0.3, 13, 15, 0.5]])


class SidecarFormat(unittest.TestCase):
    """load_skin_blends: every format fault is a ValueError that names the row (never AttributeError, never silently skipped)."""

    def load(self, text):
        with tempfile.TemporaryDirectory() as d:
            obj = Path(d) / "marine.obj"
            Path(d, "marine.skin.json").write_text(text, encoding="utf-8")
            return i3.load_skin_blends(obj)

    def test_faults_are_refused_with_their_cause(self):
        cases = (
            ("[]", "top level must be an object"),
            ('"G1_P0"', "top level must be an object"),
            ('{"arm": []}', "'arm' is not a part name"),
            ('{"G1_P0": {}}', "must be a list"),
            ('{"G1_P0": [[0, 0, 0, 13, 15]]}', "needs 6 values"),
            ('{"G1_P0": [[NaN, 0, 0, 13, 15, 0.5]]}', "position x, y, z must be finite"),
            ('{"G1_P0": [[0, 0, 0, 13, 15, "0.5"]]}', "weight must be a finite number"),
            ('{"G1_P0": [[0, 0, 0, 13, 15, NaN]]}', "weight must be a finite number"),
            ('{"G1_P0": [[0, 0, 0, 13, 15, 0]]}', "bad weight 0"),
            ('{"G1_P0": [[0, 0, 0, 13, 15, 1.5]]}', "bad weight 1.5"),
            ('{"G1_P0": [[0, 0, 0, 13, 15, 0.00001]]}', "too small to store"),
            ('{"G1_P0": [[0, 0, 0, 13.7, 15, 0.5]]}', "node0 13.7 is not an integer node index"),
            ('{"G1_P0": [[0, 0, 0, 13, 15.0, 0.5]]}', "node1 15.0 is not an integer node index"),
            ('{"G1_P0": [[0, 0, 0, 13, true, 0.5]]}', "node1 True is not an integer node index"),
            ('{"G1_P0": [[0, 0, 0, 13, 255, 0.5]]}', "node1 255 is outside 0..254"),
            ('{"G1_P0": [[0, 0, 0, -1, 15, 0.5]]}', "node0 -1 is outside 0..254"),
            ('{"G1_P0": [[0, 0, 0, 13, 13, 0.5]]}', "node0 and node1 are both 13"),
            ('{"G1_P0": [[0, 0, 0, 13, 15,', "not valid JSON"),
        )
        for text, cause in cases:
            with self.subTest(text=text), self.assertRaisesRegex(ValueError, cause):
                self.load(text)

    def test_weight_one_needs_no_second_node(self):
        got = self.load('{"G1_P0": [[0, 0, 0, 13, 13, 1]]}')
        self.assertEqual(got[(1, 0)].tolist(), [[0, 0, 0, 13, 13, 1]])


class RowChecks(unittest.TestCase):
    """check_skin_rows: the override-time checks (vertex match, node range, one row per vertex)."""
    pos = np.array([[0, 0, 0], [1, 0, 0], [0, 1, 0], [1, 1, 0]], np.float32)

    def test_valid_rows_pass(self):
        i3.check_skin_rows(self.pos, np.array([[1, 0, 0, 3, 5, 0.25]]), 16, "w")
        i3.check_skin_rows(self.pos, np.array([[1, 0, 0, 3, 99, 1.0]]), 16, "w")   # weight 1: node1 is not used

    def test_stale_row(self):
        with self.assertRaisesRegex(ValueError, "no vertex of this part"):
            i3.check_skin_rows(self.pos, np.array([[5, 5, 5, 3, 5, 0.25]]), 16, "w")

    def test_node_ranges(self):
        with self.assertRaisesRegex(ValueError, "node0 16 but the model has 16 nodes"):
            i3.check_skin_rows(self.pos, np.array([[1, 0, 0, 16, 5, 0.25]]), 16, "w")
        with self.assertRaisesRegex(ValueError, "node1 16 but the model has 16 nodes"):
            i3.check_skin_rows(self.pos, np.array([[1, 0, 0, 3, 16, 0.25]]), 16, "w")

    def test_one_vertex_takes_one_row(self):
        with self.assertRaisesRegex(ValueError, "one vertex takes one row"):
            i3.check_skin_rows(self.pos, np.array([[1, 0, 0, 3, 5, 0.25], [1, 0, 0, 4, 6, 0.5]]), 16, "w")

    def test_identical_repeated_row_is_fine(self):
        i3.check_skin_rows(self.pos, np.array([[1, 0, 0, 3, 5, 0.25], [0, 1, 0, 2, 2, 1.0], [1, 0, 0, 3, 5, 0.25]]), 16, "w")


class BuildWrites(unittest.TestCase):
    def test_a_vertex_at_the_row_takes_the_blend_and_the_rest_keep_theirs(self):
        pos = np.array([[0, 0.157, 0.5], [0, 0.157, 0.5], [0, 0.3, 0.5]], np.float32)   # two corners of one position, one elsewhere
        out = np.zeros(3, VDT)
        out["p"] = pos
        out["n0"], out["n1"], out["w"] = 15, 84, 32767
        i3.skin_blends(out, pos, np.array([[0, 0.157, 0.5, 13, 15, 0.5]]), "test")
        self.assertEqual(out["n0"].tolist(), [13, 13, 15])
        self.assertEqual(out["n1"].tolist(), [15, 15, 84])
        self.assertEqual(out["w"].tolist(), [16384, 16384, 32767])   # 0.5 * 32767 rounds to 16384 (node 0 share, convert_models VOUT)

    def test_a_stale_row_at_build_is_a_bug_message(self):
        with self.assertRaises(ValueError):
            i3.skin_blends(np.zeros(1, VDT), np.zeros((1, 3), np.float32), np.array([[1, 1, 1, 13, 15, 0.5]]), "test")


class ModelOverrideBlend(Temp):
    """End-to-end: model_overrides reads the synthetic OBJ and sidecar; the callable applies them to a source part."""

    def test_blended_vertex_takes_the_row_and_the_rest_keep_their_skin(self):
        self.model(sidecar={"G0_P0": [[1, 0, 0, 3, 5, 0.25]]})
        t, names = self.tag()
        out, tris = i3.model_overrides(None, t, names)[(0, 0)](source(), SOURCE_TRIS)
        self.assertEqual(by_pos(out), {(0.0, 0.0, 0.0): (1, 0, 32767), (1.0, 0.0, 0.0): (3, 5, 8192),
                                       (0.0, 1.0, 0.0): (2, 0, 32767), (1.0, 1.0, 0.0): (9, 0, 32767)})
        self.assertEqual(len(tris), 6)

    def test_no_sidecar_keeps_the_nearest_skin(self):
        self.model()
        t, names = self.tag()
        out, _ = i3.model_overrides(None, t, names)[(0, 0)](source(), SOURCE_TRIS)
        self.assertEqual(sorted(by_pos(out).values()), sorted([(1, 0, 32767), (7, 0, 32767), (2, 0, 32767), (9, 0, 32767)]))

    def test_far_obj_takes_its_own_sidecar(self):
        d = i3.IMPORT / "characters" / "marine"
        d.mkdir(parents=True)
        (d / "marine_far.obj").write_text(QUAD, encoding="utf-8")
        (d / "marine_far.skin.json").write_text(json.dumps({"G0_P0": [[0, 1, 0, 4, 6, 0.5]]}), encoding="utf-8")
        t, names = self.tag()
        out, _ = i3.model_overrides(None, t, names, far=True)[(0, 0)](source(), SOURCE_TRIS)
        self.assertEqual(by_pos(out)[(0.0, 1.0, 0.0)], (4, 6, 16384))

    def test_stale_row_stops_at_override_time(self):
        self.model(sidecar={"G0_P0": [[5, 5, 5, 3, 5, 0.25]]})
        t, names = self.tag()
        with self.assertRaisesRegex(i3.ImportMaterialError, r"marine\.skin\.json G0_P0 row 0 .*no vertex of this part"):
            i3.model_overrides(None, t, names)

    def test_part_not_in_the_obj_stops_at_override_time(self):
        self.model(sidecar={"G5_P0": [[1, 0, 0, 3, 5, 0.25]]})
        t, names = self.tag()
        with self.assertRaisesRegex(i3.ImportMaterialError, "G5_P0 is not a part of marine.obj"):
            i3.model_overrides(None, t, names)

    def test_absent_part_of_the_original_stops_at_override_time(self):
        self.model(sidecar={"G0_P1": [[1, 0, 0, 3, 5, 0.25]]})
        t, names = self.tag()
        with self.assertRaisesRegex(i3.ImportMaterialError, "G0_P1 is not a part of marine.obj"):
            i3.model_overrides(None, t, names)

    def test_node0_outside_the_model_stops_at_override_time(self):
        self.model(sidecar={"G0_P0": [[1, 0, 0, 16, 5, 0.25]]})
        t, names = self.tag(nodes=16)
        with self.assertRaisesRegex(i3.ImportMaterialError, "node0 16 but the model has 16 nodes"):
            i3.model_overrides(None, t, names)

    def test_node1_outside_the_model_stops_when_blended(self):
        self.model(sidecar={"G0_P0": [[1, 0, 0, 3, 40, 0.25]]})
        t, names = self.tag(nodes=16)
        with self.assertRaisesRegex(i3.ImportMaterialError, "node1 40 but the model has 16 nodes"):
            i3.model_overrides(None, t, names)

    def test_node1_is_not_checked_at_weight_one(self):
        self.model(sidecar={"G0_P0": [[1, 0, 0, 3, 40, 1]]})
        t, names = self.tag(nodes=16)
        out, _ = i3.model_overrides(None, t, names)[(0, 0)](source(), SOURCE_TRIS)
        self.assertEqual(by_pos(out)[(1.0, 0.0, 0.0)], (3, 40, 32767))

    def test_two_rows_on_one_vertex_stop_at_override_time(self):
        self.model(sidecar={"G0_P0": [[1, 0, 0, 3, 5, 0.25], [1, 0, 0, 4, 6, 0.5]]})
        t, names = self.tag()
        with self.assertRaisesRegex(i3.ImportMaterialError, "one vertex takes one row"):
            i3.model_overrides(None, t, names)

    def test_repeated_identical_row_applies(self):
        self.model(sidecar={"G0_P0": [[1, 0, 0, 3, 5, 0.25], [1, 0, 0, 3, 5, 0.25]]})
        t, names = self.tag()
        out, _ = i3.model_overrides(None, t, names)[(0, 0)](source(), SOURCE_TRIS)
        self.assertEqual(by_pos(out)[(1.0, 0.0, 0.0)], (3, 5, 8192))

    def test_bad_sidecar_format_stops_at_override_time(self):
        self.model(raw='[["G0_P0", []]]')
        t, names = self.tag()
        with self.assertRaisesRegex(ValueError, "top level must be an object"):
            i3.model_overrides(None, t, names)

    def test_bad_weight_stops_at_override_time(self):
        self.model(sidecar={"G0_P0": [[1, 0, 0, 3, 5, 2]]})
        t, names = self.tag()
        with self.assertRaisesRegex(ValueError, "bad weight 2"):
            i3.model_overrides(None, t, names)


class DeleteImportedFile(Temp):
    """clear_override(delete_file=True) takes the blend sidecar with the OBJ and the .mtl (an orphan sidecar would stop the next build)."""

    def test_the_sidecar_goes_with_the_obj(self):
        obj = self.model(sidecar={"G0_P0": [[1, 0, 0, 3, 5, 0.25]]})
        obj.with_suffix(".mtl").write_text("newmtl x")
        self.assertTrue(i3.skin_blend_file(obj).exists())
        i3.clear_override("a10", "model", "characters/marine", delete_file=True)   # a10 keeps the flat import root, which Temp.model writes
        self.assertFalse(obj.exists() or obj.with_suffix(".mtl").exists() or i3.skin_blend_file(obj).exists())

class MultiPartSidecar(Temp):
    """Every part's build callable applies its OWN sidecar rows (regression: build() once read the loop's last gi / pi, so a model with several
    sidecar parts stopped with 'matches no vertex of the cut' or blended the wrong part)."""

    TWO = ("o G0_P0\nv 0 0 0\nv 1 0 0\nv 0 1 0\nv 1 1 0\nvt 0 0\nvt 1 0\nvt 0 1\nvt 1 1\nvn 0 0 1\nvn 0 0 1\nvn 0 0 1\nvn 0 0 1\n"
           "f 1/1/1 2/2/2 3/3/3\nf 2/2/2 4/4/4 3/3/3\n"
           "o G0_P1\nv 10 0 0\nv 11 0 0\nv 10 1 0\nv 11 1 0\nvt 0 0\nvt 1 0\nvt 0 1\nvt 1 1\nvn 0 0 1\nvn 0 0 1\nvn 0 0 1\nvn 0 0 1\n"
           "f 5/5/5 6/6/6 7/7/7\nf 6/6/6 8/8/8 7/7/7\n")

    @staticmethod
    def tag2():
        part = {"vertex count": 4, "triangle count": 2, "shader index": -1}
        t = mock.Mock(index=7)
        t.node = {"base map u scale": 1.0, "base map v scale": 1.0, "shaders": [], "nodes": [{}] * 16, "geometries": [{"parts": [dict(part), dict(part)]}]}
        return t, {7: "characters/marine"}

    def test_each_part_gets_its_own_rows(self):
        self.model(obj=self.TWO, sidecar={"G0_P0": [[1, 0, 0, 3, 5, 0.25]], "G0_P1": [[11, 0, 0, 4, 6, 0.5]]})
        t, names = self.tag2()
        res = i3.model_overrides(None, t, names)
        self.assertEqual(sorted(res), [(0, 0), (0, 1)])
        src1 = source()
        src1["p"] = [[10, 0, 0], [11, 0, 0], [10, 1, 0], [11, 1, 0]]
        for key in sorted(res):   # the order convert_models takes them in must not matter
            out, _ = res[key](source() if key == (0, 0) else src1, SOURCE_TRIS)
            row = {(0, 0): ((1.0, 0.0, 0.0), (3, 5, 8192)), (0, 1): ((11.0, 0.0, 0.0), (4, 6, 16384))}[key]
            self.assertEqual(by_pos(out)[row[0]], row[1], key)
            self.assertEqual(sum(1 for v in by_pos(out).values() if v[1] in (5, 6)), 1, key)   # one blended vertex in each part, none borrowed from the other


if __name__ == "__main__":
    unittest.main()
