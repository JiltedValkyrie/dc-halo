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
        for needle in ("gthrow_begin_online(&player_throw,gameplay.tick,GTHROW_KEY_FRAME,GTHROW_FRAMES)", "gthrow_step_online(&player_throw,gameplay.tick,held)", "if(player_throw_step((co.held>>ACT_GRENADE)&1)==GTHROW_EV_RELEASE) {", "gameplay_throw_grenade(&gameplay,cam,dir);",
                       "fp_message(&fp,FP_MSG_THROW_GRENADE);", "campaign_armed && !gthrow_busy(&player_throw) && !SKULL_NO_FIRE() && weapon_switch(&weapon)",   # #331: a held skull is the readied item, no switch
                       "((co.held >> ACT_FIRE) & 1u) && !gthrow_busy(&player_throw)", "((co.held >> ACT_RELOAD) & 1) && !gthrow_busy(&player_throw)",
                       "((co.pressed>>ACT_SWITCH_GRENADE)&1) && !gthrow_busy(&player_throw)", "gameplay_throw_grenade_power(&gameplay,cam,aim_fwd,power);",
                       "memset(&player_throw, 0, sizeof(player_throw));", "memset(&player_throw,0,sizeof(player_throw));"):
            self.assertIn(needle, level, needle)
        # the press goes through player_throw_begin: an online match (mp_mode 2) starts the throw with its clip's key frame (mp_level_throw_begin);
        # gthrow_begin there leaves frames 0, gthrow_step_online never releases it and the throw stays busy for the match (lost in merge d2f4bb61)
        self.assertIn("WPN_FLAG_PREVENTS_GRENADES))) && player_throw_begin()) {", level)
        self.assertNotIn("WPN_FLAG_PREVENTS_GRENADES))) && gthrow_begin(&player_throw,gameplay.tick)) {", level)
        loop = level[level.index("int level_view(const char *name"):]
        release = loop.index("if(player_throw_step((co.held>>ACT_GRENADE)&1)==GTHROW_EV_RELEASE) {")
        self.assertIn("set_camera();", loop[release:release + 400])   # the aim of the release tick, not the press's
        self.assertNotIn("if(gameplay_throw_grenade(&gameplay,cam,aim_fwd)) {", loop)   # no instant throw on the press any more
        # one throw for the campaign, first person and FIREFIGHT third person (its release T + 7 like OpenCE; it was T + 8 on its own timer)
        self.assertNotIn("ff_tp_throw_pending", level)
        self.assertNotIn("FF_TP_GRENADE_KEY", level)
        self.assertIn("ff_tp_action_start(FF_TP_ACT_THROW);   /* FIREFIGHT third person: the body's throw clip from the press", loop)
        self.assertIn("if(!ff_tp_aim(dir,NULL)) memcpy(dir,aim_fwd,sizeof(dir));   /* FIREFIGHT third person: toward what is under the reticle", loop)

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
