"""KOSMOS Maths (third_party/SH4DER-PVR/third_party/kosmaths: the submodule of the pinned SH4DER-PVR, github.com/JiltedValkyrie/kosmaths): the
library runs its own checks, and the game has one copy of it and of SH4ZAM.

third_party/SH4DER-PVR/third_party/kosmaths/tests/run_checks.py does the work, hidden and one process at a time (its header says how):
  selftest  the SH-4 interpreter of tests/sh4run against objdump and against native code
  host      every routine on SH4ZAM's software back end, strict IEEE flags and -ffast-math
  compile   sh-elf-gcc -ml -m4-single, -O2 / -O3, strict / fast-math, -Wall -Wextra -Werror
  sh4       the compiled SH-4 code of every routine run instruction by instruction in the interpreter: an unaligned load or store, a
            callee-saved register or FPSCR mode bit not restored, a cache line allocated and not filled stop the run
The cycle table (step `cycles`) is not part of the suite: it measures, it does not check.

Skips without the SH-4 compiler (KOS_CC_BASE in the environment or config/config.local), a host compiler or SH4DER-PVR's SH4ZAM. The driver is
run with --repo SH4DER-PVR's folder (it reads <repo>/third_party/sh4zam) and this repository's compilers in the environment.
Build output: build/kosmaths (ignored by git, on the repository's drive).
"""
import os
import subprocess
import sys
import unittest
from pathlib import Path

from opence_path import config_value

ROOT = Path(__file__).resolve().parents[1]
PVR = ROOT / "third_party" / "SH4DER-PVR"
LIB = PVR / "third_party" / "kosmaths"
DRIVER = LIB / "tests" / "run_checks.py"
NO_WINDOW = 0x08000000 if os.name == "nt" else 0


def sh4_gcc():
    base = config_value("KOS_CC_BASE")
    if not base:
        return None
    gcc = Path(base) / "bin" / ("sh-elf-gcc.exe" if os.name == "nt" else "sh-elf-gcc")
    return gcc if gcc.is_file() else None


@unittest.skipUnless(DRIVER.is_file(), "third_party/SH4DER-PVR/third_party/kosmaths is not in this tree")
@unittest.skipUnless((ROOT / "third_party" / "SH4DER-PVR" / "third_party" / "sh4zam" / "include").is_dir(), "third_party/SH4DER-PVR/third_party/sh4zam is not set up")
@unittest.skipUnless(sh4_gcc(), "SH-4 compiler unavailable (KOS_CC_BASE in the environment or config/config.local)")
class KosmathsTests(unittest.TestCase):
    def test_every_check_of_the_library_passes(self):
        venv = ROOT / "tools" / "bin" / "cc-venv" / "Scripts"
        env = dict(os.environ, KOS_CC_BASE=config_value("KOS_CC_BASE"), MINGW_BIN=config_value("MINGW_BIN") or os.environ.get("MINGW_BIN", ""))
        if (venv / "gcc.exe").is_file():
            env.update(CC=str(venv / "gcc.exe"), PATH=os.pathsep.join([str(venv), env.get("PATH", "")]))
        run = subprocess.run([sys.executable, str(DRIVER), "--repo", str(PVR), "--build", str(ROOT / "build" / "kosmaths"),
                              "selftest", "host", "compile", "sh4"], cwd=ROOT, capture_output=True, text=True, errors="replace", timeout=3600,
                             creationflags=NO_WINDOW, env=env)
        tail = (run.stdout + run.stderr)[-4000:]
        if run.returncode == 2 and "no host compiler" in tail:
            self.skipTest("host compiler unavailable")
        self.assertEqual(run.returncode, 0, tail)
        self.assertIn("all checks passed", run.stdout)


@unittest.skipUnless((LIB / "include" / "ksma.h").is_file(), "third_party/SH4DER-PVR is not fetched (Build fetches it: tools/fresh_deps.py)")
class Vendored(unittest.TestCase):
    def test_no_game_name_and_one_owner_line_in_the_library(self):
        """The library is written for anyone: no game name in it, and each of its own .h / .c files carries its one owner line. The third
        party's model under tests/third_party keeps its own text."""
        bad = []
        for p in sorted(LIB.rglob("*")):
            rel = p.relative_to(LIB)
            if not p.is_file() or rel.parts[:2] == ("tests", "third_party") or p.suffix not in (".h", ".c", ".py", ".md") and p.name != "LICENSE":
                continue
            text = p.read_text(encoding="utf-8", errors="replace")
            for needle in ("Halo", "halo-dce", "bipmove", "level.c", "\\author"):
                if needle in text:
                    bad.append(f"{rel.as_posix()}: {needle}")
            if p.suffix in (".h", ".c") and "Copyright (c) 2026 Jilted Valkyrie" not in text:
                bad.append(f"{rel.as_posix()}: no 'Copyright (c) 2026 Jilted Valkyrie' line")
        self.assertEqual(bad, [])

    def test_one_flat_include_folder(self):
        """The headers sit in include/ itself (#include <ksma_xform.h>), as SH4DER-PVR includes them."""
        self.assertTrue((LIB / "include" / "ksma.h").is_file())
        self.assertEqual([p.name for p in (LIB / "include").iterdir() if p.is_dir()], [])

class OneCopy(unittest.TestCase):
    """SH4ZAM and KOSMOS Maths come only from the pinned SH4DER-PVR's submodules (third_party/SH4DER-PVR/third_party/{sh4zam,kosmaths}, tools/fresh_deps.py),
    the effect library only from SH4DER-PVR itself: one pin moves all three. A second copy would let the game and the library build against
    different maths. These tests need no fetched tree, so they never skip."""
    OLD = ("third_party/sh4zam", "third_party/kosmaths", "third_party/sh4zam-dce", "third_party/sh4der-core")
    MARKERS = ("shz_sh4zam.h", "shz_cdefs.h", "ksma.h", "ksma_xform.h", "sh4der_core.h")   # without a fetched tree; with one, every header in it counts
    CODE = ("src/", "tests/", "tools/", "mk/", "launcher/", "port/", "Makefile")

    @staticmethod
    def tree_files():
        return subprocess.run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"], cwd=ROOT, capture_output=True,
                              text=True, check=True, creationflags=NO_WINDOW).stdout.split("\0")

    def test_no_old_folder_on_disk(self):
        """The folders of the old layout. An ignored one from before still counts: send it to the Recycle Bin."""
        self.assertEqual([rel for rel in self.OLD if (ROOT / rel).exists()], [])

    def test_no_second_copy_in_the_tree(self):
        """No header of either library (or of SH4DER-PVR) anywhere git tracks or would track: a copy pasted into src/ or tests/ fails here, also
        under another folder name. Ignored folders (build/, tools/bin/) are not scanned: nothing there is compiled into the game."""
        names = set(self.MARKERS)
        for inc in (PVR / "include", PVR / "third_party" / "sh4zam" / "include", LIB / "include"):
            names |= {p.name for p in inc.rglob("*.h")} if inc.is_dir() else set()
        files = [rel for rel in self.tree_files() if rel and Path(rel).name in names and (ROOT / rel).is_file()]
        self.assertEqual(files, [])

    def test_no_old_name_comes_back(self):
        """KOSMOS Maths was called SH4ZAM-DCE; its names were shz_dce_ / SHZ_DCE_ (umbrella header shz_dce.h), its folders sh4zam_dce /
        sh4zam-dce and its Makefile variable SH4ZAM_DCE, and the library no longer has forwarders for them. None may come back in any file of the tree that git tracks or would track. Kept as written: the
        dated records (docs/archive/, docs/BUILDS.md, docs/EXECUTIVEACTIONS.md), the rules file AGENTS.md, and this test."""
        kept = ("docs/archive/", "docs/BUILDS.md", "docs/EXECUTIVEACTIONS.md", "AGENTS.md", "tests/test_kosmaths.py")
        needles = ("shz_dce", "SHZ_DCE_", "sh4zam_dce", "sh4zam-dce", "$(SH4ZAM_DCE)")   # not SH4ZAM_DCE alone: the archived spec SH4ZAM_DCE_DOT3_SPEC.md keeps its file name
        bad = []
        for rel in self.tree_files():
            p = ROOT / rel
            if not rel or rel.startswith(kept) or not p.is_file():
                continue
            data = p.read_bytes()
            bad += [f"{rel}: {n}" for n in needles if n.encode() in data]
        self.assertEqual(bad, [])

    def test_the_build_and_the_tests_name_only_the_submodules(self):
        """Every path to SH4ZAM or KOSMOS Maths in code (the Makefile, mk/, src/, tests/, tools/, launcher/, port/) goes through SH4DER-PVR,
        "../third_party/..." and "$(CURDIR)/third_party/..." included, and the Makefile's defaults are SH4DER-PVR's. Only a path right after
        "SH4DER-PVR/", "$(SH4DER_PVR)/" or "SH4DER-PVR" / in a path join is inside it; tools/fresh_deps.py, tools/setup-repos.ps1 and
        tests/test_fresh_deps.py name the submodules by their place in SH4DER-PVR."""
        import re
        own = ("tests/test_kosmaths.py", "tools/fresh_deps.py", "tools/setup-repos.ps1", "tests/test_fresh_deps.py")
        rooted = re.compile(r"(?<!SH4DER-PVR/)(?<!\$\(SH4DER_PVR\)/)(?<![\w-])third_party[/\\](sh4zam|kosmaths)\b(?!\.part)|third_party[/\\]sh4der-core")
        joined = re.compile(r"""["']third_party["']\s*/\s*["'](sh4zam|kosmaths|sh4der-core)["']""")
        inside = re.compile(r"""["']SH4DER-PVR["']\s*/\s*$""")
        files = subprocess.run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard", "--", *self.CODE], cwd=ROOT, capture_output=True,
                               text=True, check=True, creationflags=NO_WINDOW).stdout.split("\0")
        bad = []
        for rel in files:
            p = ROOT / rel
            if not rel or rel in own or not p.is_file():
                continue
            text = p.read_bytes().decode("utf-8", errors="replace")
            hits = list(rooted.finditer(text)) + [m for m in joined.finditer(text) if not inside.search(text[max(0, m.start() - 40):m.start()])]
            bad += [f"{rel}:{text.count(chr(10), 0, m.start()) + 1}: {m.group(0)}" for m in hits]
        self.assertEqual(bad, [])
        mk = (ROOT / "Makefile").read_text(encoding="utf-8")
        for line in ("SH4DER_PVR ?= third_party/SH4DER-PVR", "SH4ZAM ?= $(SH4DER_PVR)/third_party/sh4zam", "KOSMATHS ?= $(SH4DER_PVR)/third_party/kosmaths",
                     "SH4DER_CORE = $(SH4DER_PVR)"):
            self.assertIn(line, mk)
        self.assertIn("SHZ_DIR ?= third_party/SH4DER-PVR/third_party/sh4zam", (ROOT / "tools" / "sh4zam_lib.mk").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
