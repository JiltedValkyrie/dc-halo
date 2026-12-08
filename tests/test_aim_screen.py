"""The biped aiming screen, runtime side (src/aim_screen.h, anim.c anim_aim_find, src/level.c pose_layers; Halo: DCE DEPARTURE for FIREFIGHT, the overlay is OpenCE's units.c :11481-11556).
Piece 2 of her second playtest's item 2 (everyone fires from the hip); piece 3 feeds it from the enemies, the bots and the player's third person body."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8").replace("\r\n", "\n")


def body(signature):
    start = LEVEL.index(signature)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class Host(unittest.TestCase):
    def test_the_cell_and_the_angles_on_the_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc or not (ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include").exists():
            self.skipTest("needs a compiler and third_party/SH4DER-PVR/third_party/sh4zam")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/aim_screen_test.c"),
                            str(ROOT / "src/anim.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("aim_screen_test: ok", out.stdout)


class Wiring(unittest.TestCase):
    def test_the_layer_sits_after_the_ping_overlay_and_before_the_blend(self):
        layers = body("static void pose_layers(const model_t *m, const pose_layers_t *l, anim_mat_t skin[]) {")
        self.assertIn("if (l->aim_on) anim_orient_overlay_grid(set, l->aim_clip, l->aim_frame, l->aim_yaw_fraction, l->aim_pitch_fraction, o);", layers)
        self.assertLess(layers.index("l->overlay_anim"), layers.index("l->aim_on"))     # units.c: the base, the fire overlay, the ping, then the aiming screen (:11358, :11368, :11481)
        self.assertLess(layers.index("l->aim_on"), layers.index("anim_orient_blend"))   # the interpolation against the last state comes after (objects.c:2767)
        typedef = LEVEL[LEVEL.index("typedef struct {\n    int base_anim; float base_t;"):]
        typedef = typedef[:typedef.index("} pose_layers_t;")]
        self.assertTrue(typedef.rstrip().endswith("int16_t aim_frame[4]; float aim_yaw_fraction, aim_pitch_fraction;"))   # at the end: the positional initialisers leave it off

    def test_the_graph_carries_the_row_and_frees_it(self):
        self.assertIn("uint8_t *aim_blob; uint32_t aim_size;", LEVEL)
        self.assertIn("anim_entry(ANIM_AIM_KEY | antr_tag, &size, &offset)", LEVEL)
        self.assertIn("free(graphs[i].aim_blob);", LEVEL)

    def test_the_helper_finds_clips_by_name_and_caches(self):
        helper = body("static int aim_layer(const model_t *m, int idle, int moving, float body_yaw, const float aim[3], pose_layers_t *l) {")
        for needle in ('anim_find_related(&m->graph->set, idle, "aim-still")', 'anim_find_related(&m->graph->set, idle, "aim-move")', "aimscr_angles(body_yaw, aim, &yaw, &pitch);",
                       "aimscr_cell(&e->row, yaw, pitch, &cell)", "aim_cache[", "anim_aim_find(m->graph->aim_blob"):
            self.assertIn(needle, helper, needle)
        # moving falls back to aim-still when the class has no aim-move (OpenCE has the clip or none: units.c:10819-10847)
        self.assertIn("moving && e->moving >= 0 ? e->moving : e->still", helper)

    def test_the_header_is_sh4zam_only(self):
        header = (ROOT / "src/aim_screen.h").read_text(encoding="utf-8")
        self.assertIn("shz_atan2f", header)
        self.assertIn("shz_vec2_magnitude(", header)   # = shz_sqrtf(x*x + y*y), zero-safe (#132 b9)
        self.assertNotIn("atan2f(", header.replace("shz_atan2f(", ""))
        self.assertNotIn("sqrtf(", header.replace("shz_sqrtf(", ""))


if __name__ == "__main__":
    unittest.main()
