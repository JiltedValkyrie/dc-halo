"""skin_chunk (src/level.c): a skinned part's positions from KOSMOS Maths' ksma_skin_blend2, 32 vertices at a time (tracker F-SKIN-KSMA).

  HostProperty  tests/skin_chunk_test.c, plain and -ffast-math, built with the record stride and skin word byte that part_vertices reads (so a new record
                layout moves the test with it): the vertex records read by ksma_skin_blend2 against the inline two-node blend it replaced. A vertex on one
                node gives the same bits, a blended one stays within the rounding of its two images; node indices past the model and weights on both sides
                of the 0.999 cut are all generated.
  Wiring        the kernel's stride and skin word are the ones part_vertices and draw_part's generic loop read, and its bones are draw_ctx.row; the base pass
                (part_vertices) and the generic loop (the detail, self-illumination and fog passes, drawn GEQUAL on the base pass's pixels) both take their
                skinned positions from skin_chunk, so the two passes give the same bits; neither keeps the old inline blend."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
SH4ZAM = ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"
KOSMATHS = ROOT / "third_party/SH4DER-PVR/third_party/kosmaths/include"
NO_WINDOW = 0x08000000 if os.name == "nt" else 0


def function(name):
    return re.search(r"^static [^\n]*\b" + name + r"\(.*?^\}", LEVEL, re.S | re.M).group()


def part_vertices():
    start = LEVEL.index("static inline __attribute__((always_inline)) void part_vertices(")
    return LEVEL[start:LEVEL.index("\n}\n", start)]


def record():
    """(stride, skin word byte) as part_vertices reads the vertex record: vb = src + i * stride, node 0 at vb[word]."""
    body = part_vertices()
    stride = int(re.search(r"const uint8_t \*vb = src \+ i \* (\d+);", body).group(1))
    word = int(re.search(r"n0 = vb\[(\d+)\];", body).group(1))
    return stride, word


class HostProperty(unittest.TestCase):
    @unittest.skipUnless(CC and (KOSMATHS / "ksma_skin.h").is_file(), "host compiler or the fetched KOSMOS Maths unavailable")
    def test_old_blend_and_skin_chunk_agree(self):
        stride, word = record()
        with tempfile.TemporaryDirectory() as tmp:
            for name, extra in (("plain", []), ("fast", ["-ffast-math"])):
                exe = Path(tmp) / f"{name}.exe"
                subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *extra, f"-I{SH4ZAM}", f"-I{KOSMATHS}",
                                f"-DREC_STRIDE={stride}", f"-DWORD_AT={word}", str(ROOT / "tests/skin_chunk_test.c"), "-lm", "-o", str(exe)],
                               check=True, creationflags=NO_WINDOW)
                run = subprocess.run([str(exe)], capture_output=True, text=True, creationflags=NO_WINDOW)
                self.assertEqual(run.returncode, 0, name + ": " + run.stdout + run.stderr)
                self.assertRegex(run.stdout, r"\(bits differ 0\) blended \d+ \(past the bound 0\)", name)


class Wiring(unittest.TestCase):
    def test_the_kernel_reads_the_record_and_the_bones(self):
        self.assertIn("#include <ksma_skin.h>", LEVEL)
        stride, word = record()   # a new record layout must move the kernel's stride and skin word with it
        self.assertIn(f"ksma_skin_blend2(skin_pos, 12, src, {stride}, {word}, (const ksma_skin_bone_t *)draw_ctx.row, nodes, count);", function("skin_chunk"))
        self.assertIn(f"const uint8_t *vb = src + i * {stride};", function("draw_part"))   # the generic loop reads the same record
        self.assertIn("#define SKIN_CHUNK 32u\nstatic float skin_pos[SKIN_CHUNK * 3] __attribute__((aligned(32)));", LEVEL)
        self.assertIn("shz_vec4_t row[ANIM_MAX_NODES][3];", LEVEL)   # three rows of x y z translation per node: ksma_skin_bone_t

    def test_both_passes_take_skin_chunk_positions(self):
        generic = function("draw_part")
        generic = generic[generic.index("    } else\n    for (uint32_t i = 0; i < vertex_count; i++) {"):]
        for name, body in (("part_vertices", part_vertices()), ("draw_part's generic loop", generic)):
            self.assertIn("if (!(i & (SKIN_CHUNK - 1))) skin_chunk(vb, ", body, name)
            self.assertIn("const float *sp = &skin_pos[(i & (SKIN_CHUNK - 1)) * 3];", body, name)
            self.assertNotIn("shz_vec4_dot(c->row[n1]", body, name)   # the old inline blend is gone, so the passes cannot drift apart


if __name__ == "__main__":
    unittest.main()
