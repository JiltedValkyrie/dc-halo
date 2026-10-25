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

    def test_quickstart(self):
        self.assertIn("rgb 0.350 0.315 0.280", build_and_run(["example/quickstart.c", "src/sh4dow_dc.c"]))

    def test_readme_snippets_compile(self):
        """Every C block of the README compiles against the header: the quick start block is example/quickstart.c itself (built and run), the
        prototype block is compiled with -fsyntax-only so a prototype that drifts from the header is a conflicting declaration."""
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            raise unittest.SkipTest("host gcc unavailable")
        readme = (LIB / "README.md").read_text(encoding="utf-8")
        blocks = re.findall(r"```c\n(.*?)```", readme, re.S)
        self.assertGreaterEqual(len(blocks), 2)
        mains = [b for b in blocks if "int main(" in b]
        self.assertEqual(len(mains), 1)
        self.assertEqual(mains[0].rstrip(), (LIB / "example" / "quickstart.c").read_text(encoding="utf-8").rstrip())
        with tempfile.TemporaryDirectory() as tmp:
            for i, block in enumerate(blocks):
                if block is mains[0]:
                    continue
                src = Path(tmp) / f"block{i}.c"
                src.write_text(block if '#include "sh4dow_dc.h"' in block else '#include "sh4dow_dc.h"\n' + block, encoding="utf-8")
                subprocess.run([cc, "-std=c99", "-Wall", "-Wextra", "-Werror", "-fsyntax-only", "-DSH4DOW_DC_NO_SH4ZAM", "-I", str(LIB / "include"), str(src)], check=True)

    def test_readme_tuning_table_matches_header(self):
        """The Tuning table's Default column is the header's SH4DOW_* value, and every tuning macro of the header is in the table."""
        readme = (LIB / "README.md").read_text(encoding="utf-8")
        header = (LIB / "include" / "sh4dow_dc.h").read_text(encoding="utf-8")
        table = dict(re.findall(r"\| (SH4DOW_[A-Z_]+) \| ([0-9.]+) \|", readme))
        macros = dict(re.findall(r"#define (SH4DOW_(?:INNER|OUTER|LENGTH|HOLD|DARK|COLLAR|FADE_IN))\s+([0-9.]+)f", header))
        self.assertEqual(len(macros), 7)
        self.assertEqual(set(table), set(macros))
        for name, value in macros.items():
            self.assertEqual(float(table[name]), float(value), name)
        for word in ("Halo 2", "jiggle", "Cortana", "AGE"):
            self.assertIsNone(re.search(r"\b" + re.escape(word) + r"\b", readme), word)   # the README is for the library's users: no game internals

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
        self.assertIn("sh4dow_ball_columns(&head_ss.frame", level)            # the per node lists
        self.assertIn("sh4dow_strength_list(frame, p.x, p.y, p.z, list, n)", level)   # the fast loop
        self.assertIn("sh4dow_strength_rel(frame, p.x, p.y, p.z, n0)", level)       # a blended vertex: every column
        self.assertIn("shz_xmtrx_load_rows_3x4(&r0, &r1, &r2)", level)      # one FTRV per vertex
        self.assertIn("m->node_r[n] >= 0.0f", level)   # a radius-0 node (all its vertices on one point) still gets its list
        self.assertIn("m == head_ss.model", level)       # node lists never serve another model
        self.assertNotIn("head_ss_limb_t", level)   # no second copy of the column math
        self.assertNotIn("head_ss_smooth01", level)
        make = (ROOT / "Makefile").read_text(encoding="utf-8")
        self.assertIn("build/sh4dow_dc.o", make)
        self.assertIn("-I$(SH4DOW_DC)/include", make)

    def test_census_on_shipped_models(self):
        """tests/sh4dow_census.c: on every skinned model of the built models.pak files, the ball-list strength equals the generic one (within float
        rounding and 1/255 of the colour), and the visit census prints. Skipped without a built pak or a host compiler."""
        paks = sorted((ROOT / "assets_build" / "disc").glob("*/models.pak"))
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not paks or not cc:
            raise unittest.SkipTest("no built models.pak or no host gcc")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "census.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"),
                            "-I", str(LIB / "include"), str(ROOT / "tests/sh4dow_census.c"), str(LIB / "src/sh4dow_dc.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe), *[str(p) for p in paks]], capture_output=True, text=True).stdout
        self.assertIn("TOTAL", out, out)
        self.assertRegex(out, r"mismatches 0 ", out)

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
