"""A test that builds with -fsanitize must first ask whether a compiler on this machine can link the sanitizer runtime (MSYS2's MinGW gcc has no libasan / libubsan:
the link fails and the test errors instead of skipping). The probe is tests/host_cc.py (skip_unless_sanitizer, sanitizer_supported, runnable, skip_variant,
sanitizer_cc) or a local `_sanitizer_links`. A file may instead route to the POSIX compiler, skip on Windows, or gate on clang, listed in EXEMPT with the marker that proves it;
a new test_*.py that uses -fsanitize with neither fails here."""
import unittest
from pathlib import Path

TESTS = Path(__file__).resolve().parent
PROBES = ("skip_unless_sanitizer", "sanitizer_supported", "host_cc.runnable", "skip_variant", "_sanitizer_links", "sanitizer_cc")
# file -> the text that must be in it: why it needs no probe
EXEMPT = {
    "test_crossplay_public.py": "posix=True",                    # builds with the POSIX compiler (on Windows the WSL gcc, which has the sanitizers)
    "test_directory_fetch_diagnostics.py": "posix=True",        # same
    "test_opence_transport.py": "posix=True",                   # same
    "test_hud_flash.py": '@unittest.skipIf(os.name == "nt"',    # the sanitized variant is skipped on Windows
    "test_chupathingy_flow.py": "shutil.which(cc)",             # builds the sanitized variant with clang only when clang exists
    "test_controls_fuzz.py": "a host gcc without the UBSan trap",   # -fsanitize=undefined -fsanitize-trap=all needs no runtime library (MinGW links it), and a compiler that cannot build it falls back to the same checks without it
}
SELF = Path(__file__).name
SKIP_FILES = {SELF, "test_host_cc.py"}


class SanitizerProbe(unittest.TestCase):
    def test_every_sanitizer_build_asks_first(self):
        bad = []
        for path in sorted(TESTS.glob("test_*.py")):
            if path.name in SKIP_FILES:
                continue
            text = path.read_text(encoding="utf-8")
            if "-fsanitize" not in text:
                continue
            if any(p in text for p in PROBES):
                continue
            if path.name in EXEMPT and EXEMPT[path.name] in text:
                continue
            bad.append(path.name)
        self.assertEqual(bad, [], "uses -fsanitize without a sanitizer probe (tests/host_cc.py skip_unless_sanitizer) or an EXEMPT entry")

    def test_exemptions_are_not_stale(self):
        for name, marker in EXEMPT.items():
            text = (TESTS / name).read_text(encoding="utf-8")
            self.assertIn("-fsanitize", text, f"{name} no longer uses -fsanitize: drop its EXEMPT entry")
            self.assertIn(marker, text, f"{name} lost the marker that justified its exemption")
            self.assertFalse(any(p in text for p in PROBES), f"{name} has a probe now: drop its EXEMPT entry")


if __name__ == "__main__":
    unittest.main()
