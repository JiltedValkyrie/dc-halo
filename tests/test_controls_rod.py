"""#351: a Dreamcast fishing rod plugged into the port reads as a plain pad (accel Z on the left trigger at rest 128, accel X / Y on the second stick) and would hold L forever and drift the
look. controls_dc.c detects it by its product name (controls_rod_name: the type word equals a dual-analog pad's) and src/controls.h controls_rod_filter drops the trigger and second-stick channels; the thumb stick and the buttons stay.
Host test tests/controls_rod_test.c with a fake cont_cond; the KOS call itself is pinned in the source."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")


class RodFilter(unittest.TestCase):
    def test_host_filter(self):
        cc = shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)
        if not cc:
            self.skipTest("no host gcc")
        env = dict(os.environ)
        env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "controls_rod_test.exe"
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/controls_rod_test.c"), "-o", str(exe)], check=True, env=env)
            run = subprocess.run([str(exe)], capture_output=True, text=True, env=env)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("controls_rod_test: ok", run.stdout)

    def test_controls_dc_calls_it_after_the_pad_is_read(self):
        text = (ROOT / "src" / "controls_dc.c").read_text(encoding="utf-8").replace("\r\n", "\n")
        call = text.index("if (controls_rod_name(pad->info.product_name, (unsigned)sizeof(pad->info.product_name))) {")
        self.assertGreater(call, text.index("in->second_stick = controls_second_stick_decide("))   # after the second stick was worked out (#442: the decision, not the raw bits)
        self.assertLess(call, text.index("if (s->buttons & CONT_START) in->start = 1;"))
        body = text[call:call + 900]
        self.assertIn("controls_rod_filter(in);", body)
        # FISHING ROD (EXP): the layer's raw values and its step are taken BEFORE the filter zeroes the channels
        self.assertLess(body.index("in->rod_raw[0] = (int8_t)s->joy2x;"), body.index("controls_rod_filter(in);"))
        self.assertLess(body.index("controls_rod_step(&rod, in, dt);"), body.index("controls_rod_filter(in);"))
        self.assertEqual(text.count("controls_rod_filter("), 1)
        self.assertIn("controls_padlog_due(&plog, pad, word)", text)   # the type word and name logged once per device
        self.assertLess(text.index("controls_padlog_due(&plog, pad, word)"), call)


if __name__ == "__main__":
    unittest.main()
