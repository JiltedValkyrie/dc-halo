"""FIREFIGHT / OUTPOST HOGDRV (Halo: DCE DEPARTURE): the bots' Warthog seat choice (src/firefight_hog.h, tests/firefight_hog_test.c) and the allies' frame
leaving a seated bot to its seat (src/firefight_allies_drive.h)."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
NL = chr(10)


class HogSeatTests(unittest.TestCase):
    def test_seat_choice(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/firefight_hog_test.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True).stdout
        self.assertIn("firefight_hog_test: ok", out, out)

    def test_seated_bot_skips_the_foot_plan(self):
        drive = (ROOT / "src/firefight_allies_drive.h").read_text(encoding="utf-8")
        loop = drive[drive.index("for (unsigned i = 0; i < FFA_BOTS; i++) {\n        ffa_bot_t *b = &a->bot[i];\n        if (b->state != FFA_ALIVE || b->actor < 0) continue;"):]
        self.assertLess(loop.index("GP_AI_SEATED"), loop.index("ffa_bot_decide("))

    def test_bots_wait_for_the_hog_to_stop_and_are_not_run_over_by_it(self):
        """Her report 2026-10-26: an ally left the rolling Warthog with her and was run over. The exit waits for the run-over speed (ffh_exit_ok, at most 5 s), the
        driver brakes meanwhile, and a unit that left a vehicle keeps OpenCE's 90 tick grace for it (physics.c:1136-1139; vehicle_exit_note / vehicle_exit_graced)."""
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        seats = level[level.index("static void firefight_hog_seats(void) {"):]
        seats = seats[:seats.index(NL + "}" + NL)]
        self.assertIn("if (!ff_exit_wait[i]) ff_exit_wait[i] = gameplay.tick ? gameplay.tick : 1u;", seats)
        self.assertIn("memset(ff_exit_wait, 0, sizeof(ff_exit_wait));", level)   # cleared with the run's vehicle state
        veh = (ROOT / "src/vehicle.c").read_text(encoding="utf-8")
        self.assertLess(veh.index("vs->tick++;"), veh.index("vehicle_exit_expire(vs);", veh.index("vs->tick++;")))   # every tick, right after the counter moves
        self.assertIn("if (ffh_exit_ok(in.usable, hog_speed, (int)(gameplay.tick - ff_exit_wait[i]))) { if (vehicle_actor_try_exit(b->actor)) ff_exit_wait[i] = 0; }", seats)
        self.assertIn("else if (bots[i].role == FFH_ROLE_DRIVER) brake = 1;", seats)
        self.assertIn("if (brake) { vehicle_ai_go_to(&vehicles, vi, v->com); return; }", seats)
        self.assertLess(seats.index("if (brake)"), seats.index("if (driver_bot < 0) return;"))
        run = level[level.index("static void vehicle_runover_frame(void) {"):]
        run = run[:run.index(NL + "}" + NL)]
        self.assertIn("!vehicle_exit_graced(&vehicles, a->id, vi)", run)
        for site in ("vehicle_exit_note(&vehicles, a->id, vi);" + NL + "        vehicle_exit_actor(&vehicles, vi, seat);", "vehicle_exit_note(&vehicles,a->id,vi);" + NL + "                vehicle_exit_actor(&vehicles,vi,s);"):
            self.assertIn(site, level)

    def test_a_bot_dying_in_a_seat_frees_it(self):
        """FFVEH0 (d2 note 3): combat_event returns early for the bot rows, so the seat must be freed by level.c vehicle_riders_frame itself: every
        GP_AI_SEATED slot is visited, and a dead or vacated actor leaves its seat (vehicle_exit_actor) before the flag is dropped. The seat code is
        vehicle.c's (vehicle_exit_actor clears rider, driver / gunner: tests/test_vehicle.py)."""
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        frame = level[level.index("static void vehicle_riders_frame(void) {"):]
        frame = frame[:frame.index("\n}\n")]
        loop = frame[frame.index("for (int slot = 0; slot < GP_MAX_ACTORS; slot++) {"):]
        self.assertIn("if (!(a->ai_flags & GP_AI_SEATED)) continue;", loop)
        self.assertRegex(loop, r"if \(seat < 0 \|\| !a->occupied \|\| a->state == GP_DEAD\) \{\s*if \(seat >= 0\) vehicle_exit_actor\(&vehicles, vi, seat\);")
        self.assertNotIn("ff_is_bot_id", frame)   # no bot exception


if __name__ == "__main__":
    unittest.main()
