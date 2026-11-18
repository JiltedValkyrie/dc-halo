"""SH4ZAM-DCE (third_party/sh4zam-dce): the sister include of SH4ZAM runs its own checks.

third_party/sh4zam-dce/tests/run_checks.py does the work, hidden and one process at a time (its header says how):
  selftest  the SH-4 interpreter of tests/sh4run against objdump and against native code
  host      every routine on SH4ZAM's software back end, strict IEEE flags and -ffast-math
  compile   sh-elf-gcc -ml -m4-single, -O2 / -O3, strict / fast-math, -Wall -Wextra -Werror
  sh4       the compiled SH-4 code of every routine run instruction by instruction in the interpreter: an unaligned load or store, a
            callee-saved register or FPSCR mode bit not restored, a cache line allocated and not filled stop the run
The cycle ESTIMATE table (step `cycles`) is not part of the suite: it measures, it does not check.

Skips without the SH-4 compiler (KOS_CC_BASE in the environment or config/config.local), a host compiler or third_party/sh4zam.
Build output: build/sh4zam-dce (ignored by git, on the repository's drive).
"""
import os
import subprocess
import sys
import unittest
from pathlib import Path

from opence_path import config_value

ROOT = Path(__file__).resolve().parents[1]
DRIVER = ROOT / "third_party" / "sh4zam-dce" / "tests" / "run_checks.py"
NO_WINDOW = 0x08000000 if os.name == "nt" else 0


def sh4_gcc():
    base = config_value("KOS_CC_BASE")
    if not base:
        return None
    gcc = Path(base) / "bin" / ("sh-elf-gcc.exe" if os.name == "nt" else "sh-elf-gcc")
    return gcc if gcc.is_file() else None


@unittest.skipUnless(DRIVER.is_file(), "third_party/sh4zam-dce is not in this tree")
@unittest.skipUnless((ROOT / "third_party" / "sh4zam" / "include").is_dir(), "third_party/sh4zam is not set up")
@unittest.skipUnless(sh4_gcc(), "SH-4 compiler unavailable (KOS_CC_BASE in the environment or config/config.local)")
class Sh4zamDceTests(unittest.TestCase):
    def test_every_check_of_the_library_passes(self):
        run = subprocess.run([sys.executable, str(DRIVER), "--repo", str(ROOT), "--build", str(ROOT / "build" / "sh4zam-dce"),
                              "selftest", "host", "compile", "sh4"], cwd=ROOT, capture_output=True, text=True, errors="replace", timeout=3600,
                             creationflags=NO_WINDOW)
        tail = (run.stdout + run.stderr)[-4000:]
        if run.returncode == 2 and "no host compiler" in tail:
            self.skipTest("host compiler unavailable")
        self.assertEqual(run.returncode, 0, tail)
        self.assertIn("all checks passed", run.stdout)

    def test_no_game_name_or_author_line_in_the_library(self):
        """The library is written for anyone, and its credit is SH4ZAM's alone (her order, 2026-11-18): no other copyright or author line."""
        lib = ROOT / "third_party" / "sh4zam-dce"
        bad = []
        for p in sorted(lib.rglob("*")):
            if not p.is_file() or "third_party" in p.relative_to(lib).parts or p.suffix not in (".h", ".c", ".py", ".md") and p.name != "LICENSE":
                continue
            text = p.read_text(encoding="utf-8", errors="replace")
            for needle in ("Halo", "halo-dce", "bipmove", "level.c", "\\author", "Valkyrie"):
                if needle in text:
                    bad.append(f"{p.relative_to(ROOT).as_posix()}: {needle}")
            if p.suffix in (".h", ".c") and "Based on SH4ZAM by Falco Girgis" not in text:
                bad.append(f"{p.relative_to(ROOT).as_posix()}: no 'Based on SH4ZAM by Falco Girgis' line")
        self.assertEqual(bad, [])


if __name__ == "__main__":
    unittest.main()
