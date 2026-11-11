"""The in-level scripted camera on c10 (the opening ride's camera_set points) runs on OpenCE's observer: sampled per tick there is no jump, the speed carries across the keyframe
(her b2 boot: "lerp those camera keyframes"). tests/scam_continuity_test.c is the sampler; the wiring pins the scope in level.c script_camera_set (a30 intro points and c10)."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


class Sampler(unittest.TestCase):
    @unittest.skipUnless(CC, "no host compiler")
    def test_no_jump_and_speed_carries(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "scc.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"), "-I", str(ROOT / "third_party/sh4der-core/include"), "-I", str(ROOT / "third_party/sh4dow-dc/include"),
                            str(ROOT / "tests/scam_continuity_test.c"), str(ROOT / "src/cam_observer.c"), "-lm", "-o", str(exe)], check=True)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(0, r.returncode, r.stdout)
            self.assertIn("scam continuity ok", r.stdout)


class Wiring(unittest.TestCase):
    def test_scope(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
        self.assertIn('if(!(mi && ((!strcmp(mi->id,"a30") && !strncmp(c->name,"intro_",6)) || !strcmp(mi->id,"c10")))) {', level)


if __name__ == "__main__":
    unittest.main()
