"""#504: a multiplayer match never renders AA 2X (OPB overflow hang, b34/b39); campaign and FIREFIGHT keep the setting."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class MpAaOff504(unittest.TestCase):
    def test_video_live_forces_aa_off_in_match_only(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        live = level[level.index("static const video_t *video_live("):]
        live = live[:live.index("\n}\n")]
        self.assertIn("if (MP_FB_OFF()) dst->anti_aliasing = VIDEO_AA_OFF;", live)
        self.assertIn("#define MP_FB_OFF() 0", level)   # campaign image: no match, setting kept

    def test_docs_say_it(self):
        for doc in ("docs/GAME_GUIDE.md", "docs/CONTROLS.md"):
            self.assertIn("ANTI-ALIASING is not used in a multiplayer match", (ROOT / doc).read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
