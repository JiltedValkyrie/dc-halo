"""The disc profile (tools/assets/disc_profile.py, AGENTS.md "Disc profiles", docs/BUILD.md "Disc profile").

Pins: nothing is cut by default and a default bake is unchanged (the encoding dict, the ffmpeg arguments, no record file); DISC_CUTS and PLAY_MODE decide the
active cuts (a gdrom-only cut outside gdrom is dropped, an unknown name is an error); each cut changes exactly its own numbers; the song tools, build_map and
convert_audio read the profile; verify_build_inputs refuses audio or songs baked with another profile."""
import json
import os
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools" / "audio"))
import disc_profile as dp  # noqa: E402
import verify_build_inputs as vbi  # noqa: E402
from convert_audio import DEFAULT_ENCODING, pak_channels, pak_rate  # noqa: E402

ENC = dict(DEFAULT_ENCODING, sfx_classes={}, sfx_tiers="x")


def env(**kw):
    """DISC_CUTS / PLAY_MODE for one test; a missing key is removed from the environment (config.local is not read: root points to an empty folder)."""
    base = {k: v for k, v in os.environ.items() if k not in ("DISC_CUTS", "PLAY_MODE")}
    base.update({k: v for k, v in kw.items() if v is not None})
    return mock.patch.dict(os.environ, base, clear=True)


class Default(unittest.TestCase):
    def test_default_is_map_mono_only(self):
        """Her 2026-11-01 ruling: map music mono in every play mode; nothing else is cut unless DISC_CUTS asks (and gdrom allows)."""
        for mode in (None, "emulator", "gdemu", "gdrom"):
            with env(PLAY_MODE=mode), tempfile.TemporaryDirectory() as empty:
                self.assertEqual(dp.cuts(Path(empty)), frozenset({"map_mono"}), mode)
                self.assertEqual(dp.signature(root=Path(empty)), "map_mono")
        self.assertEqual(dp.DEFAULT_ON, ("map_mono",))
        with env(DISC_CUTS=""), tempfile.TemporaryDirectory() as empty:
            self.assertEqual(dp.cuts(Path(empty)), frozenset())   # an empty value is none: the full quality bake stays possible
            self.assertEqual(dp.signature(root=Path(empty)), "full")

    def test_default_encoding_and_ffmpeg_arguments_are_unchanged(self):
        enc = dict(ENC)
        self.assertIs(dp.encoding_extra(enc, frozenset()), enc)   # the very same dict: audio_manifest.json is byte-identical
        for out, src in ((22050, 22050), (22050, 44100), (44100, 44100), (11025, 11025)):
            with env(), tempfile.TemporaryDirectory():
                self.assertEqual(dp.resample_args(out, src, active=frozenset()), ["-ar", str(out)])
        self.assertEqual((pak_rate("music", enc), pak_channels("music", 2, enc), pak_rate("dialog", enc), pak_rate("cutscene", enc)), (22050, 2, 22050, 44100))
        self.assertEqual(dp.song_rate(44100, frozenset()), 44100)
        self.assertEqual(dp.song_rate(32000, frozenset()), 32000)

    def test_no_record_file_for_full(self):
        with tempfile.TemporaryDirectory() as t:
            self.assertFalse(dp.write_record(t, "songs", "full"))
            self.assertFalse((Path(t) / dp.RECORD).exists())
            self.assertEqual(dp.baked_signature(t, "songs"), "full")
            self.assertTrue(dp.write_record(t, "songs", "map_mono"))
            self.assertEqual(dp.baked_signature(t, "songs"), "map_mono")
            self.assertTrue(dp.write_record(t, "songs", "full"))   # a record that exists is brought back to "full"
            self.assertEqual(dp.baked_signature(t, "songs"), "full")


class Selection(unittest.TestCase):
    def cuts(self, **kw):
        with env(**kw), tempfile.TemporaryDirectory() as empty:
            return dp.cuts(Path(empty))

    def test_gdrom_only_cuts_need_gdrom(self):
        self.assertEqual(self.cuts(DISC_CUTS="map_mono,music_rates,voice_rates", PLAY_MODE="emulator"), {"map_mono"})
        self.assertEqual(self.cuts(DISC_CUTS="map_mono,music_rates,voice_rates", PLAY_MODE="gdemu"), {"map_mono"})
        self.assertEqual(self.cuts(DISC_CUTS="map_mono,music_rates,voice_rates", PLAY_MODE="gdrom"), {"map_mono", "music_rates", "voice_rates"})
        self.assertEqual(self.cuts(DISC_CUTS="music_rates", PLAY_MODE="nonsense"), frozenset())   # a typo is the emulator, as launcher.py reads it
        self.assertEqual(self.cuts(DISC_CUTS="", PLAY_MODE="gdrom"), frozenset())

    def test_unknown_cut_is_an_error(self):
        with self.assertRaises(ValueError):
            self.cuts(DISC_CUTS="map_mono,half_the_game")

    def test_signature_is_sorted_and_names_what_is_active(self):
        self.assertEqual(dp.signature(frozenset({"voice_rates", "map_mono"})), "map_mono+voice_rates")


class Cuts(unittest.TestCase):
    def test_map_mono_changes_the_music_channels_only(self):
        enc = dp.encoding_extra(dict(ENC), frozenset({"map_mono"}))
        self.assertEqual((pak_channels("music", 2, enc), pak_channels("dialog", 2, enc), pak_channels("sfx", 2, enc)), (1, 2, 2))
        self.assertEqual((pak_rate("music", enc), pak_rate("dialog", enc), pak_rate("cutscene", enc)), (22050, 22050, 44100))
        self.assertEqual(enc["profile"], "map_mono")

    def test_music_rates(self):
        enc = dp.encoding_extra(dict(ENC), frozenset({"music_rates"}))
        self.assertEqual((pak_rate("music", enc), pak_rate("dialog", enc), pak_channels("music", 2, enc)), (22050, 22050, 2))   # the map music keeps its rate
        self.assertEqual((dp.song_rate(44100, frozenset({"music_rates"})), dp.song_rate(32000, frozenset({"music_rates"})), dp.song_rate(22050, frozenset({"music_rates"}))),
                         (22050, 22050, 22050))

    def test_voice_rates(self):
        enc = dp.encoding_extra(dict(ENC), frozenset({"voice_rates"}))
        self.assertEqual((pak_rate("dialog", enc), pak_rate("cutscene", enc), pak_rate("aivox", enc), pak_rate("music", enc)), (16000, 33000, 11025, 22050))
        self.assertEqual(enc["cutscene_mono"], True)

    def test_resample_args_lower_with_a_sinc_filter(self):
        on = frozenset({"music_rates"})
        self.assertEqual(dp.resample_args(22050, 44100, active=on), ["-af", "aresample=resampler=soxr:precision=28:osr=22050"])
        self.assertIn("filter_size=64", dp.resample_args(22050, 44100, ffmpeg_has_soxr=False, active=on)[1])
        self.assertEqual(dp.resample_args(22050, 22050, active=on), ["-ar", "22050"])
        self.assertEqual(dp.resample_args(22050, 44100, active=frozenset()), ["-ar", "22050"])   # a default bake keeps its plain -ar


class Readers(unittest.TestCase):
    def read(self, rel):
        return (ROOT / rel).read_text(encoding="utf-8")

    def test_disc_profile_uses_the_standard_library_only(self):
        """verify_build_inputs imports it, and make disc may run that under the MSYS2 python (no numpy, no Pillow)."""
        src = self.read("tools/assets/disc_profile.py")
        imports = {line.split()[1].split(".")[0] for line in src.splitlines() if line.startswith(("import ", "from "))}
        self.assertLessEqual(imports, {"json", "os", "pathlib", "subprocess"})

    def test_the_tools_read_the_profile(self):
        for rel in ("tools/audio/convert_audio.py", "tools/audio/stitch_music.py", "tools/extract-menu-audio.py", "tools/import-discography.py",
                    "tools/extract-gallery-music.py", "tools/extract-h2-music.py", "tools/assets/export_credits_audio.py", "tools/assets/build_map.py"):
            self.assertIn("disc_profile", self.read(rel), rel)
        self.assertIn("disc_profile.song_rate(CREDITS_RATE)", self.read("tools/assets/build_map.py"))
        self.assertIn("disc_profile.encoding_extra(encoding)", self.read("tools/audio/convert_audio.py"))
        self.assertIn("disc_profile.write_record", self.read("tools/extract-menu-audio.py"))

    def test_the_song_tools_keep_source_rates_apart_from_the_baked_rate(self):
        for rel in ("tools/extract-gallery-music.py", "tools/extract-h2-music.py"):
            text = self.read(rel)
            self.assertIn("OUT_RATE = disc_profile.song_rate(RATE)", text, rel)
            self.assertIn("dcmfile.pack(", text)
            self.assertNotIn("dcmfile.pack(join(pieces), RATE", text)
            self.assertNotIn('b"".join(pieces), RATE', text)


class Verify(unittest.TestCase):
    def setUp(self):
        self.t = tempfile.TemporaryDirectory()
        self.root = Path(self.t.name)
        (self.root / "config").mkdir()
        self.built, self.disc = self.root / "assets_build", self.root / "disc"
        (self.built / "a50" / "audio").mkdir(parents=True)
        (self.built / "menu").mkdir()
        self.disc.mkdir()

    def tearDown(self):
        self.t.cleanup()

    def manifest(self, profile=None):
        enc = {"max_rate": 22050} if profile is None else {"max_rate": 22050, "profile": profile}
        (self.built / "a50" / "audio" / "audio_manifest.json").write_text(json.dumps({"encoding": enc}), encoding="utf-8")

    def problems(self, cuts=None, mode="emulator"):
        (self.root / "config" / "config.local").write_text(f"PLAY_MODE={mode}\n" + (f"DISC_CUTS={cuts}\n" if cuts is not None else ""), encoding="utf-8")
        with env():
            return vbi.profile_problems(self.disc, self.built, self.root)

    def test_default_is_clean(self):
        self.manifest("map_mono")
        self.assertEqual(self.problems(), [])
        self.manifest()   # a bake made before the default flipped is stale
        self.assertTrue(any("'full', this build uses 'map_mono'" in p for p in self.problems()))

    def test_audio_baked_with_another_profile_is_refused(self):
        self.manifest()
        self.assertTrue(any("a50: audio was baked with the disc profile 'full'" in p for p in self.problems("map_mono")))
        self.manifest("map_mono")
        self.assertEqual(self.problems("map_mono"), [])
        self.assertTrue(any("'map_mono', this build uses 'full'" in p for p in self.problems("")))

    def test_gdrom_only_cut_outside_gdrom_is_not_asked_for(self):
        self.manifest()
        self.assertEqual(self.problems("music_rates,voice_rates", "gdemu"), [])
        self.assertTrue(self.problems("music_rates,voice_rates", "gdrom"))

    def test_song_record(self):
        self.manifest()
        dp.write_record(self.built / "menu", "menu_music", "music_rates")
        self.assertTrue(any("menu_music was baked" in p for p in self.problems()))
        self.assertEqual([p for p in self.problems("music_rates", "gdrom") if "menu_music" in p], [])

    def test_staged_song_above_the_cut_rate_is_refused(self):
        self.manifest("music_rates+voice_rates")
        (self.disc / "gallery_ending.dcm").write_bytes(b"DCM2" + struct.pack("<I", 44100) + bytes(8))
        self.assertTrue(any("gallery_ending.dcm is 44100 Hz" in p for p in self.problems("music_rates,voice_rates", "gdrom")))
        (self.disc / "gallery_ending.dcm").write_bytes(b"DCM2" + struct.pack("<I", 22050) + bytes(8))
        self.assertEqual(self.problems("music_rates,voice_rates", "gdrom"), [])

    def song(self, folder, name, rate):
        (folder / name).write_bytes(b"DCM2" + struct.pack("<I", rate) + bytes(8))

    def test_outpost_songs_follow_the_profile_both_ways(self):
        self.manifest("map_mono")
        for folder in (self.built / "menu", self.disc):
            self.song(folder, "dce_outpost_opening.dcm", 44100)
        self.assertEqual([p for p in self.problems("map_mono") if "outpost_opening" in p], [])   # full mode: 44100 is right
        self.song(self.disc, "dce_outpost_opening.dcm", 22050)
        self.assertTrue(any("disc/dce_outpost_opening.dcm is 22050 Hz" in p and "at 44100" in p for p in self.problems("map_mono")))   # an old bake under full mode
        self.song(self.built / "menu", "dce_outpost_flood.dcm", 22050)
        self.assertTrue(any("menu/dce_outpost_flood.dcm is 22050 Hz" in p for p in self.problems("map_mono")))

    def test_outpost_songs_under_the_gdrom_cut_are_22050(self):
        self.manifest("map_mono+music_rates")
        self.song(self.built / "menu", "dce_outpost_endtheme.dcm", 22050)
        self.assertEqual([p for p in self.problems("map_mono,music_rates", "gdrom") if "outpost_endtheme" in p], [])
        self.song(self.built / "menu", "dce_outpost_endtheme.dcm", 44100)
        self.assertTrue(any("menu/dce_outpost_endtheme.dcm is 44100 Hz" in p and "at 22050" in p for p in self.problems("map_mono,music_rates", "gdrom")))

    def test_a_dithered_bitmaps_pak_is_stale_while_the_dither_is_off(self):
        self.manifest("map_mono")
        src = self.root / "tools" / "assets"
        src.mkdir(parents=True)
        (src / "convert_bitmaps.py").write_text("DITHER_BAKE = False\n", encoding="utf-8")
        rows = lambda mark: json.dumps([{"data": [{"dither": mark}, {"bytes": 4}]}])
        (self.built / "a50" / "bitmaps.json").write_text(rows("current"), encoding="utf-8")
        self.assertEqual([p for p in self.problems("map_mono") if "dither" in p], [])      # today's bytes: fine
        (self.built / "a50" / "bitmaps.json").write_text(rows("dither"), encoding="utf-8")
        self.assertTrue(any("a50: bitmaps.pak was baked with the texture dither on (1 bitmaps)" in p for p in self.problems("map_mono")))
        fix = [p for p in self.problems("map_mono") if "dither on" in p][0]
        self.assertIn("--only bitmaps,hud-sprites,models", fix)   # the whole chain, not a bare --only bitmaps (it would drop what later steps append)
        (src / "convert_bitmaps.py").write_text("DITHER_BAKE = True\n", encoding="utf-8")
        self.assertEqual([p for p in self.problems("map_mono") if "dither" in p], [])      # dither back on: the marked pak is right

    def test_unknown_cut_is_reported(self):
        self.assertTrue(any("half_the_game" in p for p in self.problems("half_the_game")))


if __name__ == "__main__":
    unittest.main()
