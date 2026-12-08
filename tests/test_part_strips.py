"""F-PART-STRIPS-LOCALS (her standing perf order 2026-11-15): level.c part_strips_fast is draw_part's triangle loop with its strip state in locals. The host harness compiles the REAL
function text from level.c and compares its stream (vertices, flags, clip_emit calls, the budget, the counters) with the generic loop's on random parts; a mutant must be caught.
Wiring pins: the fast path is taken only when no receiver switch, bump pass, detail layer, code rain or WORLD SERIES vertex is in play; the generic loop stays for those."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
SOURCE = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace(chr(13) + chr(10), chr(10))
FLAGS = ["-std=gnu17", "-O2", "-Wall", "-Wextra", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I" + str(ROOT / "third_party/SH4DER-PVR/include")]
SW = [str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_complex_sw.c")]


def slice_text():
    at = SOURCE.index("static inline __attribute__((always_inline)) uint32_t part_strip_send(")
    end = SOURCE.index("/* #378 MATCAP CACHE (Lead GO 2026-11-15, no look change)")
    return SOURCE[at:end]


def back_facing_text():
    return re.search(r"^static inline int back_facing\(.*?^\}", SOURCE, re.S | re.M).group()


class Harness(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        (Path(cls.dir.name) / "level_slice.h").write_text(slice_text())
        (Path(cls.dir.name) / "level_back.h").write_text(back_facing_text())
        cls.exe = Path(cls.dir.name) / "t.exe"
        if CC:
            subprocess.run([CC, *FLAGS, "-I" + cls.dir.name, str(ROOT / "tests/part_strips_test.c"), *SW, "-lm", "-o", str(cls.exe)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    @unittest.skipUnless(CC, "host compiler unavailable")
    def test_the_stream_is_the_generic_loops(self):
        run = subprocess.run([str(self.exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("bad 0", run.stdout)

    @unittest.skipUnless(CC, "host compiler unavailable")
    def test_a_wrong_flag_is_caught(self):
        run = subprocess.run([str(self.exe), "mutate"], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, "the mutant must change the stream: " + run.stdout + run.stderr)


class Wiring(unittest.TestCase):
    def test_taken_only_without_special_state(self):
        part = SOURCE[SOURCE.index("static __attribute__((noinline)) void draw_part("):]
        part = part[:part.index("TRP_END(vertex_count);")]
        self.assertIn("if (!detail_mode && !clear_head && !bump_pass_on && !rain && !ta_mod2)\n        part_strips_fast(idx, index_count, vertex_count, cull, reject);", part)
        self.assertIn("    else\n    for (uint32_t i = 0; i + 2 < index_count && verts_left > 6; i += 3) {", part)   # the generic loop is every other case
        self.assertIn("if (bump_pass_on) {", part)
        self.assertIn("if (clear_head) {", part)

    def test_hot_tag_directly_above_and_no_global_strip_state_inside(self):
        self.assertIn("LEVEL_HOT\nstatic __attribute__((noinline)) void part_strips_fast(", SOURCE)
        fn = SOURCE[SOURCE.index("static __attribute__((noinline)) void part_strips_fast("):]
        fn = fn[:fn.index("\n}\n")]
        for name in ("mstrip_put(", "mstrip_close(", "mstrip_send(", "frame_vertices++", "frame_triangles++", "verts_left -", "verts_left >"):
            self.assertNotIn(name, fn)   # the state is local; the globals are written once at the end and around clip_emit
        self.assertIn("ksma_sqsend_end(sq);   /* clip_emit -> emit sends through KallistiOS's pvr_dr_addr and the global state */\n            verts_left = vl;", fn)
        self.assertIn("vl = verts_left;\n            sq = ksma_sqsend_begin();", fn)   # the store queue address goes back to KallistiOS round clip_emit
        self.assertIn("ksma_sqsend_end(sq);\n    verts_left = vl;", fn)
        self.assertNotIn("pvr_dr_target", fn)
        self.assertIn("mstrip_open = 0;", fn)


if __name__ == "__main__":
    unittest.main()
