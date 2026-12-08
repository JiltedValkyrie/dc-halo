"""Native control identity/history and pinned native flag oracle; no runtime claim."""
import os
from tests.opence_path import config_value
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tests.opence_path import pinned_opence
from tests.test_opence_distributed import native_enum, REVISION
from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


class NativeControl(unittest.TestCase):
    def test_completed_ticks_lives_pause_and_native_flags(self):
        if not CC:
            self.skipTest("requires host C compiler")
        with tempfile.TemporaryDirectory(prefix="opence-control-") as tmp:
            tmp = Path(tmp)
            include = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam")) / "include"
            for mode, flags in (("strict", []), ("fast", ["-ffast-math", "-ffp-contract=fast"]),
                                ("sanitize", ["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"])):
                with self.subTest(mode=mode):
                    host_cc.skip_unless_sanitizer(self, flags, CC)
                    exe = tmp / (mode + ".exe")
                    subprocess.run([host_cc.cc_for(flags, CC), "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                                    "-I", str(ROOT / "src"), "-I", str(include),
                                    str(ROOT / "tests/opence_control_test.c"),
                                    str(ROOT / "src/net/opence_control.c"),
                                    str(ROOT / "src/net/opence_distributed.c"), str(ROOT / "src/net/dce_compact.c"), "-lm", "-o", str(exe)],
                                   check=True, timeout=90)
                    run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=20)
                    self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                    self.assertIn("opence_control: 0 failures", run.stdout)
                    print(mode, run.stdout.strip())

    def test_pinned_native_control_bits(self):
        pinned = pinned_opence()
        if not CC or not pinned:
            self.skipTest("requires host C compiler and pinned OpenCE source")
        source = Path(pinned)
        original = subprocess.run(["git", "-C", str(source), "show", REVISION + ":source/units/units.h"],
                                  capture_output=True, text=True, check=True).stdout
        enum = native_enum(original, "_unit_control_crouch_modifier_bit")
        with tempfile.TemporaryDirectory(prefix="opence-input-oracle-") as tmp:
            tmp = Path(tmp)
            c = tmp / "flags.c"
            c.write_text('#include <stdio.h>\n#define FLAG(x) (1u<<(x))\n' + enum +
                         '\nint main(void){ printf("%u %u %u\\n", '
                         'FLAG(_unit_control_jump_bit)|FLAG(_unit_control_action_bit)|'
                         'FLAG(_unit_control_use_equipment_bit)|FLAG(_unit_control_weapon_primary_trigger_bit)|'
                         'FLAG(_unit_control_weapon_secondary_trigger_bit)|FLAG(_unit_control_throw_grenade_bit),'
                         'FLAG(_unit_control_swap_weapons_bit),FLAG(_unit_control_crouch_modifier_bit));return 0;}\n')
            exe = tmp / "flags.exe"
            subprocess.run([CC, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", str(c), "-o", str(exe)], check=True, timeout=60)
            run = subprocess.run([str(exe)], capture_output=True, text=True, check=True, timeout=10)
            self.assertEqual(run.stdout.strip(), "14530 16384 1")


if __name__ == "__main__":
    unittest.main()
