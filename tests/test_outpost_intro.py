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
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/outpost_intro_test.c"), str(ROOT / "src/outpost_intro_text.c"), str(ROOT / "src/menu_widgets.c"), str(ROOT / "src/lang.c"), str(ROOT / "src/font.c"),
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
        header = read("src/outpost_intro.h")
        self.assertIn('#define OI_MUSIC_PATH "/cd/gallery_h2theme.dcm"', header)
        self.assertIn("#define OI_INTRO_MUSIC_ONCE 1", header)    # the opening plays the song once, timed to it
        self.assertIn("#define OI_READER_MUSIC_ONCE 0", header)   # the reader loops it while the page is open
        for call in ("audio_player_open(OI_MUSIC_PATH, OI_INTRO_MUSIC_ONCE, 0)", "audio_player_open(OI_MUSIC_PATH, OI_READER_MUSIC_ONCE, 0)", "oi_music_frame(", "audio_player_close()"):
            self.assertIn(call, play)
        self.assertNotIn("snd_stream_init", play)   # no second stream
        self.assertEqual(len(re.findall(r"gallery_h2theme\.dcm", read("tools/disc_sort.py"))), 1)   # and no second copy on the disc

    def test_the_reader_pumps_the_stream_and_plays_the_theme(self):
        """Her boot report: reading a story entry looped one second of the title music. The reader's loop never called audio_poll, so nothing refilled the stream."""
        play = read("src/outpost_intro_play.c")
        reader = play[play.index("int outpost_reader_play_doc("):]
        self.assertIn("audio_player_open(OI_MUSIC_PATH, OI_READER_MUSIC_ONCE, 0)", reader)
        loop = reader[reader.index("for (;;) {"):reader.index("pvr_wait_ready(); pvr_scene_begin();")]
        self.assertIn("oi_music_frame(audio_music_ready(), music, music_volume, audio_poll, audio_music_set_volume);", loop)   # once every frame, inside the page's own loop, whether or not the theme opened
        self.assertNotIn("if (music) audio_poll", play)   # never gated on the theme: a failed audio_player_open leaves the page's song on the stream, and nothing would refill it
        self.assertIn("oi_music_frame(audio_music_ready(), music, outpost_intro_volume(t, music_volume), audio_poll, audio_music_set_volume);", play)   # the opening too
        self.assertLess(reader.index("oi_music_frame("), reader.index("audio_player_close();"))
        self.assertIn("audio_music_set_volume(music_volume)", reader)
        main_c, level, header = read("src/main.c"), read("src/level.c"), read("src/level.h")
        self.assertIn("int music_volume);", header.split("level_outpost_reader_doc(")[1].split(chr(10))[0])
        self.assertIn("outpost_reader_play_doc(doc, tag, female, music_volume);", level)
        self.assertIn("menu.music_enabled?menu.music_volume*255/10:0);" + chr(10) + "                    om_last=-1;", main_c)   # the page's own song is asked for again

    def test_the_reader_starts_inside_the_text_band(self):
        """Her boot report: an empty body. The first line started below the band's fade, so the page showed the title and the stars for 3.3 s."""
        reader = read("src/outpost_reader.h")
        self.assertIn("#define OI_READ_START (OI_BAND_BOTTOM + 16.0f - (float)(CREDITS_TEXT_TOP + 24))", reader)
        self.assertIn("r->y = OI_READ_START;", reader)
        self.assertIn("if (r->y < OI_READ_START) r->y = OI_READ_START;", reader)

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
        for doc in ("README.md", "docs/CONTROLS.md", "docs/archive/ui/MENU_LAYOUT.md"):
            if (ROOT / doc).exists():
                self.assertNotIn("gallery_h2theme", read(doc))


class Hook(unittest.TestCase):
    def test_the_tiny_hook(self):
        level, header, main_c = read("src/level.c"), read("src/level.h"), read("src/main.c")
        self.assertIn("int level_outpost_intro(const video_t *video, int music_volume, const char tag[5], int female)", header)
        self.assertIn("int level_outpost_reader(const video_t *video, unsigned doc, const char tag[5], int female, int music_volume)", header)
        self.assertIn("outpost_intro_play(tag, female, music_volume);", level)
        contract = main_c[main_c.index("OUTPOST CONTRACT (outpost_chain.h"):main_c.index("OUTPOST STORY (outpost_story.h")]
        self.assertLess(contract.index("menu.page=PAGE_OP_REWARD"), contract.index("od_autoplay("))   # the pages are chosen first, the report plays before they show
        self.assertIn("menu.story_back=(int)menu.page; menu.launch_level=11;", contract)
        self.assertIn("outpost_reader_play(doc, tag, female, music_volume)", level)
        # the DEBUG way in: CREDITS with DEBUG INFO and god mode on plays the opening on the kept title stream; otherwise the credits are untouched
        self.assertIn("(action==7 && menu.debug_info && (menu.video.debug_bits & MENU_DBG_GOD))", main_c)
        self.assertIn("if(!keep_audio) audio_shutdown();", main_c)
        self.assertIn("level_outpost_intro(&menu.video", main_c)
        self.assertIn("else level_credits(", main_c)


class ReaderControls(unittest.TestCase):
    """The reader's speed and controls (her request 2026-10-26: the diaries scroll 25 % faster; up / down by hand, A pauses and resumes, the right stick of a DUAL STICK pad too)."""
    def test_speed_deadzone_and_footer(self):
        reader = read("src/outpost_reader.h")
        self.assertRegex(reader, r"#define OI_READ_SPEED 15\.0f ")                      # 12 px/s * 1.25
        self.assertRegex(reader, r"#define OI_MANUAL_SPEED 150\.0f ")
        dead = re.search(r"#define OI_STICK_DEAD_RAW (\d+)", reader).group(1)
        self.assertEqual(dead, re.search(r"#define MENU_STICK_DEAD (\d+)", read("src/menu.c")).group(1))   # the menus' dead zone
        self.assertIn("cur->ry - cur->ry_rest", reader)                                  # the right stick, from where it rests, as menu_pad_input
        self.assertIn("if (cur->second_stick) {", reader)
        play = read("src/outpost_intro_play.c")
        self.assertIn('{ MW_BTN_UPDOWN, "SCROLL" }, { MW_BTN_A, r.auto_on ? "PAUSE" : "PLAY" }, { MW_BTN_B, "BACK" }', play)
        self.assertIn("tag, female, hints, 3);", play)
        self.assertIn("The contract report and a diary page. UP / DOWN scroll; A pauses.", read("src/menu_draw.c"))
        guide = read("docs/GAME_GUIDE.md")
        self.assertIn("a line about every 1.4 seconds", guide)
        self.assertIn("on a DUAL STICK pad the right stick", guide)
        self.assertIn("The reader (CODEX > ARCHIVE, the diaries and the mission reports)", read("docs/CONTROLS.md"))


if __name__ == "__main__":
    unittest.main()
