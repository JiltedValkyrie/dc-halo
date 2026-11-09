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


class Crouch(unittest.TestCase):
    """CROUCH LINKS: a corridor whose ceiling is 0.55 wu over the floor (the cyborg stands 0.7, crouches to 0.5): no standing node fits, a crouched one does."""

    class Coll:
        """a 3 wu wide room 0..17 long (z < 0 floor), plus a ceiling slab z >= 0.55 over x in [6, 12): the Coll methods of arena_bake over this solid()."""
        def solid(self, p):
            return p[2] < 0.0 or abs(p[1]) > 1.5 or p[0] < 0.0 or p[0] > 17.0 or (6.0 <= p[0] < 12.0 and p[2] >= 0.55)

        def floor(self, x, y, hint, below=3.0, above=1.0):
            import arena_bake
            return arena_bake.Coll.floor(self, x, y, hint, below, above)

        def ray_clear(self, a, b, step=0.25):
            import arena_bake
            return arena_bake.Coll.ray_clear(self, a, b, step)

    def bake(self, crouch):
        coll = self.Coll()
        return nb.build(coll, [(1.0, 0.0, 0.0), (15.0, 0.0, 0.0)], nb.standable, steps=(1.0,), offsets=((0.0, 0.0),), ramps=True, body=True,
                        crouch=nb.standable_crouched if crouch else None, max_nodes=400)

    def test_no_crouch_bake_leaves_the_corridor_out(self):
        nodes, out, _ = self.bake(False)
        self.assertFalse([n for n in nodes if 6.0 <= n[0] < 12.0])
        self.assertFalse([k for row in out for _w, k, _c in row if k == nb.LINK_WALK_CROUCH])

    def test_the_crouched_bake_joins_both_ends_through_the_corridor(self):
        nodes, out, _ = self.bake(True)
        inside = [i for i, n in enumerate(nodes) if 6.0 <= n[0] < 12.0]
        self.assertTrue(inside)
        crouch_links = [(v, w) for v, row in enumerate(out) for w, k, _c in row if k == nb.LINK_WALK_CROUCH]
        self.assertTrue(crouch_links)
        start, end = nb.nearest(nodes, (1.0, 0.0, 0.0)), nb.nearest(nodes, (15.0, 0.0, 0.0))
        self.assertIn(end, nb.reach(out, start))                      # a route from one side to the other
        self.assertIn(start, nb.reach(out, end))                      # and back
        wide = [c for row in out for w, k, c in row if k == nb.LINK_WALK_CROUCH]
        self.assertTrue(all(c >= 1.0 for c in wide))

    def test_the_file_carries_the_crouch_in_the_pad_byte_and_reads_it_back(self):
        nodes, out, _ = self.bake(True)
        data = nb.pack(nodes, out)
        magic, version, nn, nl, _p = nb.HEADER.unpack_from(data, 0)
        base = nb.HEADER.size + nn * nb.NODE.size
        rows = [nb.LINK.unpack_from(data, base + i * nb.LINK.size) for i in range(nl)]
        self.assertTrue(any(kind == nb.LINK_WALK and pad == 1 for _to, kind, pad, _c in rows))
        self.assertTrue(all(kind <= nb.LINK_TELEPORT for _to, kind, _pad, _c in rows))   # the reader's check (mp_nav.h): no kind past TELEPORT
        back = nb.unpack(data)[1]                                                       # round trip: pad 1 on a WALK = the crouch link again (the cost is f32 in the file)
        self.assertEqual([[(w, k) for w, k, _c in row] for row in back], [[(w, k) for w, k, _c in row] for row in out])

    def test_the_crouched_heights_are_the_cyborgs(self):
        self.assertEqual((nb.NAV_HEAD[-1], nb.NAV_HEAD_CROUCH[-1]), (0.65, 0.45))   # standing 0.7 / crouching 0.5 (biped tag), less the 0.05 margin
        text = (ROOT / "tools" / "assets" / "mp_nav_bake.py").read_text(encoding="utf-8")
        self.assertIn('"--no-crouch"', text)


class CrouchHead(unittest.TestCase):
    """The b7 verify (scenery hits on crouch links): a crouch link is open at the chest (0.3) AND at the crouched head (0.45)."""

    class Bar:
        def __init__(self, bottom):
            self.bottom = bottom

        def solid(self, p):
            return p[2] < 0.0 or (8.0 <= p[0] <= 8.4 and p[2] >= self.bottom)

        def floor(self, x, y, hint, below=3.0, above=1.0):
            import arena_bake
            return arena_bake.Coll.floor(self, x, y, hint, below, above)

        def ray_clear(self, a, b, step=0.25):
            import arena_bake
            return arena_bake.Coll.ray_clear(self, a, b, step)

    def test_a_bar_at_the_crouched_head_stops_the_link(self):
        self.assertIsNone(nb.link_kind(self.Bar(0.4), (6.0, 0.0, 0.0), (10.0, 0.0, 0.0)))   # chest 0.3 clear, head 0.45 hits it, standing chest 0.5 hits it

    def test_a_bar_above_the_crouched_head_is_a_crouch_link(self):
        self.assertEqual(nb.link_kind(self.Bar(0.48), (6.0, 0.0, 0.0), (10.0, 0.0, 0.0)), nb.LINK_WALK_CROUCH)

    def test_a_high_bar_is_a_plain_walk(self):
        self.assertEqual(nb.link_kind(self.Bar(0.9), (6.0, 0.0, 0.0), (10.0, 0.0, 0.0)), nb.LINK_WALK)


class Pockets(unittest.TestCase):
    """POCKETS: two rooms parted by a full-height wall with a 0.76 wu gap the 5 wu cells step over (the bloodgulch flag room's side passages)."""

    class Coll:
        def solid(self, p):
            wall = 9.8 <= p[0] <= 10.2 and not (0.0 <= p[1] <= 0.76)
            return p[2] < 0.0 or abs(p[1] - 0.38) > 6.0 or p[0] < 0.0 or p[0] > 20.0 or wall or p[2] > 1.6 or (p[0] > 10.2 and abs(p[1] - 0.38) > 2.0)   # the right room is a 4 wu strip: one coarse row

        def floor(self, x, y, hint, below=3.0, above=1.0):
            import arena_bake
            return arena_bake.Coll.floor(self, x, y, hint, below, above)

        def ray_clear(self, a, b, step=0.25):
            import arena_bake
            return arena_bake.Coll.ray_clear(self, a, b, step)

    def coarse(self):
        coll = self.Coll()
        nodes, out, _ = nb.build(coll, [(5.0, 0.0, 0.0), (15.0, 0.0, 0.0)], nb.standable, steps=(5.0,), offsets=((0.0, 0.0),), ramps=True, body=True, max_nodes=400)
        return coll, nodes, out

    def test_the_coarse_graph_misses_the_gap(self):
        coll, nodes, out = self.coarse()
        a, b = nb.nearest(nodes, (5.0, 0.0, 0.0)), nb.nearest(nodes, (15.0, 0.0, 0.0))
        self.assertNotIn(b, nb.reach(out, a))

    def test_a_pocket_joins_the_two_sides_through_the_gap(self):
        coll, nodes, out = self.coarse()
        seed = (11.5, 0.4, 0.0)   # a point the graph does not serve: on the far side of the wall
        n2, o2, added, dropped = nb.pocket_routes(coll, nodes, out, [(5.0, 0.0, 0.0), seed, (15.0, 0.0, 0.0)])
        self.assertTrue(added)
        self.assertLessEqual(added, max(nb.POCKET_MIN, int(nb.POCKET_MAX * len(nodes))))     # the 7% guard
        a, b = nb.nearest(n2, (5.0, 0.0, 0.0)), nb.nearest(n2, seed)
        self.assertIn(b, nb.reach(o2, a))                                       # a route in ...
        self.assertIn(a, nb.reach(o2, b))                                       # ... and out

    def test_a_pocket_that_does_not_fit_the_budget_leaves_nothing_behind(self):
        coll, nodes, out = self.coarse()
        old = nb.POCKET_MIN, nb.POCKET_MAX
        nb.POCKET_MIN, nb.POCKET_MAX = 1, 0.0                        # a budget of one node: the route needs more
        try:
            n2, o2, added, dropped = nb.pocket_routes(coll, nodes, out, [(5.0, 0.0, 0.0), (11.5, 0.4, 0.0), (15.0, 0.0, 0.0)])
        finally:
            nb.POCKET_MIN, nb.POCKET_MAX = old
        self.assertEqual((added, len(n2), o2), (0, len(nodes), out))   # nothing added, no orphan, the graph as it was
        self.assertTrue(dropped)
        self.assertGreater(dropped[0][1], 1)

    def test_the_pockets_never_pass_the_readers_node_limit(self):
        coll, nodes, out = self.coarse()
        old = nb.MP_NAV_MAX
        nb.MP_NAV_MAX = len(nodes)                                   # no room for even one node
        try:
            n2, o2, added, dropped = nb.pocket_routes(coll, nodes, out, [(5.0, 0.0, 0.0), (11.5, 0.4, 0.0), (15.0, 0.0, 0.0)])
        finally:
            nb.MP_NAV_MAX = old
        self.assertEqual((added, len(n2)), (0, len(nodes)))
        self.assertTrue(dropped)

    def test_no_new_node_is_an_orphan(self):
        coll, nodes, out = self.coarse()
        n2, o2, added, dropped = nb.pocket_routes(coll, nodes, out, [(5.0, 0.0, 0.0), (11.5, 0.4, 0.0), (15.0, 0.0, 0.0)])
        incoming = {w for row in o2 for w, _k, _c in row}
        for i in range(len(nodes), len(n2)):
            self.assertTrue(o2[i])                                    # a way out
            self.assertIn(i, incoming)                                # a way in

    def test_the_flag_is_there(self):
        text = (ROOT / "tools" / "assets" / "mp_nav_bake.py").read_text(encoding="utf-8")
        self.assertIn('"--no-pockets"', text)
        self.assertEqual(nb.POCKET_MAX, 0.07)


class VerifyGate(unittest.TestCase):
    """mp_nav_verify (Lead 2026-11-09): a FAR start or CTF flag is the gate; a FAR item / other point is a known exception with its reason."""

    class Flat:
        def solid(self, p):
            return p[2] < 0.0

        def floor(self, x, y, hint, below=3.0, above=1.0):
            import arena_bake
            return arena_bake.Coll.floor(self, x, y, hint, below, above)

    def test_the_reasons(self):
        c = self.Flat()
        self.assertEqual(nv.far_reason(c, (5.0, 5.0, -4.0), (5.0, 5.0, 0.0)), "no floor under the point")
        self.assertIn("other level", nv.far_reason(c, (5.0, 5.0, 0.1), (5.0, 5.0, 3.0)))
        self.assertIn("same level", nv.far_reason(c, (5.0, 5.0, 0.0), (12.0, 5.0, 0.0)))

    def test_only_starts_and_ctf_flags_gate(self):
        text = (ROOT / "tools" / "assets" / "mp_nav_verify.py").read_text(encoding="utf-8")
        self.assertIn('label.startswith(("start ", "ctf flag "))', text)
        self.assertIn("known exception", text)
        self.assertIn("'ctf flag' if f[2] == 0 else 'flag'", text)


class Ladders(unittest.TestCase):
    """#227 ladders: CLIMBABLE surfaces -> landings, a shaft node and climb links (the file: kind WALK, pad 2)."""

    class Step:
        """ground z = 0 for x < 5, a raised floor z = 2.5 for x >= 5 (a 2.5 wu wall at x = 5: the ladder's)."""
        def solid(self, p):
            return p[2] < (0.0 if p[0] < 5.0 else 2.5) or abs(p[1]) > 4.0

        def floor(self, x, y, hint, below=3.0, above=1.0):
            import arena_bake
            return arena_bake.Coll.floor(self, x, y, hint, below, above)

        def ray_clear(self, a, b, step=0.25):
            import arena_bake
            return arena_bake.Coll.ray_clear(self, a, b, step)

    def quad(self, x, y, z0, z1, w=0.32):
        return [(x - w, y, z0), (x + w, y, z0), (x + w, y, z1), (x - w, y, z1)]

    def test_stacked_surfaces_of_one_ladder_are_one_cluster_with_its_levels(self):
        surfaces = [self.quad(3.2, -3.8, -4.78, -2.78), self.quad(3.2, -3.8, -2.78, -2.28), self.quad(17.0, 4.0, -4.78, -2.28)]
        lad = nb.ladder_clusters(surfaces)
        self.assertEqual(len(lad), 2)
        self.assertEqual(len(lad[0]["levels"]), 3)   # -4.78, -2.78, -2.28: the two stacked quads share the -2.78 edge
        self.assertAlmostEqual(lad[0]["z0"], -4.78)
        self.assertAlmostEqual(lad[0]["z1"], -2.28)

    def test_landings_stand_on_both_floors_in_front_of_the_ladder(self):
        coll = self.Step()
        ladder = {"cx": 5.0, "cy": 0.0, "z0": 0.0, "z1": 2.5, "levels": [0.0, 2.5]}
        lands = nb.ladder_landings(coll, ladder)
        self.assertEqual(len(lands), 2)
        self.assertAlmostEqual(lands[0][0], 0.0, delta=0.05)
        self.assertAlmostEqual(lands[1][0], 2.5, delta=0.05)
        self.assertLess(lands[0][1][0], 5.0)       # the low landing is on the ground side
        self.assertGreater(lands[1][1][0], 5.0)    # the high one on the raised floor

    def test_the_climb_joins_the_two_floors_and_costs_twice_the_height(self):
        coll = self.Step()
        nodes = [(2.0, 0.0, 0.0), (3.0, 0.0, 0.0), (7.0, 0.0, 2.5), (8.0, 0.0, 2.5)]
        out = [[(1, nb.LINK_WALK, 1.0)], [(0, nb.LINK_WALK, 1.0)], [(3, nb.LINK_WALK, 1.0)], [(2, nb.LINK_WALK, 1.0)]]
        ladder = {"cx": 5.0, "cy": 0.0, "z0": 0.0, "z1": 2.5, "levels": [0.0, 2.5]}
        plan = [(ladder, nb.ladder_landings(coll, ladder))]
        self.assertEqual(nb.ladder_node_count(plan), 3)                      # two landings + one shaft node
        n2, o2, added, segments = nb.add_ladders(coll, nodes, out, plan)
        self.assertEqual((added, segments), (3, 1))
        self.assertIn(3, nb.reach(o2, 0))                                    # the raised floor is reachable from the ground
        self.assertIn(0, nb.reach(o2, 3))                                    # and the way back down
        climb = [(v, w, c) for v, row in enumerate(o2) for w, k, c in row if k == nb.LINK_CLIMB]
        self.assertEqual(len(climb), 4)                                      # landing <-> shaft <-> landing
        self.assertAlmostEqual(sum(c for _v, _w, c in climb) / 2, 2.5 * nb.CLIMB_COST, delta=0.1)   # up: two legs of half, the whole climb costs height x CLIMB_COST

    def test_the_file_keeps_kind_walk_and_pad_two_and_reads_back(self):
        nodes = [(0.0, 0.0, 0.0), (0.0, 0.0, 1.0), (0.0, 0.0, 2.0)]
        out = [[(1, nb.LINK_CLIMB, 1.0)], [(0, nb.LINK_CLIMB, 1.0), (2, nb.LINK_CLIMB, 1.0)], [(1, nb.LINK_CLIMB, 1.0)]]
        data = nb.pack(nodes, out)
        magic, version, nn, nl, _p = nb.HEADER.unpack_from(data, 0)
        rows = [nb.LINK.unpack_from(data, nb.HEADER.size + nn * nb.NODE.size + i * nb.LINK.size) for i in range(nl)]
        self.assertTrue(all(kind == nb.LINK_WALK and pad == 2 for _to, kind, pad, _c in rows))   # an old reader sees a walk (mp_nav.h parse: kind <= TELEPORT, pad ignored)
        self.assertEqual([[(w, k) for w, k, _c in row] for row in nb.unpack(data)[1]], [[(w, k) for w, k, _c in row] for row in out])

    def test_the_ladder_nodes_come_first_under_the_cap(self):
        text = (ROOT / "tools" / "assets" / "mp_nav_bake.py").read_text(encoding="utf-8")
        self.assertIn("max_nodes=node_cap(argv[2]) - reserve", text)    # the grid gives the ladder nodes room under MP_NAV_MAX
        self.assertIn('"--no-ladders"', text)

    def test_her_boarding_action_ladder_edges_on_a_baked_nav(self):
        """Her b7 play (#227): ladder (16.8,-4.9) -4.8 -> -2.3, (-0.4,-8.1) 0.2 -> 2.7, (20.5,8.3) -2.3 -> 0.2 -> 2.7: each edge is a route on a nav baked with ladders."""
        path = ROOT / "assets_build" / "boardingaction" / "mpnav.bin"
        if not path.is_file():
            self.skipTest("boardingaction is not built")
        nodes, out = nb.unpack(path.read_bytes())
        if not any(k == nb.LINK_CLIMB for row in out for _w, k, _c in row):
            self.skipTest("the built boardingaction nav has no ladder links (rebake with the ladder baker)")
        for lo, hi in (((16.5, -6.0, -4.8), (16.5, -6.0, -2.3)), ((0.0, -7.5, 0.2), (-0.4, -7.9, 2.7)), ((19.5, 9.0, -2.3), (19.5, 9.0, 0.2)), ((19.5, 9.0, 0.2), (21.0, 7.5, 2.7))):
            a, b = nb.nearest(nodes, lo), nb.nearest(nodes, hi)
            self.assertIn(b, nb.reach(out, a), (lo, hi))
            self.assertIn(a, nb.reach(out, b), (hi, lo))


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
