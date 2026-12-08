"""True DCE loop boundaries; guest time remains presentation, not native gameplay."""
from contextlib import nullcontext
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest
from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]


class NativeTick(unittest.TestCase):
    def test_actual_tick_boundaries(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        self.assertIsNotNone(cc, "host C compiler required")
        sh4zam = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam")) / "include"
        self.assertTrue((sh4zam / "sh4zam/shz_sh4zam.h").is_file())
        clang = any(word in subprocess.check_output([cc, "--version"], text=True).lower()
                    for word in ("clang", "zig"))
        keep = os.environ.get("NATIVE_TICK_TEST_OUTPUT")
        scratch = nullcontext(keep) if keep else tempfile.TemporaryDirectory(prefix="native-tick-")
        with scratch as temp:
            directory = Path(temp)
            directory.mkdir(parents=True, exist_ok=True)
            for mode in ("strict", "fast", "sanitized"):
                if mode == "sanitized" and not host_cc.sanitizer_supported(cc):
                    host_cc.skip_variant(self, mode)
                    continue
                states = []
                configs = ((0, 0, 0), (0, 1, 0), (1, 0, 0), (1, 1, 0), (1, 1, 1))
                if mode == "sanitized": configs = ((1, 1, 0), (1, 1, 1))
                for mp, native, bound in configs:
                    flags = ["-Wno-unknown-attributes"] if clang else []
                    if mode == "fast":
                        flags += ["-ffast-math", "-ffp-contract=fast"]
                        if clang: flags += ["-Wno-nan-infinity-disabled"]
                    if mode == "sanitized":
                        flags += ["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
                    if bound: flags += ["-DNATIVE_TICK_BOUND=1"]
                    name = f"tick-{mode}-{mp}-{native}-{bound}"
                    exe = directory / (name + ".exe")
                    command = [host_cc.cc_for(flags, cc), "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                        f"-DDCE_MULTIPLAYER={mp}", f"-DDCE_OPENCE={native}", f"-DDCE_CHUPATHINGY_POC={int(bool(mp and native and bound))}",
                        "-Dmemalign(a,n)=malloc(n)", "-Isrc", f"-I{sh4zam}",
                        "tests/gameplay_native_tick_test.c", "src/gameplay.c", "src/weapon.c",
                        "src/collision.c", "-lm", "-o", str(exe)]
                    build = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, timeout=120)
                    if keep: (directory / (name + "-build.log")).write_text(build.stdout + build.stderr)
                    self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
                    run = subprocess.run([str(exe)], cwd=ROOT, capture_output=True, text=True, timeout=30)
                    if keep: (directory / (name + "-run.log")).write_text(run.stdout + run.stderr)
                    self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                    self.assertIn("PASS native tick:", run.stdout)
                    if mp: states.append(run.stdout.split("; state ")[1])
                    print(name, run.stdout.strip())
                self.assertTrue(all(state == states[0] for state in states), "optional hook changed DCE state")

    def test_default_modes_compile_out(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        self.assertIsNotNone(cc)
        for mp, native in ((0, 0), (0, 1), (1, 0)):
            for filename in ("src/gameplay.c", "src/gameplay.h"):
                source = (ROOT / filename).read_text(encoding="utf-8")
                source = re.sub(r"^\s*#\s*include\b[^\n]*", "", source, flags=re.MULTILINE)
                result = subprocess.run([cc, "-E", "-P", "-x", "c", f"-DDCE_MULTIPLAYER={mp}",
                    f"-DDCE_OPENCE={native}", "-DDCE_CHUPATHINGY_POC=0", "-"], input=source, capture_output=True, text=True, cwd=ROOT)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertNotIn("native_tick_boundary", result.stdout)


if __name__ == "__main__":
    unittest.main()
