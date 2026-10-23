"""Real hardware audio diagnostics (src/audio_diag.h): the wall-clock model of a stream ring, the underrun verdicts, the rows. Host test
tests/audio_diag_test.c; dialogue.c / sfx.c / level.c wiring pins. docs/AUDIO.md "Real hardware: stream margins"."""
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
        self.assertIn("} else if (poll_stream(c) < 0 || c->failed) {", DIALOGUE)             # every stream poll goes through the measured one
        self.assertIn("adiag_stream_key(&c->dg, c->start);", DIALOGUE)                        # keyed where the queue is released
        self.assertIn("if (c->dg.keyed) adiag_refill(&diag, &c->dg, read_start, (uint32_t)(now - read_start));", DIALOGUE)
        self.assertIn("adiag_stream_fed(&c->dg, (uint32_t)bytes);", DIALOGUE)
        self.assertIn("diag_note_play(id);", SFX)
        verbose = LEVEL[LEVEL.index("static void verbose_build("):LEVEL.index("static char vb_text[")]
        self.assertEqual(verbose.count("dialogue_diag_line(0,line,sizeof(line))"), 2)         # the cutscene branch and the gameplay branch
        self.assertEqual(verbose.count("sfx_diag_line(line,sizeof(line))"), 2)


if __name__ == "__main__":
    unittest.main()
