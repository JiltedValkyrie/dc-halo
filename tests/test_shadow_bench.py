"""The DREAMCAST MAGIC shadow bench (make SHADOW_BENCH=1): off by default, the production shadow functions only, the phases she asked for."""
import re
import unittest

from test_depth_cues import ROOT, LEVEL, build_and_run, function


class CostModel(unittest.TestCase):
    def test_footprints(self):
        self.assertIn("shadow_bench_test: ok", build_and_run("shadow_bench_test.c", ["shadow.c"]))


class Bench(unittest.TestCase):
    def test_compiled_out_by_default(self):
        self.assertIn("#ifndef SHADOW_BENCH\n#define SHADOW_BENCH 0", LEVEL)
        body = LEVEL[LEVEL.index("#if SHADOW_BENCH\n#define SB_PHASES"):]
        body = body[:body.index("\n#endif\n")]
        self.assertIn("static void sb_draw(void)", body)   # the whole bench sits inside the #if
        for hook in ("sb_frame_begin();", "sb_draw();", "sb_frame_end();"):
            i = LEVEL.index(hook, LEVEL.index("static void gallery_frame("))
            self.assertEqual(LEVEL.rfind("#if SHADOW_BENCH", 0, i), LEVEL.rfind("#if", 0, i), hook)   # each hook is guarded
        make = (ROOT / "Makefile").read_text(encoding="utf-8")
        self.assertIn("SHADOW_BENCH ?= 0", make)
        self.assertIn("build/level.o: $(BENCH_STAMP)", make)   # a flag change rebuilds level.o
        self.assertIn("build/level.o: EXTRA_CFLAGS += -DSHADOW_BENCH=$(SHADOW_BENCH)", make)

    def test_production_functions_only(self):
        body = LEVEL[LEVEL.index("static void sb_draw(void) {"):]
        body = body[:body.index("\n}\n")]
        for f in ("shadow_ray(", "gallery_ground_trace(", "shadow_intensity(", "shadow_colour(", "shadow_quad(", "shadow_foot_quad(",
                  "shadow_send_quad(", "pvr_prim(&shadow_hdr", "pvr_prim(&shadow_foot_hdr", "shadow_tex_ready()"):
            self.assertIn(f, body)
        self.assertNotIn("ta_vertex(", body)      # no private vertex writer
        self.assertIn("verts_left > 12", body)    # the production vertex reserve still applies

    def test_phases(self):
        table = re.search(r"sb_phase\[SB_PHASES\] = \{(.*?)\n\};", LEVEL, re.S).group(1)
        rows = re.findall(r"\{ (\d+), (\d), (\d), \"([^\"]+)\"", table)
        got = {(int(n) * (2 if int(c) else 1), "C" if int(c) else "B", int(m)) for n, c, m, _ in rows if int(n)}
        self.assertEqual(got, {(16, "B", 0), (32, "C", 0), (100, "B", 0), (200, "C", 0), (16, "B", 1), (32, "C", 1), (100, "B", 1), (200, "C", 1)})
        self.assertEqual(sum(1 for n, *_ in rows if n == "0"), 2)   # a baseline with no bench casters, still and moving
        self.assertIn("pvr_get_stats(&st)", function("sb_draw"))


if __name__ == "__main__":
    unittest.main()
