"""tools/assets/convert_bsp.py sky_stage / sky_composite / base_map: a multi-map sky shader draws its LAST stage (docs/archive/campaign/MAPS.md departure 5);
a cover mask x picture cloud shader draws the baked composite (tools/assets/sky_clouds.py)."""
from pathlib import Path
import sys
import unittest
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))

import convert_bsp as cb


def stage(index, scale=1.0, color="current", alpha="current"):
    return {"map": SimpleNamespace(tag=SimpleNamespace(index=index), index=index), "map u scale": scale, "map v scale": scale,
            "color function": color, "alpha function": alpha}


def shader(path, cls, maps, first="2d map"):
    node = {"maps": maps, "first map type": first, "framebuffer blend function": "alpha blend",
            "shader transparent chicago flags": 0, "shader transparent generic flags": 0}
    return SimpleNamespace(path=path, cls=cls, tag=SimpleNamespace(node=node, index=1))


class SkyStageTests(unittest.TestCase):
    def test_clouds_are_a_baked_composite_of_mask_and_picture(self):   # b30 sky\clear afternoon\shaders\clouds puffy light
        s = shader("sky\\clear afternoon\\shaders\\clouds puffy light", "schi", [stage(16, 1.0, "multiply", "multiply"), stage(17, 6.0)])
        self.assertEqual(cb.sky_stage(s), (1, 6.0, 6.0))
        picture, mask, scale, data_index = cb.sky_composite(s)
        self.assertEqual((picture.index, mask.index, scale, data_index), (17, 16, 6, cb.SKY_COMPOSITE_BASE + 6))
        self.assertEqual(cb.base_map(s), (17 | data_index << 16, 1))   # the data index rides in bits 16..23 of the base tag
        self.assertEqual(cb.sky_uv_scale(s), (1.0, 1.0))               # the composite is already tiled

    def test_blue_sky_is_the_third_stage(self):
        s = shader("sky\\clear afternoon\\shaders\\sky clear blue", "schi", [stage(10, 12.0, "multiply"), stage(11, 8.0, "add"), stage(12)])
        self.assertEqual(cb.base_map(s)[0], 12)
        self.assertEqual(cb.sky_stage(s), (2, 1.0, 1.0))
        self.assertIsNone(cb.sky_composite(s))

    def test_dome_is_opaque_only_when_map_zero_is_solid_and_the_picture_is_not(self):
        real = cb._alpha_min
        alpha = {10: 255, 11: 255, 12: 0}
        cb._alpha_min = lambda tag: alpha[tag.index]
        self.addCleanup(setattr, cb, "_alpha_min", real)
        def st(i, a="current"):
            d = stage(i, 1.0, "multiply", a)
            d["map"].tag.m = object()
            return d
        name = "sky\\clear afternoon\\shaders\\sky clear blue"
        dome = shader(name, "schi", [st(10), st(11), st(12)])
        self.assertTrue(cb.sky_dome_opaque(dome))
        self.assertEqual(cb.base_map(dome), (12, 1))   # stays in the blended list: an opaque list dome hid later sky parts by depth; the RGB565 picture has alpha 1
        alpha[12] = 255   # solid picture: keeps its kind
        self.assertFalse(cb.sky_dome_opaque(dome))
        alpha[12] = 0
        self.assertFalse(cb.sky_dome_opaque(shader(name, "schi", [st(10, "multiply"), st(11), st(12)])))   # alpha really combined
        alpha[10] = 0
        self.assertFalse(cb.sky_dome_opaque(dome))   # map 0 itself has holes

    def test_a_two_map_shader_without_the_multiply_mask_is_not_a_composite(self):   # a30 horizon land blend
        s = shader("sky\\sky_a30\\skydusk0\\shaders\\horizon land blend", "schi", [stage(1, 30.0, "double multiply", "next map"), stage(2)])
        self.assertIsNone(cb.sky_composite(s))
        self.assertEqual(cb.base_map(s)[0], 2)
        self.assertEqual(cb.sky_uv_scale(s), (1.0, 1.0))

    def test_a_sotr_keeps_its_first_map(self):   # a50 desert_night + detail ground: the second map is a detail, not a stage
        s = shader("sky\\sky_a50\\skynight0\\shaders\\desert_night", "sotr", [stage(5), stage(6, 12.0)])
        self.assertIsNone(cb.sky_stage(s))
        self.assertEqual(cb.base_map(s)[0], 5)

    def test_a_single_map_sky_shader_is_untouched(self):
        s = shader("sky\\clear afternoon\\shaders\\fog band", "sotr", [stage(14)])
        self.assertIsNone(cb.sky_stage(s))
        self.assertEqual(cb.base_map(s)[0], 14)

    def test_a10_space_and_other_shaders_are_untouched(self):
        for path in ("sky\\sky_x10\\shaders\\space", "sky\\space\\shaders\\space", "scenery\\x\\shaders\\y"):
            s = shader(path, "schi", [stage(1), stage(2)])
            self.assertIsNone(cb.sky_stage(s), path)
            self.assertEqual(cb.base_map(s)[0], 1, path)

    def test_d40_space_is_two_additive_layers_and_nothing_else_moves(self):   # X5: sky\sky_x10 `space` = star mask (multiply), stars 16 x 10 (add), nebula 1 x 1 (add)
        maps = [stage(27, 3.0, "multiply", "multiply"), stage(28, 16.0, "add"), stage(29, 1.0, "add")]
        maps[1]["map v scale"] = 10.0
        path = "sky\\sky_x10\\shaders\\space"
        was = cb.BUILD_MAP
        try:
            for build in ("a10", "carousel", "boardingaction", ""):   # every map but d40: the exclusion stands, the star mask stays the base (a10's own space path draws it)
                cb.BUILD_MAP = build
                s = shader(path, "schi", maps)
                s.tag.node["framebuffer blend function"] = "add"
                self.assertIsNone(cb.sky_stage(s), build)
                self.assertEqual(cb.base_map(s)[0], 27, build)
                self.assertEqual(cb.sky_extra_picks(s), (), build)
            cb.BUILD_MAP = "d40"
            s = shader(path, "schi", maps)
            s.tag.node["framebuffer blend function"] = "add"
            self.assertEqual(cb.sky_stage(s), (2, 1.0, 1.0))   # the nebula
            self.assertEqual(cb.base_map(s), (29, 2))
            self.assertEqual(cb.sky_extra_picks(s), (1,))
            stars = cb.SkyPick(s, 1)                              # the stars layer: the same shader seen through map 1
            self.assertEqual(cb.sky_stage(stars), (1, 16.0, 10.0))
            self.assertEqual(cb.base_map(stars), (28, 2))
            self.assertEqual(cb.sky_extra_picks(stars), ())
            self.assertEqual(cb.sky_uv_scale(stars), (16.0, 10.0))
            other = shader("sky\\sky_x10\\shaders\\galaxy", "schi", [stage(1), stage(2)])   # the galaxy, threshold and basis shaders stay as they are
            self.assertIsNone(cb.sky_stage(other))
            self.assertEqual(cb.sky_extra_picks(other), ())
        finally:
            cb.BUILD_MAP = was

    def test_the_converter_names_the_map_and_stores_the_stars_part(self):
        models = (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf-8")
        self.assertIn("cb.BUILD_MAP = name", models)
        self.assertIn("cb.sky_extra_picks(s[\"shader\"])", models)
        self.assertIn("if sh in star_of and not tier:", models)
        self.assertEqual(cb.SKY_SPLIT_MAPS, frozenset({"d40"}))   # a10 is never in it (F78 / F82 frozen)

    def test_a_reflection_keeps_its_own_rule(self):
        s = shader("sky\\clear afternoon\\shaders\\water simple", "sotr", [stage(1), stage(2, 50.0)], first="cube map")
        self.assertIsNone(cb.sky_stage(s))
        self.assertEqual(cb.base_map(s)[0], 2)   # index 1, the reflection rule


if __name__ == "__main__":
    unittest.main()


def slide(index, scale=1.0, u=None, v=None, color="current", alpha="current"):
    """A stage with `slide` animations: u / v are periods in seconds (None: not animated)."""
    mp = stage(index, scale, color, alpha)
    for axis, period in (("u", u), ("v", v)):
        mp[f"{axis} animation function"] = "one" if period is None else "slide"
        mp[f"{axis} animation source"] = "none"
        mp[f"{axis} animation period"] = period or 1.0
        mp[f"{axis} animation scale"] = 1.0
    mp["rotation animation function"] = "one"
    mp["map rotation"] = 0.0
    return mp


class SlideTests(unittest.TestCase):
    def test_cloud_picture_slide_period_rides_in_the_base_tag(self):   # b30 clouds puffy light: u slide, 30 s
        s = shader("sky\\clear afternoon\\shaders\\clouds puffy light", "schi", [stage(16, 1.0, "multiply", "multiply"), slide(17, 6.0, u=30.0)])
        self.assertEqual(cb.sky_composite_period(s), 30)
        self.assertEqual(cb.base_map(s), (17 | (cb.SKY_COMPOSITE_BASE + 6) << 16 | 30 << 24, 1))

    def test_no_period_without_a_plain_positive_u_slide(self):
        mask = stage(16, 1.0, "multiply", "multiply")
        for last in (slide(17, 6.0), slide(17, 6.0, v=30.0), slide(17, 6.0, u=-30.0), slide(17, 6.0, u=300.0), slide(17, 6.0, u=30.5)):
            s = shader("sky\\x\\shaders\\clouds", "schi", [mask, last])
            self.assertEqual(cb.sky_composite_period(s), 0)
            self.assertEqual(cb.base_map(s)[0] >> 24, 0)


def surf_shader(a=None, b=None, mask_anim=None):
    maps = [slide(1, 1.0, **(mask_anim or {})), slide(2, 1.0, **(a or dict(u=14.0, v=-200.0))), slide(2, 1.0, **(b or dict(u=19.0, v=200.0))),
            slide(3, 18.0, u=4.0)]
    return shader("levels\\b30\\shaders\\waves", "sotr", maps)


class SurfScrollTests(unittest.TestCase):
    def test_b30_waves(self):   # a static mask, the wave picture twice with its own slides, a fine detail
        s = surf_shader()
        picture, mask, a, b = cb.surf_scroll(s)
        self.assertEqual((picture.index, mask.index), (2, 1))
        self.assertAlmostEqual(a[0], 1 / 14.0); self.assertAlmostEqual(a[1], -1 / 200.0)
        self.assertAlmostEqual(b[0], 1 / 19.0); self.assertAlmostEqual(b[1], 1 / 200.0)
        self.assertEqual(cb.base_map(s)[0], 2)   # the picture, not the mask
        row = cb.world_env(s, 1)
        self.assertEqual(row[0], cb.WORLD_ENV_NONE)
        self.assertEqual(row[9], cb.SURF_ROW)
        self.assertAlmostEqual(row[1], a[0], places=6); self.assertAlmostEqual(row[2], a[1], places=6)
        self.assertAlmostEqual(row[3], b[0], places=6); self.assertAlmostEqual(row[4], b[1], places=6)

    def test_other_shaders_are_not_surf(self):
        self.assertIsNone(cb.surf_scroll(shader("levels\\b30\\shaders\\x", "sotr", [slide(1), slide(2, u=14.0)])))               # two maps
        self.assertIsNone(cb.surf_scroll(shader("levels\\b30\\shaders\\x", "sotr", [slide(1), slide(2, u=1.0), slide(3, u=2.0)])))   # two pictures
        self.assertIsNone(cb.surf_scroll(shader("levels\\b30\\shaders\\x", "sotr", [slide(1, u=5.0), slide(2, u=14.0), slide(2, u=19.0)])))   # an animated mask
        still = surf_shader(a=dict(u=None), b=dict(u=None))
        self.assertIsNone(cb.surf_scroll(still))                                                                                  # layer A does not move
        self.assertIsNone(cb.surf_scroll(shader("scenery\\x\\shaders\\waves", "sotr", surf_shader().tag.node["maps"])))           # not a level shader
        self.assertIsNone(cb.surf_scroll(shader("levels\\b30\\shaders\\waves", "schi", surf_shader().tag.node["maps"])))          # not a generic shader


class RuntimeWiringTests(unittest.TestCase):
    """level.c reads the surf row and the cloud period (source checks: the draw code needs the KOS build)."""
    src = (ROOT / "src" / "level.c").read_text(encoding="utf-8")

    def test_surf_layers(self):
        for text in ("#define SURF_ROW 4u", "XF_SURF", "surf_slide(srow, 0)", "surf_slide(srow, 1)", "surf_xf_chunk = c;",
                     "surf_layers > 1", "surf_layers = video && video_preset_of(video) == VIDEO_PRESET_PERFORMANCE ? 1 : 2;"):
            self.assertIn(text, self.src, text)

    def test_cloud_drift(self):
        for text in ("#define SKY_COMPOSITE_BASE 0x80", "gp->slide = 1.0f / ((float)(base >> 24)", "find_entry(base & 0xFFFFu, (int)((base >> 16) & 255u))",
                     "gsky.xv[i][3] += du;"):
            self.assertIn(text, self.src, text)


class BlendTests(unittest.TestCase):
    def test_component_max_is_additive(self):   # a10 command display `poa peremeter grid`: black must not draw
        s = shader("levels/a10/devices/command display/shaders/poa peremeter grid", "sotr", [stage(5), stage(6)])
        for blend, kind in (("component max", 2), ("add", 2), ("alpha blend", 1), ("multiply", 5)):
            s.tag.node["framebuffer blend function"] = blend
            self.assertEqual(cb.base_map(s)[1], kind, blend)
