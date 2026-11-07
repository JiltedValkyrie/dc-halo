"""b3 list #9 and #14, src/level.c source rules (level.c cannot be built on the host; the SH-4 check is kos-cc -O2 of src/level.c with the Makefile's flags).

#9 a Continue whose save is of another build writes ONE quiet save at the first checkpoint of the fresh start, so the "SAVE FROM ANOTHER BUILD" notice does not come back:
* stale_save_rewrite is set where stale_save is, cleared at the start of level_campaign and once the write was tried;
* it is tried in autosave_frame right after save_checkpoint (the checkpoint tick at a safe moment; a fight can still be going on), quiet, and only with a checkpoint and enough free RAM;
* a won map's save_write(1) clears it (it replaced the stale file), so the next map's first checkpoint writes nothing;
* the headless opening's checkpoint (the level is not up) does not write.
#14 OpenCE biped_check_discard (bipeds.c:4181-4213): campaign, outside every cluster and below z -2000 wu, the player is killed (the 92 tick revert); nowhere else.
"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def function(signature):
    start = LEVEL.index(signature)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class StaleSaveRewriteTests(unittest.TestCase):
    def test_flag_is_set_with_stale_save_and_cleared_at_the_level_start(self):
        # #9 (Lead 11-07): the notice and its SAVE OTHER BUILD row once a boot; the rewrite is armed on every stale Continue
        self.assertEqual(1, LEVEL.count("stale_save=!other_build_seen;other_build_seen=1;\n            stale_save_rewrite=1;"))
        self.assertIn("if(!other_build_seen) printf(\"SAVE OTHER BUILD: package", LEVEL)
        self.assertRegex(LEVEL, r"int stale_save=0;\n    stale_save_rewrite=0;")

    def test_write_is_quiet_once_and_needs_a_checkpoint_and_free_ram(self):
        body = function("static void stale_save_rewrite_now(void) {")
        self.assertIn("if(!stale_save_rewrite || !checkpoint_valid) return;", body)
        self.assertIn("sys_free_ram()", body)
        self.assertIn("STALE_SAVE_MIN_FREE", body)
        self.assertLess(body.index("stale_save_rewrite=0;"), body.index("save_write_ex(0,1)"))   # one try, whatever the result
        self.assertNotIn("save_write_ex(0,0)", body)

    def test_a_won_map_clears_it(self):
        self.assertEqual(1, LEVEL.count("save_write(1);stale_save_rewrite=0;"))

    def test_it_runs_after_the_autosave_checkpoint_only(self):
        body = function("static void autosave_frame(float dt) {")
        # F-SAVING-LINE (#9): the checkpoint's VMU write waits one frame (the SAVING line is the picture held through the stall), then autosave_vmu_write runs it
        self.assertRegex(body, r"save_checkpoint\(\);\n\s+hud_game_autosave\(0,ticks\);\n\s+if\(autosave_writes_vmu\(\)\) save_vmu_pending=1;")
        self.assertLess(body.index("if(save_vmu_pending) autosave_vmu_write();"), body.index("for(autosave_acc+=dt;"))   # at the top of the next frame's call
        write = function("static void autosave_vmu_write(void) {")
        self.assertIn("if(stale_save_rewrite) stale_save_rewrite_now();", write)
        self.assertIn("hud_game_saving(0,", write)   # done after the write returned
        self.assertEqual(1, LEVEL.count("stale_save_rewrite_now();"))   # the call; the headless opening's save_checkpoint calls none
        self.assertIn("#define AUTOSAVE_VMU SERIAL_VERBOSE", LEVEL)   # Lead 11-07: checkpoints on a PARITYTEST image only (once per 5 min of play), no menu row
        self.assertIn("save_vmu_pending=0;hud_game_saving(-1,0);", LEVEL[LEVEL.index("reload_scene:"):])   # a load drops a pending write


HARNESS = r'''
#include <stdio.h>
#include <stdlib.h>
typedef struct { int dead; } player_t;
typedef struct { player_t player; } gameplay_t;
typedef struct { int unused; } world_t;
static gameplay_t gameplay; static world_t combat_world;
static float cam[3];
static int campaign_mode = 1, firefight_mode, mp_mode, cinema_mode, cinematic_on, walk_mode = 1, player_vehicle = -1, leaf_cluster;
static int cluster_at(const float p[3]) { (void)p; return leaf_cluster; }
static int kills;
static void gameplay_damage_player(gameplay_t *g, float damage, world_t *w) { (void)g; (void)w; if (damage >= 10000) kills++; }
PLAYER_DISCARD_DEFINE
PLAYER_OUTSIDE_FUNCTION
static int run(float z, int cluster) { cam[2] = z; leaf_cluster = cluster; kills = 0; gameplay.player.dead = 0; player_outside_map_kill(); return kills; }
int main(void) {
    int bad = 0;
    bad |= run(-1999.0f, -1) != 0;   /* above the line: nothing, OpenCE does nothing between */
    bad |= run(-2001.0f, -1) != 1;   /* outside every cluster below -2000: killed */
    bad |= run(-2001.0f, 3) != 0;    /* inside a cluster: never */
    bad |= run(-100.0f, -1) != 0;    /* outside but high: the fall goes on */
    campaign_mode = 0; bad |= run(-2001.0f, -1) != 0; campaign_mode = 1;   /* not the campaign */
    player_vehicle = 2; bad |= run(-2001.0f, -1) != 0; player_vehicle = -1;
    cinema_mode = 1; bad |= run(-2001.0f, -1) != 0; cinema_mode = 0;
    gameplay.player.dead = 1; cam[2] = -2001.0f; leaf_cluster = -1; kills = 0; player_outside_map_kill(); bad |= kills != 0;   /* already dead: once */
    printf(bad ? "FAILED\n" : "ok\n");
    return bad;
}
'''


class OutsideMapKillTests(unittest.TestCase):
    def test_z_rule_behaviour_on_the_host(self):
        gcc = shutil.which(os.environ.get("CC", "gcc"))
        if not gcc:
            self.skipTest("host gcc required")
        define = re.search(r"^#define PLAYER_DISCARD_Z .*$", LEVEL, re.M).group(0)
        start = LEVEL.index("static void player_outside_map_kill(void) {")
        function_text = LEVEL[start:LEVEL.index("\n}\n", start) + 3]
        source = HARNESS.replace("PLAYER_DISCARD_DEFINE", define).replace("PLAYER_OUTSIDE_FUNCTION", function_text)
        with tempfile.TemporaryDirectory() as tmp:
            c, exe = Path(tmp) / "z.c", Path(tmp) / "z.exe"
            c.write_text(source, encoding="utf-8")
            build = subprocess.run([gcc, "-std=gnu17", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", str(c), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(0, build.returncode, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(0, run.returncode, run.stdout + run.stderr)

    def test_rule_matches_biped_check_discard(self):
        self.assertIn("#define PLAYER_DISCARD_Z (-2000.0f)", LEVEL)
        body = function("static void player_outside_map_kill(void) {")
        for guard in ("!campaign_mode", "firefight_mode", "mp_mode", "cinema_mode", "!walk_mode", "player_vehicle>=0", "gameplay.player.dead", "cam[2]>=PLAYER_DISCARD_Z"):
            self.assertIn(guard, body)
        self.assertIn("cluster_at(cam)>=0", body)
        self.assertIn("gameplay_damage_player(&gameplay,10000,&combat_world)", body)

    def test_it_runs_once_a_tick_after_the_actors_settle(self):
        self.assertEqual(1, len(re.findall(r"^\s+player_outside_map_kill\(\);", LEVEL, re.M)))
        self.assertRegex(LEVEL, r"actor_settle\(\)\);.*\n\s+player_outside_map_kill\(\);")


if __name__ == "__main__":
    unittest.main()
