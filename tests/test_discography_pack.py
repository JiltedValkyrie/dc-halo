"""DISCOGRAPHY arena copies (tools/assets/discography_pack.py): the songs as looping AICA ADPCM sounds in the host map's campaign index, so FIREFIGHT can play them through
dialogue_music_start (src/dialogue.c). The index checks below mirror dialogue_init's. Run: python tests/test_discography_pack.py"""
import getpass
import importlib.util
import os
import shutil
import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import dcmfile  # noqa: E402

spec = importlib.util.spec_from_file_location("discography_pack", ROOT / "tools/assets/discography_pack.py")
pack = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pack)
NONE = pack.NONE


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
    def test_tags_match_the_header(self):
        header = (ROOT / "src/discography.h").read_text(encoding="utf-8")
        for name, (file_name, sound_tag, loop_tag) in pack.SONGS.items():
            self.assertIn(f"0x{loop_tag:X}u", header)
            self.assertIn(f'"/cd/{file_name}"', header)
        imp = importlib.util.spec_from_file_location("imp", ROOT / "tools/import-discography.py")
        mod = importlib.util.module_from_spec(imp)
        imp.loader.exec_module(mod)
        self.assertEqual([v[1] for v in mod.SONGS.values()], [v[0] for v in pack.SONGS.values()])   # the same files, the same order
        self.assertEqual(set(pack.FIREFIGHT_HOSTS), {"c40", "d40", "b30"})

    def test_no_private_path_in_the_tool(self):
        text = (ROOT / "tools/assets/discography_pack.py").read_text(encoding="utf-8")
        for forbidden in ("Downloads", "AlfaTester", "Creative", getpass.getuser(), "C:/Users", "J:/"):
            self.assertNotIn(forbidden, text)


class BuildMap(unittest.TestCase):
    def test_the_step_and_the_staging(self):
        spec = importlib.util.spec_from_file_location("build_map", ROOT / "tools/assets/build_map.py")
        bm = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(bm)
        for host in bm.FIREFIGHT_HOSTS:
            steps = list(bm.steps(host))
            self.assertIn("discography-arena", steps, host)
            self.assertEqual(steps[steps.index("discography-arena") - 1], "dialogue" if host in bm.DIALOGUE_MAPS else "audio")
        self.assertNotIn("discography-arena", bm.steps("a30"))
        text = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        self.assertIn('if name in DIALOGUE_MAPS else ("dialogue_index.bin", "music.bin")', text)   # a d40 arena-only index stages without the stale dialog / cutscene streams

    def test_no_imported_song_touches_nothing(self):
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            (t / "menu").mkdir()
            audio = t / "b30" / "audio"
            audio.mkdir(parents=True)
            index, music = campaign_index()
            (audio / "dialogue_index.bin").write_bytes(index)
            (audio / "music.bin").write_bytes(music)
            self.assertIsNone(pack.pack_map(audio, t / "menu", "ffmpeg", "wav2adpcm"))
            self.assertEqual(((audio / "dialogue_index.bin").read_bytes(), (audio / "music.bin").read_bytes()), (index, music))


class Encode(unittest.TestCase):
    def test_a_song_becomes_mono_adpcm_entries_in_an_arena_only_map(self):
        ffmpeg = shutil.which("ffmpeg")
        try:
            w2a = pack.find_wav2adpcm({"KOS_BASE": os.environ.get("KOS_BASE", str(ROOT / "third_party/KallistiOS"))})
        except ValueError:
            self.skipTest("wav2adpcm is not built")
        if not ffmpeg:
            self.skipTest("no ffmpeg")
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            menu = t / "menu"
            menu.mkdir()
            rate = 32000
            frames = rate * 2
            pcm = b"".join(struct.pack("<hh", 6000 if (i // 40) % 2 else -6000, -3000) for i in range(frames))
            (menu / "dce_annih8tion.dcm").write_bytes(dcmfile.pack(pcm, rate))
            audio = t / "d40" / "audio"
            names, size, fresh = pack.pack_map(audio, menu, ffmpeg, w2a)
            self.assertTrue(fresh)
            self.assertEqual([n for n, _ in names], ["annih8tion"])
            self.assertAlmostEqual(names[0][1] * 2, frames, delta=64)   # 4 bit mono: two samples a byte
            entries, loops = validate((audio / "dialogue_index.bin").read_bytes(), (audio / "music.bin").stat().st_size)
            self.assertEqual((entries[0][0], loops[0][0], entries[0][4]), (0xFFE3, 0xFFF3, 32000))
            before = ((audio / "dialogue_index.bin").read_bytes(), (audio / "music.bin").read_bytes())
            pack.pack_map(audio, menu, ffmpeg, w2a)
            self.assertEqual(before, ((audio / "dialogue_index.bin").read_bytes(), (audio / "music.bin").read_bytes()))   # idempotent on the files
            self.assertEqual(sorted(p.name for p in audio.iterdir()), ["dialogue_index.bin", "music.bin"])   # no temp left


if __name__ == "__main__":
    unittest.main()
