"""OUTPOST kill floor (src/outpost_killz.h, level.c firefight_killz): the numbers on the host, the REAL chunk loop of the BSP loader, and the wiring in level.c."""
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
NL = chr(10)


def level_source():
    return (ROOT / "src/level.c").read_text()


def chunk_loop(level):
    """The cluster box reset and the chunk loop of the loader, verbatim (the part that sizes the transform buffers from max_chunk_vertices)."""
    a = level.index("    for (uint32_t c = 0; c < counts[1]; c++) {" + NL + "        for (int k = 0; k < 3; k++) { cluster_lo[c][k] = 1e30f;")
    end = level.index('    free(vunpack); vunpack = NULL;', a)   # 2026-10-27: the render buffers are taken right after this loop
    return level[a:end]


@unittest.skipUnless(CC, "host compiler unavailable")
class NumbersCompiled(unittest.TestCase):
    def test_header_and_the_real_chunk_loop(self):
        with tempfile.TemporaryDirectory() as directory:
            code = Path(directory) / "chunk_code.inc"
            code.write_text(chunk_loop(level_source()))
            exe = Path(directory) / "t.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Wmisleading-indentation", '-DCHUNK_CODE="chunk_code.inc"', "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", directory,
                            str(ROOT / "tests/outpost_killz_test.c"), "-o", str(exe)], check=True, capture_output=True, text=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout)
        self.assertIn("0 failures", run.stdout)


class Numbers(unittest.TestCase):   # pure Python: runs without a compiler
    def test_the_loop_has_no_statement_inside_an_unbraced_if(self):
        loop = chunk_loop(level_source())
        self.assertNotIn("bsp_lowest_z", loop)
        self.assertRegex(loop, r"if \(chunks\[i\]\.vertex_count > max_chunk_vertices\)" + NL + r"\s+max_chunk_vertices = chunks\[i\]\.vertex_count;")

    def test_arena_floors_are_pinned_for_the_four_ce_arenas(self):
        """The numbers (measured with the real collision, tests need no build): ground probed under the circle every 2 wu / the baked cells' lowest z -> the floor (4 wu lower).
        BEACHHEAD -0.64 / -0.38 -> -4.64; HIGH GROUND 2.63 / 21.83 -> -1.37 (the plateau is at 22, the circle also holds ground down to 2.63); ICEFALL -1.04 / -0.92 -> -5.04;
        WHITEOUT -1.79 / -1.77 -> -5.79. The chunk boxes alone would give -10.00, -185.05, -5.14, -7.56. The Halo 2 arenas (picks 12-15) use the same probe and baked cells."""
        pinned = {"BEACHHEAD": (-0.64, -4.64), "HIGH GROUND": (2.63, -1.37), "ICEFALL": (-1.04, -5.04), "WHITEOUT": (-1.79, -5.79)}
        for name, (ground, floor) in pinned.items():
            self.assertAlmostEqual(ground - 4.0, floor, places=2, msg=name)
            self.assertLess(floor, ground)
        self.assertEqual(sorted(pinned), sorted(["BEACHHEAD", "HIGH GROUND", "ICEFALL", "WHITEOUT"]))
        arenas = (ROOT / "src/firefight_arenas.h").read_text()
        for name in pinned:
            self.assertIn('"' + name + '"', arenas)

    def test_the_chunk_fallback_numbers_of_the_built_levels(self):
        """Fallback only (neither the probe nor the baked cells found ground): the lowest chunk box touching the circle, built b30a / c40_a (skipped when not built)."""
        want = {("b30", "b30a", -61.75, -13.75): -6.00, ("b30", "b30a", 28.75, -15.75): -181.05, ("c40", "c40_a", 46.84, -42.34): -1.14, ("c40", "c40_a", 162.84, -114.84): -3.56}
        for (folder, name, cx, cy), low in want.items():
            path = ROOT / "assets_build" / folder / "bsp" / (name + ".dcb")
            if not path.exists():
                self.skipTest(f"{name} not built")
            data = path.read_bytes()
            counts = struct.unpack_from("<7I", data, 8)
            offs = struct.unpack_from("<7I", data, 64)
            best = 1e30
            for i in range(counts[2]):
                o = offs[2] + i * 48
                lo = struct.unpack_from("<3f", data, o + 20)
                hi = struct.unpack_from("<3f", data, o + 32)
                dx = max(lo[0] - cx, 0, cx - hi[0])
                dy = max(lo[1] - cy, 0, cy - hi[1])
                if dx * dx + dy * dy <= 22.0 * 22.0:
                    best = min(best, lo[2])
            self.assertAlmostEqual(best, low, places=1, msg=(name, cx, cy))


class Wiring(unittest.TestCase):
    def setUp(self):
        self.level = level_source()
        start = self.level.index("static void firefight_killz(void) {")
        self.fn = self.level[start:self.level.index(NL + "}" + NL, start)]

    def test_runs_every_firefight_tick_on_a_real_level_only(self):
        self.assertIn("    firefight_unstick();" + NL + "    firefight_killz();", self.level)
        self.assertIn("if (!ff_world.bsp || ff.over) return;", self.fn)

    def test_the_floor_is_the_arena_ground_probe(self):
        floor = self.level[self.level.index("static float firefight_killz_floor(void) {"):]
        floor = floor[:floor.index(NL + "}" + NL)]
        self.assertIn("okz_probe_circle(ox, oy, r, 2.0f, okz_ground_probe, NULL)", floor)
        self.assertIn("ar->drive[i][2] < lowest", floor)   # the baked cells too
        self.assertLess(floor.index("okz_probe_circle"), floor.index("okz_lowest_circle"))   # the chunk boxes only as the fallback
        self.assertIn("if (lowest >= OKZ_NONE * 0.5f && chunks && counts[2])", floor)
        self.assertIn("okz_floor_z = okz_floor_deep(okz_floor(lowest), okz_spot_low(ar));", floor)   # #398: never more than OKZ_DEEP_WU under the baked cells
        spot = self.level[self.level.index("static float okz_spot_low("):]
        spot = spot[:spot.index(NL + "}" + NL)]
        for kind in ("starts", "spawns", "vehicles", "drive", "ring"):
            self.assertIn("ar->" + kind + "[i][2] < low", spot)   # the five baked cell lists, the same as the probe fallback above

    def test_killz_is_defined_after_combat_world(self):
        """It uses combat_world (a static const defined late): a forward declaration of the function, the body after actor_fall_kills."""
        self.assertIn("static void firefight_killz(void);", self.level)
        self.assertGreater(self.level.index("static void firefight_killz(void) {"), self.level.index("static const gameplay_world_t combat_world="))

    def test_enemies_are_killed_in_place_and_counted(self):
        self.assertIn("gameplay_damage_actor(&gameplay, i, 1.0e6f, &combat_world);", self.fn)
        kill = self.level[self.level.index("static void firefight_kill(uint32_t id) {"):]
        self.assertIn("ff_wave_kill_weighted(&ff.wave", kill)

    def test_player_and_bots_are_put_on_their_last_ground_first(self):
        place = self.fn.index("okz_place(&okz_player, NULL, to)")
        self.assertLess(place, self.fn.index("gameplay_damage_player(&gameplay, 10000.0f, &combat_world);"))
        self.assertIn("okz_place(&okz_bot[bot], &okz_player, to)", self.fn)
        self.assertLess(self.fn.index("okz_place(&okz_bot[bot]"), self.fn.index("gameplay_damage_actor"))
        helper = self.level[self.level.index("static void firefight_killz_player_to("):]
        helper = helper[:helper.index(NL + "}" + NL)]
        self.assertIn("memcpy(gameplay.player_pos, feet, 12);", helper)   # the PLAYER_DEAD event, ffa_player_died and the revive circle read player_pos
        self.assertIn("cam[2] = feet[2] + coll_eye_offset(player_head);", helper)

    def test_bot_grounded_is_the_movers_state(self):
        self.assertIn("amove_on() && !amove_airborne((unsigned)i)", self.fn)
        self.assertNotIn("a->vel[2] > -0.02f", self.fn)

    def test_a_bot_that_the_fall_kill_got_first_is_moved_back(self):
        self.assertIn("ff_allies.bot[b].state == FFA_DOWNED && okz_below(ff_allies.bot[b].pos[2], floor_z)", self.fn)
        self.assertIn("ff_allies.player_state == FFA_DOWNED && okz_below(ff_allies.player_v.pos[2], floor_z)", self.fn)

    def test_a_sunken_vehicle_kills_its_riders(self):
        self.assertIn("if (!v->created || !okz_below(v->com[2], floor_z)) continue;", self.fn)
        self.assertIn("vehicle_riders_die(vi);", self.fn)
        self.assertLess(self.fn.index("firefight_killz_player_to(to);" + NL + "        vehicle_riders_die(vi);"), len(self.fn))


if __name__ == "__main__":
    unittest.main()
