"""A baked cutscene's Banshee leaves the wingtip ribbon (F-CINE-BANSHEE-RIBBON, DEPARTURE on her ask 2026-11-05: OpenCE vehicles.c:775-779 / :1019-1033 shows no boost for a recorded flight).
The boost / restart / history rules are host tested in C (tests/cine_wing_test.c: speed curve, teleport restart, scene restart, per-tick judging); level.c cannot be built on the host,
so its glue is pinned as source text (the draw is cinema_mode only, gameplay Banshees untouched).
Run: python -m unittest tests.test_cine_wing"""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class Rules(unittest.TestCase):
    def test_c_header(self):
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("no gcc")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "cine_wing_test.exe"
            build = subprocess.run([cc, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/sh4zam/include"), "-I" + str(ROOT / "third_party/sh4der-core/include"), "-I" + str(ROOT / "third_party/sh4dow-dc/include"),
                                    str(ROOT / "tests/cine_wing_test.c"), "-lm", "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("cine_wing_test: ok", run.stdout)


class Glue(unittest.TestCase):
    level = (ROOT / "src/level.c").read_text(encoding="utf8")

    def body(self, signature):
        start = self.level.index(signature)
        return self.level[start:self.level.index("\n}\n", start)]

    def test_the_draw_is_a_scene_only_pass(self):
        self.assertTrue(self.body("static void draw_cine_wing_ribbons(void) {").lstrip().split("\n")[1].strip().startswith("if (!cinema_mode) return;"))
        self.assertIn("draw_cine_wing_ribbons()", self.level)

    def test_gameplay_ribbons_stay_off_in_a_scene(self):
        self.assertIn("if (!walk_mode || cinema_mode || !campaign_mode) return;", self.body("static void draw_projectiles(void) {"))

    def test_the_update_runs_with_the_scene_frame(self):
        self.assertIn("cinematic_fire_beams(frame); cinematic_fire_sounds(frame); cinematic_wing_ribbons(frame);", self.level)

    def test_a_failed_model_frame_releases_every_slot(self):
        """cinematic_models returns -1 (a model not resident, placements full): the update is skipped, so the release must run, or draw_cine_wing_ribbons keeps drawing the last heads of a
        Banshee that was destroyed or hidden on that frame."""
        scene = self.body("static int play_campaign_scene(")
        update = scene.index("cinematic_wing_ribbons(frame); cine_ship_update(frame); }")   # a82ad071: the scene Banshee's audio update follows
        self.assertIn("else { cine_marker_fx_count=0; cinematic_wing_release(); memset(cine_ship,0,sizeof(cine_ship)); }", scene[update:update + 220])
        self.assertIn("static void cinematic_wing_release(void) { memset(cine_wing, 0, sizeof(cine_wing)); }", self.level)
        self.assertEqual(1, scene.count("cinematic_wing_ribbons(frame)"))   # the update itself runs only on a good frame

    def test_only_vehicles_with_two_wingtips(self):
        body = self.body("static void cinematic_wing_ribbons(const cinematic_frame_t *frame) {")
        self.assertIn("a->kind != 2", body)
        self.assertIn("wm->n < 2", body)

    def test_the_scene_state_shares_the_gameplay_ribbon_block(self):
        """review gate: no resident memory without an offset. One union holds the gameplay Banshee trails and the scene's; no static of its own for the scene."""
        self.assertIn("} wing_mem;", self.level)
        self.assertIn('_Static_assert(sizeof(wing_mem.cine) <= sizeof(wing_mem.gp)', self.level)
        for name in ("cine_wing", "cine_wing_now", "cine_wing_marks", "cine_wing_marks_next"):
            self.assertRegex(self.level, r"#define %s wing_mem\.cine\." % name)
            self.assertNotRegex(self.level, r"\nstatic [^\n(]*\b%s\b[^\n(]*;" % name)
        for name, member in (("wing_trail", "trail"), ("wing_owner", "owner"), ("wing_marker", "marker")):
            self.assertIn("#define %s wing_mem.gp.%s" % (name, member), self.level)

    def test_the_block_is_cleared_on_both_sides_of_a_scene(self):
        body = self.body("static int play_campaign_scene(")
        self.assertEqual(body.count("memset(&wing_mem, 0, sizeof(wing_mem));"), 2)
        self.assertLess(body.index("memset(&wing_mem"), body.index("cinema_mode=1;"))
        self.assertGreater(body.rindex("memset(&wing_mem"), body.index("cinema_mode=1;"))
        self.assertLess(body.rindex("memset(&wing_mem"), body.rindex("cinema_mode=0;"))

    def test_a_restarted_scene_clears_the_slots(self):
        self.assertIn("if (frame->elapsed < last_elapsed) memset(cine_wing, 0, sizeof(cine_wing));", self.level)


if __name__ == "__main__":
    unittest.main()
