"""Posed node-sphere cull (src/model_bounds.h, level.c pose_cull_setup / pose_part_culled; docs/PERF_NOTES.md "Posed node-sphere cull").

The property test (tests/model_bounds_test.c) compiles the real header with level.c's own outcode_k and OUT_* defines (extracted here, so a change to the vertex
test breaks this test instead of silently diverging): random poses (rigid, negative placement scale, contractions with rows scaled 0.7..1.0, huge and tiny scales, the 8192 cinematic far plane
out to 6000 wu, a slightly stretched view matrix), cameras, blended vertices and keep masks; a part or placement the sphere test calls outside must have every
vertex outside the same plane. A second program (tests/model_bounds_pak_test.c) runs the same property on every model of the shipped models.pak files in assets_build
when they exist. A mutation run (radii shrunk) must find false culls, so the test has power. The wiring tests read
level.c: the cull sits after the pose and build_ctx, before any vertex work, draw_part itself is untouched, and the VERBOSE POSE row exists."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
SOURCE = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
FLAGS = ["-std=gnu17", "-O2", "-Wall", "-Wextra", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/sh4zam/include"), "-I" + str(ROOT / "third_party/sh4der-core/include"), "-I" + str(ROOT / "third_party/sh4dow-dc/include")]


XFORM = (ROOT / "src/bsp_xform.h").read_text(encoding="utf-8", errors="replace")   # outcode_k and OUT_* moved there with the BSP transform loops


def outcode_header():
    guard = re.search(r"^#define GUARD .*$", XFORM, re.M).group()
    planes = re.search(r"^#define OUT_PLANES.*?(?=^/\* The four side planes alone)", XFORM, re.S | re.M).group()
    return "#include <stdint.h>\n#include <math.h>\n#include <sh4zam/shz_sh4zam.h>\n" + guard + "\n" + planes


def function(name):
    return re.search(rf"^static [^\n]*\b{name}\(.*?^\}}", SOURCE, re.S | re.M).group()


class SphereProperty(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        (Path(cls.dir.name) / "level_outcode.h").write_text(outcode_header())

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    def build(self, name, extra):
        exe = Path(self.dir.name) / name
        subprocess.run([CC, *FLAGS, "-I" + self.dir.name, *extra, str(ROOT / "tests/model_bounds_test.c"), "-lm", "-o", str(exe)], check=True)
        return exe

    @unittest.skipUnless(CC, "host compiler unavailable")
    def test_no_false_culls_and_spheres_contain_vertices(self):
        for name, extra in (("plain.exe", []), ("fast.exe", ["-ffast-math"])):
            run = subprocess.run([str(self.build(name, extra))], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("violations 0 inside_fail 0 contain_fail 0", run.stdout)

    @unittest.skipUnless(CC, "host compiler unavailable")
    def test_real_models_of_the_built_maps(self):
        paks = sorted((ROOT / "assets_build").glob("*/models.pak"))
        if not paks:
            self.skipTest("assets_build has no models.pak (the maps are not built)")
        exe = Path(self.dir.name) / "pak.exe"
        subprocess.run([CC, *FLAGS, "-I" + self.dir.name, str(ROOT / "tests/model_bounds_pak_test.c"), "-lm", "-o", str(exe)], check=True)
        run = subprocess.run([str(exe), *map(str, paks)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("violations 0 inside_fail 0 bad_data 0", run.stdout)

    @unittest.skipUnless(CC, "host compiler unavailable")
    def build_flat(self, name):
        exe = Path(self.dir.name) / name
        subprocess.run([CC, *FLAGS, "-I" + self.dir.name, str(ROOT / "tests/flat_inside_test.c"), "-lm", "-o", str(exe)], check=True)
        return exe

    @unittest.skipUnless(CC, "host compiler unavailable")
    def test_flat_inside_sphere_means_no_outcode(self):
        """F-FLAT-INSIDE: an unskinned model's one sphere about its origin (radius = its farthest vertex, grown by jig_pad) wholly inside the view: no vertex has an outcode bit."""
        run = subprocess.run([str(self.build_flat("flat.exe"))], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("outcode_bad 0", run.stdout)

    @unittest.skipUnless(CC, "host compiler unavailable")
    def test_flat_shrunk_sphere_is_caught(self):
        for shrink in ("0.5", "0.8"):
            run = subprocess.run([str(self.build_flat("flat_mutant.exe")), shrink], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, "radius x " + shrink + " must find an outcode: " + run.stdout + run.stderr)

    def test_unskinned_setup_wiring(self):
        setup = function("pose_cull_setup")
        flat = setup[setup.index("if (!draw_ctx.skinned) {"):setup.index("if (!m->cull_nodes) return 0;")]
        self.assertIn("m->radius", flat)
        self.assertIn("mb_nodes_classify(&f, origin, &radius, 1, 1, pl->scale", flat)
        self.assertIn("draw_ctx.jig_on || draw_ctx.body_on || draw_ctx.body_soft_on ? draw_ctx.jig_pad : 0.0f", flat)
        self.assertIn("memset(pose_cull.out, 0, sizeof(pose_cull.out));", flat)   # no node verdict: pose_part_culled can never skip a part of an unposed model
        self.assertIn("return 0;", flat[flat.index("pose_cull.on = 1;"):])   # and the placement is never skipped whole by it

    def test_shrunk_spheres_are_caught(self):
        exe = self.build("mutant.exe", [])
        for shrink in ("0.5", "0.8"):
            run = subprocess.run([str(exe), shrink], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, "radius x " + shrink + " must produce false culls: " + run.stdout + run.stderr)


class HeaderGuards(unittest.TestCase):
    """The radius guard and the OpenCE citation are read from the header, so a quiet edit of either breaks a test."""
    HEADER = (ROOT / "src/model_bounds.h").read_text(encoding="utf-8")

    def test_radius_uses_the_magnitude_of_the_scale_and_a_magnitude_guard(self):
        self.assertIn("shz_fabsf(scale) * MODEL_BOUNDS_REL", self.HEADER)
        self.assertIn("MODEL_BOUNDS_EPS_MAG * (shz_fabsf(z) * mag + shz_fabsf(x) + shz_fabsf(y))", self.HEADER)
        self.assertIn("#define MODEL_BOUNDS_REL 1.001f", self.HEADER)

    def test_no_count_trailing_zeros_library_call(self):
        self.assertNotIn("__builtin_ctz", self.HEADER)

    def test_opence_citation_names_the_real_function(self):
        self.assertNotIn("object_compute_bounding_sphere_from_nodes", self.HEADER)
        self.assertIn("objects.c:3085-3086 (inside object_compute_node_matrices", self.HEADER)

    def test_comment_says_contraction_not_rotation(self):
        self.assertNotIn("builds a pure rotation", self.HEADER)
        self.assertIn("contraction", self.HEADER)


class LevelWiring(unittest.TestCase):
    def test_setup_mirrors_part_vertices_keep_mask(self):
        setup = function("pose_cull_setup")
        self.assertIn("pose_cull.keep = m->distant || draw_no_far ? (uint8_t)~(1u << 1) : 0xFF;", setup)
        self.assertIn("const uint8_t keep_mask = m->distant || draw_no_far ? (uint8_t)~(1u << 1) : 0xFF;", SOURCE)
        self.assertIn("mb_frustum(frustum_x, frustum_y, near_z, frame_far_z)", setup)   # the constants part_vertices reads (kx, ky, nz, fz)
        self.assertIn("if (detail_mode) return 0;", setup)
        self.assertIn("if (!m->cull_nodes) return 0;", setup)
        self.assertIn("pose_cull.out, 1);", setup)   # always compute the proven-inside verdict for the vertex fast path
        part = function("part_vertices")
        self.assertIn("const int all_in = pose_cull.on && pose_cull.inside;", part)
        self.assertIn("const uint8_t oc = all_in ? 0", part)

    def test_draw_models_culls_after_the_pose_before_vertex_work(self):
        body = function("draw_models")
        build = body.index("build_ctx(sx_dm, pl, posed ? skin : NULL")
        shooter = body.index("draw_no_far = placement_shooter(pl) || placement_enemy(pl) || enemy_ship;")   # shooters, live enemies and enemy ships skip the far plane
        setup = body.index("pose_cull_setup(sx_dm, pl)")
        regions = body.index("draw_regions(sx_dm, mode == IMPOSTOR_DRAW_FAR")
        clear = body.index("pose_cull.on = 0;")
        held = body.index("capture_held(m, pl")
        self.assertLess(build, shooter)
        self.assertLess(shooter, setup)   # draw_no_far is part of the keep mask
        self.assertLess(setup, regions)
        self.assertLess(regions, clear)
        self.assertLess(clear, held)      # held weapon cards, hot model and corpse bookkeeping are not skipped
        self.assertIn("if ((m->has_env || draw_matcap) && !pose_skip) {", body)
        self.assertIn("prof_pcull[PCULL_CINEMA] += pl->cinema_anim != 0;", body)
        # the old bind pose sphere exemption of cutscene clips stays: a bind pose sphere is wrong for an animated root
        self.assertIn("if (!pl->cinema_anim && (z < -rad", body)

    def test_parts_are_tested_before_the_work_they_save(self):
        regions = function("draw_regions")
        missing = regions.index("if (!t && kind != 4 && !sh4) { draw_part_missing = 1; continue; }")
        cull = regions.index("if (pose_part_culled(m, part)) continue;", missing)   # the main cull: #178's flat branch has an earlier one
        self.assertLess(missing, cull)   # the texture lookup keeps its side effects (a SH4DER-DC group has none: untextured)
        self.assertLess(cull, regions.index("prim_world(header)"))
        self.assertLess(cull, regions.index("draw_part(m, part, use_lighting", cull))
        # 2026-10-27: the viewer's Cortana RIM pass was removed on her verdict (no rim_pass left)
        self.assertNotIn("cortana_shade.rim_pass", regions)
        env = function("draw_env_part")
        self.assertLess(env.index("pose_part_culled(m, mesh ? (mesh == 2 ? alt2 : alt1) : part)"), env.index("pvr_prim(&header"))
        ring = function("draw_ring_part")
        self.assertLess(ring.index("pose_part_culled(m, part)"), ring.index("pvr_prim(&header"))
        matcap = function("draw_matcap_part")
        self.assertLess(matcap.index("pose_part_culled(m, part)"), matcap.index("pvr_prim(&matcap_hdr"))
        self.assertEqual(len(re.findall(r"\bpose_part_culled\(", SOURCE)), 10)   # 2026-11-15 pin: one more pose_part_culled site (#378 / #373 wiring); #178's flat-soso branch (c2cb9fb7) + BRIDGE DECK serial row (df206a2, F122: it reports the test's answer, culls nothing) + definition + draw_regions + env + ring + matcap + the shield flare part + the viewer's bump pass part (DREAMCAST MAGIC, 0206f4a) + the viewer's Cortana RIM pass (2026-10-26, 3123c81)

    def test_draw_part_is_untouched(self):
        part = function("draw_part")
        self.assertNotIn("pose_", part)
        self.assertNotIn("pcull", part)

    def test_model_load_builds_and_free_releases_the_bounds(self):
        load = function("load_model")
        self.assertIn("model_bounds_build(d + m->off[7], vcount, d + m->off[6], m->parts, m->nodes, m->node_c, m->node_r, m->part_nodes)", load)
        self.assertIn("free(m->node_c); free(m->node_r); free(m->part_nodes);", function("free_model"))

    def test_verbose_pose_row_in_both_branches(self):
        verbose = function("verbose_build")
        self.assertIn('"POSE cull %lu/%lu  parts %lu verts %lu  inside %lu  cine %lu"', verbose)
        self.assertEqual(verbose.count("vb_row(y+56,pose_line);"), 1)    # the cutscene branch
        self.assertEqual(verbose.count("vb_row(y+140,pose_line);"), 1)   # gameplay: y reaches 464, no row is left under it
        self.assertIn("memcpy(pcull_f, prof_pcull, sizeof(pcull_f));memset(prof_pcull, 0, sizeof(prof_pcull));", function("frame_counters_reset"))


if __name__ == "__main__":
    unittest.main()
