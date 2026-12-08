"""9c TREADS: the Scorpion's treads scroll (OpenCE units/vehicles.c:1887-1898 update_human_tank_physics, :716-722 left / right tread position,
shaders/shaders.c:563-697 shader_texture_animation_evaluate).

* tools/assets/texanim.py rest_incoming gives a vehicle's `left / right tread position` inputs their own kinds (TEXANIM_IN_TREAD_LEFT / _RIGHT), so the model's DCMD
  texanim header tells the runtime where to read them (b40's Scorpion: a in left, b in right).
* tests/treads_test.c on the built b40 (skipped without it): the solver runs the treads by speed -+ turn in [0, circumference); the Scorpion model's tread_left /
  tread_right records evaluate to a u offset of -position (texanim_object_values_tread).
* level.c texanim_object hands the tank's tread positions (tread / wheel circumference) to texanim_object_values_tread.
Nothing here touches a user directory: the harness lives in a temporary directory and assets_build is only read.
"""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import texanim as ta  # noqa: E402

CC = shutil.which(os.environ.get("CC", "gcc"))


class _Obj:
    def __init__(self, node):
        self.node = node


class BakeTests(unittest.TestCase):
    def test_tread_inputs_get_their_own_kinds(self):
        node = {"a in": "none", "b in": "none", "c in": "none", "d in": "none", "unit a in": "none", "unit b in": "none", "unit c in": "driver seat power",
                "unit d in": "none", "vehicle a in": "left tread position", "vehicle b in": "right tread position", "vehicle c in": "none", "vehicle d in": "engine hack"}
        kinds, values, _ = ta.rest_incoming(_Obj(node))
        self.assertEqual(kinds, [ta.IN_TREAD_LEFT, ta.IN_TREAD_RIGHT, ta.IN_REST, ta.IN_VEHICLE])   # the b40 Scorpion's inputs
        self.assertEqual(values, [0.0, 0.0, 0.0, 0.0])

    def test_the_kinds_match_the_runtime(self):
        header = (ROOT / "src/texanim.h").read_text()
        self.assertIn("TEXANIM_IN_TREAD_LEFT = 3, TEXANIM_IN_TREAD_RIGHT = 4", header)
        self.assertEqual((ta.IN_TREAD_LEFT, ta.IN_TREAD_RIGHT), (3, 4))


@unittest.skipUnless(CC, "host compiler unavailable")
class RealScorpionTests(unittest.TestCase):
    def test_b40(self):
        built = ROOT / "assets_build/b40"
        if not ((built / "vehicles.bin").exists() and (built / "models.pak").exists()):
            self.skipTest("b40 not built")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "treads_test"
            for flags in ([], ["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"]):
                subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *flags, "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                                str(ROOT / "tests/treads_test.c"), str(ROOT / "src/objfunc.c"), "-lm", "-o", str(exe)], check=True, capture_output=True, text=True)
                run = subprocess.run([str(exe), str(built)], capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, run.stdout[-3000:] + run.stderr)
                self.assertIn(" 0 failures", run.stdout)


class WiringTests(unittest.TestCase):
    def test_level_hands_the_tread_positions_to_the_shader(self):
        level = (ROOT / "src/level.c").read_text()
        self.assertIn("texanim_object_values_tread(&h, m->ta_fn, abs_index, texanim_ticks, vehicle_out, pl ? pl->mouth_aperture : 0.0f, tread_in, ta_values);", level)
        self.assertIn("tread[0] = v->tread[0] * inv; tread[1] = v->tread[1] * inv;", level)
        vehicle = (ROOT / "src/vehicle.c").read_text()
        self.assertIn("const float run[2] = { v->speed - v->turn, v->turn + v->speed };", vehicle)   # vehicles.c:1885-1886


if __name__ == "__main__":
    unittest.main()
