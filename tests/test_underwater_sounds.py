"""The listener's plunge / surface one-shots (OpenCE sound_manager.c :3840-3905, matg sounds[0] enter_water / sounds[1] exit_water): wiring pins."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


class Underwater(unittest.TestCase):
    def test_the_tags_are_found_by_name_and_preloaded(self):
        bs = chr(92) * 2   # the C source spells a backslash twice
        self.assertIn('"sound' + bs + 'sfx' + bs + 'impulse' + bs + 'coolant' + bs + 'enter_water"', LEVEL)
        self.assertIn('"sound' + bs + 'sfx' + bs + 'impulse' + bs + 'coolant' + bs + 'exit_water"', LEVEL)
        self.assertIn("if (water_snd[k] != WPN_NONE) preload_sound(water_snd[k]);", LEVEL)

    def test_the_edge_plays_the_matching_sound(self):
        self.assertIn("if (listener_wet >= 0 && wet != listener_wet && water_snd[wet ? 0 : 1] != WPN_NONE) sfx_play(water_snd[wet ? 0 : 1], 255, 128);", LEVEL)
        self.assertIn("listener_water_frame();", LEVEL)


if __name__ == "__main__":
    unittest.main()
