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
from unittest import mock
import wave
from pathlib import Path
from unittest.mock import patch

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
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/discography_test.c"), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual((out.returncode, out.stdout.strip()), (0, "discography_test: ok"), out.stdout)

    def test_a_cd_r_disc_plays_the_fight_copies(self):
        """PLAY_MODE gdrom drops the three stream files (her order 2026-12-04): each track with a campaign_tag plays its copy from the index the build writes
        (tools/assets/outpost_music.py fight_index), one pass long; a disc built without No God Amongst Men lists the two side songs only."""
        sys.path.insert(0, str(ROOT / "tools/assets"))
        import outpost_music as om
        rate = om.FIGHT_RATE
        songs = {0xFFE2: rate * 301 + 7, 0xFFE4: rate * 196 + 1, 0xFFE5: rate * 233}
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/discography_test.c"), "-o", str(exe)], check=True)
            for drop in (None, 0xFFE2):
                streams = {tag: (n, b"\0" * (n // 2)) for tag, n in songs.items() if tag != drop}
                index, _pak = om.fight_index(streams)
                (Path(tmp) / "dialogue_index.bin").write_bytes(index)
                out = subprocess.run([str(exe), str(Path(tmp) / "dialogue_index.bin")], capture_output=True, text=True, check=True).stdout.split()
                rows = {int(out[i + 1], 16): (int(out[i + 2]), int(out[i + 3])) for i in range(0, len(out), 4) if out[i] == "fight"}
                for loop, sound in ((0xFFF4, 0xFFE4), (0xFFF5, 0xFFE5), (0xFFF2, 0xFFE2)):
                    if sound == drop:
                        self.assertEqual(rows[loop], (0, 0), "not listed: DISCOG_SRC_NONE")
                    else:
                        self.assertEqual(rows[loop], (-(-songs[sound] * 1000 // rate), 2), hex(loop))   # DISCOG_SRC_FIGHT, dialogue.c duration (rounded up)


class Pins(unittest.TestCase):
    def assert_no_private_path(self, text, path):
        for forbidden in ("Downloads", "AlfaTester", "Creative", "C:/Users", "J:/", "J:\\"):
            self.assertNotIn(forbidden, text, f"{path} names a private path ({forbidden})")
        # A login such as root is also ordinary prose; require a path component.
        user = re.escape(getpass.getuser())
        self.assertNotRegex(text, rf"(?i)[/\\]{user}(?=[/\\\s\"']|$)", path)

    def test_username_path_check_keeps_prose_and_rejects_private_paths(self):
        for user in ("root", "test.user"):
            with self.subTest(user=user), patch.object(getpass, "getuser", return_value=user):
                self.assert_no_private_path("The disc root holds music.dat; " + user + " describes prose.", "sample")
                self.assert_no_private_path("/" + user + "ed/music.dat", "sample")
                for text in ("/" + user + "/song.wav", "/home/" + user + "/song.wav",
                             "X:\\Users\\" + user + "\\song.wav", '"X:/Users/' + user.upper() + '"'):
                    with self.subTest(text=text), self.assertRaises(AssertionError):
                        self.assert_no_private_path(text, "sample")

    def test_importer_files_are_the_tables_files(self):
        mod = load_importer()
        table = read("src/discography.h")
        for name, (key, file_name, title, _repo) in mod.SONGS.items():
            self.assertIn(f'"/cd/{file_name}"', table, name)
            self.assertIn(f'"{title.split(" (")[0]}"', table, title)   # the table spells the title (a subtitle is its own field)
        self.assertEqual(mod.RATE, 32000)   # the lead's call 2026-10-24
        self.assertEqual(list(mod.SONGS), ["no_god"])   # her ruling 2026-10-27: Svet Sinteze and AnniH8tion left the game
        for gone in ('"/cd/dce_svet_sinteze.dcm"', '"/cd/dce_annih8tion.dcm"', '"Svet Sinteze"', '"AnniH8tion"'):
            self.assertNotIn(gone, table)

    def test_her_outpost_songs_are_the_tables_files(self):
        spec = importlib.util.spec_from_file_location("outpost_music", ROOT / "tools/assets/outpost_music.py")
        om = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(om)
        table = read("src/discography.h")
        for name, (wav, dcm, title) in om.SONGS.items():
            self.assertIn(f'{{ "{title}", "", "Jilted Valkyrie", "/cd/{dcm}"', table, name)
        self.assertEqual([v[2] for v in om.SONGS.values()], ["A ROOM WITH A DOOR", "HOLD THE DOOR", "THE WELD GIVES WAY", "THE LONG WATCH"])
        self.assertIn('{ "DC EVOLVED", "",', table)   # one album now (her ruling 2026-10-28)
        self.assertNotIn("Copyright", table)   # no credit line on her songs: the artist name only
        self.assertEqual(om.FULL_DCM_RATE, 44100)   # her WAVs' own rate: the emulator / GDemu image keeps it
        self.assertEqual(om.disc_profile.song_rate(om.FULL_DCM_RATE, frozenset({"music_rates"})), 22050)   # the gdrom cut: what fits disc 2 (docs/archive/audio/AUDIO.md "OUTPOST songs and FIREFIGHT's fight music")
        self.assertEqual(om.disc_profile.song_rate(om.FULL_DCM_RATE, frozenset()), 44100)

    def test_config_keys_carry_no_path(self):
        example = read("config/paths.example.cfg")
        for key in ("DISCOGRAPHY_NO_GOD", "OUTPOST_MUSIC_DIR"):
            self.assertRegex(example, rf"(?m)^{key}=$")
        for key in ("DISCOGRAPHY_SVET_SINTEZE", "DISCOGRAPHY_ANNIH8TION"):
            self.assertNotIn(key, example)
        for path in ("tools/import-discography.py", "tools/assets/outpost_music.py", "src/discography.h", "config/paths.example.cfg"):
            text = read(path)
            self.assert_no_private_path(text, path)

    def test_main_row_and_wiring(self):
        menu_h, menu_c, draw, main_c, audio = read("src/menu.h"), read("src/menu.c"), read("src/menu_draw.c"), read("src/main.c"), read("src/audio.c")
        self.assertIn("#define DISCOGRAPHY_MODE 1", menu_h)
        self.assertIn("#define MAIN_ROWS (5 + FIREFIGHT_MODE)", menu_h)
        self.assertIn('"DISCOGRAPHY"', draw)
        self.assertIn("m->extras_row == EXTRAS_DISCOG", menu_c)   # a row of EXTRAS, found by its index
        self.assertIn("if (m->campaign_active) return MENU_SILENT;", menu_c)
        self.assertIn("discog_host(&menu);", main_c)
        # the fight copies: FIREFIGHT's folder (both discs 1 and 2), the source rule, the menu stream released while a copy plays and back after
        self.assertIn('#define DG_FIGHT_DIR "/cd/ffmusic"', main_c)
        self.assertIn('#define FF_MUSIC_DIR "ffmusic"', read("src/level.c"))
        self.assertIn('ROOT_DIRS = ("ffmusic",)', read("tools/stage_discs.py"))
        self.assertIn('FIGHT_DIR = "ffmusic"', read("tools/assets/outpost_music.py"))
        self.assertIn("discog_source(stream_ok, length, discog_campaign_tag(f), index, index_bytes, &length)", main_c)
        self.assertIn("audio_music_release();", main_c)
        self.assertIn("void audio_music_release(void) {", audio)
        self.assertIn("memset(effects, 0, sizeof(effects));\n    audio_shutdown();\n    memcpy(effects, keep, sizeof(effects));", audio)   # the menu sounds stay loaded through a copy
        # CD-R discs only (Lead 2026-12-04): every piece behind the gdrom switch, the old host compiled without it
        gate = "#if defined(DCE_DISC_GATE) && DCE_DISC_GATE"
        for path, needle in (("src/main.c", "static void dg_probe(menu_t *m) {"), ("src/main.c", "#define DG_MUSIC_READY() (audio_music_ready() || dg_fight_on)"),
                             ("src/audio.c", "void audio_music_release(void) {"), ("src/dialogue.c", "size_t dialogue_index_read("),
                             ("src/discography.h", "static inline uint32_t discog_fight_ms(")):
            text = read(path)
            at = text.index(needle)
            head = text.rfind(gate, 0, at)
            self.assertTrue(head >= 0 and text.find("#endif", head, at) < 0, f"{path}: {needle}")
        for obj in ("build/audio.o", "build/dialogue.o"):
            self.assertIn(obj, read("Makefile")[read("Makefile").index("DISC_GATE_OBJS ="):].split("\n")[0])
        mp = read("mk/mp.mk")
        for obj in ("build/mp/audio.o", "build/mp/dialogue.o"):
            self.assertIn(obj, mp[mp.index("MP_DISC_GATE_OBJS ="):].split("\n")[0])
        for fn in ("audio_player_open", "audio_player_pause", "audio_player_time_ms", "audio_player_ended", "audio_player_close", "audio_player_probe"):
            self.assertIn(fn, audio)
        self.assertNotIn("more to come", (read("src/menu_draw.c") + read("src/discography.h")).lower())

    def test_loop_is_off_by_default_and_the_fight_rule_is_data(self):
        player = read("src/discog_player.h")
        self.assertIn("p->loop = DP_LOOP_OFF", player)
        table = read("src/discography.h")
        self.assertIn("{ DISCOG_TAG_FLOOD, DISCOG_TAG_COVENANT, DISCOG_TAG_QUARANTINE }", table)   # by side, firefight_waves.h order
        self.assertIn("#define DISCOG_NO_GOD_WAVE 8", table)   # TERMINUS: No God Amongst Men from wave 8 on
        self.assertIn("if (terminus && wave >= DISCOG_NO_GOD_WAVE) return DISCOG_TAG_NO_GOD;", table)


SH_GCC = Path("C:/msys64/opt/toolchains/dc/sh-elf/bin/sh-elf-gcc.exe")
SH_NM = Path("C:/msys64/opt/toolchains/dc/sh-elf/bin/sh-elf-nm.exe")


class GdromSwitch(unittest.TestCase):
    def test_fallback_absent_without_the_switch(self):
        """an emulator / GDemu / build object has none of the fight-copy code; the same file with DISC_GATE=1 has it"""
        if not (SH_GCC.exists() and SH_NM.exists()):
            self.skipTest("sh-elf toolchain unavailable")
        kos = ROOT / "third_party" / "KallistiOS"
        env = dict(os.environ)
        env["PATH"] = str(SH_GCC.parent) + os.pathsep + "C:/msys64/mingw64/bin" + os.pathsep + env.get("PATH", "")
        flags = ["-O2", "-m4-single", "-ml", "-ffunction-sections", "-D_arch_dreamcast=1", "-D_arch_sub_pristine=1", "-D__DREAMCAST__",
                 "-I", str(kos / "include"), "-I", str(kos / "kernel/arch/dreamcast/include"), "-I", str(kos / "addons/include"),
                 "-I", str(ROOT / "src"), "-I", str(ROOT / "src/net"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                 "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/kosmaths/include"), "-I", str(ROOT / "third_party/SH4DER-PVR/include")]
        with tempfile.TemporaryDirectory() as tmp:
            for src, symbol in (("src/audio.c", "audio_music_release"), ("src/dialogue.c", "dialogue_index_read"), ("src/main.c", "dialogue_index_read")):
                names = []
                for gate in ("", "-DDCE_DISC_GATE=1"):
                    obj = Path(tmp) / f"{Path(src).stem}{gate and '_on'}.o"
                    subprocess.run([str(SH_GCC), *flags, *([gate] if gate else []), "-c", str(ROOT / src), "-o", str(obj)], check=True, env=env, capture_output=True)
                    names.append(subprocess.run([str(SH_NM), str(obj)], capture_output=True, text=True, env=env).stdout)
                self.assertNotIn(symbol, names[0], src)
                self.assertIn(symbol, names[1], src)


class DiscAndDocs(unittest.TestCase):
    def test_the_songs_are_laid_out_in_the_disc_root(self):
        sort = read("tools/disc_sort.py")
        for name in ("dce_no_god_amongst_men.dcm", "dce_outpost_opening.dcm", "dce_outpost_covenant.dcm", "dce_outpost_flood.dcm", "dce_outpost_endtheme.dcm"):
            self.assertIn(f'"{name}"', sort)
        for name in ("dce_svet_sinteze.dcm", "dce_annih8tion.dcm"):
            self.assertNotIn(name, sort)

    def test_credits_name_both_artists(self):
        text = read("src/credits_text.c")
        self.assertIn('H("Music"), N("Jilted Valkyrie"), N("Grimfel"), B,', text)

    def test_the_unlockable_track_is_an_easter_egg_kept_out_of_the_docs(self):
        header, main_c = read("src/discography.h"), read("src/main.c")
        self.assertIn('"/cd/gallery_h2theme.dcm", 0, DISCOG_UNLOCK_H2_CHIEF', header)   # the viewer's file, one copy on the disc, needs the unlock
        self.assertIn("discog_unlocked(f, m->unlocks)", main_c)   # a locked track is never probed, so never listed
        self.assertIn("DISCOG_UNLOCK_H2_CHIEF == MENU_UNLOCK_H2_CHIEF", main_c)
        self.assertEqual(len(re.findall(r"gallery_h2theme\.dcm", read("tools/disc_sort.py"))), 1)   # no second copy in the disc layout
        secret = re.compile(r"halo 2 theme|h2[ _-]?theme|gallery_h2theme", re.I)
        for path in ("docs/GAME_GUIDE.md", "docs/CONTROLS.md", "docs/archive/ui/MENU_LAYOUT.md", "docs/archive/audio/AUDIO.md", "src/credits_text.c", "src/menu_draw.c", "src/menu.c"):
            if (ROOT / path).exists():
                self.assertIsNone(secret.search(read(path)), path)   # no document, credit or help text announces it

    def test_docs_and_menu_agree(self):
        readme, controls = read("docs/GAME_GUIDE.md"), read("docs/CONTROLS.md")
        layout = read("docs/archive/ui/MENU_LAYOUT.md") if (ROOT / "docs/archive/ui/MENU_LAYOUT.md").exists() else None
        texts = [readme, controls] + ([layout] if layout is not None else [])
        for text in texts:
            self.assertIn("DISCOGRAPHY", text)
        for word in ("PLAY ALL", "LOOP 1", "LOOP ALL", "Marty O'Donnell", "No God Amongst Men", "Grimfel", "DC EVOLVED",
                     "A ROOM WITH A DOOR", "HOLD THE DOOR", "THE WELD GIVES WAY", "THE LONG WATCH"):
            self.assertIn(word, readme)
        draw = read("src/menu_draw.c")
        for word in ("PLAY ALL", "LOOP 1", "LOOP ALL", "PLAY / PAUSE", "BACK", "NEXT"):
            self.assertIn(f'"{word}"', draw)
        if layout is not None:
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
            old = {k: os.environ.pop(k, None) for k in ("DISCOGRAPHY_NO_GOD",)}
            try:
                with mock.patch.object(mod, "MUSIC_DIR", t / "empty music folder"):
                    self.assertEqual(mod.import_song("no_god", {}, out, 32000, FFMPEG), None)   # no key and no WAV in import/music: skipped
                result = mod.import_song("no_god", {"DISCOGRAPHY_NO_GOD": str(secret)}, out, 32000, FFMPEG)
            finally:
                for k, v in old.items():
                    if v is not None:
                        os.environ[k] = v
            title, size, seconds = result
            self.assertEqual(title, "No God Amongst Men")
            self.assertAlmostEqual(seconds, 2.0, delta=0.02)
            data = (out / "dce_no_god_amongst_men.dcm").read_bytes()
            version, rate, loop, payload, offset = dcmfile.parse(data)
            self.assertEqual((version, rate, loop, offset), (2, 32000, 0, 2048))
            self.assertEqual(len(data), size)
            for needle in (b"private folder", b"Some Artist", b"Some Song", str(t).encode()):
                self.assertNotIn(needle, data)
            self.assertEqual(sorted(p.name for p in out.iterdir()), ["dce_no_god_amongst_men.dcm", "profile_record.json"])   # no temp left behind (the disc profile record sits beside the track)

    def test_the_tracked_wav_is_the_default_source(self):
        mod = load_importer()
        key, _dcm, _title, repo_file = mod.SONGS["no_god"]
        self.assertTrue((ROOT / "import" / "music" / repo_file).is_file())   # a clean clone has the song (her order 2026-11-06)
        with tempfile.TemporaryDirectory() as t:
            music = Path(t)
            (music / repo_file).write_bytes(b"x")
            with mock.patch.object(mod, "MUSIC_DIR", music), mock.patch.dict(os.environ, {}, clear=False):
                os.environ.pop(key, None)
                self.assertEqual(mod.source_of(key, {}, repo_file), str(music / repo_file))
                self.assertEqual(mod.source_of(key, {key: " other.wav "}, repo_file), "other.wav")   # the key still wins
                self.assertIsNone(mod.source_of(key, {}, "missing.wav"))

    def test_a_missing_file_fails_and_keeps_the_old_one(self):
        mod = load_importer()
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            out = t / "out"
            out.mkdir()
            (out / "dce_no_god_amongst_men.dcm").write_bytes(b"old")
            with self.assertRaises(ValueError):
                mod.import_song("no_god", {"DISCOGRAPHY_NO_GOD": str(t / "missing.wav")}, out, 32000, FFMPEG)
            self.assertEqual((out / "dce_no_god_amongst_men.dcm").read_bytes(), b"old")


class TrackTimes(unittest.TestCase):
    """A long song name is squeezed so its time still shows (her request 2026-10-29): the album list's time rows keep their value."""

    def test_the_album_list_keeps_the_time_beside_a_long_title(self):
        src = (ROOT / "src" / "menu_draw.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn("#define LIST_KEEP_VALUE 4", src)
        # the label gets the room left of the value (and may shrink to LIST_KEEP_MIN_PCT), and the value is drawn whatever the label's width
        # pass 2 (Gouache 11-03): the room is label_room (the time row's keep_w taken off first), the floor LIST_KEEP_MIN_PCT for a kept value
        self.assertIn("int label_room = LIST_W - 8 - shift - keep_w;", src)
        self.assertIn("label_room, MD_ROW_SCALE, keep ? LIST_KEEP_MIN_PCT : 72, 0);", src)
        self.assertIn("if (!keep && room * 2 < tw(s, VALUE_FONT, it->value, VALUE_FLOOR)) return;", src)   # only a row without keep hides its value
        self.assertIn("room, VALUE_PCT, keep ? VALUE_PCT : VALUE_FLOOR, 1);", src)   # a kept time never shrinks
        # only the time rows (no subtitle) ask for it; every other list keeps the old drop-the-value rule
        self.assertIn("tr->subtitle[0] ? 0 : LIST_KEEP_VALUE", src)
        self.assertEqual(src.count("LIST_KEEP_VALUE"), 4)   # defined once, tested in list_row_at, named in its comment, set once (the track times only)


if __name__ == "__main__":
    unittest.main()
