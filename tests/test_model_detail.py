"""DCMD v2 object detail table (convert_models.detail_entry / convert, mapeditor formats.parse_dcmd_blob, refresh_materials).
Synthetic shader and bitmap fixtures only; no game data. Behaviour per OpenCE rasterizer_xbox_models.c (:214-252 detail
functions, :2107-2109 c[-84] detail scale on the map-scaled base texcoord), with the Dreamcast eligibility departures
documented in convert_models.py."""
import contextlib
import io
import math
import struct
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT))
import bake_impostors as bi  # noqa: E402
import convert_models as cm  # noqa: E402
import refresh_materials as rm  # noqa: E402
from tools.mapeditor import formats as F  # noqa: E402

NONE = 0xFFFFFFFF


class Dep:
    def __init__(self, tag):
        self.tag = tag

    def __bool__(self):
        return self.tag is not None


def bitmap(index, w=256, h=256, mips=8, fade=0.0, data=True):
    return SimpleNamespace(index=index, m=None, node={"bitmap data": [{"width": w, "height": h, "mipmap count": mips}] if data else [],
                                                      "detail fade factor": fade})


def soso(detail=None, func="double biased multiply", mask="none", scale=10.0, v_scale=1.0, map_u=1.0, map_v=1.0, index=1, cls="soso"):
    node = {"detail map": Dep(detail), "detail function": func, "detail mask": mask, "detail map scale": scale,
            "detail map v scale": v_scale, "map u scale": map_u, "map v scale": map_v}
    return SimpleNamespace(cls=cls, path=f"scenery\\rocks\\shaders\\rock{index}", tag=SimpleNamespace(index=index, node=node))


class EligibilityTests(unittest.TestCase):
    def test_eligible_soso(self):
        entry, reason = cm.detail_entry(soso(bitmap(5), scale=10.0, v_scale=3.0, map_u=2.0, map_v=0.5), 0, 0.5)
        self.assertIsNone(reason)
        tag, su, sv, far_sq, func, mask, flags = entry
        self.assertEqual((tag, func, mask, flags), (5, 0, 0, cm.DETAIL_ELIGIBLE))
        # OpenCE vsh: oT1 = (map-scaled base uv) * (scale, scale * v_scale); the port's base uv lacks the shader map scale.
        self.assertEqual((su, sv), (20.0, 15.0))
        far = cm.cb.detail_far(bitmap(5), 20.0, 0.5, 0)
        self.assertGreater(far, 0)
        self.assertAlmostEqual(far_sq, far * far, delta=far * far * 1e-6)

    def test_multiply_never_fades(self):
        entry, reason = cm.detail_entry(soso(bitmap(5), func="multiply"), 0, 0.5)
        self.assertIsNone(reason)
        self.assertEqual((entry[4], entry[6]), (1, cm.DETAIL_ELIGIBLE))
        self.assertEqual(entry[3], cm.cb.DETAIL_FAR_UNLIMITED)

    def test_rejections(self):
        cases = [
            (soso(bitmap(5), cls="senv"), 0, "not soso"),
            (None, 0, "not soso"),
            (soso(None), 0, "no detail map"),
            (soso(bitmap(5, data=False)), 0, "no detail map"),
            (soso(bitmap(5)), 3, "kind 3"),
            (soso(bitmap(5)), 1, "kind 1"),
            (soso(bitmap(5), func="double biased add"), 0, "func a+2b-1"),
            (soso(bitmap(5), mask="reflection mask"), 0, "mask"),
            (soso(bitmap(5), mask="change color mask inverse"), 0, "mask"),
            (soso(bitmap(5, mips=8, fade=1.0)), 0, "grey"),   # Xbox mip 0 already grey: nothing to draw
        ]
        for shader, kind, want in cases:
            with self.subTest(want=want, kind=kind):
                entry, reason = cm.detail_entry(shader, kind, 0.5)
                self.assertEqual(reason, want)
                self.assertEqual(entry[6] & cm.DETAIL_ELIGIBLE, 0)
                self.assertEqual(entry[3], 0.0)

    def test_rejected_entries_keep_tag_func_mask(self):
        entry, _ = cm.detail_entry(soso(bitmap(7), func="double biased add", mask="reflection mask"), 0, 0.5)
        self.assertEqual((entry[0], entry[4], entry[5]), (7, 2, 2))
        self.assertEqual(cm.detail_entry(soso(None), 0, 0.5)[0], cm.DETAIL_EMPTY)

    def test_vertex_masked_detail(self):
        # The Chief's armor: 2ab under the multipurpose RED (OpenCE R1), carried per vertex, so eligible only when the vertices hold it.
        self.assertEqual(cm.MASKED_DETAIL_MODELS, ("characters\\cyborg\\cyborg",))
        for mask, index in (("reflection mask", 2), ("reflection mask inverse", 1)):
            with self.subTest(mask=mask):
                entry, reason = cm.detail_entry(soso(bitmap(5), mask=mask), 0, 0.5, vertex_mask=True)
                self.assertIsNone(reason)
                self.assertEqual((entry[5], entry[6]), (index, cm.DETAIL_ELIGIBLE))
                self.assertGreater(entry[3], 0.0)
                self.assertEqual(cm.detail_entry(soso(bitmap(5), mask=mask), 0, 0.5)[1], "mask")   # other models: no vertex copy
        for mask in ("self illumination mask", "change color mask inverse", "auxiliary mask"):   # not RED: still per pixel only
            with self.subTest(mask=mask):
                self.assertEqual(cm.detail_entry(soso(bitmap(5), mask=mask), 0, 0.5, vertex_mask=True)[1], "mask")
        self.assertEqual(cm.detail_mask_of(soso(bitmap(5), mask="reflection mask")), 2)
        self.assertEqual(cm.detail_mask_of(soso(bitmap(5), cls="senv")), 0)


def model_fixture(shaders):
    """A one-region model with one triangle part per shader (two triangles of a unit quad, uv 0..1)."""
    verts = np.zeros(4, dtype=cm.VOUT)
    verts["p"] = [(0, 0, 0), (2, 0, 0), (2, 2, 0), (0, 2, 0)]
    verts["n"][:, 2] = 127
    verts["n1"] = 255
    verts["w"] = 32767
    verts["uv"] = [(0, 0), (32767, 0), (32767, 32767), (0, 32767)]
    tris = [0, 1, 2, 0, 2, 3]
    node = {"name": "root", "parent node index": -1, "first child node index": -1, "next sibling node index": -1,
            "default translation": (0, 0, 0), "default rotation": (0, 0, 0, 1), "node distance from parent": 0}
    perm = {"name": "base", "markers": [], "flags": 0, **{key: 0 for key in ("super high", "high", "medium", "low", "super low")}}
    parts = [{"vertex count": 4, "triangle count": 2, "shader index": i, "flags": 0, "centroid": (0, 0, 0)} for i in range(len(shaders))]
    tag = SimpleNamespace(index=7, path="scenery\\rocks\\boulder", node={"base map u scale": 1, "base map v scale": 1,
        "nodes": [node], "regions": [{"name": "base", "permutations": [perm]}],
        "shaders": [{"shader": s, "permutation": 0} for s in shaders], "geometries": [{"parts": parts}]})
    return tag, verts, tris


def convert(shaders, kind=0):
    tag, verts, tris = model_fixture(shaders)
    with mock.patch.object(cm, "BUDGETS", {}), mock.patch.object(cm, "DECIMATE", None), \
            mock.patch.object(cm, "OVERRIDE", {}), mock.patch.object(cm, "read_part", return_value=(verts, tris)), \
            mock.patch.object(cm.cb, "base_map", return_value=(40, kind)), mock.patch.object(cm.cb, "two_sided", return_value=False):
        return cm.convert(None, tag)


class BlobTests(unittest.TestCase):
    def test_v2_header_and_table(self):
        shaders = [soso(bitmap(5), index=1), soso(None, index=2), soso(bitmap(6), mask="reflection mask", index=3)]
        blob, stats, _ = convert(shaders)
        version = struct.unpack_from("<H", blob, 18)[0]
        self.assertEqual(version, 2)
        detail_off, detail_count = struct.unpack_from("<II", blob, 72)
        self.assertEqual(detail_count, len(shaders))
        self.assertEqual(detail_off % 32, 0)
        icount = struct.unpack_from("<I", blob, 24)[0]
        index_off = struct.unpack_from("<9I", blob, 36)[8]
        self.assertGreaterEqual(detail_off, index_off + 2 * icount)
        self.assertEqual(len(blob), detail_off + cm.DETAIL_ENTRY.size * detail_count)
        rows = [cm.DETAIL_ENTRY.unpack_from(blob, detail_off + 20 * i) for i in range(detail_count)]
        self.assertEqual([(r[0], r[6]) for r in rows], [(5, 1), (NONE, 0), (6, 0)])
        # far from the part's uv density: 2 wu per base uv unit (quad 2 x 2 wu over uv 0..1)
        far = cm.cb.detail_far(bitmap(5), 10.0, 2.0, 0)
        self.assertAlmostEqual(math.sqrt(rows[0][3]), far, places=3)
        self.assertEqual([(d["shader"], d["reason"]) for d in stats["detail"]],
                         [(shaders[0].path, None), (shaders[2].path, "mask")])

    def test_kind_from_base_map(self):
        blob, _, _ = convert([soso(bitmap(5))], kind=3)
        off = struct.unpack_from("<I", blob, 72)[0]
        self.assertEqual(cm.DETAIL_ENTRY.unpack_from(blob, off)[6], 0)

    def test_formats_round_trip(self):
        shaders = [soso(bitmap(5), index=1), soso(bitmap(6), func="multiply", index=2)]
        blob, _, _ = convert(shaders)
        d = F.parse_dcmd_blob(blob)
        off = struct.unpack_from("<I", blob, 72)[0]
        self.assertEqual(d.version, 2)
        self.assertEqual(d.details, [cm.DETAIL_ENTRY.unpack_from(blob, off + 20 * i) for i in range(2)])
        self.assertEqual(len(d.shaders), 2)
        bad = bytearray(blob)
        struct.pack_into("<I", bad, 72, len(blob) - 10)
        with self.assertRaises(ValueError):
            F.parse_dcmd_blob(bytes(bad))
        bad = bytearray(blob)
        struct.pack_into("<I", bad, 76, 3)
        with self.assertRaises(ValueError):
            F.parse_dcmd_blob(bytes(bad))
        v1 = bytearray(blob[:off])   # a v1 blob (custom_models.py) has no table and zero header words
        struct.pack_into("<H", v1, 18, 1)
        struct.pack_into("<II", v1, 72, 0, 0)
        self.assertEqual(F.parse_dcmd_blob(bytes(v1)).details, [])

    def test_impostor_reader_accepts_v2(self):
        blob, _, _ = convert([soso(bitmap(5))])
        self.assertEqual([s for s, _, _ in bi.parse_dcmd(blob)["pieces"]], [0])


def archive(blob):
    head = (8 + 12 + 31) & ~31
    table = b"DCMP" + struct.pack("<I", 1) + struct.pack("<III", 7, head, len(blob))
    return table + b"\0" * (head - len(table)) + blob


class RefreshTests(unittest.TestCase):
    def lookup(self, shaders):
        return {s.tag.index: s for s in shaders}

    def test_refresh_keeps_table(self):
        shaders = [soso(bitmap(5), index=1), soso(bitmap(6), index=2)]
        blob, _, _ = convert(shaders)
        pak = archive(blob)
        off = 32 + struct.unpack_from("<I", blob, 72)[0]
        with mock.patch.object(rm.convert_bsp, "base_map", return_value=(30, 0)):
            out, changed = rm.refresh_models(pak, self.lookup(shaders))
        self.assertEqual(changed, 2)
        self.assertEqual(len(out), len(pak))
        self.assertEqual(out[off:off + 40], pak[off:off + 40])
        table = 32 + struct.unpack_from("<I", blob, 52)[0]
        self.assertEqual(struct.unpack_from("<HI", out, table + 6), (0, 30))

    def test_refresh_refuses_kind_change_under_eligible_detail(self):
        shaders = [soso(bitmap(5), index=1)]
        pak = archive(convert(shaders)[0])
        with mock.patch.object(rm.convert_bsp, "base_map", return_value=(30, 3)):
            with self.assertRaises(ValueError):
                rm.refresh_models(pak, self.lookup(shaders))
        ineligible = [soso(bitmap(5), mask="reflection mask", index=1)]   # no eligible layer: kind may change
        pak = archive(convert(ineligible)[0])
        with mock.patch.object(rm.convert_bsp, "base_map", return_value=(30, 3)):
            self.assertEqual(rm.refresh_models(pak, self.lookup(ineligible))[1], 1)

    def test_refresh_rejects_bad_table(self):
        shaders = [soso(bitmap(5), index=1)]
        blob = bytearray(convert(shaders)[0])
        struct.pack_into("<I", blob, 76, 2)
        with mock.patch.object(rm.convert_bsp, "base_map", return_value=(30, 0)):
            with self.assertRaises(ValueError):
                rm.refresh_models(archive(bytes(blob)), self.lookup(shaders))


class CensusTests(unittest.TestCase):
    def test_census_lists_shaders(self):
        infos = [{"detail": [{"shader": "a", "bitmap": 5, "far": 9.5, "reason": None},
                             {"shader": "b", "bitmap": 6, "far": None, "reason": "mask"}]},
                 {"detail": [{"shader": "a", "bitmap": 5, "far": 4.0, "reason": None}]}, {}]
        text = io.StringIO()
        with contextlib.redirect_stdout(text):
            cm.detail_census(infos)
        out = text.getvalue()
        self.assertIn("2 object shaders with a detail map, 1 eligible, mask 1", out)
        self.assertIn("far 4.0", out)


if __name__ == "__main__":
    unittest.main()
