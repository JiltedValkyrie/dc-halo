"""Audio quality (2026-10-22, docs/archive/audio/AUDIO.md "Audio quality"): tools/audio/convert_audio.py encodes dialogue at 22050 Hz and the cutscene pak at 44100 Hz mono (a L+R downmix);
the unit vocals keep 11025 Hz. convert_one is run here with ffmpeg and the encoder replaced, so only the command lines and the sample count are checked.
Run: python -m unittest tests.test_audio_quality"""
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "audio"))


class ConvertOneTests(unittest.TestCase):
    def setUp(self):
        import convert_audio as ca
        self.ca = ca

    def run_job(self, job, pcm_samples):
        calls = []

        def fake(args, **kwargs):
            calls.append([str(a) for a in args])
            target = Path(args[-1])
            if args[0] == "ffmpeg":
                target.write_bytes(bytes(36) + b"data" + struct.pack("<I", 2 * pcm_samples) + struct.pack("<h", 1) * pcm_samples)   # the decoded PCM (a 44 byte WAV header ending in its data chunk, as ffmpeg -fflags +bitexact writes it; convert_audio.even_wav reads it)
            else:
                target.write_bytes(b"\x00" * 16)                                       # the encoded ADPCM
            return mock.Mock(returncode=0)

        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(self.ca.subprocess, "run", side_effect=fake):
            result = self.ca.convert_one(job, "ffmpeg", "wav2adpcm", Path(tmp))
        return calls, result

    def test_a_stereo_source_downmixed_to_one_channel_is_ffmpegs_l_plus_r_and_a_mono_encode(self):
        calls, (key, data, rate, samples, rms, peak) = self.run_job(("k", bytes(72 * 4), 1, 44100, 2, 44100, 1), 1000)
        ffmpeg = calls[0]
        self.assertEqual(ffmpeg[ffmpeg.index("-ac") + 1], "1")                           # one output channel from two source channels
        self.assertEqual(ffmpeg[ffmpeg.index("-ar") + 1], "44100")
        self.assertEqual(calls[1][:3], ["wav2adpcm", "-n", "-t"])                        # no "-i": the encoder is run mono
        self.assertEqual((rate, samples), (44100, 1000))                                 # samples per channel: 1000 PCM samples, one channel

    def test_the_old_job_without_an_output_channel_count_keeps_the_source_channels(self):
        calls, (_, _, rate, samples, _, _) = self.run_job(("k", bytes(72 * 4), 1, 44100, 2, 22050), 1000)
        ffmpeg = calls[0]
        self.assertEqual(ffmpeg[ffmpeg.index("-ac") + 1], "2")
        self.assertEqual(calls[1][:4], ["wav2adpcm", "-n", "-i", "-t"])                    # stereo: interleaved encode
        self.assertEqual((rate, samples), (22050, 500))                                  # 1000 PCM samples over two channels

    def test_a_lower_source_rate_is_kept(self):
        _, (_, _, rate, _, _, _) = self.run_job(("k", bytes(36 * 4), 1, 22050, 1, 44100, 1), 100)
        self.assertEqual(rate, 22050)

    def test_the_defaults_are_the_retail_rate_for_dialogue_and_a_mono_cutscene_pak(self):
        enc = self.ca.DEFAULT_ENCODING
        self.assertEqual((enc["dialog_rate"], enc["cutscene_rate"], enc["cutscene_mono"], enc["aivox_rate"], enc["max_rate"], enc["sfx_rate"]), (22050, 44100, True, 11025, 22050, 11025))
        old = self.ca.LEGACY_ENCODING
        self.assertEqual((old["dialog_rate"], old["cutscene_rate"], old["cutscene_mono"]), (11025, 22050, False))


if __name__ == "__main__":
    unittest.main()
