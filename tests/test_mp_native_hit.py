"""Real hitscan seam: synthetic geometry, no transport/gameplay acceptance."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]


class NativeHit(unittest.TestCase):
    def test_actual_collision_and_authority(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        self.assertIsNotNone(cc, "host C compiler required")
        sh4zam = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam")) / "include"
        self.assertTrue((sh4zam / "sh4zam/shz_sh4zam.h").is_file())
        clang = any(x in subprocess.check_output([cc, "--version"], text=True).lower() for x in ("clang", "zig"))
        keep = os.environ.get("NATIVE_HIT_TEST_OUTPUT")
        with tempfile.TemporaryDirectory(prefix="native-hit-", dir=keep) as temp:
            for mode in ("strict", "fast", "sanitized"):
                if mode == "sanitized" and not host_cc.sanitizer_supported(cc):
                    host_cc.skip_variant(self, mode)
                    continue
                lines = []
                for mp, bound in ((0, False), (1, False), (1, True)):
                    # One sanitizer pass exercises the hook and all fixture paths.
                    if mode == "sanitized" and not bound:
                        continue
                    flags = ["-Wno-unknown-attributes"] if clang else []
                    if mode == "fast":
                        flags += ["-ffast-math", "-ffp-contract=fast"]
                        if clang: flags += ["-Wno-nan-infinity-disabled"]
                    if mode == "sanitized":
                        flags += ["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
                    if bound: flags += ["-DNATIVE_HOOK_BOUND=1"]
                    name = f"{mode}-{mp}-{int(bound)}"
                    exe = Path(temp) / (name + ".exe")
                    command = [host_cc.cc_for(flags, cc), "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                        f"-DDCE_MULTIPLAYER={mp}", "-Dmemalign(a,n)=malloc(n)", "-Isrc", f"-I{sh4zam}",
                        "tests/mp_native_hit_test.c", "src/gameplay.c", "src/collision.c", "-lm", "-o", str(exe)]
                    build = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, timeout=90)
                    if keep: (Path(keep) / (name + "-build.log")).write_text(build.stdout + build.stderr)
                    self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
                    run = subprocess.run([str(exe)], cwd=ROOT, capture_output=True, text=True, timeout=30)
                    if keep: (Path(keep) / (name + "-run.log")).write_text(run.stdout + run.stderr)
                    self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                    self.assertIn("PASS damage campaign", run.stdout)
                    self.assertIn(f"gameplay state {45024 + 16 * mp} B", run.stdout)   # #385 +384 B (gren hand) then its offset -632 B (grenade_throw_tick 256 -> 97): 45024; #256 unstick (b005d413) was +776 B in both builds; its state left gameplay_t (gameplay.c statics, runtime only): 45272 again
                    if bound: self.assertIn("PASS native collision seam", run.stdout)
                    lines.append(run.stdout.split(";")[0])
                    print(name, run.stdout.strip())
                self.assertTrue(all(line == lines[0] for line in lines), "baseline damage changed with optional hook")


if __name__ == "__main__":
    unittest.main()
