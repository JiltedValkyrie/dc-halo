"""#373 (S1, her d40 end run: the Flood swarm at the Warthog crawls the game): the fast-travel collision LOD (her design 2026-11-14 via Lead; Halo: DCE DEPARTURE for performance, campaign
only). src/travel_lod.h is the rule (host run here); src/level.c travel_lod_frame turns it on while the player rides faster than TRAVEL_LOD_SPEED, actor_move_travel (the
gameplay_world_t.move_actor hook) skips the mover step of a far actor on the off ticks. The near actors and the run-over (the hull's push, the pop of a form: OpenCE physics.c:1098-1170)
are unchanged: vehicle_runover_frame calls actor_move_slot itself."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")

HARNESS = r'''
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "travel_lod.h"
int main(void) {
    /* near: every tick, whoever it is (the forms that touch the hull, the pop test's region) */
    for (float g = -3.0f; g < TRAVEL_LOD_NEAR; g += 0.05f) { assert(travel_lod_every(g, 0, 0) == 1u); assert(travel_lod_every(g, 1, 0) == 1u); }
    assert(travel_lod_every(NAN, 1, 0) == 1u && travel_lod_every(-NAN, 0, 0) == 1u && travel_lod_every(INFINITY, 1, 0) == 1u);
    /* seated or riding: never skipped */
    assert(travel_lod_every(50.0f, 1, 1) == 1u && travel_lod_every(50.0f, 0, 1) == 1u);
    /* infection / carrier forms take the cheap path first */
    assert(travel_lod_every(TRAVEL_LOD_NEAR, 1, 0) == 2u && travel_lod_every(TRAVEL_LOD_POP_FAR - 0.01f, 1, 0) == 2u && travel_lod_every(TRAVEL_LOD_POP_FAR, 1, 0) == 4u);
    /* the others only far out */
    assert(travel_lod_every(TRAVEL_LOD_FAR - 0.01f, 0, 0) == 1u && travel_lod_every(TRAVEL_LOD_FAR, 0, 0) == 2u && travel_lod_every(100.0f, 0, 0) == 2u);
    /* one step in every N ticks, staggered by the slot */
    for (unsigned every = 1u; every <= 4u; every <<= 1) {
        for (unsigned slot = 0; slot < 32u; slot++) {
            unsigned steps = 0;
            for (unsigned tick = 1000u; tick < 1000u + 4u * every; tick++) steps += !travel_lod_skip(every, tick, slot);
            assert(steps == 4u);
        }
    }
    unsigned same_tick = 0;
    for (unsigned slot = 0; slot < 32u; slot++) same_tick += !travel_lod_skip(4u, 77u, slot);
    assert(same_tick == 8u);   /* a quarter of the slots step on any one tick */
    puts("ok");
    return 0;
}
'''


def body(name):
    at = LEVEL[LEVEL.index(name):]
    return at[:at.index("\n}\n")]


class Rule(unittest.TestCase):
    def test_host(self):
        cc = shutil.which("gcc") or ("C:/msys64/mingw64/bin/gcc.exe" if Path("C:/msys64/mingw64/bin/gcc.exe").exists() else None)
        if not cc: self.skipTest("host C compiler missing")
        (ROOT / "build").mkdir(exist_ok=True)   # a fresh clone has no build/ (gitignored); the scratch stays off C:
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as tmp:
            src, exe = Path(tmp) / "t.c", Path(tmp) / "t.exe"
            src.write_text(HARNESS, encoding="utf-8")
            env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", ""))
            subprocess.run([cc, "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(src), "-lm", "-o", str(exe)], check=True, env=env)
            run = subprocess.run([str(exe)], capture_output=True, text=True, env=env)
            self.assertEqual(run.returncode, 0, run.stderr)
            self.assertIn("ok", run.stdout)


class Wiring(unittest.TestCase):
    def test_the_hook_goes_through_the_lod(self):
        self.assertEqual(2, LEVEL.count("gameplay_set_move_actor(actor_move_travel);"))
        self.assertNotIn("gameplay_set_move_actor(actor_move_slot)", LEVEL)
        travel = body("static int actor_move_travel(void *user,int slot,float pos[3],const float delta[3]) {")
        self.assertIn("return actor_move_slot(user,slot,pos,delta);", travel)
        self.assertIn("a->kind==GP_INFECTION || a->kind==GP_CARRIER", travel)
        self.assertIn("(a->ai_flags&GP_AI_SEATED)!=0", travel)
        self.assertIn("{ travel_lod_skips++; return 0; }", travel)   # a skipped tick moves nothing (the mover's state stays valid)

    def test_the_run_over_is_never_skipped(self):
        runover = body("static void vehicle_runover_frame(void) {")
        self.assertIn("actor_move_slot(NULL, slot, a->pos, r.move);", runover)
        self.assertNotIn("actor_move_travel", runover)
        self.assertNotIn("travel_lod", runover)

    def test_campaign_only_and_fast_only(self):
        frame = body("static void travel_lod_frame(void) {")
        self.assertIn("travel_lod_on = 0;", frame.split("\n")[1])
        self.assertIn("if (!campaign_mode || firefight_mode || mp_mode || cinematic_on || !vehicle_ready || player_vehicle < 0 || player_vehicle >= VEHICLE_MAX) return;", frame)
        self.assertIn("<= TRAVEL_LOD_SPEED * TRAVEL_LOD_SPEED) return;", frame)
        self.assertIn("travel_lod_frame();   /* #373", LEVEL)
        self.assertLess(LEVEL.index("PHYS_JOB(PS_VEHICLES, vehicles_frame(dt,feet));"), LEVEL.index("travel_lod_frame();   /* #373"))   # this tick's speed
        self.assertIn("travel_lod_on=travel_lod_logged=0;", LEVEL)   # off each load

    def test_rows_once(self):
        self.assertIn("if (!travel_lod_logged) { travel_lod_logged = 1; printf(\"TRAVEL LOD: on at", LEVEL)
        self.assertIn("if(travel_lod_skips) { printf(\"TRAVEL LOD: %lu mover steps skipped this load", LEVEL)


if __name__ == "__main__":
    unittest.main()
