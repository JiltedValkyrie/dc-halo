"""PERF_PLAN phase 5: portal adjacency lists (src/portal_adj.h) and the DCO2 chunk owner format (tools/assets/convert_bsp.py)."""
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))


class PortalAdjacency(unittest.TestCase):
    def test_lists_match_the_brute_scan(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host compiler unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "portal_adj_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-I" + str(ROOT / "src"),
                            str(ROOT / "tests/portal_adj_test.c"), "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    def test_runtime_uses_the_lists(self):
        text = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn("portal_adj_build(", text)
        self.assertIn("portal_adj_start[ci]", text, "portal_walk loops its cluster's list, not every portal")


class OwnerFormat(unittest.TestCase):
    def test_dco2_keeps_owners_past_cluster_63(self):
        import convert_bsp
        owners = [1 << 3, (1 << 70) | 1, (1 << 255) | (1 << 64), 0]
        blob = convert_bsp.pack_owners(owners)
        self.assertEqual(blob[:4], b"DCO2")
        self.assertEqual(struct.unpack_from("<I", blob, 4)[0], len(owners))
        self.assertEqual(len(blob), 8 + 32 * len(owners))
        for i, mask in enumerate(owners):
            words = struct.unpack_from("<4Q", blob, 8 + 32 * i)
            self.assertEqual(sum(w << (64 * k) for k, w in enumerate(words)), mask)

    def test_a_70_cluster_chunk_survives_the_mask(self):
        import convert_bsp
        mask = 0
        for c in (0, 63, 64, 69):
            mask |= 1 << c
        blob = convert_bsp.pack_owners([mask])
        words = struct.unpack_from("<4Q", blob, 8)
        self.assertEqual(words[0], (1 << 0) | (1 << 63))
        self.assertEqual(words[1], (1 << 0) | (1 << 5), "clusters 64 and 69 are word 1 bits 0 and 5; DCOW cut them off")


if __name__ == "__main__":
    unittest.main()
