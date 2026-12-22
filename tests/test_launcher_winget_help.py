"""Without winget the launcher names where to get each tool by hand, and how to get winget."""
import sys
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "launcher"))
import launcher  # noqa: E402

TOOLS = {"Git": "git-scm.com", "MSYS2": "msys2.org", "FFmpeg": "gyan.dev", "GitHub CLI": "cli.github.com"}


class WingetMissing(unittest.TestCase):
    def message(self, what):
        with mock.patch.object(launcher.shutil, "which", return_value=None):
            with self.assertRaises(ValueError) as caught:
                launcher.winget("Some.Package", what)
        return str(caught.exception)

    def test_each_tool_names_its_download_and_how_to_get_winget(self):
        for what, site in TOOLS.items():
            with self.subTest(tool=what):
                text = self.message(what)
                self.assertIn("winget is not on this PC", text)
                self.assertIn(site, text)
                self.assertIn(launcher.GET_WINGET, text)

    def test_msys2_is_told_to_keep_the_default_folder(self):
        self.assertIn("C:\\msys64", self.message("MSYS2"))

    def test_an_unlisted_tool_still_gets_the_winget_link(self):
        text = self.message("Something else")
        self.assertIn("winget is not on this PC", text)
        self.assertIn(launcher.GET_WINGET, text)

    def test_every_winget_caller_has_a_download_listed(self):
        source = (ROOT / "launcher" / "launcher.py").read_text(encoding="utf-8")
        import re
        named = set(re.findall(r'^\s+winget\("[^"]+", "([^"]+)"', source, re.M))
        self.assertEqual(named, set(launcher.MANUAL_DOWNLOADS))


if __name__ == "__main__":
    unittest.main()
