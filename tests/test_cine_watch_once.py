"""CINE WATCH rows print once a scene: src/level.c cinematic_models runs every frame, so clearing cine_watch_seen there printed about 7 rows, 1 KB of serial, a frame (b25 c40 log). Source pins; the fps needs a boot."""
from pathlib import Path
import unittest

LEVEL = (Path(__file__).resolve().parents[1] / "src/level.c").read_text(encoding="utf-8", errors="replace")


def body(signature):
    start = LEVEL.index(signature)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class CineWatchOnce(unittest.TestCase):
    def test_the_frame_path_does_not_clear(self):
        self.assertNotIn("cine_watch_seen", body("static int cinematic_models("))
        self.assertNotIn("cine_watch_seen", body("static void draw_models("))

    def test_cleared_once_at_the_scene_load(self):
        self.assertEqual(LEVEL.count("memset(cine_watch_seen"), 1)
        scene = body("static int play_campaign_scene(")
        at = scene.index("memset(cine_watch_seen")
        self.assertLess(scene.index("load_assets_chief2(bsp_name)"), at)
        self.assertLess(at, scene.index("preload_scene_models(scene,frame->bsp)"))


if __name__ == "__main__":
    unittest.main()
