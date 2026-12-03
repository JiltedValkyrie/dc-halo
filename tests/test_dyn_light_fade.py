"""#260 F-DYN-LIGHT-FADE (her GO 2026-11-10; Lead's plan ruling): while the frame's own work runs over budget (FRAME FAR's signal, framefar.h), the placed lamps
fade: each reach x k, the frame's lamps brightest first with the edge one dimmed (DYNLIGHT_FRAME_MAX x k), the lit wall vertices x k; k 1 .. 0.5 (src/dynfade.h).
Exempt: the port's own lights (PORT_HELD) and a first person flashlight ligh; MAX and the cutscenes keep k 1. The controller is host tested in C
(tests/dynfade_test.c). #282 (Lead's ruling 2026-11-11): it runs on FULL (the old MAX, which it skipped before); no wall vertex budget (FULL has no cap)."""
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

    def test_load_grace_496(self):   # #496: no step in the first seconds of a level; dwell_s is the clock, so no field and a zero struct stays a reset one
        self.assertIn("#define DF_LOAD_GRACE_S 8.0f", FADE)
        self.assertIn("d->primed = 1; d->dwell_s = -DF_LOAD_GRACE_S; }", FADE)
        self.assertNotIn("grace", FADE.split("typedef struct {")[1].split("} dynfade_t;")[0].lower())   # no new field: +0 B of state

    def test_bright_rows_496(self):   # the lamp rows: PARITYTEST only (SERIAL_VERBOSE; Lead 2026-12-03: a release image stays QUIET), ms since boot so they line up with the FX rows, same cap as DYNSTEP
        row = body("static void dyn_step_row(const char *stage, float value, float ms) {")
        self.assertIn("#if SERIAL_VERBOSE" + chr(10) + "    if (stage[1] == '1' && stage[3] == 'l') printf(\"BRIGHT lamps", row)
        self.assertLess(row.index("if (*rows >= DYN_STEP_ROWS) return;"), row.index('printf("BRIGHT lamps'))
        self.assertIn('#define BRIGHT_LEVEL_START() printf("BRIGHT level start at', LEVEL)
        self.assertIn("#define BRIGHT_LEVEL_START() ((void)0)", LEVEL)   # a release image: nothing
        self.assertIn("dynfade_reset(&dyn_fade);BRIGHT_LEVEL_START();", LEVEL)

    def test_backoff_496(self):   # Lead 2026-12-03: a cycle backs the step back off to 8 s at most (4 s x 2) and the mark decays after 30 s of unbroken headroom
        self.assertIn("#define DF_BACKOFF 2.0f", FADE)
        self.assertIn("#define DF_BACKOFF_DECAY_S 30.0f", FADE)
        self.assertIn("if (d->back == 2 && d->fast_s >= DF_BACKOFF_DECAY_S) d->back = 0;", FADE)
        self.assertIn("(d->back == 2 ? FF_UP_S * DF_BACKOFF : FF_UP_S)", FADE)

    def test_glide_lands_exact(self):
        self.assertIn("d->cut = d->cut + glide < target ? d->cut + glide : d->cut - glide > target ? d->cut - glide : target;   /* lands on the target exactly */", FADE)   # Gouache: glide, land exact

    def test_fine_frames_unchanged(self):
        apply = body("static void dyn_fade_apply(void) {")
        self.assertIn("if (!dyn_fade_live() || !dyn_frame.count) return;", apply)   # level 0; #282: FULL fades too
        self.assertIn("static inline int dyn_fade_live(void) { return dyn_fade.cut > 0.0f && !cinema_mode && !cinematic_on; }", LEVEL)   # the cutscenes: k 1
        self.assertIn("dynfade_reset(&dyn_fade);", LEVEL)   # a level start: k 1
        for gone in ("dyn_fade_wall", "dyn_world_left", "DYN_WORLD_BUDGET;"):
            self.assertNotIn(gone, LEVEL)   # #282: no wall cap on FULL, so nothing to scale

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
        frame = body("static void dyn_fade_frame(void) {")
        self.assertIn("if (gallery_on || pause_active || cinema_mode || cinematic_on || !frame_profile.last_total) return;", frame)
        self.assertIn('dyn_step_row("S1 lights",', frame)   # one row a step, never a frame
        self.assertLess(LEVEL.index("    dyn_fade_frame();"), LEVEL.index("    frame_far_frame();   /* S1 first"))
        self.assertIn('#include "dynfade.h"', LEVEL)


if __name__ == "__main__":
    unittest.main()
