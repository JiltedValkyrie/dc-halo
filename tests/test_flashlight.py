"""Flashlight: host test of src/flashlight.c (power ramp, auto switch, beam term, ambient floor); no assets needed."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class FlashlightTests(unittest.TestCase):
    def test_flashlight(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "third_party/SH4DER-PVR/include"), str(ROOT / "tests/flashlight_test.c"),
                            str(ROOT / "src/flashlight.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True, cwd=ROOT).stdout
        self.assertIn("flashlight_test: ok", out)
        self.assertNotIn("FAIL", out)

    def test_level_uses_flashlight_module(self):
        text = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn('#include "flashlight.h"', text)
        self.assertNotIn("static inline float flash_term", text)

    def test_beam_colour_in_one_place(self):
        """F-FLASH-LOOK (her order 2026-11-10): half the strength, a little amber. Every place that adds the beam goes through flashlight_add."""
        head = (ROOT / "src/flashlight.h").read_text(encoding="utf8")
        self.assertIn("#define FLASHLIGHT_STRENGTH 0.85f", head)
        self.assertIn("#define FLASHLIGHT_TINT_G 0.94f", head)
        self.assertIn("#define FLASHLIGHT_TINT_B 0.82f", head)
        text = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertEqual(text.count("flashlight_add(f, &r, &g, &b);"), 4)
        self.assertEqual(text.count("flashlight_term(&flash, p.x, p.y, p.z)"), 4)
        self.assertNotIn("r += f; g += f; b += f;", text)

    def test_tuning_rows_are_dev_only_and_never_saved(self):
        """F-FLASH-TUNE (her order 2026-11-10): the DEBUG > RENDER flashlight rows. Defaults = the release look, no save byte, the campaign's dev images only."""
        tune = (ROOT / "src/flashlight_tune.h").read_text(encoding="utf8")
        self.assertIn("{ 10, 4, { 6, 8, 10, 12, 14, 16, 18, 20, 24, 28 } },", tune)   # default 14 degrees (SPOT C of 2026-11-11, back on 2026-11-30)
        self.assertIn("{ 12, 3, { 16, 18, 20, 22, 26, 30, 31, 35, 40, 45, 50, 60 } },", tune)   # default 22 degrees (SPOT C, back on 2026-11-30; the 31 of #455 was bundled with the b40 bump)
        self.assertIn("{ 14, 30, 7, 50, 50 }, { 14, 22, 6, FLT_ANY, FLT_ANY },", tune)
        self.assertIn("{ 7, 4, { 2, 3, 4, 5, 6, 7, 8 } },", tune)   # default reach 6 wu (back on 2026-11-30)
        self.assertIn("enum { FLT_BEAM_XBOX, FLT_BEAM_SPOT_A, FLT_BEAM_SPOT_C, FLT_BEAM_SPOT_B, FLT_BEAMS };", tune)   # SPOT C the default (step 0, #295); SPOT A a choice
        head = (ROOT / "src/flashlight.h").read_text(encoding="utf8")
        for line in ("#define FLASHLIGHT_RADIUS 6.0f", "#define FLASHLIGHT_COS2_OUTER 0.859670f", "#define FLASHLIGHT_COS2_INNER 0.941474f"):
            self.assertIn(line, head)   # SPOT C is the release look: 14 / 22 degrees, 6 wu (back on 2026-11-30)
        self.assertNotIn("#include <sh4zam", tune)   # portable: menu.c and the host menu tests read it
        settings = (ROOT / "src/settings.c").read_text(encoding="utf8")
        self.assertNotIn("flash_tune", settings)
        text = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn("flashlight_look_steps(video && menu_dev_image && !mp_mode ? video->flash_tune : NULL);", text)
        self.assertEqual(text.count("flashlight_look.radius"), 2)   # the chunk and the model reach gates follow the look
        menu = (ROOT / "src/menu.c").read_text(encoding="utf8")
        self.assertIn("if (!menu_dev_image) memset(m->video.flash_tune, 0, sizeof(m->video.flash_tune));", menu)
        mp_table = menu.split("const video_row_id_t video_tab_rows[VIDEO_TABS_ALL][VIDEO_TAB_MAX_ROWS] = {")[1].split("};")[0]
        self.assertNotIn("VROW_FLASH_CORE", mp_table)   # the MULTIPLAYER ELF's table: no flashlight rows
        draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf8")
        notes = draw.split("static const char *const notes[FLT_ROWS] = {")[1].split("};")[0]
        self.assertIn('*note = "Four ready shapes, wide to tight. Not saved.";', draw)
        for note in ("Full strength this far off the aim. Not saved.", "The light ends this far off the aim. Not saved.", "How far the light carries. Not saved.",
                     "Warmth of the light. 0% is white. Not saved.", "How strong the light is. Not saved."):
            self.assertIn('"' + note + '"', notes)
            self.assertLessEqual(len(note), 60)   # the menu note rule

    def test_two_lighting_modes(self):
        """#282 (her order 2026-11-11: "ROOM becomes SIMPLE and MAX becomes FULL"): SIMPLE and FULL in the menu, stored 1 and 3 as before; FIXED SUN reads SIMPLE, ROOM + LAMPS and
        LAMPS read FULL; Performance SIMPLE, the rest FULL. LAMPS' flat ambient and the wall cap are gone; the lamp fill and the alert sweep run at FULL, their rows session only."""
        head = (ROOT / "src/menu.h").read_text(encoding="utf8")
        for line in ("#define VIDEO_LIGHTING_LIGHTMAP 1", "#define VIDEO_LIGHTING_LIGHTS 2", "#define VIDEO_LIGHTING_LAMPS 4", "#define VIDEO_LIGHTING_LIGHTS_FULL 3", "#define VIDEO_LIGHTING_COUNT 5",
                     "#define VIDEO_LIGHTING_MENU 3", "#define VIDEO_LIGHTING_BALANCED VIDEO_LIGHTING_WEAPONS"):
            self.assertIn(line, head)
        menu = (ROOT / "src/menu.c").read_text(encoding="utf8")
        self.assertIn("const int video_lighting_order[VIDEO_LIGHTING_MENU] = { VIDEO_LIGHTING_LIGHTMAP, VIDEO_LIGHTING_WEAPONS, VIDEO_LIGHTING_LIGHTS_FULL };", menu)
        self.assertIn("{ VIDEO_LIGHTING_LIGHTMAP, VIDEO_LIGHTING_LIGHTMAP, VIDEO_LIGHTING_WEAPONS, VIDEO_LIGHTING_LIGHTS_FULL, VIDEO_LIGHTING_LIGHTS_FULL };", menu)
        presets = menu.split("const video_preset_t video_presets[VIDEO_PRESETS] = {")[1].split("};")[0]
        self.assertEqual(presets.count("VIDEO_LIGHTING_WEAPONS"), 2)   # Fidelity, Xtreme (Balanced through VIDEO_LIGHTING_BALANCED); #437: no preset is FULL
        self.assertEqual(presets.count("VIDEO_LIGHTING_LIGHTS_FULL"), 0)
        self.assertEqual(presets.count("VIDEO_LIGHTING_LIGHTMAP"), 1)   # Performance
        for gone in ("VIDEO_LIGHTING_SIMPLE", "VIDEO_LIGHTING_LIGHTS,", "VIDEO_LIGHTING_LAMPS"):
            self.assertNotIn(gone, presets)
        draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf8")
        self.assertIn('static const char *const lighting[VIDEO_LIGHTING_MENU] = { "< ROOM LIGHTS >", "< ROOM + WEAPONS >", "< FULL LIGHTING >" };', draw)
        for note in ("Characters take the light of the place they stand in.", "Gunfire and swords also light the walls.", "Lamps and gunfire light characters and walls. Uses more CPU."):
            self.assertIn('"' + note + '"', draw)
            self.assertLessEqual(len(note), 60)   # the menu note rule
        for gone in ("FIXED SUN", "ROOM + ALL LAMPS", "ROOM LIGHT >", "< ROOM >", "< LAMPS >", "< ROOM + LAMPS >"):
            self.assertNotIn(gone, draw)
        text = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn("object_lighting_mode = lighting_held == VIDEO_LIGHTING_WEAPONS ? VIDEO_LIGHTING_LIGHTMAP : lighting_held;", text)   # only 1 or 3 reach the draw
        for gone in ("lamps_only_base", "obj_lamps_only", "LAMPS_ONLY_AMBIENT", "dyn_world_left", "#define DYN_WORLD_BUDGET", "VIDEO_LIGHTING_LAMPS"):   # #260's fade stays (on FULL)
            self.assertNotIn(gone, text)
        self.assertIn("    if (!dyn_lights_on && !weapon_world_on) return;\n    dynlight_draw_t *const d = &dyn_draw;", text)   # FULL: every wall in a lamp's radius, as OpenCE
        self.assertIn("if (object_lighting_mode >= VIDEO_LIGHTING_LIGHTS) return;   /* FULL:", text)   # no fill cached in the placement's lighting (it froze at the query frame)
        self.assertIn("float rgb[3] = { dyn_obj_fill[0], dyn_obj_fill[1], dyn_obj_fill[2] };", text)   # per draw: the fill follows the lamp
        self.assertIn("dyn_obj_fill[0] = dyn_obj_fill[1] = dyn_obj_fill[2] = 0.0f;", text)
        self.assertIn("lamp_fill_k > 0.0f) {", text)   # every model, a10 too (her 2026-11-10 lift)
        self.assertIn("if (object_lighting_mode >= VIDEO_LIGHTING_LIGHTS) lamp_fill_object(cam, 0.25f, &fp_lit);", text)   # the first person gun: rebuilt every frame
        self.assertIn("return 0;   /* a value the menu does not list", menu)
        self.assertIn("if (object_lighting_mode >= VIDEO_LIGHTING_LIGHTS) lamp_sweep_frame();", text)
        self.assertIn("static float lamp_fill_k = 0.25f, lamp_sweep_k = 0.80f;", text)
        self.assertIn("if (!(fl->flags & DYNLIGHT_F_PORT_SPIN) || fl->fscale != 0.0f || fl->gel >= 0) continue;", text)   # the cone: only a turning light with no gel and no cone of its own (#253: a gel is the pattern)
        tune = (ROOT / "src/flashlight_tune.h").read_text(encoding="utf8")
        self.assertIn("{ 7, 2, { 0, 10, 25, 50, 75, 100, 150 } },", tune)   # LAMP FILL, default 25 %
        self.assertIn("{ 6, 4, { 0, 25, 50, 65, 80, 100 } },", tune)        # LAMP SWEEP, default 80 %
        for note in ("Soft light lamps add to characters. Not saved.", "How hard a turning lamp's beam sweeps. Not saved."):
            self.assertIn('"' + note + '"', draw)
            self.assertLessEqual(len(note), 60)
        self.assertNotIn("flash_tune", (ROOT / "src/settings.c").read_text(encoding="utf8"))

    def test_alert_lamp_rides_its_node(self):
        """#253 (her a10 alert lamps; OpenCE objects/object_lights.c:1967-1982, Parity's trace): a light on a posed machine's animated node takes position, forward and up from
        that node every tick; the gel then turns with it on the walls, characters take the gel too (LAMP SWEEP), a10's devices and props do not; the flare gets a white core."""
        text = (ROOT / "src/level.c").read_text(encoding="utf8")
        pose = text.split("static __attribute__((noinline)) void lamp_marker_pose(")[1].split("\n}\n")[0]
        self.assertNotIn("pose_device(", pose)                               # the caller poses the machine once for all its lights (Senior's review)
        bind = text.split("static void lamp_ride_bind(void) {")[1].split("\n}\n")[0]
        self.assertIn("if (pl->device < 0 || pl->device >= DEVICE_NAMES || m->beam_emitter || !device_posable(m)) continue;", bind)
        self.assertIn("|| node == 0) continue;", bind)                       # a marker on the root does not ride
        self.assertIn("L->flags |= DYNLIGHT_F_PORT_RIDES | (L->gel >= 0 ? DYNLIGHT_F_PORT_SPIN : 0u);", bind)   # every such light rides; only a gel is a turning pattern (a door's lock light is not)
        # the a10 display lock is gone (her 2026-11-10 lift, docs/EXECUTIVEACTIONS.md 2026-11-10 corrected entry): a10's lamps ride as every map's
        for gone in ("lamp_reaches_display", "LAMP_LOCK_MARGIN", "display_f78", "kept still"):
            self.assertNotIn(gone, text)
        self.assertIn("    lamp_ride_bind();   /* #253: after the load poses */\n}\n", text)
        self.assertIn("anim_mat_mul(&place, &skin[node], &a);", pose)       # the posed node, not the bind pose alone
        for line in ("pose[3] = f.x; pose[4] = f.y; pose[5] = f.z;", "pose[6] = u.x; pose[7] = u.y; pose[8] = u.z;"):
            self.assertIn(line, pose)                                        # the axes too: the light turns
        follow = text.split("static void beam_lights_follow(void) {")[1].split("\n}\n")[0]
        self.assertIn("if (L->flags & DYNLIGHT_F_PORT_RIDES) {", follow)
        # #253 x10 / x20 (her: the alert lamps sweep in play, not in the scenes): a scene that runs the machines follows on its own 30 Hz clock; one without stays still
        self.assertIn("const uint32_t tick = cinema_mode ? (uint32_t)(timer_ms_gettime64() * 30 / 1000) : gameplay.tick;", follow)
        self.assertIn("if ((cinema_mode && !cinema_devices) || beam_follow_tick == tick) return;", follow)
        self.assertIn("const uint32_t ticks = live && !cinema_mode ? gameplay.tick : (uint32_t)(timer_ms_gettime64() * 30 / 1000);", text)   # dyn_frame_update's scene clock, the same one
        self.assertIn("if (!dyn_cluster_visible(dyn_set.cluster[i], NULL)) continue;", follow)          # only what is seen is posed
        self.assertIn("if (posed != j) { pose_device(&models[placements[j].model], &devices.dev[placements[j].device], skin); posed = j; poses++; }", follow)   # once a machine
        self.assertEqual(follow.count("pose_device("), 1)
        self.assertIn("} else if (!beam_marker_world(&placements[j], L->marker, p)) continue;", follow)   # the a30 beam keeps its own path
        # #270 (her b1 boot: the a10 holo column lost its blue foot): only a node the clips move rides; a riding light posed into solid keeps its cluster
        self.assertIn("if (node >= ANIM_MAX_NODES || !(moving >> node & 1u)) { fixed++; continue; }", bind)
        self.assertLess(bind.index("fixed++; continue; }"), bind.index("L->flags |= DYNLIGHT_F_PORT_RIDES"))
        moving = text.split("static uint64_t lamp_moving_nodes(")[1].split("\n}\n")[0]
        self.assertIn("pose_device(m, &d, s ? cur : ref);", moving)
        self.assertIn("if (cl >= 0 || !(L->flags & DYNLIGHT_F_PORT_RIDES)) dyn_set.cluster[i] = (int16_t)cl;", follow)
        self.assertIn("if (++lamp_pose_ticks == LAMP_POSE_TICKS) printf(\"LAMP POSE:", follow)           # the measured cost: one row a load, never per frame
        sweep = text.split("static void lamp_sweep_frame(void) {")[1].split("\n}\n")[0]
        self.assertIn("fl->flags |= DYNLIGHT_F_PORT_SWEPT;", sweep)
        prep = text.split("static void dyn_object_prepare(")[1].split("\n}\n")[0]
        self.assertNotIn("sweep_here", prep)   # every model takes LAMP SWEEP, a10's displays too (her 2026-11-10 lift, docs/EXECUTIVEACTIONS.md 2026-11-10 corrected entry)
        self.assertIn("const int gel_on_model = !DCE_MULTIPLAYER && !cine && (lflags & DYNLIGHT_F_PORT_SPIN) && lamp_sweep_k > 0.0f && d->gel != NULL && !gels++;", prep)   # one gel light a model, none in a match
        self.assertIn("if (!DCE_MULTIPLAYER && (dyn_set.lights[f->light].flags & DYNLIGHT_F_PORT_RIDES) && f->scale_fn == 2 && verts_left > 8", text)   # the white core: the lamp's flare, not a door's lock light
        self.assertIn("d->gel_mix = shz_fminf(lamp_sweep_k, 1.0f);", prep)
        self.assertIn("} else d->gel = NULL;", prep)                         # every other model light: no gel, as OpenCE
        head = (ROOT / "src/dynlight.h").read_text(encoding="utf8")
        self.assertIn("if (l->gel_mix != 1.0f)", head)
        self.assertIn("o->gel_mix = 1.0f;", (ROOT / "src/dynlight.c").read_text(encoding="utf8"))   # the BSP: the gel as it is
        self.assertNotIn("does not turn (CONFIRMED", head)                   # the old note was wrong

    def test_ambient_floor_off_by_default(self):
        """F-AMBIENT-FLOOR: OpenCE has no ambient floor; the world vertices take it only in a compare build (-DAMBIENT_FLOOR_ON=1). CHIEF LIGHT rows in verbose images only."""
        text = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn("#ifndef AMBIENT_FLOOR_ON\n#define AMBIENT_FLOOR_ON 0\n#endif", text)
        self.assertIn("const int floor_on = ambient_floor_active();", text)
        self.assertNotIn("const int floor_on = flash_active();", text)
        row = text.index("static void cine_chief_light_row(")
        self.assertGreater(text.index("#endif", row), row)   # inside the SERIAL_VERBOSE block of cine_chief_row
        self.assertGreater(row, text.rindex("#if SERIAL_VERBOSE", 0, row))

    def test_crosshair_splash_uses_camera_forward_and_authored_range(self):
        text = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn("static void flashlight_aim_update(void)", text)
        self.assertIn("cam[k] + aim_fwd[k] * FLASHLIGHT_SPOT_REACH", text)   # #275: the blob keeps 5 wu
        self.assertIn("flashlight_aim_update();", text)
        self.assertNotIn("FX_TIMED(1, draw_flashlight_aim())", text)   # the yellow impact card is not drawn (user ruling 2026-10-20)


if __name__ == "__main__":
    unittest.main()
