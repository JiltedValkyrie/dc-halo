"""F-MP-PLAYTRACE (#40; tools/assets/mp_playtrace.py): her play trace against the bot nav graph, on a synthetic graph and trace.
Graph: 0 (0 0 0) <-> 1 (2 0 0) walk; 2 (4 0 0) on the floor but unlinked from 1; 3 (2 2 1.5) a ledge, 4 (6 0 -2) a pit, both unlinked. The trace walks 0 -> 1 (a link:
nothing), 1 -> 2 and back (WALK x2), jumps 1 -> 3 (JUMP), respawns, falls 2 -> 4 (DROP), then a teleporter-length move to (40 0 0) (no pair; a coverage gap).
Run: python -m unittest tests.test_mp_playtrace"""
import math
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import mp_playtrace as pt  # noqa: E402
import mp_nav_bake as nb  # noqa: E402

NODES = [(0.0, 0.0, 0.0), (2.0, 0.0, 0.0), (4.0, 0.0, 0.0), (2.0, 2.0, 1.5), (6.0, 0.0, -2.0)]
OUT = [[(1, nb.LINK_WALK, 2.0)], [(0, nb.LINK_WALK, 2.0)], [], [], []]


class Wall:
    """A wall on the plane x = 1.0: a ray that crosses it is blocked."""
    def ray_clear(self, a, b):
        return (a[0] < 1.0) == (b[0] < 1.0)


def trace():
    S = pt.encode_sample
    lines = [S(0, (0, 0, 0), 0.0, 0.0, 0, 1), S(7, (2, 0, 0), 0.0, 0.0, 0, 1), S(14, (4, 0, 0), 0.0, 0.0, 0, 1), S(21, (2, 0, 0), 3.14, 0.0, 0, 1),
             S(28, (2, 0, 0), 1.57, 0.2, 0, 1), pt.encode_event(30, "J"), S(35, (2, 2, 1.5), 1.57, 0.0, 0x10, 1),
             pt.encode_event(40, "S"), S(42, (4, 0, 0), 0.0, 0.0, 0, 1), S(49, (5.5, 0, -1.8), 0.0, -0.3, 0, 0),
             S(56, (40, 0, 0), 0.0, 0.0, 0, 1),
             "BOT stuck 3 at 4.2,0.1,0.0 blocked: state 2 target -1 route 0/0 goal node 7 item -1 plan_failed 0 follow -1 persona 2, 1 recoveries",
             "unrelated serial row"]
    return pt.parse(lines)


class PlayTrace(unittest.TestCase):
    def test_row_round_trip(self):
        line = pt.encode_sample(0x1234, (-12.5, 300.25, -0.0625), 3.0, -0.5, 0xBEEF, 0)
        self.assertEqual(len(line) + 1, 36)   # the row size the in-game side costs, newline included
        (s,), ev, st = pt.parse(["junk " + line + " tail"])
        self.assertEqual(s[0], 0x1234)
        for got, want in zip(s[1], (-12.5, 300.25, -0.0625)):
            self.assertAlmostEqual(got, want, places=6)
        self.assertAlmostEqual(s[2], 3.0, delta=2.0 * math.pi / 256.0)
        self.assertAlmostEqual(s[3], -0.5, delta=pt.PITCH_STEP)
        self.assertEqual((s[4], s[5], ev, st), (0xBEEF, False, [], []))

    def test_tick_wrap(self):
        samples, events, _ = pt.parse([pt.encode_sample(0xFFFE, (0, 0, 0), 0, 0, 0, 1), pt.encode_event(0xFFFF, "F"), pt.encode_sample(5, (0, 0, 0), 0, 0, 0, 1)])
        self.assertEqual([s[0] for s in samples], [0xFFFE, 0x10005])
        self.assertEqual(events, [(0xFFFF, "F")])

    def test_node_is_the_one_a_bot_plans_from(self):
        nodes = [(0.0, 0.0, 0.0), (1.4, 0.0, 0.0)]
        p = (0.8, 0.0, 0.0)   # nearer node 1, but the wall at x 1.0 stands between
        self.assertEqual(pt.node_of(nodes, None, p), 1)
        self.assertEqual(pt.node_of(nodes, Wall(), p), 0)
        self.assertEqual(pt.node_of(nodes, Wall(), (1.4, 0.0, 0.0)), 1)   # on the node: no ray
        self.assertEqual(pt.node_of([], Wall(), p), -1)

    def test_candidates_by_kind(self):
        samples, events, stuck = trace()
        r = pt.analyse(NODES, OUT, None, samples, events, stuck)
        self.assertEqual(r["candidates"], {(1, 2, "WALK"): 1, (2, 1, "WALK"): 1, (1, 3, "JUMP"): 1, (2, 4, "DROP"): 1})
        self.assertEqual(r["pairs"], 5)   # 0->1 (linked), 1->2, 2->1, 1->3, 2->4; the respawn and the 35 wu move make none
        self.assertEqual(r["gaps"], {(40, 0, 0): 1})
        self.assertEqual(r["stuck_near"], {(1, 2, "WALK"): [3], (2, 1, "WALK"): [3], (1, 3, "JUMP"): [3], (2, 4, "DROP"): [3]})   # bot 3 at 4.2 0.1: node 1 and 2 within 3 wu

    def test_a_route_the_graph_has_is_no_candidate(self):
        out = [list(r) for r in OUT]
        out[1].append((2, nb.LINK_WALK, 2.0)); out[2].append((1, nb.LINK_WALK, 2.0))
        samples, events, _ = trace()
        r = pt.analyse(NODES, out, None, samples, events)
        self.assertNotIn((1, 2, "WALK"), r["candidates"])
        self.assertNotIn((2, 1, "WALK"), r["candidates"])
        out[1] = [(0, nb.LINK_WALK, 2.0), (4, nb.LINK_WALK, 2.0)]; out[4] = [(2, nb.LINK_WALK, 2.0)]   # 1 -> 2 only by a 4 wu detour of a 2 wu step: within DETOUR
        out[2] = []
        r = pt.analyse(NODES, out, None, samples, events)
        self.assertNotIn((1, 2, "WALK"), r["candidates"])

    def test_table(self):
        samples, events, stuck = trace()
        text = pt.table("synthetic", NODES, pt.analyse(NODES, OUT, None, samples, events, stuck))
        self.assertTrue(text.startswith("synthetic: 5 nodes, 5 node-to-node moves, candidates WALK 2 DROP 1 JUMP 1 (4 distinct), coverage gaps 1 cells (1 samples)"))
        self.assertIn("  JUMP x1   node 1 (2.0 0.0 0.0) -> 3 (2.0 2.0 1.5)", text)
        self.assertIn("  DROP x1   node 2 (4.0 0.0 0.0) -> 4 (6.0 0.0 -2.0)  bots stuck near: 3", text)
        self.assertIn("  GAP  x1   at (40 0 0)", text)

    def test_real_graph_walk_along_links(self):
        """A trace that walks an existing route of a baked graph (putput) finds nothing: the tool does not invent links."""
        try:
            _dcc, _game, nav = nb.map_paths("putput")
        except (FileNotFoundError, OSError, StopIteration):
            self.skipTest("built putput assets missing")
        if not Path(nav).exists():
            self.skipTest("built putput assets missing")
        nodes, out = nb.unpack(Path(nav).read_bytes())
        n, seen, lines = 0, {0}, []
        for k in range(40):   # a walk along WALK links, one node a sample
            lines.append(pt.encode_sample(k * 7, nodes[n], 0.0, 0.0, 0, 1))
            nxt = [to for to, kind, _ in out[n] if kind == nb.LINK_WALK and to not in seen]
            if not nxt:
                break
            n = nxt[0]; seen.add(n)
        samples, events, _ = pt.parse(lines)
        r = pt.analyse(nodes, out, None, samples, events)
        self.assertGreater(r["pairs"], 5)
        self.assertEqual(r["candidates"], {})
        self.assertEqual(r["gaps"], {})


if __name__ == "__main__":
    unittest.main()
