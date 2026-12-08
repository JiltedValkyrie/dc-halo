"""#265 F-ENEMY-FADE-80 (her order 2026-11-15: enemies fade in by distance from 80 wu as their xxfar, no tier fades; Lead: a fixed rule, xxfar at least past
55 wu, DEBUG test rows instead of a cap) and #409 F-PELICAN-SHIP-REACH (Pelicans take the dropship's rows). Source pins plus a host check of the two header rules."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


class PelicanShipTests(unittest.TestCase):
    def test_the_pelican_takes_the_ship_rows(self):
        level = read("src/level.c")
        start = level.index("static const char *const ENEMY_SHIP_MODELS[] = {")
        body = level[start:level.index("};", start)]
        self.assertIn('"vehicles\\\\c_dropship\\\\c_dropship", "vehicles\\\\pelican\\\\pelican",', body)


class EnemyFadeTests(unittest.TestCase):
    def setUp(self):
        self.level = read("src/level.c")
        start = self.level.index("static void actor_veil_frame(float dt) {")
        self.veil = self.level[start:self.level.index("\n}\n", start)]

    def test_the_reach_is_the_fixed_rule_not_the_slider(self):
        self.assertIn("#define ENEMY_FADE_WU 80.0f", self.level)
        self.assertIn("const float reach = shz_fminf(menu_dev_image ? menu_enemy_fade_wu() : ENEMY_FADE_WU, map_far)", self.veil)
        self.assertNotIn("object_reach()", self.veil)
        self.assertNotIn("reach < far_gameplay", self.veil)   # on at every OBJECT DISTANCE

    def test_idle_enemies_take_the_distance_fade_fighters_do_not(self):
        self.assertIn("if (actor_engaged(a) || actor_shooter(i)) { want[i] = 1.0f; continue; }", self.veil)
        self.assertIn("want[i] = d2 < reach2 ? reach_fade(reach, d2) : 0.0f;", self.veil)
        self.assertIn("veil[slot].alpha = shz_clampf(want, veil[slot].alpha - step, veil[slot].alpha + step);", self.level)

    def test_the_cap_is_debug_only_and_drops_the_furthest(self):
        self.assertIn("const int cap = menu_dev_image ? menu_enemy_cap_value() : 0;", self.veil)
        self.assertIn("if (nearer >= cap) want[i] = 0.0f;", self.veil)
        menu_c = read("src/menu.c")
        self.assertIn("if (!menu_dev_image) { menu_enemy_cap = 0; menu_enemy_fade = MENU_ENEMY_FADE_DEFAULT; menu_ai_move_hz = MENU_AI_HZ_DEFAULT_IDX; }", menu_c)
        self.assertIn("VROW_DEBUG_LADDER, VROW_DEBUG_ENEMY_CAP, VROW_DEBUG_ENEMY_FADE XF_INFO_ROWS },", menu_c)
        self.assertNotIn("menu_enemy", read("src/settings.c"))   # never saved

    def test_past_55_wu_an_enemy_is_its_super_xfar(self):
        self.assertIn("if (enemy_xxfar && mode == IMPOSTOR_DRAW_NEAR) mode = IMPOSTOR_DRAW_FAR;", self.level)
        self.assertIn("(enemy_xxfar || model_tier_sxfar_hold(", self.level)
        self.assertIn("campaign_mode && !firefight_mode && !pl->vehicle && !pl->seated && placement_enemy(pl)", self.level)

    def test_host_rules(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host compiler unavailable")
        src = r"""
#include <stdio.h>
#include <math.h>
#define shz_fabsf fabsf
#include "model_tier.h"
int menu_carve_start, menu_carve_end, menu_vig_classic, menu_carve_lum_pct, menu_carve_share_pct, menu_theatre_pick;
int menu_enemy_cap, menu_enemy_fade = MENU_ENEMY_FADE_DEFAULT;
int main(void) {
    int bad = 0;
    bad += model_tier_sxfar_enemy(54.9f * 54.9f, 0, 0.25f) != 0;
    bad += model_tier_sxfar_enemy(55.4f * 55.4f, 0, 0.25f) != 0;   /* in at 55.5 */
    bad += model_tier_sxfar_enemy(55.6f * 55.6f, 0, 0.25f) != 1;
    bad += model_tier_sxfar_enemy(55.1f * 55.1f, 1, 0.25f) != 1;   /* out at 55 */
    bad += model_tier_sxfar_enemy(54.9f * 54.9f, 1, 0.25f) != 0;
    bad += menu_enemy_cap_value() != 0 || menu_enemy_fade_wu() != 80.0f;   /* the defaults are the release rule */
    menu_enemy_cap = 5; bad += menu_enemy_cap_value() != 32;
    menu_enemy_fade = 0; bad += menu_enemy_fade_wu() != 55.0f;
    menu_enemy_fade = 9; bad += menu_enemy_fade_wu() != 80.0f;   /* out of range: the default */
    printf("%d fails\n", bad);
    return bad != 0;
}
"""
        with tempfile.TemporaryDirectory() as directory:
            c = Path(directory) / "enemy_fade_80_test.c"
            exe = Path(directory) / "enemy_fade_80_test.exe"
            c.write_text(src, encoding="utf-8")
            menu_h = read("src/menu.h")
            start = menu_h.index("#define MENU_ENEMY_CAP_STEPS")
            (Path(directory) / "enemy_rows.h").write_text(menu_h[start:menu_h.index("extern int menu_theatre_pick;", start)], encoding="utf-8")
            c.write_text(src.replace('#include "model_tier.h"', '#include "model_tier.h"\n#include "enemy_rows.h"'), encoding="utf-8")
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I" + directory,
                            str(c), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)


if __name__ == "__main__":
    unittest.main()
