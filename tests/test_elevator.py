"""The lift carry (her blocker report, c10 c10_exteriora, device lift_a: the Chief bounced on the descending platform and fell through).

OpenCE keeps a biped on an elevator platform: a biped whose collision touched a machine of an elevator definition remembers it for 60 ticks (bipeds.c :3003-3030, :4000-4010) and
the machine translates every such biped by its elevator node's displacement each tick (device_machines.c :304-345). The port had no carry, so a platform that descends faster than
gravity pulls left the rider in the air; he landed on it at several wu/s, took FALL damage and bounced. src/elevator.h is the rule, level.c lift_contact / lift_carry /
devices_refresh_poses apply it; tests/elevator_test.c includes that block of level.c as it is, over stand-ins for the model and the pose, and rides the platform down and up.
"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which("gcc")


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class WiringTests(unittest.TestCase):
    def test_the_rule_is_applied_in_the_frame_order(self):
        level = read("src/level.c")
        self.assertIn('#include "elevator.h"', level)
        frame = level[level.index("lift_contact(feet,"):]
        frame = frame[:frame.index("stuck_watch_doors();")]
        order = [frame.index(x) for x in ("lift_contact(", "devices_update(&devices,dt,list,listed)", "devices_refresh_poses(0);", "lift_carry(cam,feet);")]
        self.assertEqual(order, sorted(order))   # contact before the devices move, the carry after their poses
        self.assertIn("elevator_clear(&player_lift);", level)
        restore = level[level.index("devices=checkpoint.doors;weapon=checkpoint.weapon;"):][:400]
        self.assertIn("elevator_clear(&player_lift);", restore)   # the 60 tick memory is not in the snapshot

    def test_the_elev_row_is_once_per_start_and_stop(self):
        """#36: Parity reads a lift's start / stop from the serial log: one row per transition of an elevator machine, 64 a level, never per frame."""
        dev = read("src/devices.c")
        self.assertIn('"ELEV dev %u start pos %.3f -> target %.3f, tick %u' + chr(92) + 'n"', dev)
        self.assertIn('"ELEV dev %u stop pos %.3f, target %.3f, tick %u' + chr(92) + 'n"', dev)
        self.assertIn("if (dev->elevator) elevator_log(d, i, dev);", dev)
        self.assertIn("if (!moving == !was || elev_rows >= 64) return;", dev)   # a row only when the moving state flips
        self.assertIn("elev_rows = 0;", dev)   # the budget is per level (devices_init)
        self.assertLess(dev.rindex("#if SERIAL_VERBOSE", 0, dev.index("static void elevator_log")), dev.index("static void elevator_log"))   # the row is behind SERIAL_VERBOSE (PARITYTEST only, Lead 2026-11-07)
        self.assertIn("#if SERIAL_VERBOSE" + chr(10) + "            if (dev->elevator) elevator_log(d, i, dev);" + chr(10) + "#endif", dev)   # and so is the call

    def test_header_constants(self):
        header = read("src/elevator.h")
        self.assertIn("#define ELEVATOR_STICKY_TICKS 60", header)   # bipeds.c :4008
        # a normal lift: the touch of every build before d57637e4, unchanged (#36, her order: the pistons are the special case)
        self.assertIn("           feet_bottom[2] >= world_lo[2] - 0.2f && feet_bottom[2] <= world_hi[2] + 0.35f;", header)
        # the d40 pistons only: standing on the top
        self.assertIn("#define ELEVATOR_TOP_BELOW 0.05f", header)
        self.assertIn("#define ELEVATOR_PISTON_BELOW 0.30f", header)   # over the head floor: the head's floor 0.25 under the padded top (Junior's lift table)
        self.assertIn("#define ELEVATOR_TOP_ABOVE 0.35f", header)
        self.assertIn("if (elevator_over_head(feet_bottom, world_lo, world_hi)) return ELEVATOR_PISTON_BELOW;", header)   # the rest of the box and the ring keep TOP_BELOW (d40e walkway beside the head)
        self.assertIn("#define ELEVATOR_PISTON_HEAD_X 0.5f", header)   # the head floor, Lead's ruling (strip scan: walkway inside the padded box)
        self.assertIn("#define ELEVATOR_PISTON_HEAD_Y 4.7f", header)
        self.assertIn("below >= 0.0f && feet_bottom[2] >= world_hi[2] - below && feet_bottom[2] <= world_hi[2] + ELEVATOR_TOP_ABOVE", header)
        self.assertIn("static inline int elevator_top_touching(", header)
        self.assertIn("elevator_still_riding", header)
        self.assertNotIn("ELEVATOR_TOP_BELOW_IN", header)
        self.assertNotIn("elevator_below", header)

    def test_the_top_rule_is_the_d40_pistons_only(self):
        level = read("src/level.c")
        self.assertIn("static int lift_top_only(int device) { return map_current() == MAP_D40 && device >= 0 && device <= 5; }", level)   # d40 devices 0-5 (Junior's inventory: model 2215; device 16 is a normal elevator)
        self.assertIn("#define LIFT_TOP(id) (lift_dev[id] && lift_top_only((int)(id)))", level)
        self.assertIn("lift_contact(feet,campaign_mode && walk_mode && !cinema_mode && !gameplay.player.dead && player_vehicle<0,grounded)", level)
        self.assertIn("const float feet_low[3]={feet_bottom[0],feet_bottom[1],feet_bottom[2]-COLL_RADIUS};", level)   # a lift: the old contact point, a radius under the sole
        self.assertIn("if(LIFT_TOP(box->id) ? grounded && elevator_top_touching(feet_bottom,COLL_RADIUS,box->world_lo,box->world_hi) : elevator_touching(feet_low,COLL_RADIUS,box->world_lo,box->world_hi)) touched=box->id;", level)
        self.assertIn("if(elevator_carries(&player_lift,(int)id) && (!LIFT_TOP(id) || lift_rider_over(id,feet_bottom,d)))", level)
        self.assertIn("if(LIFT_TOP(id) && amove_on() && amove_airborne((unsigned)s)) continue;", level)
        self.assertIn("if(LIFT_TOP(id) ? elevator_top_touching(a->pos,0.3f,old_lo,old_hi) : elevator_touching(a->pos,0.3f,old_lo,old_hi)) {", level)
        self.assertIn("DEPARTURE", read("src/elevator.h"))


@unittest.skipUnless(CC, "host gcc not installed")
class HostTests(unittest.TestCase):
    def test_a_rider_goes_down_and_up_with_the_lift(self):
        level = read("src/level.c")
        start = level.index("/* ELEVATORS (src/elevator.h")
        end = level.index("/* object_create / object_destroy (hs_library_external.c:451")
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "level_elevator_block.h").write_text(level[start:end], encoding="utf8")
            exe = Path(tmp) / "elevator_test.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-Wno-unused-variable", "-Dmemalign(a,n)=malloc(n)",
                            "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", tmp, str(ROOT / "tests/elevator_test.c"),
                            str(ROOT / "src/devices.c"), str(ROOT / "src/collision.c"), str(ROOT / "src/gameplay.c"), str(ROOT / "src/weapon.c"),
                            str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True, cwd=ROOT, env=dict(os.environ, TEMP=tmp, TMPDIR=tmp))
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("elevator: ok", run.stdout)


@unittest.skipUnless((ROOT / "assets_build/d40/campaign/inventory.json").exists() and (ROOT / "assets_build/d40/campaign/doorcoll.pak").exists(), "d40 not built")
class D40PistonData(unittest.TestCase):
    """level.c lift_top_only names d40 devices 0-5 the engine pistons, and elevator.h's head floor (ELEVATOR_PISTON_HEAD_X / _Y) is sized from their part box: a rebake that moves the
    pistons to other device ids, or changes the piston model, fails here instead of silently giving the wrong lift the piston rule (#36, Lead / Parity 2026-11-07)."""

    def test_devices_0_to_5_are_the_six_engine_pistons(self):
        import json
        inv = json.loads((ROOT / "assets_build/d40/campaign/inventory.json").read_text(encoding="utf8"))
        names = [n["name"] for n in inv["object names"][:6]]   # device id = object name index (devices.h DEVICE_NAMES == CAMPAIGN_MAX_OBJECTS)
        self.assertEqual(names, ["enc5_1_pistons1", "enc5_1_pistons2", "enc5_1_pistons3", "enc5_1_pistonn3", "enc5_1_pistonn2", "enc5_1_pistonn1"])
        palette = [e["name"]["path"] if isinstance(e["name"], dict) else "" for e in inv["machine palette"]]
        piston = [i for i, path in enumerate(palette) if path.endswith("\\engine piston\\engine piston")]
        self.assertEqual(len(piston), 1, palette)
        placed = sorted((i, m["name"]) for i, m in enumerate(inv["machines"]) if m["type"] == piston[0])
        self.assertEqual(placed, [(28, 0), (29, 1), (30, 2), (31, 3), (32, 4), (33, 5)])   # scenario machine idx 28-33, names 0-5, and no other engine piston
        level = read("src/level.c")
        self.assertIn("return map_current() == MAP_D40 && device >= 0 && device <= 5;", level)

    def test_the_head_floor_fits_the_piston_box(self):
        import struct
        import sys
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import convert_campaign as cc
        pack = cc.Pack(ROOT / "assets_build/d40")
        scen = next(pack.node(i) for i, t in pack.tags.items() if t.cls == "scnr")
        model = next(pack.dep(pack.node(pack.dep(e, "name")), "model") for e in scen["machine palette"]
                     if pack.dep(e, "name") != cc.NONE and pack.tags[pack.dep(e, "name")].path.endswith("\\engine piston\\engine piston"))
        blob = (ROOT / "assets_build/d40/campaign/doorcoll.pak").read_bytes()
        count = struct.unpack_from("<I", blob, 4)[0]
        entries = {t: (f, c) for t, f, c in (struct.unpack_from("<3I", blob, 8 + 12 * i) for i in range(count))}
        self.assertIn(model, entries)   # the piston has its own collision model (doorcoll.pak)
        first, parts = entries[model]
        self.assertEqual(parts, 1)
        lo_hi = struct.unpack_from("<6f", blob, 8 + 12 * count + 88 * first + 64)   # door_coll_part_t (88 B): to_node[12], offset, size, node, pad, lo[3], hi[3]
        half_x, half_y = (lo_hi[3] - lo_hi[0]) / 2 + 0.1, (lo_hi[4] - lo_hi[1]) / 2 + 0.1   # the padded part box (level.c add_door_boxes: 0.1 each side)
        header = read("src/elevator.h")
        head_x = float(re.search(r"#define ELEVATOR_PISTON_HEAD_X ([0-9.]+)f", header).group(1))
        head_y = float(re.search(r"#define ELEVATOR_PISTON_HEAD_Y ([0-9.]+)f", header).group(1))
        self.assertAlmostEqual(half_x - head_x, 0.325, delta=0.01)   # the strip Lead measured: 0.325 each side in x
        self.assertAlmostEqual(half_y - head_y, 0.19, delta=0.02)    # about 0.19 each end in y
        self.assertLess(head_x, half_x - 0.1)                        # the head floor lies inside the unpadded part
        self.assertLess(head_y, half_y - 0.1)


if __name__ == "__main__":
    unittest.main()
