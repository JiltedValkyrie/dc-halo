"""Nav audit 2026-11-09 (tools/assets/mp_nav_bake.py, mp_nav_verify.py): the bot graph counts the placed scenery as solid, drops dead ends, and has a verifier.
mpnav.bin was baked from the BSP collision alone: the placed trees, rocks and bases were invisible to it (<= 0.4% of nodes, <= 1.0% of links on the 13 maps), and a drop link into a
pit with no way out (the bloodgulch red base, 17 of 24 'BOT stuck' rows) made bots stuck. Synthetic data: no map needs to be built."""
import math
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import mp_nav_bake as nb  # noqa: E402
import mp_nav_verify as nv  # noqa: E402

LEAF, NONE = 0x80000000, 0xFFFFFFFF


def half_space_blob():
    """A DCCB part whose solid is the half space z < 0 (one plane (0, 0, 1) d 0: front = open leaf, back = solid)."""
    nodes = struct.pack("<III", 0, NONE, LEAF | 0)
    head = b"DCCB" + struct.pack("<III", 3, 1, 1)
    nodes += b"\0" * (-len(nodes) % 16)
    return head + nodes + struct.pack("<4f", 0.0, 0.0, 1.0, 0.0)


class Euler(unittest.TestCase):
    def test_world_to_model_is_the_transpose_of_euler_ce_rotation(self):
        """src/euler_ce.h: M = Rx(roll) Ry(-pitch) Rz(yaw), r = M, the world -> model rotation is rt = r^T."""
        import numpy as np
        for yaw, pitch, roll in ((0.0, 0.0, 0.0), (1.3, 0.0, 0.0), (2.36, 0.11, 0.10), (-0.7, -0.4, 0.9)):
            cy, sy, cp, sp, cr, sr = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch), math.cos(roll), math.sin(roll)
            rx = np.array([[1, 0, 0], [0, cr, -sr], [0, sr, cr]])
            ry = np.array([[cp, 0, -sp], [0, 1, 0], [sp, 0, cp]])   # Ry(-pitch)
            rz = np.array([[cy, -sy, 0], [sy, cy, 0], [0, 0, 1]])
            self.assertTrue(np.allclose(np.array(nb.world_to_model(yaw, pitch, roll)), (rx @ ry @ rz).T))

    def test_a_yaw_only_placement_turns_the_world_back(self):
        rt = nb.world_to_model(math.pi / 2, 0.0, 0.0)   # the model's forward (x) points along world y: world (0, 1, 0) is model (1, 0, 0)
        self.assertAlmostEqual(rt[0][1], 1.0, places=6)
        self.assertAlmostEqual(rt[1][0], -1.0, places=6)


class Scenery(unittest.TestCase):
    def setUp(self):
        tree = nb.PartTree(half_space_blob())
        ident = [[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0]]
        self.index = nb.SceneryIndex([((10.0, 0.0, 5.0), nb.world_to_model(0.0, 0.0, 0.0), 2.0, [(ident, tree)])])

    def test_inside_the_part_and_its_sphere_only(self):
        self.assertTrue(self.index.solid((10.0, 0.0, 4.0)))        # under the instance's z 5: the half space
        self.assertFalse(self.index.solid((10.0, 0.0, 6.0)))       # above
        self.assertFalse(self.index.solid((13.0, 0.0, 4.0)))       # outside the 2 wu sphere (the broad phase)
        self.assertFalse(self.index.solid((-50.0, 80.0, 0.0)))     # another 8 wu cell: no candidate at all

    def test_a_translation_of_the_part_moves_the_solid(self):
        tree = nb.PartTree(half_space_blob())
        up = [[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, -1.0]]          # node z = model z - 1: the surface sits 1 wu higher
        index = nb.SceneryIndex([((0.0, 0.0, 0.0), nb.world_to_model(0.0, 0.0, 0.0), 3.0, [(up, tree)])])
        self.assertTrue(index.solid((0.0, 0.0, 0.5)))
        self.assertFalse(index.solid((0.0, 0.0, 1.5)))


class Prune(unittest.TestCase):
    W, D = nb.LINK_WALK, nb.LINK_DROP

    def chain(self, n):
        """A main piece of n nodes in a row, walk links both ways."""
        nodes = [(float(i), 0.0, 0.0) for i in range(n)]
        out = [[(j, self.W, 1.0) for j in (i - 1, i + 1) if 0 <= j < n] for i in range(n)]
        return nodes, out

    def test_a_small_pit_and_what_only_leads_to_it_go_a_deck_stays(self):
        nodes, out = self.chain(30)
        nodes += [(5.0, 9.0, -1.0), (6.0, 9.0, -1.0), (7.0, 9.0, 1.0)]   # 30 a pit, 31 a feeder that only leads to the pit, 32 a deck that drops back to the main piece
        out[5].append((30, self.D, 1.0))
        out += [[], [(30, self.W, 1.0)], [(7, self.D, 1.0)]]
        new_nodes, new_out, removed = nb.prune_dead_ends(nodes, out)
        self.assertEqual(removed, 2)
        self.assertEqual(len(new_nodes), 31)
        self.assertEqual(new_nodes[-1], (7.0, 9.0, 1.0))             # the deck kept, renumbered
        self.assertEqual(new_out[5], [(4, self.W, 1.0), (6, self.W, 1.0)])   # the drop into the pit is gone
        self.assertEqual(new_out[30], [(7, self.D, 1.0)])

    def test_a_pit_holding_a_seed_stays(self):
        nodes, out = self.chain(30)
        nodes.append((5.0, 9.0, -1.0))
        out[5].append((30, self.D, 1.0))
        out.append([])
        got = nb.prune_dead_ends(nodes, out, seeds=[(5.0, 9.0, -1.0)])   # an item lies in it: a bot may fetch it
        self.assertEqual(got, (nodes, out, 0))

    def test_a_big_sink_is_never_pruned(self):
        nodes, out = self.chain(10)
        nodes += [(float(20 + i), 0.0, -2.0) for i in range(5)]   # a lower deck of 5 nodes (a third of the graph) that the upper floor only drops into
        out += [[(10 + j, self.W, 1.0) for j in (i - 1, i + 1) if 0 <= j < 5] for i in range(5)]
        out[3].append((12, self.D, 1.0))
        self.assertEqual(nb.prune_dead_ends(nodes, out), (nodes, out, 0))

    def test_the_guard_skips_a_prune_that_would_take_more_than_a_tenth(self):
        nodes, out = self.chain(30)
        for k in range(5):   # five one-node pits: 5 of 35 = 14%
            nodes.append((float(k), 9.0, -1.0))
            out[k].append((len(nodes) - 1, self.D, 1.0))
            out.append([])
        self.assertEqual(nb.prune_dead_ends(nodes, out), (nodes, out, 0))

    def test_a_small_sink_holding_an_item_keeps_its_nodes_and_loses_the_drops_into_it(self):
        nodes, out = self.chain(30)
        nodes.append((5.0, 9.0, -1.0))
        out[5].append((30, self.D, 1.0))
        out.append([])
        new_out, cut = nb.cut_sink_entries(nodes, out, seeds=[(5.0, 9.0, -1.0)])
        self.assertEqual(cut, 1)
        self.assertEqual(new_out[5], [(4, self.W, 1.0), (6, self.W, 1.0)])
        self.assertEqual(len(new_out), 31)                          # the node (the item) stays
        self.assertEqual(nb.cut_sink_entries(nodes, out)[1], 0)     # no seed in it: that is the prune's pit, nothing to cut here

    def test_a_graph_without_dead_ends_is_returned_as_it_is(self):
        nodes, out = self.chain(30)
        self.assertEqual(nb.prune_dead_ends(nodes, out), (nodes, out, 0))

    def test_the_verifier_calls_the_pit_a_trap_the_deck_an_island_and_a_far_point_far(self):
        nodes = [(float(i), 0.0, 0.0) for i in range(6)]
        out = [[(1, self.W, 1.0)], [(0, self.W, 1.0), (2, self.W, 1.0), (4, self.D, 1.0)], [(1, self.W, 1.0)], [(0, self.D, 1.0)], [], [(4, self.W, 1.0)]]
        big, rows = nv.analyse(nodes, out, [("pit", (4.0, 0.0, 0.0)), ("deck", (3.0, 0.0, 0.0)), ("floor", (1.0, 0.0, 0.0)), ("far", (1.0, 9.0, 0.0))])
        self.assertEqual(big, 3)
        self.assertEqual([(r[0], r[4]) for r in rows], [("pit", "TRAP"), ("deck", "ISLAND"), ("floor", "ok"), ("far", "FAR")])


class Wiring(unittest.TestCase):
    def test_the_flags_and_the_doc(self):
        text = (ROOT / "tools" / "assets" / "mp_nav_bake.py").read_text(encoding="utf-8")
        for needle in ('"--no-scenery"', '"--no-prune"', "scenery_coll(argv[0], scenery)", "ARENA = \"--arena\" in argv", "campaign/objcoll.pak"):
            self.assertIn(needle, text)
        self.assertIn("A hosted Halo 2 map has no placements", text)   # a hosted arena is BSP only

    def test_the_tracker_row(self):
        gaps = (ROOT / "docs" / "plans" / "FEATURE_GAPS.md").read_text(encoding="utf-8")
        self.assertIn("| F-MP-NAV-SCENERY |", gaps)


if __name__ == "__main__":
    unittest.main()
