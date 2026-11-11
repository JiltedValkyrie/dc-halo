"""The scripted actor flashlight (src/actor_flashlight.h, a50's marines): the cone, the cap, the runtime hook. Inert until the converter emits CAMP_ACTOR_FLASHLIGHT."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")


class ActorFlashlight(unittest.TestCase):
    def test_header(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"), "-I", str(ROOT / "third_party/sh4der-core/include"), "-I", str(ROOT / "third_party/sh4dow-dc/include"),
                            str(ROOT / "tests/actor_flashlight_test.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True).stdout
        self.assertIn("actor flashlight: ok", out, out)

    def test_runtime_reads_the_state_bit_only_in_live_lighting(self):
        finish = LEVEL[LEVEL.index("static void dyn_frame_finish(void) {"):]
        finish = finish[:finish.index("dyn_lights_on =")]
        self.assertIn("actor_flashlights_push()", finish)   # inside `if (live)`: OBJECT LIGHTING LIGHTS and up
        self.assertRegex(LEVEL, re.compile(r"static void actor_flashlights_push\(void\) \{.*?CAMPAIGN_SPAWN_F_FLASHLIGHT", re.S))


if __name__ == "__main__":
    unittest.main()
