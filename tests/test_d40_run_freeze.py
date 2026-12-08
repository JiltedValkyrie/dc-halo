"""F-D40-RUN-FREEZE (her order 2026-11-15 via Lead, docs/EXECUTIVEACTIONS.md; Halo: DCE DEPARTURE for performance, campaign only): on d40 while the escape timer shows
(timer_begin: show_hud_timer true) and the player rides a vehicle, every live, unseated enemy of the player holds: it aims, fires, animates and takes damage but does not walk.
src/level.c run_freeze_frame builds the slot mask before ai_frame; actor_move_travel moves none of them (walk, charge, lunge, dive, knockback all go through it), settle_slot_of
gives them no gravity, ai.c (ai_set_hold_mask) plans no path and searches no detour for them (host run: tests/ai_steer_follow_test.c scenario 5). The run-over stays:
vehicle_runover_frame calls actor_move_slot itself. OpenCE walks every biped every tick (bipeds.c biped_update_physics :2371)."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
AI = (ROOT / "src/ai.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(src, name):
    at = src[src.index(name):]
    return at[:at.index("\n}\n")]


class Wiring(unittest.TestCase):
    def test_only_the_d40_escape_in_a_vehicle(self):
        mask = body(LEVEL, "static uint32_t run_freeze_slot_mask(void) {")
        self.assertIn("if (!campaign_mode || firefight_mode || mp_mode || cinematic_on || map_current() != MAP_D40 || !campaign.state.timer_enabled || player_vehicle < 0) return 0;", mask)
        self.assertIn("a->occupied && a->state != GP_DEAD && !(a->ai_flags & GP_AI_SEATED) && faction_hostile_to_player(a->faction)", mask)   # the marines walk

    def test_before_the_ai_and_after_the_vehicles(self):
        at = LEVEL.index("run_freeze_frame();   /* F-D40-RUN-FREEZE")
        self.assertLess(LEVEL.index("PHYS_JOB(PS_VEHICLES, vehicles_frame(dt,feet));"), at)   # this update's seat
        self.assertLess(at, LEVEL.index("PROFILE_JOB(FP_AI, ai_frame(dt));"))
        self.assertIn("ai_set_hold_mask(run_freeze_mask);", body(LEVEL, "static void run_freeze_frame(void) {"))
        self.assertIn("run_freeze_mask=0;run_freeze_logged=0;ai_set_hold_mask(0);", LEVEL)   # off each load

    def test_no_walk_no_gravity(self):
        travel = body(LEVEL, "static int actor_move_travel(void *user,int slot,float pos[3],const float delta[3]) {")
        self.assertIn("if(slot>=0 && slot<GP_MAX_ACTORS && (run_freeze_mask>>slot&1u)) return 0;", travel.split("\n")[1])   # open ground: no stuck count
        self.assertIn("if(run_freeze_mask>>body&1u) return 0;", body(LEVEL, "static int settle_slot_of(void *user,unsigned body,amove_slot_t *out) {"))

    def test_the_run_over_stays(self):
        runover = body(LEVEL, "static void vehicle_runover_frame(void) {")
        self.assertIn("actor_move_slot(NULL, slot, a->pos, r.move);", runover)
        self.assertNotIn("run_freeze", runover)

    def test_the_ai_holds(self):
        self.assertIn("if (slot >= 0 && slot < GP_MAX_ACTORS && (hold_mask >> slot & 1u)) { a->goal_valid = 0; return 0; }",
                      body(AI, "static int steer_to(const ai_world_t *w, gameplay_actor_t *a, int slot, const float dest[3], int follow) {"))
        self.assertIn("if ((hold_mask >> k & 1u) && !listed) { a->goal_valid = 0; a->ai_flags |= GP_AI_HOLD; continue; }", AI)

    def test_row_once_a_load(self):
        self.assertIn("if (run_freeze_mask && !run_freeze_logged) { run_freeze_logged = 1; printf(\"RUN FREEZE: on", LEVEL)


class Host(unittest.TestCase):
    def test_held_slots_probe_nothing(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc missing")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "ai_steer_follow.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/ai_steer_follow_test.c"),
                            *[str(ROOT / "src" / s) for s in ("ai.c", "ai_nav.c", "campaign.c", "gameplay.c", "weapon.c", "collision.c")], "-lm", "-o", str(exe)],
                           check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, cwd=ROOT, env={**os.environ, "AI_STEER_VERBOSE": "1"})
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        self.assertIn("held: body probes 0, detour 0 ticks, hold 600 ticks", out.stdout)
        self.assertNotIn("FAIL", out.stdout)


if __name__ == "__main__":
    unittest.main()
