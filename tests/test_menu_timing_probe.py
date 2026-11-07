"""Bounded menu diagnostic: aggregation, transitions, nested buckets and true OFF."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class MenuTimingProbeTests(unittest.TestCase):
    def compiler(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        return cc

    def test_aggregation_and_cap(self):
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "probe.exe"
            subprocess.run([self.compiler(), "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-DMENU_TIMING_PROBE=1", "-I" + str(ROOT / "src"),
                            str(ROOT / "tests/menu_timing_probe_test.c"), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_off_needs_no_clock_state_or_argument_symbols(self):
        source = '''#include "menu_timing_probe.h"
int main(void) {
    MTP_BEGIN(undefined_page()); MTP_OUTER(undefined_bucket());
    MTP_SCENE_BEGIN(); MTP_SCENE_END(undefined_bucket()); MTP_DISCARD();
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "off.c"
            path.write_text(source, encoding="utf8")
            for flags in ([], ["-DMENU_TIMING_PROBE=0"]):
                exe = Path(directory) / ("explicit.exe" if flags else "default.exe")
                subprocess.run([self.compiler(), "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                                *flags, "-I" + str(ROOT / "src"), str(path), "-o", str(exe)], check=True)
                subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    unittest.main()
