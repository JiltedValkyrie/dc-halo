"""F-BSP-OUTCODE-CLASS (her standing perf order 2026-11-15): level.c xform_positions asks xf_classify (bsp_xform.h) for the chunk's box class and runs the direct loop with
outcode 0 (class 0), the four side planes (class 1) or the full outcode_k (class 2). The host harness compiles the REAL loop text from level.c against random chunks, views and
frustums and compares every stored outcode with the full test; a mutant with a too small box must be caught. The wiring pins: the hardware-proven loop shape stays, xfp_loop stays off."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
SOURCE = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace(chr(13) + chr(10), chr(10))
FLAGS = ["-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/kosmaths/include"), "-I" + str(ROOT / "third_party/SH4DER-PVR/include"), ]
SW = [str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_complex_sw.c")]


def slice_text():
    at = SOURCE.index("static xf_planes_t xform_planes;")
    end = SOURCE.index("static inline __attribute__((always_inline)) void xform_chunk(")
    return SOURCE[at:end]


class Harness(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        (Path(cls.dir.name) / "level_slice.h").write_text(slice_text())
        cls.exe = Path(cls.dir.name) / "t.exe"
        if CC:
            subprocess.run([CC, *FLAGS, "-I" + cls.dir.name, str(ROOT / "tests/bsp_outcode_class_test.c"), *SW, "-lm", "-o", str(cls.exe)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    @unittest.skipUnless(CC, "host compiler unavailable")
    def test_every_outcode_is_the_full_tests(self):
        run = subprocess.run([str(self.exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("bad 0 any_bad 0", run.stdout)

    @unittest.skipUnless(CC, "host compiler unavailable")
    def test_a_too_small_box_is_caught(self):
        run = subprocess.run([str(self.exe), "mutate"], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, "the mutant must produce a wrong outcode: " + run.stdout + run.stderr)


class Wiring(unittest.TestCase):
    def test_classes_gate_and_loop_shape(self):
        s = slice_text()
        self.assertIn("xf_planes_get(&xform_planes, view_mat.elem, kx, ky, gkx, gky, nz, fz);", s)
        self.assertIn("cls = xf_classify(&xform_planes, c->lo, c->hi);", s)
        self.assertIn("if (c->vertex_count >= XFORM_CLASS_MIN && fz <= XFORM_CLASS_FAR) {", s)
        self.assertIn("const uint8_t oc = cls == 0 ? 0 : cls == 1 ? outcode_sides(p.x, p.y, p.z, kx, ky) : outcode_k(p.x, p.y, p.z, kx, ky, gkx, gky, nz, fz);", s)
        for piece in ("shz_xmtrx_load_3x4(&view_mat);", "if (i + 2 < c->vertex_count) SHZ_PREFETCH(&src[i + 2]);", "XF_LINE_PARTIAL(o);", "shz_xmtrx_transform_point3(shz_vec3_init(src[i].x, src[i].y, src[i].z))"):
            self.assertIn(piece, s)   # the hardware-proven direct transform (2026-10-23 containment) is the loop that stays
        # KOSMOS Maths ksma_xform_vertex32 (lord-sh4zam, bit-identical to the loop above; the host harness runs its software form over the same random chunks): the call, its 32 byte record assert and the switch back
        self.assertIn("#if XF_MOVCA_PARTIAL && XFORM_DCE", s)
        self.assertIn("return ksma_xform_vertex32(xf, xf_out, &src->x, c->vertex_count, cls, &clip);", s)
        self.assertIn("_Static_assert(sizeof(bsp_vertex) == 32 && XF_STRIDE == 8", s)
        self.assertIn("#include <ksma_xform.h>", SOURCE)
        self.assertIn("-I$(KOSMATHS)/include", (ROOT / "Makefile").read_text(encoding="utf-8"))
        self.assertNotIn("xfp_loop(", SOURCE)   # the batch loop that cost 286 ms on the console stays out of level.c

    def test_the_far_guard_and_fipr_off(self):
        self.assertIn("#define XFORM_CLASS_FAR 1000.0f", SOURCE)
        fipr = (ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include/sh4zam/inline/sh4/shz_scalar_sh4.inl.h").read_text(encoding="utf-8", errors="replace")
        self.assertRegex(fipr, r"(?m)^//#define SHZ_SH4_DOT_FIPR")   # bsp_xform.h's plane dots need the plain fmac sums


if __name__ == "__main__":
    unittest.main()
