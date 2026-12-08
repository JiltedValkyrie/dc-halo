"""The Japanese glyph pool (src/glyph_pool.h, src/ja_glyphs.c): the slots a frame needs. A frame holds one subtitle PAGE (subs_page: two lines, the speaker on the first page only)
and the HUD text drawn with it; each distinct glyph takes a slot. The pool is 96 slots (12 KB of VRAM), made only when Japanese is the language."""
import json
import os
import shutil
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
SRC = ROOT / "src"
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")
POOL_H = (SRC / "glyph_pool.h").read_text(encoding="utf-8")
JG_C = (SRC / "ja_glyphs.c").read_text(encoding="utf-8")


def slots():
    import re
    return int(re.search(r"#define GLYPH_POOL_SLOTS (\d+)u", POOL_H).group(1))


def glyphs(b):
    out, i = set(), 0
    while i < len(b):
        if b[i] >= 0x80:
            out.add(((b[i] & 0x7F) << 7) | (b[i + 1] & 0x7F))
            i += 2
        else:
            i += 1
    return out


class Wiring(unittest.TestCase):
    def test_the_pool_is_96_slots_of_12_kb(self):
        self.assertEqual(slots(), 96)
        self.assertIn("#define GLYPH_POOL_BYTES (GLYPH_POOL_SLOTS * GLYPH_POOL_CELL * GLYPH_POOL_CELL / 2u)", POOL_H)   # 12,288 B (tests/glyph_pool_test.c pins it)

    def test_only_japanese_holds_any_of_it(self):
        """The headers and the bookkeeping are one block made at open and freed at close: a build with another language keeps no static bytes of the pool."""
        self.assertIn("static struct { pvr_poly_hdr_t hdr[GLYPH_POOL_SLOTS]; glyph_pool_t pool; } *st;", JG_C)
        self.assertIn("st = memalign(32, sizeof *st);", JG_C)   # alignment: the headers first, a 32 byte block
        self.assertIn("    free(st);\n    st = NULL;", JG_C)
        self.assertNotIn("static glyph_pool_t pool;", JG_C)
        sub = (SRC / "subtitles.c").read_text(encoding="utf-8")
        self.assertIn("if (!ja_glyphs_ready()) { why = ja_glyphs_open(", sub)   # opened only where the language is ja (the line above it: lang == LANG_JA)
        self.assertIn("subs.high && lang == LANG_JA", sub)

    def test_a_drop_has_a_serial_row(self):
        self.assertIn('printf("JA GLYPHS: %lu glyph draw(s) found no free slot this level (%u slots, %u KB of VRAM)' + chr(92) + 'n"', JG_C)
        self.assertLess(JG_C.index("JA GLYPHS:"), JG_C.index("free(st);"))


class Frames(unittest.TestCase):
    def test_no_subtitle_page_and_one_hud_text_need_more_than_the_pool(self):
        import convert_fonts as cf
        if not cf.PLEX_JP.is_file():
            self.skipTest("needs the Japanese font")
        cc = shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)
        if not cc:
            self.skipTest("no gcc")
        import ja_pause_paks
        import convert_subtitles as cs
        import lang_strings as ls
        import subtitle_blob as sb
        try:
            scratch = ja_pause_paks.scratch()
        except SystemExit as e:   # TEMP is not set off C:
            self.skipTest(str(e))
        env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", ""))
        folder = ROOT / "assets_editable" / "subtitles" / "ja"
        maps = sorted(p.stem for p in folder.glob("*.json"))
        index = {ch: i for i, ch in enumerate(sb._ja_charset())}
        with scratch as work:
            exe = Path(work) / "ja_pages_dump.exe"
            subprocess.run([cc, "-std=c11", "-w", "-I", str(SRC), str(ROOT / "tests" / "ja_pages_dump.c"), str(SRC / "subtitles.c"), "-o", str(exe)], check=True, env=env)
            worst_page = worst_frame = 0
            for m in maps:
                rows = []
                for r in cs.read_rows(folder / f"{m}.json", "JA"):
                    spk, txt = sb.encode(r["speaker"] or "", "JA", "speaker"), sb.encode(r["text"], "JA", "text")
                    prefix = 0
                    i = 0
                    while i < len(spk):
                        prefix += 16 if spk[i] >= 0x80 else 9
                        i += 2 if spk[i] >= 0x80 else 1
                    rows.append((spk, txt, prefix + (10 if spk else 0)))
                out = subprocess.run([str(exe)], input="".join(f"{p} {t.hex()}\n" for _, t, p in rows), capture_output=True, text=True, env=env, check=True).stdout.splitlines()
                hud = sorted(({index[c] for c in t if ord(c) > 126} for t in ls.ja_level_text(m)), key=len, reverse=True)
                big = hud[0] if hud else set()
                for (spk, txt, _), line in zip(rows, out):
                    for k, pg in enumerate(line.split()):
                        s, n = map(int, pg.split(","))
                        page = glyphs(txt[s:s + n]) | (glyphs(spk) if k == 0 else set())
                        worst_page = max(worst_page, len(page))
                        worst_frame = max(worst_frame, len(page | big))
        self.assertLessEqual(worst_page, 64)   # a page alone never needed more than the old pool
        self.assertLessEqual(worst_frame, slots(), f"a page and the biggest HUD text of its map need {worst_frame} slots")
        self.assertGreater(worst_frame, 64)   # why the pool is bigger: 81 against 64


if __name__ == "__main__":
    unittest.main()
