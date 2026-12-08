"""Networking review E-1 (2026-11-09): RENEW NOW on a READY card runs the signed-time sync (menu_net.c menu_online_act). The real menu_net.c over the
directory mock; see tests/online_renew_test.c. SH4ZAM headers from the repo or the SH4ZAM variable (as tests/test_mp_engine.py)."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def sh4zam_include():
    for candidate in (ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include", Path(os.environ.get("SH4ZAM", "")) / "include"):
        if (candidate / "sh4zam/shz_sh4zam.h").exists():
            return candidate
    return None


class OnlineRenew(unittest.TestCase):
    def test_renew_now_on_a_ready_card_runs_the_sync(self):
        inc = sh4zam_include()
        if not CC or not inc:
            self.skipTest("needs a host compiler and SH4ZAM (third_party/SH4DER-PVR/third_party/sh4zam or SH4ZAM)")
        src = ["src/menu.c", "src/lang.c", "src/controls.c", "src/map.c", "src/net/menu_net.c", "src/net/pubaddr.c", "tests/directory_runtime_mock.c"]
        with tempfile.TemporaryDirectory(prefix="online-renew-") as tmp:
            exe = Path(tmp) / "renew.exe"
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-DDCE_MULTIPLAYER=1", "-DDIRECTORY_CONSOLE_SETUP=1", "-Wundef", "-Wall", "-Wextra", "-Werror",
                            "-I", str(ROOT / "src"), "-I", str(ROOT / "src/net"), "-I", str(ROOT / "tests"), "-I", str(inc),
                            str(ROOT / "tests/online_renew_test.c"), *(str(ROOT / s) for s in src), "-lm", "-o", str(exe)],
                           check=True, capture_output=True, text=True, timeout=300)
            run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("online renew: PASS", run.stdout)


if __name__ == "__main__":
    unittest.main()
