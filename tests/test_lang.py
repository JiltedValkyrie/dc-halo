"""F-LANG-TABLE (her order 2026-11-13: PT-BR first, the full menu and subtitles; phase 1 = the English table, byte for byte the old text).

* src/lang_en.json and the generated src/lang_en.inc agree, ids are unique, every "c" literal reads its "text".
* tests/lang_test.c: T() of every id is the table's English entry with the json's text; a language with no table reads English.
* English is byte-identical: the menu harnesses (tests/menu_overlap_test.c with MENU_TEXT_DUMP: every rect, text, glow of every page / row / state, three
  builds; tests/menu_draw_render.c: the PPM shots, both themes) are built from this tree and from this tree with every migrated file put back to its
  literals (tools/lang_strings.py restore), and their output must be the same bytes.
* Per migration patch (not in the suite: it needs the commit before the patch): LANG_PROVE_BASE=<commit> runs the source proof, every migrated file put
  back equals that commit's file.
Nothing here touches a user directory: the builds live in temporary directories."""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import lang_strings as ls  # noqa: E402

PACK = ROOT / "assets_build" / "menu" / "fonts.pak"
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")
OVERLAP_SRC = ("menu_draw.c", "menu_widgets.c", "font.c", "menu.c", "controls.c", "map.c", "video_costs.c", "lang.c")
RENDER_SRC = ("menu_draw.c", "menu_widgets.c", "menu_sink_frame.c", "font.c", "menu.c", "controls.c", "map.c", "video_costs.c", "lang.c")


def compiler():
    return shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)


def env_of(cc):
    env = dict(os.environ)
    env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")
    return env


def migrated_files():
    return sorted({r["file"] for r in ls.load()})


class TableTests(unittest.TestCase):
    def test_inc_is_generated_from_the_json(self):
        self.assertEqual(ls.INC.read_text(encoding="utf-8"), ls.inc_text(ls.load()), "python tools/lang_strings.py gen")

    def test_rows(self):
        rows = ls.load()
        self.assertTrue(rows)
        self.assertEqual(len({r["id"] for r in rows}), len(rows))
        for r in rows:
            self.assertRegex(r["id"], r"^[A-Z][A-Z0-9_]*$")
            self.assertEqual(ls.c_decode(r["c"]).decode("latin-1"), r["text"], r["id"])
            self.assertTrue((ROOT / r["file"]).exists(), r["file"])
            self.assertRegex((ROOT / r["file"]).read_text(encoding="utf-8"), rf"\bSTR_{r['id']}\b", f"{r['id']}: no call site or table entry in {r['file']}")

    def test_every_call_site_names_a_row(self):
        ids = {r["id"] for r in ls.load()}
        for path in (ROOT / "src").rglob("*.c"):
            for m in re.finditer(r"\bT\(STR_([A-Z0-9_]+)\)", path.read_text(encoding="utf-8", errors="replace")):
                self.assertIn(m.group(1), ids, f"{path.name}: T(STR_{m.group(1)}) has no row")
                self.assertIn(path.relative_to(ROOT).as_posix(), migrated_files(), f"{path.name} uses T() but no row names the file")

    def test_restore_puts_a_table_back(self):
        rows = [{"id": "A_B", "c": '"A B"'}, {"id": "C", "c": '"C"'}]
        with tempfile.TemporaryDirectory() as d:
            f = Path(d) / "x.c"
            f.write_text('#include "lang.h"\nstatic const str_id_t n[2] = { STR_A_B, STR_C };\nstruct { str_id_t t; } s = { STR_C };\n'
                         'const char *f(int i) { return i ? T(n[(i)]) : T(STR_A_B); }\n', encoding="utf-8")
            self.assertEqual(ls.restore(f, rows), 'static const char *const n[2] = { "A B", "C" };\nstruct { const char *t; } s = { "C" };\n'
                                                  'const char *f(int i) { return i ? n[(i)] : "A B"; }\n')

    def test_settings_byte(self):
        h = (ROOT / "src/settings.h").read_text(encoding="utf-8")
        self.assertIn("#define SETTINGS_SIZE 365", h)
        self.assertIn("#define SETTINGS_SIZE_LANG 364", h)
        self.assertIn("lang_set(menu.language);", (ROOT / "src/main.c").read_text(encoding="utf-8"))   # the saved language at boot


@unittest.skipUnless(compiler(), "no host C compiler")
class HostTests(unittest.TestCase):
    def test_T_reads_the_english_text(self):   # the MP build: every row (a row's "if" keeps MP text out of the campaign ELF)
        cc = compiler()
        with tempfile.TemporaryDirectory() as d:
            exe = Path(d) / "lang_test.exe"
            subprocess.run([cc, "-std=c11", "-DDCE_MULTIPLAYER=1", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/lang_test.c"), str(ROOT / "src/lang.c"), "-o", str(exe)],
                           check=True, env=env_of(cc))
            run = subprocess.run([str(exe)], capture_output=True, env=env_of(cc))
            self.assertEqual(run.returncode, 0, run.stdout)
            lines = run.stdout.decode("ascii").splitlines()
            rows = ls.load()
            self.assertEqual(lines[-1], f"lang_test: {len(rows)} strings, ok")
            for i, r in enumerate(rows):
                want = "".join(ch if 32 <= ord(ch) < 127 and ch != "\\" else f"\\x{ord(ch):02X}" for ch in r["text"])
                self.assertEqual(lines[i], f"{i} {want}", r["id"])


@unittest.skipUnless(compiler() and PACK.exists(), "needs a host C compiler and assets_build/menu/fonts.pak")
class EnglishIdentityTests(unittest.TestCase):
    """This tree against this tree with the literals put back: the menu's every rect, text and glow, and its pixels, must not move a byte."""

    @classmethod
    def setUpClass(cls):
        cls.cc = compiler()
        cls.tmp = tempfile.TemporaryDirectory()
        cls.literal = Path(cls.tmp.name) / "literal_src"
        shutil.copytree(ROOT / "src", cls.literal)
        rows = ls.load()
        for f in migrated_files():
            (cls.literal / Path(f).relative_to("src")).write_bytes(ls.restore(ROOT / f, rows).encode("utf-8"))

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def build(self, src, main, files, flags, name):
        exe = Path(self.tmp.name) / f"{name}.exe"
        subprocess.run([self.cc, "-std=c11", *flags, "-Wall", "-Wextra", "-Werror", "-I", str(src), "-I", str(ROOT / "third_party/sh4zam/include"), str(ROOT / "tests" / main),
                        *[str(src / s) for s in files], "-o", str(exe), "-lm"], check=True, env=env_of(self.cc))
        return exe

    def test_menu_layout_dump(self):
        for k, flags in enumerate(([], ["-DDCE_MULTIPLAYER=1"], ["-DDCE_MULTIPLAYER=1", "-DDCE_OPENCE=1"])):
            out = []
            for which, src in (("table", ROOT / "src"), ("literal", self.literal)):
                exe = self.build(src, "menu_overlap_test.c", OVERLAP_SRC, flags, f"overlap_{which}_{k}")
                run = subprocess.run([str(exe), str(PACK)], capture_output=True, env=dict(env_of(self.cc), MENU_TEXT_DUMP="1"))
                self.assertEqual(run.returncode, 0, run.stderr.decode("latin-1")[-2000:])
                out.append(run.stdout)
            self.assertGreater(out[0].count(b"\nT "), 1000, "the dump drew too few texts")
            self.assertEqual(out[0], out[1], f"build {flags}: the table's English is not the literals' (first difference near byte "
                                             f"{next((i for i, (a, b) in enumerate(zip(*out)) if a != b), min(map(len, out)))})")

    def test_menu_pixels(self):
        for theme in (False, True):
            shots = []
            for which, src in (("table", ROOT / "src"), ("literal", self.literal)):
                exe = self.build(src, "menu_draw_render.c", RENDER_SRC, [], f"render_{which}")
                d = Path(self.tmp.name) / f"shots_{which}_{int(theme)}"
                d.mkdir()
                env = env_of(self.cc)
                if theme:
                    env["THEME"] = "1"
                run = subprocess.run([str(exe), str(PACK), "-", str(d)], capture_output=True, env=env)
                self.assertEqual(run.returncode, 0, run.stderr.decode("latin-1"))
                shots.append({p.name: p.read_bytes() for p in sorted(d.glob("*.ppm"))})
            self.assertGreaterEqual(len(shots[0]), 24)
            self.assertEqual(sorted(shots[0]), sorted(shots[1]))
            for name in shots[0]:
                self.assertEqual(shots[0][name], shots[1][name], f"theme {int(theme)} {name}: pixels differ")


@unittest.skipUnless(os.environ.get("LANG_PROVE_BASE"), "the per-patch source proof: LANG_PROVE_BASE=<the commit before the migration>")
class SourceProofTests(unittest.TestCase):
    def test_migrated_files_put_back_equal_the_base(self):
        base = os.environ["LANG_PROVE_BASE"]
        rows = ls.load()
        for f in migrated_files():
            old = subprocess.run(["git", "show", f"{base}:{f}"], cwd=ROOT, capture_output=True, check=True).stdout.decode("utf-8").replace("\r\n", "\n")
            self.assertEqual(ls.restore(ROOT / f, rows), old, f"{f}: more than literals changed against {base}")


if __name__ == "__main__":
    unittest.main()
