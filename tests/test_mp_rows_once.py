"""#494 fix 4 (Lead 2026-12-03): once-per-event serial rows in a match.

MATCHF1-3 (a match's start: first frame after the load, first drawn frame, first tick) and ZERODRAW (an error row once a match when 60 frames in a row
drew nothing) come from level.c mp_match_frame, compiled here on the host from its own source text with stubbed clocks. The rest are source pins:
mp_match_rows_rearm runs at every match pass (the status 5 rematch too) and re-arms the Hitch cap, the PEAK marks, the ANIM graph cap and the
texture-header row; the VRAM lazy row prints once per tag a load and the lazy read UPFAIL once per tag until it uploads (MULTIPLAYER; the campaign
keeps the 64-row cap); XPROSTER prints one row per roster packet, not per resend. Host test, synthetic: no boot.
"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
LOBBY = (ROOT / "src" / "net" / "opence_lobby.c").read_text(encoding="utf-8")

HARNESS = r"""
#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
static uint64_t now_ms;
static uint64_t timer_ms_gettime64(void) { return now_ms; }
static size_t vram_free_now(void) { return 1024u * 1024u; }
static struct { uint32_t tick; } gameplay;
%s
static void arm(void) { mpm_t0_ms = (uint32_t)now_ms; mpm_tick0 = gameplay.tick; mpm_frames = mpm_zero = 0; mpm_step = 0; mpm_zero_said = 0; }
static size_t sys_free_ram(void) { return 4096u * 1024u; }
int main(void) {
    for (int i = 0; i < 100; i++) { now_ms += 16; mp_match_frame(0, 0); }   /* not armed (campaign, menus): nothing */
    printf("--arm\n");
    arm();
    for (int i = 0; i < 3; i++) { now_ms += 16; mp_match_frame(0, 0); }      /* MATCHF1 once */
    now_ms += 16; mp_match_frame(500, 9);                                     /* MATCHF2 */
    now_ms += 16; mp_match_frame(500, 9);                                     /* no tick yet: no MATCHF3 */
    gameplay.tick++; now_ms += 16; mp_match_frame(500, 9);                    /* MATCHF3 */
    gameplay.tick++; now_ms += 16; mp_match_frame(500, 9);
    for (int i = 0; i < 59; i++) { now_ms += 16; mp_match_frame(0, 0); }     /* 59 empty frames: no ZERODRAW */
    now_ms += 16; mp_match_frame(500, 9);
    for (int i = 0; i < 200; i++) { now_ms += 16; mp_match_frame(0, 0); }    /* ZERODRAW once */
    printf("--rematch\n");
    arm();
    for (int i = 0; i < 61; i++) { now_ms += 16; mp_match_frame(0, 0); }     /* MATCHF1 and ZERODRAW again, once each */
    return 0;
}
"""


def mp_match_frame_source():
    m = re.search(r"#define MPM_ZERO_FRAMES 60u\n.*?\nstatic void mp_match_frame\(.*?\n}\n", LEVEL, re.S)
    assert m, "mp_match_frame not found in level.c"
    return m.group(0)


@unittest.skipUnless(CC, "needs a host C compiler")
class MatchRowsRun(unittest.TestCase):
    def test_matchf_and_zerodraw_once_a_match(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "mprows.c"
            exe = Path(tmp) / "mprows.exe"
            src.write_text(HARNESS % mp_match_frame_source(), encoding="utf-8")
            r = subprocess.run([CC, "-std=gnu11", "-Wall", "-Werror", "-o", str(exe), str(src)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout
        before, after = out.split("--arm\n")
        first, second = after.split("--rematch\n")
        self.assertEqual(before, "")
        for row in ("MATCHF1 ", "MATCHF2 ", "MATCHF3 ", "ZERODRAW "):
            self.assertEqual(first.count(row), 1, (row, first))
        self.assertIn("MATCHF2 first drawn frame 4 ", first)
        self.assertIn("ZERODRAW 60 frames drew nothing", first)
        self.assertEqual(second.count("MATCHF1 "), 1, second)
        self.assertEqual(second.count("ZERODRAW "), 1, second)
        self.assertEqual(second.count("MATCHF2 "), 0, second)


class MatchRowsPins(unittest.TestCase):
    def test_rearm_every_match_pass(self):
        body = re.search(r"static void mp_match_rows_rearm\(void\) \{(.*?)\n}\n", LEVEL, re.S).group(1)
        for part in ("memset(&frame_profile, 0, sizeof(frame_profile))", "resource_peak_ram = resource_peak_vram = 0", "anim_fail_logged = 0",
                     "tex_hdr_logged = 0", "mpm_step = 0", "mp_ceiling_reset();"):
            self.assertIn(part, body)
        # inside the match loop, before the load: a status 5 rematch (continue) passes it again
        self.assertRegex(LEVEL, r"mp_vram_min_reset\(\);\n\s+mp_match_rows_rearm\(\);[^\n]*\n\s+const int status = level_view_match\(")
        self.assertNotRegex(LEVEL, r"static unsigned anim_fail_logged;\n\s+if \(", "the ANIM cap is file scope, re-armed")
        self.assertIn("if (!tex_hdr_logged) { tex_hdr_logged = 1;", LEVEL)
        self.assertRegex(LEVEL, r"#if DCE_MULTIPLAYER\n\s+mp_match_frame\(frame_triangles, frame_chunks\);")

    def test_texture_rows_once_per_tag(self):
        self.assertIn("lazy_vram_rows < 64 && !(t->said & 1u)) {", LEVEL)
        self.assertIn("t->said |= 1u;", LEVEL)
        self.assertRegex(LEVEL, r"if \(!\(t->said & 2u\)\)[^\n]*\n\s+upfail_note\(\"texture\", upload_result == UPLOAD_NO_READ")
        self.assertIn("if (t->mem) t->said &= (uint8_t)~2u;", LEVEL)
        # the campaign keeps its old lazy row (text +0 B)
        self.assertRegex(LEVEL, r"#else\n\s+if \(serial_verbose && !loading_textures && lazy_vram_rows < 64\) \{\n#endif")

    def test_xproster_once_per_packet(self):
        self.assertEqual(LOBBY.count("leaving = 0; roster_said = 0;"), 2)
        self.assertRegex(LOBBY, r"if \(h==roster_said\) return;\n\s+roster_said=h;\n\s+printf\(\"XPROSTER ")


if __name__ == "__main__":
    unittest.main()
