"""The build version (src/version.h, src/version.c, Makefile VERSION_STAMP): the SemVer core, the generated build number and hash, the no-git
fallback, and where it is drawn (main.c draw_menu: the title and the pause page)."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def run(defines):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "t.exe"
        subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), *defines,
                        str(ROOT / "tests/version_test.c"), str(ROOT / "src/version.c"), "-o", str(exe)], check=True)
        return subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.splitlines()


def core():
    h = (ROOT / "src/version.h").read_text(encoding="utf-8")
    return ".".join(re.search(r"#define HALO_VERSION_%s (\d+)" % k, h).group(1) for k in ("MAJOR", "MINOR", "PATCH"))


class VersionTests(unittest.TestCase):
    def test_format(self):
        short, long = run(["-DHALO_BUILD_NUMBER=12", '-DHALO_BUILD_HASH="d68b288"'])
        self.assertEqual(short, "v%s Build 12 (d68b288)" % core())   # her style 2026-10-26: v0.3.5 Build 12 (hash)
        self.assertEqual(long, "Halo: DCE %s+12.d68b288" % core())
        self.assertRegex(short, r"^v\d+\.\d\.\d Build [1-9]\d* \([0-9a-f]{7}\)$")

    def test_dirty(self):
        short, long = run(["-DHALO_BUILD_NUMBER=412", '-DHALO_BUILD_HASH="d68b288-dirty"'])
        self.assertTrue(short.endswith(" Build 412 (d68b288-dirty)"))
        self.assertTrue(long.endswith("+412.d68b288-dirty"))

    def test_no_git_fallback(self):
        short, long = run([])
        self.assertEqual(short, "v%s Build 0 (nogit)" % core())
        self.assertEqual(long, "Halo: DCE %s+0.nogit" % core())

    def test_makefile_stamps_version_o_only(self):
        mk = (ROOT / "Makefile").read_text(encoding="utf-8")
        self.assertIn("tools/build_number.py next", mk)
        self.assertNotIn("rev-list --count", mk)   # a commit is not a build (user 2026-10-26)
        self.assertIn("git rev-parse --short=7 HEAD", mk)
        self.assertIn("build/version.o: EXTRA_CFLAGS += -include $(VERSION_STAMP)", mk)
        compiles = re.findall(r"kos-cc \$\(OPTFLAGS\)[^\n]*", mk)   # the object rules (c8ea6d3: OPTFLAGS replaced the literal -O2)
        self.assertTrue(compiles)
        for line in compiles:
            self.assertNotIn("HALO_BUILD_NUMBER", line)   # never on every object

    def test_shown_short(self):
        """F-VERSION-VV: the screen's version_text: "v0.5.3 b6", one v, whatever follows the number."""
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        i = draw.index("static int version_text(")
        fn = draw[i:draw.index("\n}\n", i) + 3]
        src = ('#include <stdio.h>\ntypedef struct { const char *version; } menu_draw_info_t;\n' + fn +
               'int main(int c, char **a) { char o[40]; menu_draw_info_t i = { a[1] }; (void)c; if (version_text(&i, o, sizeof(o))) puts(o); return 0; }\n')
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "s.c").write_text(src, encoding="utf-8")
            exe = Path(tmp) / "s.exe"
            subprocess.run([cc, "-std=c11", str(Path(tmp) / "s.c"), "-o", str(exe)], check=True)
            for full, short in (("v0.5.3 Build 7 (abc1234)", "v0.5.3 b7"), ("v0.5.3 Build 12 Debug Mode (abc1234-dirty)", "v0.5.3 b12")):
                self.assertEqual(subprocess.run([str(exe), full], capture_output=True, text=True, check=True).stdout.strip(), short)

    def test_drawn_on_title_and_pause(self):
        main = (ROOT / "src/main.c").read_text(encoding="utf-8")
        draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        self.assertIn("halo_version_string()", main)                                   # main.c hands the string to the pages
        self.assertIn("if (version_w) mw_text_right(", draw)       # the footer line draws it at the right
        self.assertIn('footer(p, NULL, 0, "HALO: DREAMCAST EVOLVED", 1);', draw)       # the title page asks for it
        self.assertIn("footer(p, hints_pause, 2, NULL, 0);", draw)                     # the pause page: no version in its footer (F-MENU-REDO: the headers carry it, draw_version)
        self.assertIn("draw_version(p);", draw)
        self.assertEqual(len(re.findall(r"footer\(p, [^;]*, 1\);", draw)), 1)          # only the title page puts it in the footer

    def test_version_is_campaign_percent(self):
        """v0.M.P = 10*M + P percent of the campaign (her ruling 2026-10-26): one digit each, v0.3.5 is 35 %."""
        h = (ROOT / "src/version.h").read_text(encoding="utf-8")
        major, minor, patch = (int(re.search(r"#define HALO_VERSION_%s (\d+)" % k, h).group(1)) for k in ("MAJOR", "MINOR", "PATCH"))
        self.assertEqual(major, 0)   # 1.0.0 is the whole campaign
        self.assertTrue(0 <= minor <= 9 and 0 <= patch <= 9)


class BuildNumberTests(unittest.TestCase):
    """A build is one image made: docs/BUILDS.md rows, highest for this version + 1, fresh at 1 when the version changes."""

    def setUp(self):
        import sys
        sys.path.insert(0, str(ROOT / "tools"))
        import build_number
        self.bn = build_number

    def test_next_counts_images_per_version(self):
        text = """| Version | Build |
|---|---|
| 0.3.5 | 1 | a | x.cdi | s | d |
| 0.3.5 | 2 | b | y.cdi | s | d |
| 0.3.4 | 9 | c | z.cdi | s | d |
"""
        self.assertEqual(self.bn.next_build("0.3.5", text), 3)
        self.assertEqual(self.bn.next_build("0.3.6", text), 1)   # a new version starts fresh
        self.assertEqual(self.bn.next_build("0.3.4", text), 10)
        self.assertEqual(self.bn.next_build("0.3.5", ""), 1)

    def test_record_appends_one_row_and_the_next_moves(self):
        with tempfile.TemporaryDirectory() as tmp:
            builds = Path(tmp) / "BUILDS.md"
            builds.write_text(self.bn.HEADER, encoding="utf-8")
            cdi = Path(tmp) / "img.cdi"
            cdi.write_bytes(b"halo")
            old, old_stamp = self.bn.BUILDS, self.bn.stamped
            self.bn.BUILDS, self.bn.stamped = builds, lambda: (None, None)   # no real build/version_stamp.h in the test
            try:
                n1 = self.bn.record(cdi, "abc1234", "0.3.5", "2026-10-26")
                n2 = self.bn.record(cdi, "abc1235", "0.3.5", "2026-10-26")
                self.assertEqual((n1, n2, self.bn.next_build("0.3.5")), (1, 2, 3))
            finally:
                self.bn.BUILDS, self.bn.stamped = old, old_stamp
            rows = [l for l in builds.read_text(encoding="utf-8").splitlines() if l.startswith("| 0.3.5 |")]
            self.assertEqual(len(rows), 2)
            self.assertIn("img.cdi", rows[0])

    def test_checked_in_record_has_the_header(self):
        self.assertIn("| Version | Build | Commit | Image | sha256 | Date |", (ROOT / "docs/BUILDS.md").read_text(encoding="utf-8"))

    def test_disc_refuses_existing_output_before_writing(self):
        shell = shutil.which("sh")
        if not shell:
            self.skipTest("needs a POSIX shell for the disc recipe")
        makefile = (ROOT / "Makefile").read_text(encoding="utf-8")
        # Execute the actual first recipe command, without building assets or a disc.
        recipe = makefile.split("\ndisc:", 1)[1].splitlines()[1].lstrip("\t@")
        command = recipe.replace("$(CDI_OUT)", "$CDI_OUT")
        with tempfile.TemporaryDirectory() as tmp:
            image = Path(tmp) / "numbered image.cdi"
            env = dict(os.environ, CDI_OUT=image.name)
            absent = subprocess.run([shell, "-c", command], cwd=tmp, env=env, capture_output=True, text=True)
            self.assertEqual(absent.returncode, 0, absent.stdout + absent.stderr)
            self.assertFalse(image.exists())
            image.write_bytes(b"existing image must survive")
            present = subprocess.run([shell, "-c", command], cwd=tmp, env=env, capture_output=True, text=True)
            self.assertNotEqual(present.returncode, 0)
            self.assertIn("an image is never overwritten", present.stdout)
            self.assertEqual(image.read_bytes(), b"existing image must survive")


if __name__ == "__main__":
    unittest.main()
