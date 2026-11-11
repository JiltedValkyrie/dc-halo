"""FRAME RATE and the locked model viewer (user 2026-10-22): the pacing logic (tests/frame_pace_test.c), the row, the saved bit, and the wiring of the two waits."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def text(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


class Pacing(unittest.TestCase):
    def test_logic(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "fp.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"), "-I", str(ROOT / "third_party/sh4der-core/include"), "-I", str(ROOT / "third_party/sh4dow-dc/include"), str(ROOT / "tests/frame_pace_test.c"), str(ROOT / "src/frame_pace.c"),
                            "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout
        self.assertIn("frame_pace ok", out)


class Wiring(unittest.TestCase):
    def test_game_frame_waits_before_the_render_starts(self):
        level = text("src/level.c")
        self.assertIn("frame_interval = frame_pace_interval(video ? video->frame_rate : VIDEO_FPS_CAP30);", level)
        i = level.index("frame_pace_wait(frame_interval);")
        self.assertIn("pvr_scene_finish()", level[i:i + 260])

    def test_viewer_is_always_30(self):
        level = text("src/level.c")
        i = level.index("frame_pace_wait(FRAME_PACE_CAP30);")
        self.assertIn("pvr_scene_finish();", level[i:i + 160])
        self.assertIn("dt = frame_pace_dt(FRAME_PACE_CAP30, dt);", level)
        self.assertNotIn("frame_interval", level[i - 300:i + 100], "the viewer's wait does not read the FRAME RATE row")
        self.assertIn("v.frame_rate = VIDEO_FPS_CAP30;", text("src/gallery.h"))

    def test_row_and_bit(self):
        menu, settings = text("src/menu.c"), text("src/settings.c")
        self.assertIn("VROW_RESOLUTION, VROW_FRAME_RATE, VROW_ANTI_ALIASING, VROW_CAMPAIGN_FOV, VROW_HUD_MARGIN, VROW_HUD_SIZE, VROW_FILTER, VROW_DEFAULTS", menu)
        self.assertIn("pending.frame_rate = VIDEO_FPS_CAP30;", menu, "RESTORE DEFAULTS")
        self.assertNotIn("frame_rate", text("src/menu.c").split("video_presets[VIDEO_PRESETS]")[1].split("};")[0], "no preset sets it")
        self.assertIn("#define VERSION 43", settings)   # v38 the AGE byte (f2), after v37 Balanced (user 2026-10-22) and v35 the chest motion rows
        self.assertIn("(m->video.frame_rate != 0) << 7", settings)
        draw = text("src/menu_draw.c")
        for needle in ('"FRAME RATE"', '"30 CAP"', '"UNCAPPED"'):
            self.assertIn(needle, draw)

    def test_docs(self):
        controls, readme = text("docs/CONTROLS.md"), text("docs/GAME_GUIDE.md")
        for needle in ("main.c:2550-2556", "main.c:2790-2825", "TICKS_PER_SECOND", "no draw interpolation", "locked to 30 fps", "HALOCFG is version 43"):
            self.assertIn(needle, controls, needle)
        self.assertIn("Frame rate (DISPLAY)", readme)


if __name__ == "__main__":
    unittest.main()
