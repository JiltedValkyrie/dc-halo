"""FIND MATCH > JOIN with PC CROSSPLAY on and the public list down: the pinned official row alone, A on it, and the pad
afterwards (Flycast BBA 2026-11-10). Real menu.c, menu_net.c, provider and pins; mocked link, fetch and native lobby.
Synthetic menu flow only, not Flycast or console evidence. Run: python3 -m unittest tests.test_xp_pin_join_menu"""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
SOURCES = ["tests/xp_pin_join_menu_test.c", "src/menu.c", "src/lang.c", "src/controls.c", "src/map.c", "src/net/menu_net.c", "src/net/pubaddr.c",
           "tests/net_aux_stub.c", "tests/directory_runtime_mock.c", "src/net/crossplay_provider.c", "src/net/crossplay_official.c",
           "src/net/crossplay_catalog.c", "src/net/crossplay_warthog.c", "src/net/crossplay_limits.c", "src/net/opence_content.c", "src/net/opence_session.c", "src/net/crossplay_http.c", "src/net/crossplay_route.c"]


def sh4zam_include():
    for candidate in (ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include", Path(os.environ.get("SH4ZAM", "")) / "include"):
        if (candidate / "sh4zam/shz_sh4zam.h").exists():
            return candidate
    return None


class PinJoinMenu(unittest.TestCase):
    def run_flags(self, extra):
        host_cc.skip_unless_sanitizer(self, extra)   # MinGW has no sanitizer runtime
        inc = sh4zam_include()
        if not CC or not inc:
            self.skipTest("needs a host compiler and SH4ZAM (third_party/SH4DER-PVR/third_party/sh4zam or SH4ZAM)")
        with tempfile.TemporaryDirectory(prefix="xp-pin-join-") as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([host_cc.cc_for(extra, CC, posix=any("-fsanitize" in f for f in extra)), "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-Wundef", *extra,
                            "-DDCE_MULTIPLAYER=1", "-DDCE_OPENCE=1", "-DDCE_OPENCE_WORLD_PROBE=1", "-DDCE_CHUPATHINGY_POC=1",
                            "-I", str(ROOT / "src"), "-I", str(ROOT / "src/net"), "-I", str(inc),
                            *(str(ROOT / s) for s in SOURCES), "-lm", "-o", str(exe)], check=True, timeout=180)
            run = host_cc.run([str(exe)], capture_output=True, text=True, timeout=60)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("xp_pin_join_menu:", run.stdout)
        self.assertIn(" 0 failures", run.stdout)

    def test_pin_join_returns_control(self):
        self.run_flags([])

    def test_pin_join_returns_control_console_setup(self):   # the BBA disc's build has the console setup on
        self.run_flags(["-DDIRECTORY_CONSOLE_SETUP=1"])

    def test_pin_join_sanitizers(self):
        self.run_flags(["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"])


if __name__ == "__main__":
    unittest.main()
