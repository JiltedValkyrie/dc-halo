"""#54 dev START POINT (F-DEBUG-START-POINTS): src/start_floor.h over the real collision BSPs (every __start point of c10, c20 and d40: Junior's 11-07 scan), the
nearest-floor pick on c10_interiorc (the lift_b shaft centre: its pit floor is 44 wu down, the room beside it the safe spot), and level.c's glue (the floor check once
after the quiet opening, the HOLD of the scripts' BSP switches, dev images only). The data parts read assets_build; skipped without them."""
import os
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
BSPS = {"c10": ["c10_exteriora", "c10_interiora", "c10_interiorb", "c10_interiorc", "c10_interiord", "c10_exteriorb"],
        "c20": ["c20_1", "c20_2", "c20_3", "c20_4"],
        "d40": ["d40a", "d40b", "d40c", "d40d", "d40e", "d40f", "d40g", "d40h", "d40_terrain", "d40_space"]}   # src/map.c order
# start_floor_check per point: 0 floor within 2 wu, 1 none (a fall), 2 feet in solid. Junior's scan: c10 interiora 44 / interiorc 43.7 / interiord 41 / exteriorb 54,
# c20_2/3/4 ~29 wu up; d40g in solid; d40h 3.7 up; d40f 2.05 (the 2 wu rule with its 0.05 margin keeps it: a 2 wu step down)
EXPECT = {("c10", "__start_0"): 0, ("c10", "__startalt_0"): 0, ("c10", "__start_1"): 1, ("c10", "__start_2"): 0, ("c10", "__start_3"): 1, ("c10", "__start_4"): 1,
          ("c10", "__start_5"): 1, ("c20", "__start_0"): 0, ("c20", "__startalt_0"): 0, ("c20", "__start_1"): 1, ("c20", "__start_2"): 1, ("c20", "__start_3"): 1,
          ("d40", "__start_0"): 0, ("d40", "__startalt_0"): 0, ("d40", "__start_1"): 0, ("d40", "__start_2"): 0, ("d40", "__start_3"): 0, ("d40", "__start_4"): 0,
          ("d40", "__start_5"): 0, ("d40", "__start_6"): 2, ("d40", "__start_7"): 1}

PROGRAM = r"""
#include <stdio.h>
#include <string.h>
#include "start_floor.h"
int main(int argc, char **argv) {
    if (argc < 2 || coll_load(argv[1])) return 2;
    if (argc > 2 && !strcmp(argv[2], "pick")) {   /* c10_interiorc: the shaft's box and the room's (cluster 3's centre, Lead 11-07) */
        const float feet[3] = { -18.05f, 18.74f, -24.37f };
        const float lo[2][3] = { { -21.0f, 15.7f, -70.0f }, { -46.2f, 39.1f, -40.0f } }, hi[2][3] = { { -15.1f, 21.7f, -20.0f }, { -40.2f, 45.1f, -30.0f } };
        float out[3] = { 0, 0, 0 }, z = 0;
        const int c = start_floor_pick(feet, lo, hi, 2, out), s = start_floor_column(-18.05f, 18.74f, -20.0f, -71.0f, &z);
        printf("%d %.2f %.2f %.2f %d %.2f\n", c, out[0], out[1], out[2], s, z);
        return 0;
    }
    float x, y, zz;
    while (scanf("%f %f %f", &x, &y, &zz) == 3) { const float f[3] = { x, y, zz }; float fz = 0; printf("%d\n", start_floor_check(f, &fz)); }
    return 0;
}
"""


def starts(m):
    """(name, x, y, z, bsp) of the __start points in the map's .dccp (the points table: 56 B rows {name[32], pos[3], yaw, pitch, bsp})."""
    d = (ROOT / "assets_build" / m / "campaign" / f"{m}.dccp").read_bytes()
    cnt = struct.unpack_from("<9I", d, 16)
    off = 64 + cnt[0] * 92 + cnt[1] * 12
    out = []
    for i in range(cnt[2]):
        name, x, y, z, _yaw, _pitch, bsp = struct.unpack_from("<32s3f2fI", d, off + 56 * i)
        name = name.split(b"\0")[0].decode()
        if name.startswith("__start"):
            out.append((name, x, y, z, bsp))
    return out


@unittest.skipUnless(CC, "needs a host compiler")
class StartFloor(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        src, cls.exe = Path(cls.tmp.name) / "t.c", Path(cls.tmp.name) / "t.exe"
        src.write_text(PROGRAM, encoding="utf-8")
        subprocess.run([CC, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-Dmemalign(a,n)=malloc(n)",
                        str(src), str(ROOT / "src/collision.c"), "-lm", "-o", str(cls.exe)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_every_start_point(self):
        ran = 0
        for m, names in BSPS.items():
            if not (ROOT / "assets_build" / m / "campaign" / f"{m}.dccp").exists():
                continue
            for name, x, y, z, bsp in starts(m):
                dcc = ROOT / "assets_build" / m / "bsp" / f"{names[bsp]}.dcc"
                if bsp >= len(names) or not dcc.exists():
                    continue
                got = int(subprocess.run([str(self.exe), str(dcc)], input=f"{x} {y} {z}\n", capture_output=True, text=True, check=True).stdout)
                self.assertEqual(got, EXPECT[(m, name)], (m, name, names[bsp]))
                ran += 1
        if not ran:
            self.skipTest("no built c10 / c20 / d40")

    def test_d40e_hold_drops_the_intro_teleports(self):
        """Parity b4 d40e start 4: the opening's teleports to player0_intro_base / player0_intro_done (no BSP, d40a's spots) have no floor in d40e (the hold acks
        them); __start_4 has one."""
        dccp, dcc = ROOT / "assets_build/d40/campaign/d40.dccp", ROOT / "assets_build/d40/bsp/d40e.dcc"
        if not dccp.exists() or not dcc.exists():
            self.skipTest("no built d40")
        d = dccp.read_bytes()
        cnt = struct.unpack_from("<9I", d, 16)
        off = 64 + cnt[0] * 92 + cnt[1] * 12
        pts = {}
        for i in range(cnt[2]):
            name, x, y, z, _yaw, _pitch, bsp = struct.unpack_from("<32s3f2fI", d, off + 56 * i)
            pts[name.split(b"\0")[0].decode()] = (x, y, z, bsp)
        def check(n):
            x, y, z, _ = pts[n]
            return int(subprocess.run([str(self.exe), str(dcc)], input=f"{x} {y} {z}\n", capture_output=True, text=True, check=True).stdout)
        for n in ("player0_intro_base", "player0_intro_done"):
            self.assertEqual(pts[n][3], 0xFFFFFFFF, n)   # no BSP: not this one
            self.assertNotEqual(check(n), 0, n)
        self.assertEqual(check("__start_4"), 0)

    def test_interiorc_picks_the_room_not_the_pit(self):
        dcc = ROOT / "assets_build/c10/bsp/c10_interiorc.dcc"
        if not dcc.exists():
            self.skipTest("no built c10")
        c, x, y, z, shaft, pit = subprocess.run([str(self.exe), str(dcc), "pick"], capture_output=True, text=True, check=True).stdout.split()
        self.assertEqual((int(c), float(x), float(y)), (1, -43.2, 42.1))
        self.assertAlmostEqual(float(z), -38.18, places=1)   # Junior: floor -38.18
        self.assertEqual(int(shaft), 1)
        self.assertLess(float(pit), -60.0)   # the shaft has a floor, the pit at -68.1: 44 wu down, never nearer than the room


class Glue(unittest.TestCase):
    LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")

    def test_dev_start_only(self):
        self.assertIn("if(q && q->bsp!=CAMPAIGN_NONE) { p=q; campaign.state.bsp=q->bsp; start_hold=start_floor_pending=(uint8_t)(START_POINT_TOOLS && menu_dev_image!=0); }", self.LEVEL)
        self.assertIn("start_hold=start_hold_rows=start_floor_pending=0;   /* #54: a normal start has none */", self.LEVEL)
        self.assertIn("if(loaded) start_hold=start_floor_pending=0;", self.LEVEL)
        self.assertEqual(self.LEVEL.count("start_hold=start_floor_pending=(uint8_t)"), 1)   # the only writer of a 1

    def test_parity_images_only(self):
        self.assertIn("#define START_POINT_TOOLS SERIAL_VERBOSE", self.LEVEL)   # Lead 11-07: a release level.o is byte-identical to the one before #54 (.text compared)
        self.assertEqual(self.LEVEL.count("START_POINT_TOOLS &&"), 5)   # the two holds, the floor call, the one writer of a 1 and the point kept for the check

    def test_hold_ignores_teleports_out_of_this_bsp(self):
        """Parity b4 d40e start 4: after the floor fix stood him on cluster 59, the mission script's teleport to a point outside the held BSP dropped him 30 wu into
        the void and the revert looped. While the hold lasts such a teleport is acked in place; one inside this BSP still runs."""
        ev = self.LEVEL[self.LEVEL.index("static int campaign_events(float dt) {"):]
        hold = ev.index("if(START_POINT_TOOLS && start_hold && e.type==CAMP_TELEPORT && e.arg<campaign.point_count && campaign.points[e.arg].bsp!=campaign.state.bsp && coll_loaded()")
        self.assertIn("&& start_floor_check(campaign.points[e.arg].pos,&hold_z)!=START_FLOOR_OK) {", ev[hold:hold + 400])   # only a point with no floor in this BSP
        self.assertLess(hold, ev.index("if(e.type==CAMP_TELEPORT) {"))   # before the teleport moves the camera
        block = ev[hold:ev.index("continue;", hold)]
        self.assertIn("if(campaign_ack(&campaign,e.id)<0) return -1;", block)
        self.assertIn('printf("START POINT HOLD: teleport ignored (script, point %lu, BSP %lu)\\n"', block)

    def test_fix_moves_the_body(self):
        """The frame's feet (the body) are cam less the eye: the fix writes cam and resets the fall, grounded and the walk velocity, as CAMP_TELEPORT (object_reset)."""
        fix = self.LEVEL[self.LEVEL.index("static void start_floor_fix(void) {"):]
        fix = fix[:fix.index("\n}\n")]
        self.assertIn("cam[0] = to[0]; cam[1] = to[1]; cam[2] = to[2] + 0.1f + eye;", fix)
        self.assertIn("player_fall = 0; player_grounded = 0; walk_vel[0] = walk_vel[1] = 0.0f;", fix)
        self.assertIn("player_fall=0;player_grounded=0;walk_vel[0]=walk_vel[1]=0.0f;   /* object_reset */", self.LEVEL)   # CAMP_TELEPORT's own reset, the same three
        loop = self.LEVEL[self.LEVEL.index("if(START_POINT_TOOLS && start_floor_pending) { start_floor_pending=0;start_floor_fix(); }"):]
        self.assertIn("fall_speed=player_fall;grounded=player_grounded;", loop[:6000])   # level_view's locals take the reset the same frame

    def test_skip_when_the_opening_moved_him(self):
        """Parity b4 d40b: the quiet opening's script teleported the player (it runs no physics: any move is a script's); the check then sent him to a dark cluster.
        start_floor_fix now checks only feet still at the START POINT (within START_FLOOR_MOVED)."""
        self.assertIn("#define START_FLOOR_MOVED 0.5f", (ROOT / "src/start_floor.h").read_text(encoding="utf-8"))
        self.assertIn("if(START_POINT_TOOLS && start_floor_pending) memcpy(start_floor_at,p->pos,12);", self.LEVEL)
        fix = self.LEVEL[self.LEVEL.index("static void start_floor_fix(void) {"):]
        fix = fix[:fix.index("\n}\n")]
        skip = fix.index("if (shz_mag_sqr3f(mx, my, mz) > START_FLOOR_MOVED * START_FLOOR_MOVED) {")
        self.assertIn("const float mx = feet[0] - start_floor_at[0], my = feet[1] - start_floor_at[1], mz = feet[2] - start_floor_at[2];", fix)
        self.assertLess(skip, fix.index("start_floor_check(feet, &z)"))   # before any check or move
        self.assertIn('printf("START POINT FLOOR: the opening moved the player to', fix)
        quiet = self.LEVEL[self.LEVEL.index("for(;opening_quiet && quiet_tick<CAMPAIGN_QUIET_TICKS;quiet_tick++) {"):]
        quiet = quiet[:quiet.index("}")]
        self.assertNotIn("player_", quiet)   # the quiet ticks move no player: scripts and events only
        set_at = self.LEVEL.index("if(START_POINT_TOOLS && start_floor_pending) memcpy(start_floor_at,p->pos,12);")
        self.assertLess(self.LEVEL.index("start_hold=start_floor_pending=(uint8_t)(START_POINT_TOOLS && menu_dev_image!=0);"), set_at)   # after the pick of p

    def test_hold(self):
        ev = self.LEVEL[self.LEVEL.index("static int campaign_events(float dt) {"):]
        hold = ev.index("if(START_POINT_TOOLS && start_hold && e.type==CAMP_BSP) {")
        self.assertLess(hold, ev.index("if(e.type==CAMP_BSP) { vehicle_switch_save(); return 2; }"))   # before the switch leaves the level
        self.assertIn("if(e.id&0x80000000u) start_hold=0;", ev)   # the player's volume switch ends the hold
        self.assertIn('printf("START POINT HOLD: bsp switch ignored (script, to BSP %lu)\\n"', ev)

    def test_floor_once_after_the_quiet_opening(self):
        at = self.LEVEL.index("if(START_POINT_TOOLS && start_floor_pending) { start_floor_pending=0;start_floor_fix(); }")
        self.assertLess(self.LEVEL.index('printf("START POINT: opening ran quiet'), at)
        self.assertLess(at, self.LEVEL.index("PROFILE_JOB(FP_SCRIPT, campaign_step(dt,cam));"))


if __name__ == "__main__":
    unittest.main()
