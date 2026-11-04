"""Vehicles in a network match: pure logic only. A host pass is not gameplay proof."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class NetVehicles(unittest.TestCase):
    def test_c(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        sh4zam = Path(os.environ.get("SH4ZAM", ROOT / "third_party/sh4zam")) / "include"
        with tempfile.TemporaryDirectory(prefix="mp-nv-") as temp:
            exe = Path(temp) / "t"
            subprocess.run([cc, "-std=gnu11", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
                            "-Wno-missing-field-initializers", "-Isrc", f"-I{sh4zam}",
                            "tests/mp_net_vehicles_test.c", "-lm", "-o", str(exe)], cwd=ROOT, check=True)
            subprocess.run([str(exe)], check=True, timeout=30)


if __name__ == "__main__":
    unittest.main()
