"""DCBS v5 detail layers (convert_bsp.detail_layers / pack_dcbs, refresh_materials, mapeditor formats.read_dcb).
Synthetic shader and bitmap fixtures only; no game data. Behaviour per OpenCE rasterizer_xbox_environment.c
_rasterizer_environment_diffuse_texture_draw, with the Dreamcast single-layer pick documented in convert_bsp.py."""
import math
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT))
import convert_bsp as cb  # noqa: E402
import refresh_materials as rm  # noqa: E402
from tools.mapeditor import formats as F  # noqa: E402

NONE = 0xFFFFFFFF


class Dep:
    def __init__(self, tag):
        self.tag = tag

    def __bool__(self):
        return self.tag is not None


def bitmap(index, w=256, h=256, mips=8, fade=0.0, fmt="r5g6b5"):
    # path: a real halotags.Tag carries its tag path (torch_bump_layer reads bump.tag.path for every bump map, listed or not)
    return SimpleNamespace(index=index, m=None, path=f"bitmaps\\bitmap{index}", node={"bitmap data": [{"width": w, "height": h, "mipmap count": mips, "format": fmt}],
                                                                                        "detail fade factor": fade})


def senv(etype="normal", primary=None, secondary=None, micro=None, base=None, rescale=0, func="double biased multiply",
         micro_func="double biased multiply", pscale=10.0, sscale=20.0, mscale=30.0, bump=None, bump_scale=1.0):
    node = {"shader environment type": etype, "diffuse flags": rescale, "base map": Dep(base),
            "detail map function": func, "primary detail map scale": pscale, "primary detail map": Dep(primary),
            "secondary detail map scale": sscale, "secondary detail map": Dep(secondary),
            "micro detail map function": micro_func, "micro detail map scale": mscale, "micro detail map": Dep(micro)}
    if bump is not None:
        node.update({"bump map": Dep(bump), "bump map scale": bump_scale})
    return SimpleNamespace(cls="senv", path="levels\\test\\shaders\\ground", tag=SimpleNamespace(index=1, node=node))


class LayerChoiceTests(unittest.TestCase):
    def test_normal_takes_primary(self):
        with mock.patch.object(cb, "mean_alpha", return_value=1.0):
            l0, l1 = cb.detail_layers(senv(primary=bitmap(5), secondary=bitmap(6), base=bitmap(4)), 0, 1.0)
        self.assertEqual(l0[0], 5)
        self.assertEqual((l0[1], l0[2], l0[4]), (10.0, 10.0, cb.DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY))
        self.assertEqual(l1[0], NONE)
        l0 = cb.detail_layers(senv(primary=bitmap(5), base=bitmap(4)), 0, 1.0)[0]   # missing secondary weighs 1
        self.assertEqual(l0[0], 5)

    def test_normal_mix_by_secondary_alpha(self):
        # OpenCE normal rgb_inputs[0] 0x3A0A1A09: D = (1-sec.a)*sec + sec.a*prim; a missing primary is default grey.
        mean = {6: 0.3}
        with mock.patch.object(cb, "mean_alpha", side_effect=lambda t: mean.get(t.index, 1.0)):
            sh = senv(primary=bitmap(5), secondary=bitmap(6), base=bitmap(4))
            self.assertEqual(cb.detail_layers(sh, 0, 1.0)[0][:2], (6, 20.0))
            sh = senv(secondary=bitmap(7), base=bitmap(4))   # sec alpha 1: D = grey, neutral
            self.assertEqual(cb.detail_layers(sh, 0, 1.0)[0], cb.DETAIL_NONE)
            sh = senv(secondary=bitmap(6), base=bitmap(4))
            self.assertEqual(cb.detail_layers(sh, 0, 1.0)[0][0], 6)

    def test_blended_missing_map_is_grey(self):
        with mock.patch.object(cb, "mean_alpha", return_value=0.7):
            sh = senv("blended", secondary=bitmap(6), base=bitmap(4))   # base alpha points at missing primary
            self.assertEqual(cb.detail_layers(sh, 0, 1.0)[0], cb.DETAIL_NONE)
        with mock.patch.object(cb, "mean_alpha", return_value=0.3):
            sh = senv("blended", primary=bitmap(5), base=bitmap(4))   # points at missing secondary
            self.assertEqual(cb.detail_layers(sh, 0, 1.0)[0], cb.DETAIL_NONE)
            sh = senv("blended", secondary=bitmap(6), base=bitmap(4))
            self.assertEqual(cb.detail_layers(sh, 0, 1.0)[0][0], 6)

    def test_blended_mix_by_base_alpha(self):
        sh = senv("blended", primary=bitmap(5), secondary=bitmap(6), base=bitmap(4))
        with mock.patch.object(cb, "mean_alpha", return_value=0.3):
            self.assertEqual(cb.detail_layers(sh, 0, 1.0)[0][0], 6)
            self.assertEqual(cb.detail_layers(sh, 0, 1.0)[0][1], 20.0)
        with mock.patch.object(cb, "mean_alpha", return_value=0.7):
            self.assertEqual(cb.detail_layers(sh, 0, 1.0)[0][0], 5)

    def test_micro_is_layer_one(self):
        l0, l1 = cb.detail_layers(senv(micro=bitmap(7), base=bitmap(4)), 0, 1.0)
        self.assertEqual(l0[0], NONE)
        self.assertEqual((l1[0], l1[1], l1[2]), (7, 30.0, 30.0))

    def test_rescale_factor_from_xbox_sizes(self):
        sh = senv(primary=bitmap(5, 128, 64), base=bitmap(4, 512, 256), rescale=1)
        l0 = cb.detail_layers(sh, 0, 1.0)[0]
        self.assertEqual((l0[1], l0[2]), (40.0, 40.0))   # 10 * 512/128, 10 * 256/64
        sh = senv(primary=bitmap(5, 256, 256), base=bitmap(4, 512, 128), rescale=1)
        l0 = cb.detail_layers(sh, 0, 1.0)[0]
        self.assertEqual((l0[1], l0[2]), (20.0, 5.0))
        sh = senv(primary=bitmap(5, 256, 256), base=bitmap(4, 512, 128), rescale=0)
        self.assertEqual(cb.detail_layers(sh, 0, 1.0)[0][1:3], (10.0, 10.0))

    def test_double_biased_add_dropped(self):
        sh = senv(primary=bitmap(5), micro=bitmap(7), base=bitmap(4), func="double biased add",
                  micro_func="double biased add")
        self.assertEqual(cb.detail_layers(sh, 0, 1.0), [cb.DETAIL_NONE, cb.DETAIL_NONE])

    def test_multiply_kept_unlimited(self):
        l0 = cb.detail_layers(senv(primary=bitmap(5), base=bitmap(4), func="multiply"), 0, 1.0)[0]
        self.assertEqual((l0[0], l0[4], l0[3]), (5, cb.DETAIL_FUNC_MULTIPLY, cb.DETAIL_FAR_UNLIMITED))

    def test_bump_fallback_only_without_real_detail(self):
        bump = bitmap(8, 128, 64, fmt="p8 bump")
        sh = senv(base=bitmap(4, 512, 256), bump=bump, bump_scale=2.0, rescale=2)
        l0, l1 = cb.detail_layers(sh, 0, 1.0)
        self.assertEqual(l0, (8, 8.0, 8.0, cb.DETAIL_FAR_UNLIMITED,
                              cb.DETAIL_LAYER_BUMP | cb.DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY))
        self.assertEqual(l1, cb.DETAIL_NONE)
        sh = senv(primary=bitmap(5), base=bitmap(4), bump=bump)
        self.assertEqual(cb.detail_layers(sh, 0, 1.0)[0][0], 5)
        self.assertEqual(cb.detail_layers(senv(base=bitmap(4), bump=bitmap(8, fmt="r5g6b5")), 0, 1.0),
                         [cb.DETAIL_NONE, cb.DETAIL_NONE])

    def test_tested_and_other_classes_get_none(self):
        sh = senv(primary=bitmap(5), micro=bitmap(7), base=bitmap(4))
        self.assertEqual(cb.detail_layers(sh, 3, 1.0), [cb.DETAIL_NONE, cb.DETAIL_NONE])
        sh.cls = "soso"
        self.assertEqual(cb.detail_layers(sh, 0, 1.0), [cb.DETAIL_NONE, cb.DETAIL_NONE])
        self.assertEqual(cb.detail_layers(None, 0, 1.0), [cb.DETAIL_NONE, cb.DETAIL_NONE])


class FarTests(unittest.TestCase):
    def test_far_at_grey_mip(self):
        tag = bitmap(5, 256, 256, mips=8, fade=0.5)
        side = cb.cbm.side_for(256, 256, cb.cbm.LIMIT["detail"])
        shift = round(math.log2(256 / side))
        grey = math.ceil(8 * 0.5 + 0.5) - shift
        want = 2.0 ** grey * 2.0 * cb.FOCAL / (side * 10.0)
        self.assertAlmostEqual(cb.detail_far(tag, 10.0, 2.0, 0), want)
        l0 = cb.detail_layers(senv(primary=tag, base=bitmap(4)), 0, 2.0)[0]
        self.assertAlmostEqual(math.sqrt(l0[3]), want, places=3)

    def test_far_edge_cases(self):
        self.assertEqual(cb.detail_far(bitmap(5, mips=0), 10.0, 1.0, 0), cb.DETAIL_FAR_UNLIMITED)   # no mips: no fade
        self.assertEqual(cb.detail_far(bitmap(5), 10.0, 0.0, 0), cb.DETAIL_FAR_UNLIMITED)           # unknown uv ratio
        self.assertEqual(cb.detail_far(bitmap(5, 1024, 1024, mips=1, fade=1.0), 10.0, 1.0, 0), 0.0)  # grey at our mip 0
        l0 = cb.detail_layers(senv(primary=bitmap(5, 1024, 1024, mips=1, fade=1.0), base=bitmap(4)), 0, 1.0)[0]
        self.assertEqual(l0, cb.DETAIL_NONE)

    def test_uv_ratio(self):
        pos = np.array([[0, 0, 0], [2, 0, 0], [0, 2, 0]], np.float32)
        uv = np.array([[0, 0], [1, 0], [0, 1]], np.float32)
        self.assertAlmostEqual(cb.uv_ratio(pos, uv, np.array([[0, 1, 2]])), 2.0, places=5)
        self.assertEqual(cb.uv_ratio(pos, uv, np.zeros((0, 3), np.int64)), 0.0)


def v5_file(layers):
    """A minimal DCBS v6: one material, no geometry, detail plus an empty world-reflection row."""
    blobs = {k: b"" for k in cb.DCBS_ORDER}
    blobs["materials"] = struct.pack("<IhHIHH", 10, -1, 3, 9, 0, 0)
    blobs["detail_layers"] = b"".join(cb.DETAIL_LAYER.pack(*ly) for ly in layers)
    blobs["world_env"] = cb.WORLD_ENV.pack(NONE, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0)
    return cb.pack_dcbs(blobs, [1, 0, 0, 0, 0, 0, 0], (0, 0, 0), (1, 1, 1), NONE, (0, 0, 0, 0))


class FormatTests(unittest.TestCase):
    LAYERS = [(5, 10.0, 12.0, 400.0, 0), cb.DETAIL_NONE]

    def test_v6_header(self):
        data = v5_file(self.LAYERS)
        version, materials = struct.unpack_from("<II", data, 4)
        off, count = struct.unpack_from("<II", data, 108)
        env_off, env_count = struct.unpack_from("<II", data, 116)
        self.assertEqual((version, materials, count, env_count), (6, 1, 1, 1))
        self.assertEqual(off % 32, 0)
        self.assertEqual(env_off % 32, 0)
        self.assertEqual(struct.unpack_from("<I", data, 64)[0], 128)
        self.assertEqual(len(data), env_off + 40)
        self.assertEqual(cb.DETAIL_LAYER.unpack_from(data, off), self.LAYERS[0])
        self.assertEqual(cb.DETAIL_LAYER.unpack_from(data, off + 20), cb.DETAIL_NONE)

    def read(self, data):
        scratch = Path(r"J:\dev\kosmos-scratch\tmp")
        scratch.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=scratch) as d:
            p = Path(d) / "t.dcb"
            p.write_bytes(bytes(data))
            return F.read_dcb(p)

    def test_editor_reads_v5_layers(self):
        dcb = self.read(v5_file(self.LAYERS))
        self.assertEqual(dcb.detail_layers.shape, (1, 2))
        self.assertEqual(int(dcb.detail_layers[0, 0]["bitmap"]), 5)
        self.assertEqual(list(dcb.detail_layers[0, 0]["scale"]), [10.0, 12.0])
        self.assertEqual(float(dcb.detail_layers[0, 0]["far_sq"]), 400.0)
        self.assertEqual(int(dcb.detail_layers[0, 1]["bitmap"]), NONE)

    def test_v4_file_has_no_layers(self):
        data = bytearray(v5_file(self.LAYERS))
        struct.pack_into("<I", data, 4, 4)
        dcb = self.read(data)   # v4: the spare words are not looked at
        self.assertTrue((dcb.detail_layers["bitmap"] == NONE).all())
        struct.pack_into("<III", data, 4, 4, 1, 0)
        struct.pack_into("<II", data, 108, 0, 0)
        self.assertTrue((self.read(data).detail_layers["bitmap"] == NONE).all())

    def test_refresh_materials_keeps_v5(self):
        data = v5_file(self.LAYERS)
        shader = SimpleNamespace(tag=SimpleNamespace(), cls="senv", path="s")
        with mock.patch.object(rm.convert_bsp, "base_map", return_value=(30, 0)):
            out, changed = rm.refresh_bsp(data, {10: shader})
        self.assertEqual(changed, 1)
        self.assertEqual(len(out), len(data))
        self.assertEqual(struct.unpack_from("<IH", out, 128 + 8), (30, 0))
        self.assertEqual(out[108:], data[108:128] + out[128:128 + 16] + data[144:])   # header spare words + blob untouched


class GrainKillTests(unittest.TestCase):
    def layers(self, name, map_name):
        sh = senv(primary=bitmap(5), base=bitmap(4), micro=bitmap(7))
        sh.path = "levels\\test\\shaders\\" + name
        with mock.patch.object(cb, "TORCH_MAP", map_name):
            return cb.detail_layers(sh, 0, 1.0)

    def test_a30_structure_is_left_out(self):
        for name in ("metal panels generic ext", "tubes ext", "metal plate floor ext"):
            self.assertEqual(self.layers(name, "a30"), [cb.DETAIL_NONE, cb.DETAIL_NONE], name)

    def test_cliff_metal_is_left_out_everywhere(self):
        for map_name in ("a30", "b40", "c40"):
            layers = self.layers("b40_cliffmetal", map_name)
            self.assertEqual(layers, [cb.DETAIL_NONE, cb.DETAIL_NONE])

    def test_other_structure_is_marked_for_the_preset(self):
        for name in ("metal panels generic ext", "covenant cor floor", "b40_bridgeramp"):
            l0, l1 = self.layers(name, "b40")
            self.assertEqual(l0[0], 5, name)
            self.assertTrue(l0[4] & cb.DETAIL_LAYER_STRUCTURE, name)
            self.assertTrue(l1[4] & cb.DETAIL_LAYER_STRUCTURE, name)

    def test_terrain_and_decals_are_untouched(self):
        for map_name in ("a30", "b40"):
            names = ("cliff rock", "cell01_ground", "swamp_b_underwater",
                     "sidewinder ice", "deckdecals")
            for name in names:
                l0 = self.layers(name, map_name)[0]
                self.assertEqual(l0[0], 5, name)
                self.assertFalse(l0[4] & cb.DETAIL_LAYER_STRUCTURE, name)

    def test_a_word_inside_a_word_is_not_terrain(self):
        self.assertEqual(self.layers("street lamp", "b40"), self.layers("metal plate floor", "b40"))
        self.assertEqual(self.layers("street lamp", "a30"), [cb.DETAIL_NONE, cb.DETAIL_NONE])

    def test_normal_map_layer_survives(self):
        bump = (9, 1.0, 1.0, cb.DETAIL_FAR_UNLIMITED, cb.DETAIL_LAYER_BUMP)
        layers = [(5, 1.0, 1.0, 0.0, 0), bump]
        self.assertEqual(cb.without_grain(layers), [cb.DETAIL_NONE, bump])
        self.assertEqual(cb.mark_structure(layers)[1], bump)


if __name__ == "__main__":
    unittest.main()
