"""FIREFIGHT's loot and held weapons as flat sprites (Halo: DCE DEPARTURE; src/ff_sprites.h, level.c ff_loot_collect / ff_draw_loot_sprites / ff_draw_far_held_sprites; docs/archive/firefight/FIREFIGHT.md "Loot and weapons as sprites").
The numbers are host tested in C (tests/ff_sprites_test.c); level.c cannot be built on the host, so its glue is pinned as source text: the campaign's draw is untouched.
Run: python -m unittest tests.test_ff_sprites"""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class Numbers(unittest.TestCase):
    def test_c_header(self):
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("no gcc")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "ff_sprites_test.exe"
            build = subprocess.run([cc, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"), str(ROOT / "tests/ff_sprites_test.c"), "-lm", "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("ff_sprites_test: ok", run.stdout)


class Wiring(unittest.TestCase):
    level = (ROOT / "src/level.c").read_text(encoding="utf8").replace("\r\n", "\n")

    def test_the_campaign_held_code_is_untouched(self):
        # the pinned gameplay functions (tests/test_held_weapons.py digests) are not edited: FIREFIGHT branches in draw_cards
        body = self.level[self.level.index("static void draw_cards(void) {"):self.level.index("/* Upload the impostor atlases of the loaded models")]
        self.assertIn("    if (firefight_mode) {", body)
        head, rest = body.split("    if (firefight_mode) {", 1)
        sprites, tail = rest.split("        return;\n    }\n", 1)
        self.assertIn("ff_loot_collect();", sprites)
        self.assertNotIn("ff_draw_loot_sprites", self.level)   # her boot feedback 2026-10-25: the loot on the ground is the campaign's own cards and models, no sprite
        # her boot 2026-10-27 (hands still a placeholder): every hand's weapon is its real mesh, no card, no far sprite
        self.assertNotIn("ff_draw_held_sprites", self.level)
        self.assertNotIn("ff_draw_far_held_sprites", self.level)
        self.assertNotIn("ff_far_held", self.level)
        self.assertLess(sprites.index("held_mesh_upto = held_count;"), sprites.index("draw_held_cards(argb);"))
        self.assertLess(sprites.index("draw_held_cards(argb);"), sprites.index("held_mesh_upto = 0;"))
        held = self.level[self.level.index("static void draw_held_cards(uint32_t argb) {"):self.level.index("static void ff_draw_missing_sprites(void);")]
        self.assertIn("if (k < held_mesh_upto) {", held)
        self.assertIn("im = NULL;", held)
        self.assertIn("    draw_held_cards(argb);\n}", tail)   # outside FIREFIGHT the cards and the mesh fallback are drawn as before
        capture = self.level[self.level.index("static void capture_held(const model_t"):self.level.index("static void capture_held_card(")]
        self.assertIn("if (w < 0) return;", capture)

    def test_ring_placements_are_drawn_as_models_like_the_campaign(self):
        self.assertNotIn("if(firefight_mode && (pl->kind == 3 || pl->kind == 4)) continue;", self.level)   # the ring is drawn by draw_models, its card or its model

    def test_loot_list_covers_the_far_ring_and_the_drops(self):
        body = self.level[self.level.index("static void ff_loot_collect(void) {"):self.level.index("static void draw_solid_streak(")]
        self.assertIn("if (!firefight_mode) return;", body)
        self.assertIn("(p->kind != 3 && p->kind != 4) || p->hidden || p->absent", body)   # the ring: far records (a gameplay pickup exists only within 3 wu, populate_pickups)
        self.assertIn("!p->occupied || p->model_tag", body)                               # the drops: model_tag 0
        self.assertIn("weapon_item(models[p->model].tag)", body)

    def test_beacons_read_the_same_list(self):
        body = self.level[self.level.index("static void draw_loot_beacons(void) {"):self.level.index("static void draw_projectiles(void) {")]
        self.assertIn("ff_loot_count", body)
        self.assertIn("ff_loot[i]", body)
        self.assertNotIn("gameplay.pickups", body)

    def test_held_weapon_atlases_load_as_in_the_campaign(self):
        self.assertNotIn("ff_held_weapon_model", self.level)   # the pickups of those weapons are their cards: no FIREFIGHT skip in load_cards

    def test_a_drop_without_a_model_is_a_flat_default_sprite(self):
        # a dropped weapon whose world model the host's pak lacks (weapon_world_model -1) would draw nothing: the old default sprite, for that case only
        body = self.level[self.level.index("static void ff_draw_missing_sprites(void) {"):self.level.index("/* The sentinels' beams")]
        self.assertIn("if (e->model >= 0) continue;", body)
        self.assertIn("ffs_default_len(e->kind)", body)
        self.assertIn("ff_sprite(a, b, half, rgb,", body)
        draw = self.level[self.level.index("static void draw_cards(void) {"):self.level.index("/* Upload the impostor atlases of the loaded models")]
        self.assertLess(draw.index("draw_held_cards(argb);"), draw.index("ff_draw_missing_sprites();"))
        self.assertIn("held_mesh_upto = 0;"+chr(10)+"        ff_draw_missing_sprites();", draw)

    def test_hand_weapons_have_no_atlas_and_preload_mesh_textures(self):
        self.assertIn("int held = 0;   /* no held weapon card either", self.level)   # 2026-10-29: no held weapon cards, the weapon is its mesh
        self.assertIn("since NO GUN CARDS every gun is its mesh in the campaign: its textures preload", self.level)   # 2026-10-27: the held-only skip is gone (guns are meshes)

    def test_solid_streak_is_budgeted(self):
        body = self.level[self.level.index("static void draw_solid_streak("):self.level.index("static void ff_sprite(")]
        self.assertIn("if (verts_left <= 12) return;", body)
        self.assertIn("pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);", body)
        self.assertIn("FFS_MIN_PX", body)
        self.assertIn('#include "ff_sprites.h"', self.level)


if __name__ == "__main__":
    unittest.main()
