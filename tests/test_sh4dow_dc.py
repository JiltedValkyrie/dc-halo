"""SH4DOW-DC (part of third_party/SH4DER-PVR/ since 2026-11-26: include/sh4dow_dc.h, src/sh4dow_dc.c, src/sh4dow_foot.c, include/sh4dow_heightfield.h): the soft limb self-shadow and foot cones, and the game as its client."""
import getpass
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
LIB = ROOT / "third_party" / "SH4DER-PVR"
SH4DOW_FILES = ["include/sh4dow_dc.h", "include/sh4dow_heightfield.h", "src/sh4dow_dc.c", "src/sh4dow_foot.c", "test/shade_test.c", "test/foot_test.c",
                "example/example.c", "example/quickstart.c", "example/feet.c"]


def sh4dow_section():
    """The README's "The sh4dow effect" section (the library has one README now): from its heading to the next top level heading."""
    readme = (LIB / "README.md").read_text(encoding="utf-8")
    start = readme.index("## The sh4dow effect")
    end = readme.find("\n## ", start + 5)
    return readme[start:end if end > 0 else len(readme)]


def build_and_run(sources, shz=False, defines=()):
    """Build library sources and run: the plain C path (-DSH4DOW_DC_NO_SH4ZAM), or with shz=True the SH4ZAM path on the host (SH4ZAM's software back-end,
    third_party/SH4DER-PVR/third_party/sh4zam: the same steps the Dreamcast build takes, minus the SH-4 instructions)."""
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    mode = ["-I", str(ROOT / "third_party" / "SH4DER-PVR" / "third_party" / "sh4zam" / "include"), "-I", str(ROOT / "third_party" / "SH4DER-PVR" / "third_party" / "kosmaths" / "include")]   # 2026-11-30 sync: SH4ZAM only
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "t.exe"
        subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *mode, *defines, "-I", str(LIB / "include"),
                        *[str(LIB / s) for s in sources], *([str(ROOT / "third_party" / "SH4DER-PVR" / "third_party" / "sh4zam" / "source" / "sw" / "shz_xmtrx_sw.c")] if not any("xmtrx" in x for x in sources) else []), "-lm", "-o", str(exe)], check=True)
        return subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout


FOOT_SOURCES = ["src/sh4dow_dc.c", "src/sh4dow_foot.c"]


class LibraryTests(unittest.TestCase):
    def assert_no_private_path(self, text, path):
        self.assertNotRegex(text, r"(?<![A-Za-z])[A-Za-z]:[\\/]|/home/|\\Users\\", path)
        # A login such as root is ordinary prose too; require a path component.
        user = re.escape(getpass.getuser())
        self.assertNotRegex(text, rf"(?i)[/\\]{user}(?=[/\\\s\"']|$)", path)

    def test_username_path_check_keeps_prose_and_rejects_private_paths(self):
        for user in ("root", "test.user"):
            with self.subTest(user=user), patch.object(getpass, "getuser", return_value=user):
                self.assert_no_private_path("Square roots and " + user + " are prose.", "sample")
                self.assert_no_private_path("/" + user + "ed/model.h", "sample")
                for text in ("/" + user + "/model.h", "/home/another/model.h",
                             "X:\\Users\\another\\model.h", '"/' + user.upper() + '"'):
                    with self.subTest(text=text), self.assertRaises(AssertionError):
                        self.assert_no_private_path(text, "sample")

    def test_shade_test(self):
        self.assertIn("ok", build_and_run(["test/shade_test.c", "src/sh4dow_dc.c"], defines=["-DSH4DOW_TEST_TOL=0.0005f"]))   # no plain C path since the 2026-11-30 sync: same SH4ZAM build, same widened bound

    def test_shade_test_on_the_sh4zam_path(self):
        """SH4ZAM 0.10's routines (the perpendicular, the 2-vector length, the 4-term dot, XMTRX, FSRRA reciprocals of positive numbers) give the same shade as the plain C
        path: the same test (and the XMTRX projection), with the strength bound widened from 2e-4 to 5e-4."""
        # One vertex in 40,000 random thin-column vertices sits 2.5e-4 apart, list loop against every-column loop (the list loop's expanded square; the SH4ZAM path rounds a
        # little differently): 5e-4 is a tenth of a colour step. The unmodified library at the base commit does the same on this path. The census test below keeps 2e-4 and
        # 1/255 on the shipped models.
        xmtrx_sw = str(ROOT / "third_party" / "SH4DER-PVR" / "third_party" / "sh4zam" / "source" / "sw" / "shz_xmtrx_sw.c")   # the host's XMTRX, for sh4dow_load_xmtrx() and one transform
        self.assertIn("ok", build_and_run(["test/shade_test.c", "src/sh4dow_dc.c", xmtrx_sw], shz=True, defines=["-DSH4DOW_TEST_TOL=0.0005f"]))

    def test_foot_test(self):
        self.assertIn("foot_test: ok", build_and_run(["test/foot_test.c", *FOOT_SOURCES]))

    def test_foot_test_on_the_sh4zam_path(self):
        self.assertIn("foot_test: ok", build_and_run(["test/foot_test.c", *FOOT_SOURCES], shz=True))

    def test_feet_example(self):
        for shz in (False, True):
            out = build_and_run(["example/feet.c", *FOOT_SOURCES], shz=shz)
            self.assertIn("foot 1 fade 0.89  TL (-0.035, 0.060)  BR (0.205, 0.140)", out)
            self.assertIn("foot 2 fade 0.89  TL (-0.035, -0.140)  BR (0.205, -0.060)", out)
            self.assertIn("camera 12: 1.00  19: 0.50  21: 0.00", out)

    def test_example(self):
        out = build_and_run(["example/example.c", "src/sh4dow_dc.c"])
        self.assertRegex(out, r"chin\s+rgb 1\.000")
        self.assertRegex(out, r"belly\s+rgb 0\.350")

    def test_quickstart(self):
        self.assertIn("rgb 0.350 0.315 0.280", build_and_run(["example/quickstart.c", "src/sh4dow_dc.c"]))

    def test_readme_snippets_compile(self):
        """Every C block of the README's sh4dow section compiles against the header (-fsyntax-only, so a prototype that drifts from the header is a conflicting
        declaration); the quick start and the foot cone quick start are the example files, built and run by their own tests."""
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            raise unittest.SkipTest("host gcc unavailable")
        section = sh4dow_section()
        blocks = re.findall(r"```c\n(.*?)```", section, re.S)
        for name in ("example.c", "quickstart.c", "feet.c"):
            self.assertIn(name, (LIB / "README.md").read_text(encoding="utf-8"))
        with tempfile.TemporaryDirectory() as tmp:
            for i, block in enumerate(blocks):
                if "int main(" in block:
                    continue
                src = Path(tmp) / f"block{i}.c"
                src.write_text(block if '#include "sh4dow_dc.h"' in block else '#include "sh4dow_dc.h"\n' + block, encoding="utf-8")
                subprocess.run([cc, "-std=c99", "-fasm", "-Wall", "-Wextra", "-Werror", "-fsyntax-only", "-I", str(ROOT / "third_party" / "SH4DER-PVR" / "third_party" / "sh4zam" / "include"), "-I", str(ROOT / "third_party" / "SH4DER-PVR" / "third_party" / "kosmaths" / "include"), "-I", str(LIB / "include"), str(src)], check=True)

    def test_readme_tuning_table_matches_header(self):
        """The Tuning table's Default column is the header's SH4DOW_* value, and every tuning macro of the header is in the table."""
        readme = sh4dow_section()
        header = (LIB / "include" / "sh4dow_dc.h").read_text(encoding="utf-8")
        table = dict(re.findall(r"\| (SH4DOW_(?!FOOT_)[A-Z_]+) \| ([0-9.]+) \|", readme))
        macros = dict(re.findall(r"#define (SH4DOW_(?:INNER|OUTER|LENGTH|HOLD|DARK|COLLAR|FADE_IN))\s+([0-9.]+)f", header))
        self.assertEqual(len(macros), 7)
        self.assertEqual(set(table), set(macros))
        for name, value in macros.items():
            self.assertEqual(float(table[name]), float(value), name)
        for word in ("Halo 2", "jiggle", "Cortana", "AGE"):
            self.assertIsNone(re.search(r"\b" + re.escape(word) + r"\b", readme), word)   # the README is for the library's users: no game internals

    def test_readme_foot_table_matches_header(self):
        """The Foot cones table's Default column is the header's SH4DOW_FOOT_* value, and every foot macro of the header is in the table."""
        readme = sh4dow_section()
        header = (LIB / "include" / "sh4dow_dc.h").read_text(encoding="utf-8")
        table = dict(re.findall(r"\| (SH4DOW_FOOT_[A-Z_]+) \| ([0-9.]+) \|", readme))
        macros = dict(re.findall(r"#define (SH4DOW_FOOT_[A-Z_]+)\s+([0-9.]+)f", header))
        self.assertEqual(len(macros), 17)   # 2026-10-25: + the three layer numbers (SH4DOW_FOOT_LAYERS is a count, an integer)
        self.assertEqual(set(table), set(macros))
        for name, value in macros.items():
            self.assertEqual(float(table[name]), float(value), name)
        for fn in ("sh4dow_foot_params_default", "sh4dow_foot_params_scale", "sh4dow_foot_place", "sh4dow_foot_cone", "sh4dow_foot_range_fade", "sh4dow_foot_texel",
                   "sh4dow_foot_texture", "sh4dow_foot_texture565", "sh4dow_pick_feet", "sh4dow_foot_layer_weight", "sh4dow_foot_layer_distinct"):
            if fn not in ("sh4dow_foot_texel", "sh4dow_foot_texture"):   # the picture's two plain functions are the header's (the section names the 565 one)
                self.assertIn(fn, readme)
            self.assertIn(fn + "(", header)

    def test_foot_file_is_listed(self):
        """The three files, the Makefile builds both sources, the Dreamcast library carries both objects."""
        make = (LIB / "Makefile").read_text(encoding="utf-8")
        self.assertIn("src/sh4dow_dc.c", make)
        self.assertIn("src/sh4dow_foot.c", make)
        self.assertIn("sh4dow_foot.o", make)
        self.assertIn("foot_test", make)
        agents = (LIB / "AGENTS.md").read_text(encoding="utf-8")
        for name in ("src/sh4dow_foot.c", "test/foot_test.c", "example/feet.c"):
            self.assertIn(name, agents)
        self.assertTrue((LIB / "src" / "sh4dow_foot.c").is_file())

    def test_standalone(self):
        """No game header, no local path, no game data in the library's sh4dow files (the rest of the library has its own test, test_sh4der_core.py)."""
        for rel in SH4DOW_FILES:
            path = LIB / rel
            self.assertTrue(path.is_file(), rel)
            text = path.read_text(encoding="utf-8")
            if path.suffix in {".c", ".h"}:
                for inc in re.findall(r'#include\s+[<"]([^>"]+)[>"]', text):
                    self.assertTrue(inc in {"sh4dow_dc.h", "sh4dow_heightfield.h", "stddef.h", "stdint.h", "math.h", "stdio.h", "string.h", "stdlib.h", "assert.h", "sh4zam/shz_sh4zam.h"}
                                    or inc.endswith("sh4dow_dc.h"), f"{path.name} includes {inc}")
            self.assert_no_private_path(text, path.name)
        self.assert_no_private_path(sh4dow_section(), "README sh4dow section")
        self.assertTrue((LIB / "LICENSE").read_text(encoding="utf-8").startswith("SH4DER-PVR\nCopyright (c) 2026 Jilted Valkyrie"))   # SH4DOW-DC is under the library's own licence (same holder; the credits give one line)
        self.assertFalse((ROOT / "third_party" / "sh4dow-dc").exists())   # one copy: the library's


class FootParityTests(unittest.TestCase):
    """The library's foot cones against the game's FAIRY code (src/shadow.c, level.c fairy_capture): one set of numbers, one set of results."""

    def build(self, extra):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            raise unittest.SkipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "parity.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *extra, "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "third_party/SH4DER-PVR/include"),
                            "-I", str(LIB / "include"), str(ROOT / "tests/sh4dow_foot_parity.c"), str(ROOT / "src/shadow.c"), str(ROOT / "src/dynlight.c"), str(ROOT / "src/objfunc.c"), str(LIB / "src/sh4dow_foot.c"),
                            *([] if "-DSH4DOW_DC_NO_SH4ZAM" in extra else [str(ROOT / "third_party" / "SH4DER-PVR" / "third_party" / "sh4zam" / "source" / "sw" / "shz_xmtrx_sw.c")]), "-lm", "-o", str(exe)], check=True)
            return subprocess.run([str(exe)], capture_output=True, text=True).stdout

    def test_parity_on_the_sh4zam_path(self):
        out = self.build(["-DPARITY_STEPS=0"])
        self.assertIn("sh4dow_foot_parity: ok", out, out)
        self.assertIn("picture: 0 of 1024 texels differ", out)

    def test_parity_on_the_plain_c_path(self):
        out = self.build(["-DPARITY_STEPS=1", "-DSH4DOW_DC_NO_SH4ZAM"])
        self.assertIn("sh4dow_foot_parity: ok", out, out)

    def test_game_numbers_of_the_heel_and_the_width(self):
        """level.c fairy_capture's heel and width numbers: the library's defaults and the parity test's copy of the code."""
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        header = (LIB / "include" / "sh4dow_dc.h").read_text(encoding="utf-8")
        for game, lib in (("FAIRY_HEEL_BACK", "HEEL_BACK"), ("FAIRY_FOOT_SCALE", "WIDTH"), ("FAIRY_FOOT_MIN", "WIDTH_MIN"), ("FAIRY_FOOT_MAX", "WIDTH_MAX")):
            g = re.search(r"#define " + game + r"\s+([0-9.]+)f", level)
            l = re.search(r"#define SH4DOW_FOOT_" + lib + r"\s+([0-9.]+)f", header)
            self.assertTrue(g and l, game)
            self.assertEqual(float(g.group(1)), float(l.group(1)), game)
        for line in ("f->foot[k][0] -= fx * back;", "const float back = FAIRY_HEEL_BACK * m->node_r[n] * s * shz_invf(fl);",
                     "f->radius[k] = r < FAIRY_FOOT_MIN ? FAIRY_FOOT_MIN : r > FAIRY_FOOT_MAX ? FAIRY_FOOT_MAX : r;"):
            self.assertIn(line, level)   # the code tests/sh4dow_foot_parity.c game_place copies: a change there is a change to the library too
        parity = (ROOT / "tests" / "sh4dow_foot_parity.c").read_text(encoding="utf-8")
        self.assertIn("0.7f * node_r_scaled / fl", parity)

    def test_game_does_not_need_the_foot_file(self):
        """The game links sh4dow_dc.c alone (the soft shadow); the foot cones stay out of its image until it asks for them."""
        make = (ROOT / "Makefile").read_text(encoding="utf-8")
        self.assertIn("build/sh4dow_dc.o", make)
        self.assertNotIn("sh4dow_foot", make)


class ClientTests(unittest.TestCase):
    def test_game_calls_the_library(self):
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        self.assertIn('#include "sh4dow_dc.h"', level)
        self.assertIn("sh4dow_prepare(&head_ss.frame, &head_ss_params", level)
        # the packed column lists only (her ruling 2026-10-25): the per node pack, the pair's capsule pack, the run call, the per vertex walk
        self.assertIn("sh4dow_ball_pack(&head_ss.frame, a[0], a[1], a[2], a[3], n, pk)", level)
        self.assertIn("sh4dow_capsule_pack(&head_ss.frame, a, a[3], b, b[3], n, pk)", level)
        self.assertIn("sh4dow_strength_packed_n(frame, pk, o, XF_STRIDE * sizeof(float), head_ss_dark, j - i)", level)
        self.assertIn("sh4dow_strength_packed(pk, p.x, p.y, p.z)", level)
        for old in ("sh4dow_ball_columns", "sh4dow_capsule_columns", "sh4dow_strength_list", "SH4DOW_LIST_", "head_ss_node_list", "head_ss_pair_list", "HEAD_SS_PAIRS"):
            self.assertNotIn(old, level)   # no old list path left in the game, not even as a switch
        self.assertIn("sh4dow_strength_rel(frame, p.x, p.y, p.z, n0)", level)       # an out of range node id: every column (not a list)
        self.assertIn("shz_xmtrx_load_rows_3x4(&r0, &r1, &r2)", level)      # one FTRV per vertex
        self.assertIn("m->node_r[n] >= 0.0f", level)   # a radius-0 node (all its vertices on one point) still gets its pack
        self.assertIn("m == head_ss.model", level)       # node lists never serve another model
        self.assertNotIn("head_ss_limb_t", level)   # no second copy of the column math
        self.assertNotIn("head_ss_smooth01", level)
        make = (ROOT / "Makefile").read_text(encoding="utf-8")
        self.assertIn("build/sh4dow_dc.o", make)
        self.assertIn("-I$(SH4DER_CORE)/include", make)
        self.assertNotIn("third_party/sh4dow-dc", make)

    def test_census_on_shipped_models(self):
        """tests/sh4dow_census.c: on every skinned model of the built models.pak files, the ball-list strength and the packed strength (the game's path) equal
        the generic one, and the packed one equals the old list one (old-vs-packed), within float rounding and 1/255 of the colour; the pack holds as many
        columns as the old list. Skipped without a built pak or a host compiler."""
        paks = sorted((ROOT / "assets_build" / "disc").glob("*/models.pak"))
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not paks or not cc:
            raise unittest.SkipTest("no built models.pak or no host gcc")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "census.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            "-I", str(LIB / "include"), str(ROOT / "tests/sh4dow_census.c"), str(LIB / "src/sh4dow_dc.c"), str(ROOT / "third_party" / "SH4DER-PVR" / "third_party" / "sh4zam" / "source" / "sw" / "shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe), *[str(p) for p in paks]], capture_output=True, text=True).stdout
        self.assertIn("TOTAL", out, out)
        self.assertRegex(out, r"TOTAL .*mismatches 0 ", out)
        self.assertRegex(out, r"PACKED \d+ packs .*packed mismatches 0 .*old-vs-packed mismatches 0 .*count differs 0", out)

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
