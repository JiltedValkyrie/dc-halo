"""Format checks for the a10 asset converters. Synthetic fixtures only; no copyrighted game data."""
import importlib.util
import sys
from pathlib import Path
import struct
import unittest
from types import SimpleNamespace
from unittest.mock import patch
from collections import Counter

import numpy as np

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "assets"))


def load(name):
    spec = importlib.util.spec_from_file_location(name, ROOT / "tools" / "assets" / f"{name}.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


bitmaps = load("convert_bitmaps")
sfx = load("sfx_areas")
models = load("convert_models")
materials = load("refresh_materials")


class TextureTests(unittest.TestCase):
    def test_twiddle_is_a_permutation_with_x_on_odd_bits(self):
        t, lin = bitmaps.twiddle_order(8)
        self.assertEqual(sorted(t.tolist()), list(range(64)))
        # pixel (x=1,y=0) -> index 2, (x=0,y=1) -> index 1 (PowerVR layout)
        self.assertEqual(int(t[lin.tolist().index(1)]), 2)
        self.assertEqual(int(t[lin.tolist().index(8)]), 1)

    def test_morton_unswizzle_roundtrip(self):
        w = h = 4
        linear = np.arange(w * h, dtype=np.uint8).reshape(h, w, 1)
        xs = [sum(((x >> i) & 1) << (2 * i) for i in range(2)) for x in range(w)]
        ys = [sum(((y >> i) & 1) << (2 * i + 1) for i in range(2)) for y in range(h)]
        swz = bytearray(w * h)
        for y in range(h):
            for x in range(w):
                swz[xs[x] | ys[y]] = linear[y, x, 0]
        out = bitmaps.morton_unswizzle(bytes(swz), w, h, 1)
        self.assertTrue((out == linear).all())

    def test_vq_blob_size(self):
        side = 32
        px = [np.zeros((s, s), np.uint16) for s in (32, 16, 8, 4, 2, 1)]
        blob = bitmaps.vq_encode(px, bitmaps.FMT_565)
        blocks = sum(max(1, (s // 2)) ** 2 for s in (32, 16, 8, 4, 2, 1))
        self.assertEqual(len(blob), 2048 + blocks)

    def test_rect_twiddle_is_a_row_of_squares(self):
        # a 16x8 texture is two 8x8 twiddled squares, left then right (PVR rectangle layout)
        t, lin = bitmaps.twiddle_order(16, 8)
        self.assertEqual(sorted(t.tolist()), list(range(128)))
        sq, sq_lin = bitmaps.twiddle_order(8)
        left = {int(lin[i]): int(t[i]) for i in range(128) if lin[i] % 16 < 8}
        self.assertEqual(left, {int(y * 16 + x): int(sq[i]) for i, (y, x) in enumerate(divmod(int(v), 8) for v in sq_lin)})
        self.assertTrue(all(t[i] >= 64 for i in range(128) if lin[i] % 16 >= 8))
        self.assertEqual(bitmaps.rect_for(1024, 128, 512), (512, 64))
        self.assertEqual(bitmaps.rect_for(256, 64, 512), (256, 64))
        self.assertEqual(bitmaps.rect_for(1024, 4, 512), (512, 8))

    def test_alpha_tested_environment_takes_bump_alpha(self):
        # p8 bump indices 250..255 are the zero-alpha global_vector_palette entries (OpenCE bitmaps.c)
        from PIL import Image
        idx = np.array([[0, 249], [250, 255]], np.uint8)
        bd = {"width": 2, "height": 2, "format": "p8 bump", "flags": 0, "pixel data offset": 0, "pixel data size": 4}
        m = SimpleNamespace(data=idx.tobytes())
        bump = SimpleNamespace(node={"bitmap data": [bd]})
        base = Image.fromarray(np.full((4, 4, 4), 200, np.uint8), "RGBA")
        out = np.asarray(bitmaps.apply_bump_alpha(m, base, bump))
        self.assertEqual(out[..., 3].tolist(), [[200, 200, 200, 200]] * 2 + [[0, 0, 0, 0]] * 2)
        self.assertTrue((out[..., :3] == 200).all())

    def test_pvr_bump_encodes_normals_not_shading(self):
        pb = bitmaps.pvr_bump
        n = np.array([[[0, 0, 1], [1, 0, 0]], [[0, 1, 0], [-1, 0, 0]]], np.float32)
        out = pb.encode_vectors(n, 2)
        self.assertEqual(int(out[0, 0]), 0xff00)
        self.assertEqual(int(out[0, 1]), 0)
        self.assertEqual(int(out[1, 0]), 64)
        self.assertEqual(int(out[1, 1]), 128)
        self.assertTrue(np.allclose(pb.normal_vectors(np.array([250, 255])), [[0,0,1],[0,0,1]]))

    def test_pvr_bump_filters_cartesian_before_angle_encoding(self):
        # Opposing slopes average to a flat normal, not a spurious 180-degree azimuth.
        n = np.array([[[1,0,1],[-1,0,1]], [[1,0,1],[-1,0,1]]], np.float32)
        self.assertEqual(int(bitmaps.pvr_bump.encode_vectors(n, 1)[0,0]), 0xff00)

    def test_p8_conversion_emits_native_texture_payload(self):
        bd = {"width": 8, "height": 8, "format": "p8 bump", "flags": 0,
              "pixel data offset": 0, "pixel data size": 64, "type": "2d texture"}
        tag = SimpleNamespace(index=900, path="synthetic bump", node={"type": "2d textures",
                              "usage": "default", "bitmap group sequence": [], "bitmap data": [bd]})
        info, entries = bitmaps.convert_tag(SimpleNamespace(data=bytes([127])*64), tag)
        self.assertEqual(len(entries), 1)
        entry = entries[0]
        self.assertEqual(entry[5:8], (bitmaps.FMT_BUMP, bitmaps.F_TWIDDLE, 1))
        self.assertEqual(len(entry[8]), entry[3]*entry[3]*2)
        self.assertEqual(info["data"][0]["cat"], "bump")

    def test_side_for_clamps(self):
        self.assertEqual(bitmaps.side_for(512, 512, 128), 128)
        self.assertEqual(bitmaps.side_for(60, 30, 128), 64)

    def test_poa_panel_strip_keeps_horizontal_authored_detail(self):
        self.assertEqual(bitmaps.target_size("levels\\a10\\bitmaps\\panel strip", 1024, 256, "default", 256), (1024, 128))
        self.assertEqual(bitmaps.target_size("levels\\a10\\bitmaps\\steel", 128, 128, "default", 128), (128, 0))
        # #200: the hull's PILLAR OF AUTUMN strip keeps its 8:1 aspect at 512 x 64 (VQ 10,240 B; Lead: not 1024 x 128)
        self.assertEqual(bitmaps.target_size("scenery\\vehicles\\poa\\bitmaps\\poa-registry", 1024, 128, "default", 256), (512, 64))
        self.assertEqual(len(bitmaps.WIDE_BITMAP_SIZES), 2)   # no other bitmap changes size


class ModelTests(unittest.TestCase):
    def test_strip_to_list_skips_degenerates(self):
        self.assertEqual(models.strip_to_list([0, 1, 2, 3]), [0, 1, 2, 2, 1, 3])
        self.assertEqual(models.strip_to_list([0, 1, 2, 2]), [0, 1, 2])

    def test_unpack_normal_axes(self):
        n = models.unpack_normal(np.array([0x3FF, 0x1FF << 22], dtype=np.uint32))
        self.assertAlmostEqual(float(n[0][0]), 1.0, places=2)   # x = +max
        self.assertAlmostEqual(float(n[1][2]), 1.0, places=2)   # z = +max

    def test_targeted_model_repack_preserves_other_blobs(self):
        a, b, replacement = b"DCMD" + b"a" * 92, b"DCMD" + b"b" * 104, b"DCMD" + b"c" * 173
        archive = b"DCMP" + struct.pack("<I6I", 2, 7, 32, len(a), 9, 128, len(b)) + a + b
        result = models.replace_model_blobs(archive, {7: replacement})
        rows = [struct.unpack_from("<III", result, 8 + i * 12) for i in range(2)]
        self.assertEqual([r[0] for r in rows], [7, 9])
        for row, blob in zip(rows, (replacement, b)):
            self.assertEqual(row[1] % 32, 0)
            self.assertEqual(result[row[1]:row[1] + row[2]], blob)
        with self.assertRaises(ValueError):
            models.replace_model_blobs(archive, {99: replacement})
        with self.assertRaises(ValueError):
            models.replace_model_blobs(archive[:-1], {7: replacement})

    def test_skinned_far_lod_preserves_open_neck_seam(self):
        verts = np.zeros(81, dtype=models.VOUT)
        for y in range(9):
            for x in range(9):
                verts["p"][y * 9 + x] = (x, y, 0)
        verts["n"][:, 2] = 127
        verts["n1"] = 255
        verts["w"] = 32767
        tris = []
        for y in range(8):
            for x in range(8):
                if 3 <= x < 5 and 3 <= y < 5:
                    continue  # Neck opening shared with a separate head material.
                a = y * 9 + x
                tris += [a, a + 1, a + 9, a + 1, a + 10, a + 9]
        edges = Counter(tuple(sorted(edge)) for a, b, c in np.array(tris).reshape(-1, 3)
                        for edge in ((a, b), (b, c), (c, a)))
        boundary = {i for edge, count in edges.items() if count == 1 for i in edge}
        node = {"name": "root", "parent node index": -1, "first child node index": -1, "next sibling node index": -1,
                "default translation": (0, 0, 0), "default rotation": (0, 0, 0, 1), "node distance from parent": 0}
        perm = {"name": "body", "markers": [], "flags": 0,
                **{key: 0 for key in ("super high", "high", "medium", "low", "super low")}}
        part = {"vertex count": len(verts), "triangle count": len(tris) // 3,
                "shader index": -1, "flags": 0, "centroid": (4, 4, 0)}
        tag = SimpleNamespace(index=7, path="fixture", node={"base map u scale": 1, "base map v scale": 1,
            "nodes": [node, node], "shaders": [], "regions": [{"name": "body", "permutations": [perm]}],
            "geometries": [{"parts": [part]}]})
        with patch.object(models, "BUDGETS", {7: 96}), patch.object(models, "DECIMATE", None), \
                patch.object(models, "OVERRIDE", {}), patch.object(models, "read_part", return_value=(verts, tris)):
            blob, _, (out, _, parts) = models.convert(None, tag)
        offsets = struct.unpack_from("<9I", blob, 36)
        far, = struct.unpack_from("<h", blob, offsets[2] + 34)
        first, count = struct.unpack_from("<HH", blob, offsets[5] + far * 8)
        kept = set()
        for part in parts[first:first + count]:
            kept.update(map(tuple, out["p"][part[2]:part[2] + part[3]]))
        self.assertTrue({tuple(verts["p"][i]) for i in boundary} <= kept)

    def test_cryotube_chief_is_cinematic_only(self):
        verts = np.zeros(3, dtype=models.VOUT)
        verts["p"] = [(0, 0, 0), (1, 0, 0), (0, 1, 0)]
        verts["n"][:, 2] = 127
        verts["n1"] = 255
        verts["w"] = 32767
        tris = [0, 1, 2]
        node = {"name": "root", "parent node index": -1, "first child node index": -1, "next sibling node index": -1,
                "default translation": (0, 0, 0), "default rotation": (0, 0, 0, 1), "node distance from parent": 0}
        perm = {"name": "base", "markers": [], "flags": 0,
                **{key: 0 for key in ("super high", "high", "medium", "low", "super low")}}
        shader = lambda index, path: {"shader": SimpleNamespace(path=path, tag=SimpleNamespace(index=index)), "permutation": 0}
        parts = [{"vertex count": 3, "triangle count": 1, "shader index": s, "flags": 0, "centroid": (0, 0, 0)} for s in (0, 1)]
        tag = SimpleNamespace(index=7, path="levels\\a10\\devices\\cryotube\\cryotube", node={"base map u scale": 1,
            "base map v scale": 1, "nodes": [node], "regions": [{"name": "base", "permutations": [perm]}],
            "shaders": [shader(1, "vehicles\\lifepod\\shaders\\lifepod_hull"), shader(2, "characters\\cyborg\\shaders\\armor")],
            "geometries": [{"parts": parts}]})
        with patch.object(models, "BUDGETS", {}), patch.object(models, "DECIMATE", None), \
                patch.object(models, "OVERRIDE", {}), patch.object(models, "read_part", return_value=(verts, tris)), \
                patch.object(models.cb, "base_map", return_value=(None, 0)), patch.object(models.cb, "two_sided", return_value=False):
            blob, _, (_, _, out) = models.convert(None, tag)
        self.assertEqual([(sh, fl & models.PART_CINEMATIC_ONLY) for sh, fl, *_ in out], [(0, 0), (1, models.PART_CINEMATIC_ONLY)])
        impostors = load("bake_impostors")
        self.assertEqual([s for s, _, _ in impostors.parse_dcmd(blob)["pieces"]], [0])

    def test_permutation_variant_is_stored(self):
        verts = np.zeros(3, dtype=models.VOUT)
        verts["p"] = [(0, 0, 0), (1, 0, 0), (0, 1, 0)]
        verts["n"][:, 2] = 127
        verts["n1"] = 255
        node = {"name": "root", "parent node index": -1, "first child node index": -1, "next sibling node index": -1,
                "default translation": (0, 0, 0), "default rotation": (0, 0, 0, 1), "node distance from parent": 0}
        perm = lambda name, number: {"name": name, "markers": [], "flags": 0, "permutation number": number,
                                     **{key: 0 for key in ("super high", "high", "medium", "low", "super low")}}
        tag = SimpleNamespace(index=7, path="fixture", node={"base map u scale": 1, "base map v scale": 1, "nodes": [node],
            "shaders": [], "regions": [{"name": "head", "permutations": [perm("__base", 0), perm("sgt_johnson-100", 100)]}],
            "geometries": [{"parts": [{"vertex count": 3, "triangle count": 1, "shader index": -1, "flags": 0,
                                       "centroid": (0, 0, 0)}]}]})
        with patch.object(models, "BUDGETS", {}), patch.object(models, "DECIMATE", None),                 patch.object(models, "OVERRIDE", {}), patch.object(models, "read_part", return_value=(verts, [0, 1, 2])):
            blob, _, _ = models.convert(None, tag)
        perms = struct.unpack_from("<9I", blob, 36)[2]
        self.assertEqual([struct.unpack_from("<h", blob, perms + 48 * i + 44)[0] for i in range(2)], [0, 100])

    def test_model_level_markers_keep_every_instance(self):
        """gbxmodel markers (OpenCE models.c:837 model_get_marker_by_name): every instance with its region and the region's
        permutation; permutation markers come first and are always present (0xFF)."""
        verts = np.zeros(3, dtype=models.VOUT)
        verts["p"] = [(0, 0, 0), (1, 0, 0), (0, 1, 0)]
        verts["n"][:, 2] = 127
        verts["n1"] = 255
        node = {"name": "root", "parent node index": -1, "first child node index": -1, "next sibling node index": -1,
                "default translation": (0, 0, 0), "default rotation": (0, 0, 0, 1), "node distance from parent": 0}
        old = {"name": "old", "node index": 0, "rotation": (0, 0, 0, 1), "translation": (1, 2, 3)}
        perm = lambda name, markers: {"name": name, "markers": markers, "flags": 0,
                                      **{key: 0 for key in ("super high", "high", "medium", "low", "super low")}}
        inst = lambda region, permutation, node_index: {"region index": region, "permutation index": permutation, "node index": node_index,
                                                        "rotation": (0, 0, 0.5, 0.5), "translation": (0.25, 0, 0)}
        tag = SimpleNamespace(index=7, path="fixture", node={"base map u scale": 1, "base map v scale": 1, "nodes": [node, node],
            "shaders": [], "regions": [{"name": "body", "permutations": [perm("base", [old])]},
                                       {"name": "head", "permutations": [perm("a", []), perm("b", [])]}],
            "markers": [{"name": "head", "instances": [inst(1, 0, 1), inst(1, 1, 1)]}, {"name": "right hand", "instances": [inst(0, 0, 1)]}],
            "geometries": [{"parts": [{"vertex count": 3, "triangle count": 1, "shader index": -1, "flags": 0, "centroid": (0, 0, 0)}]}]})
        with patch.object(models, "BUDGETS", {}), patch.object(models, "DECIMATE", None), \
                patch.object(models, "OVERRIDE", {}), patch.object(models, "read_part", return_value=(verts, [0, 1, 2])):
            blob, _, _ = models.convert(None, tag)
        count = struct.unpack_from("<2H", blob, 4)[1]
        at = struct.unpack_from("<9I", blob, 36)[3]
        recs = [struct.unpack_from("<32shBB4f3f", blob, at + 68 * i) for i in range(count)]
        self.assertEqual([(r[0].rstrip(b"\0"), r[1], r[2], r[3]) for r in recs],
                         [(b"old", 0, 255, 255), (b"head", 1, 1, 0), (b"head", 1, 1, 1), (b"right hand", 1, 0, 0)])
        self.assertEqual(recs[3][4:8], (0, 0, 0.5, 0.5))
        self.assertEqual(recs[3][8:11], (0.25, 0, 0))
        tag.node["markers"][1]["instances"][0]["node index"] = 2   # past the node table: refused, not packed
        with patch.object(models, "BUDGETS", {}), patch.object(models, "DECIMATE", None), \
                patch.object(models, "OVERRIDE", {}), patch.object(models, "read_part", return_value=(verts, [0, 1, 2])):
            with self.assertRaises(ValueError):
                models.convert(None, tag)


class ShaderTests(unittest.TestCase):
    @staticmethod
    def shader(cls, path="fixture", **node):
        return SimpleNamespace(cls=cls, path=path, tag=SimpleNamespace(node=node))

    @staticmethod
    def bitmap(index):
        return SimpleNamespace(tag=SimpleNamespace(index=index))

    def test_cortana_keeps_body_image_and_additive_blend(self):
        shader = self.shader("sotr", "characters\\cortana\\shaders\\cortana_body", **{
            "maps": [{"map": self.bitmap(10)}, {"map": self.bitmap(11)}],
            "shader transparent generic flags": 72, "first map type": "2d map",
            "framebuffer blend function": "add"})
        self.assertEqual(models.cb.base_map(shader), (11, 2))

    def test_multiply_blend_keeps_its_own_kind(self):
        # x10 Halo ring night side (schi) and Cortana's holo pedestal (sotr): OpenCE DESTCOLOR / ZERO, not alpha blend
        shader = self.shader("schi", "scenery\\halo\\shaders\\halo inner ring shadow", **{
            "maps": [{"map": self.bitmap(60)}], "shader transparent chicago flags": 2, "first map type": "2d map",
            "framebuffer blend function": "multiply"})
        self.assertEqual(models.cb.base_map(shader), (60, 5))
        shader = self.shader("sotr", "cinematics\\effects\\cortana effects\\shaders\\cortana base", **{
            "maps": [{"map": self.bitmap(61)}], "shader transparent generic flags": 0, "first map type": "2d map",
            "framebuffer blend function": "multiply"})
        self.assertEqual(models.cb.base_map(shader), (61, 5))

    def test_glass_does_not_flatten_reflection_cube(self):
        shader = self.shader("sgla", **{"diffuse map": None, "background tint map": None,
                                       "reflection map": self.bitmap(20)})
        self.assertEqual(models.cb.base_map(shader), (None, 4))
        shader = self.shader("sotr", **{
            "maps": [{"map": self.bitmap(20)}, {"map": self.bitmap(21)}],
            "shader transparent generic flags": 4, "first map type": "first map is reflection cube map",
            "framebuffer blend function": "alpha blend"})
        self.assertEqual(models.cb.base_map(shader), (21, 4))

    def test_uniform_patches_use_alpha(self):
        shader = self.shader("soso", **{"base map": self.bitmap(30), "shader model flags": 8})
        self.assertEqual(models.cb.base_map(shader), (30, 1))

    def test_model_alpha_test_needs_cut_texels_and_no_opt_out(self):
        # OpenCE model pass: alpha test on base map alpha (> 0x7F) unless "not alpha tested" (bit 2)
        from PIL import Image
        alpha = {50: np.array([[255, 127]], np.uint8), 51: np.array([[255, 128]], np.uint8)}
        def bitmap(index):
            return SimpleNamespace(tag=SimpleNamespace(m=None, index=index, node={"bitmap data": [index]}))
        def decode(m, bd):
            rgba = np.zeros((1, 2, 4), np.uint8)
            rgba[..., 3] = alpha[bd]
            return Image.fromarray(rgba, "RGBA")
        with patch.object(models.cb.cbm, "decode", decode), patch.dict(models.cb._ALPHA_CUTS, clear=True):
            self.assertEqual(models.cb.base_map(self.shader("soso", **{"base map": bitmap(50), "shader model flags": 0})), (50, 3))
            self.assertEqual(models.cb.base_map(self.shader("soso", **{"base map": bitmap(50), "shader model flags": 4})), (50, 0))
            self.assertEqual(models.cb.base_map(self.shader("soso", **{"base map": bitmap(51), "shader model flags": 0})), (51, 0))

    def test_chicago_extended_stage_and_flags(self):
        shader = self.shader("scex", **{
            "maps 4 stage": [], "maps 2 stage": [{"map": self.bitmap(40)}],
            "shader transparent chicago extended flags": 1, "first map type": "2d map",
            "framebuffer blend function": "alpha blend"})
        self.assertEqual(models.cb.base_map(shader), (40, 3))

    def test_numeric_counter_flags(self):
        """Ammo and compass digits: flags bit 1 plus the counter limit in bits 8..15 (level.c numeric_entry reads them back)."""
        node = {"shader transparent chicago flags": 128, "numeric counter limit": 60, "maps": [{"map": self.bitmap(1)}], "extra flags": 0}
        self.assertEqual(models.numeric_flags(self.shader("schi", **node)), 0x3c02)
        self.assertEqual(models.numeric_flags(self.shader("schi", **dict(node, **{"shader transparent chicago flags": 0}))), 0)
        self.assertEqual(models.numeric_flags(self.shader("schi", **dict(node, maps=[]))), 0)
        self.assertEqual(models.numeric_flags(self.shader("schi", **dict(node, **{"extra flags": 2}))), 2 | (models.COUNTDOWN_LIMIT << 8))   # the countdown timer (own flag, limit in bits 8..)
        self.assertEqual(models.numeric_flags(self.shader("sotr", **node)), 0)
        self.assertEqual(models.numeric_flags(None), 0)
        self.assertEqual(models.numeric_flags(self.shader("schi", **dict(node, **{"numeric counter limit": 8}))), 0x0802)   # the compass

    def test_material_refresh_preserves_geometry_and_flags(self):
        shader = self.shader("soso", **{"base map": self.bitmap(30), "shader model flags": 8})
        model = bytearray(160)
        model[:4] = b"DCMD"
        struct.pack_into("<H", model, 12, 1)
        struct.pack_into("<I", model, 52, 96)
        struct.pack_into("<IHHII", model, 96, 10, 2, 0, 9, 1)
        model[112:] = b"g" * 48
        archive = bytearray(b"DCMP" + struct.pack("<I", 1) + struct.pack("<III", 7, 32, len(model)) + b"\0" * 12 + model)
        expected = bytearray(archive)
        struct.pack_into("<HI", expected, 32 + 96 + 6, 1, 30)
        result, count = materials.refresh_models(archive, {10: shader})
        self.assertEqual(result, expected)
        self.assertEqual(count, 1)
        self.assertEqual(materials.refresh_models(result, {10: shader}), (result, 0))

        bsp = bytearray(192)
        bsp[:4] = b"DCBS"
        struct.pack_into("<II", bsp, 4, 4, 1)
        struct.pack_into("<I", bsp, 64, 128)
        struct.pack_into("<IhHIHH", bsp, 128, 10, -1, 3, 9, 0, 1)
        bsp[144:] = b"v" * 48
        expected = bytearray(bsp)
        struct.pack_into("<IH", expected, 136, 30, 1)
        result, count = materials.refresh_bsp(bsp, {10: shader})
        self.assertEqual(result, expected)
        self.assertEqual(count, 1)
        struct.pack_into("<I", bsp, 8, 1000)
        with self.assertRaises(ValueError):
            materials.refresh_bsp(bsp, {10: shader})


class SfxIndexTests(unittest.TestCase):
    def test_index_layout(self):
        import tempfile
        e = lambda tag, off, ch=1, samples=100: dict(tag=tag, offset=off, size=64, rate=11025, channels=ch, samples=samples)
        groups = {"common": dict(entries=[e(5, 0), e(5, 64), e(9, 128, ch=2)]), "script": dict(entries=[]),
                  "a": dict(entries=[e(7, 0, samples=70000)])}
        preload = {"a": dict(entries=[["a", 0], ["common", 1]])}
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "i.bin"
            sfx.write_index(path, groups, preload, ["a"])
            b = path.read_bytes()
        self.assertEqual(b[:4], b"DCSX")
        version, ng, ne, na, nt, npre = struct.unpack_from("<6I", b, 4)
        self.assertEqual((version, ng, ne, na, nt, npre), (4, 3, 4, 1, 3, 2))   # v3: the gain table (OpenCE sound_manager.c :2332-2392); v4: the pitch table
        entries = 28 + ng * 24
        flags = [struct.unpack_from("<IIIIHBBHH", b, entries + 24 * i)[8] for i in range(ne)]
        self.assertEqual(flags, [0, 0, 1, 1])      # stereo and over-long sounds are flagged unplayable
        perms = [struct.unpack_from("<IIIIHBBHH", b, entries + 24 * i)[7] for i in range(ne)]
        self.assertEqual(perms, [0, 1, 0, 0])
        self.assertEqual(len(b), entries + ne * 24 + nt * 12 + na * 24 + npre * 4 + 4 + 4 + 4)   # an empty block table, then (v3) an empty gain table: every test clip is at gain 1.0, then (v4) an empty pitch table


if __name__ == "__main__":
    unittest.main()
