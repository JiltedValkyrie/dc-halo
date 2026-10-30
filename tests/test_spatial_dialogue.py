"""Squad conversation lines come from their speaker (OpenCE ai_communication.c ~5360-5445, unit_dialogue.c:1032, sound_classes.c class 46 scripted_dialog_other 3..20 wu)."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_campaign as cc  # noqa: E402

LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
CONVERT = (ROOT / "tools" / "assets" / "convert_campaign.py").read_text(encoding="utf-8", errors="replace")


class SpatialDialogue(unittest.TestCase):
    def test_lines_carry_their_speaker(self):
        for m in ("a10", "a30", "b30"):
            path = ROOT / f"assets_build/{m}/campaign/{m}.dccp"
            if not path.exists(): self.skipTest("package not built")
            ins = cc.read_package(path)["instructions"]
            ev = [i for i in ins if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["dialogue"]]
            speakers = [i for i in ev if i[3] & 0x10000]
            self.assertTrue(speakers, m)
            for i in speakers:
                self.assertLess((i[3] >> 8) & 255, 256)

    def test_the_level_plays_at_the_speaker_and_stops_with_it(self):
        self.assertIn("dialogue_play_at(voice_queue[slot].tag,voice_queue[slot].volume,speaker,3.0f,20.0f)", LEVEL)
        self.assertIn("if(!campaign_spawn_alive(&campaign,voice_speaker)) { dialogue_stop();voice_read++;voice_started=0;voice_speaker=0xFFFFFFFFu; }", LEVEL)
        self.assertIn("dialogue_spatial_update(cam,fwd,right,actor_voice_head,NULL);", LEVEL)

    def test_the_compiler_emits_the_speaker(self):
        self.assertIn("speaker=(0x10000 | conversation_index << 8 | participant)", CONVERT)


if __name__ == "__main__":
    unittest.main()
