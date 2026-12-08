"""F-AI-RATE-TIER (her order 2026-11-20, Lead GO): the campaign enemy walk by distance band, drawn interpolated. The pure rule runs under the host compiler (tests/actor_rate_test.c);
the wiring is pinned in the source: gameplay.c schedule, level.c draw and switch, menu AI MOVE HZ TIERS step, the match stubs. Source pins, no suite."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))


class RuleHost(unittest.TestCase):
    def test_host_rule(self):
        gcc = shutil.which("gcc") or shutil.which("cc")
        if not gcc:
            self.skipTest("no host C compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "actor_rate_test.exe"
            r = subprocess.run([gcc, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party" / "SH4DER-PVR" / "third_party" / "sh4zam" / "include"), str(ROOT / "tests" / "actor_rate_test.c"), "-o", str(exe), "-lm"],
                               capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertIn("actor_rate_test: ok", r.stdout)


class Wiring(unittest.TestCase):
    def setUp(self):
        self.gp = read("src/gameplay.c")
        self.gh = read("src/gameplay.h")
        self.level = read("src/level.c")
        self.menu_h = read("src/menu.h")
        self.menu_draw = read("src/menu_draw.c")
        self.rule = read("src/actor_rate.h")

    def test_bands_match_the_draw_rules(self):
        self.assertIn("#define AR_NEAR_WU 12.2f", self.rule)
        self.assertIn("#define AR_FAR_WU 55.0f", self.rule)
        self.assertIn("#define AR_DEMOTE_TICKS 15u", self.rule)
        self.assertIn("MODEL_TIER_FAR_MIN_WU", self.rule)
        self.assertIn("MODEL_TIER_SXFAR_ENEMY_WU", self.rule)

    def test_state_is_campaign_only_and_aligned(self):
        at = self.gp.index("static ar_actor_t gp_rate[GP_MAX_ACTORS];")
        self.assertIn("#if !DCE_MULTIPLAYER", self.gp[at - 400:at])   # the match ELF has none of it
        self.assertNotIn("ar_actor_t", self.gh)   # not in gameplay_t: the checkpoint copy would hold a second 2.9 KB
        self.assertIn("memset(gp_rate, 0, sizeof(gp_rate));", self.gp)   # a restored timeline starts every enemy NEAR (gameplay_unstick_reset)
        self.assertIn("gameplay_actor_t) == 424", read("src/gameplay.c") + self.gh)   # the actor slot itself is not touched
        for bad in ("(uint16_t *)", "(uint32_t *)", "(float *)"):
            self.assertNotIn(bad, self.rule)   # alignment: no casts of a wider pointer

    def test_the_loop_steps_by_band_and_keys_the_state(self):
        loop = self.gp.index("int due = (unsigned)i % GP_MOVE_GROUPS == g->tick % GP_MOVE_GROUPS;")
        end = self.gp.index("attack(g, a, i, world);", loop)
        body = self.gp[loop:self.gp.index("\n#endif\n", end) + 8]
        self.assertIn("gp_rate_on && gp_move_groups == 1u", body)   # the debug probe wins when it is on
        self.assertIn("ar_tick(&gp_rate[i], rate_eligible(g, a, i)", body)
        self.assertIn("if (due) move_actor(g, a, world);", body)
        self.assertIn("gp_cur_n = 1u;", body)
        self.assertIn("ar_key(&gp_rate[i], a->pos, a->yaw, g->tick)", body)
        self.assertLess(body.index("move_actor(g, a, world)"), body.index("attack(g, a, i, world)"))   # decisions, fire and melee stay 30 Hz

    def test_a_step_covers_its_ticks(self):
        self.assertIn("speed * (GP_STEP * (float)gp_cur_n)", self.gp)
        self.assertIn("delta[k] * (1.0f / (float)gp_cur_n)", self.gp)
        self.assertIn("turn_step_of(a->kind) * (float)gp_cur_n", self.gp)
        self.assertIn("u->push + gp_cur_n", self.gp)
        self.assertIn("a->blocked + gp_cur_n", self.gp)
        self.assertNotIn("(GP_STEP * (float)GP_MOVE_GROUPS)", self.gp)

    def test_eligible_keeps_near_cases_at_30(self):
        at = self.gp.index("static int rate_eligible(")
        body = self.gp[at:self.gp.index("\n}\n", at)]
        for part in ("slot != gp_rate_pin", "hostile(g, a->faction, GP_PLAYER_FACTION)", "!hovers(a->kind)", "GP_AI_SEATED", "GP_AI_OBEY", "GP_AI_BRAINDEAD", "melee_state", "a->blocked < 2u", "!a->dormant"):
            self.assertIn(part, body)

    def test_match_build_has_stubs(self):
        self.assertIn("void gameplay_set_rate_tiers(int on) { (void)on; }", self.gp)
        self.assertIn("void gameplay_set_rate_pin(int slot) { (void)slot; }", self.gp)
        self.assertIn("int gameplay_actor_draw_pose(const gameplay_t *g, int slot, float frac, float pos[3], float *yaw) { (void)g;", self.gp)

    def test_slot_reuse_resets_the_state(self):
        self.assertIn("memset(&gp_rate[slot], 0, sizeof(gp_rate[slot]));", self.gp)

    def test_level_switch_pin_and_draw(self):
        self.assertIn("gameplay_set_rate_tiers(campaign_mode && !firefight_mode && !mp_mode && !cinema_mode && !cinematic_on && rate_video_ok && menu_ai_move_hz_tiers());", self.level)
        self.assertIn("rate_video_ok = !video || (video_preset_of(saved) != VIDEO_PRESET_FIDELITY && video_preset_of(saved) != VIDEO_PRESET_XTREME);", self.level)
        self.assertIn("gameplay_set_rate_pin(aimf.target.actor);", self.level)
        self.assertIn("gameplay_set_rate_pin(-1); return; }", self.level)
        at = self.level.index("gameplay_actor_draw_pose(&gameplay,i,")
        self.assertIn("memcpy(p->pos,a->pos,12)", self.level[at:at + 300])   # the fallback is the simulation pose
        self.assertIn("rotation(rate_yaw,0,", self.level[at:at + 400])

    def test_debug_row_has_tiers_step_default(self):
        self.assertIn("#define MENU_AI_HZ_STEPS 31", self.menu_h)
        self.assertIn("#define MENU_AI_HZ_DEFAULT_IDX 30", self.menu_h)
        self.assertIn("menu_ai_move_hz_tiers(void)", self.menu_h)
        self.assertIn('lang_snprintf(value, cap, "%s", "TIERS")', self.menu_draw)
        self.assertIn('*note = "Steps a second enemies walk. Not saved.";', self.menu_draw)   # the note is unchanged (cut, never add)


if __name__ == "__main__":
    unittest.main()
