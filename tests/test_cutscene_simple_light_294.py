"""#294 (her ask 2026-11-11, "for now"): a baked cutscene plays at OBJECT LIGHTING SIMPLE whatever the setting; gameplay keeps hers. Pins the wiring in level.c and the text."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8").replace("\r\n", "\n")


class CutsceneSimpleLight(unittest.TestCase):
    def test_mode_follows_the_setting_in_a_scene(self):
        """#440 (her 2026-11-18: gameplay and cutscenes in sync for every lighting value) ends #294's always-SIMPLE baked cutscene: no cinema_mode in the mode rule, weapon lights in scenes too."""
        level = read("src/level.c")
        self.assertIn("object_lighting_mode = lighting_held == VIDEO_LIGHTING_WEAPONS ? VIDEO_LIGHTING_LIGHTMAP : lighting_held;", level)
        self.assertIn("weapon_lights_mode = lighting_held == VIDEO_LIGHTING_WEAPONS;", level)
        self.assertIn("player_lighting_full = lighting_held >= VIDEO_LIGHTING_LIGHTS_FULL;", level)
        self.assertIn("        if (weapon_lights_mode) {   /* #437 ROOM + WEAPONS", level)
        self.assertNotIn("weapon_lights_mode && !cinematic_on", level)

    def test_scene_brackets_video_setup(self):
        level = read("src/level.c")
        scene = level[level.index("static int play_campaign_scene(unsigned scene,const video_t *video) {"):]
        scene = scene[:scene.index("\n}\n")]
        on = scene.index("cinema_mode=1;")
        self.assertLess(on, scene.index("video_setup(video);"))      # the scene's options are read with cinema_mode set
        self.assertIn("cinema_mode=0;camera_roll=0;", scene)         # the scene's end clears it: the next level start's video_setup (before load_assets) reads her setting
        self.assertIn("video_setup(video);   /* before load_assets", level)

    def test_in_level_cinematic_object_light(self):
        """The x20 extension (her question, Lead's order) is lifted by #318 (CINE_DYN_LIGHTS 1, her ask 2026-11-12): cutscene objects take the live lights, no turning gel."""
        level = read("src/level.c")
        self.assertIn("dyn_obj_lights = dyn_frame.count > 0 && (CINE_DYN_LIGHTS || !(live && cinematic_on && !cinema_mode));", level)
        self.assertIn("dyn_lights_on = live && dyn_frame.count > 0;", level)   # the walls keep their lights

    def test_text(self):
        self.assertIn("Cutscenes use Simple for the walls; at Full every character, vehicle and prop in them takes the two brightest live lights", read("docs/GAME_GUIDE.md"))   # #318; #311: at Simple (Performance) none
        self.assertIn("#294 (her ask 2026-11-11", read("docs/CONTROLS.md"))
        self.assertIn("F-CINE-SIMPLE-LIGHT-294 (#294)", read("docs/plans/FEATURE_GAPS.md"))


if __name__ == "__main__":
    unittest.main()
