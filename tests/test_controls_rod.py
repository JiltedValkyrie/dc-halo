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

    def test_506_rod_on_any_port(self):
        """#506: FISHING ROD (EXP) on: a rod on any port plays, the pad beside it keeps START and the menus; off: the first controller as before."""
        text = (ROOT / "src" / "controls_dc.c").read_text(encoding="utf-8").replace("\r\n", "\n")
        self.assertIn("maple_device_t *pad = controls_dc_player_pad();", text)
        player = text[text.index("static maple_device_t *pick(int want_pad) {"):]
        self.assertLess(player.index("if (controls_rod_mode) {"), player.index("return maple_enum_type(0, MAPLE_FUNC_CONTROLLER);"))
        self.assertIn("CONTROLS: fishing rod on port %c plays, pad on port %c", text)
        for path in ("src/menu.c", "src/settings.c"):
            self.assertIn("controls_rod_mode = m->controls.rod_on;", (ROOT / path).read_text(encoding="utf-8"), path)
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        self.assertIn("maple_device_t *dev = controls_dc_pad();", level)   # the gameplay loop's raw pad: not the rod (its accel Z and reel read as L + R held, the perf chord)
        self.assertIn("return dev[want_pad && q >= 0 ? q : r];", text)   # rod alone: the pad helpers fall back to the rod (it has START)


if __name__ == "__main__":
    unittest.main()
