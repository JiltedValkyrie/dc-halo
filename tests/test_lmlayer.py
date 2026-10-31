"""Per-pixel lightmap layer of the Pillar of Autumn hull (CE fidelity plan Phase E; docs/archive/graphics/SPACE_RENDERING.md "Autumn hull lighting").

Converter: convert_bsp.lightmap_layers / pack_lmuv (bsp/<name>.dlu), convert_bitmaps.dilate_lightmap. Runtime: src/lmlayer.h (compiled and
run, tests/lmlayer_test.c) and its level.c wiring (text checks). The real a10 assets are checked when they are built."""
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from types import SimpleNamespace

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_bsp as cb  # noqa: E402

NONE = 0xFFFFFFFF


def build():
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    out = Path(tempfile.mkdtemp(prefix="lmlayer_", dir=ROOT / "build" if (ROOT / "build").exists() else None))
    exe = out / "lmlayer_test.exe"
    subprocess.run([cc, "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/lmlayer_test.c"),
                    "-o", str(exe)], check=True)
    return out, exe


class Runtime(unittest.TestCase):
    def test_header_layer_and_budget(self):
        out, exe = build()
        try:
            self.assertEqual(subprocess.run([str(exe)], capture_output=True, text=True).stdout.strip(), "ok")
        finally:
            shutil.rmtree(out, ignore_errors=True)

    def test_converter_table_reads_back(self):
        uv = np.array([[0.0, 1.0], [0.25, 0.5], [1.0, 0.0], [-0.2, 1.3], [0.123456, 0.654321]], np.float32)   # out of range clamps
        blob = cb.pack_lmuv(uv, 0.8)
        self.assertEqual(len(blob), 16 + 4 * len(uv))
        out, exe = build()
        try:
            path = out / "t.dlu"
            path.write_bytes(blob)
            lines = subprocess.run([str(exe), str(path), str(len(uv))], capture_output=True, text=True).stdout.split("\n")
            self.assertAlmostEqual(float(lines[0].split()[1]), 0.8, 6)
            got = np.array([[float(x) for x in ln.split()] for ln in lines[1:1 + len(uv)]])
            np.testing.assert_allclose(got, np.clip(uv, 0, 1), atol=1.0 / 65535)
            self.assertEqual(subprocess.run([str(exe), str(path), str(len(uv) + 1)], capture_output=True, text=True).stdout.strip(), "refused")
        finally:
            shutil.rmtree(out, ignore_errors=True)


class Converter(unittest.TestCase):
    def node(self):
        tag = SimpleNamespace(index=3326)
        return {"lightmaps bitmap": SimpleNamespace(tag=tag),
                "lightmaps": [{"bitmap": 2}, {"bitmap": 6}, {"bitmap": -1}]}

    def test_layer_goes_to_free_slot_of_lit_opaque_materials(self):
        bump = (77, 1.0, 1.0, cb.DETAIL_FAR_UNLIMITED, cb.DETAIL_LAYER_BUMP | cb.DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY)
        micro = (78, 30.0, 30.0, cb.DETAIL_FAR_UNLIMITED, cb.DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY)
        mats = [dict(kind=0, lightmap=0, detail=[bump, cb.DETAIL_NONE]),          # PoA steel: bump + the lightmap
                dict(kind=0, lightmap=1, detail=[cb.DETAIL_NONE, cb.DETAIL_NONE]),
                dict(kind=1, lightmap=0, detail=[cb.DETAIL_NONE, cb.DETAIL_NONE]),   # alpha: drawn in the TR list, no layer
                dict(kind=0, lightmap=-1, detail=[cb.DETAIL_NONE, cb.DETAIL_NONE]),  # no lightmap vertices
                dict(kind=0, lightmap=0, detail=[cb.DETAIL_NONE, micro]),            # a real micro detail map keeps slot 1
                dict(kind=0, lightmap=2, detail=[cb.DETAIL_NONE, cb.DETAIL_NONE]),   # a lightmap without a page
                dict(kind=0, lightmap=0, detail=[cb.DETAIL_NONE, cb.DETAIL_NONE])]   # hand imported (OVERRIDE): no lightmap uv
        imgs = [None, None, np.zeros((4, 4, 3)), None, None, None, np.zeros((4, 4, 3))]
        saved = dict(cb.OVERRIDE)
        cb.OVERRIDE.clear()
        cb.OVERRIDE[(0, 6)] = lambda v, i: (v, i)
        try:
            n = cb.lightmap_layers(self.node(), mats, [], imgs)
        finally:
            cb.OVERRIDE.clear()
            cb.OVERRIDE.update(saved)
        self.assertEqual(n, 2)
        flag = cb.DETAIL_LAYER_LIGHTMAP | cb.DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY
        self.assertEqual(mats[0]["detail"], [bump, (3326 | 2 << 16, 1.0, 1.0, cb.DETAIL_FAR_UNLIMITED, flag)])
        self.assertEqual(mats[1]["detail"][1], (3326 | 6 << 16, 1.0, 1.0, cb.DETAIL_FAR_UNLIMITED, flag))
        for i in (2, 3, 5, 6):
            self.assertEqual(mats[i]["detail"][1], cb.DETAIL_NONE, i)
        self.assertEqual(mats[4]["detail"][1], micro)

    def test_old_runtime_ignores_the_layer(self):
        """level.c's generic detail table refuses func > DETAIL_FUNC_MUL after DETAIL_LAYER_FUNC_MASK: the flag keeps the layer out of draw_detail."""
        func = cb.DETAIL_LAYER_LIGHTMAP | cb.DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY
        self.assertGreater(func & 0x7FFFFFFF, 1)
        text = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("(d->func & DETAIL_LAYER_FUNC_MASK) > DETAIL_FUNC_MUL ? -1", text)

    def test_dilate_keeps_charts_and_removes_padding(self):
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import convert_bitmaps as cbm
        from PIL import Image
        a = np.zeros((16, 16, 4), np.uint8)
        a[..., 3] = 255
        a[..., :3] = (255, 255, 0)                 # Halo's padding
        a[2:6, 2:6, :3] = (40, 80, 120)            # one chart
        a[10:14, 9:15, :3] = (200, 10, 10)
        a[15, 0, :3] = (255, 0, 0)                 # the other padding colour
        out = np.asarray(cbm.dilate_lightmap(Image.fromarray(a, "RGBA")))
        np.testing.assert_array_equal(out[2:6, 2:6, :3], a[2:6, 2:6, :3])
        np.testing.assert_array_equal(out[10:14, 9:15, :3], a[10:14, 9:15, :3])
        rgb = out[..., :3].reshape(-1, 3)
        self.assertFalse(((rgb == (255, 255, 0)).all(1) | (rgb == (255, 0, 0)).all(1)).any())
        np.testing.assert_array_equal(out[6, 3, :3], (40, 80, 120))   # next to the first chart: its colour


class Wiring(unittest.TestCase):
    def setUp(self):
        self.text = (ROOT / "src/level.c").read_text(encoding="utf-8")

    def body(self, head):
        start = self.text.index(head)
        return self.text[start:self.text.index("\n}\n", start)]

    def test_level_wiring(self):
        chunk = self.body("static void draw_chunk(const bsp_chunk *c) {")
        self.assertIn("if (lm_uv_mode) lm_layer_fill(c);", chunk)
        take = chunk.index("else if (kind == 0 && lm_take(c)) xform_chunk(c, src, XF_FLAT, 0, 0);")
        self.assertLess(chunk.index("else if (!use_lighting) xform_chunk(c, src, XF_FLAT, 0, 0);"), take)
        self.assertLess(take, chunk.index("else if (kind == 2) xform_chunk(c, src, XF_ADD, 0, 0);"))
        lst = self.body("static void draw_list(int translucent) {")
        self.assertLess(lst.index("draw_lm_layer()"), lst.index("draw_models(0)"))   # first in the TR list: the reserved chunks get it
        self.assertIn("lm_layer_free();", self.body("static void unload_bsp(void) {"))
        self.assertIn("hero_tier >= MODEL_TIER_FIDELITY", self.text[self.text.index("static inline int lm_layer_on(void)"):][:200])
        load = self.body("static int load_assets(const char *name) {")
        self.assertIn("lm_layer_load(name));", load)   # LOAD_FILE("lightmap uv dlu", ...) since the LOADTIME rows
        self.assertIn("lm_layer_upload();", load)
        layer = self.body("static void draw_lm_layer(void) {")
        self.assertIn("&t->detail_mul2", layer)            # 2 x frame x texel: base x lightmap x LM_GAIN with the gain / 2 colour
        self.assertIn("LMLAYER_VERTEX_BUDGET", layer)


class RealAssets(unittest.TestCase):
    def test_a10_space_has_the_layer(self):
        bsp = ROOT / "assets_build/a10/bsp"
        dlu, dcb = bsp / "a10_space.dlu", bsp / "a10_space.dcb"
        if not dlu.exists() or not dcb.exists():
            self.skipTest("a10_space not converted with the lightmap layer")
        d = dcb.read_bytes()
        counts = struct.unpack_from("<7I", d, 8)
        u = dlu.read_bytes()
        self.assertEqual(u[:4], b"DCLU")
        version, count, gain = struct.unpack_from("<IIf", u, 4)
        self.assertEqual((version, count), (1, counts[3]))
        self.assertAlmostEqual(gain, cb.LM_GAIN / 2, 5)
        self.assertEqual(len(u), 16 + 4 * count)
        detail_off = struct.unpack_from("<I", d, 108)[0]
        layers = [cb.DETAIL_LAYER.unpack_from(d, detail_off + 20 * i) for i in range(2 * counts[0])]
        lm = [ly for ly in layers if ly[4] & cb.DETAIL_LAYER_LIGHTMAP]
        self.assertGreater(len(lm), 20)
        lm_tag = struct.unpack_from("<I", d, 60)[0]
        self.assertTrue(all((ly[0] & 0xFFFF) == (lm_tag & 0xFFFF) and (ly[0] >> 16) < 7 for ly in lm))
        index = json.loads((bsp / "bsp_index.json").read_text())["a10_space"]
        self.assertGreater(index["split_to"], index["split_from"])     # split at depth 2 again
        bitmaps = json.loads((ROOT / "assets_build/a10/bitmaps.json").read_text())
        pages = next(b for b in bitmaps if b["tag"] == (lm_tag & 0xFFFF))
        self.assertEqual(len([p for p in pages["data"] if p.get("cat") == "lightmap"]), 7)


if __name__ == "__main__":
    unittest.main()
