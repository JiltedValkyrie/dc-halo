"""#588 Halo 2 arena damage: shots to kill a Spartan with each Halo 2 gun through gameplay.c, against Halo 2's own rule (tests/h2_arena_damage_test.c), on a
multiplayer host's weapons.bin with the Halo 2 kinds (bloodgulch hosts Zanzibar and Burial Mounds)."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
WEAPONS = Path(os.environ.get("DCE_ASSETS_BUILD", ROOT / "assets_build")) / "bloodgulch/weapons.bin"


class H2ArenaDamage(unittest.TestCase):
    def test_shots_to_kill(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            raise unittest.SkipTest("host gcc unavailable")
        if not WEAPONS.exists():
            raise unittest.SkipTest("no bloodgulch weapons.bin baked")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "h2_arena_damage_test.exe"
            build = subprocess.run([cc, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-DDCE_MULTIPLAYER=1", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"),
                                    "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/h2_arena_damage_test.c"),
                                    *[str(ROOT / "src" / s) for s in ("gameplay.c", "weapon.c", "collision.c")], "-lm", "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
            run = subprocess.run([str(exe), str(WEAPONS)], capture_output=True, text=True, cwd=ROOT)
            if "SKIP" in run.stdout:
                raise unittest.SkipTest(run.stdout.strip())
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("h2_arena_damage_test: ok", run.stdout)


if __name__ == "__main__":
    unittest.main()
