"""The player's grenade throw on OpenCE's schedule (units/units.c: begin, the hand at frame 2, the release at the throw clip's key frame with the aim of that tick; the weapon busy meanwhile):
src/grenade_throw.h (tests/grenade_throw_test.c), gameplay_throw_grenade_power (tests/gameplay_test.c grenade_power, with weapons.bin), and the level.c wiring (source pins: the game loop runs on a boot)."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class Host(unittest.TestCase):
    def test_schedule(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs a compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/grenade_throw_test.c"), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(out.returncode, 0, out.stdout)
            self.assertIn("grenade_throw_test: ok", out.stdout)


class Wiring(unittest.TestCase):
    def test_level(self):
        level = read("src/level.c")
        for needle in ("gthrow_begin(&player_throw,gameplay.tick)", "if(gthrow_step(&player_throw,gameplay.tick)==GTHROW_EV_RELEASE) {", "gameplay_throw_grenade(&gameplay,cam,fwd_axis);",
                       "fp_message(&fp,FP_MSG_THROW_GRENADE);", "campaign_armed && !gthrow_busy(&player_throw) && weapon_switch(&weapon)",
                       "((co.held >> ACT_FIRE) & 1u) && !gthrow_busy(&player_throw)", "((co.held >> ACT_RELOAD) & 1) && !gthrow_busy(&player_throw)",
                       "((co.pressed>>ACT_SWITCH_GRENADE)&1) && !gthrow_busy(&player_throw)", "gameplay_throw_grenade_power(&gameplay,cam,fwd_axis,power);",
                       "memset(&player_throw, 0, sizeof(player_throw));", "memset(&player_throw,0,sizeof(player_throw));"):
            self.assertIn(needle, level, needle)
        loop = level[level.index("int level_view(const char *name"):]
        release = loop.index("if(gthrow_step(&player_throw,gameplay.tick)==GTHROW_EV_RELEASE) {")
        self.assertIn("set_camera();", loop[release:release + 400])   # the aim of the release tick, not the press's
        self.assertNotIn("if(gameplay_throw_grenade(&gameplay,cam,fwd_axis)) {", loop)   # no instant throw on the press any more
        # FIREFIGHT third person keeps its own path, unchanged
        self.assertIn("if(ff_tp_throw_pending && gameplay.tick-ff_tp_throw_tick>=FF_TP_GRENADE_KEY) {", loop)
        self.assertIn("if(((co.pressed>>ACT_GRENADE)&1) && ff_tp_active()) {", loop)

    def test_first_person_animation(self):
        self.assertIn("FP_MSG_THROW_GRENADE", read("src/fp_weapon.h"))
        fp = read("src/fp_weapon.c")
        self.assertIn("case FP_STATE_THROW_GRENADE: return ANIM_SLOT_THROW_GRENADE;", fp)
        self.assertIn("set_state(fp, FP_STATE_THROW_GRENADE);", fp)

    def test_power(self):
        gp = read("src/gameplay.c")
        self.assertIn("int gameplay_throw_grenade(gameplay_t *g, const float eye[3], const float direction[3]) { return gameplay_throw_grenade_power(g, eye, direction, 1.0f); }", gp)
        self.assertIn("speed = GP_GRENADE_SPEED * power + (0.02f + aif_unit(&g->rng) * 0.026666667f) * (1.0f - power);", gp)
        self.assertIn("grenade_power();", read("tests/gameplay_test.c"))
        self.assertIn("0.23 s, the throw clip's key frame 8", read("docs/CONTROLS.md"))
