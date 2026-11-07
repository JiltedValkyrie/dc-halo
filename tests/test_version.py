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


def ints(prefix):
    h = (ROOT / "src/version.h").read_text(encoding="utf-8")
    return tuple(int(re.search(r"#define %s_%s (\d+)" % (prefix, k), h).group(1)) for k in ("MAJOR", "MINOR", "PATCH"))


def spelled(major, minor, patch):
    """F-MP-VERSION (her 2026-11-03): the percent is the number, two digits: 0,5,5 -> "0.55", 1,0,0 -> "1.00" (version.h HALO_VERSION_SHOWN)."""
    n = major * 100 + 10 * minor + patch
    return "%d.%02d" % (n // 100, n % 100)


class PythonSpellingPinTests(unittest.TestCase):
    """The image names (tools/build_number.py) and the screen (version.h HALO_VERSION_SHOWN, spelled() above) say the same version: 0.55 / 0.15 / 1.00."""

    def test_build_number_spelling_is_the_screen_spelling(self):
        import sys
        sys.path.insert(0, str(ROOT / "tools"))
        import build_number as bn
        self.assertEqual(bn.version(), spelled(*ints("HALO_VERSION")))
        self.assertEqual(bn.mp_version(), spelled(*ints("HALO_MP_VERSION")))
        for triple, shown in (((0, 5, 5), "0.55"), ((0, 1, 5), "0.15"), ((1, 0, 0), "1.00")):
            self.assertEqual(spelled(*triple), shown)
            self.assertEqual(bn.spell(bn.percent_of(".".join(map(str, triple)))), shown)
            self.assertEqual(bn.key(shown), shown)

    def test_launcher_accepts_the_shown_spelling_in_every_image_name(self):
        import sys
        sys.path.insert(0, str(ROOT / "launcher"))
        import launcher
        v, mp = spelled(*ints("HALO_VERSION")), spelled(*ints("HALO_MP_VERSION"))
        for content, name in (("campaign", f"halo-dce-v{v}-b3.cdi"), ("multiplayer", f"halo-dce-v{v}-b3-mp{mp}-PARITYTEST.cdi"), ("both", f"halo-dce-v{v}-b3-full-mp{mp}.cdi")):
            self.assertRegex(name, launcher.IMAGE_NAMES[content])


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

    def compiled(self, body, *args):
        """A host program with version.h and `body`: its stdout for each argument."""
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "s.c").write_text('#include <stdio.h>\n#include "version.h"\n' + body, encoding="utf-8")
            exe = Path(tmp) / "s.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(Path(tmp) / "s.c"), "-o", str(exe)], check=True)
            return [subprocess.run([str(exe), a], capture_output=True, text=True, check=True).stdout.strip() for a in args]

    def shown(self, which, *full):
        """menu_draw.c version_text, compiled alone: what the pages draw for each halo_version_string() text ("" when it parses nothing)."""
        draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        i = draw.index("enum { VERSION_CAMPAIGN")
        fn = draw[i:draw.index("\n}\n", draw.index("static int version_text(", i)) + 3]
        return self.compiled('typedef struct { const char *version; } menu_draw_info_t;\n' + fn +
                             'int main(int c, char **a) { char o[40]; menu_draw_info_t i = { a[1] }; (void)c; puts(version_text(&i, %s, o, sizeof(o)) ? o : ""); return 0; }\n' % which, *full)

    def test_shown_short(self):
        """F-VERSION-VV, F-MP-VERSION (her 2026-11-03): one version at a time, the percent as the number: "v0.55 b6" on the campaign's pages, "MP 0.15 b6" on
        MULTIPLAYER's, both on the title; the numbers come from version.h, only the build number from the string (its Debug Mode form too)."""
        c, mp = spelled(*ints("HALO_VERSION")), spelled(*ints("HALO_MP_VERSION"))
        full = ("v0.5.3 Build 7 (abc1234)", "v0.5.3 Build 12 Debug Mode (abc1234-dirty)", "v0.10.12 Build 1234567 (abc1234)")
        self.assertEqual(self.shown("VERSION_CAMPAIGN", *full), [f"v{c} b7", f"v{c} b12", f"v{c} b1234567"])
        self.assertEqual(self.shown("VERSION_MP", *full), [f"MP {mp} b7", f"MP {mp} b12", f"MP {mp} b1234567"])
        self.assertEqual(self.shown("VERSION_BOTH", *full), [f"v{c} b7  MP {mp}", f"v{c} b12  MP {mp}", f"v{c} b1234567  MP {mp}"])
        self.assertEqual(self.shown("VERSION_BOTH", "0.5.3 Build 7 (abc1234)", "v0.5.3 b7", "vX Build 7"), ["", "", ""])   # nothing parsed: nothing drawn (test_the_real_string_is_shown keeps that from happening)

    def test_the_real_string_is_shown(self):
        """halo_version_string() as version.c makes it (release and no-git) parses: a format change that version_text cannot read fails here, not silently on screen."""
        release = run(["-DHALO_BUILD_NUMBER=12", '-DHALO_BUILD_HASH="d68b288"'])[0]
        nogit = run([])[0]
        c = spelled(*ints("HALO_VERSION"))
        self.assertEqual(self.shown("VERSION_CAMPAIGN", release, nogit), [f"v{c} b12", f"v{c} b0"])
        self.assertNotIn("HALO_MP", (ROOT / "src/version.c").read_text(encoding="utf-8"))   # halo_version_string / halo_version_long keep "0.5.5" (menu_net.c hash, launcher log tag)
        self.assertNotIn("HALO_VERSION_SHOWN", (ROOT / "src/version.c").read_text(encoding="utf-8"))

    def test_spelling_is_the_percent(self):
        """F-MP-VERSION (her 2026-11-03): version.h HALO_VERSION_SHOWN, the one helper: 0,5,5 -> 0.55 (10*5+5), MP 0,1,5 -> 0.15, 1,0,0 -> v1.00; spelled() here agrees."""
        cases = ((0, 5, 5), (0, 1, 5), (1, 0, 0), (0, 0, 1), (0, 9, 9))
        body = "".join('    puts(HALO_VERSION_SHOWN(%d, %d, %d));\n' % t for t in cases)
        body += '    puts(HALO_VERSION_SHOWN(HALO_VERSION_MAJOR, HALO_VERSION_MINOR, HALO_VERSION_PATCH));\n    puts(HALO_VERSION_SHOWN(HALO_MP_VERSION_MAJOR, HALO_MP_VERSION_MINOR, HALO_MP_VERSION_PATCH));\n'
        got = self.compiled('int main(void) {\n' + body + '    return 0;\n}\n', "")[0].splitlines()
        cases += (ints("HALO_VERSION"), ints("HALO_MP_VERSION"))
        self.assertEqual(got, [spelled(*t) for t in cases])
        self.assertEqual(got[:5], ["0.55", "0.15", "1.00", "0.01", "0.99"])
        self.assertEqual(spelled(0, 5, 5), "0.%d" % (10 * 5 + 5))

    def test_drawn_on_title_and_pause(self):
        main = (ROOT / "src/main.c").read_text(encoding="utf-8")
        draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        self.assertIn("halo_version_string()", main)                                   # main.c hands the string to the pages
        self.assertIn("if (version_w) mw_text_right(", draw)       # the footer line draws it at the right
        self.assertIn('footer(p, NULL, 0, NULL, 1);', draw)                             # the title page asks for it (F-TITLE-LOCKUP: no name line, the lockup carries it)
        self.assertIn("footer(p, hints_pause, 2, NULL, 0);", draw)                     # the pause page: no version in its footer (F-MENU-REDO: the headers carry it, draw_version)
        self.assertNotIn("draw_version", draw)                                          # #44: one rule, no header copy
        self.assertEqual(len(re.findall(r"footer\(p, [^;]*, 1\);", draw)), 1)          # only the title page puts it in the footer
        self.assertIn("version_text(info, VERSION_BOTH,", draw)                        # F-MP-VERSION: the title carries both, dim
        self.assertIn("m->page == PAGE_MP || m->page == PAGE_MP_HUB || m->page == PAGE_MP_KIND || m->page == PAGE_MP_CUSTOM || menu_mp_opt_page(m->page) || menu_mp_net_page(m->page) || m->mp_pause", draw)   # MULTIPLAYER's pages (the hub, FIND MATCH / LOCAL (LAN), SET UP MATCH, CUSTOMISE, GAME OPTIONS, HOST / JOIN) and any page over a match pause: MP; MAIN stays campaign
        # #44 (Gouache): every panel page, campaign and MULTIPLAYER alike, the footer's right end: hint font, slate, 24 px margin, 32 px clear of the hints or dropped
        self.assertIn("#define FOOT_VERSION_MARGIN 24", draw)
        self.assertIn("#define FOOT_VERSION_CLEAR 32", draw)
        self.assertIn("if (version_w && used + FOOT_VERSION_CLEAR <= PANEL_PAGE_W - FOOT_VERSION_MARGIN - version_w)", draw)
        self.assertIn("mw_text_right(s, MW_FONT_SMALL, PANEL_PAGE_W - FOOT_VERSION_MARGIN, PANEL_FOOT_BASE, version, MW_MUTE, 100);", draw)
        self.assertNotIn("112 + 22, version", draw)

    def test_mp_version_is_its_percent(self):
        """F-MP-VERSION: the MULTIPLAYER version by the same rule (10*M + P percent, one digit each; "MP 0.15"), set by hand by dc-halo-lead, a label: no counter of its own."""
        major, minor, patch = ints("HALO_MP_VERSION")
        self.assertEqual(major, 0)
        self.assertTrue(0 <= minor <= 9 and 0 <= patch <= 9)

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
        self.assertEqual(self.bn.next_build("0.35", text), 3)   # the percent spelling is the same key as the triple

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
            rows = [l for l in builds.read_text(encoding="utf-8").splitlines() if l.startswith("| 0.35 |")]   # a new row is the percent spelling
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
