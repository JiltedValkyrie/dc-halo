"""SH4DOW-DC (sh4dow-dc/): the standalone soft limb self-shadow library, and the game as its client."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LIB = ROOT / "sh4dow-dc"


def build_and_run(sources):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "t.exe"
        subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-DSH4DOW_DC_NO_SH4ZAM", "-I", str(LIB / "include"),
                        *[str(LIB / s) for s in sources], "-lm", "-o", str(exe)], check=True)
        return subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout


class LibraryTests(unittest.TestCase):
    def test_shade_test(self):
        self.assertIn("ok", build_and_run(["test/shade_test.c", "src/sh4dow_dc.c"]))

    def test_example(self):
        out = build_and_run(["example/example.c", "src/sh4dow_dc.c"])
        self.assertRegex(out, r"chin\s+rgb 1\.000")
        self.assertRegex(out, r"belly\s+rgb 0\.350")

    def test_standalone(self):
        """No game header, no local path, no game data in the library."""
        for path in LIB.rglob("*"):
            if not path.is_file() or path.suffix not in {".c", ".h", ".md", ""}:
                continue
            text = path.read_text(encoding="utf-8")
            if path.suffix in {".c", ".h"}:
                for inc in re.findall(r'#include\s+[<"]([^>"]+)[>"]', text):
                    self.assertTrue(inc in {"sh4dow_dc.h", "stddef.h", "stdint.h", "math.h", "stdio.h", "sh4zam/shz_sh4zam.h"}
                                    or inc.endswith("sh4dow_dc.h"), f"{path.name} includes {inc}")
            self.assertNotRegex(text, r"(?<![A-Za-z])[A-Za-z]:[\\/]|/home/|\\Users\\|jilte", path.name)
        self.assertTrue((LIB / "LICENSE").is_file())


class ClientTests(unittest.TestCase):
    def test_game_calls_the_library(self):
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        self.assertIn('#include "sh4dow_dc.h"', level)
        self.assertIn("sh4dow_prepare(&head_ss.frame, &head_ss_params", level)
        self.assertIn("sh4dow_strength(&head_ss.frame, &axes", level)
        self.assertNotIn("head_ss_limb_t", level)   # no second copy of the column math
        self.assertNotIn("head_ss_smooth01", level)
        make = (ROOT / "Makefile").read_text(encoding="utf-8")
        self.assertIn("build/sh4dow_dc.o", make)
        self.assertIn("-I$(SH4DOW_DC)/include", make)

    def test_game_numbers_are_the_library_defaults(self):
        """The game's HEAD_SS_* tuning and the library's shipped numbers stay one set."""
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        header = (LIB / "include" / "sh4dow_dc.h").read_text(encoding="utf-8")
        pairs = {"INNER": "INNER", "OUTER": "OUTER", "LENGTH": "LENGTH", "HOLD": "HOLD", "DARK": "DARK", "COLLAR": "COLLAR", "TOP": "FADE_IN"}
        for game, lib in pairs.items():
            g = re.search(r"#define HEAD_SS_" + game + r"\s+([0-9.]+)f", level)
            l = re.search(r"#define SH4DOW_" + lib + r"\s+([0-9.]+)f", header)
            self.assertTrue(g and l, game)
            self.assertEqual(float(g.group(1)), float(l.group(1)), game)


if __name__ == "__main__":
    unittest.main()
