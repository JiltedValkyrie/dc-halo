"""DREAMCAST MAGIC, the extras model viewer (src/gallery.h, level.c level_gallery, docs/archive/feature/DREAMCAST_MAGIC.md). A DEPARTURE the user asked for
(2026-10-22): its own mode from the main menu; gameplay frames, saves and settings never see it."""
import os
import re
import struct
import unittest
from pathlib import Path

from test_depth_cues import LEVEL, ROOT, build_and_run, function

MAPS = ["a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"]   # map.h order: bit = index


def catalog():
    src = (ROOT / "src/gallery.h").read_text(encoding="utf-8")
    rows = re.findall(r'\{ GALLERY_TAB_(\w+), (\d), "([^"]+)", "([^"]+)", (NULL|"[^"]+"), 0x([0-9a-f]+)u, 0x([0-9a-f]+)u \}', src)
    return [(t, int(s), label, tag.replace("\\\\", "\\"), None if alt == "NULL" else alt.strip('"').replace("\\\\", "\\"), int(m, 16), int(a, 16))
            for t, s, label, tag, alt, m, a in rows]


def model_names(m):
    """The tag names models.pak of assets_build/<m> holds, or None when the map is not built."""
    base = ROOT / "assets_build" / m
    if not (base / "models.pak").is_file() or not (base / "tagindex.bin").is_file():
        return None
    ti = (base / "tagindex.bin").read_bytes()
    md = (base / "models.pak").read_bytes()
    names = set()
    for k in range(struct.unpack_from("<I", md, 4)[0]):
        tag = struct.unpack_from("<I", md, 8 + k * 12)[0]
        off = struct.unpack_from("<I", ti, 8 + tag * 12 + 4)[0]
        names.add(ti[off:ti.index(b"\0", off)].decode())
    return names


class HostTests(unittest.TestCase):
    def test_policy(self):
        self.assertIn("gallery_test: ok", build_and_run("gallery_test.c", ["menu.c", "lang.c", "controls.c", "map.c"]))

    def test_profile_names_every_video_knob(self):
        # a new video_t field must be put at its top value (or kept as the player's display) by gallery_video_profile
        menu_h = (ROOT / "src/menu.h").read_text(encoding="utf-8")
        body = menu_h[menu_h.index("typedef struct {\n    int widescreen;"):]
        body = body[:body.index("} video_t;")]
        names = [n.strip() for group in re.findall(r"\bint ([a-z_, ]+);", body) for n in group.split(",")]
        self.assertGreaterEqual(len(names), 18)
        src = (ROOT / "src/gallery.h").read_text(encoding="utf-8")
        profile = src[src.index("static inline void gallery_video_profile("):]
        profile = profile[:profile.index("\n}\n")]
        for n in names:
            self.assertIn("v.%s = " % n, profile, n)
        g = function("level_gallery")
        self.assertIn("gallery_video_profile(&vg, video);", g)
        self.assertIn("GALLERY profile:", g)
        self.assertIn("gallery_ss = 1;", g)


class AnimationTests(unittest.TestCase):
    def test_clips_pause_step_speed_and_in_place(self):
        # the state machine always; with built maps, every base clip of every baked graph (the Chief's, a Grunt's, a vehicle's, a weapon rig's and the rest)
        import shutil
        import subprocess
        import tempfile
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/gallery_anim_test.c"), str(ROOT / "src/anim.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"),
                            "-lm", "-o", str(exe)], check=True)
            paks = [str(ROOT / "assets_build" / m / "anims.pak") for m in MAPS if (ROOT / "assets_build" / m / "anims.pak").is_file()]
            out = subprocess.run([str(exe), *paks], capture_output=True, text=True, check=True).stdout
        self.assertIn("gallery_anim_test: ok", out)
        if paks:
            self.assertIn("base clips", out)

    def test_every_entry_starts_in_frame(self):
        """gallery_frame_test.c over a built gallery.pak ($GALLERY_PAK or assets_build/gallery/disc1/gallery.pak; a full build is 10 minutes, so it is not made
        here): each entry's default clip keeps the skeleton near the bind pose (the Flood Keyes' idle used to stand 100 wu away) and the default camera frames the box."""
        import shutil
        import subprocess
        import tempfile
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        pak = Path(os.environ.get("GALLERY_PAK", ROOT / "assets_build/gallery/disc1/gallery.pak"))
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/gallery_frame_test.c"), str(ROOT / "src/anim.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"),
                            "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe), *([str(pak)] if pak.is_file() else [])], capture_output=True, text=True).stdout
        if not pak.is_file():
            self.skipTest("no built gallery.pak")
        self.assertIn("gallery_frame_test: ok", out)

    def test_shadow_hooks_are_marked_and_the_viewer_calls_the_passes(self):
        """The viewer's SHADOW row (gallery.h): default WORLD SERIES (LOW) with the floor; every touched hunk of the game's shadow code carries the marker so f2 can
        review; the viewer calls the game's own passes with its floor as the receiver."""
        marker = "DREAMCAST MAGIC VIEWER HOOK"
        self.assertGreaterEqual(LEVEL.count(marker), 9)
        for text in ("static int gallery_ground_trace(", "static const objlight_lighting_t *shadow_lighting(", "gallery_on ? gallery_ground_trace(sc.centre, end, &t) : coll_trace_vision(sc.centre, end, &t)",
                     "gallery_on ? &gallery_ground_light : &placement_light[q->placement]", "(gallery_on || (light_grid.layer_count && placement_light))",
                     "(!gallery_on && (!light_grid.layer_count || !placement_light))", "|| cinematic_on || gallery_on;", "static void shadow_options_set(int s) {"):
            self.assertIn(text, LEVEL, text)
        self.assertIn("shadow_options_set(shadow_setting);", function("video_apply_options"))
        frame = function("gallery_frame")
        for text in ("draw_shadow_volumes();", "draw_shadows();", "gallery_ground_on = gallery_floor;", "shadow_count = shadow_hero_count = ws_hero_count = 0;"):
            self.assertIn(text, frame, text)
        self.assertLess(frame.index("gallery_model_pass(0);"), frame.index("draw_shadow_volumes();"))      # the modifier list between the opaque and the translucent list
        self.assertLess(frame.index("draw_shadow_volumes();"), frame.index("pvr_list_begin(PVR_LIST_TR_POLY);"))
        self.assertLess(frame.index("gallery_model_pass(1);"), frame.index("draw_shadows();"))
        capture = function("gallery_shadow_capture")
        for text in ("shadow_enqueue(0,", "fairy_capture(m, pl, 0, dist2)", "shadow_hero_capture(m, pl, 0)", "ws_capture(m, pl, 0,", "head_ss_prepare(m, pl, 0,"):
            self.assertIn(text, capture, text)
        self.assertIn("gallery_shadow_capture(m, pl, dist2)", function("gallery_model_pass"))
        floor = function("gallery_floor_draw")
        self.assertIn("prim_mod_cmd = shadow_mod_cmd;", floor)   # the floor receives the volumes
        gallery = function("level_gallery")
        self.assertIn("level_pvr_start(&vg);", gallery)   # the PVR modifier list opens for the default value
        self.assertIn("shadow_options_set(video_shadow_order[gallery_shadow]);", gallery)
        self.assertIn("static int gallery_shadow = GALLERY_SHADOW_DEFAULT;", LEVEL)
        self.assertNotIn("GUI_ROW_SHADOW", function("gallery_hud_draw"))   # no SHADOW row: the shadow is fixed (her ask 2026-10-26)
        self.assertNotIn("GUI_SHADOW", gallery)

    def test_the_halo_2_egg_is_a_blank_last_row_until_the_first_a(self):
        picker = function("gallery_picker_draw")
        self.assertIn("gallery_entry_label(list[i], gallery_egg_revealed)", picker)
        self.assertIn("gallery_entry_is_egg(list[i]) && !gallery_egg_revealed", picker)
        gallery = function("level_gallery")
        self.assertIn("if (gallery_entry_is_egg(list[row]) && !gallery_egg_revealed) {", gallery)
        # found once, kept for good (user 2026-10-23): the unlock bit in HALOCFG, the song and the Halo 2 sky come with him
        self.assertIn("gallery_egg_revealed = unlocks && (*unlocks & MENU_UNLOCK_H2_CHIEF);", gallery)
        self.assertIn("*unlocks |= MENU_UNLOCK_H2_CHIEF;", gallery)
        self.assertIn("audio_music_hide(unlocks && (*unlocks & MENU_UNLOCK_H2_CHIEF) ? 0u : 1u << AUDIO_TRACK_H2_THEME);", gallery)
        self.assertIn("gallery_usable |= 1u << GALLERY_BACK_H2;", function("gallery_usable_update"))
        self.assertIn("MENU_UNLOCK_H2_CHIEF", function("gallery_usable_update"))
        self.assertIn("gallery_entry_label(list[row], gallery_egg_revealed)", gallery)   # the VMU does not say his name before the A
        self.assertNotIn("gallery_egg_revealed", (ROOT / "src/settings.c").read_text(encoding="utf-8"))

    def test_bump_pass_wiring_and_constants(self):
        """The Halo 2 Chief's bump (66's data): one extra TR pass, only for a ROW_BUMP entry, per triangle, the key light fixed in the room."""
        self.assertIn("gallery_bump_pass();", function("gallery_frame"))
        frame = function("gallery_frame")
        self.assertLess(frame.index("gallery_model_pass(1);"), frame.index("gallery_bump_pass();"))   # after the model, in the translucent list
        self.assertLess(frame.index("gallery_bump_pass();"), frame.index("pvr_list_finish();", frame.index("gallery_bump_pass();")))
        bump = function("gallery_bump_pass")
        for text in ("if (!gallery_has_bump || !gallery_bump_on || !gallery_bump_count", "gallery_key_dir(&gallery_key_eff, bump_light_world);", "emit_z_scale = GALLERY_BUMP_Z_BIAS;",
                     "draw_tier = gallery_tier();", "bump_pass_on = 1;", "draw_regions(m, 0, 1, pl->variant);", "bump_pass_on = 0;"):
            self.assertIn(text, bump, text)
        self.assertIn("gallery_bump_params(w[0], w[1], w[2], uv0, uv1, uv2, bump_light_world, &packed)", function("draw_part"))
        self.assertIn("pvr_prim(GPU_TEXTURE_HDR(t, detail_mul), sizeof(pvr_poly_hdr_t));", function("draw_bump_part"))   # the BSP detail layer's native bump header
        self.assertIn("if (!t) return;", function("draw_bump_part"))                                       # no VRAM: the plain look
        self.assertIn("GALLERY_BUMP_DATA_INDEX 0xF4", LEVEL)
        self.assertIn("0.65f", function("bump_setup"))                                                        # the constant gallery.h shares
        header = (ROOT / "src/gallery.h").read_text(encoding="utf-8")
        self.assertIn("#define GALLERY_BUMP_STRENGTH 0.65f", header)
        self.assertEqual(len(re.findall(r"bump_entry_of\[", function("gallery_bump_prepare"))), 2)

    def test_bump_toggle_and_the_depth_rung(self):
        """MORE > BUMP (user 2026-10-23, "I cannot tell whether the bump map is working"): ON by default, OFF skips the pass, the row says NO VRAM when the texels
        did not fit. The pass has its own rung of the model depth ladder: a separate triangle over the base pass's strips tied at 1.0 (env_reflect.h)."""
        gallery = function("level_gallery")
        self.assertIn("case GUI_BUMP: if (gallery_has_bump) gallery_bump_on = !gallery_bump_on; break;", gallery)
        self.assertIn("static int gallery_bump_on = 1;", LEVEL)
        self.assertIn("gallery_bump_on = 1;", function("gallery_load_entry"))   # on again for every model
        hud = function("gallery_hud_draw")
        self.assertIn('label_text = "BUMP";', hud)
        self.assertIn('val = "NO VRAM"', hud)
        bump = function("gallery_bump_pass")
        self.assertLess(bump.index("emit_z_scale = GALLERY_BUMP_Z_BIAS;"), bump.index("draw_regions(m, 0, 1, pl->variant);"))
        self.assertLess(bump.index("draw_regions(m, 0, 1, pl->variant);"), bump.index("emit_z_scale = 1.0f;"))
        self.assertIn("#define GALLERY_BUMP_Z_BIAS 1.0012f", (ROOT / "src/env_reflect.h").read_text(encoding="utf-8"))
        self.assertIn("#define GALLERY_BUMP_STRENGTH 0.65f", (ROOT / "src/gallery.h").read_text(encoding="utf-8"))   # unchanged: the decoded normals already modulate the frame by 17 % (1 sigma, key at 45 degrees)
        help_page = function("gallery_help_draw")
        for text in ("BUMP: HIS XBOX NORMAL MAP", "MODEL > BUMP COMPARES", "LIGHT > KEY LIGHT"):
            self.assertIn(text, help_page, text)

    def test_detail_row_picks_the_tier(self):
        """MORE > DETAIL (the Halo 2 Chief only; user 2026-10-23, 15 fps): MEDIUM by default = Fidelity's geometry, HIGH = Xtreme's; every other model stays Xtreme."""
        self.assertIn("#define GALLERY_ROW_DETAIL 16u", LEVEL)
        self.assertIn("static unsigned gallery_tier(void) { return gallery_has_detail ? gallery_detail_tier(gallery_detail) : MODEL_TIER_XTREME; }", LEVEL)
        self.assertIn("case GUI_DETAIL: if (gallery_has_detail) gallery_detail = gallery_detail_step(gallery_detail); break;", function("level_gallery"))
        load = function("gallery_load_entry")
        for text in ("gallery_has_detail = row ? (row->flags & GALLERY_ROW_DETAIL) != 0 : 0;", "gallery_detail = GALLERY_DETAIL_DEFAULT;", "gallery_ui.has_detail = gallery_has_detail;"):
            self.assertIn(text, load, text)
        model_pass = function("gallery_model_pass")
        self.assertIn("draw_tier = gallery_tier();", model_pass)
        self.assertIn("q->tier = gallery_tier();", model_pass)   # the ARMOUR DETAIL layer follows the tier
        self.assertNotIn("MODEL_TIER_XTREME", model_pass)
        self.assertIn('label_text = "DETAIL";', function("gallery_hud_draw"))

    def test_key_light_wiring(self):
        """MORE > KEY LIGHT (user 2026-10-23): one vector feeds the model's key, the shadow and the bump pass; the sticks move it only while the row has it; never saved."""
        gallery = function("level_gallery")
        self.assertIn("gallery_key = gallery_key_default();", gallery)
        self.assertIn("gallery_key_stick(&gallery_key, co.value[ACT_LOOK_RIGHT] - co.value[ACT_LOOK_LEFT] + mx, co.value[ACT_LOOK_UP] - co.value[ACT_LOOK_DOWN] + my, dt);", gallery)
        self.assertIn("if (gallery_ui.focus && gallery_ui.key_grab)", gallery)
        self.assertLess(gallery.index("gallery_key_stick("), gallery.index("lx = ly = mx = my = 0.0f"))   # read before the panel zeroes the sticks
        self.assertIn("case GUI_KEY: gallery_key_step(&gallery_key, ev.value, 0); break;", gallery)
        self.assertIn("case GUI_KEY_ELEV: gallery_key_step(&gallery_key, 0, ev.value); break;", gallery)
        self.assertIn("gallery_key = gallery_key_default(); break;", gallery)   # RESET puts it back
        self.assertIn("all_four = !picker && gallery_ui.focus;", gallery)              # tuning sliders repeat all four directions
        frame = function("gallery_frame")
        self.assertIn("gallery_shadow_dir_of(key, gallery_shadow_light.shadow_dir);", frame)
        self.assertIn("gallery_key_dir(&gallery_key_eff, key);", frame)
        self.assertEqual(len(re.findall(r"GALLERY_KEY_TO_LIGHT", LEVEL)), 0)   # only gallery_ui.h knows the default
        self.assertNotIn("gallery_key", (ROOT / "src/settings.c").read_text(encoding="utf-8"))   # the viewer's own: never saved
        hud = function("gallery_hud_draw")
        self.assertIn('label_text = "KEY LIGHT";', hud)
        self.assertIn("if (rows[gallery_ui.row] == GUI_ROW_KEY) gallery_key_marker_draw();", hud)   # the marker only while the row is selected
        marker = function("gallery_key_marker_draw")
        self.assertIn("gallery_key_marker(&gallery_key_eff, right_axis, up_axis, fwd_axis, &mx, &my, &toward);", marker)
        self.assertIn("rect(", marker)   # through the HUD sink, nothing in the 3D lists
        # ws_part stops at once when the shadow mesh is full (the Halo 2 Chief fills it in his first part)
        self.assertIn("if (ws_cur->full) return;", function("ws_part"))

    def test_viewer_has_no_age_row(self):
        """Her ask 2026-10-25: no AGE slider in the viewer. The AGE is the saved SETTINGS value alone (the video profile applies it); nothing of it on the panel or the HELP page."""
        gallery = function("level_gallery")
        for text in ("gallery_age", "jig_set_age(gallery_age);", "GUI_AGE", "age_row", "lr_held_ms"):
            self.assertNotIn(text, gallery, text)
        for text in ("gallery_age", "GUI_AGE", "gallery_chest"):
            self.assertNotIn(text, LEVEL, text)
        ui = (ROOT / "src/gallery_ui.h").read_text(encoding="utf-8")
        self.assertNotIn("GUI_ROW_AGE", ui)
        self.assertNotIn("gallery_age", ui)
        self.assertNotIn('"AGE"', function("gallery_hud_draw"))
        self.assertNotIn("AGE", function("gallery_help_draw"))
        self.assertIn("v.age = player ? player->age : VIDEO_AGE_DEFAULT;", (ROOT / "src/gallery.h").read_text(encoding="utf-8"))   # the saved value, used as it is
        self.assertIn("jig_set_age(video ? video->age : JIG_AGE_DEFAULT);", function("video_apply_options"))   # the profile's apply puts it on the springs
        self.assertNotIn("gallery_age", (ROOT / "src/settings.c").read_text(encoding="utf-8"))

    def test_floor(self):
        """The FLOOR (user 2026-10-22): on by default, a flat disc at the bottom of the model's box, in the opaque list after the backdrop, only while the eye is
        above it, a MORE row that toggles it."""
        self.assertIn("static int gallery_floor = 1;", LEVEL)
        floor = function("gallery_floor_draw")
        self.assertIn("gallery_box_lo[2]", floor)
        self.assertIn("cam[2] <= z", floor)
        self.assertIn("clip_emit(", floor)
        frame = function("gallery_frame")
        self.assertLess(frame.index("gallery_backdrop_draw(back, 0);"), frame.index("gallery_floor_draw(back);"))
        self.assertLess(frame.index("gallery_floor_draw(back);"), frame.index("gallery_model_pass(0);"))
        self.assertIn("case GUI_FLOOR: gallery_floor = (gallery_floor + (ev.value < 0 ? GALLERY_FLOORS - 1 : 1)) % GALLERY_FLOORS;", function("level_gallery"))   # OFF, MATCHING, WHITE
        self.assertIn("gallery_floor_match(gallery_sky_fog[sky], base);", floor)   # MATCHING over a sky: its fog colour
        self.assertIn("if (gallery_floor == GALLERY_FLOOR_WHITE) mid[0] = mid[1] = mid[2] = 1.0f;", floor)
        self.assertIn("FLOOR", function("gallery_hud_draw"))

    def test_panel_rows_fit(self):
        """gallery_row_test.c: every label against every value the panel can show (backdrop and track names, the clip names of the built graphs, every catalog and
        Halo 2 label) fits its row with mw_text_fit; the raw clip strings lose %N and take the labels' case."""
        import shutil
        import subprocess
        import tempfile
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/gallery_row_test.c"), str(ROOT / "src/menu_widgets.c"), str(ROOT / "src/lang.c"), str(ROOT / "src/anim.c"),
                            str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
            paks = [str(ROOT / "assets_build" / m / "anims.pak") for m in MAPS if (ROOT / "assets_build" / m / "anims.pak").is_file()]
            out = subprocess.run([str(exe), *paks], capture_output=True, text=True).stdout
        self.assertIn("gallery_row_test: ok", out)

    def test_row_drawer_fits_and_names_are_clean(self):
        row = function("gallery_row_draw")
        self.assertIn("mw_text_fit(s, MW_FONT_ITEM,", row)
        self.assertIn("gallery_row_value_room(w, (float)label_w)", row)   # the value takes the room the shrunk label leaves
        self.assertIn("pct * 70 / 100", row)   # the value shrinks to 70% of its role, then is cut with ..
        hud = function("gallery_hud_draw")
        self.assertIn("gallery_clip_label(gallery_clip_name(set, clip), cl, sizeof(cl));", hud)   # the montage caption names its clip cleanly (MONTAGES 2026-10-27)
        self.assertNotIn("gallery_fit(name, sizeof(name), gallery_anim.count <= 1 ? \"NO ANIMATIONS FOR THIS MODEL\" : clip < 0 ? \"BIND POSE\" : gallery_clip_name", hud)
        self.assertIn("static int gallery_floor = 1;", LEVEL)   # the FLOOR row starts ON

    def test_holo_sliders_reach_the_viewer_draw(self):
        # her gallery-13 report: no HOLO slider changed the picture. gallery.pak renumbers tag ids, so shader_is_holo / shader_unlit_screen never matched the viewer's model
        self.assertIn("gallery_holo_model = gallery_ui.has_holo ? m : NULL;", LEVEL)
        regions = function("draw_regions")
        self.assertIn("const int viewer_holo = holo_entry(m) && translucent", regions)
        self.assertIn("|| viewer_holo;", regions)
        self.assertIn("return gallery_on && m == gallery_holo_model;", function("holo_entry"))
        part = function("draw_part")
        i, j = part.index("else if (draw_holo_screen) fr = fg = fb"), part.index("else if (draw_tint)")
        self.assertLess(i, j)   # the holo colour comes before the viewer's meter tint
        self.assertIn("ta_layer_holo || holo_knob(GH_HL_BASE) > 0.5f", part)   # BASE hides the face only
        self.assertIn('" | layers %u"', LEVEL)   # the readout proves the layers are there

    def test_meters_breathe_in_the_viewer(self):
        """The gauges (convert_models SHADER_METER) are drawn additive with a tint that breathes 0.25..1.0 on the texanim clock, set each frame by the viewer."""
        self.assertIn("#define MODEL_SHADER_METER 32u", LEVEL)
        self.assertIn("m->meter_mask |= 1u << i;", LEVEL)
        self.assertIn("(m->meter_mask >> shader & 1u) ? meter_tint", function("draw_regions"))
        frame = function("gallery_frame")
        self.assertIn("texanim_ms % 2500u", frame)   # period 2.5 s on the texanim clock: it stops while paused
        self.assertIn("0.625f + 0.375f * shz_sinf(phase)", frame)   # 0.25 .. 1.0

    def test_dpad_turn_and_default_clip_wiring(self):
        g = function("level_gallery")
        self.assertIn("gallery_spin_step(&gallery_spin, dpad, dt)", g)
        self.assertIn("gallery_dpad_dir(cin.pad)", g)        # exactly the plain D-Pad left / right, through the helper (no raw pad names in the loop)
        self.assertNotIn("CONT_", g)
        self.assertIn("D-PAD: TURN MODEL", function("gallery_help_draw"))
        self.assertIn("TRIGGERS: ZOOM (HARDER = FASTER)", function("gallery_help_draw"))
        self.assertIn("gallery_action_trigger(map, ACT_FIRE, &cin)", function("level_gallery"))
        load = function("gallery_load_entry")
        self.assertIn("gallery_default_clip(", load)
        self.assertIn("gallery_orient_anchored(", function("gallery_pose"))

    def test_wiring(self):
        g = function("level_gallery")
        for text in ("GUI_PICK_ANIM", "GUI_TOGGLE_PLAY", "GUI_RESET", "GUI_STEP", "GUI_SPEED", "GUI_BACKDROP", "GUI_MUSIC", "GUI_CAMERA", "GUI_MODELS",
                     "gallery_anim_pause_toggle(&gallery_anim)", "gallery_anim_speed_cycle(&gallery_anim)", "gallery_mplay.clip_t = shz_clampf("):
            self.assertIn(text, g, text)
        # the L + R chord is gone (user 2026-10-22: "L+R+D-Pad is so dumb"): no raw pad combinations anywhere in the viewer
        for text in ("anim_layer", "pad_edge", "PAD_DLEFT", "PAD_DRIGHT", "PAD_DUP", "PAD_DDOWN", "HOLD L + R", "L + R"):
            self.assertNotIn(text, g + function("gallery_hud_draw") + function("gallery_help_draw"), text)
        self.assertIn("gallery_ui.sticks_model", g)
        self.assertIn("gallery_orient_anchored(", function("gallery_pose"))   # always in place in slice 1d
        self.assertIn("rig_skin(m->rig, world, gallery_skin);", function("gallery_pose"))
        pas = function("gallery_model_pass")
        self.assertIn("build_ctx(m, pl, gallery_posed ? gallery_skin : NULL, gallery_light);", pas)
        self.assertIn("jig_prepare(m, pl, 0, gallery_posed ? gallery_skin : NULL, dist2);", pas)
        self.assertIn("IN PLACE", function("gallery_help_draw"))   # said on the HELP page, not on the screen
        self.assertIn("gallery_turn += lx * GALLERY_TURN_RATE * dt;", g)
        self.assertIn("gallery_place();", function("gallery_frame") + g)
        self.assertIn("free(gallery_clips);", function("gallery_close_map"))


class CortanaAnimationTests(unittest.TestCase):
    """User bug 2026-10-22: the viewer said Cortana had no animations. Her model, her rig row and her graph are in the pak of all four maps that hold her;
    the viewer could not reach them because only load_models opened anims.pak."""
    def test_her_animations_exist_on_every_map(self):
        cases = {"a10": "characters\cortana\cortana", "b40": "characters\cortana\halo_enhanced\halo_enhanced",
                 "c40": "characters\cortana\halo_enhanced\halo_enhanced", "d40": "characters\cortana\cortana"}
        seen = 0
        for m, tag_name in cases.items():
            base = ROOT / "assets_build" / m
            if not (base / "anims.pak").is_file():
                continue
            seen += 1
            ti = (base / "tagindex.bin").read_bytes()
            md = (base / "models.pak").read_bytes()
            ap = (base / "anims.pak").read_bytes()
            rows = {}
            for i in range(struct.unpack_from("<I", ap, 4)[0]):
                k, o, s = struct.unpack_from("<III", ap, 8 + i * 12)
                rows[k] = (o, s)
            found = False
            for k in range(struct.unpack_from("<I", md, 4)[0]):
                tag, off, size = struct.unpack_from("<III", md, 8 + k * 12)
                o = struct.unpack_from("<I", ti, 8 + tag * 12 + 4)[0]
                if ti[o:ti.index(b"\x00", o)].decode() != tag_name:
                    continue
                found = True
                nodes = struct.unpack_from("<H", md, off + 4)[0]
                self.assertIn(tag, rows, f"{m}: no rig row for the model")
                ro, rs = rows[tag]
                rig = ap[ro:ro + rs]
                self.assertEqual(rig[:4], b"DCAR")
                antr = struct.unpack_from("<I", rig, 4)[0]
                self.assertEqual(struct.unpack_from("<H", rig, 8)[0], nodes, f"{m}: rig nodes")
                self.assertIn(0x80000000 | antr, rows, f"{m}: no graph for antr {antr}")
                go, gs = rows[0x80000000 | antr]
                graph = ap[go:go + gs]
                self.assertEqual(graph[:4], b"DCN2")
                gnodes, clips = struct.unpack_from("<HH", graph, 4)
                self.assertEqual(gnodes, nodes)
                table = 64 + ((gnodes * 2 + 3) & ~3)
                base_clips = sum(1 for c in range(clips) if struct.unpack_from("<H", graph, table + c * 48 + 38)[0] == 0)
                self.assertGreaterEqual(base_clips, 1, f"{m}: no base clip to play")
            self.assertTrue(found, f"{m}: {tag_name} not in models.pak")
        if not seen:
            self.skipTest("no built maps")

    def test_the_gallery_opens_the_animation_pack(self):
        load = function("gallery_load_entry")
        # a model of the maps: the map's anims.pak; a model of gallery.pak: its own table. Either way after unload_models (it closes the pack with the graphs) and before load_slot
        self.assertIn("open_anims();", load)
        self.assertIn('anim_pak = fopen("/cd/gallery.pak", "rb");', load)
        unload = load.index("unload_models();")
        self.assertLess(unload, load.index("open_anims();"))
        self.assertLess(unload, load.index('anim_pak = fopen("/cd/gallery.pak"'))
        self.assertLess(load.index("open_anims();"), load.rindex("load_slot("))
        self.assertLess(load.index('anim_pak = fopen("/cd/gallery.pak"'), load.index("load_slot("))


class PanelTests(unittest.TestCase):
    def test_no_text_wall_by_default(self):
        hud = function("gallery_hud_draw")
        unfocused = hud[:hud.index("int rows[GUI_ROWS];")]   # what is drawn until the panel has the focus
        self.assertEqual(len(re.findall(r"gallery_text\(", unfocused)), 4)   # the name, the animation, one hint, and the backdrop's name for 1.8 s after a change
        self.assertIn("now < back_until", unfocused)
        for word in ("FOV", "PIVOT", "SURFACE", "NEAR", "ORBIT", "ZOOM"):
            self.assertNotIn(word, hud, word)   # the readout and the controls are on the HELP page only
        for word in ("LENS", "PIVOT", "SURFACE", "NEAR PLANE", "ORBIT", "ZOOM"):
            self.assertIn(word, function("gallery_help_draw"), word)
        self.assertIn("if (!gallery_ui.visible) return;", hud)   # the HUD off: the reticle included, nothing on screen

    def test_text_goes_through_named_roles(self):
        for name in ("gallery_hud_draw", "gallery_help_draw", "gallery_row_draw", "gallery_picker_draw"):
            body = function(name)
            self.assertNotIn("hud_text(", body, name)   # sizes and colours live in gallery_roles, one table to restyle
        self.assertIn("GR_TITLE", LEVEL)
        self.assertIn("gallery_roles[GR_ROLES]", LEVEL)
        self.assertIn("gallery_row_draw(", function("gallery_picker_draw"))   # the picker and the panel share one row drawer (the menus' list row)
        self.assertIn("gallery_row_draw(", function("gallery_hud_draw"))

    def test_tab_strip_and_list_are_the_menus_widgets(self):
        """The picker's tabs, list, scrollbar and help strip are menu_widgets through the HUD sink (the user, 2026-10-22: the same look as the menus)."""
        picker = function("gallery_picker_draw")
        self.assertEqual(len(re.findall(r"mw_draw_tabs\(", picker)), 2)   # the tabs and the ENEMY sub-tabs: the tabs that fit, a chevron where more hide
        for text in ("mw_list_window(heights,", "mw_scrollbar_layout(&bar,", "mw_scrollbar_draw(s, &bar);", "mw_help_strip(s, hints, 4,", "MW_BTN_L", "MW_BTN_R", "MW_BTN_A", "MW_BTN_B"):
            self.assertIn(text, picker, text)
        row = function("gallery_row_draw")
        for text in ("mw_selected_bar(s,", "mw_text_centre_y(MW_FONT_ITEM", "mw_text_fit(s, MW_FONT_ITEM"):
            self.assertIn(text, row, text)   # the menus' selected bar, cap height centring, shrink to fit
        self.assertNotIn("gallery_tab_strip", LEVEL)   # the old strip is gone
        self.assertIn("menu_hud_sink_grad(&sink, &hud_state, rect, level_menu_grad)", function("gallery_mw"))   # ff9ab7e7: the gallery sink carries the wash gradient; no gallery page calls mw_grad (the report, the scoreboard and the lobby do)


class WordingTests(unittest.TestCase):
    def test_no_jargon_on_screen(self):
        hud = function("gallery_hud_draw") + function("gallery_help_draw") + function("gallery_picker_draw")
        for word in ("GRAPH", "DCN2", "RIG ", "ANTR"):
            self.assertNotIn(word, hud, word)
        self.assertIn("NO ANIMATIONS FOR THIS MODEL", hud)
        for doc in ("docs/GAME_GUIDE.md", "docs/CONTROLS.md"):
            text = (ROOT / doc).read_text(encoding="utf-8")
            start = text.index("ONI DATABASE")
            self.assertNotIn("animation graph", text[start:start + 6000], doc)


class CatalogTests(unittest.TestCase):
    def test_masks_match_the_built_paks(self):
        rows = catalog()
        self.assertGreater(len(rows), 50)
        built = {m: model_names(m) for m in MAPS}
        if not any(built.values()):
            self.skipTest("no built map paks")
        for tab, sub, label, tag, alt, mask, alt_mask in rows:
            for name, bits in ((tag, mask), (alt, alt_mask)):
                if not name:
                    continue
                for i, m in enumerate(MAPS):
                    if built[m] is None:
                        continue
                    self.assertEqual(bool(bits >> i & 1), name in built[m], f"{label}: {name} in {m}")

    def test_tabs_and_rulings(self):
        rows = catalog()
        self.assertEqual({r[0] for r in rows}, {"HEROES", "HUMANS", "ENEMY", "VEHICLES", "WEAPONS", "PROPS"})
        self.assertEqual({r[1] for r in rows if r[0] == "ENEMY"}, {0, 1, 2})   # COVENANT / FLOOD / FORERUNNER (user 2026-10-22)
        self.assertIn("scenery\\halo\\halo", [r[3] for r in rows if r[0] == "HEROES"])   # the ring is a hero
        cortana = [r for r in rows if "cortana\\" in r[3] and r[0] == "HEROES"]
        self.assertEqual(len(cortana), 1)   # Halo 2 Cortana only: her two tags carry the one package (apply_preferred_models.py)
        self.assertNotIn("H2_Cortana", " ".join(r[3] for r in rows))
        self.assertFalse([r for r in rows if "\\fp\\" in r[3]])   # first person models have no arms


class WiringTests(unittest.TestCase):
    def test_gameplay_paths_unchanged_when_off(self):
        prim = function("world_header")
        self.assertIn("if (!(fog || prim_mod_cmd || gallery_bias))" + chr(10) + "        return h;", prim)
        self.assertIn("if (gallery_bias) f->mode2 = (f->mode2 & ~(0xFu << 8)) | ((uint32_t)(gallery_bias & 0xFu) << 8) | ((uint32_t)gallery_ss << 12);", prim)
        self.assertIn("gallery_on ? GALLERY_SIDE_LIMIT : texcap_limit(tex_cap_on, scope)", function("texture_for_scope"))
        # Campaign guns use their near mesh outside the viewer; this is the one
        # intentional viewer guard in these gameplay paths, not a viewer effect.
        self.assertIn("if (mode == IMPOSTOR_DRAW_NEAR && !gallery_on && campaign_gun_model(m))", function("draw_models"))
        for name in ("draw_models", "draw_regions", "render_world", "level_view", "level_campaign", "load_assets", "load_models"):
            expected = ["gallery_on"] if name == "draw_models" else []
            self.assertEqual(re.findall(r"\bgallery_\w+\b", function(name)), expected, name)
        writes = re.findall(r"\bgallery_(on|bias)\s*=\s*([^;=]+);", LEVEL)
        self.assertTrue(writes)
        gallery = function("level_gallery")
        for flag, value in writes:   # every write sits in the gallery's own code
            # MIP BIAS (F-MIP-BIAS-PRESET): video_apply_options sets gallery_bias from video->shader_mip_bias, a10 kept at 1.00
            self.assertTrue(value.strip() in ("0", "1") or "gallery_mip_bias" in value or value.strip() in ("bias_frame", "tf_chunk_code(chunk_order[k].i)", "code[menu_mip_debug]"), (flag, value))   # #512 MIP TEST (dev images)   # TEXTURE FILTER: the chunk's slope bias, put back after the chunks (the video_apply_options line has == and is not matched)
        self.assertIn("gallery_on = 0;", gallery[gallery.rindex("for (;;)"):])
        self.assertIn("gallery_bias = 0;", gallery[gallery.rindex("for (;;)"):])
        frame = function("gallery_frame")
        self.assertEqual(frame.count("gallery_bias = 0;"), 2)   # off again after each model pass, before the overlay

    def test_leaves_the_menu_as_found(self):
        gallery = function("level_gallery")
        tail = gallery[gallery.rindex("for (;;)"):]
        for text in ("gallery_close_map();", "hud_shutdown();", "menu_pvr_start();", "GALLERY leave"):
            self.assertIn(text, tail)
        self.assertIn("GALLERY enter", gallery)
        self.assertIn("unload_assets();", function("gallery_close_map"))
        self.assertIn("render_drain();", function("gallery_close_map"))
        for text in ("settings_save", "save_write", "save_vmu", "->dirty", "vmufs", "vmu_pkg"):   # no save and no settings write (the VMU LCD and buttons are not storage)
            self.assertNotIn(text, gallery)
            self.assertNotIn(text, function("gallery_load_entry"))
        self.assertIn("video_t vg;", gallery)   # this mode's own copy: the menu's options are untouched
        self.assertNotIn("*video =", gallery)
        self.assertIn("gallery_ss = 0;", gallery[gallery.rindex("for (;;)"):])

    def test_held_weapons_load_on_both_paths_and_sit_at_their_marker(self):
        # B1: the disc's gallery.pak holds every entry, so the Chief and the Elite take the row path; the weapon must load there too
        load = function("gallery_load_entry")
        self.assertIn("gallery_held_load_row(gallery_entry_held(index))", load)
        self.assertIn("gallery_held_load(model_pak, model_index, model_index_count, gallery_entry_held(index))", load)
        self.assertIn("model_capacity = gallery_entry_held(index) ? 2 : 1;", load)   # both paths: the model and its weapon
        self.assertIn("gallery_choose_textures(&models[gallery_held], e->label);", load)   # the weapon's maps uploaded behind the loading screen
        self.assertIn("gallery_held = -1;", load[load.index("unload_models();"):])   # reset after the unload, not before the early returns
        # B2: each held weapon sits at its own marker, passed through to model_hand_lazy on both paths
        self.assertIn("model_hand_lazy(&models[0], h->marker)", function("gallery_held_load"))
        self.assertIn("model_hand_lazy(&models[0], h->marker)", function("gallery_held_load_row"))
        gh = (ROOT / "src/gallery.h").read_text(encoding="utf-8")
        self.assertIn('"right hand elite"', gh)   # the Elite's sword marker (node 21, docs/archive/graphics/IMPOSTORS.md)
        self.assertIn('"right hand" }', gh)       # the Chief's rifle marker
        # the narrowed map pick falls back to the model's own maps when no map holds the weapon too
        self.assertIn("if (map < 0 && held_e.maps != e->maps)", load)

    def test_lights_are_fixed_in_the_world_and_leave_the_room_alone(self):
        p = function("gallery_model_pass")
        self.assertIn("GALLERY_LIGHTS_USE_KEY(gallery_lights)", p)
        self.assertIn("gallery_key_fill(&key_fill);", p)   # the lights of the model and of its held weapon (gallery_key_fill, shared)
        p = function("gallery_key_fill")
        self.assertIn("gallery_key_dir(&gallery_key_eff", p)   # the swept key lights the model, the floor shadow and the bump pass alike
        self.assertIn("gallery_key_swayed(&gallery_key, gallery_lights == GALLERY_LIGHTS_KEY_SWEEP", LEVEL)
        self.assertIn('gallery_clips_drop(&m->graph->set, gallery_clips, clips, "POSTER")', function("gallery_load_entry"))   # the Halo 2 Chief's reversed-hands pose is hidden
        self.assertIn("gallery_key_dir(&gallery_key_eff, k);", p)
        self.assertNotIn("GALLERY_KEY_TO_LIGHT", p)   # the key is the KEY LIGHT row's now (gallery_ui.h); the constant is only its default
        self.assertNotIn("cam[", p)   # the lights never read the camera: the model turns under them
        self.assertIn("shz_vec3_init(cam[0],cam[1],cam[2])", function("bump_setup"))   # the room's bump light stays camera side
        self.assertNotIn("gallery_lights", function("bump_setup"))

    def test_glow_is_a_viewer_test_mode(self):
        # LIGHT > GLOW (her ask 2026-10-26): MAX WHITE whitens the sword's blades and light and lifts Cortana's levels, only around the viewer's own draws
        self.assertIn('label_text = "GLOW";', function("gallery_hud_draw"))
        g = function("level_gallery")
        self.assertIn("case GUI_GLOW: gallery_glow = gallery_glow_step(gallery_glow, ev.value);", g)
        self.assertIn("gallery_glow = GALLERY_GLOW_NORMAL;", g[:g.index("for (;;)")])            # NORMAL on entry
        self.assertIn("gallery_glow = GALLERY_GLOW_NORMAL;", g[g.rindex("gallery_on = 0;"):])    # and on the way out
        self.assertIn("sh4der_white = 0;", g[g.rindex("gallery_on = 0;"):])
        pv = function("sh4der_part_vertices")   # MAX WHITE keeps the blade's structure (docs/archive/graphics/SH4DER_BLOOM.md): the white ramp over the white-hot frame, no flat fill
        self.assertIn("sh4der_ramp_of(m, &edge, &core);", pv)
        self.assertIn("*edge = sh4der_white ? sh4der_white_rgb : m->sh4der_edge;", function("sh4der_ramp_of"))
        self.assertNotIn("= 1.0f;", pv)
        self.assertIn("sh4der_white ? &sh4der_params_white : &sh4der_params", LEVEL)   # the white-hot frame
        self.assertIn("sh4der_white ? sh4der_bloom_max : sh4der_bloom_game", function("sh4der_bloom_draw"))   # and the huge tip bloom
        p = function("gallery_model_pass")
        self.assertIn("gallery_sword_light();", p)
        self.assertIn("cortana2_a = GALLERY_GLOW_CORTANA_BODY;", p)
        self.assertIn("cortana2_k = GALLERY_GLOW_CORTANA_CORE;", p)
        self.assertIn("sh4der_white = 0;", p[p.index("draw_regions(m, 0, translucent, pl->variant);"):])
        self.assertIn("dyn_obj.count = 0;", p[p.index("draw_regions(m, 0, translucent, pl->variant);"):])
        h = function("gallery_held_pass")
        self.assertIn("sh4der_white = gallery_glow == GALLERY_GLOW_MAX_WHITE;", h)
        self.assertIn("sh4der_white = 0;", h[h.index("draw_regions(w, 0, 1, 0);"):])
        s = function("gallery_sword_light")
        self.assertIn("max ? GALLERY_GLOW_SWORD_RADIUS : SWORD_LIGHT_RADIUS", s)   # NORMAL is the game's light (sword_lights_update)
        self.assertIn("sword_light_rgb[a] * level", s)
        # only the viewer sets it: every assignment of sh4der_white is in a gallery function or a reset to 0
        for m in re.finditer(r"sh4der_white = ([^;]+);", LEVEL):
            self.assertTrue(m.group(1) == "0" or "gallery_glow" in m.group(1), m.group(0))
        if (ROOT / "docs/archive/feature/DREAMCAST_MAGIC.md").exists():
            docs = (ROOT / "docs/archive/feature/DREAMCAST_MAGIC.md").read_text(encoding="utf-8")
            self.assertIn("LIGHT > GLOW", docs)
        self.assertIn("GLOW", (ROOT / "docs/CONTROLS.md").read_text(encoding="utf-8"))

    def test_cortana_glow_in_the_game(self):
        # her ask 2026-10-27 (b5 a10b screenshot): the halos, the inner light and SHADE in the game, her approved values from the one table (sh4der_knobs: gallery_ui.h's
        # defaults), no SOLID pass; #404 (her order 2026-11-15): at every OBJECT DETAIL (cortana_tier floors LOW at Balanced), CUTSCENE DETAIL Balanced and up
        dm = function("draw_models")
        self.assertIn("const int cortana_fx = CORTANA2 && m->cortana && translucent && ((cinema_mode || cinematic_on ? cine_tier : cortana_tier()) >= MODEL_TIER_BALANCED) && mode != IMPOSTOR_DRAW_FAR && fade >= 1.0f;", dm)
        self.assertIn("static inline unsigned cortana_tier(void) { return hero_tier < MODEL_TIER_BALANCED ? MODEL_TIER_BALANCED : hero_tier; }", LEVEL)
        self.assertIn("const impostor_detail_t *const od = object_detail_of(m->cortana);", dm)   # #404: her far / card rules are Balanced's row, never LOW's always-far
        self.assertIn(".always_far = !cinema_mode && od->always_far,", dm)
        self.assertLess(dm.index("if (cortana_fx) cortana_inner_set(m, sh4der_knobs());"), dm.index("build_ctx(sx_dm, pl, posed ? skin : NULL, lightmap_lit ? light : NULL);"))
        self.assertLess(dm.index("build_ctx(sx_dm, pl, posed ? skin : NULL, lightmap_lit ? light : NULL);"), dm.index("if (cortana_fx) cortana_shade_prepare(m, sh4der_knobs(), 0);"))
        after = dm[dm.index("draw_regions(sx_dm, mode == IMPOSTOR_DRAW_FAR, translucent, pl_variant_key(pl));"):]
        self.assertTrue(after.startswith("draw_regions(sx_dm, mode == IMPOSTOR_DRAW_FAR, translucent, pl_variant_key(pl));\n        draw_hide_mask = 0;\n        if (cortana_fx && !pose_skip) cortana_halos_draw(m, sh4der_knobs());"))   # draw_hide_mask = 0 (the lifepod interior cut) resets between the two
        self.assertIn("cortana2_inner.on = 0;\n        cortana_shade.on = 0;", after[:1200])   # never outlive her draw (#102 7b4a26d7 put the eye capture before them: 967 chars)
        self.assertIn("cortana_shade.solid = solid ? h[GH_SH_SOLID] : 0.0f;", function("cortana_shade_prepare"))   # SOLID: the viewer only
        self.assertIn("if (!(h[GH_BRIGHT] > 0.0f) || verts_left <= 9 * GALLERY_HALO_RIM) return;", function("gallery_halo_draw"))   # the list guard, each halo
        self.assertIn("if (tuners_live()) return gallery_halo;", function("sh4der_knobs")); self.assertIn("return gallery_on || (show_stats > 0 && gallery_halo_set);", function("tuners_live"))   # one table: the viewer's live sliders, else her defaults
        menu = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        notes = menu[menu.index("static const char *const level_notes[VIDEO_OBJECT_DETAIL_LEVELS] = {"):]
        notes = notes[:notes.index("};")]
        detail_notes = re.findall(r'"([^"\n]*)"', notes)
        self.assertEqual(len(detail_notes), 6)   # six slots by stored value; her rule 2026-11-15 offers LOW (1) and DYNAMIC (5) only, the retired slots (0, 2, 3, 4) hold ""
        self.assertEqual(detail_notes[1], "Models use their lightest version.")
        self.assertEqual(detail_notes[5], "The enemy you aim at is shown in full detail.")
        for note in detail_notes:
            self.assertNotIn("Cortana glows.", note)
        # Cinematic glow follows the separate cutscene tier, including the
        # Medium cutscenes used by Performance and Balanced presets.
        cutscene_note = menu[menu.index("case VROW_CUTSCENE_DETAIL:"):]
        cutscene_note = cutscene_note[:cutscene_note.index("break;")]
        self.assertIn("MEDIUM and up: Cortana glows.", cutscene_note)   # MENU_WORDING.md G3 (pass 2)
        guide = (ROOT / "docs/GAME_GUIDE.md").read_text(encoding="utf-8")
        self.assertIn("Cutscenes use CUTSCENE DETAIL for the Chief, Cortana, Johnson, code rain, glow", guide)

    def test_cortana_halo_and_inner_light(self):
        # the glow sliders (her asks after the gallery-2..4 boots): Cortana's chest and head halos (round, feathered, ON TOP) and the light inside her, the
        # sword's bloom, the bridge deck; live sliders, the values on the HUD and on the serial log, viewer only
        d = function("gallery_halo_draw")
        self.assertIn("sh4der_bloom_disc_feather(xyz, level, centre, h[GH_SIZE] * scale, h[GH_FEATHER], eye, h[GH_BRIGHT], GALLERY_HALO_RIM);", d)
        self.assertIn("prim_world(top ? &sh4der_header_top : &sh4der_header);", d)   # DRAW: TEST (depth tested) or ON TOP (depth compare ALWAYS)
        self.assertIn("if (top) emit_z_scale = 8.0f;", d)   # only ON TOP pushes its depth nearest: TEST keeps its real depth against walls
        self.assertIn("gallery_sword_check(readout, sizeof(readout));", function("gallery_hud_draw"))   # the sword check line on screen
        cv = function("cortana2_part_vertices")   # SHADE: per vertex in her own pass, by bone group; the SOLID pass is that glow alone
        self.assertIn("if (cortana_shade.groups >> g & 1u) {", cv)
        self.assertIn("shz_inv_sqrtf_fsrra(shz_mag_sqr3f(dx, dy, dz))", cv)
        self.assertIn("if (cortana_shade.solid_pass)", cv)
        self.assertIn("if (CORTANA2 && m->cortana && translucent) cortana_shade_prepare(m, gallery_halo, 1);", function("gallery_model_pass"))   # the viewer: its live sliders, SOLID too
        self.assertIn("cortana_shade.on = 0;", function("gallery_model_pass"))   # SHADE never outlives the viewer's draw of her
        self.assertEqual(LEVEL.count("cortana_shade.on = h[GH_SH_INT] > 0.0f && fade > 0.0f;"), 1)   # only cortana_shade_prepare turns it on, and only up close
        self.assertIn("(GALLERY_SHADE_FADE_FAR - dist) * (1.0f / (GALLERY_SHADE_FADE_FAR - GALLERY_SHADE_FADE_NEAR))", LEVEL)   # the distance fade
        self.assertIn("rgb[c] * h[GH_SH_INT] * fade * brightness", LEVEL)   # the SOLID pass reads the faded colour too
        self.assertIn("cortana_shade.solid_pass = 1;", function("draw_regions"))
        self.assertIn("const float pull = shz_divf(d - h[GH_DEPTH], d);", d)   # DEPTH: toward the camera
        self.assertIn("emit_z_scale = 1.0f;", d[d.index("emit_z_scale = 8.0f;"):])
        self.assertIn("c.depth.comparison = PVR_DEPTHCMP_ALWAYS;", LEVEL)
        p = function("gallery_model_pass")
        self.assertIn("gallery_ui.has_cortana = CORTANA2 && m->cortana;", p)
        self.assertIn("if (translucent && !pose_skip && CORTANA2 && m->cortana) cortana_halos_draw(m, gallery_halo);", p)
        hd = function("cortana_halos_draw")
        self.assertIn("gallery_halo_draw(m, h, CORTANA2_SPINE1_NODE, gallery_halo_core, 1.0f);", hd)
        self.assertIn("gallery_halo_draw(m, h + GH_HEAD, GALLERY_HALO_HEAD_NODE, gallery_halo_core, 1.0f);", hd)
        self.assertIn("gallery_halo_draw(m, h + GH_HIPS, CORTANA2_PELVIS_NODE, cortana2_pelvis_bind, 1.0f);", hd)
        self.assertIn("gallery_halo_draw(m, h + GH_HAND, GALLERY_HALO_LHAND_NODE, gallery_lhand_bind, 1.0f);", hd)
        self.assertIn("gallery_halo_draw(m, h + GH_HAND, GALLERY_HALO_RHAND_NODE, gallery_rhand_bind, -1.0f);", hd)   # one set, Y mirrored
        for node in ("#define GALLERY_HALO_HEAD_NODE 12", "#define GALLERY_HALO_LHAND_NODE 35", "#define GALLERY_HALO_RHAND_NODE 36", "#define CORTANA2_PELVIS_NODE 0"):
            self.assertIn(node, LEVEL)   # read from her own tags (a10 / b40 node lists)
        self.assertIn("if (CORTANA2 && m->cortana) cortana_inner_set(m, gallery_halo);", p)
        self.assertIn("cortana2_inner.on = 0;", p[p.index("draw_regions(m, 0, translucent, pl->variant);"):])   # off after her draw
        self.assertEqual(LEVEL.count("cortana2_inner.on = h[GH_LEVEL] > 0.0f;"), 1)   # only cortana_inner_set turns it on
        self.assertIn("if (cortana2_inner.on && !cortana_shade.solid_pass) {", function("cortana2_part_vertices"))
        g = function("level_gallery")
        self.assertIn("gallery_halo_defaults(gallery_halo);", g)
        self.assertIn('for (int k = 0; k < GALLERY_HALO_LINES; k++) printf(k ? " | %s" : " %s", l[k]);', g)   # GALLERY SLIDERS: every line
        self.assertNotIn("GALLERY_GLOW_MAX_WHITE : GALLERY_GLOW_NORMAL", g)   # her final word: GLOW opens on NORMAL for every entry, Cortana too
        self.assertIn("gallery_osc_s = gallery_pulse_turns = gallery_flow_u = 0.0f;", g)   # the clocks restart with the sliders
        hud = function("gallery_hud_draw")   # the on-screen readout on every glow tab (screenshots carry them)
        self.assertIn("label_text = gallery_halo_sliders[id].label;", hud)
        self.assertIn("if (gallery_ui.tab >= GUI_TAB_HALO && gallery_ui.tab <= GUI_TAB_CHIP_XYZ) {", hud)
        self.assertIn("gallery_halo_readout(gallery_halo, first + row, readout, sizeof(readout));", hud)
        self.assertIn("const int chip = gallery_ui.tab >= GUI_TAB_CHIP,", hud)   # the chip's tabs read their own line (GALLERY_LINE_CHIP), not the bridge's
        self.assertIn('if (b < tab_count) gallery_text(GR_HINT, x + w - 12.0f, y - 6, ">");', hud)   # a strip wider than the panel scrolls
        self.assertIn("gallery_ui.has_sword = m->sh4der_mask", p)
        self.assertIn("gallery_ui.has_bridge = m->ta && texanim_device_driven(&m->ta_hdr);", p)
        self.assertIn("gallery_ui.has_chip = m->chip;", p)   # the chip's CHIP / CXYZ tabs
        self.assertIn("if (translucent && !pose_skip && m->chip) chip_halo_draw(m, gallery_halo);", p)   # the viewer always draws the chip's halo
        self.assertIn("#define CHIP_HALO_IN_GAME 0", LEVEL)   # the game's chip halo stays off until her numbers are picked
        self.assertIn("chip_halo_draw(m, sh4der_knobs());", function("draw_models"))   # the game's call: the knob table, gated
        self.assertIn("m->chip = name && !strcmp(name, \"scenery\\\\cortana_chip\\\\cortana_chip\");", LEVEL)   # the chip flag, set at load
        tp = function("texanim_part")   # PULSE / TINT on the deck: the viewer's sliders, her values in the game (sh4der_knobs)
        self.assertIn("if (texanim_device_driven(&m->ta_hdr)) {", tp)
        self.assertIn("ta_force_uv = 0;", tp[:tp.index("if (!m->ta")])   # reset on every part: the game never inherits them
        self.assertIn("ta_rgb = NULL;", tp[:tp.index("if (!m->ta")])
        self.assertIn("if (gallery_on) return (uint32_t)(gallery_osc_s * 30.0f);", function("sh4der_tick"))   # OSC SPEED: the viewer's clock only
        self.assertIn("sh4der_bloom_aim(&mesh, sh4der_knobs());", function("sh4der_bloom_draw"))   # ROT / TPOS: 0 in the game (no turn, no offset)
        self.assertIn("shz_quat_from_rotation_zyx(", function("sh4der_bloom_aim"))
        t = function("texanim_object")   # the bridge deck: the viewer feeds the device position (BRIDGE > DECK), the game never
        self.assertIn("} else if (device_in && gallery_on) {", t)
        self.assertIn(".position = gallery_halo[GH_B_DECK]", t)
        if (ROOT / "docs/archive/feature/DREAMCAST_MAGIC.md").exists():
            docs = (ROOT / "docs/archive/feature/DREAMCAST_MAGIC.md").read_text(encoding="utf-8")
            for word in ("gallery_halo_readout", "HXYZ", "ON TOP", "FEATHER", "BRIDGE", "TINT", "TPOS", "OSC", "PULSE", "ripple_freq", "bridge energy pulse",
                         "PXYZ", "HAXYZ", "bip01 l hand", "SHADE", "BONE1", "SOLID"):
                self.assertIn(word, docs)
        self.assertIn("HXYZ", (ROOT / "docs/CONTROLS.md").read_text(encoding="utf-8"))

    def test_face_row(self):
        # her ask 2026-10-27: FACE < FEATHER > / < ORIGINAL >: her body map's 0xB0 (feather) or its original twin, the viewer only
        self.assertIn("if (entries[i].tag == entries[e0].tag && entries[i].data_index == GALLERY_FACE_ORIGINAL_DATA_INDEX) {", function("gallery_face_prepare"))
        self.assertIn("const int want = gallery_halo[GH_FACE] > 0.5f;", function("gallery_face_apply"))
        self.assertIn("gallery_face_apply((model_t *)m);", function("gallery_model_pass"))
        self.assertIn("gallery_face_prepare(m);", function("gallery_load_entry"))
        self.assertIn('val = gallery_halo[id] > 0.5f ? "< ORIGINAL >" : "< FEATHER >";', function("gallery_hud_draw"))

    def test_montages(self):
        # her ask 2026-10-27: FULL SUITE and the montages, never single clips; clips blended in and out of the looping idle
        hud = function("gallery_hud_draw")
        self.assertIn('snprintf(s, sizeof(s), "%s", i == 0 ? "FULL SUITE" : gallery_montages.m[i - 1].name);', hud)
        self.assertIn('snprintf(cap, sizeof(cap), "MONTAGE %.8s  CLIP %d/%d  %.10s", mm->name, i + 1, mm->count, cl);', hud)
        pose = function("gallery_pose")
        self.assertIn("if (idle >= 0 && mw < 1.0f) gallery_pose_blend(o, oc, m->graph->set.node_count, mw, o);", pose)
        g = function("level_gallery")
        self.assertIn("case GUI_PICK_ANIM: gallery_anim.pos = ev.value; gallery_mplayer_start(&gallery_mplay, &gallery_montages, ev.value); break;", g)
        self.assertIn("gallery_mplayer_advance(&gallery_mplay, &gallery_montages, gallery_anim.paused ? 0.0f : gallery_dt * gallery_speed_values[gallery_anim.speed]", LEVEL)
        self.assertIn("gallery_montages_generic(&gallery_montages, gallery_clips, gallery_clips ? clips : 0, gallery_idle_clip);", function("gallery_load_entry"))
        load = function("gallery_load_entry")   # her ask 2026-10-30: every character but Cortana opens on IDLE (an empty montage in front of the table), FULL SUITE one pick away
        self.assertIn("const int idle_first = m->character && !m->cortana && gallery_idle_clip >= 0 && gallery_montages_add_idle(&gallery_montages);", load)
        self.assertIn("gallery_anim_reset(&gallery_anim, gallery_montages.count, idle_first ? 1 : 0);", load)
        self.assertIn("gallery_mplayer_start(&gallery_mplay, &gallery_montages, idle_first ? 1 : 0);", load)
        self.assertLess(load.index("gallery_montages_from_dcmt("), load.index("gallery_montages_add_idle("))   # after Cortana's baked table is read: hers is never touched
        lg = function("gallery_load_entry")
        self.assertIn("anim_entry(GALLERY_MONTAGE_KEY | m->graph->tag, &msize, &moff)", lg)   # her DCMT row
        self.assertIn("gallery_montages_from_dcmt(&baked, mb, msize, gallery_clips, clips) > 0", lg)
        self.assertIn("heap_frag_row(e->label);", lg)   # RAM after every entry (her 2 MB graph)
        mont = (ROOT / "src/gallery_montage.h").read_text(encoding="utf-8")
        for text in ("#define GALLERY_BLEND_S 0.35f", "#define GALLERY_HOLD_S 2.0f", "shz_quat_nlerp(a, b, w)", "#define GALLERY_MONTAGE_KEY 0x50000000u"):
            self.assertIn(text, mont)

    def test_spartans_open_in_their_idle(self):
        g = function("gallery_load_entry")
        self.assertIn("if (gallery_entry_spartan(index)) {", g)
        self.assertIn("named = gallery_clip_find(&m->graph->set, gallery_clips, clips, armed ? GALLERY_SPARTAN_IDLE_ARMED : GALLERY_SPARTAN_IDLE_UNARMED);", g)
        self.assertIn('#define GALLERY_SPARTAN_IDLE_ARMED "stand rifle idle"', (ROOT / "src/gallery.h").read_text(encoding="utf-8"))

    def test_default_backdrop_contrasts_with_the_model(self):
        # her ask 2026-10-27: Cortana on DARK GREY, every other entry on the gradient with the best contrast to its baked primary colour
        g = function("level_gallery")
        self.assertIn("if (cortana || gallery_entry_dark_back(list[row])) back = GALLERY_BACK_DARK_GREY;", g)
        self.assertIn("else if (gr && gr->has_primary) back = gallery_contrast_back(gr->primary);", g)
        self.assertIn('printf("GALLERY backdrop: %s for %s (primary %02x%02x%02x%s)', g)
        self.assertIn("uint8_t map, var_count, primary[3], has_primary, pad[22]; } gallery_row_t;", LEVEL)
        bg = (ROOT / "tools/assets/build_gallery.py").read_text(encoding="utf-8")
        self.assertIn('ROW = struct.Struct("<HHIIIIIIIIBB4B22x")', bg)
        self.assertIn("def primary_colour(blob, means):", bg)

    def test_sword_light_adds_a_fairy_cone_in_the_viewer(self):
        # her ask after gallery-3 (the viewer first): the held sword's light is one extra FAIRY layer of the holder, never the main cone; the game keeps it out
        light = function("gallery_sword_light")
        self.assertIn("gallery_sword_cone.on = 0;", light)
        self.assertIn("gallery_sword_cone.on = 1;", light)
        self.assertIn("gallery_sword_cone.reach = max ? 2.0f * SWORD_CONE_REACH : SWORD_CONE_REACH;", light)
        self.assertIn("#define SWORD_CONE_REACH 2.0f", LEVEL)
        cap = function("fairy_capture")
        self.assertIn("if (gallery_on && gallery_sword_cone.on && shadow_cone_layers && f->feet && f->extra < SHADOW_FOOT_LAYERS) {", cap)
        self.assertIn("const float w = shadow_foot_layer_weight(d, gallery_sword_cone.reach);", cap)
        self.assertIn("if (l->flags & DYNLIGHT_F_PORT_HELD) continue;", cap)   # the live-light loop leaves it to the sword block, with the cone reach
        self.assertIn("if (!(dyn_frame.l[idx[k]].flags & DYNLIGHT_F_PORT_HELD)) { dyn_obj_main = idx[k]; dyn_obj_shadow = k; break; }", LEVEL)   # never the main cone
        self.assertNotIn("dyn_obj_shadow = 0", light)
        if (ROOT / "docs/archive/feature/DREAMCAST_MAGIC.md").exists():
            self.assertIn("SWORD_CONE_REACH", (ROOT / "docs/archive/feature/DREAMCAST_MAGIC.md").read_text(encoding="utf-8"))

    def test_sword_lights_add_fairy_cones_in_the_game(self):
        # her ask 2026-10-26 (the game too): each held sword light is one more FAIRY layer candidate (never the main cone), inside FAIRY's caps;
        # the departure is noted in the source (OpenCE: one shadow an object)
        cap = function("fairy_capture")
        self.assertIn("if (!gallery_on && sword_light_count > 0 && shadow_cone_layers && f->feet && dist2 < layer_range * layer_range) {", cap)
        self.assertIn("shadow_foot_layer_weight(shz_sqrtf(shz_mag_sqr3f(p[0] - c[0], p[1] - c[1], p[2] - c[2])), SWORD_CONE_REACH);", cap)
        self.assertIn("if (at >= SHADOW_FOOT_LAYERS) {", cap)   # full: in the weakest's place, never past the candidate cap
        self.assertIn("object_lights.c build_distant_lights :2354-2368", LEVEL)
        self.assertIn("if (!(dyn_frame.l[idx[k]].flags & DYNLIGHT_F_PORT_HELD)) { dyn_obj_main = idx[k]; dyn_obj_shadow = k; break; }", LEVEL)   # not the main cone
        self.assertIn("for (unsigned i = 0; i < nc && n < SHADOW_FOOT_LIGHTS - 1; i++) out[n++] = cand[i];", function("fairy_layers"))   # 3 extra a foot, the strongest (no merge since 2026-10-27)
        self.assertIn("faint cone under the feet of the Elite", (ROOT / "docs/GAME_GUIDE.md").read_text(encoding="utf-8"))

    def test_gallery_image_dual_stick(self):
        # the gallery-only image defaults to DUAL STICK (her only image; the game's default, menu.c SOUTHPAW, is unchanged)
        main = (ROOT / "src/main.c").read_text(encoding="utf-8")
        block = main[main.index("#if HALO_GALLERY_ONLY"):main.index("#endif", main.index("#if HALO_GALLERY_ONLY"))]
        self.assertIn("menu.controls.scheme = SCHEME_DUAL_STICK;", block)
        self.assertIn("menu.controls.invert_y = 1;", block)   # her ask: the right stick's Y inverted in her image
        self.assertIn("m->controls.invert_y = 0;", (ROOT / "src/menu.c").read_text(encoding="utf-8"))   # the game's default stays off
        self.assertIn("if (ctl->invert_y) ly = -ly;", function("level_gallery"))   # the viewer's camera honours it
        self.assertIn("m->controls.scheme = SCHEME_FACE_MOVE;", (ROOT / "src/menu.c").read_text(encoding="utf-8"))
        self.assertIn("DUAL STICK with INVERT Y on", (ROOT / "docs/BUILD.md").read_text(encoding="utf-8"))

    def test_gallery_only_image(self):
        # make gallery (docs/BUILD.md): main.c boots into the viewer, the disc holds the viewer's files and one map's four, nothing is numbered
        main = (ROOT / "src/main.c").read_text(encoding="utf-8")
        block = main[main.index("#if HALO_GALLERY_ONLY"):]
        block = block[:block.index("#endif")]
        self.assertIn("for (;;) level_gallery(&menu.controls, &menu.video, &menu.unlocks);", block)
        mk = (ROOT / "Makefile").read_text(encoding="utf-8")
        self.assertIn("build/main.o: EXTRA_CFLAGS += -DHALO_GALLERY_ONLY=$(GALLERY_ONLY)", mk)
        self.assertIn("$(MAKE) GALLERY_ONLY=1 gallery-disc", mk)
        self.assertIn('test ! -e "$(CDI_OUT)"', mk)   # an image is never overwritten
        import importlib.util
        spec = importlib.util.spec_from_file_location("stage_gallery", ROOT / "tools/stage_gallery.py")
        sg = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(sg)
        names = [n for n, _ in sg.GALLERY_FILES]
        self.assertEqual(sorted(n for n in names if "/" in n), ["a10/bitmaps.pak", "a10/map.bin", "a10/models.pak", "a10/tagindex.bin"])
        for n in ("gallery.pak", "fonts.pak", "music.dat"):
            self.assertIn(n, names)
        for n in names:   # every file the list stages is one the viewer opens by that path
            self.assertTrue(n.startswith("a10/") or '"/cd/%s"' % n in LEVEL + main + (ROOT / "src/audio.c").read_text(encoding="utf-8"), n)
        self.assertIn("make gallery", (ROOT / "docs/BUILD.md").read_text(encoding="utf-8"))

    def test_same_render_path(self):
        p = function("gallery_model_pass")
        for text in ("build_ctx(m, pl, gallery_posed ? gallery_skin : NULL, gallery_light);", "draw_regions(m, 0, translucent, pl->variant);", "env_light_update(m, pl, room);", "model_detail_queue[", "draw_matcap = m->has_sheen;", "m->has_env || m->has_sheen"):
            self.assertIn(text, p)
        self.assertIn("load_slot(model_pak, model_index, slot,", function("gallery_load_entry"))
        self.assertIn("tier_pak_open();", function("gallery_load_entry"))
        self.assertIn("draw_detail();", function("gallery_frame"))
        self.assertIn("space_backdrop_load();", function("gallery_backdrops_load"))
        self.assertIn("gallery_sky_scan();", function("level_gallery"))   # every map's sky on the disc (user 2026-10-23)
        self.assertIn("gallery_force_map = need;", function("level_gallery"))
        self.assertIn("if ((sky_available || space_exterior) && map_current() == MAP_A10) space_backdrop_load();", function("load_assets"))

    def test_controls_follow_the_scheme(self):
        g = function("level_gallery")
        for act in ("ACT_LOOK_RIGHT", "ACT_LOOK_UP", "ACT_STRAFE_RIGHT", "ACT_FORWARD", "ACT_FIRE", "ACT_ZOOM", "ACT_SWITCH_WEAPON"):
            self.assertIn(act, g)
        self.assertIn("ctl->invert_y", g)
        self.assertIn("controls_eval(map,", g)
        for act in ("ACT_RELOAD", "ACT_GRENADE", "ACT_SWITCH_GRENADE"):   # focus, backdrops: actions, never raw pad bits
            self.assertIn(act, g)
        self.assertIn("ACT_RELOAD", function("gallery_help_draw"))   # the HELP page lists the player's binding (the backdrop is the MORE row now)
        # B goes back to the model list (user 2026-10-23); the MELEE camera centre and the JUMP music shortcut are gone (RESET CAMERA and MUSIC are MORE rows)
        self.assertIn("if (!gallery_ui.focus && (menu_edge & INPUT_BACK)) {", g)
        self.assertNotIn("ACT_MELEE", g)
        self.assertNotIn("ACT_JUMP", g)
        self.assertIn("(acts & (1u << ACT_GRENADE))", g)   # the backdrop action; while the plain D-Pad turns the model (D-PAD TURN) the pad's own actions wait
        self.assertIn("!gallery_dpad_any(cin.pad)", g)
        self.assertIn("!pad_turn", g)

    def test_near_plane_and_lens_gallery_only(self):
        frame = function("gallery_frame")
        self.assertIn("near_z = world_near_z = gallery_near_plane(nearest);", frame)
        self.assertIn("focal = 320.0f * shz_invf(gallery_half_tan(c));", frame)
        self.assertEqual(len(re.findall(r"gallery_near_plane\(", LEVEL)), 1)   # the one call: in the gallery's frame
        self.assertIn("#define NEAR_Z_WORLD 0.0625f", LEVEL)   # the game's near plane is unchanged
        self.assertIn("gallery_probe(gallery_eye(&gallery_cam), gallery_forward(&gallery_cam));", function("level_gallery"))
        probe = function("gallery_probe")
        self.assertIn("model_tier_geom(&m->tier, perm, gallery_tier(), g, m->geoms)", probe)   # the geometry draw_regions draws
        self.assertIn("PART_CINEMATIC_ONLY", probe)

    def test_highest_texture(self):
        choose = function("gallery_choose_textures")
        self.assertIn("gallery_best_entry(entries[named].tag, entries[named].data_index, &alternatives)", choose)
        self.assertIn("GALLERY tex", choose)
        self.assertIn("gallery_choose_textures(m, e->label);", function("gallery_load_entry"))
        self.assertIn("GALLERY_SIDE_LIMIT", function("texture_for_scope"))   # no cap in the gallery
        self.assertEqual((ROOT / "src/hero512.h").read_text(encoding="utf-8").count("#define HERO512_DATA_INDEX 0xB0"), 1)
        self.assertIn("#define GALLERY_ALT_DATA_INDEX 0xB0", (ROOT / "src/gallery.h").read_text(encoding="utf-8"))   # the twin's index, kept in step by hand

    def test_music_keeps_looping(self):
        main_c = (ROOT / "src/main.c").read_text(encoding="utf-8")
        self.assertIn("if(!keep_audio) audio_shutdown();", main_c)
        self.assertIn("if(!keep_audio) { audio_init(); om_last = -1; }", main_c)   # cdfc0fc: the OUTPOST page asks for its song again
        g = function("level_gallery")
        self.assertIn("loading_set_tick(audio_music_loading_tick);", g)
        self.assertIn('audio_music_stats_reset("GALLERY");', g)
        self.assertIn("audio_music_stats_line(", g)
        self.assertIn("audio_music_cycle()", g)
        self.assertIn("audio_music_track_count() > 1", g)   # the track button only when a second song exists
        self.assertNotIn("ACT_JUMP", function("gallery_help_draw"))   # no music button: MORE > MUSIC
        self.assertIn("loading_set_tick(NULL);", g[g.rindex("for (;;)"):])
        self.assertIn("audio_poll();", function("gallery_music_tick"))
        for name in ("gallery_load_entry", "gallery_open_map", "gallery_disc_maps"):   # the reads that do not go through loading_read feed it too
            self.assertIn("gallery_music_tick();", function(name), name)
        for name in ("level_gallery", "gallery_load_entry", "gallery_open_map", "gallery_close_map"):
            self.assertNotIn("audio_shutdown", function(name), name)
            self.assertNotIn("audio_init", function(name), name)

    def test_vmu_text_and_buttons(self):
        g = function("level_gallery")
        self.assertIn("controls_hint_text(map, ACT_SWITCH_WEAPON, hud_button, sizeof(hud_button));", g)   # the hint names the viewer map's real binding (user 2026-10-24)
        self.assertNotIn('"PUSH Y"', g)
        for text in ("vmu_bio_set_button(hud_button);", "vmu_gallery_show(vmu_lines, vmu_line_count);", "vmu_buttons_begin();"):
            self.assertIn(text, g)
        tail = g[g.rindex("for (;;)"):]
        for text in ("vmu_buttons_end();", "vmu_text_restore();"):
            self.assertIn(text, tail)
        self.assertIn("gallery_ui_hud_toggle(&gallery_ui);", g)   # Y or a VMU button hides the whole HUD
        vmu_c = (ROOT / "src/vmu.c").read_text(encoding="utf-8")
        self.assertIn("vmu_set_buttons_enabled(true);", vmu_c)
        self.assertIn("vmu_set_buttons_enabled(vmu_buttons_prev_enabled != 0);", vmu_c)
        self.assertIn("gallery_vmu_role(i) == GALLERY_VMU_TEXT ? text : logo", vmu_c)
        font_h = (ROOT / "src/vmu_font.h").read_text(encoding="utf-8")   # the 3x5 font lives here since the bios (vmu_bio.h)
        for ch in "PUSYTOGLEDHWAN-":   # every letter of the text is in the LCD font
            self.assertIn("{'%s', {" % ch, font_h, ch)

    def test_menu_row(self):
        menu_h = (ROOT / "src/menu.h").read_text(encoding="utf-8")
        self.assertIn("#define GALLERY_MODE 1", menu_h)
        self.assertIn("#define MAIN_ROWS (5 + FIREFIGHT_MODE)", menu_h)
        menu_c = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        self.assertIn("if (m->campaign_active) return MENU_SILENT;", menu_c)
        main_c = (ROOT / "src/main.c").read_text(encoding="utf-8")
        self.assertIn('"ONI DATABASE"', (ROOT / "src/menu_draw.c").read_text(encoding="utf-8"))   # the main menu row label (her rename 2026-10-27, was DREAMCAST MAGIC)
        self.assertNotIn('"DREAMCAST MAGIC"', (ROOT / "src/menu_draw.c").read_text(encoding="utf-8") + LEVEL)   # no player-visible old name left
        self.assertIn("level_gallery(&menu.controls,&menu.video,&menu.unlocks);", main_c)
        self.assertIn("if(menu.unlocks!=unlocks_before) menu.dirty=1;", main_c)


class PanelTabs(unittest.TestCase):
    """The panel is tabbed (user 2026-10-24: messy and very tall): five tabs, the current tab's rows only, L / R switch; the behaviour is tests/gallery_test.c."""

    def test_source_and_docs(self):
        ui = (ROOT / "src/gallery_ui.h").read_text(encoding="utf-8")
        self.assertIn('{ "PLAY", "VIEW", "LIGHT", "HALO", "XYZ", "INNER", "HEAD", "HXYZ", "HIPS", "PXYZ", "HAND", "HAXYZ",', ui)   # each glow set for its model only
        self.assertIn("INPUT_TAB_PREV | INPUT_TAB_NEXT", ui)
        self.assertNotIn("GUI_ROW_MORE", ui)
        hud = function("gallery_hud_draw")
        self.assertIn("gallery_ui_tab_names[t]", hud)
        self.assertIn("the tab strip, then the current tab's rows (at most 5)", hud)
        for doc in ("docs/GAME_GUIDE.md", "docs/CONTROLS.md"):
            self.assertIn("PLAY, VIEW, LIGHT, MODEL" if doc == "docs/GAME_GUIDE.md" else "PLAY: ANIMATION", (ROOT / doc).read_text(encoding="utf-8"))


class DocsTests(unittest.TestCase):
    def test_docs_say_it(self):
        readme = (ROOT / "docs/GAME_GUIDE.md").read_text(encoding="utf-8")
        self.assertIn("ONI DATABASE", readme)
        controls = (ROOT / "docs/CONTROLS.md").read_text(encoding="utf-8")
        self.assertIn("ONI DATABASE", controls)
        self.assertNotIn("DREAMCAST MAGIC", readme + controls)


if __name__ == "__main__":
    unittest.main()
