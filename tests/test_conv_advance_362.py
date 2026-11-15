"""#362 (the skip census, 2026-11-14): ai_conversation_advance. OpenCE ai_communication.c:2711 ai_conversation_advance sets told_to_advance of the running conversation; a line
flagged wait_after_until_told_to_advance (:604, bit 3) holds after its line delay until then, with no timeout, and the hold clears the flag as it begins (:5488-5505: an advance
before it is lost). The port ran the next line at once ("Omitted staging"). Now the line holds on the scratch global TOLD_TEMP (a conversation no script advances holds on a
constant false), the advance sets it. a10 (INLINE_CONVERSATIONS, DEPARTURE: its conversations block their thread) keeps its lines running on. Real maps: a50 area4_initial
(dialog_area4_initial advances it if the area4 squad is not yet fighting), b40 ext_a_c (nothing advances it: its third line never plays, as OpenCE)."""
import sys
import types
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import campaign_maps  # noqa: E402
import convert_campaign as cc  # noqa: E402


def scripts(advance=True):
    nodes = [{"datum": 1, "flags": 0, "child": 2, "index_union": 0},
             {"datum": 2, "flags": 1, "text": "ai_conversation", "next": 3},
             {"datum": 3, "flags": 1, "data": 0, "next": cc.NONE}]
    if advance:
        nodes += [{"datum": 4, "flags": 0, "child": 5, "index_union": 0},
                  {"datum": 5, "flags": 1, "text": "ai_conversation_advance", "next": 6},
                  {"datum": 6, "flags": 1, "data": 0, "next": cc.NONE}]
    return {"nodes": nodes, "expressions": []}


INVENTORY = {"globals": [], "trigger volumes": [], "scripts": [], "ai conversations": [
    {"lines": [{"variant 1": {"tag_index": 10}, "line delay time": 0.0, "flags": cc.CONVERSATION_LINE_TOLD},
               {"variant 1": {"tag_index": 11}, "line delay time": 0.0, "flags": 0}]}]}


def module(inline=False):
    return types.SimpleNamespace(threads=lambda inventory, scripts: (), SKIPPED_STATICS={}, MOVIES=(), INLINE_CONVERSATIONS=inline)


class Told(unittest.TestCase):
    def compile(self, advance=True, inline=False):
        c = cc.Compiler(INVENTORY, scripts(advance), {10: 90, 11: 45}, module=module(inline))
        c.owner = "t"
        c.statement(1)
        if advance: c.statement(4)
        return c

    def test_the_line_holds_until_told(self):
        c = self.compile()
        ops = [r[0] for r in c.code]
        # begin, unable branch, line 1, its sound wait, clear the flag, hold, line 2, its sound wait, end; then the advance sets the flag
        self.assertEqual(ops, [cc.OPS[n] for n in ("event", "branch", "event", "wait", "set", "wait", "event", "wait", "event", "set")])
        clear, hold, told = c.code[4], c.code[5], c.code[9]
        self.assertEqual((clear[1], told[1]), (cc.TOLD_TEMP, cc.TOLD_TEMP))
        self.assertEqual((c.pred[clear[2]][2], c.pred[told[2]][2]), (0.0, 1.0))
        self.assertEqual((c.pred[hold[1]], hold[2], hold[4]), ([cc.PRED["global"], cc.TOLD_TEMP, 0.0], 1, -1.0))   # no timeout
        self.assertEqual([], [a for a in c.audit if a["operation"] == "ai_conversation_advance"])

    def test_with_no_advance_the_line_holds_for_good(self):
        c = self.compile(advance=False)
        hold = c.code[4]
        self.assertEqual(hold[0], cc.OPS["wait"])
        self.assertEqual((c.pred[hold[1]], hold[2], hold[4]), ([cc.PRED["const"], 0, 0.0], 1, -1.0))
        self.assertEqual({}, c.conv_told)

    def test_a10_inline_conversations_run_on(self):
        c = self.compile(inline=True)
        self.assertEqual([r[0] for r in c.code], [cc.OPS[n] for n in ("event", "branch", "event", "wait", "event", "wait", "event")])
        self.assertEqual(1, sum(1 for a in c.audit if a["operation"] == "ai_conversation_advance"))


class RealMaps(unittest.TestCase):
    def package(self, name):
        if not (ROOT / f"assets_build/{name}/campaign/inventory.json").is_file():
            self.skipTest(f"assets_build/{name} not built")
        report = {}
        cc.package(ROOT / f"assets_build/{name}", None, campaign_maps.load(name), dry_run=True, report=report)
        return report["compiler"]

    def test_a50_area4_initial_is_told(self):
        comp = self.package("a50")
        self.assertEqual({5: cc.TOLD_TEMP}, comp.conv_told)
        self.assertEqual(1, sum(1 for r in comp.code if r[0] == cc.OPS["set"] and r[1] == cc.TOLD_TEMP and comp.pred[r[2]][2] == 1.0))
        self.assertEqual(["mission_area5"], [a["script"] for a in comp.audit if a["operation"] == "ai_conversation_advance"])   # conversation 14: no line waits

    def test_b40_ext_a_c_holds(self):
        comp = self.package("b40")
        self.assertEqual({}, comp.conv_told)
        self.assertTrue(any(r[0] == cc.OPS["wait"] and comp.pred[r[1]] == [cc.PRED["const"], 0, 0.0] and r[2] == 1 and r[4] == -1 for r in comp.code))


if __name__ == "__main__":
    unittest.main()
