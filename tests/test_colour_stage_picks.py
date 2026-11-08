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

PICKS = {"b40": ["b40_foglamp", "b40_foglamp_fake"], "a50": ["volumetric light cone small", "volumetric light cone ground", "shuttle bay doors"]}


def fake(path, index, blend="add", first="2d map", maps=3):
    node = {"maps": [{"map": SimpleNamespace(tag=SimpleNamespace(index=i))} for i in range(maps)], "first map type": first, "framebuffer blend function": blend}
    return SimpleNamespace(cls="schi", path=path, tag=SimpleNamespace(node=node, index=1))


class PickRules(unittest.TestCase):
    def test_the_five_paths_pick_their_colour_map(self):
        self.assertEqual(sorted(cb.COLOUR_STAGE_PICKS.values()), [1, 1, 1, 1, 3])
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


if __name__ == "__main__":
    unittest.main()
