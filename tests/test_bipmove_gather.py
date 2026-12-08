"""#441 KOSMOS Maths gather in the mover (src/bipmove.c q_test_surface, bipmove_gather): the polygon's vertices are read by ksma_gather_block_ (lord-sh4zam, third_party/SH4DER-PVR/third_party/kosmaths) where the loader
proved it (b->vgather), and the answers are the byte reader's, bit for bit. tests/bipmove_gather_test.c asks every built BSP (.dcc + .dcm in assets_build) 400 random sphere queries and 400 pill moves with
the gather on and off and compares the bytes (the found surfaces, edges, vertices; the clipped position, velocity and hits)."""
import glob
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace("\r\n", "\n")


class Wiring(unittest.TestCase):
    def test_loader_proves_the_wider_read(self):
        c = read("src/bipmove.c")
        self.assertIn("b->vgather = (uint16_t)(w <= 31 ? 1u : 2u);", c)
        self.assertIn("b->vgather = 3u;", c)
        self.assertIn("if (bipmove_gather && b->vgather) {", c)
        self.assertIn("ksma_gather_block_(p, (const uint32_t *)b->vert_bits, b->bx + b->by + b->bz, b->bx, b->by, b->bz, b->axis_x, b->axis_y, b->axis_z, idx, n, 1);", c)
        self.assertIn("ksma_gather_block_wide_(p, (const uint32_t *)b->vert_bits, b->bx + b->by + b->bz, b->bx, b->by, b->bz, b->axis_x, b->axis_y, b->axis_z, idx, n, 1);", c)
        self.assertIn("ksma_gather_copy3_block_(p, (const float *)b->vert_bits, idx, n);", c)
        self.assertIn("#define BIPMOVE_GATHER 1", c)   # the rollback switch
        self.assertIn("uint16_t vmode, vgather;", read("src/bipmove.h"))   # the flag shares the 4 bytes vmode had: the struct does not grow (tools/assets/build_map.py MOVER_PART_BYTES)

    def test_the_byte_reader_stays_the_mover_default_off_path(self):
        c = read("src/bipmove.c")
        self.assertIn("    for (unsigned k = 0; k < n; k++)\n        bipmove_vertex(b, sf->vertex[k], p[k]);", c)   # every width the gather does not take, and the objects' parts (append_part)


@unittest.skipUnless(CC, "host compiler unavailable")
class Exact(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        cls.exe = Path(cls.dir.name) / "t.exe"
        subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                        str(ROOT / "tests/bipmove_gather_test.c"), str(ROOT / "src/bipmove.c"), "-lm", "-o", str(cls.exe)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    def test_every_built_bsp_gives_the_same_bytes(self):
        pairs = [(d[:-4] + ".dcc", d) for d in sorted(glob.glob(str(ROOT / "assets_build/*/bsp/*.dcm"))) if os.path.exists(d[:-4] + ".dcc")]
        if not pairs:
            self.skipTest("no built BSP")
        gathered = 0
        for dcc, dcm in pairs:
            run = subprocess.run([str(self.exe), dcc, dcm, "400"], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, dcm + "\n" + run.stdout + run.stderr)
            self.assertIn("gather_test ok", run.stdout)
            gathered += " vgather 0 " not in run.stdout
        self.assertGreater(gathered, 0)   # the gather really ran on some BSP (a vacuous pass fails)


if __name__ == "__main__":
    unittest.main()
