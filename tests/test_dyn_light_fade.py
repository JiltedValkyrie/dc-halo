"""#260 F-DYN-LIGHT-FADE (her GO 2026-11-10; Lead's plan ruling): while the frame's own work runs over budget (FRAME FAR's signal, framefar.h), the placed lamps
fade: each reach x k, the frame's lamps brightest first with the edge one dimmed (DYNLIGHT_FRAME_MAX x k), the lit wall vertices x k; k 1 .. 0.5 (src/dynfade.h).
Exempt: the port's own lights (PORT_HELD) and a first person flashlight ligh; MAX and the cutscenes keep k 1. The controller is host tested in C
(tests/dynfade_test.c); the rest are source pins."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
FADE = (ROOT / "src" / "dynfade.h").read_text(encoding="utf-8").replace("\r\n", "\n")


def body(sig):
    start = LEVEL.index(sig)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class DynFadeTests(unittest.TestCase):
    def test_c_controller(self):
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("no gcc")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "dynfade_test.exe"
            build = subprocess.run([cc, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"), str(ROOT / "tests/dynfade_test.c"), "-lm", "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("dynfade_test: ok", run.stdout)

    def test_numbers(self):
        self.assertIn("#define DF_K_MIN 0.5f", FADE)   # Lead 2026-11-10: 8 lamps, half reach, 750 wall vertices
        self.assertIn("#define DF_LEVELS 10u", FADE)
        self.assertIn('#include "framefar.h"', FADE)   # the same signal: FF_SLOW_MS, FF_BUDGET_MS, FF_MARGIN_MS, FF_UP_S
        self.assertIn("if (d->ema_ms > FF_SLOW_MS)", FADE)
        self.assertIn("else if (FF_BUDGET_MS - d->ema_ms > FF_MARGIN_MS)", FADE)

    def test_fine_frames_unchanged(self):
        apply = body("static void dyn_fade_apply(void) {")
        self.assertIn("if (!dyn_fade_live() || object_lighting_mode == VIDEO_LIGHTING_LIGHTS_FULL || !dyn_frame.count) return;", apply)   # level 0, MAX
        self.assertIn("static inline int dyn_fade_live(void) { return dyn_fade.cut > 0.0f && !cinema_mode && !cinematic_on; }", LEVEL)   # the cutscenes: k 1 and the full wall budget
        self.assertIn("d->cut = d->cut + glide < target ? d->cut + glide : d->cut - glide > target ? d->cut - glide : target;   /* lands on the target exactly */", FADE)   # Gouache: glide, land exact
        self.assertIn("static uint32_t dyn_fade_wall = DYN_WORLD_BUDGET;", LEVEL)
        self.assertIn("dynfade_reset(&dyn_fade);dyn_fade_wall=DYN_WORLD_BUDGET;", LEVEL)   # a level start: k 1

    def test_exempt_and_brightest_first(self):
        apply = body("static void dyn_fade_apply(void) {")
        self.assertIn("if (l->flags & (DYNLIGHT_F_PORT_HELD | DYNLIGHT_F_FP_FLASHLIGHT)) { exempt++; continue; }", apply)   # swords, headlights, actor flashlights, muzzle lights
        self.assertIn("const float v = l->brightness * shz_fmaxf(a, 0.0f);", apply)   # OpenCE's intensity at the camera
        self.assertIn("while (at > 0 && key[at - 1] < v)", apply)
        self.assertIn("const float cap = (float)DYNLIGHT_FRAME_MAX * k - (float)exempt;", apply)
        self.assertIn("l->radius *= k;", apply)
        self.assertIn("l->inv_r2 *= inv_k2;", apply)

    def test_wiring(self):
        finish = body("static void dyn_frame_finish(void) {")
        self.assertLess(finish.index("muzzle_lights_push();"), finish.index("dyn_fade_apply();"))   # after every push
        self.assertLess(finish.index("dyn_fade_apply();"), finish.index("dyn_lights_on = live && dyn_frame.count > 0;"))
        self.assertIn("dyn_world_left = object_lighting_mode == VIDEO_LIGHTING_LIGHTS_FULL ? UINT32_MAX : dyn_fade_live() ? dyn_fade_wall : DYN_WORLD_BUDGET;", finish)
        frame = body("static void dyn_fade_frame(void) {")
        self.assertIn("if (map_current() == MAP_A10 || gallery_on || pause_active || cinema_mode || cinematic_on || !frame_profile.last_total) return;", frame)   # F78 / F82 FROZEN: a10 never fades
        self.assertIn('dyn_step_row("S1 lights",', frame)   # one row a step, never a frame
        self.assertLess(LEVEL.index("    dyn_fade_frame();"), LEVEL.index("    frame_far_frame();   /* S1 first"))


if __name__ == "__main__":
    unittest.main()
