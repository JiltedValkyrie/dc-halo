"""hs ai_teleport_to_starting_location / _if_unsupported (OpenCE ai/ai_script.c:4102 ai_scripting_teleport_starting_location_private; a50's migration cleanups, b40 mission_b5).

The compiler emits AI_OP_TELEPORT_START (31; extra 1 = only a unit with no floor under it) and level.c puts the units of the reference on their spawn row's position and facing. Source rules
for the level half (level.c cannot be built on the host)."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8").replace("\r\n", "\n")


class TeleportStart(unittest.TestCase):
    def test_ops(self):
        import convert_campaign as cc
        self.assertEqual(31, cc.AI_OPS["ai_teleport_to_starting_location"])
        self.assertEqual(31, cc.AI_OPS["ai_teleport_to_starting_location_if_unsupported"])
        ai_h = (ROOT / "src/ai.h").read_text(encoding="utf-8")
        self.assertIn("AI_OP_TELEPORT_START,", ai_h)

    @unittest.skipUnless((ROOT / "assets_build/a50/campaign/inventory.json").exists(), "a50 not built")
    def test_a50_compiles_five_unsupported_calls(self):
        import campaign_maps
        import convert_campaign as cc
        report = {}
        cc.package(ROOT / "assets_build/a50", None, campaign_maps.load("a50"), dry_run=True, report=report)
        code = report["compiler"].code
        rows = [i for i in code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["ai"] and int(i[4]) == 31]
        self.assertEqual(5, len(rows))
        self.assertTrue(all(int(i[3]) == 1 for i in rows))   # extra 1: only_if_unsupported

    def test_level(self):
        body = LEVEL[LEVEL.index("static void ai_teleport_start_event("):]
        body = body[:body.index("\n}\n")]
        for needle in ("only_unsupported && ((a->ai_flags & GP_AI_SEATED) || !actor_in_air(i, a))", "campaign_spawn_matches(&campaign.spawns[a->id], ref)", "memcpy(a->pos, sp->pos"):
            self.assertIn(needle, body)
        self.assertIn("else if((int)e.value==AI_OP_TELEPORT_START) ai_teleport_start_event(e.arg,e.aux);", LEVEL)


if __name__ == "__main__":
    unittest.main()
