"""VEHICLES P4: the AI ground driver (src/vehicle_ai.c) on the host.

tests/vehicle_ai_test.c runs the driver kinds (ai/actors.c :1588-1636), actor_move_calculate_movement against hand computed OpenCE numbers
(ai/actor_moving.c :2387, :2931, :1110), the Warthog's driver that never drives, and a Ghost driven to a point and sidestepping. The blob is
assets_build/b30/vehicles.bin repacked as DCVH v3 with the Ghost's driver row from its vehi tag (b40 / b30, read with tools/assets/halotags.py on
2026-10-24: ai sideslip distance 6, ai steering maximum 0, ai throttle maximum 0, ai oversteering bounds 0 / 0, ai pathfinding radius 0.8), so the
test needs no re-export. docs/archive/feature/VEHICLES.md "AI ground drivers" is the record.
"""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
B30 = ROOT / "assets_build/b30/vehicles.bin"
CC = shutil.which(os.environ.get("CC", "gcc"))
BASE = ["-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include")]
GHOST_DRIVER = {"ai_sideslip_distance": 6.0, "ai_steering_max_angle": 0.0, "ai_throttle_max": 0.0, "ai_oversteer_lo": 0.0, "ai_oversteer_hi": 0.0,
                "ai_pathfinding_radius": 0.8}
WARTHOG_DRIVER = {"ai_pathfinding_radius": 1.0}
BANSHEE_DRIVER = {"ai_steering_max_angle": 0.6981317, "ai_oversteer_lo": 0.0349066, "ai_oversteer_hi": 0.5235988, "ai_pathfinding_radius": 1.8}


def v3_blob():
    import export_vehicles as ev
    model = ev.unpack(B30.read_bytes())
    for t in model["types"]:
        path = t["path"]
        t.update(GHOST_DRIVER if path.endswith("ghost\\ghost") else WARTHOG_DRIVER if path.endswith("warthog\\warthog") else
                 BANSHEE_DRIVER if path.endswith("banshee\\banshee") else {})
    return ev.pack(model)


@unittest.skipUnless(CC, "host compiler unavailable")
@unittest.skipUnless(B30.exists(), "b30 vehicles.bin not built")
class GroundDriverTests(unittest.TestCase):
    def run_flags(self, name, flags):
        with tempfile.TemporaryDirectory() as directory:
            blob = Path(directory) / "vehicles_v3.bin"
            blob.write_bytes(v3_blob())
            exe = Path(directory) / name
            subprocess.run([CC, *BASE, *flags, str(ROOT / "tests/vehicle_ai_test.c"), "-lm", "-o", str(exe)], check=True, capture_output=True, text=True)
            run = subprocess.run([str(exe), str(blob)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn(" 0 failures", run.stdout, run.stdout)
        return run.stdout

    def test_dc_math_flags(self):
        print("\n" + self.run_flags("ai_fast", ["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"]))

    def test_strict_math(self):
        self.run_flags("ai_strict", [])

    def test_v2_file_still_loads(self):
        """A v2 vehicles.bin (every map built before P4) loads with no driver table: the Ghost then drives without sidestepping."""
        import export_vehicles as ev
        import struct
        if struct.unpack_from("<H", B30.read_bytes(), 4)[0] >= 3:   # the built b30 is DCVH v4 (VERSION 4, 9c AIM) with its own driver rows: no v2 file exists to read
            self.skipTest("assets_build/b30/vehicles.bin is past v2 (rebuilt since P4)")
        back = ev.unpack(B30.read_bytes())
        self.assertNotIn("ai_sideslip_distance", back["types"][0])
        again = ev.unpack(v3_blob())
        ghost = next(t for t in again["types"] if t["path"].endswith("ghost\\ghost"))
        self.assertAlmostEqual(ghost["ai_sideslip_distance"], 6.0)


class SourceRules(unittest.TestCase):
    def test_level_glue_and_the_campaign_warthog(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("vehicle_ai_frame(", level)
        self.assertIn("vehicle_ai_reset()", level)
        # HOGDRV (Halo: DCE DEPARTURE, FIREFIGHT / OUTPOST only): the campaign installs no departure kind. The only non-NULL install is FIREFIGHT's, in
        # level_firefight right after FF_MODE_SET(1), and the run's end puts NULL back
        # right after FF_MODE_SET(0).
        import re
        calls = re.findall(r"vehicle_ai_set_kind_hook\(([^;]*)\);", level)
        self.assertEqual(sorted(calls), sorted(["vehicle_ai_dce_kind_hook, &vehicle_defs", "NULL, NULL"]), calls)
        ff = level[level.index("int level_firefight("):]
        self.assertRegex(ff, r"FF_MODE_SET\(1\);\s*"
                             r"vehicle_ai_set_kind_hook\(vehicle_ai_dce_kind_hook, "
                             r"&vehicle_defs\);")
        self.assertRegex(ff, r"FF_MODE_SET\(0\);\s*vehicle_ai_set_kind_hook\(NULL, NULL\);")
        self.assertLess(level.index("int level_firefight("), level.index("vehicle_ai_set_kind_hook(vehicle_ai_dce_kind_hook"))
        for cite in ("0x0029A190", "0x00298D90", "0x00298C30", "0x001F9E70", "0x001F38C0", "0x001E3B60"):
            self.assertIn(cite, (ROOT / "src/vehicle_ai.c").read_text(encoding="utf-8"), cite)
        ai = (ROOT / "src/vehicle_ai.c").read_text(encoding="utf-8")
        for cite in ("actors.c :1601-1603", ":2641", ":2650-2675", ":3397-3398", "actor_move_calculate_free"):
            self.assertIn(cite, ai, cite)

    def test_bot_driven_sound_and_effects_read_the_vehicle(self):
        """HOGDRV: a bot driven Warthog sounds and shows like a player driven one: the engine / gear loops sample the vehicle_t of every created vehicle,
        never the player's input; the tyre slip effects go to every vehicle's events (the PARTICLES tier gate `ridden` is the player aboard, any seat)."""
        vs = (ROOT / "src/vehsound.c").read_text(encoding="utf-8")
        body = vs[vs.index("void vehsound_sample("):]
        body = body[:body.index("\n}\n")]
        for word in ("ctl", "player", "controls"):
            self.assertNotIn(word, body, word)
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        frame = level[level.index("static void vehicle_sound_frame("):]
        frame = frame[:frame.index("\n}\n")]
        self.assertIn("vehsound_sample(&vehicle_defs.types[v->type], v, &s->in)", frame)
        self.assertNotIn("player_vehicle", frame)
        fx = level[level.index("static void matfx_frame_update("):]
        fx = fx[:fx.index("\n}\n")]
        self.assertIn("ev.vehicle == player_vehicle", fx)   # the tier gate only: every vehicle's slip events are read

    def test_the_arena_barrier_clamps_the_drivers_goal(self):
        """Her report 2026-10-26: the ally driver keeps driving at the arena border. level.c installs ffvh_clamp_goal with the kind hook (FIREFIGHT / OUTPOST only) and removes it with it;
        vehicle_ai_frame clamps the goal before the mover reads it (tests/vehicle_ai_test.c test_driver_goal_stays_inside_the_border: 927 ticks with a goal outside the ring without it, 0 with)."""
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("vehicle_ai_set_goal_clamp(ffv_clamp_goal, NULL);", level)
        self.assertIn("vehicle_ai_set_goal_clamp(NULL, NULL);", level)
        self.assertIn("if (firefight_mode) ffvh_clamp_goal(&ff_world, goal);", level)
        ai = (ROOT / "src/vehicle_ai.c").read_text(encoding="utf-8")
        frame = ai[ai.index("int vehicle_ai_frame("):]
        self.assertLess(frame.index("goal_clamp(goal_clamp_user, d->goal)"), frame.index("memcpy(in.destination, d->goal, 12);"))


if __name__ == "__main__":
    unittest.main()
