"""Reproducible ADPCM: an odd sample count must not leave a byte of whatever memory held (#315 follow-up, 2026-11-13).

KOS utils/wav2adpcm pcm2adpcm packs two samples a byte and writes the byte on the second one: an odd last sample stays in buf_sample and the
output's last byte (mono; stereo: one byte of the channel halves) is never written, so it holds whatever malloc returned (MEASURED: a30
audio/aivox.bin, 618 of its 2,435 odd-sample clips differed between two bakes, every one in its last byte; the bytes read like text).
The generators pad the PCM to an even sample count (one zero sample) before the encoder: same size for mono, the byte is the encoded last
sample and a silent one. Needs KOS_BASE with utils/wav2adpcm built (skipped otherwise). Run from tests/."""
import array
import shutil
import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools" / "audio"))
sys.path.insert(0, str(ROOT / "tools"))
import convert_audio as ca  # noqa: E402


def encoder():
    base = ca.config().get("KOS_BASE")
    for name in ("wav2adpcm.exe", "wav2adpcm"):
        p = Path(base or "") / "utils" / "wav2adpcm" / name
        if base and p.is_file():
            return p
    return None


WAV2ADPCM = encoder()
FFMPEG = ca.config().get("FFMPEG") or shutil.which("ffmpeg")
PCM = [((i * 7919) % 20000) - 10000 for i in range(3901)]   # odd, as the first a30 aivox clip (3,901 samples, 1,951 bytes)


class EvenWav(unittest.TestCase):
    def test_even_wav_adds_one_silent_frame_and_fixes_both_sizes(self):
        raw = array.array("h", PCM[:5]).tobytes()
        wav = b"RIFF" + struct.pack("<I", 36 + len(raw)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 1, 8000, 16000, 2, 16) + b"data" + struct.pack("<I", len(raw)) + raw
        out = ca.even_wav(wav, 1)
        self.assertEqual(len(out), len(wav) + 2)
        self.assertEqual(struct.unpack_from("<I", out, 4)[0], 36 + len(raw) + 2)
        self.assertEqual(struct.unpack_from("<I", out, 40)[0], len(raw) + 2)
        self.assertEqual(out[-2:], b"\0\0")
        self.assertEqual(ca.even_wav(out, 1), out)   # already even: unchanged
        stereo = array.array("h", PCM[:6]).tobytes()   # 3 frames of 2 samples
        wav2 = b"RIFF" + struct.pack("<I", 36 + len(stereo)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 2, 8000, 32000, 4, 16) + b"data" + struct.pack("<I", len(stereo)) + stereo
        self.assertEqual(len(ca.even_wav(wav2, 2)), len(wav2) + 4)   # stereo: one frame = two samples


@unittest.skipUnless(WAV2ADPCM, "KOS_BASE utils/wav2adpcm not built")
class Encoders(unittest.TestCase):
    def test_ambient_bank_odd_clip_is_the_same_bytes_every_time(self):
        import numpy as np
        import ambient_bank as ab
        with tempfile.TemporaryDirectory() as tmp:
            runs = {ab.adpcm(np.array(PCM, "<i2"), 8000, WAV2ADPCM, Path(tmp), key) for key in ("a", "b" * 120, "c" * 40)}
            even = ab.adpcm(np.array(PCM + [0], "<i2"), 8000, WAV2ADPCM, Path(tmp), "even")
        self.assertEqual(len(runs), 1, "the last byte follows the encoder's heap")
        self.assertEqual(runs, {even})   # one silent sample more: the same 1,951 bytes
        self.assertEqual(len(even), 1951)

    @unittest.skipUnless(FFMPEG, "no ffmpeg (FFMPEG or PATH)")
    def test_convert_audio_odd_clip_is_the_same_bytes_every_time(self):
        raw = array.array("h", PCM).tobytes()
        with tempfile.TemporaryDirectory() as tmp:
            outs = {ca.convert_one((key, raw, 0, 8000, 1, 8000), FFMPEG, str(WAV2ADPCM), Path(tmp))[1:4] for key in ("a", "b" * 120, "c" * 40)}
            even = ca.convert_one(("even", array.array("h", PCM + [0]).tobytes(), 0, 8000, 1, 8000), FFMPEG, str(WAV2ADPCM), Path(tmp))[1]
        self.assertEqual(len(outs), 1, "the last byte follows the encoder's heap")
        data, rate, samples = outs.pop()
        self.assertEqual(data, even)   # the heap byte can repeat inside one test run: the encoded last sample + a silent one is the reference
        self.assertEqual((len(data), rate, samples), (1951, 8000, 3901))   # the real sample count, the same size


class Wiring(unittest.TestCase):
    def test_both_generators_pad_before_the_encoder(self):
        text = (ROOT / "tools" / "audio" / "convert_audio.py").read_text(encoding="utf-8")
        body = text[text.index("def convert_one("):text.index("def main(")]
        self.assertLess(body.index("even_wav("), body.index("subprocess.run([wav2adpcm"))
        text = (ROOT / "tools" / "assets" / "ambient_bank.py").read_text(encoding="utf-8")
        body = text[text.index("def adpcm(pcm, rate, wav2adpcm, tmp, key):"):]
        self.assertLess(body.index("% 2"), body.index("subprocess.run([str(wav2adpcm)"))


if __name__ == "__main__":
    unittest.main()
