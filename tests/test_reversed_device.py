"""F-REVERSED-DEVICE-DRAW: a reversed machine at position 0 rests on its last clip frame (OpenCE devices/devices.c :382, :1038, :1043, :1067), the frame its collision already used.
A machine that is not reversed must read as before: a10 has no reversed row, so its F78 / F82 output stays identical (test_a10_frozen_golden, test_a10_bridge_isolation).
"""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which("gcc")
SOURCE = r"""
#include <assert.h>
#include <stdio.h>
#include "devices.h"
int main(void) {
    static const float positions[] = { 0.0f, 1e-6f, 0.25f, 0.5f, 0.999f, 1.0f };
    device_t d = { 0 };
    assert(device_bind_position(&d) == 0.0f);
    for (unsigned i = 0; i < sizeof(positions) / sizeof(positions[0]); i++) {
        d.position = positions[i];
        d.dflags = 0;
        assert((d.position != device_bind_position(&d)) == (d.position != 0.0f));   /* the old test, byte for byte in result */
        d.dflags = DEVICE_F_LOOPS | DEVICE_F_DISCRETE | DEVICE_F_NOT_USABLE;
        assert((d.position != device_bind_position(&d)) == (d.position != 0.0f));
    }
    d.dflags = DEVICE_F_REVERSED;
    d.position = 0.0f;
    assert(d.position != device_bind_position(&d));   /* rests open: posed */
    d.position = 1.0f;
    assert(d.position == device_bind_position(&d));   /* frame 0: the bind pose */
    puts("reversed_device: ok");
    return 0;
}
"""


def level():
    return (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class ReversedDeviceTests(unittest.TestCase):
    def test_draw_uses_the_rule(self):
        self.assertIn("dev->position != device_bind_position(dev) ||", level())

    def test_box_keeps_step_with_the_mesh(self):
        source = (ROOT / "src/devices.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn("dev->type == 0 && !(dev->dflags & DEVICE_F_REVERSED) && dev->position >= 1.0f", source)

    def test_portal_gate_still_refuses_reversed(self):
        self.assertIn("device_posable(m) && !(dev->dflags & DEVICE_F_REVERSED)", level())

    @unittest.skipUnless(CC, "host gcc not installed")
    def test_rule(self):
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp) / "t.c"
            exe = Path(tmp) / "t.exe"
            source.write_text(SOURCE, encoding="utf-8")
            build = subprocess.run([CC, "-std=gnu17", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(source), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("reversed_device: ok", run.stdout)


if __name__ == "__main__":
    unittest.main()
