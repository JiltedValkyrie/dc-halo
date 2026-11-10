"""Makefile ABI guard (2026-11-10, the b11 LEVEL_COLD ICE): KOS environ.sh falls back to -m4-single-only, silently, when sh-elf-gcc cannot run while it is
sourced (MinGW DLLs not on PATH yet). A check built that way proved code on another ABI than the image's -m4-single. The Makefile now stops on it.
Needs GNU make (MSYS2 C:/msys64/usr/bin/make.exe or make on PATH); skips without it. Parse only: nothing is built."""
import os
import subprocess
import unittest
from pathlib import Path

from test_mp_makefile import MAKE

ROOT = Path(__file__).resolve().parents[1]
MESSAGE = "KOS_CFLAGS has -m4-single-only"


def parse(kos_cflags):
    env = dict(os.environ, KOS_BASE=os.environ.get("KOS_BASE", "/nokos"), HALO2_XISO=os.environ.get("HALO2_XISO", "/noxiso"), KOS_CFLAGS=kos_cflags)
    return subprocess.run([MAKE, "-n", "kos-abi-guard-no-such-target"], cwd=ROOT, env=env, capture_output=True, text=True, timeout=120,
                          creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))


class SourcePin(unittest.TestCase):
    def test_guard_text(self):
        make = (ROOT / "Makefile").read_text(encoding="utf-8")
        self.assertIn("ifneq ($(findstring -m4-single-only,$(KOS_CFLAGS)),)\n$(error KOS_CFLAGS has -m4-single-only, not the image ABI -m4-single", make)
        self.assertLess(make.index("findstring -m4-single-only"), make.index("\nDC_OUT ?= out"))   # before any rule: every target stops


@unittest.skipUnless(MAKE, "GNU make not found")
class Parse(unittest.TestCase):
    def test_wrong_abi_stops(self):
        r = parse("-O2 -m4-single-only -ml -mfsrra -mfsca")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn(MESSAGE, r.stderr)

    def test_image_abi_passes_the_guard(self):
        r = parse("-O2 -m4-single -ml -mfsrra -mfsca")
        self.assertNotIn(MESSAGE, r.stderr)
        self.assertIn("kos-abi-guard-no-such-target", r.stderr)   # make got past the parse to the (missing) target


if __name__ == "__main__":
    unittest.main()
