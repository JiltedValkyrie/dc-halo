"""Depth cues the port did not draw (docs/archive/campaign/CAMPAIGN_PRESENTATION.md "Depth: object lighting, fog, shadows"): OpenCE atmospheric fog on the PVR
fog table (src/atmofog.c), object shadows (src/shadow.c), object lighting from the light grid in the model vertex loop (src/level.c), the two
VIDEO MORE rows, and map.bin version 3's sky fog."""
import os
import re
from functools import lru_cache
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
        subprocess.run([cc, "-std=gnu17", "-include", str(ROOT / "tests/host_no_dialogs.h"), "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                        str(ROOT / "tests" / test), *[str(ROOT / "src" / s) for s in sources], "-lm", "-o", str(exe)], check=True)
        result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
        if result.returncode:
            raise AssertionError(result.stdout + result.stderr)
        return result.stdout


@lru_cache(maxsize=2)
def _c_code(text):
    """Blank comments and literals without moving source offsets or newlines."""
    tokens = r'//(?:\\\n|[^\n])*|/\*[\s\S]*?\*/|"(?:\\[\s\S]|[^"\\])*"|\'(?:\\[\s\S]|[^\'\\])*\''
    return re.sub(tokens, lambda m: re.sub(r"[^\n]", " ", m.group()), text)


def function(name, text=LEVEL):
    """Extract a definition, balancing alternative preprocessor arms separately."""
    clean = _c_code(text)
    m = re.search(r"^(?:static )?[^\n;{}#]*\b" + re.escape(name) + r"\([^;{]*\)\s*\{", clean, re.M)
    assert m, name
    depth, branches = 0, []
    # A directive (including continued macro lines) contributes no C braces.
    tokens = re.compile(r"^[ \t]*#(?:[^\\\n]|\\[\s\S])*|[{}]", re.M)
    for token in tokens.finditer(clean, m.end() - 1):
        value = token.group()
        if value.lstrip().startswith("#"):
            directive = re.match(r"\s*#\s*(\w+)", value)
            kind = directive[1] if directive else ""
            if kind in ("if", "ifdef", "ifndef"):
                branches.append((depth, []))
            elif kind in ("else", "elif") and branches:
                start, ends = branches[-1]
                ends.append(depth)
                depth = start
            elif kind == "endif" and branches:
                _, ends = branches.pop()
                assert all(end == depth for end in ends), f"{name}: unequal conditional brace depths"
            continue
        depth += 1 if value == "{" else -1
        if depth == 0:
            return text[m.start():token.end()]
    raise AssertionError(name)


class FunctionExtractionTests(unittest.TestCase):
    def test_comments_literals_and_nested_blocks(self):
        source = r'''
/* void target(void) { fake(); } */
void target(void);
void target(void) {
    const char *s = "escaped \" } /*";
    char c = '}'; /* { */
    // }
    if (c) { call(s); }
}
void after(void) { wrong(); }
'''
        body = function("target", source)
        self.assertIn("call(s)", body)
        self.assertNotIn("fake()", body)
        self.assertNotIn("after", body)

    def test_conditional_arms_share_one_open_block(self):
        source = '''
void target(void) {
#define UNUSED_BRACE { \\
    {
#if FIRST
    if (first) {
#elif SECOND
    if (second) {
#else
    if (third) {
#endif
        work();
    }
}
void after(void) { wrong(); }
'''
        body = function("target", source)
        self.assertIn("if (first)", body)
        self.assertIn("if (second)", body)
        self.assertIn("if (third)", body)
        self.assertNotIn("after", body)

    def test_unclosed_definition_fails(self):
        with self.assertRaises(AssertionError):
            function("target", 'void target(void) { const char *s = "}";')


class HostTests(unittest.TestCase):
    def test_atmofog(self):
        self.assertIn("atmofog_test: ok", build_and_run("atmofog_test.c", ["atmofog.c"]))

    def test_shadow(self):
        self.assertIn("shadow_test: ok", build_and_run("shadow_test.c", ["shadow.c"]))

    def test_env_probe(self):
        self.assertIn("env_probe_test: ok", build_and_run("env_probe_test.c", ["env_probe.c"]))

    def test_matcap(self):
        self.assertIn("matcap_test: ok", build_and_run("matcap_test.c", ["matcap.c"]))


class ReflectionWiringTests(unittest.TestCase):
    """WALL REFLECTIONS: BASIC / MEDIUM the chrome matcap pass (src/matcap.h), FULL the real pass, both cut at REFLECTION DISTANCE (x the scope zoom)."""

    def test_matcap_world_pass(self):
        world = function("draw_world_reflections")
        self.assertIn("env_refl == VIDEO_REFL_BASIC || env_refl == VIDEO_REFL_MEDIUM", world)
        self.assertIn("matcap_tex_ready()", world)
        self.assertIn("env_refl == VIDEO_REFL_MEDIUM ? MATCAP_BUDGET_MEDIUM : MATCAP_BUDGET_BASIC", world)   # Performance (BASIC) is the cheaper one
        self.assertIn("world_env_mode = matcap ? 2 : 1;", world)
        self.assertIn("matcap_probe = env_probe_for(entry);", world)   # the colour: the map's RAM copy, no sphere map VRAM
        self.assertIn("if (c->vertex_count > xf_left) { cut_k = k; break; }", world)   # the transform budget
        self.assertIn("cut_k = k;", world)   # ... or the list ran out: either pulls the reach in, the fade hides the edge
        self.assertIn("shz_sqrtf(chunk_order[cut_k].d) * 1.001f + 0.01f", world)
        self.assertIn("matcap_fog = fog_on && fog_sent_valid;", world)   # unfogged layer, scaled by the fog per vertex
        self.assertIn("pvr_prim(&matcap_hdr, sizeof(matcap_hdr));", world)
        xf = function("xform_world_matcap_chunk")
        self.assertIn("shz_xmtrx_transform_vec3(world_oct_normal(src[i].lu, src[i].lv))", xf)   # the normal to view space
        self.assertIn("matcap_vertex(n, p, sample ? world : NULL, &world_env_shade, 255)", xf)
        self.assertIn("env_probe_sample(pr, mv.wu, mv.wv, m);", xf)   # MEDIUM: the map in the reflected world direction
        self.assertIn("detail_fade_at(world_env_fade, mv.len)", xf)   # REFLECTION DISTANCE fade
        self.assertIn("OUT_DARK", xf)
        self.assertIn("atmofog_density_clipped(&fog_sent, fog_sent_clip, p.z)", xf)
        chunk = function("draw_chunk")
        self.assertIn("if (env_refl == VIDEO_REFL_MEDIUM) xform_world_matcap_chunk(c, src, 1);", chunk)
        self.assertIn("world_env_mode >= 2 ? OUT_PLANES | OUT_DARK : OUT_PLANES", chunk)   # 2 the wall matcap, 3 / 4 glass (test_glass_env)
        self.assertNotRegex(LEVEL, r"\b(sheen_(setup|compute|chunk|part|on|cache|pool|epoch)|xf_oargb|emit_off|draw_veh_sheen|draw_sheen)\b")   # the offset colour sheen is gone
        header = function("matcap_tex_ready")
        for needle in ("matcap_texture(texels, MATCAP_SIDE);", "PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED", "PVR_DEPTHCMP_GEQUAL", "PVR_FOG_DISABLE",
                       "PVR_DEPTHWRITE_DISABLE", "c.blend.src = PVR_BLEND_ONE;", "c.blend.dst = PVR_BLEND_ONE;", "free(texels);"):
            self.assertIn(needle, header)
        for start in ("level_pvr_start", "menu_pvr_start"):   # a PVR re-init takes the picture's VRAM
            self.assertIn("matcap_tex_forget();", function(start))

    def test_enemy_and_vehicle_matcap(self):
        """Enemies (ARMOUR REFLECTIONS MEDIUM / FULL) and the ridden vehicle (VEHICLE REFLECTIONS BASIC): the matcap pass over the near mesh."""
        import sys
        sys.path.insert(0, str(ROOT / "tools/assets"))
        import env_reflect as er
        self.assertEqual(er.SHEEN_ENV_SPEC.min_level, 4)
        self.assertIn("characters\\elite\\elite", er.SHEEN_MODELS)
        self.assertEqual(er.ENV_SHADERS, (er.VISOR, er.ARMOR))   # the reflection pass stays the Chief's
        levels = (ROOT / "src/env_levels.h").read_text(encoding="utf-8")
        self.assertIn("#define ENV_LEVEL_SHEEN 4", levels)
        regions = function("draw_regions")
        self.assertIn("(m->env[shader].min_level == ENV_LEVEL_SHEEN || draw_veh_matcap)", regions)
        self.assertLess(regions.index("draw_env_part(m, part"), regions.index("draw_matcap_part(m, part, (unsigned)shader);"))
        part = function("draw_matcap_part")
        self.assertIn("env_reflection_fraction(draw_env_distance, ev->falloff, ev->cutoff)", part)   # OpenCE's falloff / cutoff
        self.assertIn("fraction <= 0.0f", part)                                                     # models.c:2063: no pass at 0
        self.assertIn("verts_left <= FX_VERTEX_RESERVE + vertex_count", part)
        self.assertIn("env_mode = 3;", part)
        verts = function("matcap_vertices")
        self.assertIn("&env_shade, pad_red(vb[15]))", verts)   # the per vertex multipurpose mask (RED; the high nibble of a PART_PAD_PACKED part)
        self.assertIn("ENV_Z_BIAS", verts)
        models = function("draw_models")
        self.assertIn("draw_matcap = (m->has_sheen && armour_refl >= VIDEO_REFL_MEDIUM && (translucent ? mc_mark : placement_matcap && placement_matcap[placement_order[k].i])) || draw_veh_matcap;", models)   # settings diet: only a marked enemy (the nearest MATCAP_SHEEN_NEAREST)
        self.assertIn("vehicle_refl == VIDEO_REFL_BASIC && (int)pl->vehicle - 1 == player_vehicle", models)
        self.assertIn("? !draw_veh_matcap && (", models)   # BASIC vehicle: the matcap, not the real pass
        self.assertIn("(placement_matcap && placement_matcap[k])", models)   # the translucent pass admits the enemy
        self.assertIn("memcpy(skin, matcap_skin[mc_mark - 1]", models)   # ... with the opaque pass's pose
        self.assertIn("out->oargb = ship_fog_oargb;", function("mstrip_send"))   # 0 but for an enemy ship's vertex fog factor
        self.assertIn("ship_fog_oargb = 0;", function("enemy_ship_fog"))

    def test_real_pass_is_full_and_cut(self):
        world = function("draw_world_reflections")
        self.assertIn("env_refl != VIDEO_REFL_FULL", world)
        self.assertIn("if (chunk_order[k].d > far_sq)", world)
        self.assertIn("keep = 1.0f - detail_fade_at(world_env_fade", function("xform_world_env_chunk"))
        apply = function("video_apply_options")
        for needle in ("env_refl_set = video_wall_shine[w];", "glass_refl_set = video_wall_glass[w];", "vehicle_refl_set = video_option(", "env_caps_apply();", "armour_refl = video_option(",
                       "reflection_far = video_reflection_distance["):
            self.assertIn(needle, apply)

    def test_scope_zoom_scales_the_reach(self):
        zoom = function("reflection_zoom")
        for needle in ("zoom_level < 0", "cinema_mode", "(scam.on && scam.have)", "dead_view_on", "chase_view_on", "focal * (1.0f / FOCAL_UNZOOMED)"):
            self.assertIn(needle, zoom)
        self.assertIn("reflection_reach = reflection_far * reflection_zoom();", function("render_world"))
        self.assertIn("dist2 <= reflection_reach * reflection_reach", function("draw_models"))   # vehicle MEDIUM too


class LevelWiringTests(unittest.TestCase):
    def test_fog_reaches_world_models_and_cards_only(self):
        """prim_world (its header from world_header) marks the BSP, model and card headers; the sky, FX, decals, detail and reflections keep their headers."""
        self.assertNotIn("prim_fogged", LEVEL)
        self.assertIn("prim_world(header);", function("draw_list"))     # the BSP: fog
        self.assertIn("prim_world(header);", function("draw_regions"))  # models: fog
        self.assertIn("card_quad_send(hdr, q, uv, argb);", function("emit_card"))   # F-FX-CARD-SQSEND: the card's fogged header inside its store-queue run
        self.assertIn("const pvr_poly_hdr_t *h = world_header(hdr, &f, &mod2);", function("card_quad_send"))
        fogged = function("world_header")
        self.assertIn("PVR_BLEND_ONE", fogged)   # additive headers stay unfogged
        self.assertIn("~(3u << 22)", fogged)      # mode2 fog type bits -> TABLE (0)
        # no offset colour any more (the matcap is its own pass), except an enemy ship's VERTEX fog (its factor is the offset alpha, user 2026-10-21)
        self.assertEqual(fogged.count("f->cmd |= 1u << 2;"), 1)
        self.assertIn("if (fog && ship_vfog) {", fogged)

    def test_fog_update_per_frame(self):
        body = function("render_world")
        self.assertLess(body.index("sky_index = "), body.index("update_fog();"))
        fog = function("update_fog")
        for call in ("atmofog_select(sky_index", "atmofog_update(&fog_state", "pvr_fog_table_custom(table)", "pvr_fog_far_depth(far_depth)",
                     "atmofog_table_clipped(&send, clip,", "!cinema_mode && (draw_scale < 1.0f || !own_solid) && (fog_atmo || fog_tinted) && !gallery_on && md->loaded && n ? far_gameplay : 0.0f",
                     "clip != fog_sent_clip", "fog_on = fog_atmo || clip > 0.0f;"):
            self.assertIn(call, fog)
        # OpenCE's fog already solid inside the far clip keeps its own table at 100%; a cluster with no OpenCE fog takes the ramp alone only with a
        # non-black fog colour (a10 sky 0 / 1, c20 sky 0, d40 sky 4 carry (0,0,0): the ramp would fade rooms and models to black)
        self.assertIn("const int own_solid = fog_atmo && density >= 1.0f && maximum <= far_gameplay;", fog)
        self.assertIn("fog_atmo = atmofog_resolve(&fog_state.cur, &density, &start, &maximum);", fog)
        self.assertIn("const int fog_tinted = fog_state.cur.color[0] > 0.0f || fog_state.cur.color[1] > 0.0f || fog_state.cur.color[2] > 0.0f;", fog)
        # #312 VOID: in a cluster with no sky and the clip ramp on, the colour sent is the tag colour x OpenCE's density at the ramp's solid end, stepped a frame at a time,
        # and the same colour goes behind the world; the debug rows compile only into a dev image
        for text in ("const int fog_void = sky_index < 0 && clip > 0.0f;", "fog_void ? atmofog_void_scale(&fog_state.cur, clip) : 1.0f;",
                     "shz_clampf(void_want - fog_void_k, -FOG_VOID_STEP, FOG_VOID_STEP) : void_want;", "shz_vec3_scale(shz_vec3_init(send.color[0], send.color[1], send.color[2]), void_k);",
                     "memcmp(&fog_sent, &send, sizeof(fog_sent))", "fog_sent = send;", "pvr_fog_table_color(1.0f, send.color[0], send.color[1], send.color[2]);"):
            self.assertIn(text, fog)
        self.assertEqual(fog.count("#if PVR_FX_LIVE"), 2)
        self.assertEqual(fog.count("dbg_fog_"), 7)   # every use sits inside the two guarded blocks
        self.assertIn("if (fog_void_bg && fog_on && map_current() != MAP_A10)", body)
        self.assertLess(body.index("update_fog();"), body.index("sky_bg_set(fog_sent.color[0], fog_sent.color[1], fog_sent.color[2]);"))   # 24af5408 (#452): the send goes through sky_bg_set, which calls pvr_set_bg_color
        # the planar fog's inputs are OpenCE's atmospheric fog only, never the clip ramp (fog_on is also set for the ramp alone)
        sky = LEVEL[LEVEL.index("pfog_on = has && planarfog_select("):][:400]
        for needle in ("fog_atmo ? fog_state.cur.start : 0.0f", "fog_atmo ? fog_state.cur.opaque : 0.0f", "fog_atmo ? fog_state.cur.max_density : 0.0f"):
            self.assertIn(needle, sky)
        self.assertNotIn("fog_on ?", sky)
        # an enemy ship keeps VERTEX fog under the ramp alone too (its alpha is the unclipped OpenCE term, 0 there): the table is solid past the clip
        self.assertIn("ship_vfog = enemy_ship && fog_on;", function("enemy_ship_fog"))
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
        self.assertIn("const int lightmap_lit = !(cinema_mode && space_exterior);", models)   # #282: SIMPLE and FULL both take the lightmap
        self.assertIn("dyn_object_prepare(m, pl, placement_order[k].i);", models)   # and adds the dynamic lights (dynlight.h)
        self.assertIn("env_light_update(m, pl, light);", models)
        self.assertIn("shadow_enqueue(", models)
        self.assertIn("build_ctx(m, pl, q->skin ? model_detail_skin[q->skin - 1] : NULL, NULL);", function("draw_model_detail"))   # no lighting: the base pass has it

    def test_video_options_reach_the_renderer(self):
        apply = function("video_apply_options")
        self.assertIn("object_lighting_mode = lighting_held == VIDEO_LIGHTING_WEAPONS ? VIDEO_LIGHTING_LIGHTMAP : lighting_held;", apply)   # #282: LIGHTMAP or FULL reach the draw (#437: ROOM + WEAPONS held as LIGHTMAP); #294: a baked cutscene is always SIMPLE
        self.assertIn("shadow_setting = shadow_applied = video_option(", apply)   # the shadow switches moved into shadow_options_set (the viewer's SHADOW row calls it too)
        self.assertIn("shadow_cap = (unsigned)video_shadow_cap[", function("shadow_options_set"))

    def test_shadows_drawn_with_the_decals(self):
        lst = function("draw_list")
        self.assertLess(lst.index("draw_shadows()"), lst.index("draw_decals()"))
        shadows = function("draw_shadows") + function("shadow_prepare")   # the caster and its ray: shared with draw_shadow_volumes
        self.assertIn("if (q->volume == 1) continue;", function("draw_shadows"))
        for call in ("shadow_intensity(", "coll_trace_vision(", "shadow_quad(", "shadow_argb("):
            self.assertIn(call, shadows)
        self.assertIn("PVR_BLEND_INVDESTCOLOR", function("shadow_upload"))   # the disc and the vehicle box share the blend
        self.assertIn("shadow_upload(shadow_box_texture, &shadow_box_hdr)", function("shadow_tex_ready"))


class DocsTests(unittest.TestCase):
    def test_readme_lists_the_new_rows(self):
        readme = (ROOT / "docs/GAME_GUIDE.md").read_text(encoding="utf-8")
        for text in ("| Lighting", "| Shadows"):   # the rows LIGHTING / SHADOWS (Gouache 2026-12-01; were OBJECT LIGHTING / OBJECT SHADOWS)
            self.assertIn(text, readme)
        controls = (ROOT / "docs/CONTROLS.md").read_text(encoding="utf-8")
        self.assertIn("**Shadows**", controls)

    def test_fog_ramp_docs_match_update_fog(self):
        # the far clip ramp is on at 100% too (update_fog own_solid); the guide and CONTROLS.md must not say 100% keeps the map's own fog
        guide = (ROOT / "docs/GAME_GUIDE.md").read_text(encoding="utf-8")
        controls = (ROOT / "docs/CONTROLS.md").read_text(encoding="utf-8")
        self.assertNotIn("100 % keeps the map's own fog", controls)
        self.assertNotIn("Below 100% fog thickens", guide)
        self.assertNotIn("Draw distance under 100% adds the fade", guide)
        self.assertIn("this is on at 100% too, except where the map's own fog is already solid before the edge", guide)
        self.assertIn("(`own_solid`: OpenCE's table exactly)", controls)


class VideoTabsTests(unittest.TestCase):
    """The VIDEO page's tabs: drawn and handled from one row table, switched with the triggers."""

    def test_draw_and_input_wiring(self):
        main = (ROOT / "src/main.c").read_text(encoding="utf-8")
        draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")   # the pages moved out of main.c (docs/archive/ui/MENU_LAYOUT.md): main.c only builds the sink and calls menu_draw_page
        self.assertIn("menu_draw_page(&sink, m, &info);", main)
        self.assertIn("video_tab_rows[tab][r]", draw)                      # drawn from the same table menu.c handles
        self.assertIn("rows = video_tab_row_count[tab]", draw)
        self.assertIn("r == m->video_row", draw)
        self.assertIn('{ MW_BTN_L, "TAB" }, { MW_BTN_R, "TAB" }', draw)       # L / R switch the tabs
        self.assertNotIn("PAGE_VIDEO_MORE", main)
        self.assertNotIn("PAGE_VIDEO_MORE", draw)
        dc = (ROOT / "src/controls_dc.c").read_text(encoding="utf-8")
        menu = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        self.assertIn("input |= menu_pad_input(&in);", dc)                  # the pad's menu bits (the tabs among them) are menu.c's, host tested
        self.assertIn("input |= INPUT_TAB_PREV", menu)
        self.assertIn("input |= INPUT_TAB_NEXT", menu)
        self.assertIn("switch (video_tab_rows[m->video_tab][*row])", menu)  # a row is handled by its id, on any tab
        self.assertNotIn("PAGE_VIDEO_MORE", menu)

    def test_every_row_id_is_drawn(self):
        import re
        main = (ROOT / "src/main.c").read_text(encoding="utf-8") + (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")   # video_row_text lives in menu_draw.c since the list + card layout
        header = (ROOT / "src/menu.h").read_text(encoding="utf-8")
        block = header[header.index("VROW_QUALITY,"):header.index("} video_row_id_t;")]
        ids = re.findall(r"\b(VROW_[A-Z_]+)\b", block)
        self.assertGreaterEqual(len(ids), 17)
        # RETIRED ids keep their enum slot (no other id moves) and sit on no tab; the step handler in menu.c takes them as a no-op
        retired = ("VROW_TOOL_DIRECT_FX",   # F-FX-CARD-SQSEND: the #278 DIRECT RENDER row left the menu, every particle goes through the store queues
                   "VROW_EYE_ADAPT",   # e650a964 (F-FIDELITY-FX, her order 2026-11-20): the EYE ADAPT row left the menu
                   "VROW_ANTI_ALIASING",   # 5c2d3331 (F-VIDEO-AA-REMOVED, her order 2026-12-05): no ANTI-ALIASING row, always off
                   "VROW_FX_VIG", "VROW_FX_GRAIN", "VROW_BRIGHTNESS", "VROW_CONTRAST")   # 5c2d3331 (#510, #511, her order 2026-12-05): VIGNETTE, GRAIN, BRIGHTNESS and CONTRAST rows removed
        menu_c = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        key = "video_tab_rows[VIDEO_TABS_ALL][VIDEO_TAB_MAX_ROWS] = {"   # two tables (the MP ELF and the campaign), both checked
        tables, at = [], menu_c.index(key)
        while at >= 0:
            end = menu_c.index("\n};", at)
            tables.append(menu_c[at:end])
            at = menu_c.find(key, end)
        self.assertEqual(len(tables), 2)
        for row in ids:
            if row in retired:
                for table in tables:
                    self.assertNotIn(row, table, row)
                continue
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
