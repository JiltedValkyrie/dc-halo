"""Hit direction arrows and the enemy muzzle flash of OUTPOST FIREFIGHT (src/firefight_hits.h, level.c firefight_hits_draw, fx.c fx_enemy_flash). Halo: DCE DEPARTURE from OpenCE's four fixed
damage arrows (interface/hud_unit.c:628, effects/player_effects.c:1282). The host test runs the slots, the fade, the bearing and the shapes; the pins cover the wiring and the texts a boot would
miss. Run: python tests/test_firefight_hits.py"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc")) or shutil.which("cc")


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


@unittest.skipUnless(CC, "no C compiler")
class Host(unittest.TestCase):
    def test_arrows(self):
        with tempfile.TemporaryDirectory() as t:
            exe = Path(t) / "t.exe"
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "third_party/SH4DER-PVR/include"),
                            str(ROOT / "tests/firefight_hits_test.c"), "-o", str(exe), "-lm"], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("firefight_hits_test: ok", out.stdout)


class Pins(unittest.TestCase):
    def test_the_wiring(self):
        level = read("src/level.c")
        self.assertIn("fhit_t hits;", level)
        self.assertIn("fhit_add(&ff.hits, gameplay.player.hit_source, gameplay.player_pos)", level)
        self.assertIn("fhit_tick(&ff.hits, dt);", level)
        self.assertIn("if (!firefight_mode && !gameplay.player.hit_ownerless) hud_game_hit(", level)   # never two sets of arrows
        hud = re.search(r"static void firefight_hud\(void\) \{\n(.*?)\n\}\n", level, re.S).group(1)
        self.assertLess(hud.index("if (ff.report_on) {"), hud.index("firefight_hits_draw();"))
        self.assertLess(hud.index("firefight_hits_draw();"), hud.index("firefight_tags_draw();"))
        draw = re.search(r"static void firefight_hits_draw\(void\) \{\n(.*?)\n\}\n", level, re.S).group(1)
        for needle in ("gameplay.player.dead", "fhit_arrows(&ff.hits, view_eye, right_axis, fwd_axis, a)", "fhit_triangle(", "FHIT_RED"):
            self.assertIn(needle, draw, needle)
        self.assertIn("fx_enemy_flash(&fx_pool,pos,t && !t->hitscan)", level)
        self.assertIn("!ff_is_bot_id(id)", level)   # the bots' own shots keep the plain flash

    def test_the_header_is_pure_and_documented(self):
        header = read("src/firefight_hits.h")
        for word in ("shz_atan2f", "shz_vec3_dot", "shz_inv_sqrtf"):
            self.assertIn(word, header, word)
        for word in ("kos.h", "pvr_", "level.c include"):
            self.assertNotIn(word, header)
        self.assertIn("interface/hud_unit.c:628", header)   # the OpenCE source it departs from
        self.assertIn("player_effects.c:1282", header)
        hold = re.search(r"#define FHIT_HOLD_S ([\d.]+)f", header).group(1)
        life = re.search(r"#define FHIT_LIFE_S ([\d.]+)f", header).group(1)
        n = re.search(r"#define FHIT_MAX (\d+)", header).group(1)
        readme = " ".join(read("docs/GAME_GUIDE.md").split())
        layout = " ".join(read("docs/archive/ui/MENU_LAYOUT.md").split()) if (ROOT / "docs/archive/ui/MENU_LAYOUT.md").exists() else ""
        self.assertIn("HIT DIRECTION", readme)
        self.assertIn("ENEMY MUZZLE FLASH", readme)
        self.assertIn("up to %s at once" % {"4": "four"}[n], readme)
        self.assertIn("full for one second and gone by one and a half", readme)
        self.assertEqual((hold, life), ("1.0", "1.5"))
        if layout:
            self.assertIn("OUTPOST FIREFIGHT HIT DIRECTION", layout)
            self.assertIn("full strength for 1.0 s", layout)
        self.assertIn("Hit direction (OUTPOST FIREFIGHT", read("docs/CONTROLS.md"))
        for doc in (readme,) + ((layout,) if layout else ()):
            for secret in ("Itagaki", "jiggle", "Halo 2 Chief"):
                self.assertNotIn(secret, doc)

    def test_the_flash(self):
        fx_h, fx_c = read("src/fx.h"), read("src/fx.c")
        self.assertIn("void fx_enemy_flash(fx_t *fx, const float pos[3], int plasma);", fx_h)
        self.assertIn("void fx_enemy_flash(fx_t *fx, const float pos[3], int plasma) {", fx_c)
        self.assertIn("fx_enemy_flash", read("tests/fx_test.c"))


if __name__ == "__main__":
    unittest.main()
