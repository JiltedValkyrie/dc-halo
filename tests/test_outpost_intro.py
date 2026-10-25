"""The OUTPOST opening and its free reader (src/outpost_intro.h, outpost_intro_text.c, outpost_reader.h, outpost_intro_play.c). Halo: DCE DEPARTURE, not OpenCE. The scene itself (PVR, the AICA
stream) is booted by hand; this runs the host test with the real fonts and pins what a boot would miss: the music file, the skip keys, no secrets in the public text. Run: python tests/test_outpost_intro.py"""
import os
import re
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "assets_build" / "menu" / "fonts.pak"
THEME = ROOT / "assets_build" / "menu" / "gallery_h2theme.dcm"
CC = shutil.which(os.environ.get("CC", "gcc")) or shutil.which("cc")


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


@unittest.skipUnless(CC and PACK.exists(), "needs a compiler and assets_build/menu/fonts.pak")
class Host(unittest.TestCase):
    def test_text_timeline_layout_reader(self):
        with tempfile.TemporaryDirectory() as t:
            exe = Path(t) / "t.exe"
            subprocess.run([CC, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"),
                            str(ROOT / "tests/outpost_intro_test.c"), str(ROOT / "src/outpost_intro_text.c"), str(ROOT / "src/menu_widgets.c"), str(ROOT / "src/font.c"),
                            str(ROOT / "src/controls.c"), "-o", str(exe), "-lm"], check=True)
            out = subprocess.run([str(exe), str(PACK)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("outpost_intro_test: ok", out.stdout)


class Pins(unittest.TestCase):
    @unittest.skipUnless(THEME.exists(), "the theme is not built here")
    def test_the_timeline_fits_the_song(self):
        head = THEME.read_bytes()[:20]
        rate, payload = struct.unpack_from("<I", head, 4)[0], struct.unpack_from("<I", head, 12)[0]
        seconds = payload / 4.0 / rate
        header = read("src/outpost_intro.h")
        song = float(re.search(r"#define OI_SONG_S ([\d.]+)f", header).group(1))
        end = float(re.search(r"#define OI_END ([\d.]+)f", header).group(1))
        self.assertAlmostEqual(seconds, song, delta=0.05)   # the constant is the file's length
        self.assertLessEqual(end, seconds - 3.0)

    def test_the_music_is_the_one_file_on_the_one_stream(self):
        play = read("src/outpost_intro_play.c")
        self.assertIn('#define OI_MUSIC_PATH "/cd/gallery_h2theme.dcm"', play)
        for call in ("audio_player_open(OI_MUSIC_PATH, 1, 0)", "audio_poll()", "audio_player_close()"):
            self.assertIn(call, play)
        self.assertNotIn("snd_stream_init", play)   # no second stream
        self.assertEqual(len(re.findall(r"gallery_h2theme\.dcm", read("tools/disc_sort.py"))), 1)   # and no second copy on the disc

    def test_skip_and_reader_keys(self):
        play = read("src/outpost_intro_play.c")
        self.assertIn("if (in.close) skipped = 1;", play)   # START, B or Esc (outpost_reader_input)
        self.assertIn("outpost_reader_update(&r, dt, &in)", play)
        reader = read("src/outpost_reader.h")
        for needle in ("0x52", "0x51", "0x2c", "0x29", "PAD_DUP", "PAD_DDOWN", "PAD_A", "PAD_B", "cur->start", "OI_READ_POINTS"):
            self.assertIn(needle, reader, needle)
        self.assertNotIn("credits_play", reader + read("src/outpost_intro.h").replace("credits_play.c", ""))   # the campaign credits are not touched
        self.assertNotIn("outpost", read("src/credits.c") + read("src/credits_text.c") + read("src/credits_draw.c"))

    def test_the_public_text_keeps_its_secrets_and_its_vagueness(self):
        text = read("src/outpost_intro_text.c")
        for word in ("Mark V", "Mark VI", "MJOLNIR", "Halo 2", "Itagaki", "jiggle", "Halsey", "custody", "Ivanoff", "Cortana", "Forward Unto Dawn", "Alpha Halo", "Installation"):
            self.assertNotIn(word, text, word)
        for needle in ("The Master Chief is listed", "Rumour says the Office holds", "Palmer was of its first class", "Welcome aboard, {SIR}", "{TAG}"):
            self.assertIn(needle, text, needle)
        for doc in ("README.md", "docs/CONTROLS.md", "docs/MENU_LAYOUT.md"):
            self.assertNotIn("gallery_h2theme", read(doc))


class Hook(unittest.TestCase):
    def test_the_tiny_hook(self):
        level, header, main_c = read("src/level.c"), read("src/level.h"), read("src/main.c")
        self.assertIn("void level_outpost_intro(const video_t *video, int music_volume, const char tag[4], int female)", header)
        self.assertIn("int level_outpost_reader(const video_t *video, unsigned doc, const char tag[4], int female)", header)
        self.assertIn("outpost_intro_play(tag, female, music_volume);", level)
        self.assertIn("outpost_reader_play(doc, tag, female)", level)
        # the DEBUG way in: CREDITS with DEBUG INFO and god mode on plays the opening on the kept title stream; otherwise the credits are untouched
        self.assertIn("(action==7 && menu.debug_info && menu.god_mode)", main_c)
        self.assertIn("if(!keep_audio) audio_shutdown();", main_c)
        self.assertIn("level_outpost_intro(&menu.video", main_c)
        self.assertIn("else level_credits(", main_c)


if __name__ == "__main__":
    unittest.main()
