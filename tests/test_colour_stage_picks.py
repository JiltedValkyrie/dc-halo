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

PICKS = {"b40": ["b40_foglamp", "b40_foglamp_fake"], "a50": ["volumetric light cone small", "volumetric light cone ground", "shuttle bay doors", "dropshield tractor beam", "generator shield", "prison energy door"]}


from tests import xiso_config   # HALO_XISO: a named skip on each class; the module imports without the disc
XISO = xiso_config.present()
def fake(path, index, blend="add", first="2d map", maps=3):
    node = {"maps": [{"map": SimpleNamespace(tag=SimpleNamespace(index=i))} for i in range(maps)], "first map type": first, "framebuffer blend function": blend}
    return SimpleNamespace(cls="schi", path=path, tag=SimpleNamespace(node=node, index=1))


@unittest.skipUnless(XISO, xiso_config.REASON)
class PickRules(unittest.TestCase):
    def test_the_five_paths_pick_their_colour_map(self):
        self.assertEqual(sorted(cb.COLOUR_STAGE_PICKS.values()), [1, 1, 1, 1, 3, 3, 3, 3])   # #141 v2: the generator shield draws its map 3 too; then the a50 prison door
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


@unittest.skipUnless(XISO, xiso_config.REASON)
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


@unittest.skipUnless(XISO, xiso_config.REASON)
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
        # #141 v2 (Lead GO 2026-11-10): the one pick a10 has is the Covenant generator's shield, a scenery MODEL shader (7 placed there); no BSP material, no display shader
        self.assertEqual([t.path for t in m.find("schi") + m.find("sotr") if cb.colour_stage_index(Dep(t.cls, t.path, t.id, t))],
                         ["scenery\\c_field_generator\\shaders\\generator shield"])
        self.assertEqual([t.path for t in m.find("schi") if cb.flow_base(Dep(t.cls, t.path, t.id, t))], [])   # no flowing material on a10: its BSP bake cannot change


@unittest.skipUnless(XISO, xiso_config.REASON)
class ShieldBakes(unittest.TestCase):
    def test_no_other_shader_draws_the_baked_masks(self):
        """#141 (Senior's review): SHIELD_BAKES keys by bitmap. The generator's mask is also map 3 of the b40 / c40 shaft energy shader; the port draws that shader by its
        map 0 (no pick), so the baked violet tint cannot show on the shaft. A pick of map 3 there must come with its own bitmap or a scoped bake."""
        import convert_bsp
        self.assertNotIn("levels\\b40\\shaders\\b40_shaftenergy", convert_bsp.COLOUR_STAGE_PICKS)
        drawn3 = sorted(k for k, v in convert_bsp.COLOUR_STAGE_PICKS.items() if v == 3 and ("c_field_generator" in k or "c_dropship" in k))
        self.assertEqual(drawn3, ["scenery\\c_field_generator\\shaders\\generator shield", "vehicles\\c_dropship\\shaders\\dropshield tractor beam"])

    """#141 v2 (her PC shots 2026-11-10; Parity's trace of OpenCE shader_transparent_generic_preprocessor.c + nv2a_psh.c; Gouache's look verdict; Lead GO): the Covenant field
    generator's shield and the dropship's field draw ONE texture each, baked from the PC stage formula out of the tags' own maps and constants (convert_bitmaps SHIELD_BAKES)."""
    GEN = "scenery@c_field_generator@bitmaps@shield mask".replace("@", chr(92))
    DROP = "vehicles@c_dropship@bitmaps@shield mask".replace("@", chr(92))
    DOOR = "levels@a50@devices@prison door@bitmaps@prison energy door".replace("@", chr(92))
    DOOR_SHADER = "levels@a50@devices@prison door@shaders@prison energy door".replace("@", chr(92))

    def test_the_table_holds_the_tags_numbers(self):
        import convert_bitmaps as cbm
        self.assertEqual(sorted(cbm.SHIELD_BAKES), [self.DOOR, self.GEN, self.DROP])
        self.assertEqual(cbm.SHIELD_BAKES[self.GEN]["tint"], (0.459, 0.278, 0.996))    # the scenery tag's change colour C (Parity)
        self.assertEqual(cbm.SHIELD_BAKES[self.GEN]["stage0"], (0.25, 0.35))           # stage 0 colour0 lower bound: alpha, blue
        self.assertEqual(cbm.SHIELD_BAKES[self.DROP]["add"], (0.0, 0.3294, 0.4235))    # stage 6 colour0 lower bound (A out is `zero`: always)
        self.assertEqual(cbm.SHIELD_BAKES[self.DROP]["stage0"], (0.4, 0.35))
        self.assertNotIn("tint", cbm.SHIELD_BAKES[self.DROP])
        self.assertEqual(cbm.SHIELD_NOISE_SLIDE, ((1.6, 1.1), (1.4, 1.7)))
        self.assertEqual(cb.COLOUR_STAGE_PICKS["scenery@c_field_generator@shaders@generator shield".replace("@", chr(92))], 3)   # the generator draws its mask map
        src = (ROOT / "tools/assets/convert_bitmaps.py").read_text(encoding="utf-8")
        self.assertIn("        if bi == 0 and tag.path.lower() in SHIELD_BAKES:", src)
        self.assertIn('img = apply_windshield_sheen(m, img) if MAP_ID == "a10" else apply_windshield_fresnel(m, img)', src)   # the a10 windshield branch is as it was
        self.assertEqual(cbm.SIDE_CAPS[self.DROP], 64)                                 # the arcs stay at 64 px (a30's VRAM margin)
        self.assertNotIn(self.GEN, cbm.SIDE_CAPS)

    def test_prison_door_row_and_bake(self):
        """#141 the a50 prison cell's energy door (Parity's trace: rgb = P x map 3 x (a_f + the stage 6 constant colour 1, teal)): its drawn map is its mask, baked with
        its OWN noise (`energy plasma`, slide 10 / 6 and 11 / 7 s) at A out 1 (the machine's function 0 is inverted: stage 0's constant is its upper bound 1 / 1), and
        held at 128 px: 7,510 B, the size of the plasma it replaces on a50 (a50 has about 5.5 KB above its VRAM reserve)."""
        import numpy as np
        from PIL import Image
        import convert_bitmaps as cbm
        row = cbm.SHIELD_BAKES[self.DOOR]
        self.assertEqual(row["add"], (0.0, 0.3294, 0.4235))            # stage 6 colour 1
        self.assertEqual(row["stage0"], (1.0, 1.0))                   # stage 0 colour 0 at A out 1: its upper bound (alpha, blue)
        self.assertEqual(row["slide"], ((10.0, 6.0), (11.0, 7.0)))
        self.assertEqual(row["noise"], self.DOOR.rsplit(chr(92), 1)[0] + chr(92) + "energy plasma")
        self.assertNotIn("tint", row)
        self.assertEqual(cb.COLOUR_STAGE_PICKS[self.DOOR_SHADER], 3)
        self.assertEqual(cbm.SIDE_CAPS[self.DOOR], 64)   # Lead's a50 VRAM call: the worst case +3,414 B fits the 5.5 KB margin; 128 px only after the b13 ledger
        saved = cbm.MAP_ID
        try:
            cbm.MAP_ID = "a50"
            self.assertEqual(cbm.target_size(self.DOOR, 512, 256, "default", 256), (64, 0))   # was (256, 0): 23,894 B; now 3,414 B
        finally:
            cbm.MAP_ID = saved
        # the formula on flat inputs: mask alpha 1 -> the noise term is 1 (stage 1 holds 0.5 / 0.5), so rgb = mask x (1 + teal); no mask -> black
        mask = np.zeros((8, 16, 4), np.uint8)
        mask[..., :3] = (60, 30, 100)
        mask[..., 3] = 255
        mask[0] = 0
        img = lambda a: Image.fromarray(a, "RGBA")   # noqa: E731
        out = np.asarray(cbm.shield_bake(img(mask), img(np.full((4, 4, 4), 90, np.uint8)), img(np.zeros((4, 8, 4), np.uint8)), row)).astype(int)
        self.assertEqual(out.shape, (8, 16, 4))             # the 2 : 1 source size is kept by the bake (the cap is the store's)
        self.assertEqual(tuple(out[4, 4, :3]), (60, round(30 * 1.3294), round(100 * 1.4235)))
        self.assertEqual(tuple(out[0, 0]), (0, 0, 0, 255))
        # the noise slides by the row's own periods: at t the two plasma samples sit t / 10, t / 6 and t / 11, t / 7 of the map away
        noise = np.zeros((16, 16, 4), np.float64)
        noise[..., 3] = np.linspace(0.0, 1.0, 16)[None, :]
        z = np.zeros((16, 16, 4), np.float64)
        a = cbm.shield_noise_term(noise, z, z, (1.0, 1.0), t=0.0, slide=row["slide"])
        b = cbm.shield_noise_term(noise, z, z, (1.0, 1.0), t=5.0, slide=row["slide"])     # half the map in u for map 0
        self.assertFalse(np.allclose(a, b))
        self.assertTrue(np.allclose(a, cbm.shield_noise_term(noise, z, z, (1.0, 1.0), t=0.0)))   # at t 0 the periods do not matter

    def test_real_a50_prison_door(self):
        import numpy as np
        import halotags as ht
        from halotags import Dep
        import convert_bitmaps as cbm
        try:
            m = ht.load_map("a50")
        except Exception as e:  # noqa: BLE001
            self.skipTest(f"a50 unavailable: {e!r}")
        sh = next(t for t in m.find("sotr") if t.path == self.DOOR_SHADER)
        d = Dep(sh.cls, sh.path, sh.id, sh)
        maps = sh.node["maps"]
        self.assertEqual([mp["map"].path.rsplit(chr(92), 1)[1] for mp in maps], ["energy plasma", "energy plasma", "prison energy door offset", "prison energy door"])
        for mp in maps:   # the bake samples every map at the mask's own uv: true only while the tag keeps scale 1, offset 0, no rotation
            self.assertEqual((mp["map u scale"], mp["map v scale"], mp["map u offset"], mp["map v offset"], mp["map rotation"]), (1.0, 1.0, 0.0, 0.0, 0.0))
        self.assertEqual(cb.colour_stage_index(d), 3)
        self.assertEqual(cb.base_map(d), (maps[3]["map"].tag.index, 2))      # the mask, additive
        self.assertEqual(ta.drawn_map(d)[0], 3)
        self.assertEqual(ta.layer_rows([{"shader": d}]), [])                  # no layer: one pass
        mach = next(t for t in m.find("mach") if t.path == "levels@a50@devices@prison door@prison door".replace("@", chr(92)))
        fn = mach.node["functions"][0]
        self.assertEqual((mach.node["a in"], fn["function"], fn["scale function by"], fn["flags"] & 1), ("none", "one", "a in", 1))   # A out = 1 - one x 0: always 1
        tag = lambda p: [t for t in m.find("bitm") if t.path.lower() == p][0]   # noqa: E731
        src = cbm.decode(m, tag(self.DOOR).node["bitmap data"][0])
        self.assertEqual(src.size, (512, 256))
        out = np.asarray(cbm.apply_shield_bake(m, src, cbm.SHIELD_BAKES[self.DOOR])).astype(np.float64)
        self.assertEqual(out.shape, (256, 512, 4))
        self.assertTrue((out[..., 3] == 255).all())
        self.assertTrue(np.abs(out[..., :3].reshape(-1, 3).mean(0) - np.array((28.3, 27.7, 106.4))).max() < 1.0)   # measured 2026-11-10: violet-blue, not the white plasma
        self.assertGreater(out[..., 2].mean(), 3.0 * out[..., 0].mean())

    def test_the_muxed_noise_term(self):
        """Stages 0-5 on flat inputs, by hand: the mux takes CD when the INCOMING scratch alpha is >= 0.5 (nv2a_psh.c:218-224), `1 2 clamp x` is 1/2 - x."""
        import numpy as np
        import convert_bitmaps as cbm
        flat = lambda a: np.full((4, 4, 4), a, np.float64)   # noqa: E731
        # mask alpha 0 (the pane's rim): stage 1 keeps stage 0. noise alpha 1, offset alpha 0, stage0 (0.25, 0.35):
        # s_rgb = 0.25, s_a = 0.65 * 0.5 + 0.35 = 0.675; stage 2: s_rgb = 0.25 + (0.5 - 0.675) = 0.075, s_a = 0.675 + (0.5 - 0.25) = 0.925;
        # stage 3: s_a >= 0.5 -> CD = s_rgb^2 = 0.005625, x4 = 0.0225; stage 4: a3 < 0.5 -> AB = 0; stage 5: 0
        self.assertTrue(np.allclose(cbm.shield_noise_term(flat(1.0), flat(0.0), flat(0.0), (0.25, 0.35)), 0.0))
        # noise alpha 0, offset alpha 1: s_rgb = 0.75, s_a = 0.325; stage 2: s_rgb = 0.925, s_a = 0.075; stage 3: s_a < 0.5 -> AB = s_a^2 = 0.005625, x4 = 0.0225 -> 0
        self.assertTrue(np.allclose(cbm.shield_noise_term(flat(0.0), flat(1.0), flat(0.0), (0.25, 0.35)), 0.0))
        # mask alpha 1: stage 1 gives 0.5 / 0.5; stage 2: 0.5 / 0.5; stage 3: s_a >= 0.5 -> CD = 0.25, x4 = 1; stage 4: a3 >= 0.5 -> (2 - 1)^2 = 1; stage 5: 1
        self.assertTrue(np.allclose(cbm.shield_noise_term(flat(0.3), flat(0.7), flat(1.0), (0.25, 0.35)), 1.0))

    def test_generator_bake_formula_size_and_format(self):
        import numpy as np
        from PIL import Image
        import convert_bitmaps as cbm
        mask = np.zeros((8, 8, 4), np.uint8)
        mask[..., :3] = (100, 150, 200)
        mask[..., 3] = 255
        mask[0, :, 3] = 0                                   # one rim row: no mask alpha
        mask[0, :, :3] = 0
        noise = np.full((8, 8, 4), 128, np.uint8)
        offset = np.zeros((8, 8, 4), np.uint8)
        out = np.asarray(cbm.shield_bake(Image.fromarray(mask, "RGBA"), Image.fromarray(noise, "RGBA"), Image.fromarray(offset, "RGBA"), cbm.SHIELD_BAKES[self.GEN])).astype(int)
        self.assertEqual(out.shape, (8, 8, 4))              # the size is kept
        self.assertTrue((out[..., 3] == 255).all())         # alpha 255 everywhere: the colour is the light added (ONE x ONE), and the bake picks RGB565
        self.assertEqual(tuple(out[0, 0, :3]), (117, 71, 254))   # the rim: (1 - mask alpha) x the change colour C, the tag's violet-blue
        f = lambda a: a.astype(np.float64) / 255.0   # noqa: E731
        gain = cbm.shield_noise_term(f(noise), f(offset), f(mask), (0.25, 0.35)).mean()
        self.assertTrue(np.abs(out[4, 4, :3] - np.rint(np.array([100, 150, 200]) * gain)).max() <= 1)   # the inside: the mask's own colour x the mean noise term, no tint added
        self.assertLessEqual(gain, 1.0)                     # never brighter than the mask (Gouache: the inside stays thin)

    def test_dropship_bake_is_mask_times_noise_plus_teal(self):
        import numpy as np
        from PIL import Image
        import convert_bitmaps as cbm
        mask = np.zeros((8, 8, 4), np.uint8)
        mask[..., :3] = (20, 160, 180)
        mask[..., 3] = 255                                  # alpha 1: the noise term is 1 (see test_the_muxed_noise_term)
        mask[0] = 0                                         # no mask: nothing, whatever the noise
        img = lambda a: Image.fromarray(a, "RGBA")   # noqa: E731
        out = np.asarray(cbm.shield_bake(img(mask), img(np.full((8, 8, 4), 128, np.uint8)), img(np.zeros((8, 8, 4), np.uint8)), cbm.SHIELD_BAKES[self.DROP])).astype(int)
        self.assertEqual(tuple(out[4, 4, :3]), (20, min(255, round(160 * 1.3294)), min(255, round(180 * 1.4235))))   # mask.rgb x (a_f + teal)
        self.assertEqual(tuple(out[0, 0]), (0, 0, 0, 255))  # black adds nothing
        self.assertEqual(out.shape, (8, 8, 4))

    def test_real_a50_bakes(self):
        import numpy as np
        import halotags as ht
        import convert_bitmaps as cbm
        try:
            m = ht.load_map("a50")
        except Exception as e:  # noqa: BLE001
            self.skipTest(f"a50 unavailable: {e!r}")
        tag = lambda p: [t for t in m.find("bitm") if t.path.lower() == p][0]   # noqa: E731
        f = lambda im: np.asarray(im.convert("RGBA")).astype(np.float64) / 255.0   # noqa: E731
        noise = f(cbm.decode(m, tag(cbm.SHIELD_NOISE).node["bitmap data"][0]))
        for path, mean_af, mean_rgb in ((self.GEN, 0.703, (42.8, 41.7, 77.5)), (self.DROP, 0.315, (0.9, 18.6, 32.6))):
            row = cbm.SHIELD_BAKES[path]
            src = cbm.decode(m, tag(path).node["bitmap data"][0])
            a_f = cbm.shield_noise_term(noise, f(cbm.decode(m, tag(row["offset"]).node["bitmap data"][0])), f(src), row["stage0"])
            self.assertAlmostEqual(float(a_f.mean()), mean_af, delta=0.01)       # measured 2026-11-10
            out = np.asarray(cbm.apply_shield_bake(m, src, row)).astype(np.float64)
            self.assertEqual(out.shape[:2], (src.size[1], src.size[0]))
            self.assertTrue((out[..., 3] == 255).all())
            self.assertTrue(np.abs(out[..., :3].reshape(-1, 3).mean(0) - np.array(mean_rgb)).max() < 1.0, path)
        arcs = np.asarray(cbm.apply_shield_bake(m, cbm.decode(m, tag(self.DROP).node["bitmap data"][0]), cbm.SHIELD_BAKES[self.DROP]))
        self.assertGreaterEqual(int(arcs[..., 2].max()), 250)                    # the arcs reach white-blue; today's mask stops at 187


@unittest.skipUnless(XISO, xiso_config.REASON)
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
            self.assertEqual(cbm.target_size(prison, 128, 128, "default", 256), (64, 0))   # the prison door's own mask: its own cap (64: F-PRISONDOOR-LOOK), not the noise's rule
            self.assertEqual(cbm.target_size("scenery\\c_field_generator\\bitmaps\\shield mask", 128, 128, "default", 256), (128, 0))   # #141 v2: the generator's baked mask keeps its 128 px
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
