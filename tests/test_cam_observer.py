"""OpenCE's camera observer (src/cam_observer.c, camera/observer.c): host build and run of tests/cam_observer_test.c. The cutscene, scripted and
title cameras ease to each camera_set from where they are and how they move, so a new keyframe never restarts the motion from rest."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class CamObserverTests(unittest.TestCase):
    def test_observer(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc and os.name == "nt" and Path("C:/msys64/mingw64/bin/gcc.exe").exists():
            cc = "C:/msys64/mingw64/bin/gcc.exe"
        if not cc:
            self.skipTest("host C compiler missing")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "cam_observer_test.exe"
            env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", ""))
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Isrc", "-Ithird_party/SH4DER-PVR/third_party/sh4zam/include", "tests/cam_observer_test.c",
                            "src/cam_observer.c", "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c", "-lm", "-o", str(exe)], cwd=ROOT, env=env, check=True)
            out = subprocess.run([str(exe)], cwd=ROOT, env=env, capture_output=True, text=True)
            self.assertEqual(out.returncode, 0, out.stdout + out.stderr)

    def test_cutscene_scope(self):
        """Baked cutscenes on the observer: every map's scenes (2026-11-05, her "the camera needs work": OpenCE camera/observer.c runs every scripted camera),
        a10 too since her 2026-11-10 lift, docs/EXECUTIVEACTIONS.md 2026-11-10 corrected entry (it had kept the x10 flyby only)."""
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        self.assertIn("const int cine_observer_on=1;", level)   # a10 too (her 2026-11-10 lift, docs/EXECUTIVEACTIONS.md 2026-11-10 corrected entry)
        self.assertIn("if(!cine_observer_on) {", level)


if __name__ == "__main__":
    unittest.main()
