"""MULTIPLAYER game engine (src/mp_engine.h, docs/archive/multiplayer/MP_PORT_PLAN.md S1): host test of the Slayer / Team Slayer rules against OpenCE's numbers
(game/game_engine.c, game/game_engine_slayer.c, game/players.c), strict and with the Dreamcast math flags, plus the source pins. No assets needed.
Run: python -m unittest tests.test_mp_engine"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def sh4zam_include():
    for candidate in (ROOT / "third_party/sh4zam/include", Path(os.environ.get("SH4ZAM", "")) / "include"):
        if (candidate / "sh4zam/shz_sh4zam.h").exists():
            return candidate
    return None


class MpEngineHost(unittest.TestCase):
    def run_c(self, flags, test="mp_engine_test.c", tag="mp_engine"):
        inc = sh4zam_include()
        if not CC or not inc:
            self.skipTest("needs a host compiler and SH4ZAM (third_party/sh4zam or SH4ZAM)")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([CC, "-std=c11", "-O2", *flags, "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(inc),
                            str(ROOT / "tests" / test), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn(f"{tag}: 0 failures", run.stdout)

    def test_rules_strict(self):
        self.run_c([])

    def test_rules_dc_math_flags(self):
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"])

    def test_nav_routes(self):   # S3 src/mp_nav.h
        self.run_c([], "mp_nav_test.c", "mp_nav")
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "mp_nav_test.c", "mp_nav")

    def test_bot_brain(self):   # S3 src/mp_bot.h
        self.run_c([], "mp_bot_test.c", "mp_bot")
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "mp_bot_test.c", "mp_bot")


class MpEngineSource(unittest.TestCase):
    def setUp(self):
        self.text = (ROOT / "src/mp_engine.h").read_text(encoding="utf-8")

    def test_cites_opence(self):
        for cite in ("game_engine.c:6046 build_game_variant_slayer", "game_engine.c:4978 game_engine_player_killed", "game_engine.c:9298 game_engine_should_spawn_player",
                     "players.c:1273 find_best_starting_location_index", "game_engine_slayer.c", "game_statistics.c", "game_engine.c:8832 game_engine_update_item_spawn"):
            self.assertIn(cite, self.text)

    def test_pure_and_sh4zam(self):
        self.assertNotIn("#include <kos", self.text)
        self.assertIn("sh4zam/shz_sh4zam.h", self.text)
        self.assertIsNone(re.search(r"\b(sqrtf|powf)\(", self.text), "SH4ZAM first: shz_sqrtf / shz_powf")

    def test_no_resident_state(self):
        self.assertIsNone(re.search(r"^static (?!inline)", self.text, re.M), "header holds no static data: the game state is the caller's (heap in an MP run)")


class MpBotSource(unittest.TestCase):
    """S3: bots have no distance cap (her rule) and stay pure; the campaign gates they skip are named in the header (plan section 5)."""

    def setUp(self):
        self.bot = (ROOT / "src/mp_bot.h").read_text(encoding="utf-8")
        self.nav = (ROOT / "src/mp_nav.h").read_text(encoding="utf-8")

    def test_pure_and_sh4zam(self):
        for text in (self.bot, self.nav):
            self.assertNotIn("#include <kos", text)
            self.assertIn("sh4zam/shz_sh4zam.h", text)
            self.assertIsNone(re.search(r"\b(sqrtf|powf|sinf|cosf)\(", text), "SH4ZAM first")
            self.assertIsNone(re.search(r"^static (?!inline)", text, re.M), "no static data: bot and search state are the caller's")

    def test_no_distance_cap(self):
        code = "\n".join(l.split("/*")[0] for l in self.bot.splitlines() if not l.lstrip().startswith("*"))
        for gate in ("AI_AWAKE_RANGE", "awake_range", "tick_dormancy", "FFA_SIGHT_WU", "FFA_ENGAGE_WU", "GP_SENSE_BUDGET", "perception_max_distance", "perception_on"):
            self.assertFalse(gate in code, f"campaign distance gate {gate} in the bot code")
        for named in ("AI_AWAKE_RANGE (level.c)", "tick_dormancy (gameplay.c)", "18 wu", "GP_SENSE_BUDGET 4 (gameplay.c)", "FFA_SIGHT_WU / FFA_ENGAGE_WU 30"):
            self.assertIn(named, self.bot, "the header names the gate it skips")
        self.assertIn("interface/motion_sensor.c:1011 should_draw_object", self.bot)
        self.assertIn("ai/action_fight.c:84-93", self.bot)


class GameplayMatchHook(unittest.TestCase):
    """S2: the match hook in gameplay.c is NULL outside a match (campaign relations untouched); behaviour in tests/gameplay_test.c multiplayer_teams."""

    def setUp(self):
        self.gp = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")
        self.gh = (ROOT / "src/gameplay.h").read_text(encoding="utf-8")

    def test_hook_default_null_and_cold(self):
        self.assertIn("static const gameplay_mp_t *mp_match;", self.gp)
        self.assertIn("if (__builtin_expect(mp_match != NULL, 0)) return mp_hostile(a, b);", self.gp)
        self.assertIn("static __attribute__((noinline, cold)) int mp_hostile(", self.gp)
        self.assertIn("if (mp_match && mp_match->damage) mp_match->damage(mp_match->user, body, d->attacker, total);", self.gp)

    def test_mp_factions_past_campaign_factions(self):
        # the campaign's GP_FACTIONS (save bits, allegiance rows: level.c static asserts) must not move
        self.assertIn("enum { GP_NEUTRAL, GP_HUMAN, GP_COVENANT, GP_FLOOD, GP_SENTINEL, GP_UNUSED6, GP_PLAYER, GP_FACTIONS };", self.gh)
        self.assertIn("#define GP_MP_FACTION0 8", self.gh)
        self.assertIn("multiplayer_teams();", (ROOT / "tests/gameplay_test.c").read_text(encoding="utf-8"), "the behaviour test runs from main")


if __name__ == "__main__":
    unittest.main()
