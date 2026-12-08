"""FIREFIGHT third person pose (src/firefight_tp.h fftp_pose, src/level.c firefight_player_body; Halo: DCE DEPARTURE for the mode, the animation choice is OpenCE's).

Her playtest (2026-10-25): the crouch never showed, a slow strafe showed nothing, a jump showed the run or nothing. The causes, all in the old firefight_player_body:
* it never looked at the crouch (the bots' body did), so the crouch seat's idle and moves were unreachable;
* 'walking' was the distance the eye moved in a tick (0.02 wu) and the stick had to pass a 0.2 dead zone: OpenCE picks the move state from the THROTTLE alone (bipeds.c:3591-3624), so a gentle push is
  already a move clip, and a body pushing a wall still runs;
* it never looked at the air: OpenCE's biped_update_airborne / landing (bipeds.c:4322-4339) overwrite the move state, a jump is the airborne clip (class slot airborne) and a landing the land-soft / land-hard.
The host test of the picker is tests/firefight_tp_test.c; the landing state is footstep.c's (tests/footstep_test.c)."""
import re
import subprocess
import shutil
import os
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8").replace("\r\n", "\n")


def body(signature):
    start = LEVEL.index(signature)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class PoseTests(unittest.TestCase):
    def test_the_picker_on_the_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc or not (ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include").exists():
            self.skipTest("needs a compiler and third_party/SH4DER-PVR/third_party/sh4zam")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/firefight_tp_test.c"),
                            "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("firefight_tp_test: ok", out.stdout)

    def test_the_body_takes_its_pose_from_the_picker(self):
        fn = body("static void firefight_player_body(void) {")
        for needle in ("fftp_pose_in_t pose_in = { ff_tp_seat_get(m, k, 0), ff_tp_seat_get(m, k, 1), gameplay.player.crouched != 0, ff_tp_air_ticks < 4,",
                       "int clip = fftp_pose(&pose_in, &one_shot), looping = !one_shot;",
                       "int landing = footstep_player_landing(NULL);",
                       "ff_tp_turn.dir, ff_tp_stick[0], ff_tp_stick[1] };"):
            self.assertIn(needle, fn, needle)
        self.assertNotIn("walking", fn)   # the eye's displacement is no longer the test for a move clip: the throttle is (OpenCE)
        self.assertLess(fn.index("int clip = fftp_pose("), fn.index("if (ff_tp_action_clip >= 0) {"))   # a melee / throw one-shot still replaces the pose

    def test_the_clips_are_resolved_once_per_class_and_start_again_with_each_run(self):
        reset = body("static void ff_tp_reset(void) {")
        self.assertIn("memset(ff_tp_seat_ok, 0, sizeof(ff_tp_seat_ok));", reset)
        seat = body("static const fftp_seat_t *ff_tp_seat_get(")
        self.assertIn("if (ff_tp_seat_ok[k][crouch]) return s;", seat)
        for action in ("move-front", "move-back", "move-left", "move-right", "airborne", "turn-left", "turn-right", "land-soft", "land-hard"):
            self.assertIn(f'"{action}"', seat)
        self.assertIn("m->stance_crouch[k]", seat)   # the crouch seat hangs off the crouch idle (units.c base seat crouch)

    def test_a_stance_without_its_move_takes_the_class_move_front(self):   # F-A10-BODY-LOCO: a10's trimmed graph (move -1) + the merged ffbody.bin
        graph = body("static void load_anims_graph(")
        dirs = graph.index('m->stance_dir[k][d] = (int16_t)anim_find_related(&g->set, idle, d == 0 ? "move-back"')
        front = graph.index('if (firefight_mode && m->stance_move[k] < 0) m->stance_move[k] = (int16_t)anim_find_related(&g->set, idle, "move-front");')   # FIREFIGHT only: campaign graphs have move -1 rows on every map (Parity)
        self.assertLess(graph.index("if (move >= 0 && move < g->set.anim_count) m->stance_move[k] = move;"), front)   # the stance row's own move wins
        self.assertLess(dirs, front)

    def test_the_turn_step_uses_the_same_dead_zone(self):
        self.assertIn("fftp_move_slot_dz(ff_tp_stick[0], ff_tp_stick[1], FFTP_STICK_DEAD) != -2", LEVEL)

    def test_the_landing_state_is_the_footsteps(self):
        header = (ROOT / "src/footstep.h").read_text(encoding="utf-8")
        self.assertIn("int footstep_player_landing(int *ticks_left);", header)
        footstep = (ROOT / "src/footstep.c").read_text(encoding="utf-8")
        self.assertIn("player.land_hard = speed >= T.landing[1];", footstep)   # biped_start_landing: hard from the minimum hard landing velocity


class ConverterTests(unittest.TestCase):
    def test_the_extra_clip_set_is_the_loadout_classes_with_their_landings(self):
        text = (ROOT / "tools/assets/convert_anims.py").read_text(encoding="utf-8")
        self.assertRegex(text, r'FFBODY_CROUCH_CLASSES = \("rifle", "pistol"\)')
        self.assertRegex(text, r'FFBODY_LAND_CLASSES = \("rifle", "pistol"\)')
        self.assertIn('FFBODY_MOVES = ("move-front", "move-back", "move-left", "move-right")', text)


if __name__ == "__main__":
    unittest.main()
