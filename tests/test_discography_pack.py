"""FIREFIGHT's fight music: tools/assets/outpost_music.py's own folder (/cd/ffmusic: HOLD THE DOOR, THE WELD GIVES WAY, the QUARANTINE playlist, No God Amongst Men as gapless
looping AICA ADPCM sounds that dialogue_music_start plays, src/dialogue.c), and tools/assets/discography_pack.py, which takes the old arena copies back out of the host maps' campaign
index. The index checks below mirror dialogue_init's. Run: python tests/test_discography_pack.py"""
import getpass
import importlib.util
import os
import re
import shutil
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import dcmfile  # noqa: E402

spec = importlib.util.spec_from_file_location("discography_pack", ROOT / "tools/assets/discography_pack.py")
pack = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pack)
NONE = pack.NONE
spec = importlib.util.spec_from_file_location("outpost_music", ROOT / "tools/assets/outpost_music.py")
om = importlib.util.module_from_spec(spec)
spec.loader.exec_module(om)


def validate(index, music_len):
    """The checks of src/dialogue.c dialogue_init, on the bytes of an index and the length of the music pak."""
    entries, loops, alts, mouth = pack.parse_index(index)
    assert entries and len(entries) <= 8192 and len(loops) <= 256 and len(alts) == len(loops)
    tags = set()
    for i, e in enumerate(entries):
        tag, offset, size, samples, rate, channels, pak, gain, skip, mo, mc = e
        assert tag < 65536 and (not i or entries[i - 1][0] <= tag), "entries sorted by tag"
        assert (pak & 0x0F) <= 2 and 1 <= channels <= 2 and 4000 <= rate <= 48000 and samples and gain <= 256
        assert offset % 32 == 0 and size
        assert samples * channels == size * 2
        assert mo <= len(mouth) and mc <= len(mouth) - mo
        if (pak & 0x0F) == 0:
            assert offset + size <= music_len, "inside music.bin"
        tags.add(tag)
    for i, l in enumerate(loops):
        tag, start, loop, stop, gain, reserved, flags = l
        assert tag < 65536 and (not i or loops[i - 1][0] < tag) and gain <= 256 and not (reserved & ~1) and flags
        assert loop in tags and (start == NONE or start in tags) and (stop == NONE or stop in tags)
    for a in alts:
        assert (a[0] == NONE or a[0] in tags) and (a[1] == NONE or a[1] in tags)
    return entries, loops


def campaign_index():
    """A stand-in for build_dialogue.py's output: sound rows (one with mouth data), one loop with an alternate."""
    mouth = bytes(range(40))
    entries = [(100, 0, 64, 128, 22050, 1, 0x20, 256, 0, 0, 0), (100, 64, 96, 192, 22050, 1, 0x20, 256, 0, 0, 0), (200, 192, 32, 64, 22050, 1, 0x20, 256, 0, 8, 16)]
    loops = [(50, NONE, 100, NONE, 256, 0, 1)]
    return pack.emit_index(entries, loops, [(200, NONE)], mouth), bytes(range(224))


STREAMS = [(0xFFE1, 0xFFF1, 32000, bytes(range(256)) * 4), (0xFFE2, 0xFFF2, 32000, bytes(range(1, 255)) + b"\0\0"), (0xFFE3, 0xFFF3, 32000, b"\x11" * 100)]


class Merge(unittest.TestCase):
    def test_into_a_campaign_index(self):
        index, music = campaign_index()
        new_index, new_music = pack.merge(index, music, STREAMS)
        entries, loops = validate(new_index, len(new_music))
        self.assertEqual(len(entries), 3 + 3)
        self.assertEqual([l[0] for l in loops], [50, 0xFFF1, 0xFFF2, 0xFFF3])
        old_entries, old_loops, old_alts, old_mouth = pack.parse_index(index)
        n_entries, n_loops, n_alts, n_mouth = pack.parse_index(new_index)
        self.assertEqual(n_entries[:3], old_entries)   # what was there is unchanged, in place
        self.assertEqual(n_mouth, old_mouth)
        self.assertEqual(n_alts[0], (200, NONE))
        self.assertEqual(new_music[:len(music)], music)
        for sound_tag, loop_tag, rate, adpcm in STREAMS:
            e = next(e for e in n_entries if e[0] == sound_tag)
            self.assertEqual(new_music[e[1]:e[1] + e[2]], adpcm)
            self.assertEqual((e[4], e[5], e[6] & 0x0F, e[6] >> 4, e[7]), (rate, 1, 0, 2, 256))   # mono, the music pak, music priority, full gain
            lp = next(l for l in n_loops if l[0] == loop_tag)
            self.assertEqual((lp[1], lp[2], lp[3], lp[5], lp[6]), (NONE, sound_tag, NONE, 0, 1))   # no start / stop sound, not "once"

    def test_arena_only_pair(self):
        new_index, new_music = pack.merge(None, b"", STREAMS)
        entries, loops = validate(new_index, len(new_music))
        self.assertEqual([e[0] for e in entries], [0xFFE1, 0xFFE2, 0xFFE3])
        self.assertEqual(entries[0][1], 0)
        self.assertEqual(len(loops), 3)

    def test_running_again_changes_nothing(self):
        index, music = campaign_index()
        first = pack.merge(index, music, STREAMS)
        again = pack.merge(first[0], first[1], STREAMS)
        self.assertEqual(first, again)
        arena = pack.merge(None, b"", STREAMS)
        self.assertEqual(arena, pack.merge(arena[0], arena[1], STREAMS))

    def test_a_pak_rebuilt_underneath_is_refused(self):
        index, music = campaign_index()
        new_index, new_music = pack.merge(index, music, STREAMS)
        with self.assertRaises(ValueError):
            pack.merge(new_index, new_music[:300], STREAMS)   # music.bin shorter than the index says

    def test_a_tag_clash_is_refused(self):
        index, music = campaign_index()
        with self.assertRaises(ValueError):
            pack.merge(index, music, [(100, 0xFFF1, 32000, b"\0" * 8)])   # a sound tag the map already uses
        with self.assertRaises(ValueError):
            pack.merge(index, music, [(0xFFE1, 50, 32000, b"\0" * 8)])   # a loop tag the map already uses


class Wiring(unittest.TestCase):
    def assert_no_private_path(self, text, path):
        for forbidden in ("Downloads", "AlfaTester", "Creative", "C:/Users", "J:/", "D:/"):
            self.assertNotIn(forbidden, text, path)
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

    def test_tags_match_the_header(self):
        """The fight folder's loop rows are src/discography.h's DISCOG_TAG_*; every tag the discography ever wrote is one the strip takes back out."""
        header = (ROOT / "src/discography.h").read_text(encoding="utf-8")
        for name, tag in (("NO_GOD", 0xFFF2), ("COVENANT", 0xFFF4), ("FLOOD", 0xFFF5), ("QUARANTINE", 0xFFF6)):
            self.assertIn(f"#define DISCOG_TAG_{name} 0x{tag:X}u", header)
        self.assertEqual({l[0] for l in om.FIGHT_LOOPS}, {0xFFF2, 0xFFF4, 0xFFF5, 0xFFF6})
        self.assertTrue({l[0] for l in om.FIGHT_LOOPS} <= pack.OUR_LOOP_TAGS and set(om.FIGHT_SOUNDS) <= pack.OUR_ENTRY_TAGS)
        self.assertTrue({0xFFE1, 0xFFE3} <= pack.OUR_ENTRY_TAGS and {0xFFF1, 0xFFF3} <= pack.OUR_LOOP_TAGS)   # the retired Svet Sinteze / AnniH8tion rows
        self.assertEqual(set(pack.FIREFIGHT_HOSTS), {"c40", "d40", "b30"})
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn(f'#define FF_MUSIC_DIR "{om.FIGHT_DIR}"', level)
        dialogue = (ROOT / "src/dialogue.c").read_text(encoding="utf-8")
        self.assertIn(f"#define LOOP_GAPLESS {om.LOOP_GAPLESS}u", dialogue)
        self.assertIn(f"#define LOOP_PLAYLIST {om.LOOP_PLAYLIST}u", dialogue)

    def test_no_private_path_in_the_tools(self):
        for path in ("tools/assets/discography_pack.py", "tools/assets/outpost_music.py"):
            text = (ROOT / path).read_text(encoding="utf-8")
            self.assert_no_private_path(text, path)


class BuildMap(unittest.TestCase):
    def test_the_step_and_the_staging(self):
        spec = importlib.util.spec_from_file_location("build_map", ROOT / "tools/assets/build_map.py")
        bm = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(bm)
        for host in bm.FIREFIGHT_HOSTS:
            steps = list(bm.steps(host))
            self.assertIn("discography-arena", steps, host)   # now the strip of the old copies
            self.assertEqual(steps[steps.index("discography-arena") - 1], "dialogue" if host in bm.DIALOGUE_MAPS else "audio")
        self.assertNotIn("discography-arena", bm.steps("a30"))
        text = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        self.assertIn('if name in DIALOGUE_MAPS else ("dialogue_index.bin", "music.bin")', text)
        self.assertIn('index_rows != b"\\0\\0\\0\\0"', text)   # an index the strip emptied (c40, d40) stays off the disc
        self.assertEqual(bm.MENU_DIRS, ("ffmusic",))
        self.assertEqual(set(bm.RETIRED_MENU_FILES), {"dce_svet_sinteze.dcm", "dce_annih8tion.dcm"})
        a10 = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        a10 = a10[a10.index("def stage_a10_disc("):a10.index("def main(")]
        self.assertIn("skip = RETIRED_MENU_FILES + ", a10)   # F-DOSSIER-SAIRA-DISC: the retired songs, and the DOSSIER pak while it does not ship
        self.assertIn("f.name not in skip", a10)
        self.assertIn("for d in MENU_DIRS:", a10)

    def test_the_strip(self):
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            audio = t / "b30" / "audio"
            audio.mkdir(parents=True)
            index, music = campaign_index()
            (audio / "dialogue_index.bin").write_bytes(index)
            (audio / "music.bin").write_bytes(music)
            self.assertIsNone(pack.strip_map(audio))   # nothing of ours: untouched
            self.assertEqual(((audio / "dialogue_index.bin").read_bytes(), (audio / "music.bin").read_bytes()), (index, music))
            merged = pack.merge(index, music, STREAMS)   # what the old step left in a host
            (audio / "dialogue_index.bin").write_bytes(merged[0])
            (audio / "music.bin").write_bytes(merged[1])
            rows, size = pack.strip_map(audio)
            self.assertEqual((rows, size), (6, len(music)))
            self.assertEqual(((audio / "dialogue_index.bin").read_bytes(), (audio / "music.bin").read_bytes()), (index, music))   # the campaign's own, byte for byte
            self.assertIsNone(pack.strip_map(audio))   # again: nothing changes
            arena = t / "d40" / "audio"
            arena.mkdir(parents=True)
            only = pack.merge(None, b"", STREAMS)
            (arena / "dialogue_index.bin").write_bytes(only[0])
            (arena / "music.bin").write_bytes(only[1])
            self.assertEqual(pack.strip_map(arena), (6, 0))
            self.assertEqual(pack.parse_index((arena / "dialogue_index.bin").read_bytes())[:2], ([], []))   # no row left: dialogue_init refuses it, build_map does not stage it
            self.assertEqual(sorted(p.name for p in arena.iterdir()), ["dialogue_index.bin", "music.bin"])   # no temp left


def validate_fight(index, music_len):
    """validate() with the fight folder's loop bits (dialogue.c LOOP_BITS)."""
    entries, loops, alts, mouth = pack.parse_index(index)
    for l in loops:
        assert not (l[5] & ~(1 | om.LOOP_GAPLESS | om.LOOP_PLAYLIST))
    stripped = [(l[0], l[1], l[2], l[3], l[4], 0, l[6]) for l in loops]
    validate(pack.emit_index(entries, stripped, alts, mouth), music_len)
    return entries, loops, alts


class Fight(unittest.TestCase):
    def test_the_index_rows(self):
        streams = {0xFFE2: (64, b"\x01" * 32), 0xFFE4: (80, b"\x02" * 40), 0xFFE5: (16, b"\x03" * 8)}
        index, music = om.fight_index(streams)
        entries, loops, alts = validate_fight(index, len(music))
        self.assertEqual([e[0] for e in entries], [0xFFE2, 0xFFE4, 0xFFE5])
        for e in entries:
            self.assertEqual(music[e[1]:e[1] + e[2]], streams[e[0]][1])
            self.assertEqual((e[3], e[4], e[5], e[6] & 0x0F, e[6] >> 4), (streams[e[0]][0], 32000, 1, 0, 2))
        rows = {l[0]: (l[2], l[5], a[0]) for l, a in zip(loops, alts)}
        self.assertEqual(rows[0xFFF2], (0xFFE2, om.LOOP_GAPLESS, NONE))
        self.assertEqual(rows[0xFFF4], (0xFFE4, om.LOOP_GAPLESS, NONE))   # COVENANT: HOLD THE DOOR
        self.assertEqual(rows[0xFFF5], (0xFFE5, om.LOOP_GAPLESS, NONE))   # FLOOD: THE WELD GIVES WAY
        self.assertEqual(rows[0xFFF6], (0xFFE4, om.LOOP_GAPLESS | om.LOOP_PLAYLIST, 0xFFE5))   # QUARANTINE: the two in turn, no copy
        self.assertEqual(len(music), 32 + 64 + 8)   # each clip once, 32 byte aligned

    def test_without_no_god_the_sides_still_play(self):
        index, music = om.fight_index({0xFFE4: (8, b"\x02" * 4), 0xFFE5: (8, b"\x03" * 4)})
        entries, loops, alts = validate_fight(index, len(music))
        self.assertEqual([l[0] for l in loops], [0xFFF4, 0xFFF5, 0xFFF6])

    def test_trim_keeps_the_sound_and_whole_words(self):
        loud = struct.pack("<4h", 1000, -1000, 500, -500) * 100
        quiet = struct.pack("<h", 3) * 32000
        out = om.trim_tail(loud + quiet)
        self.assertEqual(out[:len(loud)], loud)
        self.assertEqual(len(out) // 2 % 8, 0)
        self.assertAlmostEqual(len(out) // 2 - len(loud) // 2, int(om.TAIL_KEEP_S * om.FIGHT_RATE), delta=8)

    def test_her_songs_convert(self):
        ffmpeg = shutil.which("ffmpeg")
        try:
            w2a = pack.find_wav2adpcm({"KOS_BASE": os.environ.get("KOS_BASE", str(ROOT / "third_party/KallistiOS"))})
        except ValueError:
            self.skipTest("wav2adpcm is not built")
        if not ffmpeg:
            self.skipTest("no ffmpeg")
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            src, out = t / "her songs", t / "menu"
            src.mkdir()
            out.mkdir()
            rate = 44100
            for i, (wav, _dcm, _title) in enumerate(om.SONGS.values()):   # a second of tone, then half a second of digital silence (her files end so)
                frames = b"".join(struct.pack("<hh", 6000 if (n // (40 + i)) % 2 else -6000, 2000) for n in range(rate)) + b"\0" * (rate * 2)
                head = struct.pack("<4sI4s4sIHHIIHH4sI", b"RIFF", 36 + len(frames), b"WAVE", b"fmt ", 16, 1, 2, rate, rate * 4, 4, 16, b"data", len(frames))
                (src / wav).write_bytes(head + frames)
            log = []
            om.build(out, src, ffmpeg, w2a, log=log.append)
            for _wav, dcm, _title in om.SONGS.values():
                version, r, loop, payload, offset = dcmfile.parse((out / dcm).read_bytes())
                self.assertEqual((version, r, loop, offset), (2, om.DCM_RATE, 0, 2048))   # the profile's rate: 44100 full, 22050 under the gdrom music_rates cut
                self.assertAlmostEqual(payload / 4 / r, 1.5, delta=0.01)
            entries, loops, alts = validate_fight((out / "ffmusic" / "dialogue_index.bin").read_bytes(), (out / "ffmusic" / "music.bin").stat().st_size)
            self.assertEqual([e[0] for e in entries], [0xFFE4, 0xFFE5])   # no No God Amongst Men DCM here: its row is left out
            for e in entries:
                self.assertAlmostEqual(e[3] / 32000, 1.1, delta=0.01)   # the second of tone and TAIL_KEEP_S of its silence
                self.assertEqual(e[3] % 8, 0)
            self.assertEqual(sorted(p.name for p in out.iterdir() if p.name != "profile_record.json"), sorted([v[1] for v in om.SONGS.values()] + ["ffmusic"]))   # no temp left
            for line in log:
                self.assertNotIn(str(t), line)   # no path in the log


if __name__ == "__main__":
    unittest.main()
