import argparse
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import convert_video


class VideoTests(unittest.TestCase):
    def test_movie_basename_rejects_paths_and_oversized_names(self):
        for name in ("../intro", "x/y", "C:\\x", "", "a" * 32, "x10.pcm"):
            with self.assertRaises(argparse.ArgumentTypeError):
                convert_video.movie_name(name)
        self.assertEqual(convert_video.movie_name("x10"), "x10")

    def test_missing_disc_movie_preserves_existing_assets(self):
        (ROOT / "build").mkdir(exist_ok=True)   # a fresh clone has no build/ (gitignored); the scratch stays off C:
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as tmp:
            tmp = Path(tmp)
            for filename in ("intro.m1v", "intro.adpcm", "x10.vqv", "x10.pcm", "x10.json"):
                (tmp / filename).write_bytes(b"existing")
            with patch.object(convert_video.ht, "config", return_value={"FFMPEG": "unused", "HALO_XISO": "unused"}), \
                 patch.object(convert_video, "XIso") as disc:
                disc.return_value.read_file.side_effect = FileNotFoundError("x10")
                with self.assertRaisesRegex(SystemExit, "absent on disc"):
                    convert_video.main(["--name", "x10", "--out", str(tmp)])
                disc.return_value.f.close.assert_called_once()
            self.assertEqual(len(list(tmp.iterdir())), 5)
            self.assertTrue(all(path.read_bytes() == b"existing" for path in tmp.iterdir()))


if __name__ == "__main__":
    unittest.main()
