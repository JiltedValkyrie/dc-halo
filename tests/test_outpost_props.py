"""OUTPOST arena prop profiles (70, docs/archive/outpost/OUTPOST.md 3.4): the host test of the mix, and the pins that keep the profile out of every arena that has none."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class OutpostProps(unittest.TestCase):
    def test_mix(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs a compiler")
        inc = ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"
        if not (inc / "sh4zam/shz_sh4zam.h").exists():
            self.skipTest("needs third_party/SH4DER-PVR/third_party/sh4zam")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "t.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(inc), str(ROOT / "tests/outpost_props_test.c"), "-lm", "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("outpost_props_test: ok", result.stdout)

    def test_wiring(self):
        level = read("src/level.c")
        self.assertIn("ff_world.prof = bsp_arena ? NULL : outpost_props_profile(ff_arenas[arena].name);", level)   # BSP arenas keep the FIREFIGHT mix
        self.assertIn("d->cls = outpost_prop_class(row->model);", level)
        header = read("src/outpost_props.h")
        self.assertIn("Halo: DCE DEPARTURE", header)
        for name in ("LANDFALL", "SALT PAN", "KESTREL YARD", "VARGA RING", "LOW CAIRN", "DEAD LIGHT"):
            self.assertIn('{ "%s",' % name, header)
        for name in ("PURGATORY", "TERMINUS"):
            self.assertNotIn('{ "%s",' % name, header)   # the two flat arenas keep the FIREFIGHT mix


if __name__ == "__main__":
    unittest.main()
