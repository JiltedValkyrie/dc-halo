"""tools/assets/dialogue_census.py (docs/DIALOGUE_CENSUS.md): the rules on synthetic sounds, and the legacy estimate against the paks a built a30 holds (skipped without the disc image or a30).
Run: python -m unittest tests.test_dialogue_census"""
import os
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools" / "audio"))
BS = chr(92)


def path(*parts):
    return BS.join(parts)


def sound(name, sound_class=0, rate=22050, channels=1, compression=1, sizes=(36 * 10,), longest=1000):
    return dict(name=name, sound_class=sound_class, rate=rate, channels=channels, compression=compression, longest_permutation_ms=longest,
                perms=[dict(size=s) for s in sizes])


class CensusTests(unittest.TestCase):
    def setUp(self):
        import convert_audio as ca
        import dialogue_census as dc
        self.dc, self.ca = dc, ca

    def test_xbox_adpcm_packs_64_samples_per_36_byte_block_and_pcm_two_bytes(self):
        self.assertEqual(self.dc.source_samples(dict(size=36 * 10), 1, 1), 640)
        self.assertEqual(self.dc.source_samples(dict(size=72 * 10), 2, 1), 640)       # a stereo block is 72 bytes: 64 samples per channel
        self.assertEqual(self.dc.source_samples(dict(size=1000), 1, 0), 500)

    def sounds(self):
        return [sound(path("sound", "dialog", "a30", "line"), 44, rate=22050, sizes=(36 * 100, 36 * 100)),   # 6400 samples a permutation at 22050 Hz
                sound(path("sound", "dialog", "a30", "other"), 47), sound(path("characters", "grunt", "yell"), 19), sound(path("sound", "music", "a30", "loop"), 32),
                sound(path("sound", "sinomatixx", "x"), 0, rate=44100, channels=2, sizes=(72 * 10,)), sound(path("sound", "sfx", "hit"), 0, rate=44100)]

    def test_dialogue_keeps_the_retail_rate_and_cutscene_sound_is_a_mono_downmix_since_2026_10_22(self):
        paks, classes = self.dc.census(self.sounds())
        self.assertEqual((paks["dialog"]["sounds"], paks["dialog"]["perms"], paks["dialog"]["bytes"]), (2, 3, 3200 * 2 + 320))      # 22050 Hz kept: 4 bit a sample
        self.assertEqual(classes, {"scripted dialog player": 1, "scripted dialog force unspatialized": 1})
        self.assertEqual([paks[k]["sounds"] for k in ("aivox", "music", "cutscene", "sfx")], [1, 1, 1, 1])
        self.assertEqual(paks["cutscene"]["bytes"], 320)                                    # 640 samples at 44100 Hz, ONE channel: 4 bit each
        self.assertEqual(paks["cutscene"]["stereo"], 1)                                     # the source is stereo, the pak is not
        self.assertEqual(paks["music"]["bytes"], 320)                                       # music keeps 22050 Hz
        self.assertEqual(paks["sfx"]["bytes"], 80)                                          # 640 samples at 44100 Hz keep 160 at 11025 Hz
        self.assertEqual(paks["aivox"]["bytes"], 160)                                       # the vocals keep 11025 Hz: 640 samples at 22050 Hz -> 320

    def test_the_legacy_encoding_is_what_the_built_paks_held(self):
        paks, _ = self.dc.census(self.sounds(), self.ca.LEGACY_ENCODING)
        self.assertEqual(paks["dialog"]["bytes"], 1600 * 2 + 160)                           # 11025 Hz
        self.assertEqual(paks["cutscene"]["bytes"], 320)                                    # 22050 Hz stereo: both channels stored, the same bytes as 44100 Hz mono

    def test_the_converter_encoding_rules(self):
        enc, old = self.ca.DEFAULT_ENCODING, self.ca.LEGACY_ENCODING
        self.assertEqual([self.ca.pak_rate(p, enc) for p in ("dialog", "cutscene", "music", "sfx", "aivox")], [22050, 44100, 22050, 11025, 11025])
        self.assertEqual([self.ca.pak_rate(p, old) for p in ("dialog", "cutscene", "music", "sfx", "aivox")], [11025, 22050, 22050, 11025, 11025])
        self.assertEqual([self.ca.pak_channels(p, 2, enc) for p in ("cutscene", "music", "dialog", "sfx")], [1, 2, 2, 2])      # only the cutscene pak is downmixed
        self.assertEqual(self.ca.pak_channels("cutscene", 2, old), 2)
        self.assertEqual(self.ca.pak_channels("cutscene", 1, enc), 1)

    def test_a_sound_without_data_is_not_counted(self):
        paks, _ = self.dc.census([sound(path("sound", "dialog", "x"), 44, sizes=(0,)), sound(path("sound", "dialog", "y"), 44, compression=2)])
        self.assertEqual(paks["dialog"]["sounds"], 0)

    def test_render_lists_every_map_and_both_discs_with_the_old_sizes(self):
        sounds = [sound(path("sound", "dialog", "a30", "l"), 44)]
        data = [dict(map="a30", disc=1, stream=True, tags=2, paks=self.dc.census(sounds)[0], was=self.dc.census(sounds, self.ca.LEGACY_ENCODING)[0],
                     scripted={"scripted dialog player": 1}, folders={"a30": 1}),
                dict(map="c10", disc=2, stream=False, tags=0, paks=self.dc.census([])[0], was=self.dc.census([])[0], scripted={}, folders={})]
        text = self.dc.render(data)
        self.assertIn("| a30 | 1 | yes |", text)
        self.assertIn("| c10 | 2 | NO |", text)
        self.assertIn("| 2 | c10 |", text)
        self.assertIn("(was)", text)


A30 = ROOT / "assets_build" / "a30" / "audio"
ISO = os.environ.get("HALO_XISO", "")


@unittest.skipUnless(ISO and Path(ISO).exists() and (A30 / "dialog.bin").exists() and not (A30 / "audio_manifest.json").read_text(encoding="utf-8").count('"encoding"'),
                     "needs HALO_XISO and an a30 built with the legacy encoding (assets_build/a30/audio before the 2026-10-22 rates)")
class CalibrationTests(unittest.TestCase):
    def test_the_legacy_estimate_matches_the_paks_a30_was_built_with(self):
        import dialogue_census as dc
        paks = dc.build(["a30"])[0]["was"]
        for pak in ("dialog", "cutscene", "music", "aivox", "sfx"):
            actual = (A30 / f"{pak}.bin").stat().st_size
            self.assertAlmostEqual(paks[pak]["bytes"] / actual, 1.0, delta=0.01, msg=f"{pak}: estimate {paks[pak]['bytes']} against {actual}")


@unittest.skipUnless(ISO and Path(ISO).exists() and (A30 / "dialog.bin").exists() and (A30 / "audio_manifest.json").read_text(encoding="utf-8").count('"encoding"'),
                     "needs HALO_XISO and an a30 built with the 2026-10-22 encoding")
class NewCalibrationTests(unittest.TestCase):
    def test_the_estimate_matches_the_paks_a30_is_built_with_now(self):
        import dialogue_census as dc
        import json
        encoding = json.loads((A30 / "audio_manifest.json").read_text(encoding="utf-8"))["encoding"]   # the rates a30 was baked with: a disc profile cut (map_mono, BUILD.md) makes music mono
        paks = dc.build(["a30"], encoding)[0]["paks"]
        for pak in ("dialog", "cutscene", "music", "aivox", "sfx"):
            actual = (A30 / f"{pak}.bin").stat().st_size
            self.assertAlmostEqual(paks[pak]["bytes"] / actual, 1.0, delta=0.01, msg=f"{pak}: estimate {paks[pak]['bytes']} against {actual}")


if __name__ == "__main__":
    unittest.main()
