"""tests/xiso_config.py and halotags.MissingConfig: one reader (environment first, then config/config.local), a skip that names the missing key."""
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import halotags  # noqa: E402
import xiso_config  # noqa: E402


class Reader(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        (self.root / "config").mkdir()
        (self.root / "config" / "config.local").write_text("HALO_XISO=from-file.iso\nHALO2_XISO=from-file-2.iso\n# comment\n", encoding="utf-8")
        patch = mock.patch.object(halotags, "ROOT", self.root)
        patch.start()
        self.addCleanup(patch.stop)
        env = mock.patch.dict(os.environ, {}, clear=False)
        env.start()
        self.addCleanup(env.stop)
        for key in ("HALO_XISO", "HALO2_XISO"):
            os.environ.pop(key, None)

    def test_config_local_is_read_when_the_environment_is_silent(self):
        self.assertEqual(xiso_config.value("HALO_XISO"), "from-file.iso")
        self.assertEqual(xiso_config.value("HALO2_XISO"), "from-file-2.iso")

    def test_the_environment_wins_for_both_keys(self):
        os.environ["HALO_XISO"] = "from-env.iso"
        os.environ["HALO2_XISO"] = "from-env-2.iso"
        self.assertEqual((xiso_config.value("HALO_XISO"), xiso_config.value("HALO2_XISO")), ("from-env.iso", "from-env-2.iso"))

    def test_a_missing_key_is_a_skip_that_names_it(self):
        (self.root / "config" / "config.local").write_text("OTHER=1\n", encoding="utf-8")
        for key in ("HALO_XISO", "HALO2_XISO"):
            with self.assertRaises(unittest.SkipTest) as caught:
                xiso_config.require(key)
            self.assertIn(key, str(caught.exception))
            self.assertIn("config/config.local", str(caught.exception))

    def test_no_config_file_at_all_is_the_same_skip(self):
        (self.root / "config" / "config.local").unlink()
        with self.assertRaises(unittest.SkipTest):
            xiso_config.require("HALO_XISO")
        with self.assertRaises(unittest.SkipTest):
            xiso_config.load_map("a10")

    def test_load_map_without_the_key_raises_the_catchable_systemexit(self):
        (self.root / "config" / "config.local").write_text("", encoding="utf-8")
        with self.assertRaises(halotags.MissingConfig) as caught:
            halotags.load_map("a10")
        self.assertIsInstance(caught.exception, SystemExit)    # a converter on the command line still ends with the message
        self.assertNotIsInstance(caught.exception, Exception)  # no `except Exception` swallows it: a converter that needs the disc still stops
        self.assertIn("HALO_XISO", str(caught.exception))


if __name__ == "__main__":
    unittest.main()
