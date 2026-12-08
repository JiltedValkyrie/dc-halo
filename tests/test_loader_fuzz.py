"""Junior 2026-11-14 (Lead: fuzz the loaders added today): truncated, garbage and mutated blobs into the parsers behind lang_story_load / outpost_file_load (#344: ost_open, oct_img_open),
the language blob (lang_use_blob), the sky DCMD loader (level.c load_sky_mesh, its text cut out of the source) and the settings load (settings_apply_saved, the CLASSIC + MOUSE byte).
Each blob sits at the end of its own page with an unreadable page behind it (Windows: a read one byte past the end is an access violation); with CC set to a UBSan trap wrapper the
arithmetic and array bounds trap too. Found: oct_img_open took a lines file whose last byte is not a NUL (a text then ran past the buffer, as ost_open already refused); load_sky_mesh's
strstr read a region name with no NUL past the blob; lang_use_blob / ost_open summed a count or an offset in size_t, which wraps on the 32 bit SH-4."""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")
LIB = ("settings.c", "menu.c", "lang.c", "video_costs.c", "controls.c", "map.c")


def host_cc():
    cc = shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)
    if not cc:
        raise unittest.SkipTest("no host gcc")
    return cc


class LoaderFuzz(unittest.TestCase):
    def build(self, tmp, cc, sources, exe, extra=()):
        env = dict(os.environ)
        env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")
        inc = ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"
        self.assertTrue((inc / "sh4zam/shz_sh4zam.h").exists(), "third_party/SH4DER-PVR/third_party/sh4zam is missing: the host tests need it")
        subprocess.run([cc, "-std=gnu11", "-O1", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(inc), *extra, *sources, "-o", str(exe), "-lm"], check=True, env=env)
        return env

    def test_blob_parsers(self):
        cc = host_cc()
        sys.path[:0] = [str(ROOT / "tools" / "assets"), str(ROOT / "tools")]
        import outpost_lines
        import outpost_story
        with tempfile.TemporaryDirectory() as tmp:
            lines, story = Path(tmp) / "lines.bin", Path(tmp) / "story.bin"
            lines.write_bytes(outpost_lines.lines_bytes())
            story.write_bytes(outpost_story.story_bytes())
            exe = Path(tmp) / "loader_fuzz_test.exe"
            env = self.build(tmp, cc, [str(ROOT / "tests/loader_fuzz_test.c"), *[str(ROOT / "src" / s) for s in LIB]], exe)
            run = subprocess.run([str(exe), str(lines), str(story), "2500"], capture_output=True, text=True, env=env)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("loader_fuzz_test: ok", run.stdout)

    def test_sky_dcmd_loader(self):
        cc = host_cc()
        text = (ROOT / "src" / "level.c").read_text(encoding="latin-1")
        start = text.index("static void load_sky_mesh(int sky, const char *name) {")
        body = text[start:text.index("\n}\n", start) + 3]
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "sky_dcmd_extract.inc").write_text(body, encoding="latin-1")
            exe = Path(tmp) / "sky_dcmd_fuzz_test.exe"
            env = self.build(tmp, cc, [str(ROOT / "tests/sky_dcmd_fuzz_test.c")], exe, ("-I", tmp))
            run = subprocess.run([str(exe)], capture_output=True, text=True, env=env)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("sky_dcmd_fuzz_test: ok", run.stdout)

    def test_the_guards_stay(self):
        chat = (ROOT / "src" / "outpost_chat.h").read_text(encoding="utf-8", errors="replace")
        self.assertRegex(chat[chat.index("static inline int oct_img_open"):][:400], r'memcmp\(d, "OLN1", 4\) \|\| d\[n - 1\]')   # the pool ends in a NUL, as ost_open
        story = (ROOT / "src" / "outpost_story.h").read_text(encoding="utf-8", errors="replace")
        self.assertIn("ost_u32(e + 12) >= n - pool", story)   # no size_t sum: it wraps on the 32 bit SH-4
        lang = (ROOT / "src" / "lang.c").read_text(encoding="latin-1")
        self.assertIn("count > (size - 12) / sizeof(lang_key_t)", lang)   # before the count * 8 sum: 32 bit wrap
        fit = (ROOT / "src" / "dcmd_fit.h").read_text(encoding="utf-8")
        self.assertIn("(off[i] & 3u)) return 0;", fit)   # a table off a 4 byte boundary is refused (typed pointer reads)
        level = (ROOT / "src" / "level.c").read_text(encoding="latin-1")
        sky = level[level.index("static void load_sky_mesh(int sky, const char *name) {"):][:3500]
        self.assertIn("memcpy(region_name, region, 32); region_name[32] = 0;", sky)
        self.assertNotIn("strstr((const char *)region,", sky)


if __name__ == "__main__":
    unittest.main()
