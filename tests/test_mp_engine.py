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
    def run_c(self, flags, test="mp_engine_test.c", tag="mp_engine", sources=()):
        inc = sh4zam_include()
        if not CC or not inc:
            self.skipTest("needs a host compiler and SH4ZAM (third_party/sh4zam or SH4ZAM)")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([CC, "-std=c11", "-O2", *flags, "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(inc),
                            str(ROOT / "tests" / test), *(str(ROOT / s) for s in sources), "-lm", "-o", str(exe)], check=True)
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

    def test_match_glue(self):   # S5 src/mp_level.h + src/mp_video.h (video_apply_preset: menu.c and what it links)
        src = ("src/menu.c", "src/settings.c", "src/controls.c", "src/map.c")
        self.run_c([], "mp_level_test.c", "mp_level", src)
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "mp_level_test.c", "mp_level", src)

    def test_bot_brain(self):   # S3 src/mp_bot.h
        self.run_c([], "mp_bot_test.c", "mp_bot")
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "mp_bot_test.c", "mp_bot")

    def test_mp_map_table(self):   # S7 src/map_mp.h + src/map.c MP rows (the MP ELF's -D)
        self.run_c(["-DDCE_MULTIPLAYER=1", "-Wundef"], "map_mp_test.c", "map_mp", ("src/map.c",))

    def test_bot_trigger(self):   # B7 src/mp_bot_gun.h (Lead ruling 2026-11-03, Senior's shape)
        self.run_c([], "mp_bot_gun_test.c", "mp_bot_gun")
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"], "mp_bot_gun_test.c", "mp_bot_gun")

    def test_bot_trigger_source(self):   # pure, no player singleton path, refusals named
        t = (ROOT / "src/mp_bot_gun.h").read_text(encoding="utf-8")
        self.assertNotRegex(t, r"#include <(kos|dc/|arch/)")
        self.assertNotRegex(t, r'#include "(weapon|level|gameplay|hud\w*|camera\w*)\.h"')
        self.assertIn("DEPARTURE, no OpenCE source", t)
        for word in ("heat_per_round > 0.0f", "charging_ticks", "zoom_levels >= 2"):
            self.assertIn(word, t)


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


class LevelMatchWiring(unittest.TestCase):
    """S5: level.c's match switches. mp_mode is the constant 0 in the campaign ELF (DCE_MULTIPLAYER 0, gameplay.h's default): the campaign level.o text was compared byte for
    byte against the base on SH-4 (2026-11-03, plan S5 row); these pins keep the shape that makes that true."""

    def setUp(self):
        self.lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.ml = (ROOT / "src/mp_level.h").read_text(encoding="utf-8")

    def test_campaign_build_has_no_match(self):
        self.assertIn('#if DCE_MULTIPLAYER\n#include "mp_level.h"\nstatic int mp_mode;', self.lv)
        self.assertIn("#else\n#define mp_mode 0\nstatic inline void mp_hook_attach(void) {}\n#endif", self.lv)
        self.assertEqual(self.lv.count('#include "mp_level.h"'), 1)

    def test_one_default_switch(self):   # Lead 2026-11-03: DCE_MULTIPLAYER defaults to 0 in ONE header both level.c and gameplay.c see (-Wundef clean)
        gh = (ROOT / "src/gameplay.h").read_text(encoding="utf-8")
        self.assertIn("#ifndef DCE_MULTIPLAYER\n#define DCE_MULTIPLAYER 0 ", gh)
        self.assertLess(self.lv.index('#include "gameplay.h"'), self.lv.index("#if DCE_MULTIPLAYER"))
        # map.c does not include gameplay.h: it tests the -D itself (defined() first, so -Wundef stays clean) and map.h stays byte for byte
        mc = (ROOT / "src/map.c").read_text(encoding="utf-8")
        self.assertIn('#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER', mc)
        self.assertNotIn("#if DCE_MULTIPLAYER", mc)
        self.assertNotIn("MULTIPLAYER", (ROOT / "src/map.h").read_text(encoding="utf-8"))
        for f in (ROOT / "src").glob("*.[ch]"):
            if f.name != "gameplay.h":
                self.assertNotIn("define DCE_MULTIPLAYER", f.read_text(encoding="utf-8", errors="replace"), f.name)

    def test_fire_as_actor_is_projectile_spawn_only(self):   # B7 Senior shape: no player singleton state in a bot's shot
        start = self.lv.index("static int mp_fire_as_actor(")
        body = self.lv[start:self.lv.index("\n}\n", start)]
        pre = self.lv[:start]
        self.assertGreater(pre.rindex("#if DCE_MULTIPLAYER"), pre.rindex("#endif"))   # MP ELF only
        for banned in ("weapon.", "&weapon", "cam[", "aim_cur", "aim_has", "zoom_level", "add_tracer", "sfx_", "player_hand_muzzle"):
            self.assertNotIn(banned, body, banned)
        for used in ("weapon_shot_directions(&w,", "gameplay_hitscan_def(&gameplay, t->projectile_def, origin, dirs[i], slot,", "gameplay_fire_projectile_from(&gameplay, t->projectile_def, origin, dirs[i], slot,"):
            self.assertIn(used, body)

    def test_no_distance_cap_in_a_match(self):   # her rule: AI_AWAKE_RANGE off in a match (plan section 5 gate table)
        self.assertIn("gameplay_set_awake_range(campaign_mode && !firefight_mode && !mp_mode && !cinema_mode", self.lv)

    def test_hook_after_every_gameplay_init(self):   # gameplay_init clears the hook (gameplay.c); the match's level start puts it back at once
        self.assertIn("gameplay_init(&gameplay,difficulty,7);if(mp_mode) mp_hook_attach();", self.lv)
        self.assertIn("if (mp_live && gameplay_mp_get() != &mp_live->hook) printf(", self.lv)

    def test_glue_is_pure(self):
        self.assertNotRegex(self.ml, r"#include <(kos|dc/|arch/)")
        self.assertIn("game_engine.c:3569", self.ml)
        self.assertIn("game_engine.c:7694", self.ml)


if __name__ == "__main__":
    unittest.main()
