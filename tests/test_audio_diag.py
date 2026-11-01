"""Real hardware audio diagnostics (src/audio_diag.h): the wall-clock model of a stream ring, the underrun verdicts, the rows. Host test
tests/audio_diag_test.c; dialogue.c / sfx.c / level.c wiring pins. docs/archive/audio/AUDIO.md "Real hardware: stream margins"."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
DIALOGUE = (ROOT / "src" / "dialogue.c").read_text(encoding="utf-8")
SFX = (ROOT / "src" / "sfx.c").read_text(encoding="utf-8")


class DiagTests(unittest.TestCase):
    def test_audio_diag_c(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        (ROOT / "build").mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as directory:
            exe = Path(directory) / "audio_diag_test.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests" / "audio_diag_test.c"), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("audio diag ok", result.stdout)

    def test_wiring(self):
        self.assertIn("static int poll_stream(channel_t *c) {", DIALOGUE)
        self.assertIn("} else if (!c->failed && (c->polled = poll_stream(c)) < 0 && now - c->start < KEYON_GRACE_MS) {", DIALOGUE)   # every stream poll goes through the measured one (F93: one a frame, a -1 in the key-on grace retries)
        self.assertIn("} else if (c->failed || c->polled < 0) {", DIALOGUE)                  # after the grace (or a failed fill) the stream stops, as before
        self.assertIn("adiag_stream_key(&c->dg, c->start);", DIALOGUE)                        # keyed where the queue is released
        self.assertIn("if (c->dg.keyed) adiag_refill(&diag, &c->dg, read_start, (uint32_t)(now - read_start));", DIALOGUE)
        self.assertIn("adiag_stream_fed(&c->dg, (uint32_t)bytes);", DIALOGUE)
        self.assertIn("diag_note_play(id);", SFX)
        verbose = LEVEL[LEVEL.index("static void verbose_build("):LEVEL.index("static char vb_text[")]
        self.assertEqual(verbose.count("dialogue_diag_line(0,line,sizeof(line))"), 2)         # the cutscene branch and the gameplay branch
        self.assertEqual(verbose.count("dialogue_diag_line(2,line,sizeof(line))"), 2)
        self.assertIn("#define VB_ROWS 49", LEVEL)   # the PROPS row (props_outpost_a) took the 45th; before it a008d35's DETAIL store row took the last two; 2026-10-29 the ENERGY row takes the 49th (50 is the cap)
        self.assertEqual(verbose.count("sfx_diag_line(line,sizeof(line))"), 2)


class PollTwiceTests(unittest.TestCase):
    def test_a_second_poll_follows_every_drawn_frame(self):
        """The rings are refilled when half of them has played; a frame of 100 ms or more (many actors) left them unchecked for all of it. Polling before the update and after
        the draw halves the longest unchecked stretch for no cost while nothing is due (snd_stream_poll reads one position and compares)."""
        self.assertIn("render();\n        if(campaign_mode) PROFILE_JOB(FP_AUDIO, dialogue_poll());", LEVEL)   # the gameplay loop
        self.assertIn("PROFILE_JOB(FP_AUDIO, dialogue_poll());render();\n        PROFILE_JOB(FP_AUDIO, dialogue_poll());", LEVEL)   # the in-level cutscene loop


if __name__ == "__main__":
    unittest.main()
