"""MULTIPLAYER bot waypoint bake (tools/assets/mp_nav_bake.py -> mpnav.bin -> src/mp_nav.h mp_nav_parse; docs/archive/multiplayer/MP_PORT_PLAN.md S4).
A synthetic world through arena_bake's own floor / standable / ray code: a yard, a wall with one gap, a raised block reached only by a teleporter and left by a
drop. Checks the graph, the bin round trip and the C reader's routes. Run: python -m unittest tests.test_mp_nav_bake"""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
try:
    import arena_bake  # noqa: E402
    import mp_nav_bake as nb  # noqa: E402
except ImportError as e:   # numpy missing: the bake needs Windows Python with numpy
    arena_bake = nb = None
    IMPORT_ERROR = e

CC = shutil.which(os.environ.get("CC", "gcc"))


def sh4zam_include():
    for candidate in (ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include", Path(os.environ.get("SH4ZAM", "")) / "include"):
        if (candidate / "sh4zam/shz_sh4zam.h").exists():
            return candidate
    return None


if arena_bake:
    class World(arena_bake.Coll):
        """Yard 40 x 20 wu, floor z 0; wall x 19-21, y 0-14 (gap y 14-20), 5 high; block x 29.1-38.9, y 2.9-9.1, top z 2."""
        def __init__(self):
            pass

        def solid(self, p):
            x, y, z = p
            if not (0.0 <= x <= 40.0 and 0.0 <= y <= 20.0) or z < 0.0:
                return True
            if 19.0 <= x <= 21.0 and 0.0 <= y <= 14.0 and z < 5.0:
                return True
            return 29.1 <= x <= 38.9 and 2.9 <= y <= 9.1 and z < 2.0

SEEDS = [(2.0, 2.0, 0.0), (34.0, 6.0, 2.0)]
FROM_2 = nb.STEPS[nb.STEPS.index(2.0):] if nb else ()   # this yard's checks were written for the 2 wu grid (the steps before 1.0 / 1.5 joined)
TELEPORT = [((6.0, 6.0, 0.0), (34.0, 6.0, 2.0))]


@unittest.skipIf(nb is None, "tools/assets/arena_bake.py needs numpy")
class Bake(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.nodes, cls.out, cls.step = nb.build(World(), SEEDS, arena_bake.standable, TELEPORT, steps=FROM_2)

    def test_graph(self):
        self.assertEqual(self.step, 2.0, "the finest step fits")
        self.assertLessEqual(len(self.nodes), nb.MP_NAV_MAX)
        tops = [n for n in self.nodes if abs(n[2] - 2.0) < 0.05]
        self.assertEqual(len(tops), 5 * 3, "the block top: x 30..38, y 4..8")
        kinds = [k for row in self.out for _, k, _ in row]
        self.assertEqual(kinds.count(nb.LINK_TELEPORT), 1)
        self.assertGreater(kinds.count(nb.LINK_DROP), 0, "drops off the block")
        for i, row in enumerate(self.out):   # no walk link climbs the block; no link through the wall
            for to, kind, _ in row:
                a, b = self.nodes[i], self.nodes[to]
                if kind == nb.LINK_WALK:
                    self.assertLessEqual(abs(b[2] - a[2]), nb.STEP_UP + 1e-6)
                if kind != nb.LINK_TELEPORT and b[1] < 14.0:
                    self.assertFalse(a[0] < 19.0 < b[0] or b[0] < 19.0 < a[0], f"link {a} -> {b} through the wall")

    def test_cap_coarsens(self):
        nodes, _, step = nb.build(World(), SEEDS, arena_bake.standable, TELEPORT, max_nodes=80, steps=FROM_2)
        self.assertLessEqual(len(nodes), 80)
        self.assertGreater(step, 2.0)

    def test_round_trip_and_reader(self):
        data = nb.pack(self.nodes, self.out)
        nodes, out = nb.unpack(data)
        self.assertEqual(len(nodes), len(self.nodes))
        self.assertEqual([[(t, k) for t, k, _ in r] for r in out], [[(t, k) for t, k, _ in r] for r in self.out])
        inc = sh4zam_include()
        if not CC or not inc:
            self.skipTest("needs a host compiler and SH4ZAM")
        with tempfile.TemporaryDirectory() as tmp:
            exe, f = Path(tmp) / "n.exe", Path(tmp) / "mpnav.bin"
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(inc), str(ROOT / "tests/mp_navbin_test.c"),
                            "-lm", "-o", str(exe)], check=True)
            f.write_bytes(data)
            pts = ["6", "6", "0", "34", "6", "2",      # onto the block: the teleporter
                   "34", "6", "2", "34", "14", "0"]    # off it: a drop
            lines = subprocess.run([str(exe), str(f), *pts], capture_output=True, text=True, check=True).stdout.splitlines()
            self.assertEqual(lines[0], f"nodes {len(self.nodes)} links {sum(len(r) for r in self.out)}")
            tele = lines[1].split()
            self.assertTrue(int(tele[3]) & (1 << nb.LINK_TELEPORT), "the teleporter")
            drop = lines[2].split()
            self.assertTrue(int(drop[3]) & (1 << nb.LINK_DROP), "a drop")
            # no teleporter: round the wall by the gap, walks only (with it, teleport + drop is shorter than the straight line)
            nodes, out, _ = nb.build(World(), SEEDS, arena_bake.standable, (), steps=FROM_2)
            f.write_bytes(nb.pack(nodes, out))
            walk = subprocess.run([str(exe), str(f), "2", "2", "0", "26", "2", "0"], capture_output=True, text=True, check=True).stdout.splitlines()[1].split()
            self.assertGreater(int(walk[1]), 0)
            self.assertGreater(float(walk[2]), 24.0 + 1.0, "longer than straight: by the gap")
            self.assertEqual(int(walk[3]), 1 << nb.LINK_WALK)
            f.write_bytes(data)
            f.write_bytes(data[:-1])
            self.assertEqual(subprocess.run([str(exe), str(f)], capture_output=True, text=True, check=True).stdout.strip(), "parse -1")
            f.write_bytes(b"MPN2" + data[4:])
            self.assertEqual(subprocess.run([str(exe), str(f)], capture_output=True, text=True, check=True).stdout.strip(), "parse -1")


if arena_bake:
    class Ramp(arena_bake.Coll):
        """Yard 20 x 10 wu, floor z 0; a ramp x 6-10, y 3-7 rising 0.5 per wu to a block top z 2 (x 10-16, y 3-7); a pit x 16.5-20 crossed by a 0.5 wu
        bridge (y 5.3-5.8, off the grid's lines) to a landing x 20-24, all at z 0."""
        def __init__(self):
            pass

        def solid(self, p):
            x, y, z = p
            if not (0.0 <= x <= 24.0 and 0.0 <= y <= 10.0) or z < -10.0:
                return True
            if 16.5 < x < 20.0:   # the pit, and its bridge
                return 5.3 <= y <= 5.8 and -0.5 < z < 0.0
            if z < 0.0:
                return True
            if 3.0 <= y <= 7.0 and 6.0 <= x <= 10.0:
                return z < (x - 6.0) * 0.5
            return 3.0 <= y <= 7.0 and 10.0 <= x <= 16.5 and z < 2.0


@unittest.skipIf(nb is None, "tools/assets/arena_bake.py needs numpy")
class NavRules(unittest.TestCase):
    """Senior 2026-11-03 (Chiron 7 nodes, Lockout 15, Boarding Action / Damnation ramps one-way): the body's own footprint, a node anywhere in its cell, ramps,
    every netgame point a seed, the finest step first."""

    def test_standable_is_the_body(self):
        w = Ramp()
        self.assertTrue(nb.standable(w, 18.0, 5.55, 0.0), "a 0.5 wu bridge: the body stands on its centre")
        self.assertFalse(arena_bake.standable(w, 18.0, 5.55, 0.0), "the 0.4 wu square falls off it")
        self.assertFalse(nb.standable(w, 2.0, 0.1, 0.0), "a wall inside the 0.2 wu ring")
        self.assertTrue(nb.standable(w, 2.0, 0.3, 0.0))
        self.assertFalse(nb.standable(w, 8.0, 2.95, 0.0), "the ramp's side wall inside the ring at the waist")
        self.assertEqual(nb.NAV_FOOT, 0.2)   # cyborg_mp collision radius (tag)
        self.assertLess(max(nb.NAV_HEAD), 0.7)   # its standing collision height (tag)

    def test_ramp_walks_up(self):
        def tops_by_walk(nodes, out):
            start = nb.nearest(nodes, (2.0, 5.0, 0.0))
            seen, todo = {start}, [start]
            while todo:
                n = todo.pop()
                for to, kind, _ in out[n]:
                    if kind == nb.LINK_WALK and to not in seen:
                        seen.add(to); todo.append(to)
            return [n for n in seen if abs(nodes[n][2] - 2.0) < 0.05]
        nodes, out, step = nb.build(Ramp(), [(2.0, 5.0, 0.0)], nb.standable, steps=(2.0,), ramps=True)
        self.assertEqual(step, 2.0)
        self.assertTrue(tops_by_walk(nodes, out), "up the ramp on WALK links (1 wu a 2 wu cell, over STEP_UP)")
        nodes, out, _ = nb.build(Ramp(), [(2.0, 5.0, 0.0)], nb.standable, steps=(2.0,))
        self.assertFalse([n for n in nodes if abs(n[2] - 2.0) < 0.05], "STEP_UP alone: the top is never reached")
        self.assertFalse(nb.walkable(Ramp(), (16.0, 2.0, 0.0), (16.0, 5.0, 2.0)), "a 2 wu wall is no ramp")

    def test_slope_is_the_bipeds(self):
        """43 degrees walks, 45 (on the mover's limit) and 50 do not (cyborg_mp maximum_slope_angle 0.7854; OpenCE units/bipeds.c:2821-2862, 2026-11-03): NAV_RISE per NAV_SAMPLE."""
        class Slope(arena_bake.Coll):
            def __init__(self, k):
                self.k = k
            def solid(self, p):
                x, y, z = p
                return not (0.0 <= x <= 10.0 and 0.0 <= y <= 4.0) or z < max(0.0, (x - 2.0) * self.k)
        for k, ok in ((0.93, True), (1.0, False), (1.19, False)):   # tan 43, tan 45, tan 50
            top = 2.0 * k
            self.assertEqual(nb.walkable(Slope(k), (1.0, 2.0, 0.0), (4.0, 2.0, top)), ok, k)
        self.assertLessEqual(nb.NAV_RISE / nb.NAV_SAMPLE, 1.05)
        self.assertTrue(nb.walkable(Ramp(), (5.0, 5.0, 0.0), (11.0, 5.0, 2.0)))

    def test_floor_steps_are_jump_links(self):
        """A 0.4 wu floor step is no walk (over NAV_RISE) but is jumped; 0.8 wu is neither."""
        class Step(arena_bake.Coll):
            def __init__(self, high):
                self.high = high
            def solid(self, p):
                x, y, z = p
                top = self.high if x >= 5.0 else 0.0
                return not (0.0 <= x <= 10.0 and 0.0 <= y <= 4.0) or z < top
        low, top = (4.0, 2.0, 0.0), (6.0, 2.0, 0.4)
        out = [[(1, nb.LINK_WALK, 2.0)], [(0, nb.LINK_WALK, 2.0)]]
        self.assertFalse(nb.walkable(Step(0.4), low, top))
        self.assertEqual(nb.step_links(Step(0.4), [low, top], out), 1)
        self.assertEqual(out[0][0][1], nb.LINK_JUMP)
        self.assertEqual(out[1][0][1], nb.LINK_WALK, "the way down is walked")
        out = [[(1, nb.LINK_WALK, 2.0)], []]
        self.assertEqual(nb.step_links(Step(0.8), [low, (6.0, 2.0, 0.8)], out), 0)
        self.assertEqual(out[0][0][1], nb.LINK_WALK)

    def test_steep_slope_is_not_a_jump_step(self):
        """A 50 degree slope is too steep to walk but has no step face: it stays a walk link."""
        class Steep(arena_bake.Coll):
            def __init__(self):
                pass
            def solid(self, p):
                x, y, z = p
                return not (0.0 <= x <= 10.0 and 0.0 <= y <= 4.0) or z < max(0.0, (x - 5.0) * 1.19)
        low, top = (4.0, 2.0, 0.0), (6.0, 2.0, 1.19)
        out = [[(1, nb.LINK_WALK, 2.0)], []]
        self.assertEqual(nb.step_links(Steep(), [low, top], out), 0)
        self.assertEqual(out[0][0][1], nb.LINK_WALK)

    def test_step_onto_a_rim_is_not_jumped(self):
        """A jump carries the body past the step: a rim there keeps the walk link, a wall not."""
        class Edge(arena_bake.Coll):
            def __init__(self, end, wall):
                self.end = end
                self.wall = wall
            def solid(self, p):
                x, y, z = p
                if not (0.0 <= y <= 4.0) or x < 0.0 or x > 10.0:
                    return True
                if self.wall and x >= self.end:
                    return True
                top = 0.4 if 5.0 <= x < self.end else (-5.0 if x >= self.end else 0.0)
                return z < top
        low, top = (4.0, 2.0, 0.0), (6.0, 2.0, 0.4)
        for end, wall, jumped in ((6.6, False, 0), (9.0, False, 1), (6.6, True, 1)):
            out = [[(1, nb.LINK_WALK, 2.0)], []]
            self.assertEqual(nb.step_links(Edge(end, wall), [low, top], out), jumped, (end, wall))

    def test_false_walk_link_is_cut_only_with_another_way(self):
        """A walk link over a 1 wu block is not walkable: it goes when the far node is reached
        another way, stays when it is the only way, and stays when a training row added it."""
        class Block(arena_bake.Coll):
            def __init__(self):
                pass
            def solid(self, p):
                x, y, z = p
                if not (0.0 <= y <= 4.0) or x < 0.0 or x > 10.0:
                    return True
                return z < (1.0 if 4.5 <= x <= 5.5 else 0.0)
        a, b, c = (4.0, 2.0, 0.0), (6.0, 2.0, 0.0), (5.0, 0.5, 0.0)
        nodes = [a, b, c]
        walk = nb.LINK_WALK
        around = [[(1, walk, 2.0), (2, walk, 1.0)], [], [(1, walk, 1.0)]]
        self.assertEqual(nb.cut_false_walks(Block(), nodes, around, set()), 1)
        self.assertEqual([to for to, _k, _c in around[0]], [2])
        only = [[(1, walk, 2.0)], [], []]
        self.assertEqual(nb.cut_false_walks(Block(), nodes, only, set()), 0)
        kept = [[(1, walk, 2.0), (2, walk, 1.0)], [], [(1, walk, 1.0)]]
        self.assertEqual(nb.cut_false_walks(Block(), nodes, kept, {(0, 1)}), 0)

    def test_bridge_off_the_grid(self):
        far = lambda nodes: [n for n in nodes if n[0] > 20.0]
        nodes, _, _ = nb.build(Ramp(), [(14.0, 5.0, 2.0)], nb.standable, steps=(1.0,), ramps=True, offsets=nb.NAV_OFFSETS)
        self.assertTrue(far(nodes), "a node on the bridge (y 5.75), so the landing is reached")
        nodes, _, _ = nb.build(Ramp(), [(14.0, 5.0, 2.0)], nb.standable, steps=(1.0,), ramps=True)
        self.assertFalse(far(nodes), "cell centres only: y 5 and 6 miss the bridge")

    def test_host_skips_its_hosted_arenas(self):   # hangemhigh/bsp holds midship.dcc too (staged H2 arena): the host's nav bake takes its own
        import mp_maps
        with tempfile.TemporaryDirectory() as tmp:
            host, h2 = next((host, h2) for h2, host in mp_maps.MP_H2_HOSTED.items())
            (Path(tmp) / host / "bsp").mkdir(parents=True)
            for n in (host, h2):
                (Path(tmp) / host / "bsp" / f"{n}.dcc").write_bytes(b"x")
            self.assertEqual(nb.map_paths(host, root=tmp)[0].name, f"{host}.dcc")

    def test_cap_is_the_readers(self):
        import re
        h = (ROOT / "src/mp_nav.h").read_text(encoding="utf-8")
        self.assertEqual(int(re.search(r"#define MP_NAV_MAX (\d+)", h).group(1)), nb.MP_NAV_MAX)

    def test_map_node_cap(self):
        """Blood Gulch keeps its 560 cap (Lead 11-03 512, 11-07 560 for the #40 ledge links: 5.0 wu, the finer grid reaches no more, 36.7 KB heap); a hosted arena reads its own name; never over the reader's."""
        self.assertEqual(nb.node_cap(Path("assets_build/bloodgulch/mpnav.bin")), 560)
        self.assertEqual(nb.node_cap(Path("assets_build/sidewinder/mpnav.bin")), nb.MP_NAV_MAX)
        self.assertEqual(nb.node_cap(Path("assets_build/hangemhigh/mpnav_midship.bin")), nb.MP_NAV_MAX)
        self.assertTrue(all(c <= nb.MP_NAV_MAX for c in nb.MAP_NODE_CAP.values()))

    def test_seeds_and_finest_step(self):
        starts = [((1.0, 2.0, 3.0), 0.0, 0, 0, (0, 0, 0, 0))]
        flags = [((4.0, 5.0, 6.0), 0.0, 7, 0)]
        items = [((7.0, 8.0, 9.0), 0.0, (0, 0, 0, 0), -1, 0, 0, 0)]
        self.assertEqual(nb.seed_points(starts, flags, items), [(1.0, 2.0, 3.0), (4.0, 5.0, 6.0), (7.0, 8.0, 9.0)])
        self.assertEqual(nb.STEPS[:3], (1.0, 1.5, 2.0))
        self.assertEqual(list(nb.STEPS), sorted(nb.STEPS))
        _, _, step = nb.build(Ramp(), [(2.0, 5.0, 0.0)], nb.standable, ramps=True, offsets=nb.NAV_OFFSETS)
        self.assertEqual(step, 1.0, "the finest step that fits")
        nodes, _, step = nb.build(Ramp(), [(2.0, 5.0, 0.0)], nb.standable, max_nodes=60, ramps=True, offsets=nb.NAV_OFFSETS)
        self.assertGreater(step, 1.0)
        self.assertLessEqual(len(nodes), 60)


if arena_bake:
    class Corner(arena_bake.Coll):
        """Yard 20 x 10 wu, floor z 0; a wall x 9.9-10.1, y 0-5, 5 high: its end is the corner a chest ray slips past and a body clips (#40 cause 3)."""
        def __init__(self):
            pass

        def solid(self, p):
            x, y, z = p
            if not (0.0 <= x <= 20.0 and 0.0 <= y <= 10.0) or z < 0.0:
                return True
            return 9.9 <= x <= 10.1 and 0.0 <= y <= 5.0 and z < 5.0


if arena_bake:
    class Deck(arena_bake.Coll):
        """Yard 10 x 10 wu; a deck at z 1.5 over y 0-4.97 (all x); past its edge a floor at z 0 only for x >= 4.2, void (floor at -10) elsewhere (cells x 5 and up have the floor below at their centre). Past the edge the cell (5, 5) has the floor below under its centre
        and the deck only under its -y offset (y 4.75); the cell (3, 5) is void under the centre: lockout's deck edges (#40)."""
        def __init__(self):
            pass

        def solid(self, p):
            x, y, z = p
            if not (0.0 <= x <= 10.0 and 0.0 <= y <= 10.0) or z < -10.0:
                return True
            if y <= 4.97:
                return z < 1.5
            return x >= 4.2 and z < 0.0


@unittest.skipIf(nb is None, "tools/assets/arena_bake.py needs numpy")
class LedgeCells(unittest.TestCase):
    def test_a_deck_edge_cell_links_to_its_own_floor_both_ways(self):
        """#40: the cell past the deck's edge took the first offset with any floor down to a drop (the floor below at its centre, a drop, no way back); it now also links to the point of
        its own floor, the deck at y 4.75, both ways. The old drop link stays."""
        nodes, out, _ = nb.build(Deck(), [(4.0, 2.0, 1.5)], nb.standable, steps=(1.0,), ramps=True, offsets=nb.NAV_OFFSETS)
        edge = [n for n, p in enumerate(nodes) if p[2] > 1.0 and abs(p[0] - 5.0) < 0.1 and p[1] > 4.5]
        self.assertTrue(edge, "a deck node in the edge cell (5.0, 4.75)")
        inner = [n for n, p in enumerate(nodes) if p[2] > 1.0 and abs(p[0] - 5.0) < 0.1 and p[1] <= 4.1]
        walk = lambda a, b: any(t == b and k == nb.LINK_WALK for t, k, _ in out[a])   # noqa: E731
        self.assertTrue(any(walk(i, edge[0]) and walk(edge[0], i) for i in inner))
        self.assertTrue(any(k == nb.LINK_DROP and nodes[t][2] < 0.5 for i in inner for t, k, _ in out[i]), "the old drop to the floor below stays")

@unittest.skipIf(nb is None, "tools/assets/arena_bake.py needs numpy")
class BodyWidth(unittest.TestCase):
    """#40 cause 3 (Senior 2026-11-07): a WALK link the body clips costs NAV_TIGHT_COST x; it is never dropped, so no start-to-item route is lost (Lead 11-07)."""

    @staticmethod
    def reach(out, src):
        seen, todo = {src}, [src]
        while todo:
            n = todo.pop()
            for to, _, _ in out[n]:
                if to not in seen:
                    seen.add(to); todo.append(to)
        return seen

    def test_body_clear(self):
        w = Corner()
        self.assertTrue(w.ray_clear((8.0, 5.1, nb.NAV_WAIST), (12.0, 5.1, nb.NAV_WAIST)), "the chest ray slips past the wall end")
        self.assertFalse(nb.body_clear(w, (8.0, 5.1, 0.0), (12.0, 5.1, 0.0)), "the body's side 0.2 wu off it hits")
        self.assertTrue(nb.body_clear(w, (8.0, 5.5, 0.0), (12.0, 5.5, 0.0)))
        self.assertTrue(nb.body_clear(w, (3.0, 3.0, 0.0), (3.0, 3.0, 0.0)), "a zero-length link")

    def test_tight_links_cost_more_never_go(self):
        seeds = [(2.0, 2.0, 0.0), (18.0, 2.0, 0.0)]
        n0, o0, s0 = nb.build(Corner(), seeds, nb.standable, steps=(1.0,), ramps=True, offsets=nb.NAV_OFFSETS)
        n1, o1, s1 = nb.build(Corner(), seeds, nb.standable, steps=(1.0,), ramps=True, offsets=nb.NAV_OFFSETS, body=True)
        self.assertEqual((n0, s0), (n1, s1))
        self.assertEqual([[(t, k) for t, k, _ in r] for r in o0], [[(t, k) for t, k, _ in r] for r in o1], "same links: the bin keeps its size")
        tight = 0
        for a, (r0, r1) in enumerate(zip(o0, o1)):
            for (t, k, c0), (_, _, c1) in zip(r0, r1):
                if c1 != c0:
                    tight += 1
                    self.assertEqual(k, nb.LINK_WALK)
                    self.assertAlmostEqual(c1, c0 * nb.NAV_TIGHT_COST, places=3)
                    self.assertFalse(nb.body_clear(Corner(), n1[a], n1[t]))
        self.assertGreater(tight, 0, "the wall end prices some links")
        for s in (nb.nearest(n1, p) for p in seeds):   # every seed (start, flag, item) still reaches every other
            self.assertEqual(self.reach(o0, s), self.reach(o1, s))
        self.assertIn(nb.nearest(n1, seeds[1]), self.reach(o1, nb.nearest(n1, seeds[0])), "round the wall end")

    def test_real_map_keeps_every_start_to_item_route(self):
        """Putput (the most tight links of the 16 graphs, 12.6 %): the bake with body prices links, loses no start-to-item pair (all 16: 0 lost, Senior 11-07)."""
        import export_netgame
        try:
            dcc, game, nav = nb.map_paths("putput")
        except (FileNotFoundError, StopIteration, OSError, SystemExit):   # SystemExit: not built
            self.skipTest("built putput assets missing")
        if not (Path(dcc).exists() and Path(game).exists()):
            self.skipTest("built putput assets missing")
        coll = arena_bake.Coll(dcc)
        starts, flags, items, _c, _p = export_netgame.unpack(Path(game).read_bytes())
        seeds = nb.seed_points(starts, flags, items)
        tel = [(flags[a][0], flags[b][0]) for a, b in export_netgame.teleporter_pairs(flags)]
        pairs = []
        for body in (False, True):
            nodes, out, _ = nb.build(coll, seeds, nb.standable, tel, max_nodes=nb.node_cap(nav), offsets=nb.NAV_OFFSETS, ramps=True, body=body)
            its = [nb.nearest(nodes, tuple(i[0])) for i in items]
            pairs.append({(s, i) for s, p in enumerate(starts) for i, n in enumerate(its) if n in self.reach(out, nb.nearest(nodes, tuple(p[0])))})
        self.assertTrue(pairs[0])
        self.assertEqual(pairs[0], pairs[1], "a start-to-item route lost")

    def test_bake_prices_tight_links(self):
        src = (ROOT / "tools/assets/mp_nav_bake.py").read_text(encoding="utf-8")
        self.assertIn("offsets=NAV_OFFSETS, ramps=True, body=True, crouch=", src)   # + crouch links (nav audit)
        self.assertGreater(nb.NAV_TIGHT_COST, 1.0)


@unittest.skipIf(nb is None, "tools/assets/arena_bake.py needs numpy")
class Training(unittest.TestCase):
    """#563: training rows (mp_nav_train.py) in the yard. A drop only when the far node is still
    reached; an add only where the bake's own link test passes (not through the wall)."""
    NODES = [(2.0, 2.0, 0.0), (4.0, 2.0, 0.0), (4.0, 4.0, 0.0), (18.0, 5.0, 0.0), (22.0, 5.0, 0.0)]

    def test_rows(self):
        walk = nb.LINK_WALK
        out = [[(1, walk, 2.0), (2, walk, 2.8)], [], [(1, walk, 2.0)], [], []]
        n = self.NODES
        rows = [
            ("drop", n[0], n[1]),
            ("drop", n[2], n[1]),
            ("add", n[3], n[4]),
            ("add", n[1], n[0]),
        ]
        out, counts = nb.apply_training(World(), n, out, rows)
        self.assertEqual([to for to, _k, _c in out[0]], [2])   # a -> b dropped: a -> c -> b stays
        self.assertEqual([to for to, _k, _c in out[2]], [1])   # c -> b kept: the only way left
        self.assertEqual(out[3], [])                           # through the wall: refused
        self.assertEqual([(to, k) for to, k, _c in out[1]], [(0, nb.LINK_WALK)])
        self.assertEqual((counts["dropped"], counts["kept"], counts["refused"], counts["added"]),
                         (1, 1, 1, 1))


if __name__ == "__main__":
    unittest.main()
