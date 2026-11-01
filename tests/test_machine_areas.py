"""R7 (the lead's ruling with scholar's condition 2026-10-31): a machine or control outside every cluster box goes to its nearest BSP plus every BSP within
SEAM_REACH (3 wu); one inside two or more boxes keeps all of them. Real data: a50 (b15: holo_panels + prison_loop, 209 KB, were pinned in all four BSPs)."""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import vehicle_audio as va  # noqa: E402


def box_dist(box, pos):
    import numpy as np
    p = np.asarray(pos, dtype=np.float32)
    return float(np.sqrt((np.maximum(np.maximum(box[0] - p, p - box[1]), 0.0) ** 2).sum(1)).min())


class SyntheticRule(unittest.TestCase):
    def test_nearest_plus_seam(self):
        import numpy as np
        box = lambda lo, hi: (np.array([lo], dtype=np.float32), np.array([hi], dtype=np.float32))
        boxes = [box((0, 0, 0), (10, 10, 10)), box((12, 0, 0), (20, 10, 10)), box((40, 0, 0), (50, 10, 10))]
        areas, index = ["a", "b", "c"], {"a": 1, "b": 1, "c": 1}
        self.assertEqual(va.area_names(boxes, areas, index, (11, 5, 5), nearest=True), {"a", "b"})      # on the seam: both
        self.assertEqual(va.area_names(boxes, areas, index, (5, 5, 14), nearest=True), {"a"})           # 4 wu over a, 8.1 from b: b is past best + 3
        self.assertEqual(va.area_names(boxes, areas, index, (11, 5, 14), nearest=True), {"a", "b"})     # over the seam
        self.assertEqual(va.area_names(boxes, areas, index, (30, 5, 5), nearest=True), {"b", "c"})      # 10 from b and from c, 20 from a
        self.assertEqual(va.area_names(boxes, areas, index, (9, 5, 5), nearest=True), {"a", "b"})       # inside a, 3 wu from b: b joins
        self.assertEqual(va.area_names(boxes, areas, index, (9, 5, 5)), {"a"})                          # vehicles: the box only
        self.assertEqual(va.area_names(boxes, areas, index, (30, 5, 5)), {"a", "b", "c"})               # vehicles keep the old rule


class A50Machines(unittest.TestCase):
    def test_no_machine_loses_a_bsp_it_touches(self):
        base = ROOT / "assets_build" / "a50"
        if not (base / "bsp" / "bsp_index.json").exists():
            self.skipTest("a50 not built")
        try:
            import halotags as ht
            import sfx_areas as sa
            m = ht.load_map("a50")
        except Exception as e:   # no source map on this machine
            self.skipTest(f"a50 tags unavailable: {e}")
        scn = m.find("scnr")[0].node
        index = json.loads((base / "bsp" / "bsp_index.json").read_text(encoding="utf-8"))
        areas = [e["structure bsp"].path.split("\\")[-1] for e in scn["structure bsps"]]
        boxes = [sa.chunk_boxes(base / "bsp" / f"{a}.dcb") if (base / "bsp" / f"{a}.dcb").exists() else None for a in areas]
        moved = 0
        for plural, palette in va.MACHINE_KINDS:
            for pl in scn[plural]:
                pos = tuple(pl["position"])
                old, new = va.area_names(boxes, areas, index, pos), va.area_names(boxes, areas, index, pos, nearest=True)
                inside = {areas[b] for b, bx in enumerate(boxes) if bx is not None and box_dist(bx, pos) <= 0.5 and areas[b] in index}
                self.assertTrue(inside <= new, f"{pos}: inside {inside}, given {new}")
                near = {areas[b] for b, bx in enumerate(boxes) if bx is not None and box_dist(bx, pos) <= va.SEAM_REACH and areas[b] in index}
                self.assertTrue(near <= new, f"{pos}: within 3 wu of {near}, given {new}")
                every = {a for a in areas if a in index}
                self.assertTrue(new and (new <= old if old == every else old <= new))   # boxless: fewer; boxed: the box and its seam neighbours
                moved += new != old
                if new != old:
                    self.assertNotIn("a50_exterior", new, pos)   # every reassigned one is an interior machine
        self.assertGreater(moved, 20)


if __name__ == "__main__":
    unittest.main()
