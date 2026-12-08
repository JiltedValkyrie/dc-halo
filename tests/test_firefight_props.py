"""FIREFIGHT props (P70, Halo: DCE DEPARTURE): the bodies cannot walk through a prop (box proxies), a ray meets the CE collision tag; needs the host maps' objcoll.pak (assets_build) and a host compiler."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
PAKS = [ROOT / "assets_build" / m / "campaign" / "objcoll.pak" for m in ("c40", "d40", "b30")]


class FirefightPropsCollision(unittest.TestCase):
    def test_no_walk_through(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        paks = [p for p in PAKS if p.exists()]
        if not cc or not paks:
            self.skipTest("host compiler or assets_build/<host>/campaign/objcoll.pak unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "firefight_props_collide_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)",
                            "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/firefight_props_collide_test.c"), str(ROOT / "src/objcoll.c"), str(ROOT / "src/bipmove.c"),
                            str(ROOT / "src/collision.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)] + [str(p) for p in paks], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("0 failures ok", run.stdout)


if __name__ == "__main__":
    unittest.main()
