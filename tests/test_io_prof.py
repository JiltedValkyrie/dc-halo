"""The IO accounts (src/io_prof.h): tests/io_prof_test.c does the arithmetic with the host gcc; the rest checks the hooks sit on every disc and VMU call the game thread makes in play, the
host build of the portable stream code compiles them away, and the frame end feeds the Hitch row and the IOPROF row."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def text(path):
    return (ROOT / path).read_text(encoding="utf-8", errors="replace")


class IoProf(unittest.TestCase):
    def test_accounts(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "io_prof_test.exe"
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/io_prof_test.c"), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("io_prof_test: ok", result.stdout)

    def test_hooks_on_every_game_thread_read(self):
        self.assertIn("io_read_done(IOS_MUSIC, io_t, (uint32_t)got);", text("src/musicstream.c"))
        self.assertIn("io_read_done(IOS_DIALOGUE, io_t, (uint32_t)got);", text("src/streamread.h"))
        self.assertIn("io_open_done(IOS_DIALOGUE, io_t);", text("src/dialogue.c"))
        self.assertEqual(len(re.findall(r"music_fopen\(", text("src/audio.c"))), 7)   # the helper and its six uses: no bare fopen left for music
        self.assertEqual(len(re.findall(r"(?<![\w_])fopen\(", text("src/audio.c"))), 1)
        sfx = text("src/sfx.c")
        self.assertEqual(len(re.findall(r"(?<![\w_])loading_read\(", sfx)), 1)          # only inside the sfx_loading_read wrapper
        self.assertIn("io_ctx_set(IOS_SFX)", sfx)
        self.assertEqual(sfx.count("io_open_done(IOS_SFX, io_t);"), 2)
        save = text("src/savegame.c")
        self.assertEqual(save.count("io_read_done(IOS_SAVE,"), 3)
        disc = text("src/discio.c")
        self.assertIn("io_read_done(io_ctx_cur(), io_t, (uint32_t)(got * size));", disc)
        self.assertIn("io_open_done(io_ctx_cur(), io_t);", disc)
        self.assertIn("io_prof_t io_prof;", disc)

    def test_host_builds_compile_the_hooks_away(self):
        header = text("src/io_prof.h")
        self.assertIn("#if defined(_arch_dreamcast) || defined(IO_PROF_REAL)", header)
        self.assertIn("#define IO_T0() ((uint64_t)0)", header)

    def test_frame_end_feeds_hitch_and_serial_rows(self):
        level = text("src/level.c")
        self.assertLess(level.index("io_prof_frame_end(&io_prof,frame_profile.last_total);"), level.index("Hitch #%u %lums:"))
        self.assertIn('" | io %lu"', level)
        self.assertIn('printf("IOPROF map %d frames %u io_frames %u', level)
        self.assertEqual(level.count("io_prof_reset(&io_prof);"), 2)   # after the level load's last phase and at a cutscene start
        self.assertLess(level.index("load_files_report();" + chr(10) + "    io_prof_reset(&io_prof);"), level.index("TAGNAMES: %lu KB of tag names freed after load"))
        self.assertIn("if(!io_prof.valid||show_stats<2||io_prof.out.wall_us==shown_wall) return;", level)


if __name__ == "__main__":
    unittest.main()
