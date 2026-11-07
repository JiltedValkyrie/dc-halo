"""c40 insertion timing (FEATURE_GAPS F33/F61, her c40 boot 2026-10-30: "the vortex wasn't even supposed to be showing yet").

`(sleep_until (= 2 (ai_command_list_status monitor)) 1)` waits for the monitor's list to reach status 2. OpenCE ai/action_obey.c:1759-1901: a look atom with a valid target and a duration
sets pause_timer = duration x 30 ticks and the list stays on it; ai_script.c:4354 answers 2 while the list waits at its `loop until told to advance` atom. The baked scene used to end a
look-only list at once (0 ticks): handoff's wait after monitor_inspect (look 2 + 2 + 1 s) was 0 instead of 150 - the 60 already passed = 90 ticks, so everything after it (chill_woman, the
vortex the Index hologram, revelation) ran 3 s early. build_cinematics.Compiler.command_list_look_ticks now adds the look time."""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
INVENTORY = ROOT / "assets_build/c40/campaign/inventory.json"
DOC = ROOT / "docs/cutscenes/c40_insertion.md"


class Stub:
    def __init__(self, inventory, exists):
        self.inventory, self.exists = inventory, exists


class LookTicks(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not INVENTORY.exists():
            raise unittest.SkipTest("c40 not built")
        import build_cinematics as bc
        cls.bc = bc
        cls.inventory = json.loads(INVENTORY.read_text(encoding="utf-8"))
        cls.names = {c["name"]: i for i, c in enumerate(cls.inventory["command lists"])}
        cls.stub = Stub(cls.inventory, {110, 112})   # chief, cortana

    def ticks(self, name):
        return self.bc.Compiler.command_list_look_ticks(self.stub, self.names[name])

    def test_look_lists(self):
        self.assertEqual(150, self.ticks("monitor_inspect"))   # look 2 s, look 2 s, look 1 s, loop until told to advance
        self.assertEqual(150, self.ticks("watch_core"))        # 2 + 1 + 2
        self.assertEqual(90, self.ticks("something_wrong"))    # 2 + 1
        self.assertEqual(30, self.ticks("look_at_chief"))      # one look object of 1 s then the loop
        self.assertEqual(30, self.ticks("look_at_cortana"))

    def test_a_missing_target_takes_no_time(self):
        stub = Stub(self.inventory, set())
        self.assertEqual(0, self.bc.Compiler.command_list_look_ticks(stub, self.names["look_at_chief"]))

    def test_lists_that_move_are_not_described(self):
        self.assertIsNone(self.ticks("monitor_escape"))   # a go to, then a script atom

    def test_doc_timeline(self):
        text = DOC.read_text(encoding="utf-8")
        self.assertIn("(sleep_until (= 2 (ai_command_list_status monitor)) 1)` | hs/hs.c:5785 | - | CONFIRMED | waits 90 ticks", text)   # handoff, after monitor_inspect
        self.assertIn("| chill_woman | `(object_create_anew index_holo)`", text)
        self.assertTrue(any(l.startswith("| 2796 |") and "object_create_anew index_holo" in l for l in text.splitlines()))   # was 2706


if __name__ == "__main__":
    unittest.main()
