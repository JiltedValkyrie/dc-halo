"""Older SH4ZAM vector magnitude was NaN for a zero vector (shz_vec*_magnitude = shz_sqrtf_fsrra(|v|^2) with no zero test: fsrra(0) is +inf, 0 * inf is NaN; shz_sqrtf has the test).
The pinned SH4ZAM (SH4DER-PVR's submodule) guards the unsuffixed call (shz_vecN_magnitude = shz_sqrtf(shz_vecN_magnitude_sqr(v)), pinned below), so the game uses it (Lead, SH4ZAM sweep 2026-11-08);
the unsafe _fsrra variant and _inv (inf at 0) stay banned.
A grenade or bolt at rest has a zero velocity, so its length was NaN, its next position NaN, and the grenade fell out of the world (the GRENADE LOST give-back). The host
test of the fix is tests/grenade_loss_test.c."""
import re
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BARE = re.compile(r"shz_vec[234]_magnitude(_inv|_fsrra|_inv_fsrra)\(")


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
        self.assertEqual(found, [], "shz_vec*_magnitude_fsrra / _inv are not safe at 0: use shz_vec*_magnitude(v)")

    def test_vendored_magnitude_is_zero_safe(self):
        inl = (ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include/sh4zam/inline/shz_vector.inl.h").read_text(encoding="utf-8")
        for n in (2, 3, 4):
            self.assertIn(f"float shz_vec{n}_magnitude(shz_vec{n}_t vec) SHZ_NOEXCEPT {{\n    return shz_sqrtf(shz_vec{n}_magnitude_sqr(vec));", inl)
        sc = (ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include/sh4zam/inline/shz_scalar.inl.h").read_text(encoding="utf-8")
        self.assertIn("return (x == 0.0f)? 0.0f : shz_sqrtf_fsrra(x);", sc)   # shz_sqrtf's zero test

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
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/grenade_loss_test.c"), *[str(ROOT / "src" / s) for s in ("gameplay.c", "weapon.c", "collision.c")], "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe), str(bin_)], capture_output=True, text=True, cwd=ROOT).stdout
        self.assertNotIn("FAIL", out, out)
        self.assertIn("grenade_loss_test: ok", out, out)


if __name__ == "__main__":
    unittest.main()
