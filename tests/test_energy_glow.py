"""The shared energy shot (Halo: DCE; src/energy_glow.h, level.c draw_streak / draw_energy_shot / draw_energy_trail / draw_projectiles / draw_plasma_floor / verbose_build).
The needler's needle and the plasma pistol and rifle bolts are one path, the colour per weapon. The pure helpers are host tested in C (tests/energy_glow_test.c);
level.c cannot be built on the host, so its glue is pinned as source text.
Run: python -m unittest tests.test_energy_glow"""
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
            exe = Path(tmp) / "energy_glow_test.exe"
            build = subprocess.run([cc, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/sh4zam/include"), "-I" + str(ROOT / "third_party/sh4der-core/include"), "-I" + str(ROOT / "third_party/sh4dow-dc/include"),
                                    str(ROOT / "tests/energy_glow_test.c"), "-lm", "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("energy_glow_test: ok", run.stdout)


class Wiring(unittest.TestCase):
    level = (ROOT / "src/level.c").read_text(encoding="utf8")
    header = (ROOT / "src/energy_glow.h").read_text(encoding="utf8")

    def test_the_header_holds_the_numbers(self):
        self.assertIn("#define ENERGY_NEEDLER_RGB 0xffc060b8u", self.header)
        self.assertIn("#define ENERGY_CORE_MIN_PX 2.0f", self.header)
        self.assertIn("#define ENERGY_HALO_MIN_PX 4.5f", self.header)
        self.assertIn("#define ENERGY_HALO_K 2.5f", self.header)
        self.assertIn("#define ENERGY_HALO_VERTS 400u", self.header)
        self.assertIn("#define ENERGY_CORE_VERTS 12u", self.header)
        self.assertIn("#define ENERGY_TRAIL_SEGS 3", self.header)
        self.assertIn("#define ENERGY_TRAIL_TICKS 6", self.header)
        self.assertIn("#define ENERGY_TRAIL_SPAN_TICKS 18", self.header)   # the drawn trail: 18 ticks = 0.6 s, every phase
        self.assertIn("#define ENERGY_TRAIL_SAMPLES 4", self.header)
        self.assertIn("#define ENERGY_TRAIL_VERTS (ENERGY_QUAD_VERTS * ENERGY_TRAIL_SEGS)", self.header)   # 12 list vertices of a flying needle
        self.assertIn("#define ENERGY_BOLT_FALLBACK_RGB565 0x3d9fu", self.header)   # a bolt with no exported light colour
        self.assertIn("#define ENERGY_TRAIL_HEAD_WU 0.040f", self.header)
        self.assertIn("#define ENERGY_TRAIL_TAIL_WU 0.008f", self.header)
        self.assertIn("#include <sh4zam/shz_sh4zam.h>", self.header)   # SH4ZAM first (AGENTS.md)

    def test_level_includes_the_header_once(self):
        self.assertEqual(self.level.count('#include "energy_glow.h"'), 1)

    def test_the_streak_is_a_round_glow_when_end_on(self):
        start = self.level.index("static void draw_streak(unsigned sheet, int add, const float head[3], const float tail[3], float size, uint32_t argb) {")
        body = self.level[start:self.level.index("\n}\n", start)]
        self.assertIn("if (energy_end_on(t.x - h.x, t.y - h.y)) {", body)
        self.assertIn("emit_glow_quad(sheet, add, (h.x + t.x) * 0.5f, (h.y + t.y) * 0.5f, h.inv, r, argb);", body)
        self.assertNotIn("0.0f, 1.0f", body)   # the old forced normal is gone
        self.assertIn("wh = energy_clamp_px(wh, streak_min_px);", body)
        self.assertNotIn("dx = 1.0f", body)   # the other fallback (FIREFIGHT's flat streak, draw_flat_streak) is a separate function, not this one

    def test_the_old_point_glow_and_its_helpers_are_gone(self):
        for gone in ("draw_point_glow(", "needle_floor_rgb(", "needle_half_px(", "needle_clamp_px(", "needle_tip_wanted(", "NEEDLE_TIP_", "NEEDLE_MIN_HALF_PX"):
            self.assertNotIn(gone, self.level, gone)

    def test_the_shot_has_core_halo_and_tip_with_their_gates(self):
        start = self.level.index("static void draw_energy_shot(const float head[3], const float tail[3], float core_wu, uint32_t base_rgb) {")
        body = self.level[start:self.level.index("\n}\n", start)]
        self.assertIn("if (!energy_core_wanted(verts_left) || !fx_sheet_ready(FX_SHEET_FLASH)) { energy_drop_core++; return; }", body)
        self.assertIn("emit_streak_quad(FX_SHEET_FLASH, 1, &h, &t, wh, wt, core);", body)   # the core, first
        self.assertEqual(body.count("if (energy_halo_wanted(verts_left))"), 3)              # the end-on halo, the streak's halo and the tip
        self.assertIn("emit_streak_quad(FX_SHEET_FLASH, 1, &h, &t, SHOT_HALO(wh), SHOT_HALO(wt), halo);", body)
        self.assertIn("emit_glow_quad(FX_SHEET_FLASH, 1, h.x, h.y, h.inv, SHOT_HALO(wh), halo);", body)   # the tip at the head
        self.assertIn("if (firefight_mode) core_wu = ffb_size(core_wu);", body)
        self.assertIn("energy_clamp_px(energy_px(core_wu, focal * rscale, h.inv), core_min)", body)

    def test_the_contrail_is_per_slot_and_gated(self):
        self.assertIn("static struct { uint32_t serial, tick; int have; float pt[ENERGY_TRAIL_SAMPLES][3]; } energy_trail[GP_MAX_PROJECTILES];", self.level)
        start = self.level.index("static void draw_energy_trail_spec(const energy_trail_spec_t *sp, int slot, const gameplay_projectile_t *p, const float head[3], uint32_t base_rgb) {")
        body = self.level[start:self.level.index("\n}\n", start)]
        self.assertIn("if (!energy_trail[slot].have || energy_trail[slot].serial != p->serial) {", body)
        self.assertIn("energy_trail_sample_spec(sp, energy_trail[slot].pt, &energy_trail[slot].tick, gameplay.tick, head);", body)   # the sampling is the header helper
        self.assertIn("energy_trail_polyline_spec(sp, head, energy_trail[slot].pt, (uint32_t)(gameplay.tick - energy_trail[slot].tick), pts, age);", body)
        self.assertNotIn("energy_trail[slot].pt[0][c] = head[c]", body)   # the old inline shift (its duplicated head) is gone
        self.assertIn("static void draw_energy_trail(int slot, const gameplay_projectile_t *p, const float head[3], uint32_t base_rgb) { draw_energy_trail_spec(&ENERGY_SPEC_NEEDLE, slot, p, head, base_rgb); }", self.level)
        start = self.level.index("static void draw_trail_quads(")
        body = self.level[start:self.level.index("\n}\n", start)]
        self.assertIn("if (!energy_halo_wanted(verts_left) || !fx_sheet_ready(FX_SHEET_FLASH)) { energy_drop_trail++; continue; }", body)
        self.assertIn("energy_trail_spec_width_wu(sp, age[n]) * 0.5f", body)   # CE halves the width (render_contrails.c:264); the taper follows each vertex's age
        self.assertIn("energy_trail_spec_width_wu(sp, age[n + 1]) * 0.5f", body)
        self.assertIn("emit_streak_quad(FX_SHEET_FLASH, 1, &a, &b, wa, wb,", body)

    def test_the_histories_clear_with_the_pool(self):
        start = self.level.index("static void energy_history_reset(void) {")
        body = self.level[start:self.level.index("\n}\n", start)]
        self.assertIn("memset(energy_trail, 0, sizeof(energy_trail));", body)
        self.assertIn("memset(needle_last_dir, 0, sizeof(needle_last_dir));", body)
        self.assertEqual(self.level.count("energy_history_reset();"), 2)   # the revert (gameplay_copy from the checkpoint) and the new map (gameplay_init)
        self.assertIn("energy_history_reset();gameplay_init(&gameplay,difficulty,7);", self.level)
        self.assertIn("energy_history_reset();   /* the projectile serials roll back with the copy */", self.level)

    def test_the_bolts_and_the_floor_use_the_one_colour_path(self):
        self.assertIn("draw_energy_shot(head, tail, size, energy_shot_rgb(0, bolt_is_handheld_plasma(p->def) ? PLASMA_BOLT_RGB565 : d->light_rgb565, 1.0f));", self.level)   # pistol / rifle blue, turret / Ghost / Banshee their tag colour (her report 2026-10-30)
        # plasma bolts: 27.5 % size (the charged pistol bolt, the guided one, keeps 0.07), 80 % opacity, rolling
        for piece in ("#define PLASMA_BOLT_SIZE_K 0.275f", "#define PLASMA_BOLT_OPACITY 0.8f", "#define PLASMA_BOLT_SPIN_S 0.3f", "#define PLASMA_BOLT_RGB565 0x3d9fu",
                      "size = d->guided_rad_per_tick > 0.0f ? 0.07f : (d->vf < d->v0 ? 0.035f : 0.028f) * PLASMA_BOLT_SIZE_K;",
                      "energy_shot_k = PLASMA_BOLT_OPACITY;", "energy_shot_k = 1.0f; energy_shot_spin = -1.0f;"):
            self.assertIn(piece, self.level)
        shot = self.level[self.level.index("static void draw_energy_shot("):]
        shot = shot[:shot.index(chr(10) + "}" + chr(10))]
        self.assertIn("energy_scale_rgb(energy_core_rgb(base_rgb), energy_shot_k)", shot)   # the opacity scales the additive colours
        self.assertIn("if (energy_shot_spin >= 0.0f && energy_halo_wanted(verts_left)) {", shot)   # the roll: two orbiting glows, under the halo's vertex gate
        self.assertEqual(shot.count("emit_glow_quad(FX_SHEET_FLASH, 1, mx"), 2)
        self.assertIn("plasma_floor[i].colour=0xff000000u | energy_shot_rgb(needle_candidate(lit->render_class,lit->area_cutoff),gameplay_projectile_is_skull(&gameplay,chosen[i]) ? SKULL_BLAST_RGB565 : lit->light_rgb565,lit_scale);", self.level)   # #473 P4b: a skull grenade's pool is the spore green
        self.assertIn("for(int i=0;i<PLASMA_FLOOR_SLOTS && verts_left>12;i++) {", self.level)   # the floor loop's vertex gate is unchanged; its slot count is 3 since #470 (the grenades' light shares the bolts' slots, was 2)
        self.assertIn("#define PLASMA_FLOOR_SLOTS 3 ", self.level)
        self.assertIn("if (!d || (!needle && !grenade && (d->render_class != WPN_RENDER_BOLT || !d->light_rgb565))) continue;", self.level)   # #470: a lit grenade takes a slot too

    def test_the_counters_reset_every_frame_and_show_on_verbose(self):
        start = self.level.index("static void draw_projectiles(void) {")
        top = self.level[start:start + 400]
        self.assertIn("energy_shots_drawn = energy_verts_used = energy_drop_core = energy_drop_halo = energy_drop_tip = energy_drop_trail = 0;", top)
        self.assertLess(top.index("energy_shots_drawn = "), top.index("if (!walk_mode || cinema_mode || !campaign_mode) return;"))   # reset before the early return
        row = 'snprintf(line,sizeof(line),"ENERGY shots %lu  verts %lu  drops: core %lu halo %lu tip %lu trail %lu  FILL sprites %lu skip %lu  EMIT ran %lu cull: cluster %lu dist %lu"'
        self.assertIn(row, self.level)
        self.assertIn("vb_row(y+308,line);", self.level)
        self.assertIn("#define VB_ROWS 49", self.level)   # the ENERGY row is the last: 48 rows can be built on a campaign screen

    def test_the_budget_is_unchanged(self):
        self.assertIn("#define FX_VERTEX_RESERVE 1800", self.level)
        gameplay = (ROOT / "src/gameplay.h").read_text(encoding="utf8")
        self.assertIn("#define GP_MAX_PROJECTILES 64", gameplay)


if __name__ == "__main__":
    unittest.main()
