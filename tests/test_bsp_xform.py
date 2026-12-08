"""Runs tests/bsp_xform_test.c (host gcc) in the normal suite: the box-class loops of src/bsp_xform.h give byte for byte the positions, outcodes and
colours of the loop they replaced, on the real converted BSPs under assets_build/disc (a BSP that is not there is skipped by the C test itself;
the dark lane and colour checks need no data). Run from anywhere: the C test is given paths relative to the repo root.

  PATH="/c/Program Files/Python312:/c/msys64/mingw64/bin:$PATH" PYTHONPATH=tests python -m unittest test_bsp_xform"""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


def find_cc():
    cc = os.environ.get("CC")
    if cc and shutil.which(cc):
        return shutil.which(cc)
    p = Path("C:/msys64/mingw64/bin/gcc.exe")
    return str(p) if p.exists() else shutil.which("gcc")


class BspXformTests(unittest.TestCase):
    def test_bsp_xform_host_test(self):
        cc = find_cc()
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as work:
            exe = Path(work) / "bsp_xform_test.exe"
            env = dict(os.environ)
            env["PATH"] = os.pathsep.join([str(Path(cc).parent), env.get("PATH", "")])
            # the flags of the header comment of bsp_xform_test.c: -ffast-math like the SH4 build, warnings are errors
            build = subprocess.run([cc, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-Isrc", "-Ithird_party/SH4DER-PVR/third_party/sh4zam/include", "-Ithird_party/SH4DER-PVR/include",
                                    "tests/bsp_xform_test.c", "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c", "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_complex_sw.c",
                                    "-lm", "-o", str(exe)], cwd=ROOT, capture_output=True, text=True, env=env)
            self.assertEqual(build.returncode, 0, build.stderr[-3000:])
            run = subprocess.run([str(exe)], cwd=ROOT, capture_output=True, text=True, timeout=600, env=env)
            self.assertEqual(run.returncode, 0, run.stdout[-3000:] + run.stderr[-1000:])
            self.assertIn("bsp_xform_test OK", run.stdout)


if __name__ == "__main__":
    unittest.main()
