"""OUTPOST fixes of the b8 tester report (2026-10-28): source pins for the glue in level.c / gameplay.c and the dock shield in arena_bake.py.
The numbers are host tested elsewhere (outpost_intro_test.c reader hold, ff_loot_test.c drops, ff_terminal_test.c). Run: python -m unittest tests.test_outpost_b8"""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf8")


class Advance(unittest.TestCase):
    """O5: enemies press on instead of camping (GP_AI_ADVANCE)."""

    def test_flag_lifts_the_crouch_halt_and_the_hold(self):
        gp = read("src/gameplay.c")
        self.assertIn("if (a->ai_flags & GP_AI_ADVANCE) return 0;", gp)
        self.assertIn("(a->ai_flags & GP_AI_HOLD) && !(a->ai_flags & GP_AI_ADVANCE)", gp)
        self.assertIn("#define GP_AI_ADVANCE 1024u", read("src/gameplay.h"))

    def test_hunt_tick_sets_it_within_100_m_or_in_the_zone(self):
        level = read("src/level.c")
        self.assertIn("#define FF_ADVANCE_WU 32.8f", level)   # 100 m at 3.048 m a wu
        tick = level[level.index("static void firefight_hunt_tick("):]
        tick = tick[:tick.index("\n}\n")]
        self.assertIn("a->ai_flags |= GP_AI_ADVANCE;", tick)
        self.assertIn("in_zone || d2t < FF_ADVANCE_WU * FF_ADVANCE_WU", tick)


class FallenAllies(unittest.TestCase):
    """O2: an ally under the kill plane is put back on its last ground alive, a downed one is revived there."""

    def test_killz_respawns_bots(self):
        level = read("src/level.c")
        killz = level[level.index("static void firefight_killz(void) {"):]
        killz = killz[:killz.index("\n}\n")]
        self.assertIn("continue;", killz[killz.index("okz_place(&okz_bot[bot]"):][:400])
        self.assertIn("firefight_bot_revive(b);", killz)


class DockShield(unittest.TestCase):
    def test_bake_row_and_shield(self):
        bake = read("tools/assets/arena_bake.py")
        self.assertIn("docks=[LIFEPOD_DOCKS]", bake)
        self.assertIn("SEAL_NO_PORTAL = 32767", bake)
        self.assertIn("out[key] = [q for q in out[key] if not (x0 <= q[0] <= x1 and y0 <= q[1] <= y1)]", bake)   # nobody spawns shut in


class PodBayShields(unittest.TestCase):
    """Contract 2 LIFEBOAT BAY (her report 2026-11-14, #343): the three lifepod channels are shut at their corridor mouths by hand-placed shields."""

    MOUTHS = ((-70.0, -68.25), (-67.5, -65.5), (-64.75, -63.0))   # open x at y 38.5, z 2.6 (probe of a10e.dcc)
    CHANNELS = ((-70.0, -68.25), (-67.25, -65.75), (-64.75, -63.25))   # open x at y 40 .. 43

    @classmethod
    def setUpClass(cls):
        import sys
        for p in (str(ROOT), str(ROOT / "tools" / "assets")):
            if p not in sys.path:
                sys.path.insert(0, p)
        import arena_bake
        cls.ab = arena_bake

    def test_row_carries_the_dock_and_the_three_shields(self):
        row = next(r for r in self.ab.ARENAS if r["contract"] == 2)
        self.assertEqual(row["docks"], [self.ab.LIFEPOD_DOCKS] + self.ab.POD_BAY_SHIELDS)
        self.assertEqual(len(self.ab.POD_BAY_SHIELDS), 3)

    def test_each_shield_spans_its_mouth_and_stays_inside_the_walls(self):
        for d, (lo, hi) in zip(self.ab.POD_BAY_SHIELDS, self.MOUTHS):
            self.assertEqual(d["n"], (0.0, 1.0))
            self.assertLessEqual(d["c"][0] - d["half"], lo + 0.1, d)   # covers the opening
            self.assertGreaterEqual(d["c"][0] + d["half"], hi - 0.1, d)
            self.assertLess(d["half"], (hi - lo) / 2 + 0.2, d)   # not into the pillars: no extra wall for the player to find
            self.assertLess(d["z0"], 2.04)
            self.assertGreater(d["z1"], 2.04 + 3.0)   # over the door height: no jump clears it

    def test_nothing_is_baked_behind_them(self):
        for d in self.ab.POD_BAY_SHIELDS:
            x0, y0, x1, y1 = d["keep_out"]
            self.assertTrue(x0 < d["c"][0] < x1 and y0 > d["c"][1] and y1 > 40.0, d)   # the channel from the mouth to the launch doors (y 43)

    def test_channels_are_no_go_cells_without_a_kill_volume(self):
        for d, (lo, hi) in zip(self.ab.POD_BAY_SHIELDS, self.CHANNELS):
            x0, y0, x1, y1 = d["nogo_rect"]
            self.assertTrue(y0 <= 39 and y1 >= 43 and x0 <= lo + 0.3 and x1 >= hi - 0.3, d)   # the cells cover the open channel (probe at z 2.6, y 40..43) from its mouth to the launch doors
        arena_file = read("src/firefight_arena_file.h")
        self.assertNotIn("n->boxes == 0", arena_file)   # a grid with no kill volume is a valid piece
        level = read("src/level.c")
        self.assertIn("(ff_allies.nogo && ff_allies.nogo->boxes)) return;", level)   # firefight_bots_steer stays on with keep-out cells only

    def test_staged_file_carries_the_seals(self):
        import struct
        raw = (ROOT / "tools/assets/outpost_arenas/a10.bin").read_bytes()
        for d in self.ab.POD_BAY_SHIELDS:
            rec = struct.pack("<7f", d["c"][0], d["c"][1], d["n"][0], d["n"][1], d["half"], d["z0"], d["z1"]) + struct.pack("<2h", 32767, -1)
            self.assertEqual(raw.count(rec), 1, "a10.bin is stale: run tools/assets/arena_bake.py")


class PitShield(unittest.TestCase):
    """Contract 3 CRASH SITE (her report 2026-10-29): the river pocket west of the landing zone is shut off by a hand-placed shield, so it cannot be walked into."""

    @classmethod
    def setUpClass(cls):
        import sys
        for p in (str(ROOT), str(ROOT / "tools" / "assets")):
            if p not in sys.path:
                sys.path.insert(0, p)
        import arena_bake
        cls.ab = arena_bake

    def row(self):
        return next(r for r in self.ab.ARENAS if r["contract"] == 3)

    def test_row_carries_the_shield(self):
        self.assertEqual(self.row()["docks"], [self.ab.PIT_SHIELD])

    def test_pit_is_behind_the_shield_and_the_bank_is_in_front(self):
        d = self.ab.PIT_SHIELD
        nx, ny = d["n"]
        def side(x, y):
            return (x - d["c"][0]) * nx + (y - d["c"][1]) * ny
        def along(x, y):
            return (x - d["c"][0]) * -ny + (y - d["c"][1]) * nx
        for x, y in ((9.37, -74.01), (10.0, -74.0), (11.0, -72.0), (12.0, -73.0), (10.0, -77.0)):   # her spot and the pocket's cells (collision floors 55.8 .. 56.8)
            self.assertLess(side(x, y), 0.0, (x, y))
            self.assertLessEqual(abs(along(x, y)), d["half"], (x, y))
        for x, y in ((14.0, -74.0), (13.0, -72.0), (16.0, -76.0)):   # the baked area's west edge
            self.assertGreater(side(x, y), 0.0, (x, y))
        self.assertLess(d["z0"], 55.8)
        self.assertGreater(d["z1"], 58.0 + 2.0)   # over the bank: no jump clears it

    def test_nothing_is_baked_behind_it(self):
        x0, y0, x1, y1 = self.ab.PIT_SHIELD["keep_out"]
        self.assertTrue(x0 <= 9.37 <= x1 and y0 <= -74.01 <= y1)
        self.assertLess(x1, 13.0)   # the area's west cells stay

    def test_staged_file_carries_the_seal(self):
        import struct
        d = self.ab.PIT_SHIELD
        raw = (ROOT / "tools/assets/outpost_arenas/a30.bin").read_bytes()
        rec = struct.pack("<7f", d["c"][0], d["c"][1], d["n"][0], d["n"][1], d["half"], d["z0"], d["z1"]) + struct.pack("<2h", 32767, -1)
        self.assertEqual(raw.count(rec), 1, "a30.bin is stale: run tools/assets/arena_bake.py")

    def test_lanes_honour_the_shield(self):
        level = read("src/level.c")
        sweep = level[level.index("static int ffsr_sweep("):]
        sweep = sweep[:sweep.index("\n}\n")]
        self.assertIn("ff_seal_trace(ff_world.bsp, a, b, FFSR_SWEEP_R, sn) < 1.0f", sweep)


if __name__ == "__main__":
    unittest.main()
