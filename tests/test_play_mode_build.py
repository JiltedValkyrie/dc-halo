"""PLAY_MODE=build (the launcher's Just build): a build that stops at the image. For the disc profile it is the emulator: same single full quality image, same cuts, same bake record."""
import importlib.util
import os
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


launcher = load("build_mode_launcher", ROOT / "launcher/launcher.py")
profile = load("build_mode_profile", ROOT / "tools/assets/disc_profile.py")


class Launcher(unittest.TestCase):
    def test_the_mode_is_offered_and_named(self):
        self.assertIn("build", launcher.MODES)
        self.assertEqual(launcher.MODE_NAMES["build"], "Just build")
        self.assertIn("build", launcher.MODE_TEXT)
        self.assertEqual(launcher.play_mode({"PLAY_MODE": "build"}), "build")
        self.assertEqual(launcher.play_mode({"PLAY_MODE": "nonsense"}), "emulator")

    def test_the_cores_keys_are_listed(self):
        for key in ("BAKE_RESERVE_THREADS", "LAST_BUILD_SECONDS", "LAST_BUILD_CORES"):
            self.assertIn(key, launcher.OPTION_KEYS)


class DiscProfile(unittest.TestCase):
    def root_with(self, mode, cuts=None):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        config = Path(directory.name) / "config"
        config.mkdir()
        lines = [f"PLAY_MODE={mode}"] + ([f"DISC_CUTS={cuts}"] if cuts is not None else [])
        (config / "config.local").write_text("\n".join(lines) + "\n", encoding="utf-8")
        return directory.name

    def test_build_reads_as_the_emulator_with_the_same_cuts(self):
        env = {k: v for k, v in os.environ.items() if k not in ("PLAY_MODE", "DISC_CUTS")}
        with patch.dict(os.environ, env, clear=True):
            self.assertIn("build", profile.PLAY_MODES)
            root = self.root_with("build", "map_mono,music_rates,voice_rates")
            self.assertEqual(profile.play_mode(root), "emulator")
            self.assertEqual(profile.cuts(root), frozenset({"map_mono"}))   # the gdrom cuts are dropped, as for the emulator
            self.assertEqual(profile.cuts(root), profile.cuts(self.root_with("emulator", "map_mono,music_rates,voice_rates")))
            self.assertEqual(profile.play_mode(self.root_with("gdrom")), "gdrom")


if __name__ == "__main__":
    unittest.main()
