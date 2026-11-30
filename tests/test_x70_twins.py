"""#151 (her b8, d40 x70: the Longsword is 128 px and casts no shadow; Lead GO A + B + D 2026-11-08): the cutscene twins (hero512 path) for the base maps of the x70
Longsword (vehicles\\fighterbomber\\fighterbomber) and the destroyed ring (scenery\\halo_destroyed\\halo_destroyed), d40 bake only, and the Longsword's feathered box shadow
(it is created as scenery, placement kind 0). The ground (d40_terrain BSP) stays 256. PARITYTEST images log the cutscene's lowest free VRAM per BSP."""
import json
import sys
import unittest

from test_depth_cues import LEVEL, ROOT, function

sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_bitmaps as cbm  # noqa: E402

BS = chr(92)
TWINS = {"vehicles@fighterbomber@bitmaps@fighterbomber": 512, "vehicles@fighterbomber@bitmaps@fb_cockpit": 512, "vehicles@fighterbomber@bitmaps@fb_bay": 512,
         "vehicles@fighterbomber@bitmaps@fb_computers": 256, "scenery@halo@bitmaps@halo outer ring": 512, "scenery@halo_destroyed@bitmaps@halo outer ring destroyed": 256}
TWINS = {k.replace("@", BS): v for k, v in TWINS.items()}


class BakeTests(unittest.TestCase):
    def test_d40_only(self):
        for path in TWINS:
            self.assertTrue(cbm.cine_twin_candidate(path, "d40"), path)
            self.assertFalse(cbm.hero512_candidate(path), path)   # not a character: the character rule is unchanged
            for other in ("a10", "a30", "b30", "c40", "d20", "boardingaction"):
                self.assertFalse(cbm.cine_twin_candidate(path, other), (path, other))
        no = ("vehicles@fighterbomber@bitmaps@fighterbomber-multi", "vehicles@fighterbomber@bitmaps@fb_monitor", "vehicles@fighterbomber@bitmaps@afterburners",
              "scenery@halo_destroyed@bitmaps@halo inner ring destroyed", "scenery@halo@bitmaps@halo outer ring multi", "levels@d40@bitmaps@d40_terrain")
        for path in no:
            self.assertFalse(cbm.cine_twin_candidate(path.replace("@", BS), "d40"), path)
        self.assertIn("if (hero512_candidate(t.path) or cine_twin_candidate(t.path)) and ents and ents[0] is not None:", (ROOT / "tools/assets/convert_bitmaps.py").read_text(encoding="utf-8"))

    def test_twin_sides_from_the_baked_sources(self):   # d40 bitmaps.json, when present: the source size gives the twin side; the gameplay entry stays 128
        j = ROOT / "assets_build" / "d40" / "bitmaps.json"
        if not j.exists():
            self.skipTest("no d40 bake")
        rows = {r["name"]: r for r in json.loads(j.read_text(encoding="utf-8"))}
        total = 0
        for path, side in TWINS.items():
            d = rows[path]["data"][0]
            self.assertEqual(cbm.hero512_twin_side(d["w"], d["h"]), side, path)
            self.assertLessEqual(d["side"], 128, path)
            total += 89430 if side == 512 else 23894
        self.assertEqual(total, 405508)   # 4 x 89,430 + 2 x 23,894: the bomber 292,184 B, the ring 113,324 B


class LevelTests(unittest.TestCase):
    def test_model_flags(self):
        flags = function("shadow_model_flags")
        self.assertIn('m->shadow_box = !strcmp(name, "vehicles@@fighterbomber@@fighterbomber");'.replace("@", BS), flags)
        self.assertIn('m->cine_twin = m->shadow_box || !strcmp(name, "scenery@@halo_destroyed@@halo_destroyed");'.replace("@", BS), flags)
        self.assertIn("m->shadow_box = m->cine_twin = m->shadow_flyer = m->shadow_vehicle = 0;", flags)   # cleared with the other flags on the first line

    def test_twins_ride_the_hero512_pool(self):
        plan = function("hero512_plan")
        self.assertIn("if (!(m->character || m->chief || m->cortana || m->cine_twin)) continue;", plan)
        self.assertIn("m->character ? 2u : m->shadow_box ? 3u : 4u", plan)   # after every character; the ring last, so a short pool drops it first
        self.assertIn("hero512_fits(&b, hero512_slot[i].bytes) && hero512_upload(i)", plan)   # a twin that does not fit stays on its 128 map: never an upload failure

    def test_longsword_box_shadow(self):
        self.assertIn("models[placements[placement].model].shadow_box", function("shadow_is_vehicle"))
        self.assertIn("m->character || m->shadow_box", function("shadow_caster"))
        self.assertIn("shadow_is_vehicle_placement(pl->vehicle, pl->kind) || m->shadow_box ||", LEVEL)

    def test_paritytest_vram_row(self):
        i = LEVEL.index("static uint32_t cine_vram_min_kb")
        self.assertEqual(LEVEL.rfind("#if SERIAL_VERBOSE", 0, i), LEVEL.rfind("#if", 0, i))   # compiled into PARITYTEST images only: a release level.o is unchanged by it
        scene = function("play_campaign_scene")
        self.assertEqual(scene.count("cine_vram_row(scene);"), 2)   # before a BSP switch's unload and at the scene's end
        self.assertIn("cine_vram_sample(bsp_name);", scene)
        self.assertIn('"CUTSCENE VRAM: scene %u %s min %lu KB free after lazy uploads, %u of %u twins', LEVEL)


if __name__ == "__main__":
    unittest.main()
