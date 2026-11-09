"""F-MP-PLAYTRACE (#40; tools/assets/mp_playtrace.py): her play trace against the bot nav graph, on a synthetic graph and trace.
Graph: 0 (0 0 0) <-> 1 (2 0 0) walk; 2 (4 0 0) on the floor but unlinked from 1; 3 (2 2 1.5) a ledge, 4 (6 0 -2) a pit, both unlinked. The trace walks 0 -> 1 (a link:
nothing), 1 -> 2 and back (WALK x2), jumps 1 -> 3 (JUMP), respawns, falls 2 -> 4 (DROP), then a teleporter-length move to (40 0 0) (no pair; a coverage gap).
Run: python -m unittest tests.test_mp_playtrace"""
import math
import os
import shutil
import subprocess
import sys
import tempfile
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
        wline = pt.encode_sample(0x1234, (1.0, 2.0, 3.0), 0.0, 0.0, 0, 1, weapon=0x0C)
        self.assertEqual(len(wline) + 1, 39)
        (w,), _, _ = pt.parse([wline])
        self.assertEqual((w[0], w[6]), (0x1234, 12))
        self.assertIsNone(pt.parse_all([line])["samples"][0][6])   # a 36 B row: no weapon field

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

    def test_play_rows_table(self):
        """#169: PI / PV / PD / W rows read into the play report; the old 36 B PT rows still parse (no weapon, no play rows)."""
        lines = [pt.encode_sample(0, (0, 0, 0), 0.0, 0.0, 0, 1, weapon=3), pt.encode_sample(7, (0, 0, 0), 0.0, 0.0, 0, 1),
                 pt.encode_event(7, "W"), "PI 0005 03 3c 0010 0020 0008", "PV 000c 00 02", "PV 0028 ff ff", "PD 001e 0040 12c4 ffff 14"]
        p = pt.parse_all(lines)
        self.assertEqual([s[6] for s in p["samples"]], [3, None])
        self.assertEqual(p["events"], [(7, "W")])
        self.assertEqual(p["pickups"], [(5, 3, 60, (1.0, 2.0, 0.5))])
        self.assertEqual(p["vehicles"], [(12, 0, 2), (40, None, None)])
        self.assertEqual(p["dwells"], [(30, (4.0, 300.25, -0.0625), 20)])
        text = pt.play_table("synthetic", p)
        self.assertTrue(text.startswith("synthetic: play rows: pickups 1 (kind 3 x1), vehicle rows 2, dwells 1, weapon switches 1, samples with a weapon byte 1 (kinds 3x1)"))
        self.assertIn("  VEH tick 40: on foot", text)
        self.assertIn("  DWELL tick 30 at (4.0 ", text)
        self.assertIn(" for 20 s or more", text)
        q = pt.parse_all([pt.encode_event(1, "F", 3), pt.encode_event(2, "F", 12), pt.encode_event(3, "F", 30), pt.encode_event(4, "W", 0xFF), pt.encode_event(5, "J")])
        self.assertEqual(q["ranges"], [(1, "F", 3), (2, "F", 12), (3, "F", 30), (4, "W", None)])   # #169: dd on F / W; FF none; J has none
        self.assertEqual(len(q["events"]), 5)
        self.assertIn("  RANGE at fire: n 3, median 12 wu, p25 3, p75 30 (close < 5: 1, far > 20: 1)", pt.play_table("s", q))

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


CC = shutil.which(os.environ.get("CC", "gcc"))
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
GAME = r"""
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define MP_MAX_PLAYERS 2
typedef struct { float pos[3], vel[3]; int8_t team; uint8_t alive, firing; } mp_body_t;
typedef struct { struct { struct { int32_t tick; int count; } game; } match; mp_body_t body[2]; } mp_run_t;
#define WPN_TYPES 12
static struct { unsigned kind; } weapon;
static int player_grounded = 1, crouch_latched, player_vehicle = -1, player_seat = -1;
static int32_t mp_human_fired;
static float yaw, pitch;
static mp_run_t *mp_run;
static float shz_fmodf(float a, float b) { return fmodf(a, b); }
static float shz_floorf(float x) { return floorf(x); }   /* SH4ZAM's trunc - 1 below: the same for finite x */
static float shz_sqrtf(float x) { return sqrtf(x); }
typedef struct { float x, y, z; } shz_vec3_t;
static shz_vec3_t shz_vec3_init(float x, float y, float z) { shz_vec3_t v = { x, y, z }; return v; }
static float shz_vec3_distance_sqr(shz_vec3_t a, shz_vec3_t b) { float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z; return dx * dx + dy * dy + dz * dz; }   /* SH4ZAM's, on the host */
@BLOCK@
int main(void) {
    static mp_run_t run;
    mp_body_t *b = &run.body[0];
    mp_run = &run;
    weapon.kind = 1;
    run.match.game.count = 2;
    run.body[1].alive = 1; run.body[1].team = 1; run.body[1].pos[0] = -12.5f; run.body[1].pos[1] = 310.75f;   /* #169: an enemy 10.5 wu off at the burst (tick 9) */
    b->alive = 1; b->pos[0] = -12.5f; b->pos[1] = 300.25f; b->pos[2] = -0.0625f; yaw = -1.0f; pitch = -0.5f;
    for (int32_t t = 0; t < 700; t++) {
        run.match.game.tick = t;
        if (t == 3) { player_grounded = 0; b->vel[2] = 2.0f; }   /* a jump */
        if (t == 5) mp_playtrace_pickup(3, 60, (const float[3]){ 1.0f, 2.0f, 0.5f });   /* #169 PI: kind 3, amount 60 at the feet */
        if (t == 9) { player_grounded = 1; b->vel[2] = 0.0f; crouch_latched = 1; mp_human_fired = 10; b->firing = 1; }   /* land, crouch, a burst */
        if (t == 10) mp_human_fired = 12;   /* the same burst: no row */
        if (t == 12) { player_vehicle = 0; player_seat = 2; b->pos[0] = 3000.0f; yaw = 7.0f; pitch = 2.0f; }   /* #169 PV: slot 0 seat 2; past the int16 range, a full turn, past the clamp */
        if (t == 15) weapon.kind = 5;   /* #169 PE W, and the PT weapon byte from here */
        if (t == 20) b->alive = 0;
        if (t == 30) { b->alive = 1; b->pos[0] = 4.0f; }
        if (t == 40) { player_vehicle = -1; player_seat = -1; }   /* #169 PV on foot */
        mp_playtrace_tick(&run);
    }
    return 0;
}
"""


@unittest.skipUnless(CC, "needs a host compiler")
class InGameRows(unittest.TestCase):
    """src/level.c mp_playtrace_tick, sliced and compiled on the host over a stub match: its rows are what this tool parses."""

    def test_rows_parse(self):
        start = LEVEL.index("#define MP_PLAYTRACE_TICKS")
        block = LEVEL[start:LEVEL.index("#endif", start)]
        with tempfile.TemporaryDirectory() as tmp:
            c, exe = Path(tmp) / "pt.c", Path(tmp) / "pt.exe"
            c.write_text(GAME.replace("@BLOCK@", block), encoding="utf-8")
            subprocess.run([CC, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", str(c), "-lm", "-o", str(exe)], check=True)
            lines = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.splitlines()
        self.assertTrue(all(len(l) + 1 == 39 for l in lines if l.startswith("PT ")))   # 36 B before #169 + the weapon byte
        self.assertTrue(all(len(l) + 1 == 29 for l in lines if l.startswith("PI ")))
        self.assertTrue(all(len(l) + 1 == 14 for l in lines if l.startswith("PV ")))
        self.assertTrue(all(len(l) + 1 == 26 for l in lines if l.startswith("PD ")))
        p = pt.parse_all(lines)
        self.assertEqual(p["events"], [(3, "J"), (9, "L"), (9, "C"), (9, "F"), (15, "W"), (20, "D"), (30, "S")])
        self.assertEqual(p["ranges"], [(9, "F", 10), (15, "W", None)])   # #169: 10.5 wu whole; at 15 she is 3000 wu off (FF)
        self.assertTrue(all(len(l) + 1 == 10 for l in lines if l.startswith("PE ") and l[8] in "JCLDS"))
        self.assertTrue(all(len(l) + 1 == 13 for l in lines if l.startswith("PE ") and l[8] in "FW"))
        self.assertEqual([s[0] for s in p["samples"]], [0, 7, 14] + list(range(30, 700, 7)))   # every 7 ticks, none while dead, the next at the spawn
        self.assertEqual(p["pickups"], [(5, 3, 60, (1.0, 2.0, 0.5))])
        self.assertEqual(p["vehicles"], [(12, 0, 2), (40, None, None)])
        self.assertEqual(p["dwells"], [(30, (4.0, 300.25, -0.0625), 20)])   # 3 wu from the spawn for 20 s, once; the teleport and the death reset it
        self.assertEqual(p["stuck"], [])
        s = p["samples"][0]
        for got, want in zip(s[1], (-12.5, 300.25, -0.0625)):
            self.assertAlmostEqual(got, want, places=6)
        self.assertAlmostEqual(s[2], 2.0 * math.pi - 1.0, delta=2.0 * math.pi / 256.0)   # yaw wrapped to 0..2 pi
        self.assertAlmostEqual(s[3], -0.5, delta=pt.PITCH_STEP)
        self.assertEqual((s[4], s[5], s[6]), (0, True, 1))
        self.assertEqual((p["samples"][1][4], p["samples"][1][5]), (0, False))   # in the air
        s = p["samples"][2]
        self.assertTrue(s[5])   # landed
        self.assertAlmostEqual(s[1][0], 32767 * pt.POS_STEP, places=6)   # clamped, not wrapped
        self.assertAlmostEqual(s[2], 7.0 - 2.0 * math.pi, delta=2.0 * math.pi / 256.0)
        self.assertAlmostEqual(s[3], 127 * pt.PITCH_STEP, places=6)
        self.assertEqual(s[4], 1 | 2 | 4)   # crouch, firing, in a vehicle
        self.assertEqual(s[6], 1)           # the weapon before the switch at 15
        self.assertAlmostEqual(p["samples"][3][1][0], 4.0, places=6)
        self.assertEqual(p["samples"][3][6], 5)   # after the switch

    def test_verbose_images_only(self):
        step = LEVEL[LEVEL.index("static void mp_level_step(mp_run_t *r) {"):]
        self.assertIn("#if SERIAL_VERBOSE\n    mp_playtrace_tick(r);", step[:step.index("for (int b = 0; b + 1 < n && b < MP_LEVEL_BOTS; b++)")])
        self.assertIn("#if SERIAL_VERBOSE\n/* F-MP-PLAYTRACE", LEVEL)
        self.assertEqual(LEVEL.count("mp_playtrace_tick(r);"), 1)
        hook = LEVEL.index("mp_playtrace_pickup(pickup.kind, pickup.amount, feet);")
        self.assertIn("#if SERIAL_VERBOSE && DCE_MULTIPLAYER\n", LEVEL[hook - 160:hook])   # #169: the pickup row is PARITYTEST MP only
        self.assertIn("#endif", LEVEL[hook:hook + 250])


if __name__ == "__main__":
    unittest.main()
