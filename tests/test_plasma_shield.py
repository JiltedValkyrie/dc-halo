"""The Chief's shield flare on the arms: the exporter's facts, plasma_shield.h on the host, the player's shield damage, and the level.c contract.

OpenCE traces are in tools/assets/plasma_shield.py and src/plasma_shield.h. The flare is driven by recent shield damage only (no recharge flare)."""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import plasma_shield as ps  # noqa: E402

LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
GAMEPLAY = (ROOT / "src/gameplay.c").read_text(encoding="utf-8", errors="replace")
CC = shutil.which("gcc") or shutil.which("cc")
BIN = ROOT / "assets_build/a10/shield.bin"


def body(name, text=LEVEL):
    m = re.search(r"^(?:static )?[^\n(]*\b" + name + r"\([^)]*\) \{.*?^\}", text, re.M | re.S)
    assert m, name
    return m.group()


class ExporterTests(unittest.TestCase):
    def test_layout_and_tile(self):
        self.assertEqual(ps.SIZE, 2144)
        tile = __import__("numpy").arange(16, dtype="<u2")
        self.assertEqual(int(ps.argb4444(__import__("numpy").array([255]), __import__("numpy").array([255]))[0]), 0xFFFF)
        self.assertEqual(int(ps.argb4444(__import__("numpy").array([0]), __import__("numpy").array([255]))[0]), 0x0FFF)   # rgb is the luminance alone: alpha enters once, in the vertex colour
        self.assertEqual(int(ps.argb4444(__import__("numpy").array([255]), __import__("numpy").array([0]))[0]), 0xF000)
        self.assertEqual(len(tile), 16)

    @unittest.skipUnless(BIN.exists(), "assets_build/a10/shield.bin not built (export_map_info.py --map a10)")
    def test_built_file_has_the_cyborg_shader(self):
        d = ps.parse(BIN.read_bytes())
        self.assertAlmostEqual(d["damage_exponent"], 0.25)   # `very early`
        self.assertAlmostEqual(d["offset_amount"], 0.03, places=5)
        self.assertEqual(d["primary"][4], 10.0)
        self.assertEqual(d["secondary"][4], 6.0)


@unittest.skipUnless(CC and BIN.exists(), "no host compiler or shield.bin not built")
class HostMathTests(unittest.TestCase):
    def test_plasma_shield_header(self):
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / "plasma_shield_test.exe"
            env = dict(os.environ, PATH=str(Path(CC).parent) + os.pathsep + os.environ.get("PATH", ""))
            build = subprocess.run([CC, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-I", str(ROOT / "src"),
                                    "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/plasma_shield_test.c"),
                                    str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)],
                                   capture_output=True, text=True, cwd=ROOT, env=env)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe), str(BIN)], capture_output=True, text=True, cwd=ROOT, env=env)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("plasma_shield OK", run.stdout)


class StagingTests(unittest.TestCase):
    """The flare never drew on a10: build_a10.py (now build_map.stage_a10_disc) staged map.bin but not shield.bin (only build_map.py stage_map did)."""

    def test_both_stagers_carry_shield_bin(self):
        text = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        for name, part in (("stage_a10_disc", text[text.index("def stage_a10_disc("):text.index("def main(")]), ("stage_map", text[text.index("def stage_map("):text.index("def built(")])):
            self.assertIn('"shield.bin"', part, name)

    def test_staged_disc_maps_keep_the_built_file(self):
        disc = ROOT / "assets_build/disc"
        for built in sorted((ROOT / "assets_build").glob("*/shield.bin")):
            staged = disc / built.parent.name / "shield.bin"
            if staged.parent.is_dir() and built.parent.name != "disc":
                self.assertEqual(staged.read_bytes(), built.read_bytes(), f"{staged} missing or stale: restage the map")

    @unittest.skipUnless(BIN.exists(), "assets_build/a10/shield.bin not built")
    def test_tile_is_not_darkened_twice(self):
        tile = ps.parse(BIN.read_bytes())["tile"]
        rgb = (tile & 0xF).astype("float64").mean() / 15.0
        self.assertGreater(rgb, 0.35)   # luminance alone (0.45); luminance x alpha was 0.2 and the flare came out at about 9% of its colour


class ContractTests(unittest.TestCase):
    def test_player_shield_damage_follows_damage_c(self):
        self.assertIn("if (shield_hit) pl->shield_damage = 1.0f;", GAMEPLAY)   # damage.c:994: not set by the hit that depleted the shield
        tick = body("tick_player_shield", GAMEPLAY)
        self.assertIn("p->shield_damage -= GP_DAMAGE_DECAY;", tick)             # damage.c:2169-2170
        self.assertIn("p->shield_damage_timer = -1", tick)                       # damage.c:2178-2182

    def test_flare_costs_nothing_at_rest(self):
        view = body("draw_viewmodel")
        self.assertIn("if (translucent && gameplay.player.shield_damage > 0.0f) draw_shield_arms(armsmodel);", view)
        arms = body("draw_shield_arms")
        self.assertLess(arms.index("shield_ready()"), arms.index("plasma_shield_frame("))
        self.assertIn("shield_overlay = 1;", arms)

    def test_flare_is_resident_only_and_forgotten_with_the_pvr(self):
        self.assertEqual(LEVEL.count("shield_tex_forget();"), 2)                 # level_pvr_start and menu_pvr_start, beside matcap_tex_forget
        self.assertIn("shield_fx_state = 0;", body("load_assets"))
        part = body("draw_shield_part")
        self.assertIn("!textures[m->tex[shader]].mem", part)
        self.assertIn("env_mode = 6;", part)
        self.assertLess(LEVEL.index("else if (env_mode == 6)"), LEVEL.index("else if (env_mode >= 4)"))

    def test_death_and_revert_end_the_flare(self):
        self.assertIn("gameplay.player.shield_damage = 0.0f;", body("player_death_reset"))


class CarryOverTests(unittest.TestCase):
    """A map change must not carry the old map's per-map statics (2026-10-21 audit, docs/PERF_NOTES.md "Map change carry-over")."""

    def test_hud_sound_tags_set_whether_or_not_map_bin_was_read(self):
        self.assertIn("if (map_data()->loaded && map_data()->hud_sounds[0] != WPN_NONE)", LEVEL)
        self.assertIn("hud_sound_set_tags(hud_sound_default_tags);", body("level_set_map"))

    def test_help_banner_and_pending_help_screen_end_with_the_map(self):
        begin = body("campaign_begin_state")
        self.assertIn("objective_banner_index=-1;objective_banner_until=0;scenario_help_pending=-1;", begin)


if __name__ == "__main__":
    unittest.main()
