"""AIMED DETAIL (F-AIMED-FIDELITY, her rule 2026-11-15, Lead GO): at OBJECT DETAIL DYNAMIC the hostile the aim assist has draws its Fidelity near mesh (models_f.pak).
The pure rule runs on the host (aimed_detail_test.c); these pins hold the wiring in level.c: lazy chunked blob, 2 slots, the 2 MB guard, nodes must equal the base,
campaign only, never the far mesh, freed with the level's models, nothing read at the level load."""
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
        at = self.level.index("static struct {\n    uint8_t on;                        /* OBJECT DETAIL DYNAMIC")
        self.block = self.level[at:self.level.index("static const model_t *aimf_mesh(", at)]
        self.mesh_fn = self.level[self.level.index("static const model_t *aimf_mesh(const model_t *m, const placement_t *pl, int lod, int translucent) {\n"):]

    def test_header_included_and_row_takes_a_buffer(self):
        self.assertIn('#include "aimed_detail.h"', self.level)
        self.assertIn("const uint8_t *mem;", read("src/model_tier.h"))
        self.assertIn("if (row->mem) m->data = (void *)row->mem;", self.level)

    def test_off_in_a_match_the_stubs_return_the_mesh(self):
        at = self.level.index("static void aimf_set(int on) { (void)on; }")
        self.assertIn("return m; }", self.level[at:at + 400])
        self.assertLess(self.level.index("#if !DCE_MULTIPLAYER\n/* AIMED DETAIL"), self.level.index("static void aimf_set(int on) { (void)on; }"))

    def test_one_chunk_a_frame_and_nothing_at_the_level_load(self):
        self.assertIn("read_at(aimf.pak, aimf.offset[i] + s->done, aimf.blob[i] + s->done, n)", self.block)
        self.assertIn("aimd_chunk(s)", self.block)
        self.assertEqual(self.level.count("aimf_frame();"), 1)   # the opaque pass only
        self.assertNotIn("aimf_request", self.level[self.level.index("static void sxfar_load_meshes(void) {"):self.level.index("#define SXFAR_STATE")])

    def test_ram_guard_and_buffer_before_the_read(self):
        self.assertIn("aimd_ram_ok(sys_free_ram(), r[2])", self.block)
        self.assertLess(self.block.index("aimd_ram_ok"), self.block.index("memalign(32,"))

    def test_the_mesh_is_checked_after_the_load(self):
        for piece in ("x->nodes != base->nodes", "x->shaders != base->shaders", "part_verts > render_buffer_verts", "max_part_vertices = part_before;"):
            self.assertIn(piece, self.block)

    def test_only_the_aimed_hostile_near_not_in_a_cutscene_or_firefight(self):
        self.assertIn("!aimf.on || aimf.target.actor < 0 || pl->actor != aimf.target.actor || lod || !m->character || m->hero || m->chief", self.mesh_fn)
        frame = self.block[self.block.index("static void aimf_frame(void) {"):]
        self.assertIn("if (!aimf.on || !campaign_mode || cinema_mode || gallery_on || firefight_mode) { gameplay_set_rate_pin(-1); return; }", frame)   # f52e3472 (F-AI-RATE-TIER): the same gate also releases the rate pin
        self.assertIn("faction_hostile_to_player(a->faction)", frame)

    def test_the_translucent_pass_asks_nothing(self):
        self.assertIn("if (i < 0) { if (!translucent) aimf_request(m); return m; }", self.mesh_fn)

    def test_the_draw_loop_and_options_and_unload(self):
        self.assertIn("pl, mode == IMPOSTOR_DRAW_FAR, translucent)", self.level)
        self.assertIn("#define sx_dm aimf_mesh(sxfar_mesh(mp_dm, placement_order[k].i, mode == IMPOSTOR_DRAW_FAR)", self.level)
        self.assertIn("aimf_set(video && video->object_detail == VIDEO_OBJECT_DYNAMIC);", self.level)
        un = self.level[self.level.index("static void unload_models(void) {"):]
        self.assertLess(un.index("aimf_free();"), un.index("free_model(&models[i]);"))
        self.assertIn("mc_cache_reset();   /* #378 */\n        aimf_frame();", self.level)

    def test_state_is_cleared_when_turned_on(self):
        self.assertIn("if (on && !aimf.on) aimd_target_reset(&aimf.target);", self.level)

    def test_the_serial_rows_are_once_a_kind(self):
        self.assertEqual(len(re.findall(r'printf\("AIMED DETAIL', self.block)), 2)   # refused, loaded: both once per kind per level


class HostRule(unittest.TestCase):
    def test_rule(self):
        gcc = shutil.which("gcc")
        if not gcc:
            self.skipTest("no host gcc")
        with tempfile.TemporaryDirectory() as d:
            exe = Path(d) / "t.exe"
            r = subprocess.run([gcc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/aimed_detail_test.c"), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertIn("aimed_detail_test OK", r.stdout)


if __name__ == "__main__":
    unittest.main()
