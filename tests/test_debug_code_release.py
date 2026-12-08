"""F-DEBUG-CODE-RELEASE: the title's debug code does nothing on a release or tester image (SERIAL_VERBOSE 0) and unlocks debug mode on a PARITYTEST image
(SERIAL_VERBOSE 1). tests/debug_code_test.c is built with src/menu.c and src/settings.c once for each value; the release build also loads a save made in debug mode."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def run(verbose):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "t.exe"
        build = subprocess.run([cc, "-std=c11", "-fasm", "-include", str(ROOT / "tests/host_no_dialogs.h"), "-Wall", "-Wextra", "-Werror", f"-DSERIAL_VERBOSE={verbose}",
                                "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/debug_code_test.c"),
                                *[str(ROOT / "src" / s) for s in ("menu.c", "settings.c", "lang.c", "controls.c", "map.c")], "-o", str(exe)], capture_output=True, text=True)
        if build.returncode:
            raise AssertionError(f"debug_code_test (SERIAL_VERBOSE={verbose}) did not build:\n{build.stdout}{build.stderr}")
        result = subprocess.run([str(exe)], capture_output=True, text=True, cwd=ROOT, timeout=60)
        if result.returncode:
            raise AssertionError(f"debug_code_test (SERIAL_VERBOSE={verbose}) exited {result.returncode}:\n{result.stdout}{result.stderr}")
        return result.stdout


class DebugCodeRelease(unittest.TestCase):
    def test_release_image_ignores_the_code(self):
        self.assertIn("debug_code_test: release no-op: ok", run(0))

    def test_paritytest_image_unlocks(self):
        self.assertIn("debug_code_test: PARITYTEST unlocks: ok", run(1))

    def test_only_paritytest_images_set_the_flag(self):
        """SERIAL_VERBOSE is 1 only for an image whose name carries PARITYTEST; a tester image's name never does."""
        make = (ROOT / "Makefile").read_text(encoding="utf-8")
        self.assertIn("SERIAL_VERBOSE ?= $(if $(findstring PARITYTEST,$(CDI_OUT)),1,0)", make)
        menu = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        self.assertIn("else if (SERIAL_VERBOSE && !menu_dev_image && pressed) {", menu)
        self.assertEqual(menu.count("menu_dev_image = 1;"), 1)   # the code is the only place a running image turns debug mode on


if __name__ == "__main__":
    unittest.main()
