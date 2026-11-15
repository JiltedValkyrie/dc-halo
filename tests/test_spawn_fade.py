"""F-ENEMY-FADE-IN (her order 2026-11-15, Halo: DCE DEPARTURE): a hostile actor that appears in a campaign level fades in over 0.5 s. The pure rule runs on the host
(spawn_fade_test.c); these pins hold the wiring in level.c: campaign only (no FIREFIGHT / OUTPOST, cutscene, match), hostile free standing actors only, the level's own
population starts drawn, the veil's translucent path takes it, the MP ELF is untouched."""
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))


class Wiring(unittest.TestCase):
    def setUp(self):
        self.level = read("src/level.c")
        at = self.level.index("static void actor_veil_frame(float dt) {")
        self.frame = self.level[at:self.level.index("/* body_start: a new body takes its actor's alpha", at)]
        at = self.level.index("static float placement_veil(const placement_t *pl) {")
        self.veil = self.level[at:self.level.index("\n}\n", at)]

    def test_header_included_and_state_is_not_in_the_mp_elf(self):
        self.assertIn('#include "spawn_fade.h"', self.level)
        at = self.level.index("static sfade_t sfade[GP_MAX_ACTORS];")
        self.assertEqual(self.level[at - 900:at].count("#if !DCE_MULTIPLAYER"), 1)
        self.assertIn("static uint32_t sfade_calm;", self.level)

    def test_campaign_only_hostile_free_standing(self):
        self.assertIn("const int fade_in_on = campaign_mode && !cinema_mode && !cinematic_on && !firefight_mode;", self.frame)
        self.assertIn("fade_in_on && a->state != GP_DEAD && faction_hostile_to_player(a->faction) && !actor_vehicle[i] && !(a->ai_flags & GP_AI_SEATED)", self.frame)
        self.assertIn("sfade_step(&sfade[i], a->id,", self.frame)

    def test_the_levels_own_population_starts_drawn(self):
        reset = self.level[self.level.index("static void actor_death_reset(int drops) {"):]
        reset = reset[:reset.index("\n}\n")]
        self.assertIn("memset(sfade, 0, sizeof(sfade)); sfade_calm = 0;", reset)
        self.assertIn("if (sfade_calm < SFADE_SETTLE_TICKS) sfade_calm++;", self.frame)

    def test_a_vacated_slot_fades_the_next_actor(self):
        self.assertIn("sfade[i].valid = 0;", self.frame)

    def test_the_veil_path_takes_the_lower_alpha(self):
        self.assertIn("sfade[pl->actor].valid && sfade[pl->actor].alpha < a) a = sfade[pl->actor].alpha;", self.veil)
        self.assertLess(self.veil.index("float a = veil_on"), self.veil.index("sfade[pl->actor]"))

    def test_the_veil_user_does_not_need_veil_on(self):
        # the draw loop's skip / translucent decisions read placement_veil's value, not veil_on: the fade works at OBJECT DISTANCE FAR too
        self.assertIn("const float veil_a = placement_veil(pl);   /* ENEMY HIDE: 0 hidden;", self.level)
        self.assertIn("|| veil_a < 1.0f ||", self.level)


class HostRule(unittest.TestCase):
    def test_rule(self):
        gcc = shutil.which("gcc")
        if not gcc:
            self.skipTest("no host gcc")
        with tempfile.TemporaryDirectory() as d:
            exe = Path(d) / "t.exe"
            r = subprocess.run([gcc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/spawn_fade_test.c"), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertIn("spawn_fade_test OK", r.stdout)


if __name__ == "__main__":
    unittest.main()
