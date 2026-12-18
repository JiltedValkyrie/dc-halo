"""far_cut and the FIREFIGHT marine bodies' far geometry: a cut keeps the near mesh's own openings
and opens none of its own, and the bodies' far cuts stay as made (skipped without the game data)."""
import sys
import unittest
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "assets"))
import far_cut  # noqa: E402

# per body: far triangles, far vertices drawn, sha1 of the far positions and triangles
BODY_PINS = {
    0: (306, 393, "e8c7da01ae46c71942462b6ff4b9891b5f97d868"),   # male marine
    3: (300, 390, "f62e146cf4cc6566927a7cf686c50c96dc9e7e94"),   # female marine
}
TUBE_SIDES = 12
TUBE_RINGS = 8


def open_tube():
    """A tube open at both ends: one part, two near openings."""
    angle = np.arange(TUBE_SIDES) * 2 * np.pi / TUBE_SIDES
    pos, uv = [], []
    for ring in range(TUBE_RINGS):
        for k, a in enumerate(angle):
            pos.append((np.cos(a), np.sin(a), ring * 0.5))
            uv.append((k / TUBE_SIDES, ring / TUBE_RINGS))
    tris = []
    for ring in range(TUBE_RINGS - 1):
        for k in range(TUBE_SIDES):
            a = ring * TUBE_SIDES + k
            b = ring * TUBE_SIDES + (k + 1) % TUBE_SIDES
            tris += [(a, b, b + TUBE_SIDES), (a, b + TUBE_SIDES, a + TUBE_SIDES)]
    pos = np.array(pos)
    normals = pos * np.array([1.0, 1.0, 0.0])
    return dict(positions=pos, uvs=np.array(uv), normals=normals, triangles=np.array(tris),
                bones=np.zeros(len(pos), np.int64), blended=np.zeros(len(pos), bool))


class FarCutTests(unittest.TestCase):
    def test_tube_keeps_its_two_openings(self):
        result, report = far_cut.cut([open_tube()], dict(ratio=0.5, maxerr=1.0))
        rows, tris = result[0]
        self.assertLess(len(tris), (TUBE_RINGS - 1) * TUBE_SIDES * 2)
        self.assertEqual(report["loops_kept_open"], 2)
        self.assertEqual(report["corners_unfilled"], 0)
        welded = far_cut.weld(open_tube()["positions"][rows])[0]
        faces = [[int(welded[r]) for r in t] for t in tris]
        loops = far_cut.hole_loops(faces, [True] * len(faces))
        self.assertEqual(len(loops), 2)


def body_far(body):
    import outpost_bodies as ob
    src = None
    try:
        src = ob.Sources(None)
        levels = ob.female_levels(src) if ob.BODIES[body][1] == "marine_f" else None
        return ob.build_body(src, body, levels)[4]["far"]
    except (SystemExit, OSError, StopIteration, ob.BodyError) as e:
        raise unittest.SkipTest(f"body sources not available: {e}")
    finally:
        if src is not None:
            src.close()


class BodyFarTests(unittest.TestCase):
    def test_body_cuts_pinned(self):
        for body, (tris, verts, sha1) in BODY_PINS.items():
            far = body_far(body)
            self.assertEqual((far["triangles"], far["vertices"], far["sha1"]), (tris, verts, sha1))
            self.assertEqual(far["cut"]["fill_tris"], 0, "a cut opened a hole of its own")


if __name__ == "__main__":
    unittest.main()
