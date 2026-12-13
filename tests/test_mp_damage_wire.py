"""Production damage transport under loss/reordering; no gameplay/runtime claim."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class DamageWire(unittest.TestCase):
    def test_reliable_reactions(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        self.assertIsNotNone(cc)
        version = subprocess.check_output([cc, "--version"], text=True).lower()
        clang = "clang" in version or "zig" in version
        sh4zam = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam")) / "include"
        with tempfile.TemporaryDirectory(prefix="mp-damage-wire-") as temp:
            for fast in (False, True):
                flags = ["-ffast-math"] if fast else []
                if fast and clang:
                    flags += ["-Wno-nan-infinity-disabled"]
                exe = Path(temp) / f"wire-{int(fast)}.exe"
                build = subprocess.run([cc, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                    "-Isrc", f"-I{sh4zam}", "tests/mp_damage_wire_test.c", "-lm", "-o", str(exe)],
                    cwd=ROOT, capture_output=True, text=True)
                self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
                run = subprocess.run([str(exe)], capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                self.assertIn("PASS damage wire:", run.stdout)
                print(f"fast={int(fast)}: {run.stdout.strip()}")
                coil = Path(temp) / f"coil-{int(fast)}.exe"   # the coils' body, ray and reach (src/mp_coil.h)
                build = subprocess.run([cc, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                    "-Isrc", f"-I{sh4zam}", "tests/mp_coil_test.c", "-lm", "-o", str(coil)],
                    cwd=ROOT, capture_output=True, text=True)
                self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
                run = subprocess.run([str(coil)], capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                self.assertIn("PASS coil:", run.stdout)


if __name__ == "__main__":
    unittest.main()
