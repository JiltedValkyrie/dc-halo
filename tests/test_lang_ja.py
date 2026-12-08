"""F-LANG-JA (#418): the ja 2-byte code (tools/lang_strings.py encode_ja), the wide pak (convert_fonts.py build_ja_pak) and font.c's code_at read it; the other
languages' code pages are unchanged."""
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "tools" / "assets")]
import lang_strings as L  # noqa: E402
import convert_fonts as C  # noqa: E402

MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")
SAMPLE = {"lang": "ja", "strings": [{"text": "BACK", "tr": "戻る"}, {"text": "SETTINGS", "tr": "設定 A"}, {"text": "OK", "tr": "決定、戻る。"}]}


class Code(unittest.TestCase):
    def test_pages_unchanged(self):
        for k, v in {"en": "latin-1", "pt-br": "latin-1", "ru": "cp1251", "fr": "latin-1", "it": "latin-1", "de": "latin-1"}.items():   # the other languages' pages (a new language adds its own row)
            self.assertEqual(L.CODEPAGES[k], v)
        self.assertEqual(L.CODEPAGES["ja"], "ja2")

    def test_roundtrip_two_bytes_no_nul_no_ascii(self):
        cs = L.ja_charset(SAMPLE)
        self.assertEqual("".join(cs[:len(L.JA_NAME_CHARS)]), L.JA_NAME_CHARS)   # ids 0..29: src/lang.c lang_name, the fixed punctuation 12..19
        self.assertEqual(cs[len(L.JA_NAME_CHARS):], sorted(set("戻る設定決")))   # 、。 are fixed ids 12 and 13 (kinsoku, src/subtitles.c)
        b = L.encode_ja("戻る A", cs)
        self.assertEqual(len(b), 2 + 2 + 2)
        self.assertTrue(all(x >= 0x80 for x in b[:4]) and b[4:] == b" A")
        got, i = "", 0
        while i < len(b):
            if b[i] >= 0x80:
                got += cs[((b[i] & 0x7F) << 7) | (b[i + 1] & 0x7F)]
                i += 2
            else:
                got += chr(b[i])
                i += 1
        self.assertEqual(got, "戻る A")

    def test_pak_header_wide_and_glyph_count(self):
        with tempfile.TemporaryDirectory() as d:
            j = Path(d) / "ja.json"
            j.write_text(json.dumps(SAMPLE, ensure_ascii=False), encoding="utf-8")
            blobs, n = C.build_ja_pak(j)
        self.assertGreaterEqual(n, len(L.JA_NAME_CHARS) + 7)   # the names, the sample, and the subtitle files' characters
        for blob in blobs:
            h = struct.unpack("<8H", blob[:16])
            self.assertEqual(h[3], n + 95)           # charset glyphs + ASCII 32..126
            self.assertEqual(h[7], 0x102)            # packed 2 + wide
            m = struct.unpack("<256H", blob[16:16 + 512])
            self.assertEqual(m[ord("A")], n + ord("A") - 32)
            self.assertEqual(m[0x80], 0xFFFF)        # no byte map above ASCII

    @unittest.skipUnless(MSYS_GCC.is_file(), "no host gcc")
    def test_font_c_reads_wide(self):
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            j = d / "ja.json"
            j.write_text(json.dumps(SAMPLE, ensure_ascii=False), encoding="utf-8")
            blobs, _ = C.build_ja_pak(j)
            pak = d / "ja.pak"
            C.write_pak(pak, blobs)
            cs = L.ja_charset(SAMPLE)
            enc = L.encode_ja("戻る A", cs)
            c = d / "t.c"
            c.write_text('#include <stdio.h>\n#include <stdlib.h>\n#include "font.h"\n'
                         'int main(int n, char **a) { (void)n; if (font_dossier_load(a[1])) return 3;\n'
                         ' static const char t[] = {' + ",".join(str(x) for x in enc) + ',0};\n'
                         ' static const char e[] = "A";\n'
                         ' int w = font_width(FONT_DOSSIER_TEXT, t), wa = font_width(FONT_DOSSIER_TEXT, e);\n'
                         ' const font_glyph_t *g = font_glyph(FONT_DOSSIER_TEXT, 256 + ' + str(cs.index("戻")) + ', 0, 0);\n'
                         ' if (!g || g->w == 0 || w <= wa * 2) return 4; printf("ok %d\\n", w); return 0; }\n', encoding="utf-8")
            exe = d / "t.exe"
            env = dict(os.environ, PATH=str(MSYS_GCC.parent) + os.pathsep + os.environ.get("PATH", ""))
            cp = subprocess.run([str(MSYS_GCC), "-std=c11", "-fasm", "-w", "-I", str(ROOT / "src"), str(c), str(ROOT / "src" / "font.c"), "-o", str(exe), "-lm"], check=False, capture_output=True, text=True, env=env)
            if cp.returncode: self.fail((cp.stdout + cp.stderr)[:800])
            r = subprocess.run([str(exe), str(pak)], capture_output=True, text=True, env=env)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    @unittest.skipUnless(MSYS_GCC.is_file(), "no host gcc")
    def test_cuts_never_split_a_pair(self):
        with tempfile.TemporaryDirectory() as d:
            exe = Path(d) / "cut.exe"
            env = dict(os.environ, PATH=str(MSYS_GCC.parent) + os.pathsep + os.environ.get("PATH", ""))
            cp = subprocess.run([str(MSYS_GCC), "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-DLANG_DISABLED_MASK=0u", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),   # ja is switched off in src/lang.h (2026-11-17): this test builds with it on
                                 str(ROOT / "tests/lang_ja_cut_test.c"), str(ROOT / "src/menu_widgets.c"), str(ROOT / "src/lang.c"), "-o", str(exe)],
                                capture_output=True, text=True, env=env)
            self.assertEqual(cp.returncode, 0, cp.stdout + cp.stderr)
            r = subprocess.run([str(exe)], capture_output=True, text=True, env=env)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    @unittest.skipUnless(MSYS_GCC.is_file(), "no host gcc")
    def test_glyph_pool_cap(self):
        with tempfile.TemporaryDirectory() as d:
            exe = Path(d) / "gp.exe"
            env = dict(os.environ, PATH=str(MSYS_GCC.parent) + os.pathsep + os.environ.get("PATH", ""))
            cp = subprocess.run([str(MSYS_GCC), "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/glyph_pool_test.c"),
                                 str(ROOT / "src/glyph_pool.c"), "-o", str(exe)], capture_output=True, text=True, env=env)
            self.assertEqual(cp.returncode, 0, cp.stdout + cp.stderr)
            r = subprocess.run([str(exe)], capture_output=True, text=True, env=env)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    @unittest.skipUnless(MSYS_GCC.is_file(), "no host gcc")
    def test_subtitle_wrap_pairs(self):
        with tempfile.TemporaryDirectory() as d:
            exe = Path(d) / "sj.exe"
            env = dict(os.environ, PATH=str(MSYS_GCC.parent) + os.pathsep + os.environ.get("PATH", ""))
            cp = subprocess.run([str(MSYS_GCC), "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/subtitles_ja_test.c"),
                                 str(ROOT / "src/subtitles.c"), "-o", str(exe)], capture_output=True, text=True, env=env)
            self.assertEqual(cp.returncode, 0, cp.stdout + cp.stderr)
            r = subprocess.run([str(exe)], capture_output=True, text=True, env=env)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_glyph_file_layout(self):
        cs = L.ja_charset(SAMPLE)
        data = C.ja_glyph_pak(cs, [3, 1, 3])   # ids sorted, deduped
        self.assertEqual(data[:4], b"DCJG")
        self.assertEqual(struct.unpack("<I", data[4:8])[0], 2)
        self.assertEqual(len(data), 16 + 2 * (8 + 128))
        self.assertEqual([struct.unpack("<H", data[16 + 8 * i:18 + 8 * i])[0] for i in range(2)], [1, 3])
        self.assertTrue(any(data[16 + 16:]))   # the bitmaps have ink


if __name__ == "__main__":
    unittest.main()
