"""tools/assets/dialogue_census.py (docs/DIALOGUE_CENSUS.md): the rules on synthetic sounds, and the estimate against the paks a built a30 holds (skipped without the disc image or a30).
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
        import dialogue_census as dc
        self.dc = dc

    def test_xbox_adpcm_packs_64_samples_per_36_byte_block_and_pcm_two_bytes(self):
        self.assertEqual(self.dc.source_samples(dict(size=36 * 10), 1, 1), 640)
        self.assertEqual(self.dc.source_samples(dict(size=72 * 10), 2, 1), 640)       # a stereo block is 72 bytes: 64 samples per channel
        self.assertEqual(self.dc.source_samples(dict(size=1000), 1, 0), 500)

    def test_a_sound_goes_to_the_pak_convert_audio_gives_it_and_costs_its_rate(self):
        sounds = [sound(path("sound", "dialog", "a30", "line"), 44, rate=22050, sizes=(36 * 100, 36 * 100)),   # 6400 samples a permutation, 11025 Hz out: 3200 samples = 1600 bytes
                  sound(path("sound", "dialog", "a30", "other"), 47), sound(path("characters", "grunt", "yell"), 19), sound(path("sound", "music", "a30", "loop"), 32),
                  sound(path("sound", "sinomatixx", "x"), 0), sound(path("sound", "sfx", "hit"), 0, rate=44100)]
        paks, classes = self.dc.census(sounds)
        self.assertEqual((paks["dialog"]["sounds"], paks["dialog"]["perms"], paks["dialog"]["bytes"]), (2, 3, 1600 * 2 + 160))   # the second tag: 640 samples -> 320 -> 160 bytes
        self.assertEqual(classes, {"scripted dialog player": 1, "scripted dialog force unspatialized": 1})
        self.assertEqual([paks[k]["sounds"] for k in ("aivox", "music", "cutscene", "sfx")], [1, 1, 1, 1])
        self.assertEqual(paks["music"]["bytes"], 320)                                      # music keeps 22050 Hz
        self.assertEqual(paks["sfx"]["bytes"], 80)                                         # 640 samples at 44100 Hz keep 160 at 11025 Hz: 4 bit each
        self.assertEqual(paks["dialog"]["ms"], 2 * 6400 * 1000 // 22050 + 640 * 1000 // 22050)

    def test_a_stereo_clip_keeps_both_channels(self):
        paks, _ = self.dc.census([sound(path("sound", "sinomatixx", "s"), 0, channels=2, sizes=(72 * 10,))])
        self.assertEqual(paks["cutscene"]["bytes"], 640)
        self.assertEqual(paks["cutscene"]["stereo"], 1)

    def test_a_sound_without_data_is_not_counted(self):
        paks, _ = self.dc.census([sound(path("sound", "dialog", "x"), 44, sizes=(0,)), sound(path("sound", "dialog", "y"), 44, compression=2)])
        self.assertEqual(paks["dialog"]["sounds"], 0)

    def test_render_lists_every_map_and_both_discs(self):
        data = [dict(map="a30", disc=1, stream=True, tags=2, paks=self.dc.census([sound(path("sound", "dialog", "a30", "l"), 44)])[0], scripted={"scripted dialog player": 1}, folders={"a30": 1}),
                dict(map="c10", disc=2, stream=False, tags=0, paks=self.dc.census([])[0], scripted={}, folders={})]
        text = self.dc.render(data)
        self.assertIn("| a30 | 1 | yes |", text)
        self.assertIn("| c10 | 2 | NO |", text)
        self.assertIn("| 2 | c10 |", text)


A30 = ROOT / "assets_build" / "a30" / "audio"
ISO = os.environ.get("HALO_XISO", "")


@unittest.skipUnless(ISO and Path(ISO).exists() and (A30 / "dialog.bin").exists(), "needs HALO_XISO and a built a30 (assets_build/a30/audio)")
class CalibrationTests(unittest.TestCase):
    def test_the_estimate_matches_the_paks_a30_was_built_with(self):
        import dialogue_census as dc
        paks = dc.build(["a30"])[0]["paks"]
        for pak in ("dialog", "cutscene", "music", "aivox", "sfx"):
            actual = (A30 / f"{pak}.bin").stat().st_size
            self.assertAlmostEqual(paks[pak]["bytes"] / actual, 1.0, delta=0.01, msg=f"{pak}: estimate {paks[pak]['bytes']} against {actual}")


if __name__ == "__main__":
    unittest.main()
