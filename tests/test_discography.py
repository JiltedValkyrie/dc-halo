"""DISCOGRAPHY (src/discography.h, discog_player.h, the menu pages, audio.c audio_player_*, tools/import-discography.py). A Halo: DCE DEPARTURE, not OpenCE.
The AICA, the CD and the ear are not tested here: only a boot shows the player. Run: python tests/test_discography.py"""
import getpass
import importlib.util
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import dcmfile  # noqa: E402

CC = shutil.which(os.environ.get("CC", "gcc")) or shutil.which("cc")
FFMPEG = shutil.which("ffmpeg")


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def load_importer():
    spec = importlib.util.spec_from_file_location("import_discography", ROOT / "tools/import-discography.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


@unittest.skipUnless(CC, "no C compiler")
class Host(unittest.TestCase):
    def test_table_and_player(self):
        with tempfile.TemporaryDirectory() as t:
            exe = Path(t) / "t.exe"
            subprocess.run([CC, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/discography_test.c"), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual((out.returncode, out.stdout.strip()), (0, "discography_test: ok"), out.stdout)


class Pins(unittest.TestCase):
    def test_importer_files_are_the_tables_files(self):
        mod = load_importer()
        table = read("src/discography.h")
        for name, (key, file_name, title) in mod.SONGS.items():
            self.assertIn(f'"/cd/{file_name}"', table, name)
            self.assertIn(f'"{title.split(" (")[0]}"', table, title)   # the table spells the title (a subtitle is its own field)
        self.assertEqual(mod.RATE, 32000)   # the lead's call 2026-10-24
        self.assertIn("dce_annih8tion.dcm", table)
        self.assertEqual(mod.SONGS["annih8tion"][2], "AnniH8tion (Terminus Arena Song)")

    def test_config_keys_carry_no_path(self):
        example = read("config/paths.example.cfg")
        for key in ("DISCOGRAPHY_SVET_SINTEZE", "DISCOGRAPHY_NO_GOD", "DISCOGRAPHY_ANNIH8TION"):
            self.assertRegex(example, rf"(?m)^{key}=$")
        for path in ("tools/import-discography.py", "src/discography.h", "config/paths.example.cfg"):
            text = read(path)
            for forbidden in ("Downloads", "AlfaTester", "Creative", getpass.getuser(), "C:/Users", "J:/", "J:\\"):
                self.assertNotIn(forbidden, text, f"{path} names a private path ({forbidden})")

    def test_main_row_and_wiring(self):
        menu_h, menu_c, draw, main_c, audio = read("src/menu.h"), read("src/menu.c"), read("src/menu_draw.c"), read("src/main.c"), read("src/audio.c")
        self.assertIn("#define DISCOGRAPHY_MODE 1", menu_h)
        self.assertIn("#define MAIN_ROWS (5 + GALLERY_MODE + FIREFIGHT_MODE + DISCOGRAPHY_MODE)", menu_h)
        self.assertIn('"DISCOGRAPHY"', draw)
        self.assertIn("id == MAIN_DISCOGRAPHY", menu_c)   # the row is found by id (menu_main_order is the display order)
        self.assertIn("if (m->campaign_active) return MENU_SILENT;", menu_c)
        self.assertIn("discog_host(&menu);", main_c)
        for fn in ("audio_player_open", "audio_player_pause", "audio_player_time_ms", "audio_player_ended", "audio_player_close", "audio_player_probe"):
            self.assertIn(fn, audio)
        self.assertNotIn("more to come", (read("src/menu_draw.c") + read("src/discography.h")).lower())

    def test_loop_is_off_by_default_and_the_arena_table_is_data(self):
        player = read("src/discog_player.h")
        self.assertIn("p->loop = DP_LOOP_OFF", player)
        table = read("src/discography.h")
        self.assertIn("discog_arena_table[DISCOG_ARENAS][DISCOG_ARENA_WAVES]", table)
        self.assertEqual(len(re.findall(r"DISCOG_T_NO_GOD \},", table)), 1)   # TERMINUS wave 10 is No God Amongst Men


class DiscAndDocs(unittest.TestCase):
    def test_the_songs_are_laid_out_in_the_disc_root(self):
        sort = read("tools/disc_sort.py")
        for name in ("dce_svet_sinteze.dcm", "dce_no_god_amongst_men.dcm", "dce_annih8tion.dcm"):
            self.assertIn(f'"{name}"', sort)

    def test_credits_name_both_artists(self):
        text = read("src/credits_text.c")
        self.assertIn('H("Music"), N("Jilted Valkyrie"), N("X@GrimfelOfficial"), B,', text)

    def test_the_unlockable_track_is_an_easter_egg_kept_out_of_the_docs(self):
        header, main_c = read("src/discography.h"), read("src/main.c")
        self.assertIn('"/cd/gallery_h2theme.dcm", 0, DISCOG_UNLOCK_H2_CHIEF', header)   # the viewer's file, one copy on the disc, needs the unlock
        self.assertIn("discog_unlocked(f, m->unlocks)", main_c)   # a locked track is never probed, so never listed
        self.assertIn("DISCOG_UNLOCK_H2_CHIEF == MENU_UNLOCK_H2_CHIEF", main_c)
        self.assertEqual(len(re.findall(r"gallery_h2theme\.dcm", read("tools/disc_sort.py"))), 1)   # no second copy in the disc layout
        secret = re.compile(r"halo 2 theme|h2[ _-]?theme|gallery_h2theme", re.I)
        for path in ("docs/GAME_GUIDE.md", "docs/CONTROLS.md", "docs/MENU_LAYOUT.md", "docs/AUDIO.md", "src/credits_text.c", "src/menu_draw.c", "src/menu.c"):
            self.assertIsNone(secret.search(read(path)), path)   # no document, credit or help text announces it

    def test_docs_and_menu_agree(self):
        readme, controls, layout = read("docs/GAME_GUIDE.md"), read("docs/CONTROLS.md"), read("docs/MENU_LAYOUT.md")
        for text in (readme, controls, layout):
            self.assertIn("DISCOGRAPHY", text)
        self.assertIn("79.8 MB on each disc", readme)
        for word in ("PLAY ALL", "LOOP 1", "LOOP ALL", "Marty O'Donnell", "AnniH8tion (Terminus Arena Song)", "X@GrimfelOfficial", "Jilted Valkyrie"):
            self.assertIn(word, readme)
        draw = read("src/menu_draw.c")
        for word in ("PLAY ALL", "LOOP 1", "LOOP ALL", "PLAY / PAUSE", "BACK", "NEXT"):
            self.assertIn(f'"{word}"', draw)
        self.assertIn("`MAIN_ROWS` 8", layout)
        self.assertNotIn("more to come", readme.lower())
        for secret in ("Itagaki", "jiggle", "Halo 2 Chief"):
            self.assertNotIn(secret, readme)   # her ruling 2026-10-24: the secrets stay out of the README


@unittest.skipUnless(FFMPEG, "no ffmpeg")
class Importer(unittest.TestCase):
    def make_wav(self, path, rate, seconds, channels=2):
        with wave.open(str(path), "wb") as w:
            w.setnchannels(channels)
            w.setsampwidth(2)
            w.setframerate(rate)
            frames = bytearray()
            for i in range(int(rate * seconds)):
                v = int(8000 * math.sin(2 * math.pi * 440 * i / rate))
                frames += struct.pack("<h", v) * channels
            w.writeframes(bytes(frames))

    def test_a_48k_wav_becomes_a_32k_dcm2_and_nothing_names_the_source(self):
        mod = load_importer()
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            secret = t / "private folder" / "Some Artist - Some Song.wav"
            secret.parent.mkdir()
            self.make_wav(secret, 48000, 2.0)
            out = t / "out"
            old = {k: os.environ.pop(k, None) for k in ("DISCOGRAPHY_SVET_SINTEZE", "DISCOGRAPHY_NO_GOD", "DISCOGRAPHY_ANNIH8TION")}
            try:
                result = mod.import_song("svet_sinteze", {"DISCOGRAPHY_SVET_SINTEZE": str(secret)}, out, 32000, FFMPEG)
                self.assertEqual(mod.import_song("no_god", {}, out, 32000, FFMPEG), None)   # no key: skipped
            finally:
                for k, v in old.items():
                    if v is not None:
                        os.environ[k] = v
            title, size, seconds = result
            self.assertEqual(title, "Svet Sinteze")
            self.assertAlmostEqual(seconds, 2.0, delta=0.02)
            data = (out / "dce_svet_sinteze.dcm").read_bytes()
            version, rate, loop, payload, offset = dcmfile.parse(data)
            self.assertEqual((version, rate, loop, offset), (2, 32000, 0, 2048))
            self.assertEqual(len(data), size)
            for needle in (b"private folder", b"Some Artist", b"Some Song", str(t).encode()):
                self.assertNotIn(needle, data)
            self.assertEqual([p.name for p in out.iterdir()], ["dce_svet_sinteze.dcm"])   # no temp left behind

    def test_a_missing_file_fails_and_keeps_the_old_one(self):
        mod = load_importer()
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            out = t / "out"
            out.mkdir()
            (out / "dce_svet_sinteze.dcm").write_bytes(b"old")
            with self.assertRaises(ValueError):
                mod.import_song("svet_sinteze", {"DISCOGRAPHY_SVET_SINTEZE": str(t / "missing.wav")}, out, 32000, FFMPEG)
            self.assertEqual((out / "dce_svet_sinteze.dcm").read_bytes(), b"old")


if __name__ == "__main__":
    unittest.main()
