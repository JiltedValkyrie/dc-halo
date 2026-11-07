"""Ruling on S2-9, S2-10: AGPL and GPL derived code lives in src/net/copyleft, and the default link has none of it."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
COPYLEFT = re.compile(r"build/mp/(?:opence_|xp_|chupathingy_|ikcp|crossplay_)[^\s]*\.o|src/net/copyleft/")


class Isolation(unittest.TestCase):
    def dry(self, *args):
        if not shutil.which("make"):
            self.skipTest("needs make")
        env = dict(os.environ, KOS_BASE=os.environ.get("KOS_BASE", "/nokos"), HALO2_XISO="/noxiso", OPENCE_SOURCE="/noopence")
        run = subprocess.run(["make", "-n", "-B", f"PYTHON={Path(sys.executable).as_posix()}", "SH4ZAM_LIB=tools/sh4zam_lib.mk", "PROFILE_BAKED=1", *args],
                             cwd=ROOT, env=env, capture_output=True, text=True, timeout=300)
        self.assertEqual(run.returncode, 0, run.stderr[-800:])
        return run.stdout

    def test_default_targets_compile_and_link_none_of_it(self):
        for target in ("mp-elf", "disc"):
            self.assertEqual(sorted(set(COPYLEFT.findall(self.dry(target)))), [], target)

    def test_crossplay_build_does(self):
        out = self.dry("mp-elf", "MP_OPENCE=1", "MP_CHUPATHINGY=1")
        for obj in ("build/mp/opence_session.o", "build/mp/xp_tunnel.o", "build/mp/ikcp.o"):
            self.assertIn(obj, out)
        self.assertIn("src/net/copyleft/xp_tunnel.c", out)

    def test_folder_holds_every_spdx_file(self):
        marked = re.compile(r"SPDX-License-Identifier: (?:AGPL|GPL)")
        for path in (ROOT / "src").rglob("*"):
            if path.is_file() and path.suffix in (".c", ".h", ".inc") and "copyleft" not in path.parts:
                self.assertIsNone(marked.search(path.read_text(encoding="utf-8", errors="replace")), path)
        for name in ("LICENSE", "LICENSE-GPL-3.0.txt", "README.md"):
            self.assertTrue((ROOT / "src/net/copyleft" / name).is_file(), name)


if __name__ == "__main__":
    unittest.main()
