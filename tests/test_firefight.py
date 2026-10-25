"""FIREFIGHT piece A (docs/plans/FIREFIGHT.md): the host tests of the arena and the in-memory campaign, and the source pins that keep the departure label, the
hosted wiring and the agreement of the menu, README and CONTROLS. The arena itself runs in level.c and is booted by the user."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def sh4zam_include():
    for candidate in (ROOT / "third_party/sh4zam/include", Path(os.environ.get("SH4ZAM", "")) / "include"):
        if (candidate / "sh4zam/shz_sh4zam.h").exists():
            return candidate
    return None


class FirefightHost(unittest.TestCase):
    def run_c(self, sources, extra=()):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs a compiler")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "t.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), *extra, *[str(ROOT / s) for s in sources], "-lm", "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            return result.stdout

    def test_arena(self):
        self.assertIn("firefight_test: ok", self.run_c(["tests/firefight_test.c"]))

    def test_campaign_synth(self):
        inc = sh4zam_include()
        if not inc:
            self.skipTest("needs SH4ZAM")
        sw = inc.parent / "source/sw/shz_xmtrx_sw.c"
        self.assertIn("campaign_synth_test: ok", self.run_c(["tests/campaign_synth_test.c", "src/campaign.c"], ["-I", str(inc), str(sw)]))


class FirefightPins(unittest.TestCase):
    def test_departure_label(self):
        for path in ("src/firefight.h", "docs/plans/FIREFIGHT.md"):
            self.assertIn("DEPARTURE, not OpenCE", read(path), path)
        self.assertIn("not in the original Halo", read("README.md"))
        self.assertIn("DEPARTURE, not in OpenCE", read("docs/CONTROLS.md"))
        self.assertIn("DEPARTURE, not OpenCE", read("docs/MENU_LAYOUT.md"))
        self.assertIn("not in the original game", read("src/menu_draw.c"))

    def test_menu_wiring(self):
        menu_h = read("src/menu.h")
        self.assertIn("#define FIREFIGHT_MODE 1", menu_h)
        self.assertIn("#define MAIN_ROWS (5 + GALLERY_MODE + FIREFIGHT_MODE)", menu_h)
        self.assertIn("m->launch_level = 9;", read("src/menu.c"))
        main_c = read("src/main.c")
        self.assertIn("level_firefight(&menu.controls,&menu.video,", main_c)
        self.assertIn("if(action!=6) audio_shutdown();", main_c)   # the title stream is shut down: the campaign's sound runs
        self.assertIn('"FIREFIGHT"', read("src/menu_draw.c"))

    def test_hosted_wiring(self):
        level = read("src/level.c")
        for needle in ("if (firefight_mode) return load_assets_firefight(name);", "coll_set_analytic(1);", "coll_set_extra(firefight_extra_trace);",
                       "if (firefight_mode) pcount = firefight_ring_rows(table, mcount, rows);", "campaign_synth(&campaign, &start, FF_SPAWN_ROWS)",
                       "firefight_draw(0);", "firefight_draw(1);", "ff_props_update(&ff_world, cam[0], cam[1]);", "coll_set_analytic(0);",
                       "!weapon_has(&weapon,k) && !firefight_mode"):
            self.assertIn(needle, level, needle)
        self.assertIn("int coll_loaded(void) { return nodes != NULL || analytic_on; }", read("src/collision.c"))
        self.assertIn("int campaign_synth(campaign_t *c", read("src/campaign.h"))

    def test_no_save_and_no_settings(self):
        level = read("src/level.c")
        start = level.index("int level_firefight(")
        body = level[start:]
        for forbidden in ("save_write(", "save_vmu_write(", "settings_save("):
            self.assertNotIn(forbidden, body)   # the mode writes nothing
        self.assertIn("#define VERSION 38", read("src/settings.c"))   # HALOCFG is untouched

    def test_ring_only_what_the_host_has(self):
        level = read("src/level.c")
        self.assertIn("!ff_pak_has(table, mcount, d->model_tag) || !ff_pak_has(table, mcount, d->fp_model)", level)
        self.assertIn('prefer[] = { "d40", "b30" }', level)


if __name__ == "__main__":
    unittest.main()
