"""Depth cues the port did not draw (docs/CAMPAIGN_PRESENTATION.md "Depth: object lighting, fog, shadows"): OpenCE atmospheric fog on the PVR
fog table (src/atmofog.c), object shadows (src/shadow.c), object lighting from the light grid in the model vertex loop (src/level.c), the two
VIDEO MORE rows, and map.bin version 3's sky fog."""
import os
import re
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")


def build_and_run(test, sources):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "t.exe"
        subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"),
                        str(ROOT / "tests" / test), *[str(ROOT / "src" / s) for s in sources], "-lm", "-o", str(exe)], check=True)
        return subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout


def function(name):
    m = re.search(r"\n(?:static )?[^\n;]*\b" + name + r"\([^;{]*\)\s*\{", LEVEL)
    assert m, name
    depth, i = 0, LEVEL.index("{", m.end() - 1)
    for j in range(i, len(LEVEL)):
        depth += {"{": 1, "}": -1}.get(LEVEL[j], 0)
        if depth == 0:
            return LEVEL[m.start():j + 1]
    raise AssertionError(name)


class HostTests(unittest.TestCase):
    def test_atmofog(self):
        self.assertIn("atmofog_test: ok", build_and_run("atmofog_test.c", ["atmofog.c"]))

    def test_shadow(self):
        self.assertIn("shadow_test: ok", build_and_run("shadow_test.c", ["shadow.c"]))

    def test_env_probe(self):
        self.assertIn("env_probe_test: ok", build_and_run("env_probe_test.c", ["env_probe.c"]))


class ReflectionWiringTests(unittest.TestCase):
    """WALL REFLECTIONS: BASIC / MEDIUM the sheen in the base pass, FULL the real pass, both cut at REFLECTION DISTANCE."""

    def test_sheen_in_the_base_pass(self):
        self.assertIn("sheen_setup(c, chunk_order[k].d)", function("draw_list"))
        setup = function("sheen_setup")
        self.assertIn("env_refl != VIDEO_REFL_BASIC && env_refl != VIDEO_REFL_MEDIUM", setup)
        self.assertIn("dist_sq > reflection_far * reflection_far", setup)
        chunk = function("sheen_compute")
        self.assertIn("env_probe_sample(p, ev.u, ev.v, m);", chunk)   # MEDIUM: the map at the vertex's sphere uv
        self.assertIn("env_vertex_colour(", chunk)                    # BASIC: the colour alone, times the mean
        self.assertIn("detail_fade_at(fade", chunk)                   # REFLECTION DISTANCE fade
        cached = function("sheen_chunk")                              # the cache: exact while still, staggered while moving
        self.assertIn("moved < SHEEN_STILL_SQ", cached)
        self.assertIn("(sheen_frame + id) % SHEEN_STAGGER", cached)
        self.assertIn("sheen_compute(c, src);", cached)
        self.assertIn("shz_memcpy4(", cached)                         # SH4ZAM copy, not libc
        self.assertIn("++sheen_epoch", function("video_apply_options"))   # a mode / distance change drops every cached colour
        self.assertIn("if (sheen_on) {", function("draw_chunk"))
        self.assertIn("sheen_on ? xf_oargb[i] : 0", function("chunk_oargb"))
        self.assertIn("sheen_clip_offsets(p0, p1, p2, poly, count, off);", function("clip_emit"))   # clipped triangles keep the sheen
        self.assertIn("emit_off_on ? emit_off[i]", function("emit"))

    def test_enemy_sheen(self):
        """Enemies: OpenCE's soso cube reflection as a base pass sheen, near mesh only, never on Performance (ARMOUR REFLECTIONS BASIC)."""
        import sys
        sys.path.insert(0, str(ROOT / "tools/assets"))
        import env_reflect as er
        self.assertEqual(er.SHEEN_ENV_SPEC.min_level, 4)
        self.assertIn("characters\\elite\\elite", er.SHEEN_MODELS)
        self.assertEqual(er.ENV_SHADERS, (er.VISOR, er.ARMOR))   # the reflection pass stays the Chief's
        levels = (ROOT / "src/env_levels.h").read_text(encoding="utf-8")
        self.assertIn("#define ENV_LEVEL_SHEEN 4", levels)
        regions = function("draw_regions")
        self.assertIn("draw_sheen && !lod && !translucent", regions)   # the near mesh, opaque pass
        self.assertIn("m->env[shader].min_level == ENV_LEVEL_SHEEN || draw_veh_sheen", regions)   # + the ridden vehicle at VEHICLE REFLECTIONS BASIC
        part = function("sheen_part")
        self.assertIn("env_reflection_fraction(draw_env_distance, ev->falloff, ev->cutoff)", part)   # OpenCE's falloff / cutoff
        self.assertIn("(float)vb[15] * mk", part)                     # the per vertex multipurpose mask
        self.assertIn("c->eye[n0]", part)
        models = function("draw_models")
        self.assertIn("draw_sheen = (m->has_sheen && armour_refl >= VIDEO_REFL_MEDIUM) || draw_veh_sheen;", models)
        self.assertIn("vehicle_refl == VIDEO_REFL_BASIC && (int)pl->vehicle - 1 == player_vehicle", models)
        self.assertIn("? !draw_veh_sheen && (", models)               # BASIC vehicle: no second pass
        self.assertIn("sheen_on ? xf_oargb[i] : 0", function("mstrip_send"))

    def test_real_pass_is_full_and_cut(self):
        world = function("draw_world_reflections")
        self.assertIn("env_refl != VIDEO_REFL_FULL", world)
        self.assertIn("if (chunk_order[k].d > far_sq)", world)
        self.assertIn("keep = 1.0f - detail_fade_at(world_env_fade", function("xform_world_env_chunk"))
        apply = function("video_apply_options")
        for needle in ("env_refl = video_option(", "vehicle_refl = video_option(", "armour_refl = video_option(",
                       "reflection_far = video_reflection_distance["):
            self.assertIn(needle, apply)


class LevelWiringTests(unittest.TestCase):
    def test_fog_reaches_world_models_and_cards_only(self):
        """prim_fogged marks the BSP, model and card headers; the sky, FX, decals, detail and reflections keep their headers."""
        self.assertEqual(len(re.findall(r"\bprim_fogged\(", LEVEL)) - 1, 1)   # the definition, then the card call site
        self.assertIn("prim_world(header, sheen);", function("draw_list"))     # the BSP: fog, and the fake wall reflection's offset colour
        self.assertIn("prim_world(header, sheen);", function("draw_regions"))  # models: fog, and the enemy sheen's offset colour
        self.assertIn("prim_fogged(hdr);", function("emit_card"))
        fogged = function("prim_world")
        self.assertIn("PVR_BLEND_ONE", fogged)   # additive headers stay unfogged
        self.assertIn("~(3u << 22)", fogged)      # mode2 fog type bits -> TABLE (0)
        self.assertIn("f.cmd |= 1u << 2;", fogged)   # cmd oargb_en: the offset colour

    def test_fog_update_per_frame(self):
        body = function("render_world")
        self.assertLess(body.index("sky_index = "), body.index("update_fog();"))
        fog = function("update_fog")
        for call in ("atmofog_select(sky_index", "atmofog_update(&fog_state", "pvr_fog_table_custom(table)", "pvr_fog_far_depth(far_depth)"):
            self.assertIn(call, fog)
        for start in ("level_pvr_start", "menu_pvr_start"):
            self.assertIn("fog_sent_valid = 0;", function(start))
            self.assertIn("shadow_tex_forget();", function(start))

    def test_object_lighting_wiring(self):
        loop = function("part_vertices")
        self.assertIn("shz_vec3_dot2(", loop)   # one FIPR pair: light 0 and light 1
        ctx = function("build_ctx")
        self.assertIn("-L->light0_dir[0]", ctx)  # the light travels: the vertex takes -dir
        self.assertIn("-L->light1_dir[0]", ctx)
        self.assertIn("OBJ_LIGHT_GAIN", ctx)
        models = function("draw_models")
        self.assertIn("object_lighting_mode == VIDEO_LIGHTING_LIGHTMAP && !(cinema_mode && space_exterior)", models)
        self.assertIn("env_light_update(m, pl, light);", models)
        self.assertIn("shadow_enqueue(", models)
        self.assertIn("build_ctx(m, pl, NULL, NULL);", function("draw_model_detail"))

    def test_video_options_reach_the_renderer(self):
        apply = function("video_apply_options")
        self.assertIn("object_lighting_mode = video_option(", apply)
        self.assertIn("shadow_cap = (unsigned)video_shadow_cap[", apply)

    def test_shadows_drawn_with_the_decals(self):
        lst = function("draw_list")
        self.assertLess(lst.index("draw_shadows()"), lst.index("draw_decals()"))
        shadows = function("draw_shadows")
        for call in ("shadow_intensity(", "coll_trace_vision(", "shadow_quad(", "shadow_argb("):
            self.assertIn(call, shadows)
        self.assertIn("PVR_BLEND_INVDESTCOLOR", function("shadow_tex_ready"))


class DocsTests(unittest.TestCase):
    def test_readme_lists_the_new_rows(self):
        readme = (ROOT / "README.md").read_text(encoding="utf-8")
        for text in ("Object lighting", "Object shadows"):
            self.assertIn(text, readme)
        controls = (ROOT / "docs/CONTROLS.md").read_text(encoding="utf-8")
        self.assertIn("**Object shadows**", controls)


class VideoTabsTests(unittest.TestCase):
    """The VIDEO page's tabs: drawn and handled from one row table, switched with the triggers."""

    def test_draw_and_input_wiring(self):
        main = (ROOT / "src/main.c").read_text(encoding="utf-8")
        self.assertIn("video_tab_rows[m->video_tab][r]", main)             # drawn from the same table menu.c handles
        self.assertIn("list_begin(m->video_row, video_tab_row_count[m->video_tab])", main)
        self.assertIn("L / R: TAB", main)
        self.assertNotIn("PAGE_VIDEO_MORE", main)
        dc = (ROOT / "src/controls_dc.c").read_text(encoding="utf-8")
        self.assertIn("input |= INPUT_TAB_PREV", dc)
        self.assertIn("input |= INPUT_TAB_NEXT", dc)
        menu = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        self.assertIn("switch (video_tab_rows[m->video_tab][*row])", menu)  # a row is handled by its id, on any tab
        self.assertNotIn("PAGE_VIDEO_MORE", menu)

    def test_every_row_id_is_drawn(self):
        import re
        main = (ROOT / "src/main.c").read_text(encoding="utf-8")
        header = (ROOT / "src/menu.h").read_text(encoding="utf-8")
        block = header[header.index("VROW_QUALITY,"):header.index("} video_row_id_t;")]
        ids = re.findall(r"\b(VROW_[A-Z_]+)\b", block)
        self.assertGreaterEqual(len(ids), 17)
        for row in ids:
            self.assertIn("case " + row + ":", main, row)


class MapInfoTests(unittest.TestCase):
    def test_export_layout(self):
        import sys
        sys.path.insert(0, str(ROOT / "tools/assets"))
        import export_map_info as emi
        self.assertEqual(emi.VERSION, 3)
        self.assertEqual(struct.calcsize(emi.SKY), 52)
        self.assertEqual(emi.SIZE, 484)
        header = (ROOT / "src/map.h").read_text(encoding="utf-8")
        self.assertIn("#define MAP_DATA_SIZE 484", header)

    def test_built_map_bins(self):
        for name in ("a10", "a30"):
            path = ROOT / "assets_build" / name / "map.bin"
            if not path.exists():
                continue
            data = path.read_bytes()
            self.assertEqual(struct.unpack_from("<H", data, 4)[0], 3, name)
            self.assertEqual(len(data), 484, name)


if __name__ == "__main__":
    unittest.main()
