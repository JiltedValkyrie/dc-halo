"""The sector-staged reader of the campaign audio streams (src/streamread.h, 07_audio_readahead): host test tests/streamread_test.c; dialogue.c wiring pins.
docs/archive/audio/AUDIO.md "Real hardware: stream margins"."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DIALOGUE = (ROOT / "src" / "dialogue.c").read_text(encoding="utf-8")


class StreamReadTests(unittest.TestCase):
    def test_streamread_c(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        (ROOT / "build").mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as directory:
            exe = Path(directory) / "streamread_test.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests" / "streamread_test.c"), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("streamread ok", result.stdout)

    def test_wiring(self):
        self.assertIn("#ifndef DIALOGUE_READAHEAD\n#define DIALOGUE_READAHEAD 1\n#endif", DIALOGUE)     # on by default, -DDIALOGUE_READAHEAD=0 is the kill switch
        self.assertIn("setvbuf(file, NULL, _IONBF, 0);", DIALOGUE)                                      # before any read: the stage read reaches iso_read whole
        self.assertIn("sread_open(&c->sr, file, STAGE(c), CHANNEL_BYTES, limit);", DIALOGUE)
        self.assertIn("return sread_view(&c->sr, offset, avail);", DIALOGUE)
        self.assertIn("uint8_t *const out = c->buffer + (size_t)(c->flip ^= 1u) * OUT_BYTES;", DIALOGUE)   # the ping-pong halves stay
        self.assertIn("(size_t)bytes > OUT_BYTES", DIALOGUE)                                            # a request is at most half the ring


if __name__ == "__main__":
    unittest.main()
