"""F-TORCH-BUMP-ROLLOUT (her GO 2026-11-21): a10 and d40 join b40 in the live torch bump, the player's muzzle light lights the relief too. a10's monitors screen (F78 / F82) stays out."""
import os
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import torch_bump  # noqa: E402

LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
BS = chr(92)
MONITORS = BS.join(["levels", "a10", "bitmaps", "monitors bump"])


def block(text, start, end):
    a = text.index(start)
    return text[a:text.index(end, a)]


class Bake(unittest.TestCase):
    def setUp(self):
        self.old = os.environ.pop("DCE_TORCH_BUMP", None)

    def tearDown(self):
        os.environ.pop("DCE_TORCH_BUMP", None)
        if self.old is not None:
            os.environ["DCE_TORCH_BUMP"] = self.old

    def test_maps_and_budget(self):
        self.assertEqual({"a10", "a30", "a50", "b30", "b40", "c10", "c20", "d20", "d40"}, set(torch_bump.MAPS))
        kb = {m: sum({128: 32, 64: 8}[s] for s in v.values()) for m, v in torch_bump.MAPS.items()}
        self.assertEqual({"a10": 128, "a30": 16, "a50": 16, "b30": 16, "b40": 176, "c10": 16, "c20": 16, "d20": 16, "d40": 88}, kb)   # 16-bit normal map texels, no mips: 32 KB at 128, 8 KB at 64 (what the old pass uploaded; F-TORCH-C bakes grey maps from them instead: 20 KB a material, 32 KB on b40)
        for m, v in torch_bump.MAPS.items():
            self.assertTrue(all(k == k.lower() for k in v), m)   # side() compares lower case

    def test_monitors_screen_is_never_listed(self):
        for m, v in torch_bump.MAPS.items():
            self.assertNotIn(MONITORS, v)
        self.assertTrue(torch_bump.frozen("a10", MONITORS))
        self.assertTrue(torch_bump.frozen("a10", MONITORS.upper()))
        self.assertFalse(torch_bump.frozen("d40", MONITORS))
        self.assertFalse(torch_bump.frozen("a10", BS.join(["levels", "a10", "bitmaps", "steel bump"])))

    def test_modes_per_map(self):
        os.environ["DCE_TORCH_BUMP"] = "1"
        for m in torch_bump.MAPS:   # F-RELIEF-BAKE-B21 (her order 2026-11-22, reverses 2026-11-21): the base keeps the relief baked from the SAME normal map, the live one lights on top
            self.assertEqual("layers", torch_bump.mode(m), m)
            self.assertTrue(torch_bump.keeps_relief(m), m)
        self.assertEqual({m: "layers" for m in torch_bump.MAPS}, torch_bump.MODES)
        self.assertEqual("1", torch_bump.mode("c40"))   # a map out of MODES is a clean base map again (and not listed: side() answers None)
        os.environ["DCE_TORCH_BUMP"] = "layers"
        self.assertEqual("layers", torch_bump.mode("b40"))   # the old forcing switch still wins everywhere
        os.environ.pop("DCE_TORCH_BUMP")
        self.assertEqual("0", torch_bump.mode("a10"))
        self.assertFalse(torch_bump.listed("a10"))

    def test_sides(self):
        os.environ["DCE_TORCH_BUMP"] = "1"
        steel = BS.join(["levels", "a10", "bitmaps", "steel bump"])
        self.assertEqual(128, torch_bump.side("a10", steel))
        self.assertEqual(128, torch_bump.side("d40", steel))
        self.assertEqual(64, torch_bump.side("d40", BS.join(["levels", "d40", "bitmaps", "large lt steel_bump"])))
        self.assertIsNone(torch_bump.side("a10", MONITORS))
        self.assertIsNone(torch_bump.side("b30", steel))

    def test_converters_pass_the_map(self):
        cb = (ROOT / "tools" / "assets" / "convert_bitmaps.py").read_text(encoding="utf-8")
        cs = (ROOT / "tools" / "assets" / "convert_bsp.py").read_text(encoding="utf-8")
        self.assertIn("not torch_bump.keeps_relief(MAP_ID)]", cb)
        self.assertIn("and not torch_bump.frozen(TORCH_MAP, bump.tag.path):", cs)


class Rollout2(unittest.TestCase):
    """F-TORCH-BUMP-ROLLOUT 2 (Lead's plan OK 2026-11-22): c20, a50 and d20 join; data only (MAPS, torch_bump_listed), 64 px normal maps (8 KB each)."""

    def pairs(self):
        import json
        table = json.loads((ROOT / "tools" / "assets" / "metal_relief.json").read_text(encoding="utf-8"))
        return {**table["pairs"], **table["campaign_pairs"]}   # F-RELIEF-BAKE-B21: the campaign maps bake both

    def test_listed_normal_maps_are_64_px(self):
        for m in ("c20", "a50", "d20"):
            self.assertTrue(all(s == 64 for s in torch_bump.MAPS[m].values()), m)   # the shipped side: no disc change, 8 KB VRAM each
        self.assertEqual(torch_bump.MAPS["a50"], torch_bump.MAPS["d20"])   # d20 draws the a50 Covenant pictures under its own tags

    def test_map_ids_match_map_c(self):
        h = (ROOT / "src" / "map.h").read_text(encoding="utf-8")
        c = (ROOT / "src" / "map.c").read_text(encoding="utf-8")
        ids = [line.split('"')[1] for line in c.splitlines() if line.startswith('    { "') and line.count('"') >= 4]
        for name in ("A10", "A50", "B40", "C20", "D20", "D40"):
            m = [l for l in h.splitlines() if l.startswith("#define MAP_" + name + " ")]
            self.assertEqual(1, len(m), name)
            self.assertEqual(name.lower(), ids[int(m[0].split()[2])], name)

    def test_relief_bases(self):
        """The bases the live normal map lights, and that keep the relief baked from the same normal map (F-RELIEF-BAKE-B21; they were the clean bases of 2026-11-21): a pair of metal_relief.json whose bump is listed for the map."""
        def clean(m, own):   # `own`: the map's own picture folder; the b30 and test pairs are checked on the dry-run bake (the map must hold both tags)
            return sorted(b for b, bump in self.pairs().items() if torch_bump.MAPS[m].get(bump.lower()) and b.startswith(BS.join(["levels", own, ""])))
        self.assertEqual([BS.join(["levels", "c20", "bitmaps", "metal flat generic-copper"])], clean("c20", "c20"))
        a50 = [BS.join(["levels", "a50", "bitmaps", n]) for n in ("covenant circuits", "covenant cor floor", "covenant metal generic", "covenant plate floor")]
        self.assertEqual(a50, clean("a50", "a50"))
        self.assertEqual(a50, clean("d20", "a50"))   # the table is keyed by path: d20 holds the a50 pictures


class Rollout3B30(unittest.TestCase):
    """F-TORCH-BUMP-ROLLOUT 3 (b30; Lead's GO 2026-11-22): data only, 64 px normal maps (8 KB each, 32 KB). Multiplayer is never listed (her answer 2026-11-22)."""

    def test_b30_listed_at_64_px(self):
        self.assertEqual(2, len(torch_bump.MAPS["b30"]))   # F-TORCH-C: the two the C list lights (the clean base only where C lights it)
        self.assertTrue(all(s == 64 for s in torch_bump.MAPS["b30"].values()))

    def test_b30_clean_bases(self):
        """The bases the table pairs with a listed normal map (the map holds only the ones it has; the dry-run bake names them)."""
        import json
        table = json.loads((ROOT / "tools" / "assets" / "metal_relief.json").read_text(encoding="utf-8"))
        pairs = {**table["pairs"], **table["campaign_pairs"]}   # F-RELIEF-BAKE-B21: the campaign maps bake both
        got = sorted(b.split(BS)[-1] for b, bump in pairs.items() if torch_bump.MAPS["b30"].get(bump.lower()) and b.startswith(BS.join(["levels", "b30", ""])))
        self.assertEqual(["metal panels generator", "metal strips narrow"], got)   # wide and wide 1 have their baked relief too, but their normal maps are not lit by C

    def test_b30_map_id_matches_map_c(self):
        h = (ROOT / "src" / "map.h").read_text(encoding="utf-8")
        c = (ROOT / "src" / "map.c").read_text(encoding="utf-8")
        ids = [line.split('"')[1] for line in c.splitlines() if line.startswith('    { "') and line.count('"') >= 4]
        row = [l for l in h.splitlines() if l.startswith("#define MAP_B30 ")]
        self.assertEqual(1, len(row))
        self.assertEqual("b30", ids[int(row[0].split()[2])])

    def test_no_multiplayer_map_is_listed(self):
        c = (ROOT / "src" / "map.c").read_text(encoding="utf-8")
        campaign = [line.split('"')[1] for line in c.splitlines() if line.startswith('    { "') and line.count('"') >= 4]
        self.assertEqual([], sorted(set(torch_bump.MAPS) - set(campaign)))   # the campaign maps of map.c only


class Rollout3C10(unittest.TestCase):
    """F-TORCH-BUMP-ROLLOUT 3 (c10; Lead's GO 2026-11-22): data only, 64 px normal maps (8 KB each, 24 KB). Multiplayer is never listed (her answer 2026-11-22)."""

    def test_c10_listed_at_64_px(self):
        self.assertEqual(2, len(torch_bump.MAPS["c10"]))
        self.assertTrue(all(s == 64 for s in torch_bump.MAPS["c10"].values()))

    def test_c10_clean_bases(self):
        """The bases the table pairs with a listed normal map (the map holds only the ones it has; the dry-run bake names them)."""
        import json
        table = json.loads((ROOT / "tools" / "assets" / "metal_relief.json").read_text(encoding="utf-8"))
        pairs = {**table["pairs"], **table["campaign_pairs"]}   # F-RELIEF-BAKE-B21: the campaign maps bake both
        got = sorted(b.split(BS)[-1] for b, bump in pairs.items() if torch_bump.MAPS["c10"].get(bump.lower()) and b.startswith(BS.join(["levels", "b30", ""])))
        self.assertEqual(sorted(["metal flat generic", "metal panels generic ext clean", "metal strips narrow"]), got)

    def test_c10_map_id_matches_map_c(self):
        h = (ROOT / "src" / "map.h").read_text(encoding="utf-8")
        c = (ROOT / "src" / "map.c").read_text(encoding="utf-8")
        ids = [line.split('"')[1] for line in c.splitlines() if line.startswith('    { "') and line.count('"') >= 4]
        row = [l for l in h.splitlines() if l.startswith("#define MAP_C10 ")]
        self.assertEqual(1, len(row))
        self.assertEqual("c10", ids[int(row[0].split()[2])])

    def test_no_multiplayer_map_is_listed(self):
        c = (ROOT / "src" / "map.c").read_text(encoding="utf-8")
        campaign = [line.split('"')[1] for line in c.splitlines() if line.startswith('    { "') and line.count('"') >= 4]
        self.assertEqual([], sorted(set(torch_bump.MAPS) - set(campaign)))   # the campaign maps of map.c only


class Rollout3A30(unittest.TestCase):
    """F-TORCH-BUMP-ROLLOUT 3 (a30; Lead's GO 2026-11-22): data only, 64 px normal maps (8 KB each, 16 KB). Multiplayer is never listed (her answer 2026-11-22)."""

    def test_a30_listed_at_64_px(self):
        self.assertEqual(2, len(torch_bump.MAPS["a30"]))
        self.assertTrue(all(s == 64 for s in torch_bump.MAPS["a30"].values()))

    def test_a30_clean_bases(self):
        """The bases the table pairs with a listed normal map (the map holds only the ones it has; the dry-run bake names them)."""
        import json
        table = json.loads((ROOT / "tools" / "assets" / "metal_relief.json").read_text(encoding="utf-8"))
        pairs = {**table["pairs"], **table["campaign_pairs"]}   # F-RELIEF-BAKE-B21: the campaign maps bake both
        got = sorted(b.split(BS)[-1] for b, bump in pairs.items() if torch_bump.MAPS["a30"].get(bump.lower()) and b.startswith(BS.join(["levels", "b30", ""])))
        self.assertEqual(sorted(["metal plate floor", "metal plate floor ext", "metal strips narrow"]), got)

    def test_a30_map_id_matches_map_c(self):
        h = (ROOT / "src" / "map.h").read_text(encoding="utf-8")
        c = (ROOT / "src" / "map.c").read_text(encoding="utf-8")
        ids = [line.split('"')[1] for line in c.splitlines() if line.startswith('    { "') and line.count('"') >= 4]
        row = [l for l in h.splitlines() if l.startswith("#define MAP_A30 ")]
        self.assertEqual(1, len(row))
        self.assertEqual("a30", ids[int(row[0].split()[2])])

    def test_no_multiplayer_map_is_listed(self):
        c = (ROOT / "src" / "map.c").read_text(encoding="utf-8")
        campaign = [line.split('"')[1] for line in c.splitlines() if line.startswith('    { "') and line.count('"') >= 4]
        self.assertEqual([], sorted(set(torch_bump.MAPS) - set(campaign)))   # the campaign maps of map.c only


class Runtime(unittest.TestCase):
    def test_listed_maps_gate_all_three_spots(self):
        self.assertIn("static int torch_bump_listed(unsigned map) { return map == MAP_A10 || map == MAP_A30 || map == MAP_A50 || map == MAP_B30 || map == MAP_B40 || map == MAP_C10 || map == MAP_C20 || map == MAP_D20 || map == MAP_D40; }", LEVEL)
        self.assertIn("torch_bump_map = torch_bump_listed(map_current()) && torch_normal;", LEVEL)
        self.assertNotIn("torch_bump_map = map_current() == MAP_B40", LEVEL)
        self.assertEqual(2, LEVEL.count("bump_far = shz_fmaxf(bump_far, NM_RANGE_WU + TORCH_BUMP_MUZZLE_PAD);"))   # the load and video_apply_options (NM_RANGE_WU = TORCH_BUMP_RANGE_WU outside the dev tier, F-NM-DEBUG-ROWS)

    def test_nav_walls_take_the_grey_terms_and_keep_their_own_distance(self):
        """F-TORCH-C (her 2026-11-22: "if the nav walls use bump then use bump, they are not screens"): the monitors senv layer is a wall like the others, on the grey terms; only its distance (the BUMP DISTANCE row) and its light (the eye, always) stay its own. Its glow (self illumination, F82) is another pass."""
        self.assertIn("const int a10_screen = bump_layer && map_current() == MAP_A10 && materials[i].shader == BUMP_SCREEN_SHADER;", LEVEL)
        self.assertIn("bump_screens |= a10_screen;", LEVEL)   # bump_far keeps the screen's distance in the loop's cut
        loop = block(LEVEL, "int torch_layer = 0, c_screen = 0;", "if (c_slot < 0 && is_bump && entries[material_detail_texture[c->material][l]].fmt != TEX_FMT_BUMP)")
        self.assertIn("torch_layer = 1;", loop)
        self.assertIn("c_screen = map_current() == MAP_A10 && materials[c->material].shader == BUMP_SCREEN_SHADER;", loop)
        self.assertIn("layer_far = c_screen ? bump_screen_far : torch_bump_reach;", loop)   # the screen keeps its own distance AND fade (detail_fade_for(layer_far)), 0 = off (Performance)
        self.assertLess(LEVEL.index("layer_far = c_screen ?"), LEVEL.index("d > layer_far * layer_far"))   # the one cut, after the per-layer far
        self.assertIn("if (torch_layer && (!torch_normal || (!c_screen && !torch_bump_lit()))) continue;", LEVEL)   # the torch gates the torch layers; the nav wall is lit by the eye whatever the torch does
        self.assertIn("if (torch_layer) { torch_bump_vertex = 1; detail_xf_chunk = NULL; }", LEVEL)

    def test_gunfire_is_the_players_muzzle_light_only(self):
        fn = block(LEVEL, "static void torch_muzzle_frame(void) {", "\n}\n")
        self.assertIn("if (!torch_bump_map || cinema_mode) return;", fn)   # off in a cutscene, off on a map without the pass
        self.assertIn("m->owner != -1", fn)   # the player's weapon; no enemy flash
        self.assertIn("gameplay.tick - m->tick > 1u", fn)   # lit on the shot's tick and the next (weapons.c:1054)
        self.assertIn("muzzle_light_def[m->kind].radius", fn)
        st = block(LEVEL, "static inline float torch_bump_strength(shz_vec3_t p) {", "\n}\n")
        self.assertIn("return shz_saturatef(s);", st)   # torch + muzzle cap at 1
        self.assertIn("torch_mz_w * shz_saturatef(1.0f - dd * torch_mz_inv_r2)", st)
        self.assertIn("torch_muzzle_frame();", LEVEL)

    def test_muzzle_reach_passes_the_loop_and_pool_cut(self):
        self.assertIn("shz_fmaxf(bump_far, torch_bump_reach) : bump_far;", LEVEL)   # the loop's cut: a sniper pool is not cut at the load's bump_far
        self.assertIn("f = shz_fmaxf(f, TORCH_BUMP_MUZZLE_MAX);", LEVEL)   # the keep-pool

    def test_everything_is_behind_torch_bump(self):
        # the default image (TORCH_BUMP 0) compiles none of it
        a = LEVEL.index("static int torch_bump_listed(")
        self.assertIn("#if TORCH_BUMP", LEVEL[LEVEL.rindex("#if TORCH_BUMP", 0, a):a])
        b = LEVEL.index("static void torch_muzzle_frame(void) {")
        seg = LEVEL[LEVEL.rindex("#if TORCH_BUMP\n", 0, b):b].split("\n")   # the last #if TORCH_BUMP is still open at the function (F-NM-DEBUG-ROWS puts a closed #if PVR_FX_LIVE block before it)
        opens = sum(1 for line in seg if line.startswith(("#if ", "#ifdef", "#ifndef")))
        self.assertEqual(1, opens - sum(1 for line in seg if line.startswith("#endif")))


if __name__ == "__main__":
    unittest.main()
