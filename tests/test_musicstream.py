"""Music streaming for the model viewer (docs/archive/audio/AUDIO.md "Music streaming for the model viewer"): the DCM2 file, the read-ahead ring and its margin accounting
(src/musicstream.c, tests/musicstream_test.c), the chunked tagindex read (src/assets.c, tests/assets_tagindex_test.c), the credits rate option, the extractors.
The AICA stream, the CD and the ear are not tested here: only a boot shows whether the ring holds (the VERBOSE music row and the serial "music underrun" lines).
Run: python -m unittest tests.test_musicstream
"""
import importlib.util
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"
sys.path.insert(0, str(ROOT / "tools/assets"))
import dcmfile  # noqa: E402

CC = shutil.which(os.environ.get("CC", "gcc")) or shutil.which("cc")


def build_run(sources, tests, flags):
    with tempfile.TemporaryDirectory() as t:
        exe = Path(t) / "t.exe"
        subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *flags, "-I", str(SRC), str(ROOT / tests), *[str(SRC / s) for s in sources], "-o", str(exe)], check=True)
        return subprocess.run([str(exe), t], capture_output=True, text=True)


@unittest.skipUnless(CC, "no C compiler")
class RingTests(unittest.TestCase):
    def test_stream_ring_and_accounting(self):
        out = build_run(["musicstream.c"], "tests/musicstream_test.c", [])
        self.assertEqual((out.returncode, out.stdout.strip()), (0, "ok"), out.stdout)

    def test_loop_boundary_io_stays_multi_sector(self):
        out = build_run([], "tests/music_loop_boundary_test.c", [])
        self.assertEqual((out.returncode, out.stdout.strip()), (0, "ok"), out.stdout + out.stderr)

    def test_kill_switch_reads_straight_from_the_file(self):
        out = build_run(["musicstream.c"], "tests/musicstream_test.c", ["-DMUSIC_READAHEAD=0"])
        self.assertEqual((out.returncode, out.stdout.strip()), (0, "ok"), out.stdout)

    def test_tagindex_read_is_chunked_with_a_tick(self):
        # MinGW has no aligned_alloc (assets.c asset_pak_load); the tagindex test never calls it
        out = build_run(["assets.c"], "tests/assets_tagindex_test.c", ["-Daligned_alloc(a,n)=malloc(n)"])
        self.assertEqual((out.returncode, out.stdout.strip()), (0, "ok"), out.stdout)


class FileFormatTests(unittest.TestCase):
    def test_dcm2_layout_is_what_the_c_reader_wants(self):
        pcm = bytes(range(256)) * 4
        data = dcmfile.pack(pcm, 44100, loop_byte=64)
        self.assertEqual(data[:20], struct.pack("<4sIIII", b"DCM2", 44100, 64, len(pcm), 2048))
        self.assertEqual(data[20:2048], bytes(2028))
        self.assertEqual(data[2048:], pcm)
        self.assertEqual(dcmfile.parse(data), (2, 44100, 64, len(pcm), 2048))

    def test_dcm1_is_the_old_layout(self):
        pcm = b"\x01\x00\x02\x00" * 5
        data = dcmfile.pack(pcm, 22050, version=1)
        self.assertEqual(data, struct.pack("<4sIII", b"DCM1", 22050, 0, len(pcm)) + pcm)
        self.assertEqual(dcmfile.parse(data), (1, 22050, 0, len(pcm), 16))

    def test_refusals_match_the_c_reader(self):
        good = dcmfile.pack(b"\0" * 64, 44100, 8)
        dcmfile.parse(good)
        for bad in (good[:-4], good + b"\0\0\0\0", b"XXXX" + good[4:], good[:4] + struct.pack("<I", 48000) + good[8:],
                    good[:8] + struct.pack("<I", 64) + good[12:], good[:8] + struct.pack("<I", 6) + good[12:], good[:16] + struct.pack("<I", 16) + good[20:],
                    good[:16] + struct.pack("<I", 3000) + good[20:], good[:12]):
            with self.assertRaises(ValueError):
                dcmfile.parse(bad)
        for pcm, rate, loop in ((b"", 44100, 0), (b"\0" * 6, 44100, 0), (b"\0" * 8, 48000, 0), (b"\0" * 8, 44100, 8), (b"\0" * 8, 44100, 2)):
            with self.assertRaises(ValueError):
                dcmfile.pack(pcm, rate, loop)

    def test_title_music_is_dcm2_and_still_dcm1_readable(self):
        source = (ROOT / "tools/extract-menu-audio.py").read_text(encoding="utf-8")
        self.assertIn('"music.dat": dcmfile.pack(intro + theme, MUSIC_RATE, loop_byte=len(intro))', source)
        self.assertNotIn('b"DCM1"', source)
        header = (SRC / "musicstream.c").read_text(encoding="utf-8")
        self.assertIn('memcmp(head, "DCM1", 4)', header)   # the file a build from before 2026-10-22 made still plays
        self.assertIn('memcmp(head, "DCM2", 4)', header)

    def test_gallery_extractor_pieces_have_no_default(self):
        source = (ROOT / "tools/extract-gallery-music.py").read_text(encoding="utf-8")
        self.assertIn('"--pieces", type=int, choices=(1, 2), required=True', source)
        spec = importlib.util.spec_from_file_location("extract_gallery_music", ROOT / "tools/extract-gallery-music.py")
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        self.assertEqual(mod.TRACKS["night"][0], "gallery_night.dcm")
        self.assertEqual([m for m, _ in mod.TRACKS["night"][1]], ["a50", "c40"])
        for track, name, src in (("opening", "gallery_opening.dcm", "a10"), ("long", "gallery_long.dcm", "d40"), ("ending", "gallery_ending.dcm", "d40")):   # the user's picks, 2026-10-23
            self.assertEqual(mod.TRACKS[track][0], name)
            self.assertEqual([m for m, _ in mod.TRACKS[track][1]], [src])
        self.assertEqual(mod.join([b"\0\0\0\0", b"\1\0\1\0"]), b"\0\0\0\0\1\0\1\0")
        with self.assertRaises(ValueError):
            mod.join([b"\0\0\0"])
        wav = mod.xbox_wav(b"\0" * 72, 44100, 2)
        self.assertEqual(wav[:4], b"RIFF")
        self.assertEqual(struct.unpack_from("<HHI", wav, 20), (0x69, 2, 44100))

    def test_credits_rate_is_an_option_off_by_default(self):
        import export_credits_audio as eca
        pcm = b"\x01\x00\x02\x00" * 3
        self.assertEqual(eca.RATE, 22050)
        self.assertEqual(eca.dcm1(pcm), struct.pack("<4sIII", b"DCM1", 22050, 0, 12) + pcm)   # byte for byte what the tool always wrote
        self.assertEqual(struct.unpack("<4sIII", eca.dcm1(pcm, 44100)[:16]), (b"DCM1", 44100, 0, 12))
        sys.path.insert(0, str(ROOT / "tools/assets"))
        import build_map
        self.assertEqual(build_map.CREDITS_RATE, 44100)   # full quality, the user's call 2026-10-23 (the tool's own default stays 22050)
        self.assertEqual(build_map.steps("d40")["credits-audio"][-2:], ["--rate", "44100"])


class SourceTests(unittest.TestCase):
    def test_defaults_and_ram_cost(self):
        head = (SRC / "musicstream.h").read_text(encoding="utf-8")
        self.assertRegex(head, r"#ifndef MUSIC_READAHEAD\n#define MUSIC_READAHEAD 1\n")
        self.assertRegex(head, r"#ifndef MUSIC_BUFFER_KB\n#define MUSIC_BUFFER_KB 64\n")
        self.assertIn("#define MUSIC_SLOT_BYTES (64u * 1024u)", head)
        self.assertRegex(head, r"#define MUSIC_SLOTS 4u")   # 4 x 64 KB = 256 KB of main RAM
        text = (SRC / "musicstream.c").read_text(encoding="utf-8")
        self.assertNotIn("discio_route.h", text)   # a stream keeps its own stdio (tests/test_discio.py STREAMS)

    def test_audio_api_and_pump(self):
        header = (SRC / "audio.h").read_text(encoding="utf-8")
        for name in ("audio_music_loading_tick", "audio_music_set_volume", "audio_music_menu_volume", "audio_music_track_count", "audio_music_track(",
                     "audio_music_track_name", "audio_music_cycle", "audio_music_stats_reset", "audio_music_stats(", "audio_music_stats_line"):
            self.assertIn(name, header)
        audio = (SRC / "audio.c").read_text(encoding="utf-8")
        self.assertIn("music_topup(&cur, 2, 2) : music_topup(&cur, 1, 1)", audio)   # a load reads 128 KB at a time, the steady poll 64 KB
        self.assertRegex(audio, r"ring_mem = MUSIC_READAHEAD \? memalign\(32, MUSIC_RING_BYTES\) : NULL;")
        self.assertIn("free(ring_mem);", audio)   # the 256 KB is freed with the stream: a campaign does not carry it
        self.assertIn('"/cd/gallery_night.dcm"', audio)
        for name in ("gallery_opening.dcm", "gallery_long.dcm", "gallery_ending.dcm"):
            self.assertIn(f'"/cd/{name}"', audio)
        # the volume is the menu's, kept by the music API
        self.assertIn("audio_music_set_volume(audio_music_menu_volume(menu));", audio)

    def test_main_restarts_a_stream_that_died_in_the_viewer(self):
        main = (SRC / "main.c").read_text(encoding="utf-8")
        self.assertIn("if(!keep_audio) { audio_init(); om_last = -1; }", main)   # keep_audio: the viewer (6) and the OUTPOST opening preview play on the title music's stream
        self.assertIn("else if(!audio_music_ready()) { audio_shutdown(); audio_init(); om_last = -1; }", main)
        self.assertIn('!info->music_ready && !info->resident ? "Music unavailable"', (ROOT / "src/menu_draw.c").read_text(encoding="utf-8"))   # no false text on the campaign pause

    def test_debug_way_in_to_the_outpost_opening_asks_for_the_page_song_again(self):
        main = (SRC / "main.c").read_text(encoding="utf-8")   # the opening plays on the title music's stream (keep_audio): the page must ask for its song when it is back, as action 12 does
        self.assertIn('if(keep_audio) { level_outpost_intro(&menu.video,menu.music_enabled?menu.music_volume*255/10:0,"DBG0",menu.debug_info==2); om_last=-1; }', main)

    def test_credits_read_any_dcm_rate(self):
        play = (SRC / "credits_play.c").read_text(encoding="utf-8")
        self.assertIn("music_probe(music, &info) != DCM_OK", play)
        self.assertIn("snd_stream_start(s, info.rate, 1);", play)
        self.assertNotIn("22050", re.sub(r"/\*.*?\*/|//[^\n]*", "", play, flags=re.S))

    def test_loading_tick_reaches_the_tagindex_read(self):
        loading = (SRC / "loading.c").read_text(encoding="utf-8")
        self.assertIn("asset_set_read_tick(tick);", loading)
        assets = (SRC / "assets.c").read_text(encoding="utf-8")
        self.assertIn("loading_service(read_tick);", assets)
        self.assertIn("if (audio_tick) audio_tick();", (SRC / "loading_service.h").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
