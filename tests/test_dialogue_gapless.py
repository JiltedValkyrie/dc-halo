"""src/dialogue.c LOOP_GAPLESS / LOOP_PLAYLIST (FIREFIGHT's fight music, tools/assets/outpost_music.py; Halo: DCE DEPARTURE): tests/dialogue_gapless_test.c records every byte the fill
callback hands the AICA and checks the passes join in one stream with no gap, the QUARANTINE playlist alternates, and a campaign loop still restarts. Both read paths (the sector
stage and the plain fread, -DDIALOGUE_READAHEAD=0). The AICA, the CD and the ear are not tested here: a boot shows the serial line "gapless loop ... goes on". Run: python tests/test_dialogue_gapless.py"""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class Gapless(unittest.TestCase):
    def test_host(self):
        gcc = shutil.which(os.environ.get("CC", "gcc"))
        if not gcc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            exe = tmp / "dialogue_gapless_test.exe"
            for readahead in ("1", "0"):
                subprocess.run([gcc, "-std=gnu17", "-Wall", "-Wextra", "-Werror", f"-DDIALOGUE_READAHEAD={readahead}", "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                                str(ROOT / "tests/dialogue_gapless_test.c"), str(ROOT / "src/map.c"), str(ROOT / "src/spatial.c"),
                                str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
                out = subprocess.run([str(exe), str(tmp)], capture_output=True, text=True)
                self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
                self.assertIn("dialogue_gapless_test: ok", out.stdout)

    def test_pins(self):
        text = (ROOT / "src/dialogue.c").read_text(encoding="utf-8")
        for needle in ("#define LOOP_GAPLESS 2u", "#define LOOP_PLAYLIST 4u", "(l->reserved & ~LOOP_BITS)", "static int chain_next(channel_t *c)",
                       "if (got >= (size_t)bytes || c->failed || c->position < c->entry->size || !chain_next(c)) break;",
                       "music_loop[k] = selected;   /* before the start", "c->end = c->start + duration(entry) + c->chained_ms;", "c->end = c->end + d > floor ? c->end + d : floor;", "if (!prefill) apply_volume(k);"):
            self.assertIn(needle, text, needle)
        build = (ROOT / "tools/assets/build_dialogue.py").read_text(encoding="utf-8")
        self.assertNotIn("LOOP_GAPLESS", build)   # the campaign's own loops never take the new bits: OpenCE's restart stays theirs


if __name__ == "__main__":
    unittest.main()
