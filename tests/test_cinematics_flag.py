"""map.c map_has_cinematics must say yes exactly for the maps whose campaign_maps module has baked scenes (CINEMATIC_SCENES / MOVIES).
2026-10-29: a50's and b40's endings were baked or configured but the flag said 0, so the scene never played (her b10 boot: b40's control room scene silent)."""
import importlib
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
MAPS = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")   # src/map.c order


def flag(index):
    text = (ROOT / "src" / "map.c").read_text(encoding="utf-8")
    body = re.search(r"int map_has_cinematics\(unsigned map\) \{ return (.*?); \}", text).group(1)
    return bool(eval(body.replace("&&", " and ").replace("||", " or ").replace("MAP_COUNT", "10").replace("MAP_A10", "0"), {}, {"map": index}))


class CinematicsFlag(unittest.TestCase):
    def test_flag_matches_scenes(self):
        for i, name in enumerate(MAPS):
            mod = importlib.import_module("campaign_maps." + name)
            scenes = bool(getattr(mod, "CINEMATIC_SCENES", ()) or getattr(mod, "MOVIES", ()))
            self.assertEqual(flag(i), scenes, name)

    def test_b40_extraction_is_baked_and_skippable(self):
        mod = importlib.import_module("campaign_maps.b40")
        self.assertIn("cutscene_extraction", mod.SKIPPABLE_BODIES)
        name, script, opts = mod.CINEMATIC_SCENES[0]
        self.assertEqual((name, script, opts["bsp"], opts["skippable"], opts["movie_at"]), ("extraction", "cutscene_extraction", 2, True, "cinematic_start"))


class C20Extraction(unittest.TestCase):
    def test_extraction_plays_in_the_index_chamber_bsp(self):
        """#108: no switch_bsp in it, so OpenCE plays it in the player's last BSP, c20_4 (index 3)."""
        mod = importlib.import_module("campaign_maps.c20")
        rows = {name: (script, opts) for name, script, opts in mod.CINEMATIC_SCENES}
        self.assertEqual(rows["extraction"][1].get("bsp"), 3)
        self.assertNotIn("bsp", rows["insertion"][1])   # the insertion switches to bsp 0 itself (switch_bsp 0)


class B40Opening(unittest.TestCase):
    def test_scene_and_inline_wake(self):
        mod = importlib.import_module("campaign_maps.b40")
        rows = {name: (script, opts) for name, script, opts in mod.CINEMATIC_SCENES}
        script, opts = rows["insertion"]
        self.assertEqual((script, opts["bsp"], opts["movie_at"]), ("cutscene_insertion_a", 3, "cinematic_start"))
        self.assertFalse(opts.get("skippable", False))   # OpenCE calls it with no skip window
        self.assertIn("wake", opts["vm"])
        self.assertIn("pelican_up", mod.CINEMATIC_WAKE_INLINE)

    def test_head_start_is_the_scene_after_the_wake(self):
        """The ticks the scene runs after (wake pelican_up), summed from the script's own sleeps and the last camera_time (the last camera_set's ticks)."""
        import json
        path = ROOT / "assets_build" / "b40" / "campaign" / "events.json"
        if not path.exists():
            self.skipTest("no b40 events.json")
        rows = [e["review_expression"] for e in json.loads(path.read_text(encoding="utf-8")) if e["owner"] == "cutscene_insertion_a"]
        tick, wake, last_cam = 0, None, 0
        for x in rows:
            m = re.match(r"\(sleep (\d+)\)", x)
            if m: tick += int(m.group(1))
            c = re.match(r"\(camera_set \S+ (\d+)\)", x)
            if c: last_cam = int(c.group(1))
            if x == "(wake pelican_up)": wake = tick
            if x == "(sleep (camera_time))": tick += last_cam
        mod = importlib.import_module("campaign_maps.b40")
        self.assertEqual(mod.RECORDING_HEAD_START["pelican_up"], tick - wake)

    def test_runtime_plays_the_head_start(self):
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        # only after the path started (R4's VEH REC row sits between the play and the head start)
        self.assertRegex(level, r"else if \(vi >= 0\) \{\n\s*printf\(\"VEH REC [^\n]*\n\s*if \(head\) vehicle_record_head_start\(&vehicles, &vehicle_defs, vi, head\);")
        self.assertIn("((uint32_t)in->value&3u)>2u", (ROOT / "src" / "campaign.c").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
