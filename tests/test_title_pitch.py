"""F-TITLE-PITCH: the title / main menu camera looks up TITLE_PITCH degrees (her ask, Gouache GOOD 2026-11-03). Build key only, no player setting."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class TitlePitch(unittest.TestCase):
    def test_build_key_default_seven_and_scene_only(self):
        make = (ROOT / "Makefile").read_text(encoding="utf-8")
        self.assertIn("TITLE_PITCH ?= 7", make)
        self.assertIn("build/scene.o: EXTRA_CFLAGS += -DTITLE_PITCH_DEG=$(TITLE_PITCH)", make)
        self.assertEqual(len(re.findall(r"-DTITLE_PITCH_DEG=", make)), 1)   # one object reads it

    def test_offset_after_the_observer_and_off_compiles_out(self):
        src = (ROOT / "src" / "scene.c").read_text(encoding="utf-8")
        body = src[src.index("static void update_camera(uint64_t now) {"):]
        body = body[:body.index("\n}") + 2]
        # after the observer's result: its commands and easing stay OpenCE's, only the view turns
        self.assertLess(body.index("cam_obs_angles(f,u,&current[3],&current[4],&current[5]);"), body.index("#if TITLE_PITCH_DEG"))
        self.assertIn("current[4]+=(float)TITLE_PITCH_DEG*(3.14159265f/180.0f);", body)
        self.assertNotIn("TITLE_PITCH", src[:src.index("static cam_observer_t title_obs;")])   # no menu / video option reads it
        for f in ("menu.c", "menu_draw.c", "settings.c"):
            self.assertNotIn("TITLE_PITCH", (ROOT / "src" / f).read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
