"""Makefile ABI guard (2026-11-10, the b11 LEVEL_COLD ICE): KOS environ.sh falls back to -m4-single-only, silently, when sh-elf-gcc cannot run while it is
sourced (MinGW DLLs not on PATH yet). A check built that way proved code on another ABI than the image's -m4-single. The Makefile now stops on it.
Needs GNU make (MSYS2 C:/msys64/usr/bin/make.exe or make on PATH); skips without it. Parse only: nothing is built."""
import os
import re
import shutil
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
        r = parse("-O2 -DNDEBUG -m4-single -ml -mfsrra -mfsca")
        self.assertNotIn(MESSAGE, r.stderr)
        self.assertIn("kos-abi-guard-no-such-target", r.stderr)   # make got past the parse to the (missing) target


NDEBUG_MESSAGE = "KOS_CFLAGS has no -DNDEBUG"
IMAGE_FLAGS = "-O2 -DNDEBUG -m4-single -ml -mfsrra -mfsca"


def parse_env(kos_cflags, **extra):
    env = dict(os.environ, KOS_BASE=os.environ.get("KOS_BASE", "/nokos"), HALO2_XISO=os.environ.get("HALO2_XISO", "/noxiso"), KOS_CFLAGS=kos_cflags, **extra)
    return subprocess.run([MAKE, "-n", "kos-abi-guard-no-such-target"], cwd=ROOT, env=env, capture_output=True, text=True, timeout=120,
                          creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))


class NdebugPin(unittest.TestCase):
    """F-NDEBUG-GUARD v4: the tracked Makefile carries -DNDEBUG itself; environ.sh is local and git-ignored, and the KOS sample has the line commented out."""

    def test_makefile_text(self):
        make = (ROOT / "Makefile").read_text(encoding="utf-8")
        self.assertIn("override KOS_CFLAGS := $(KOS_CFLAGS) -DNDEBUG", make)
        self.assertIn("override KOS_CFLAGS := $(filter-out -DNDEBUG,$(KOS_CFLAGS))", make)
        self.assertIn("ifeq ($(ALLOW_ASSERTS),1)", make)
        self.assertIn("\nexport KOS_CFLAGS\n", make)
        self.assertLess(make.index("override KOS_CFLAGS := $(KOS_CFLAGS) -DNDEBUG"), make.index("\nDC_OUT ?= out"))   # before any rule: every target gets it
        self.assertGreater(make.index("findstring -DNDEBUG"), make.index("findstring -m4-single-only"))   # the ABI guard keeps its own message first
        self.assertIn("ifneq ($(strip $(KOS_CFLAGS)),)", make)   # no KOS environment at all: the KOS_BASE guard speaks, not this one
        self.assertIn("ALLOW_ASSERTS=1 only if you want asserts on", make)


class NdebugFreshClone(unittest.TestCase):
    """A fresh clone copies the KOS sample (NDEBUG commented out). build-kos.sh must turn it on, or the big BUILD stops at the guard and wants a hand edit."""

    SAMPLE_LINE = '#export KOS_CFLAGS="${KOS_CFLAGS} -DNDEBUG -DDBGLOG_DISABLED"'
    LIVE_LINE = 'export KOS_CFLAGS="${KOS_CFLAGS} -DNDEBUG -DDBGLOG_DISABLED"'

    def test_build_kos_uncomments_ndebug(self):
        script = (ROOT / "tools/build-kos.sh").read_text(encoding="utf-8")
        self.assertIn("""-e 's|^#export KOS_CFLAGS="${KOS_CFLAGS} -DNDEBUG|export KOS_CFLAGS="${KOS_CFLAGS} -DNDEBUG|' \\""", script)
        self.assertLess(script.index("-DNDEBUG"), script.index("doc/environ.sh.sample > environ.sh"))   # the edit is part of the same sed run as the copy

    def test_the_sed_makes_the_sample_line_live(self):
        sed = shutil.which("sed")
        if not sed:
            self.skipTest("sed not found")
        script = (ROOT / "tools/build-kos.sh").read_text(encoding="utf-8")
        m = re.search(r"-e '(s\|\^#export KOS_CFLAGS[^']*)'", script)
        self.assertIsNotNone(m)
        r = subprocess.run([sed, "-e", m.group(1)], input=self.SAMPLE_LINE + "\n", capture_output=True, text=True, timeout=60,
                           creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        self.assertEqual(r.stdout.strip(), self.LIVE_LINE)


def exported_flags(kos_cflags, **extra):
    """What the recipes of this Makefile see as KOS_CFLAGS (kos-cc reads it from the environment): a probe target on the real Makefile. The recipe is the shell's own echo: an external printenv is the first one on PATH (Git's, another runtime than MSYS2 make's) and finds no variable, 2026-11-23."""
    env = dict(os.environ, KOS_BASE=os.environ.get("KOS_BASE", "/nokos"), HALO2_XISO=os.environ.get("HALO2_XISO", "/noxiso"), KOS_CFLAGS=kos_cflags, **extra)
    env.pop("ALLOW_ASSERTS", None) if "ALLOW_ASSERTS" not in extra else None
    r = subprocess.run([MAKE, "--eval", "ndebug-probe: ; @echo $$KOS_CFLAGS", "ndebug-probe"], cwd=ROOT, env=env, capture_output=True, text=True, timeout=120,
                       creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    return r


@unittest.skipUnless(MAKE, "GNU make not found")
class NdebugCarried(unittest.TestCase):
    PLAIN = "-O2 -m4-single -ml -mfsrra -mfsca"

    def test_makefile_adds_it_when_environ_lacks_it(self):
        r = exported_flags(self.PLAIN)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout.split(), self.PLAIN.split() + ["-DNDEBUG"])

    def test_never_doubled_when_environ_has_it(self):
        r = exported_flags(IMAGE_FLAGS)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout.split(), IMAGE_FLAGS.split())   # byte-identical to what environ.sh gave
        self.assertEqual(r.stdout.split().count("-DNDEBUG"), 1)

    def test_allow_asserts_is_the_one_switch_and_takes_it_out(self):
        r = exported_flags(IMAGE_FLAGS, ALLOW_ASSERTS="1")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertNotIn("-DNDEBUG", r.stdout.split())
        self.assertEqual(r.stdout.split(), self.PLAIN.split())
        r0 = exported_flags(self.PLAIN, ALLOW_ASSERTS="0")   # anything but 1 is not the switch
        self.assertIn("-DNDEBUG", r0.stdout.split())

    def test_undebug_stops_without_the_switch(self):
        r = exported_flags(IMAGE_FLAGS + " -UNDEBUG")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("-UNDEBUG", r.stderr)
        r1 = exported_flags(IMAGE_FLAGS + " -UNDEBUG", ALLOW_ASSERTS="1")
        self.assertEqual(r1.returncode, 0, r1.stderr)

    def test_a_command_line_value_gets_it_too(self):
        env = dict(os.environ, KOS_BASE=os.environ.get("KOS_BASE", "/nokos"), HALO2_XISO=os.environ.get("HALO2_XISO", "/noxiso"))
        r = subprocess.run([MAKE, "KOS_CFLAGS=" + self.PLAIN, "--eval", "ndebug-probe: ; @echo $$KOS_CFLAGS", "ndebug-probe"], cwd=ROOT, env=env, capture_output=True, text=True, timeout=120,
                           creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        self.assertEqual(r.stdout.split(), self.PLAIN.split() + ["-DNDEBUG"], r.stderr)

    def test_wrong_abi_keeps_its_own_message(self):
        r = parse_env("-O2 -m4-single-only -ml")   # the ABI guard speaks first
        self.assertIn(MESSAGE, r.stderr)

    def test_no_kos_flags_at_all_is_not_this_guards_business(self):
        r = parse_env("")
        self.assertNotIn("-DNDEBUG", r.stderr)
        self.assertIn("kos-abi-guard-no-such-target", r.stderr)


if __name__ == "__main__":
    unittest.main()
