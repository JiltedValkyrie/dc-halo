"""S3-5: pinned-OpenCE tests find the checkout through config.local and skip, not error, when it lacks the pin."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest import mock

from tests import opence_path


def git(root, *args):
    return subprocess.run(["git", "-c", "safe.directory=*", "-C", str(root), *args], check=True, capture_output=True, text=True).stdout.strip()


class Pin(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name) / "opence"
        (self.root / "source").mkdir(parents=True)
        git(self.root, "init", "-q")
        (self.root / "source" / "a.c").write_text("x")
        git(self.root, "add", ".")
        git(self.root, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-qm", "one")
        self.head = git(self.root, "rev-parse", "HEAD")

    def resolved(self, value, revision):
        with mock.patch.dict(os.environ, {"OPENCE_SOURCE": str(value)}):
            return opence_path.pinned_opence(revision)

    def test_holds_pin_from_root_or_source_folder(self):
        for value in (self.root, self.root / "source"):
            self.assertEqual(Path(self.resolved(value, self.head)).resolve(), self.root.resolve())

    def test_missing_pin_is_none_not_an_error(self):
        self.assertIsNone(self.resolved(self.root, "1" * 40))

    def test_unset_or_absent_is_none(self):
        self.assertIsNone(self.resolved(self.root / "missing", self.head))
        with mock.patch.dict(os.environ, {"OPENCE_SOURCE": ""}), mock.patch.object(opence_path, "CONFIG", self.root / "none.cfg"):
            self.assertIsNone(opence_path.pinned_opence(self.head))

    def test_config_local_is_read(self):
        config = self.root / "config.local"
        config.write_text("OPENCE_SOURCE=" + str(self.root) + "\n")
        with mock.patch.dict(os.environ, {"OPENCE_SOURCE": ""}), mock.patch.object(opence_path, "CONFIG", config):
            self.assertEqual(Path(opence_path.pinned_opence(self.head)).resolve(), self.root.resolve())


if __name__ == "__main__":
    unittest.main()
