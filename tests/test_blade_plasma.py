"""The Halo 2 sword blade's texture maker (src/blade_plasma_kernel.h) on the host, against the
converter's reference (tools/assets/h2_weapon_model.py plasma_make): a record of random planes,
several frames, every texel equal."""
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import h2_weapon_model as wm  # noqa: E402

CC = shutil.which("gcc") or shutil.which("cc")
W, H = wm.PLASMA_W, wm.PLASMA_H
FRAMES = [(128, [0, 0]), (90, [121, 31]), (0, [5, 17]), (256, [0, 30])]

HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
#include "blade_plasma_kernel.h"

/* argv: record file, weight, two shifts, output file. The record as plasma_record lays it. */
int main(int argc, char **argv) {
    if (argc != 6)
        return 2;
    FILE *f = fopen(argv[1], "rb");
    static uint8_t rec[1 << 20] __attribute__((aligned(32)));
    const size_t n = fread(rec, 1, sizeof(rec), f);
    fclose(f);
    if (n < 64)
        return 3;
    blade_plasma_in_t in;
    in.width = (uint16_t)(rec[6] | rec[7] << 8);
    in.height = (uint16_t)(rec[8] | rec[9] << 8);
    in.noise2_weight = (uint16_t)(rec[10] | rec[11] << 8);
    in.noise1_level = rec[44];
    const unsigned texels = (unsigned)in.width * in.height;
    const uint8_t *body = rec + 64;
    in.ridge = body;
    in.edge = (const uint16_t *)(body + BLADE_PLASMA_RIDGE);
    body += BLADE_PLASMA_RIDGE + 2u * BLADE_PLASMA_EDGE_STEPS;
    in.noise2 = body;
    in.offset = body + texels;
    in.keep = body + 2u * texels;
    in.glow = (const uint16_t *)(body + 3u * texels);
    blade_plasma_frame_t fr;
    fr.weight = (unsigned)atoi(argv[2]);
    for (int k = 0; k < 2; k++)
        fr.shift[k] = (unsigned)atoi(argv[3 + k]);
    uint16_t *out = malloc(texels * sizeof(uint16_t));
    blade_plasma_make(&in, &fr, out);
    FILE *o = fopen(argv[5], "wb");
    fwrite(out, sizeof(uint16_t), texels, o);
    fclose(o);
    free(out);
    return 0;
}
"""


def random_record(seed: int) -> bytes:
    rng = np.random.default_rng(seed)
    planes = [rng.integers(0, 256, (H, W), dtype=np.uint8) for _ in range(3)]
    mask = rng.integers(0, 256, (H, W, 4)).astype(np.float64)
    edges, room = wm.plasma_edge((21, 6, 26))
    head = bytearray(wm.PLASMA_HEAD)
    struct.pack_into("<4s4H4f4B3fB", head, 0, wm.PLASMA_MAGIC, wm.PLASMA_VERSION, W, H, 128,
                     1.0, 5.0, -0.2, -0.1, 9, 6, 6, 6, 0.35, 0.5, 1.0, 201)
    return (bytes(head) + wm.plasma_ridge().tobytes() + edges.astype("<u2").tobytes()
            + b"".join(p.tobytes() for p in planes)
            + wm.plasma_glow(mask, (91, 255, 255), room).astype("<u2").tobytes())


class BladePlasmaTest(unittest.TestCase):
    def test_ridge_ends(self):
        ridge = wm.plasma_ridge()
        self.assertEqual(int(ridge[0]), wm.PLASMA_STEPS)   # no gap: the line at full strength
        self.assertEqual(int(ridge[-1]), 0)
        self.assertTrue(np.all(np.diff(ridge.astype(int)) <= 0))

    @unittest.skipUnless(CC, "no host C compiler")
    def test_kernel_matches_reference(self):
        record = random_record(612)
        with tempfile.TemporaryDirectory() as t:
            src, exe, rec = Path(t) / "harness.c", Path(t) / "harness.exe", Path(t) / "rec.bin"
            src.write_text(HARNESS, encoding="utf-8")
            rec.write_bytes(record)
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-I", str(ROOT / "src"), str(src), "-o", str(exe)], check=True)
            for weight, shifts in FRAMES:
                out = Path(t) / "out.bin"
                subprocess.run([str(exe), str(rec), str(weight), *map(str, shifts), str(out)],
                               check=True)
                got = np.frombuffer(out.read_bytes(), "<u2").reshape(H, W)
                want = wm.plasma_make(record, weight, shifts)
                self.assertTrue(np.array_equal(got, want), f"weight {weight} shifts {shifts}")


if __name__ == "__main__":
    unittest.main()
