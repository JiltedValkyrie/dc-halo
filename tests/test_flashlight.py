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
                            "-I", str(ROOT / "third_party/sh4zam/include"), str(ROOT / "tests/flashlight_test.c"),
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
        self.assertIn("#define FLASHLIGHT_STRENGTH 0.425f", head)
        self.assertIn("#define FLASHLIGHT_TINT_G 0.96f", head)
        self.assertIn("#define FLASHLIGHT_TINT_B 0.88f", head)
        text = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertEqual(text.count("flashlight_add(f, &r, &g, &b);"), 4)
        self.assertEqual(text.count("flashlight_term(&flash, p.x, p.y, p.z)"), 4)
        self.assertNotIn("r += f; g += f; b += f;", text)

    def test_tuning_rows_are_dev_only_and_never_saved(self):
        """F-FLASH-TUNE (her order 2026-11-10): the DEBUG > RENDER flashlight rows. Defaults = the release look, no save byte, the campaign's dev images only."""
        tune = (ROOT / "src/flashlight_tune.h").read_text(encoding="utf8")
        self.assertIn("{ 10, 4, { 6, 8, 10, 12, 14, 16, 18, 20, 24, 28 } },", tune)   # default 14 degrees (SPOT A)
        self.assertIn("{ 11, 5, { 16, 18, 20, 22, 26, 30, 35, 40, 45, 50, 60 } },", tune)   # default 30 degrees
        self.assertIn("{ 20, 45, 6, FLT_ANY, FLT_ANY }, { 14, 30, 5, FLT_ANY, FLT_ANY }, { 14, 22, 6, 150, 200 }, { 10, 22, 4, FLT_ANY, FLT_ANY } };", tune)
        self.assertIn("enum { FLT_BEAM_XBOX, FLT_BEAM_SPOT_A, FLT_BEAM_SPOT_C, FLT_BEAM_SPOT_B, FLT_BEAMS };", tune)   # SPOT C a choice; SPOT A the default (step 0)
        head = (ROOT / "src/flashlight.h").read_text(encoding="utf8")
        for line in ("#define FLASHLIGHT_RADIUS 5.0f", "#define FLASHLIGHT_COS2_OUTER 0.75f", "#define FLASHLIGHT_COS2_INNER 0.941474f"):
            self.assertIn(line, head)   # SPOT A is the release look (her pick 2026-11-10)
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

    def test_three_lighting_modes(self):
        """F-LIGHT-MODES (her rulings 2026-11-10): ROOM, LAMPS, ROOM + LAMPS, MAX in the menu; the stored numbers keep their meaning (LAMPS is the new 4), FIXED SUN maps to ROOM;
        the lamp fill and the alert sweep run at the lamp modes only, and their two rows are session only."""
        head = (ROOT / "src/menu.h").read_text(encoding="utf8")
        for line in ("#define VIDEO_LIGHTING_LIGHTMAP 1", "#define VIDEO_LIGHTING_LIGHTS 2", "#define VIDEO_LIGHTING_LAMPS 4", "#define VIDEO_LIGHTING_LIGHTS_FULL 3", "#define VIDEO_LIGHTING_COUNT 5", "#define VIDEO_LIGHTING_MENU 4"):
            self.assertIn(line, head)
        menu = (ROOT / "src/menu.c").read_text(encoding="utf8")
        self.assertIn("const int video_lighting_order[VIDEO_LIGHTING_MENU] = { VIDEO_LIGHTING_LIGHTMAP, VIDEO_LIGHTING_LAMPS, VIDEO_LIGHTING_LIGHTS, VIDEO_LIGHTING_LIGHTS_FULL };", menu)
        self.assertIn("{ VIDEO_LIGHTING_LIGHTMAP, VIDEO_LIGHTING_LIGHTMAP, VIDEO_LIGHTING_LIGHTS, VIDEO_LIGHTING_LIGHTS_FULL, VIDEO_LIGHTING_LAMPS };", menu)
        presets = menu.split("const video_preset_t video_presets[VIDEO_PRESETS] = {")[1].split("};")[0]
        self.assertNotIn("VIDEO_LIGHTING_LIGHTS_FULL", presets)   # no preset picks MAX: by hand only
        self.assertNotIn("VIDEO_LIGHTING_SIMPLE", presets)
        draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf8")
        self.assertIn('static const char *const lighting[VIDEO_LIGHTING_MENU] = { "< ROOM >", "< LAMPS >", "< ROOM + LAMPS >", "< MAX >" };', draw)
        for note in ("Characters take the light of the place they stand in.", "Only gunfire, blasts and nearby lights fall on characters.", "The light of the place, plus gunfire, blasts and nearby lights.", "Lamps also light every wall they reach. Uses more CPU."):
            self.assertIn('"' + note + '"', draw)   # Gouache's words
        for gone in ("FIXED SUN", "ROOM + ALL LAMPS", "ROOM LIGHT >"):
            self.assertNotIn(gone, draw)
        text = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn("dyn_world_left = object_lighting_mode == VIDEO_LIGHTING_LIGHTS_FULL ? UINT32_MAX : DYN_WORLD_BUDGET;", text)   # MAX alone is uncapped: ==, LAMPS is the value above it
        self.assertIn("static int obj_lamps_only(void) { return object_lighting_mode == VIDEO_LIGHTING_LAMPS; }", text)
        self.assertEqual(text.count("lamps_only_base(&"), 3)   # the two lighting queries of a placement and the first person gun
        self.assertIn("if (object_lighting_mode >= VIDEO_LIGHTING_LIGHTS) return;   /* LAMPS, ROOM + LAMPS, MAX:", text)   # no fill cached in the placement's lighting (it froze at the query frame)
        self.assertIn("float rgb[3] = { dyn_obj_fill[0], dyn_obj_fill[1], dyn_obj_fill[2] };", text)   # per draw: the fill follows the lamp
        self.assertIn("dyn_obj_fill[0] = dyn_obj_fill[1] = dyn_obj_fill[2] = 0.0f;", text)
        self.assertIn("lamp_fill_k > 0.0f && (map_current() != MAP_A10 || m->character || m->chief)) {", text)   # a10: characters only, the frozen F78 / F82 displays take no fill
        self.assertIn("if (object_lighting_mode >= VIDEO_LIGHTING_LIGHTS) lamp_fill_object(cam, 0.25f, &fp_lit);", text)   # the first person gun: rebuilt every frame
        self.assertIn("return 0;   /* a value the menu does not list", menu)
        self.assertIn("if (object_lighting_mode >= VIDEO_LIGHTING_LIGHTS) lamp_sweep_frame();", text)
        self.assertIn("static float lamp_fill_k = 0.25f, lamp_sweep_k = 0.80f;", text)
        self.assertIn("if (!(fl->flags & DYNLIGHT_F_PORT_SPIN) || fl->fscale != 0.0f) continue;", text)   # only a turning gel light without a cone of its own
        tune = (ROOT / "src/flashlight_tune.h").read_text(encoding="utf8")
        self.assertIn("{ 7, 2, { 0, 10, 25, 50, 75, 100, 150 } },", tune)   # LAMP FILL, default 25 %
        self.assertIn("{ 6, 4, { 0, 25, 50, 65, 80, 100 } },", tune)        # LAMP SWEEP, default 80 %
        for note in ("Soft light lamps add to characters. Not saved.", "How hard a turning lamp's beam sweeps. Not saved."):
            self.assertIn('"' + note + '"', draw)
            self.assertLessEqual(len(note), 60)
        self.assertNotIn("flash_tune", (ROOT / "src/settings.c").read_text(encoding="utf8"))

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
        self.assertIn("cam[k] + aim_fwd[k] * FLASHLIGHT_RADIUS", text)
        self.assertIn("flashlight_aim_update();", text)
        self.assertNotIn("FX_TIMED(1, draw_flashlight_aim())", text)   # the yellow impact card is not drawn (user ruling 2026-10-20)


if __name__ == "__main__":
    unittest.main()
