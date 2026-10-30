"""A hand cut that carries skin sidecar rows (import_3d.py, <name>.skin.json) is never decimated again by convert_models.py.

decimate_to keeps one node per vertex, so a second machine pass over a blended elbow loop collapses the blended vertices away (the trap is pinned
below on a synthetic 150 triangle cut). import_3d marks such a part's override callable (skin_blended); convert_models.mark_blended records the part
under its version (blend_key: the near OVERRIDE or the far FAR_OVERRIDE table) and both decimation sites (the budget pass and the character tier pass)
leave it whole with a printed warning (blended_exempt). The far version of a part whose rows sit only in the near hand cut is still decimated."""
import io
import re
import sys
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from unittest import mock

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_models as cm  # noqa: E402
import import_3d as i3  # noqa: E402
from test_import_3d_blend import Temp  # noqa: E402  (the temp import root and synthetic tag of the sidecar tests)

SOURCE = (ROOT / "tools" / "assets" / "convert_models.py").read_text(encoding="utf-8")
GRID = 12


def grid():
    """A bumpy 12 x 12 vertex grid (242 triangles); a band of 20 vertices is blended 13/15 at weight 0.5."""
    v = np.zeros(GRID * GRID, cm.VOUT)
    at = lambda i, j: i * GRID + j
    for i in range(GRID):
        for j in range(GRID):
            v["p"][at(i, j)] = (i * 0.01, j * 0.01, 0.002 * ((i * 7 + j * 3) % 5))
    v["n0"], v["n1"], v["w"] = 3, 255, 32767
    tris = []
    for i in range(GRID - 1):
        for j in range(GRID - 1):
            a, b, c, d = at(i, j), at(i + 1, j), at(i, j + 1), at(i + 1, j + 1)
            tris += [a, b, c, b, d, c]
    band = [at(5, j) for j in range(GRID)] + [at(6, j) for j in range(8)]
    v["n0"][band], v["n1"][band], v["w"][band] = 3, 5, 16384
    return v, tris, band


def blended_left(v):
    return int(((v["n1"] == 5) & (v["w"] == 16384)).sum())


def cut(marked):
    """A stand-in override callable: identity geometry, skin_blended set the way import_3d.model_overrides sets it."""
    def override(v, tris):
        return v, tris
    override.skin_blended = marked
    return override


class Trap(unittest.TestCase):
    def test_a_second_decimation_pass_collapses_blended_vertices(self):
        v, tris, band = grid()
        self.assertEqual(len(tris) // 3, 242)
        out_v, out_t = cm.decimate_to(v, tris, 150, True)
        self.assertLessEqual(len(out_t) // 3, 150)
        self.assertLess(blended_left(out_v), len(band))   # the reason blended parts must not take the pass


class Exempt(unittest.TestCase):
    def test_a_blended_part_stays_whole_and_the_build_says_so(self):
        part = {"name": "arm"}
        out = io.StringIO()
        with redirect_stdout(out):
            self.assertTrue(cm.blended_exempt({cm.blend_key(part, False)}, part, "marine G16", 152, 90))
        self.assertRegex(out.getvalue(), r"WARNING: marine G16: hand cut with skin blend rows kept whole \(152 triangles; .* 90\)")

    def test_any_other_part_is_not_exempt_and_prints_nothing(self):
        out = io.StringIO()
        with redirect_stdout(out):
            other, part = {"a": 1}, {"b": 2}   # both alive: an id() of a freed dict can be reused
            self.assertFalse(cm.blended_exempt({cm.blend_key(other, False)}, part, "marine G16", 152, 90))
            self.assertFalse(cm.blended_exempt(set(), part, "marine G16", 152, 90))
        self.assertEqual(out.getvalue(), "")

    def test_the_synthetic_part_survives_when_marked(self):
        v, tris, band = grid()
        part = {"name": "arm"}
        blended = {cm.blend_key(part, False)}
        kept_v, kept_t = v, tris
        with redirect_stdout(io.StringIO()):
            if not cm.blended_exempt(blended, part, "t", len(tris) // 3, 150):   # the call every decimation site makes
                kept_v, kept_t = cm.decimate_to(v, tris, 150, True)
        self.assertEqual((len(kept_t) // 3, blended_left(kept_v)), (242, len(band)))

    def test_the_version_key_separates_near_and_far_reads_of_one_part(self):
        part = {"name": "arm"}
        self.assertNotEqual(cm.blend_key(part, False), cm.blend_key(part, True))
        self.assertEqual(cm.blend_key(part, 1), cm.blend_key(part, True))   # the far flag is a bool key


class Versions(unittest.TestCase):
    """The same part dict is read for the near and the far version (parts_of). Each version's decimation site asks blended_exempt with its own
    far flag, so a mark carries the version whose hand cut wrote it. Scenario (a): far sidecar rows only. Scenario (b): near rows only."""

    def sites(self, blended, part, label, n, want):
        """Run the two checks the decimation sites make for one part: returns (near exempt, far exempt), printed warnings discarded."""
        with redirect_stdout(io.StringIO()):
            near = cm.blended_exempt(blended, part, label, n, want, far=False)   # site 2 (the tier pass) and site 1 near rows
            far = cm.blended_exempt(blended, part, label, n, want, far=True)     # site 1 role "far"
        return near, far

    def test_a_far_sidecar_rows_only_keep_the_far_part_whole_and_decimate_the_near(self):
        v, tris, band = grid()
        part = {"name": "arm"}
        blended = set()
        cm.mark_blended(blended, part, cut(True), True)      # FAR_OVERRIDE[(gi, pi)] carries rows
        near, far = self.sites(blended, part, "marine G16", 242, 150)
        self.assertFalse(near)   # the near part goes through decimate_to as before
        self.assertTrue(far)     # the far part is kept whole
        with redirect_stdout(io.StringIO()):
            near_v, near_t = cm.decimate_to(v, tris, 150, True)   # what the near site does
        self.assertLessEqual(len(near_t) // 3, 150)
        self.assertLess(blended_left(near_v), len(band))

    def test_b_near_rows_only_keep_the_near_part_whole_and_decimate_the_far(self):
        v, tris, band = grid()
        part = {"name": "arm"}
        blended = set()
        near_cut = cut(True)
        cm.mark_blended(blended, part, near_cut, False)   # OVERRIDE[(gi, pi)] with rows: the near read
        cm.mark_blended(blended, part, near_cut, False)   # the far read with no FAR_OVERRIDE runs the same OVERRIDE callable: same mark
        near, far = self.sites(blended, part, "marine G16", 242, 150)
        self.assertTrue(near)    # the near part is kept whole
        self.assertFalse(far)    # the far part (no far cut of its own) is still decimated
        with redirect_stdout(io.StringIO()):
            far_v, far_t = cm.decimate_to(v, tris, 150, False)
        self.assertLessEqual(len(far_t) // 3, 150)
        self.assertLess(blended_left(far_v), len(band))

    def test_b2_near_rows_with_a_far_cut_on_another_part_keep_the_far_of_the_near_part_decimated(self):
        """A far cut that leaves this part out (FAR_OVERRIDE for another pi) still draws this part through its near OVERRIDE: the far version of
        this part is decimated, the near is kept whole (the same rule as b)."""
        part = {"name": "arm"}
        blended = set()
        cm.mark_blended(blended, part, cut(True), False)
        cm.mark_blended(blended, {"other": 1}, cut(False), True)   # another part's far cut: no mark for this dict
        self.assertEqual(blended, {cm.blend_key(part, False)})
        near, far = self.sites(blended, part, "marine G16", 242, 150)
        self.assertTrue(near)
        self.assertFalse(far)

    def test_a_callable_without_the_mark_records_nothing(self):
        part = {"name": "arm"}
        blended = set()
        cm.mark_blended(blended, part, cut(False), True)
        cm.mark_blended(blended, part, lambda v, t: (v, t), False)
        self.assertEqual(blended, set())


class Indices(unittest.TestCase):
    def test_a_part_at_the_uint16_limit_passes_and_one_past_it_stops_the_build(self):
        cm.check_part_indices(65536, "t")   # indices 0..65535
        with self.assertRaisesRegex(ValueError, r"^t: 65537 vertices; a part's uint16 triangle indices stop at 65536$"):
            cm.check_part_indices(65537, "t")


class Wiring(unittest.TestCase):
    """Source pins on convert_models.py: the marks, both decimation sites, the index guards."""

    def test_parts_of_records_blended_override_parts_by_version(self):
        self.assertIn("mark_blended(blended, p, FAR_OVERRIDE[(gi, pi)], True)", SOURCE)
        self.assertIn("mark_blended(blended, p, OVERRIDE[(gi, pi)], False)", SOURCE)
        self.assertNotIn("blended.add(id(p))", SOURCE)

    def test_the_budget_decimation_site_checks_the_exemption_for_its_version(self):
        self.assertIn('if target < total and n > 8 and not blended_exempt(blended, p, f"{tag.path} G{gi}", n, max(8, target * n // total), far=role == "far"):', SOURCE)

    def test_the_tier_decimation_site_checks_the_exemption_for_the_near_version(self):
        self.assertRegex(SOURCE, r'for p, v, tris in src:\n\s+if blend_key\(p, False\) in blended and \(isinstance\(spec, float\) or \(target < total and len\(tris\) // 3 > 8\)\):\n\s+blended_exempt\([^\n]+far=False\)\n\s+elif isinstance\(spec, float\):\n\s+v, tris = decimate_part\(v, tris, \(spec, None\)\)')

    def test_every_decimation_call_in_convert_is_inside_a_guarded_span(self):
        """Each decimate_to / decimate_by_bone / decimate_part / uv_cut call in convert() is in one of three spans: the part reader's DECIMATE branch (an
        override takes the elif before it), the guarded budget site, or the guarded tier site. A new call outside them fails here."""
        body = SOURCE[SOURCE.index("    read = {}   # (geometry index"):]
        span = lambda start, end: (body.index(start), body.index(end, body.index(start)))
        spans = [span("elif (gi, pi) in OVERRIDE:", "read[(gi, raw, far)].append((p, v, tris))"),
                 span("if target < total and n > 8 and not blended_exempt(", "emit_part(p, v, tris, role)"),
                 span("if blend_key(p, False) in blended and (isinstance(spec, float)", 'emit_part(p, v, tris, "near", tier=True)')]
        sites = [m.start() for m in re.finditer(r"\b(decimate_to|decimate_by_bone|decimate_part|uv_cut)\(", body)]
        self.assertGreaterEqual(len(sites), 6)
        for at in sites:
            self.assertTrue(any(lo <= at < hi for lo, hi in spans), body[max(0, at - 100):at + 60])

    def test_the_uint16_index_guards_sit_before_the_arrays_they_protect(self):
        self.assertRegex(SOURCE, r'check_part_indices\(nv, [^\n]+\)\n\s+I\.append\(np\.array\(tris, np\.uint16\)\)')
        self.assertRegex(SOURCE, r'check_part_indices\(len\(v2\), [^\n]+\)\n\s+V\.append\(v2\)\n\s+I\.append\(np\.array\(t2, np\.uint16\)\)')


class Mark(Temp):
    """import_3d marks the override callable of exactly the parts that have sidecar rows."""

    def test_only_sidecar_parts_are_marked(self):
        obj = ("o G0_P0\nv 0 0 0\nv 1 0 0\nv 0 1 0\nv 1 1 0\nvt 0 0\nvt 1 0\nvt 0 1\nvt 1 1\nvn 0 0 1\nvn 0 0 1\nvn 0 0 1\nvn 0 0 1\n"
               "f 1/1/1 2/2/2 3/3/3\nf 2/2/2 4/4/4 3/3/3\n")
        self.model(obj=obj, sidecar={"G0_P0": [[1, 0, 0, 3, 5, 0.25]]})
        tag, names = self.tag()
        with mock.patch.object(i3, "check_part", return_value=({"part": "G0_P0", "shader": None, "bitmap": None, "triangles": 2, "uv": [0, 1, 0, 1]}, [])):
            res = i3.model_overrides(None, tag, names)
        self.assertTrue(res[(0, 0)].skin_blended)
        self.model(obj=obj)   # the same part without a sidecar: not marked
        (i3.IMPORT / "characters" / "marine" / "marine.skin.json").unlink()
        with mock.patch.object(i3, "check_part", return_value=({"part": "G0_P0", "shader": None, "bitmap": None, "triangles": 2, "uv": [0, 1, 0, 1]}, [])):
            res = i3.model_overrides(None, tag, names)
        self.assertFalse(res[(0, 0)].skin_blended)


if __name__ == "__main__":
    unittest.main()
