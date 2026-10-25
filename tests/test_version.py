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
        short, long = run(["-DHALO_BUILD_NUMBER=68", '-DHALO_BUILD_HASH="d68b288"'])
        self.assertEqual(short, "v%s build 68 d68b288" % core())
        self.assertEqual(long, "Halo: DCE %s+68.d68b288" % core())
        self.assertRegex(short, r"^v\d+\.\d+\.\d+ build [1-9]\d* [0-9a-f]{7}$")

    def test_dirty(self):
        short, long = run(["-DHALO_BUILD_NUMBER=412", '-DHALO_BUILD_HASH="d68b288-dirty"'])
        self.assertTrue(short.endswith(" build 412 d68b288-dirty"))
        self.assertTrue(long.endswith("+412.d68b288-dirty"))

    def test_no_git_fallback(self):
        short, long = run([])
        self.assertEqual(short, "v%s build 0 nogit" % core())
        self.assertEqual(long, "Halo: DCE %s+0.nogit" % core())

    def test_makefile_stamps_version_o_only(self):
        mk = (ROOT / "Makefile").read_text(encoding="utf-8")
        self.assertIn("git rev-list --count HEAD", mk)
        self.assertIn("git rev-parse --short=7 HEAD", mk)
        self.assertIn("build/version.o: EXTRA_CFLAGS += -include $(VERSION_STAMP)", mk)
        compiles = re.findall(r"kos-cc \$\(OPTFLAGS\)[^\n]*", mk)   # the object rules (c8ea6d3: OPTFLAGS replaced the literal -O2)
        self.assertTrue(compiles)
        for line in compiles:
            self.assertNotIn("HALO_BUILD_NUMBER", line)   # never on every object

    def test_drawn_on_title_and_pause(self):
        main = (ROOT / "src/main.c").read_text(encoding="utf-8")
        draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        self.assertIn("halo_version_string()", main)                                   # main.c hands the string to the pages
        self.assertIn("if (version_w) mw_text_right(", draw)       # the footer line draws it at the right
        self.assertIn('footer(p, NULL, 0, "HALO: DREAMCAST EVOLVED", 1);', draw)       # the title page asks for it
        self.assertIn("footer(p, hints_pause, 2, NULL, 1);", draw)                     # the pause page asks for it
        self.assertEqual(len(re.findall(r"footer\(p, [^;]*, 1\);", draw)), 2)          # no other page does


if __name__ == "__main__":
    unittest.main()
