"""F-C10-X50: control_infection's ai_place rows as baked scene actors: 24 forms, 8 per place, real starts, no gameplay actors, other maps untouched."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import campaign_maps  # noqa: E402


class Places(unittest.TestCase):
    def test_c10_cap(self):
        options = campaign_maps.load("c10").CINEMATIC_BAKED_PLACES["x50"]
        waves = options["waves"]
        self.assertEqual([8, 8, 8], [len(w) for w in waves])
        forms = [s for w in waves for s in w]
        self.assertEqual(24, len(set(forms)))   # the cap, and no start twice
        self.assertTrue(all(0 <= s < 32 for s in forms))   # control_room_f's 32 starting locations
        self.assertEqual(("infection", "control_room_f"), (options["encounter"], options["squad"]))

    def test_c10_wakes(self):
        self.assertEqual(("door_open", "the_horror", "control_infection", "extraction_music"), campaign_maps.load("c10").CINEMATIC_WAKE_INLINE)   # extraction_music: F-CINE-MUSIC-WAKE

    def test_other_maps_have_none(self):
        for name in ("a10", "a30", "a50", "b30", "b40", "c20", "c40", "d20", "d40"):
            self.assertFalse(hasattr(campaign_maps.load(name), "CINEMATIC_BAKED_PLACES"), name)

    def test_paths_fit(self):
        source = (ROOT / "tools/assets/build_cinematics.py").read_text(encoding="utf-8")
        self.assertIn("MAX_PATHS = 64", source)
        self.assertIn("if number not in self.baked_walks:", source)   # one path per list: 54 + 7 of 64


if __name__ == "__main__":
    unittest.main()
