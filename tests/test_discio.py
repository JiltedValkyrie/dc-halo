"""Disc reads (docs/archive/campaign/DISC_LOAD_PLAN.md D0 + D1): src/discio.c returns exactly fread's bytes for every offset / size / destination
misalignment, with the switch on and off; the loaders route fopen / fread through it, the streams do not; the LOADTIME rows count the reads.
The speed gain is NOT proven here: only a boot's LOADTIME rows (a10a -> a10b, a death) can show it."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"
# KOS has one CD stream; these files stream or belong to the sound pipeline (dc-halo-4d) and keep plain stdio.
# credits_art_load.c: the credits roll's picture reads, 64 KB chunks spaced between the roll's music refills on the same disc (credits_play.c): timed and logged as part of the stream.
STREAMS = {"audio.c", "credits_play.c", "credits_art_load.c", "outpost_story_art_dc.c", "dialogue.c", "sfx.c", "video.c", "aivox.c", "ambient.c", "vehsound.c"}   # outpost_story_art_dc.c: the story pictures are read in chunks beside the reader's music stream, as credits_art_load.c
ROUTE = '#include "discio_route.h"'
MP_IF = ("#if DCE_MULTIPLAYER", "#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER")   # the MP ELF's two guard spellings (level.c, main.c)


def includes(text):
    """[(line, MP ELF only)] of a source's #include lines; MP only = inside an MP_IF block (nested #if counted, its #else branch is the campaign's)."""
    got, depth, other = [], 0, False
    for line in text.splitlines():
        head = line.lstrip()
        if depth:
            depth += head.startswith("#if") - head.startswith("#endif")
            if depth == 1 and head.startswith(("#else", "#elif")):
                other = True
            if not depth:
                other = False
        elif head.startswith(MP_IF):
            depth = 1
        if line.startswith("#include"):
            got.append((line, bool(depth) and not other))
    return got


def build_run(flags, size):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    tmp = Path(tempfile.mkdtemp())
    exe = tmp / "discio_test"
    subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-DDISCIO_REAL", *flags, "-I", str(SRC),
                    str(ROOT / "tests/discio_test.c"), str(SRC / "discio.c"), "-o", str(exe)], check=True)
    out = subprocess.run([str(exe), str(tmp / "disc.bin"), str(size)], capture_output=True, text=True)
    shutil.rmtree(tmp, ignore_errors=True)
    return out.returncode, out.stdout.strip()


class DiscReadTests(unittest.TestCase):
    def test_unbuffered_reads_match_fread(self):
        code, out = build_run([], 100000)
        self.assertEqual(code, 0, out)
        reads, bounced = map(int, out.split()[1:])
        self.assertGreater(bounced, 0)   # misaligned destinations went through the bounce buffer

    def test_kill_switch_is_plain_fread(self):
        code, out = build_run(["-DDISC_UNBUFFERED=0"], 100000)
        self.assertEqual(code, 0, out)
        self.assertEqual(int(out.split()[2]), 0)   # no bounce: the old fread path

    def test_switch_default_on_and_unbuffered_open(self):
        head = (SRC / "discio.h").read_text()
        self.assertRegex(head, r"#ifndef DISC_UNBUFFERED\n#define DISC_UNBUFFERED 1\n")
        body = (SRC / "discio.c").read_text()
        self.assertIn("setvbuf(f, NULL, _IONBF, 0);", body)
        self.assertRegex(body, r"#if !DISC_UNBUFFERED\n    const size_t got = fread\(dst, size, count, f\);")

    def test_loaders_route_streams_do_not(self):
        missing = []
        for path in sorted(SRC.glob("*.c")):
            text = path.read_text(encoding="utf-8")
            if path.name in STREAMS:
                self.assertNotIn(ROUTE, text, path.name)
                continue
            if path.name == "discio.c" or not re.search(r"\bfopen\(", text):
                continue
            if ROUTE not in text:
                missing.append(path.name)
                continue
            rows = includes(text)
            # b10: level.c includes level_pv.h (#157, 1c72edfb) and the campaign mp_camo.h (4edd7d62, failing before b9) after discio_route.h; neither reads the disc: move both above the route, then drop this filter (F-B10-DISCIO-ORDER)
            last = [r for r, mp in rows if not mp and not (path.name == "level.c" and ("level_pv.h" in r or "mp_camo.h" in r))]
            self.assertTrue(last[-1].startswith(ROUTE), path.name + ": discio_route.h must be the last include")
            # MP ELF only (F15): an MP block's own header may follow the route (level.c's MP blocks sit beside the code they use) when it is a project
            # header that neither opens nor reads a file, so the route's fopen / fread macros change nothing in it
            at = next(i for i, (r, _) in enumerate(rows) if r.startswith(ROUTE))
            for r, mp in rows[at + 1:]:
                self.assertTrue(mp or (path.name == "level.c" and ("level_pv.h" in r or "mp_camo.h" in r)), f"{path.name}: {r} after discio_route.h outside an MP block")   # b10 F-B10-DISCIO-ORDER (above)
                name = re.match(r'#include "([^"]+)"', r)
                self.assertTrue(name, f"{path.name}: {r} after discio_route.h is not a project header")
                self.assertIsNone(re.search(r"\b(fopen|fread)\s*\(", (SRC / name.group(1)).read_text(encoding="utf-8")), f"{path.name}: {r} reads files")
        self.assertEqual(missing, [], "a file opens disc files without discio_route.h (or add it to STREAMS with the reason)")

    def test_loadtime_rows_count_reads(self):
        level = (SRC / "level.c").read_text(encoding="utf-8")
        phase = re.search(r"^static void load_phase\(const char \*label\) \{.*?^\}", level, re.M | re.S).group()
        self.assertIn("disc_stats.reads - load_disc_prev.reads", phase)
        self.assertIn("loading_screen_us()", phase)
        self.assertIn("load_disc_row(DISC_UNBUFFERED ?", level)
        loading = (SRC / "loading.c").read_text(encoding="utf-8")
        self.assertRegex(loading, r"#if DISC_UNBUFFERED\n.*\n        size_t chunk=64\*1024-\(size_t\)\(\(offset\+done\)%2048\);")
        self.assertIn("#else\n        size_t chunk=bytes-done;\n        if(chunk>64*1024) chunk=64*1024;\n#endif", loading)


if __name__ == "__main__":
    unittest.main()
