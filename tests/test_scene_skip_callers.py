"""F-D20-BOOT: a scene is skippable only when OpenCE's script runs it inside a skip window, found through wrapper scripts (c20, d20: mission -> cinematic_intro -> cutscene_insertion)."""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools/assets"))
import campaign_maps
from cinematic_table import skip_window_scripts

MAPS = ("a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")   # a10 goes by its movies (MOVIES, tail rows), not this rule


def call(node, name, arguments=(), script=False):
    return {"node": node, "name": name, "arguments": list(arguments), "script_call": script}


class Walk(unittest.TestCase):
    def test_it_goes_through_a_wrapper(self):
        scripts = {"expressions": [
            {"category": "script", "name": "mission", "root": 1, "calls": [call(1, "begin", [2]), call(2, "if", [3, 4]), call(3, "cinematic_skip_start", (), True), call(4, "begin", [5]), call(5, "wrapper", (), True)]},
            {"category": "script", "name": "wrapper", "root": 6, "calls": [call(6, "begin", [7]), call(7, "scene", (), True)]},
            {"category": "script", "name": "scene", "root": 8, "calls": [call(8, "begin", [])]},
            {"category": "script", "name": "other", "root": 9, "calls": [call(9, "begin", [10]), call(10, "locked_scene", (), True)]},
        ]}
        found = skip_window_scripts(scripts)
        self.assertIn("scene", found)
        self.assertIn("wrapper", found)
        self.assertNotIn("locked_scene", found)
        self.assertNotIn("cinematic_skip_start", found)


class Rows(unittest.TestCase):
    def test_openings_of_c20_and_d20(self):
        for name in ("c20", "d20"):
            rows = {script: options for _, script, options in campaign_maps.cinematic_scenes(campaign_maps.load(name))}
            self.assertTrue(rows["cutscene_insertion"].get("skippable"), name)
            self.assertEqual(("cinematic_intro",), campaign_maps.load(name).SKIPPABLE_BODIES)

    def test_every_row_agrees_with_its_callers(self):
        for name in MAPS:
            path = ROOT / "assets_build" / name / "campaign/scripts.json"
            if not path.is_file():
                continue
            found = skip_window_scripts(json.loads(path.read_text(encoding="utf-8")))
            for _, script, options in campaign_maps.cinematic_scenes(campaign_maps.load(name)):
                self.assertEqual(script in found, bool(options.get("skippable")), name + " " + script)


if __name__ == "__main__":
    unittest.main()
