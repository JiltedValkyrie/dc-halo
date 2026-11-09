"""F-C10-X50: control_infection's ai_place rows as baked scene actors: 24 forms of control_room_f (8 per place) and 10 of back_r / back_l (6 + 4), real starts, no gameplay actors, other maps untouched."""
import sys
import types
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

    def test_c10_back_places(self):
        """The 4th and 5th ai_place of the script (back_r, back_l): a third of OpenCE's 18 and 12 forms, their own squads' starts, no start twice, the encounter's squads."""
        options = campaign_maps.load("c10").CINEMATIC_BAKED_PLACES["x50"]
        back = options["back"]
        self.assertEqual(["back_r", "back_l"], [name for name, _ in back])
        self.assertEqual([6, 4], [len(starts) for _, starts in back])
        for _, starts in back:
            self.assertEqual(len(starts), len(set(starts)))
            self.assertTrue(all(0 <= s < 32 for s in starts))   # 32 starting locations each, one command list (forward_3s), one facing

    def test_run_only_list(self):
        """forward_3s is one move immediate (OpenCE ai/action_obey.c:1959: a direct movement, pause_timer = parameter1 s, the actor's facing); the walk key splits by facing only for such a list."""
        import build_cinematics as bc
        stub = types.SimpleNamespace(inventory={"command lists": [{"commands": [{"atom type": "move immediate", "atom modifier": 0, "parameter1": 15.0}]},
                                                                  {"commands": [{"atom type": "move immediate"}, {"atom type": "move in direction"}]}, {"commands": []}]})
        self.assertTrue(bc.Compiler.command_list_run_only(stub, 0))
        self.assertFalse(bc.Compiler.command_list_run_only(stub, 1))   # a route with a point: the run before / after it is not baked
        self.assertFalse(bc.Compiler.command_list_run_only(stub, 2))
        self.assertFalse(bc.Compiler.command_list_run_only(stub, 9))
        source = (ROOT / "tools/assets/build_cinematics.py").read_text(encoding="utf-8")
        self.assertIn("walk_key = (number, round(location[\"facing\"], 3)) if self.command_list_run_only(number) else number", source)

    def test_c10_wakes(self):
        self.assertEqual(("door_open", "the_horror", "control_infection", "extraction_music"), campaign_maps.load("c10").CINEMATIC_WAKE_INLINE)   # extraction_music: F-CINE-MUSIC-WAKE

    def test_other_maps_have_none(self):
        for name in ("a10", "a30", "a50", "b30", "b40", "c20", "c40", "d40"):   # d20: the outro's outro_cov elites (#148, tests/test_d20_outro_148.py)
            self.assertFalse(hasattr(campaign_maps.load(name), "CINEMATIC_BAKED_PLACES"), name)

    def test_paths_fit(self):
        source = (ROOT / "tools/assets/build_cinematics.py").read_text(encoding="utf-8")
        self.assertIn("MAX_PATHS = 64", source)
        self.assertIn("if walk_key not in self.baked_walks:", source)   # one path per list (and per facing for forward_3s): 54 + 7 + 2 = 63 of 64


if __name__ == "__main__":
    unittest.main()
