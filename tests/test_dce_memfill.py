"""dce_memset_body fills exactly the bytes asked for, at any alignment and size.

Runs tests/dce_memfill_test.c on SH4ZAM's host path."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")
SH4ZAM = ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"
FLAGS = ["-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-fstack-protector-all"]


def host_cc():
    found = shutil.which(os.environ.get("CC", "gcc"))
    if found:
        return found
    return str(MSYS_GCC) if MSYS_GCC.exists() else None


class MemFill(unittest.TestCase):
    def test_fill_is_exact(self):
        cc = host_cc()
        if not cc:
            self.skipTest("no gcc on PATH and no C:/msys64/mingw64/bin/gcc.exe")
        self.assertTrue((SH4ZAM / "sh4zam/shz_mem.h").exists(),
                        "third_party/SH4DER-PVR/third_party/sh4zam is missing")
        env = dict(os.environ)
        env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "dce_memfill_test.exe"
            source = ROOT / "tests/dce_memfill_test.c"
            command = [cc, *FLAGS, "-I", str(ROOT / "src"), "-I", str(SH4ZAM), str(source),
                       "-o", str(exe)]
            subprocess.run(command, check=True, env=env)
            result = subprocess.run([str(exe)], capture_output=True, text=True, env=env)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("dce_memfill_test: ok", result.stdout)


if __name__ == "__main__":
    unittest.main()
