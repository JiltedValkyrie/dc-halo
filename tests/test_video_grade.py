"""VIDEO BRIGHTNESS / CONTRAST (video_grade.h, level.c video_grade_draw, menu rows, HALOCFG bytes 361-362): the steps, the layers the grade solves to, the wiring pins.
The host program runs SH4DER-CORE's own sh4der_look_solve on every (brightness, contrast) pair."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(p):
    return (ROOT / p).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


PROGRAM = r"""
#include <stdio.h>
#include <math.h>
#include "sh4der_look.h"
#include "video_grade.h"
static int q8(float v) { return (int)(sh4der_sat_(v) * 255.0f + 0.5f); }
static int blend8(const sh4der_look_layer_t *l, int d) {   /* one layer's PVR blend, 8 bit (level.c video_grade_draw: the INVERT is src INVDESTCOLOR x its colour) */
    const int s = q8(l->rgb[0]), y = l->kind == SH4DER_LOOK_MULTIPLY ? s * d / 255 : l->kind == SH4DER_LOOK_BOOST ? d + d * s / 255 : l->kind == SH4DER_LOOK_ADD ? d + s : s * (255 - d) / 255;
    return y > 255 ? 255 : y;
}
int main(void) {
    int worst_layers = 0, bright_only_max = 0, contrast_low_max = 0, contrast_high_max = 0;
    for (int b = -10; b <= 10; b++)
        for (int c = -10; c <= 10; c++) {
            const sh4der_look_grade_t g = { { 1, 1, 1 }, { 0, 0, 0 }, video_grade_contrast(c), video_grade_exposure(b) };
            sh4der_look_layer_t l[SH4DER_LOOK_LAYERS];
            const int n = (b || c) ? sh4der_look_solve(&g, l) : 0;
            if (n > worst_layers) worst_layers = n;
            if (c == 0 && n > bright_only_max) bright_only_max = n;
            if (b == 0 && c < 0 && n > contrast_low_max) contrast_low_max = n;
            if (b == 0 && c > 0 && n > contrast_high_max) contrast_high_max = n;
            if (!b && !c && n) { printf("NEUTRAL_DRAWS\n"); return 1; }
            /* the layers as the blender applies them against clamp(A x + B), A = exposure x contrast, B = (1 - contrast) / 2 */
            for (int k = 0; k <= 4; k++) {
                const float x = 0.25f * (float)k, a = g.exposure * g.contrast, bb = 0.5f * (1.0f - g.contrast);
                float want = a * x + bb; want = want < 0 ? 0 : want > 1 ? 1 : want;
                float y = x;
                for (int i = 0; i < n; i++) y = sh4der_look_apply_(&l[i], 0, y);
                if (fabsf(y - want) > 0.004f) { printf("MISMATCH b %d c %d x %.2f got %.4f want %.4f\n", b, c, x, y, want); return 1; }
            }
        }
    printf("%d %d %d %d\n", worst_layers, bright_only_max, contrast_low_max, contrast_high_max);
    printf("%d %d %d %d %d\n", video_grade_shown(-10), video_grade_shown(0), video_grade_shown(10), video_grade_shown(-99), video_grade_shown(99));
    printf("%.2f %.2f %.2f %.2f\n", video_grade_exposure(-10), video_grade_exposure(10), video_grade_contrast(-10), video_grade_contrast(10));
    { const sh4der_look_grade_t g = { { 1, 1, 1 }, { 0, 0, 0 }, video_grade_contrast(VIDEO_GRADE_CONTRAST_DEFAULT), video_grade_exposure(VIDEO_GRADE_BRIGHTNESS_DEFAULT) };
      sh4der_look_layer_t l[SH4DER_LOOK_LAYERS];
      const int solved = sh4der_look_solve(&g, l);
      printf("%d %d %d %d\n", video_grade_shown(VIDEO_GRADE_BRIGHTNESS_DEFAULT), video_grade_shown(VIDEO_GRADE_CONTRAST_DEFAULT), solved, video_grade_fold(l, solved)); }
    /* video_grade_fold, 8 bit as the blender: the folded layers give the same byte as the solved ones, every pair, every input */
    for (int b = -10; b <= 10; b++)
        for (int c = -10; c <= 10; c++) {
            const sh4der_look_grade_t g = { { 1, 1, 1 }, { 0, 0, 0 }, video_grade_contrast(c), video_grade_exposure(b) };
            sh4der_look_layer_t l[SH4DER_LOOK_LAYERS], f[SH4DER_LOOK_LAYERS];
            const int n = (b || c) ? sh4der_look_solve(&g, l) : 0;
            for (int i = 0; i < n; i++) f[i] = l[i];
            const int m = video_grade_fold(f, n);
            for (int x = 0; x < 256; x++) {
                int y = x, z = x;
                for (int i = 0; i < n; i++) y = blend8(&l[i], y);
                for (int i = 0; i < m; i++) z = blend8(&f[i], z);
                if (y != z) { printf("FOLD b %d c %d x %d: %d != %d\n", b, c, x, y, z); return 1; }
            }
        }
    return 0;
}
"""


class Steps(unittest.TestCase):
    def test_layers_and_values(self):
        gcc = shutil.which("gcc") or shutil.which("cc")
        if not gcc:
            self.skipTest("no host C compiler")
        inc = [ROOT / "third_party" / "sh4der-core" / "include", ROOT / "third_party" / "sh4zam" / "include", ROOT / "third_party" / "sh4dow-dc" / "include", ROOT / "src"]
        if not (inc[0] / "sh4der_look.h").is_file() or not (inc[1] / "sh4zam").is_dir():
            self.skipTest("sh4der-core / sh4zam headers not in this tree")
        with tempfile.TemporaryDirectory() as tmp:
            c, exe = Path(tmp) / "t.c", Path(tmp) / "t.exe"
            c.write_text(PROGRAM, encoding="utf-8")
            env = dict(os.environ, PATH=str(Path(gcc).parent) + os.pathsep + os.environ.get("PATH", ""))   # MinGW: cc1 and its DLLs sit beside gcc
            built = subprocess.run([gcc, "-std=gnu11", "-O1", "-Wall"] + ["-I" + str(i) for i in inc if i.is_dir()] + ["-o", str(exe), str(c), "-lm"], capture_output=True, text=True, env=env)
            self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
            out = subprocess.run([str(exe)], capture_output=True, text=True, env=env)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        lines = out.stdout.split("\n")
        worst, bright, low, high = (int(v) for v in lines[0].split())
        self.assertEqual(bright, 1)           # BRIGHTNESS alone: ONE quad either way (MULTIPLY below 50, BOOST above)
        self.assertLessEqual(low, 2)          # CONTRAST below 50: MULTIPLY + ADD
        self.assertLessEqual(high, 5)         # CONTRAST above 50: the subtract (3) + BOOST, 5 at most with brightness
        self.assertLessEqual(worst, 6)        # SH4DER_LOOK_LAYERS
        self.assertEqual(lines[1], "0 50 100 0 100")   # 0 .. 100, 50 = normal, a step past the range clamps
        self.assertEqual(lines[2], "0.60 1.40 0.70 1.30")
        self.assertEqual(lines[3], "50 60 4 4")   # her defaults 2026-11-13: 50 / 60 (were 30 / 70, 4 solved, 3 drawn), solved to 4 layers, none folds: 4 drawn (the cost in the tracker row)


class Wiring(unittest.TestCase):
    def test_draw(self):
        lv = read("src/level.c")
        body = lv[lv.index("static void video_grade_draw(void)"):lv.index("static void video_grade_draw(void)") + 3400]
        self.assertIn("if (!brightness && !contrast) return;", body)        # neutral: nothing drawn, byte-identical
        self.assertIn("const int n = video_grade_fold(layer, sh4der_look_solve(&grade, layer));", body)   # one quad less, byte-identical
        self.assertIn("GRADE_Z + 0.1f * (float)i", body)
        self.assertIn("pvr_vertex_t *d = pvr_dr_target();", body)           # KOS direct render, the header stays pvr_prim
        self.assertIn("pvr_dr_commit(d);", body)
        self.assertNotIn("pvr_prim(&v", body)                    # rising z keeps the auto sort's order
        self.assertIn("verts_left <= 8u + 4u * (uint32_t)n", body)          # the vertex budget gate
        self.assertGreater(lv.index("video_grade_draw();   /* VIDEO BRIGHTNESS"), lv.index("sh4der_fx_hook();   /* #303"))   # over the effects
        self.assertLess(lv.index("video_grade_draw();   /* VIDEO BRIGHTNESS"), lv.index("#if SHADERS_TEST", lv.index("video_grade_draw();   /* VIDEO BRIGHTNESS")) + 1)
        self.assertLess(lv.index("#define GRADE_Z 448.0f"), lv.index("static void video_grade_draw(void)"))

    def test_menu_and_save(self):
        menu, draw, st, sh, mh = read("src/menu.c"), read("src/menu_draw.c"), read("src/settings.c"), read("src/settings.h"), read("src/menu.h")
        self.assertIn("{ VROW_CAMPAIGN_FOV, VROW_BRIGHTNESS, VROW_CONTRAST },", menu)                  # CAMERA, the tab after DISPLAY: the match ELF's table (#307)
        self.assertIn("{ VROW_CAMPAIGN_FOV, VROW_BRIGHTNESS, VROW_CONTRAST PVR_FX_CAMERA_ROWS, VROW_EYE_ADAPT },", menu)   # the campaign ELF's (her spec 2026-11-12: + VIGNETTE, GRAIN, EYE ADAPT)
        self.assertNotIn("VROW_CAMPAIGN_FOV, VROW_HUD_MARGIN", menu)                                   # FIELD OF VIEW left DISPLAY
        self.assertNotIn("VROW_WEAPON_SHAKE, VROW_BRIGHTNESS", menu)                                   # and EFFECTS has no grade rows
        self.assertNotIn("VROW_EYE_ADAPT, VROW_BRIGHTNESS", menu)
        self.assertIn("VIDEO_TAB_DISPLAY, VIDEO_TAB_CAMERA, VIDEO_TAB_DISTANCE,", mh)
        self.assertIn('{ "DISPLAY", "CAMERA", "DISTANCE", "OBJECTS",', draw)
        self.assertIn("video_grade_clamp(m->video.grade_brightness)", menu)                            # menu_sanitize
        self.assertIn("m->video.grade_brightness = VIDEO_GRADE_BRIGHTNESS_DEFAULT; m->video.grade_contrast = VIDEO_GRADE_CONTRAST_DEFAULT;", menu)   # menu_init / RESTORE DEFAULTS: 50 / 60
        self.assertIn("pending.grade_brightness = VIDEO_GRADE_BRIGHTNESS_DEFAULT; pending.grade_contrast = VIDEO_GRADE_CONTRAST_DEFAULT;", menu)   # RESTORE ALL DEFAULTS
        self.assertNotIn("grade_contrast = 0;", menu)
        self.assertIn("VIDEO_GRADE_RANGE) : VIDEO_GRADE_BRIGHTNESS_DEFAULT;", st)   # a short save: the default
        self.assertIn("VIDEO_GRADE_RANGE) : VIDEO_GRADE_CONTRAST_DEFAULT;", st)
        self.assertIn('*label = "BRIGHTNESS"; *note = "How light the picture is, 0 to 100. 50 adds nothing.";', draw)
        self.assertIn('*label = "CONTRAST"; *note = "How far light and dark are apart, 0 to 100. 50 adds nothing.";', draw)
        self.assertIn("#define SETTINGS_SIZE_GRADE 361", sh)
        self.assertIn("out[SETTINGS_SIZE_GRADE] = (uint8_t)(video_grade_clamp(m->video.grade_brightness) + VIDEO_GRADE_RANGE);", st)
        self.assertIn("int8_t grade_brightness, grade_contrast;", mh)
        # no preset or CUSTOM check reads it
        presets = menu[menu.index("static int video_preset_match") if "static int video_preset_match" in menu else 0:][:6000]
        self.assertNotIn("grade_", presets)

    def test_note_rule(self):
        draw = read("src/menu_draw.c")
        for note in re.findall(r'\*note = "([^"]*)"', draw[draw.index("case VROW_BRIGHTNESS:"):draw.index("case VROW_BRIGHTNESS:") + 600]):
            self.assertLessEqual(len(note), 60)   # menu notes: about 60 characters, 100 at most


if __name__ == "__main__":
    unittest.main()
