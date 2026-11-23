"""tests/host_cc.py (the host C compiler probes the native tests use to skip a variant this machine cannot build): the skips name what is missing, and never hide a variant the host can build."""
import unittest
from pathlib import Path
from unittest import mock

from tests import host_cc


class HostCc(unittest.TestCase):
    def test_runnable_drops_only_the_sanitize_variant_and_reports_it_skipped(self):
        variants = [("strict", []), ("sanitize", ["-fsanitize=address,undefined"]), ("fast", ["-ffast-math"])]
        with mock.patch.object(host_cc, "sanitizer_supported", return_value=False):
            got = []
            outcome = unittest.TestResult()

            class Probe(unittest.TestCase):
                def runTest(inner):
                    got.extend(name for name, _flags in host_cc.runnable(inner, variants, "cc"))

            Probe().run(outcome)
        self.assertEqual(got, ["strict", "fast"])
        self.assertEqual(len(outcome.skipped), 1)
        self.assertIn("libasan", outcome.skipped[0][1])
        with mock.patch.object(host_cc, "sanitizer_supported", return_value=True):
            self.assertEqual([n for n, _f in host_cc.runnable(self, variants, "cc")], ["strict", "sanitize", "fast"])

    def test_skip_unless_sanitizer_only_acts_on_sanitizer_flags(self):
        with mock.patch.object(host_cc, "sanitizer_supported", return_value=False):
            host_cc.skip_unless_sanitizer(self, ["-ffast-math"], "cc")   # no sanitizer asked: no skip
            with self.assertRaises(unittest.SkipTest) as raised:
                host_cc.skip_unless_sanitizer(self, ["-O1", "-fsanitize=address,undefined"], "cc")
        self.assertEqual(str(raised.exception), host_cc.SANITIZER_REASON)

    def test_the_reasons_name_what_is_missing(self):
        self.assertIn("libasan", host_cc.SANITIZER_REASON)
        self.assertIn("POSIX", host_cc.POSIX_REASON)
        self.assertNotIn("WSL", host_cc.POSIX_REASON)   # a builder reads this skip: no WSL in player or builder text
        self.assertIn("--gc-sections", host_cc.GC_REASON)

    def test_find_patch_prefers_path(self):
        with mock.patch.object(host_cc.shutil, "which", return_value="X:/bin/patch"):
            self.assertEqual(host_cc.find_patch(), "X:/bin/patch")

    def test_unload_library_is_safe_without_a_handle(self):
        class NoHandle:
            _handle = 0
        host_cc.unload_library(NoHandle())
        host_cc.unload_library(object())


class PrepareOracles(unittest.TestCase):
    def test_the_verifier_hash_is_the_one_the_response_test_pins(self):
        from tools.net import prepare_test_oracles
        self.assertIn(prepare_test_oracles.VERIFIER_SHA256, (Path(__file__).resolve().parent / "test_directory_response.py").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()

