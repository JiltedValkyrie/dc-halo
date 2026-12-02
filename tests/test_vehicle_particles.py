"""VEHICLE PARTICLES (Halo: DCE DEPARTURE, her ruling 2026-10-25): the share of OpenCE's particle count the vehicles' effects make, set by QUALITY (50 / 70 / 80 / 100 %) and the VIDEO EFFECTS row
(25 to 100 %). The function and its rounding are host tested in C (tests/vehicle_fx_density_test.c), the tyre effects in tests/matfx_test.c, the menu row in tests/menu_test.c and the byte in
tests/settings_test.c; level.c cannot be built on the host, so its glue is pinned as source text, and the README and docs/CONTROLS.md must say the same table (AGENTS.md).
Run: python -m unittest tests.test_vehicle_particles"""
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def source(rel):
    return (ROOT / rel).read_text(encoding="utf8").replace("\r\n", "\n")


class Numbers(unittest.TestCase):
    def test_c_density(self):
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("no gcc")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "vehicle_fx_density_test.exe"
            build = subprocess.run([cc, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"), str(ROOT / "tests/vehicle_fx_density_test.c"),
                                    str(ROOT / "src/vehicle_fx_density.c"), "-lm", "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("vehicle_fx_density_test: ok", run.stdout)


class Wiring(unittest.TestCase):
    level = source("src/level.c")
    menu_c = source("src/menu.c")
    menu_h = source("src/menu.h")
    matfx = source("src/matfx.c")

    def test_the_table_is_hers(self):
        self.assertIn("const uint8_t video_vehicle_particle_pct[VIDEO_VEHICLE_PARTICLE_COUNT] = { 25, 40, 50, 60, 70, 80, 90, 100 };", self.menu_c)
        pct = [25, 40, 50, 60, 70, 80, 90, 100]
        for name, want in (("VIDEO_VEH_PERFORMANCE", 50), ("VIDEO_VEH_BALANCED", 50), ("VIDEO_VEH_DEFAULT", 70), ("VIDEO_VEH_FIDELITY", 80), ("VIDEO_VEH_XTREME", 100)):
            index = int(re.search(r"#define %s (\d)" % name, self.menu_h).group(1))
            self.assertEqual(pct[index], want, name)
        rows = re.findall(r"VIDEO_VEH_(PERFORMANCE|BALANCED|DEFAULT|FIDELITY|XTREME)(?=,)", self.menu_c)
        self.assertEqual(rows, ["PERFORMANCE", "BALANCED", "FIDELITY", "XTREME", "PERFORMANCE", "DEFAULT", "FIDELITY", "XTREME"])   # one per preset, in the presets' order (the settings diet: Balanced 50 %); #333: then the rows before her b6 orders (video_presets_v43, Balanced 70 %)

    def test_every_emitter_reads_the_one_function(self):
        self.assertIn("vehicle_fx_set_percent(video && video->vehicle_particles >= 0 && video->vehicle_particles < VIDEO_VEHICLE_PARTICLE_COUNT ? video_vehicle_particle_pct[video->vehicle_particles] : 100);", self.level)
        self.assertIn("if(timer<vehicle_fx_period(0.25f,vehicle_fx_density())) return;", self.level)                       # the damaged vehicles' smoke
        self.assertIn("if (i >= att_insts && i < att_script0) rate *= vehicle_fx_density();", self.level)                     # the vehicles' attachment emitters
        self.assertIn("if (e->vehicle) c = (float)vehicle_fx_count((unsigned)c, vehicle_fx_density());", self.matfx)          # tyre effects and the death effect
        self.assertIn("start((unsigned)r, point, forward, 0.0f, 1, vehicle);", self.matfx)                                    # death_effect (#111: shared with the Flood body effects)
        self.assertIn("int matfx_effect(uint32_t effect_tag, const float point[3], const float forward[3]) { return death_effect(effect_tag, point, forward, 1); }", self.matfx)                                          # matfx_effect: the vehicle death effect
        self.assertIn("start((unsigned)r, point, forward, scale, 0, 1);", self.matfx)                                         # matfx_vehicle: a tyre slip event
        self.assertIn("start((unsigned)r, point, normal, 0.0f, 0, 0);", self.matfx)                                           # a foot effect is not a vehicle's
        # no random number in the density itself
        density = source("src/vehicle_fx_density.c")
        for word in ("rand", "frand", "random"):
            self.assertNotIn(word, density)

    def test_the_row_is_on_effects_and_the_byte_is_free(self):
        self.assertIn("{ VROW_PARTICLES, VROW_VEHICLE_PARTICLES, VROW_SHADER_WATER, VROW_WEAPON_SHAKE, VROW_FILTER },", self.menu_c)
        self.assertIn("const int video_tab_row_count[VIDEO_TABS_ALL] = { 9, 3 + PVR_FX_CAMERA_N, 5, 6, 5 + PVR_FX_EFFECTS_N, 9 + XF_INFO_N, 11, 11, 11, 9, 6, PVR_FX_TAB_COUNTS 2 };", self.menu_c)   # INFO + XF_INFO_N: FAST CACHE WRITES on a PARITYTEST image (#438 / #436)   # AI 7 -> 9: AI FAST COLL (1a128a4b), AI HENS EYES (a0f7fda6)   # SKULLS 2: GRUNT + ALL SKULLS (#473, 3c77c4f9)   # INFO 9: #265 FAR ENEMY CAP, ENEMY FADE START   # RENDER 11: the flashlight rows (F-FLASH-TUNE) and the two lamp rows (F-LIGHT-MODES)   # DISPLAY 10 since HUD SIZE (#234)   # EFFECTS 7 since BRIGHTNESS / CONTRAST (5 with EYE ADAPT, #218)   # DISTANCE 5 (F-BUMP-REMOVE: the BUMP MAP row is gone); COMPARE 9 (KEEP ACROSS BSP, F142); TOOLS was 9 then, 11 now (index 8), and the 7 after it is the AI tab (9972dcbf: the BSP CHUNKS row; it was 6) (HIDE GRAV LIFT, GIVE OVER SHIELD, GIVE CAMO before UPFAILS, the last row); WORLD 5: FAR PROPS row; OBJECTS 7 since the AUTO FLASHLIGHT row went (#276, 2026-11-11; menu_test pins both)
        settings = source("src/settings.c")
        self.assertIn("bits 3-6: VEHICLE PARTICLES + 1", settings)
        self.assertIn("const int stored = version >= 38 ? data[VIDEO_MORE_AT + 15] >> 3 & 15 : 0;", settings)
        self.assertIn("SETTINGS_SIZE 371", source("src/settings.h")); self.assertIn("SETTINGS_SIZE_V42 328", source("src/settings.h"))   # VEHICLE PARTICLES took no byte (334: RECORDINGS bytes 330-333); byte 322 is the dev DEBUG rows (2026-10-27), byte 324 the CAMPAIGN FOV (2026-10-28), no new version
        self.assertIn("v.vehicle_particles = VIDEO_VEHICLE_PARTICLE_COUNT - 1;", source("src/gallery.h"))   # the extras viewer: everything on

    def test_readme_and_controls_say_the_same_table(self):
        readme, controls = source("docs/GAME_GUIDE.md"), source("docs/CONTROLS.md")
        self.assertIn("| Vehicle particles (the vehicles' own dust, spray, smoke, fire and exhaust, as a share of Halo's count) | 50% | 50% |", readme)
        self.assertIn("| EFFECTS | Particles, Vehicle particles, Water ripples, Weapon shake, Bloom (On / Off, off by default), Godrays (On / Off, off by default), Filter (test images also: Grass, Snow) |", readme)   # #333
        self.assertIn("| Vehicle particles | 25, 40, 50, 60, 70, 80, 90, 100 % |", readme)
        self.assertIn("  | Vehicle particles | 50% | 50% |", controls)
        self.assertIn("| EFFECTS | Particles, Vehicle particles, Water ripples (OFF, 25 / 50 / 75 / 100 %", controls)
        self.assertIn("**Vehicle particles** (Halo: DCE DEPARTURE", controls)
        # the in-game hint says what the row does, in the HUD's capitals
        draw = source("src/menu_draw.c")
        self.assertIn('*label = "VEHICLE PARTICLES";', draw)
        self.assertIn('"Dust, spray, smoke and fire from vehicles."', draw)   # pass 2 wording (Gouache / Scholar 11-03): what, nothing else; the guide keeps the table


if __name__ == "__main__":
    unittest.main()
