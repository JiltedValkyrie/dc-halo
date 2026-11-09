"""Colour-stage picks (OpenCE shader_transparent_chicago_preprocessor.c :162-198; tools/assets/convert_bsp.py COLOUR_STAGE_PICKS): the shaders whose only COLOUR map is not map 0
(foglamps and volumetric cones: `volumetric dust` x the picture; shuttle bay doors: stages 5-6 multiply map 3) draw that map, never get an added layer, and a10 is untouched
(F78 / F82 frozen). Real tag data on the user's discs; skipped without them."""
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_bsp as cb  # noqa: E402
import texanim as ta  # noqa: E402

PICKS = {"b40": ["b40_foglamp", "b40_foglamp_fake"], "a50": ["volumetric light cone small", "volumetric light cone ground", "shuttle bay doors", "dropshield tractor beam"]}


def fake(path, index, blend="add", first="2d map", maps=3):
    node = {"maps": [{"map": SimpleNamespace(tag=SimpleNamespace(index=i))} for i in range(maps)], "first map type": first, "framebuffer blend function": blend}
    return SimpleNamespace(cls="schi", path=path, tag=SimpleNamespace(node=node, index=1))


class PickRules(unittest.TestCase):
    def test_the_five_paths_pick_their_colour_map(self):
        self.assertEqual(sorted(cb.COLOUR_STAGE_PICKS.values()), [1, 1, 1, 1, 3, 3])
        for path, idx in cb.COLOUR_STAGE_PICKS.items():
            self.assertEqual(cb.colour_stage_index(fake(path, idx, maps=4)), idx, path)

    def test_nothing_else_is_picked_and_a10_never(self):
        self.assertIsNone(cb.colour_stage_index(fake("levels\a10\devices\command display\shaders\indicators", 0)))
        self.assertIsNone(cb.colour_stage_index(fake("levels\b40\shaders\other", 0)))
        self.assertFalse([p for p in cb.COLOUR_STAGE_PICKS if "a10" in p or "bridge" in p or "panel" in p])

    def test_a_changed_tag_is_not_picked(self):
        p = "levels\b40\shaders\b40_foglamp"
        self.assertIsNone(cb.colour_stage_index(fake(p, 1, blend="alpha blend")))
        self.assertIsNone(cb.colour_stage_index(fake(p, 1, first="cube map")))
        self.assertIsNone(cb.colour_stage_index(fake(p, 1, maps=1)))


def generic(inputs=cb.STAGE_CONSTANT_INPUTS, stages=1, maps=1, blend="add", rgb=(0.53, 0.51, 0.88)):
    keys = ("input a", "input a mapping", "input b", "input b mapping", "input c", "input d", "output ab function")
    st = dict(zip(keys, inputs), color1=(0.0,) + rgb)
    node = {"maps": [{"map": SimpleNamespace(tag=SimpleNamespace(index=i))} for i in range(maps)], "stages": [st] * stages, "first map type": "2d map",
            "framebuffer blend function": blend}
    return SimpleNamespace(cls="sotr", path="c20 light", tag=SimpleNamespace(node=node, index=1))


class StageConstant(unittest.TestCase):
    """#110: an additive one-map sotr whose lone stage is map 0 x constant colour 1 bakes that colour (OpenCE shader_transparent_generic_preprocessor.c)."""
    def test_lone_map_times_constant_stage(self):
        self.assertEqual(cb.stage_constant(generic()), (0.53, 0.51, 0.88))

    def test_other_shapes_keep_white(self):
        self.assertIsNone(cb.stage_constant(generic(stages=0)))
        self.assertIsNone(cb.stage_constant(generic(stages=2)))
        self.assertIsNone(cb.stage_constant(generic(maps=2)))
        self.assertIsNone(cb.stage_constant(generic(blend="alpha blend")))
        self.assertIsNone(cb.stage_constant(generic(inputs=("map color 0", "clamp x", "constant color 0", "clamp x", "zero", "zero", "multiply"))))
        self.assertIsNone(cb.stage_constant(generic(inputs=("map color 0", "clamp x", "constant color 1", "1 clamp x", "zero", "zero", "multiply"))))

    def test_a10_bsps_skipped(self):
        src = (ROOT / "tools/assets/convert_bsp.py").read_text(encoding="utf-8")
        self.assertIn('k = stage_constant(mat["shader"]) if not bsp_short.startswith("a10") else None', src)

    def test_real_c20_lights(self):
        import halotags as ht
        from halotags import Dep
        try:
            m = ht.load_map("c20")
        except Exception as e:  # noqa: BLE001
            self.skipTest(f"c20 unavailable: {e!r}")
        got = {t.path.rsplit("\\", 1)[-1]: cb.stage_constant(Dep(t.cls, t.path, t.id, t)) for t in m.find("sotr")}
        self.assertEqual(tuple(round(v, 2) for v in got["c20 light dim blue"]), (0.53, 0.51, 0.88))
        self.assertEqual(tuple(round(v, 2) for v in got["c20 light dim white"]), (0.85, 0.83, 0.57))
        self.assertIsNone(got["c20light_inv_3blueglow"])   # no stage: the map alone, as OpenCE


class RealData(unittest.TestCase):
    def test_real_shaders_pick_and_keep_their_blend(self):
        import halotags as ht
        from halotags import Dep
        found = set()
        for name in PICKS:
            try:
                m = ht.load_map(name)
            except Exception as e:  # noqa: BLE001
                self.skipTest(f"{name} unavailable: {e!r}")
            for t in m.find("schi") + m.find("sotr"):
                d = Dep(t.cls, t.path, t.id, t)
                i = cb.colour_stage_index(d)
                if i is None:
                    continue
                found.add(t.path.rsplit("\\", 1)[-1])
                maps = list(t.node["maps"])
                self.assertEqual(cb.base_map(d), (maps[i]["map"].tag.index, 2), t.path)   # the picked map, additive (kind 2)
                self.assertEqual(ta.drawn_map(d)[0], i)
                self.assertEqual(ta.layer_rows([{"shader": d}]), [], t.path)
        self.assertEqual(found, {n for v in PICKS.values() for n in v})

    def test_a10_has_no_pick(self):
        import halotags as ht
        from halotags import Dep
        try:
            m = ht.load_map("a10")
        except Exception as e:  # noqa: BLE001
            self.skipTest(f"a10 unavailable: {e!r}")
        self.assertEqual([t.path for t in m.find("schi") + m.find("sotr") if cb.colour_stage_index(Dep(t.cls, t.path, t.id, t))], [])
        self.assertEqual([t.path for t in m.find("schi") if cb.flow_base(Dep(t.cls, t.path, t.id, t))], [])   # no flowing material on a10: its BSP bake cannot change


class DropshieldBeam(unittest.TestCase):
    """#141 (Cortana's pick, option A): the Covenant dropship's tractor beam draws its `shield mask` (the blue) at 64 px, static, additive; the noise is not drawn.
    The grav lift keeps its own two layers and base map (purple, the header colour, untouched)."""
    BEAM = "vehicles\\c_dropship\\shaders\\dropshield tractor beam"
    LIFT = "levels\\a50\\shaders\\grav lift energy"

    def test_side_cap_is_the_mask_only(self):
        import convert_bitmaps as cbm
        noise = "characters\\jackal\\bitmaps\\shield noise"
        prison = "levels\\a50\\devices\\prison door\\bitmaps\\prison energy door"
        saved = cbm.MAP_ID
        try:
            for map_id in ("a30", "a50", "b30", "b40", "c10", "c40", "d20", "d40"):
                cbm.MAP_ID = map_id
                self.assertEqual(cbm.target_size("vehicles\\c_dropship\\bitmaps\\shield mask", 128, 128, "default", 256), (64, 0), map_id)
                self.assertEqual(cbm.target_size(noise, 128, 128, "default", 256), (64, 0), map_id)   # round 2: the jackal shield noise, shared
            cbm.MAP_ID = "a10"
            self.assertEqual(cbm.target_size(noise, 128, 128, "default", 256), (128, 0))   # a10 keeps its noise at 128 px
            self.assertEqual(cbm.target_size("vehicles\\c_dropship\\bitmaps\\shield mask", 128, 128, "default", 256), (64, 0))   # no beam on a10: never used
            cbm.MAP_ID = "a50"
            self.assertEqual(cbm.target_size(prison, 128, 128, "default", 256), (128, 0))   # the prison door draws energy plasma, not the noise
        finally:
            cbm.MAP_ID = saved

    def test_scrub_removes_the_out_of_range_dirt(self):
        import numpy as np
        from PIL import Image
        import convert_bitmaps as cbm
        px = np.zeros((5, 5, 4), np.uint8)
        px[..., 1] = 80
        px[..., 2] = 20
        px[..., 3] = 0
        px[2, 2] = (0, 255, 0, 0)      # the dirt: alpha 0, G 255, above the source's own G max 163
        px[1, 3] = (0, 255, 0, 40)     # out of range too, but alpha 40 > SCRUB_ALPHA: kept
        img, n = cbm.scrub_outliers(Image.fromarray(px, "RGBA"), np.array([30, 163, 187]))
        out = np.asarray(img)
        self.assertEqual(n, 1)
        self.assertEqual(out[2, 2].tolist(), [0, 80, 20, 0])   # the median of the 8 neighbours, alpha kept
        self.assertEqual(out[1, 3].tolist(), [0, 255, 0, 40])
        self.assertEqual(cbm.scrub_outliers(img, np.array([30, 163, 187]))[1], 0)   # nothing left: idempotent

    def test_real_mask_has_no_out_of_range_near_transparent_texel(self):
        import numpy as np
        from PIL import Image
        import halotags as ht
        import convert_bitmaps as cbm
        try:
            m = ht.load_map("a50")
        except Exception as e:  # noqa: BLE001
            self.skipTest(f"a50 unavailable: {e!r}")
        t = next(t for t in m.tags if t.path == "vehicles\\c_dropship\\bitmaps\\shield mask")
        src = cbm.decode(m, t.node["bitmap data"][0]).convert("RGBA")
        ref = np.asarray(src)[..., :3].reshape(-1, 3).max(axis=0)
        img = src.resize((64, 64), Image.LANCZOS)
        img, n = cbm.scrub_outliers(img, ref)
        a = np.asarray(img).astype(int)
        self.assertEqual(int(((a[..., 3] <= cbm.SCRUB_ALPHA) & (a[..., :3] > ref).any(axis=2)).sum()), 0)
        self.assertEqual(n, 10)   # the a50 mask at 64 px: 10 texels out of range before the VQ (see the report)

    def test_real_a50_beam_and_lift(self):
        import halotags as ht
        from halotags import Dep
        import convert_bitmaps as cbm  # noqa: F401  (imported so the side cap is loaded with the picks)
        try:
            m = ht.load_map("a50")
        except Exception as e:  # noqa: BLE001
            self.skipTest(f"a50 unavailable: {e!r}")
        beam = next(t for t in m.find("sotr") if t.path == self.BEAM)
        d = Dep(beam.cls, beam.path, beam.id, beam)
        mask = next(i for i, mp in enumerate(beam.node["maps"]) if mp["map"] and mp["map"].path == "vehicles\\c_dropship\\bitmaps\\shield mask")
        self.assertEqual(cb.colour_stage_index(d), 3)
        self.assertEqual(cb.base_map(d), (beam.node["maps"][mask]["map"].tag.index, 2))
        self.assertEqual(ta.drawn_map(d)[0], 3)
        self.assertEqual(ta.layer_rows([{"shader": d}]), [])
        lift = next(t for t in m.find("schi") if t.path == self.LIFT)
        dl = Dep(lift.cls, lift.path, lift.id, lift)
        self.assertIsNone(cb.colour_stage_index(dl))
        self.assertEqual(cb.base_map(dl), (3258, 2))   # captured before #141: the purple column's base map
        self.assertEqual(len(ta.layer_rows([{"shader": dl}])), 2)


if __name__ == "__main__":
    unittest.main()
