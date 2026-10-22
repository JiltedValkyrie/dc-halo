"""A baked cutscene names its BSP from the map's whole list (src/map.c map_scene_bsp_name): x10 opens on a10_space (7), which the gameplay list
map_bsp_name keeps out (a new a10 game fell back to the title with 'Cutscene 0 BSP 7 unknown', image c09c177)."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class SceneBspNames(unittest.TestCase):
    def test_play_campaign_scene_uses_the_scene_list(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        body = level[level.index("static int play_campaign_scene("):]
        body = body[:body.index("\n}\n")]
        self.assertIn("map_scene_bsp_name(frame->bsp)", body)
        self.assertNotRegex(body, r"\bmap_bsp_name\(")   # the gameplay list has no cutscene set

    def test_the_gameplay_list_still_hides_a10s_cutscene_sets(self):
        source = (ROOT / "src/map.c").read_text(encoding="utf-8")
        gameplay = source[source.index("const char *map_bsp_name("):]
        self.assertRegex(gameplay[:gameplay.index("\n}\n")], r"current == MAP_A10 && bsp >= 7\) return NULL")
        scene = source[source.index("const char *map_scene_bsp_name("):]
        self.assertNotIn("MAP_A10", scene[:scene.index("\n}\n")])


if __name__ == "__main__":
    unittest.main()
