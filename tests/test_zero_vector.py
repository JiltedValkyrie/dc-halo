"""Older SH4ZAM vector magnitude was NaN for a zero vector (shz_vec*_magnitude = shz_sqrtf_fsrra(|v|^2) with no zero test: fsrra(0) is +inf, 0 * inf is NaN; shz_sqrtf has the test).
Newer SH4ZAM guards the unsuffixed call but exposes the unsafe _fsrra variant. Keep the explicit safe form across dependency revisions.
A grenade or bolt at rest has a zero velocity, so its length was NaN, its next position NaN, and the grenade fell out of the world (the GRENADE LOST give-back). No source uses the bare
magnitude calls; the host test of the fix is tests/grenade_loss_test.c."""
import re
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BARE = re.compile(r"shz_vec[234]_magnitude(_inv)?(_fsrra)?\(")


class ZeroVectorTests(unittest.TestCase):
    def test_no_bare_vector_magnitude_in_game_sources(self):
        found = []
        for path in sorted((ROOT / "src").glob("*.[ch]")):
            for n, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
                if line.lstrip().startswith(("*", "/*", "//")):
                    continue
                code = line.split("/*")[0].split("//")[0]
                if BARE.search(code):
                    found.append(f"{path.relative_to(ROOT).as_posix()}:{n}: {line.strip()[:100]}")
        self.assertEqual(found, [], "shz_vec*_magnitude is NaN at 0: use shz_sqrtf(shz_vec*_magnitude_sqr(v))")

    def test_grenade_loss_host_test(self):
        import os
        import shutil
        import tempfile
        cc = shutil.which(os.environ.get("CC", "gcc"))
        bin_ = ROOT / "assets_build/a10/weapons.bin"
        if not cc or not bin_.exists():
            self.skipTest("host gcc or assets_build/a10/weapons.bin unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"),
                            str(ROOT / "tests/grenade_loss_test.c"), *[str(ROOT / "src" / s) for s in ("gameplay.c", "weapon.c", "collision.c")], "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe), str(bin_)], capture_output=True, text=True, cwd=ROOT).stdout
        self.assertNotIn("FAIL", out, out)
        self.assertIn("grenade_loss_test: ok", out, out)


if __name__ == "__main__":
    unittest.main()
