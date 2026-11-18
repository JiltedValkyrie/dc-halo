"""The RT audit (2026-11-18, Junior's census): tools/assets/convert_models.py drop_no_area leaves no triangle with no area in a part (a real PVR draws it as a line, an emulator draws nothing; the first person
parts are on screen every frame). The rule: cross <= 1e-12 or 2 x area <= 5e-5 x the longest edge squared; a part that would lose every triangle stays whole."""
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_models as cm  # noqa: E402


def verts(points):
    v = np.zeros(len(points), dtype=[("p", "<f4", 3)])
    v["p"] = np.array(points, np.float32)
    return v


class NoArea(unittest.TestCase):
    def test_exact_zero_and_repeated_vertices_go(self):
        v = verts([(0, 0, 0), (1, 0, 0), (0, 1, 0), (2, 0, 0)])
        tris = [0, 1, 2, 0, 1, 3, 1, 1, 2]   # a real one, three points on a line, a repeated vertex
        out, n = cm.drop_no_area(v, tris)
        self.assertEqual(n, 2)
        self.assertEqual(out, [0, 1, 2])

    def test_a_sliver_goes_a_thin_real_one_stays(self):
        v = verts([(0, 0, 0), (10, 0, 0), (5, 1e-5, 0), (5, 1e-2, 0), (0, 1, 0)])
        sliver = [0, 1, 2]   # h / L = 1e-6: under 5e-5
        thin = [0, 1, 3]     # h / L = 1e-3: a real triangle
        out, n = cm.drop_no_area(v, sliver + thin + [0, 1, 4])
        self.assertEqual(n, 1)
        self.assertEqual(out, thin + [0, 1, 4])

    def test_the_first_person_sliver_class(self):
        # edge 0.07 wu, sin 1.2e-5: Junior's assault rifle fp part 1; the cross is 5.9e-8, far above the exact-zero test, so only the ratio finds it
        v = verts([(0, 0, 0), (0.07, 0, 0), (0.035, 0.07 * 1.2e-5, 0), (0, 0.07, 0)])
        out, n = cm.drop_no_area(v, [0, 1, 2, 0, 1, 3])
        self.assertEqual(n, 1)
        self.assertEqual(out, [0, 1, 3])

    def test_a_part_of_only_slivers_stays_whole(self):
        v = verts([(0, 0, 0), (1, 0, 0), (2, 0, 0)])
        out, n = cm.drop_no_area(v, [0, 1, 2])
        self.assertEqual(n, 0)
        self.assertEqual(out, [0, 1, 2])

    def test_wired_in_emit_part_after_orient(self):
        src = (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf-8")
        i = src.index("tris, weak = orient(v, tris, not (0 <= sh < len(shaders)")
        self.assertIn("tris, no_area = drop_no_area(v, tris)", src[i:i + 600])
        self.assertIn("NO_AREA_RATIO = 5e-5", src)


if __name__ == "__main__":
    unittest.main()
