"""x30 (the Autumn's last cutscene): the halo_closeup planes take OpenCE's object orientation, and the Covenant bolts detonate on the hull.

OpenCE traces are in src/euler_ce.h (objects.c:4101, matrix_math.c:656-686) and the level.c comment of cinematic_projectiles (projectiles.c)."""
import os
import re
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
CC = shutil.which("gcc") or shutil.which("cc")
BIN = ROOT / "assets_build/a10/campaign/cinematics.bin"


def body(name, text=LEVEL):
    m = re.search(r"^(?:static )?[^\n(]*\b" + name + r"\([^)]*\) \{.*?^\}", text, re.M | re.S)
    assert m, name
    return m.group()


@unittest.skipUnless(CC, "no host compiler")
class EulerTests(unittest.TestCase):
    def test_euler_ce_header_matches_matrix4x3_rotation_from_angles(self):
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / "euler_ce_test.exe"
            env = dict(os.environ, PATH=str(Path(CC).parent) + os.pathsep + os.environ.get("PATH", ""))
            build = subprocess.run([CC, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                                    "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/euler_ce_test.c"),
                                    str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)],
                                   capture_output=True, text=True, cwd=ROOT, env=env)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True, cwd=ROOT, env=env)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("euler_ce OK", run.stdout)


class LevelContractTests(unittest.TestCase):
    def test_planet_backdrops_use_the_openCE_orientation(self):
        models = body("cinematic_models")
        self.assertIn("euler_ce_rotation(a->yaw,a->pitch,a->roll,a->offset[3],p->r);", models)
        self.assertIn('"cinematics\\\\scenery\\\\planets\\\\", 27', LEVEL)
        self.assertEqual(len("cinematics\\scenery\\planets\\"), 27)
        # a path or a vehicle path keeps its own pose convention
        self.assertIn("a->path<0 && a->vpath<0", models)

    def test_bolts_detonate_before_the_events_are_drained(self):
        fn = body("cinematic_projectiles")
        self.assertIn("coll_trace(from,to,0.0f,&t)", fn)
        self.assertIn("t.material>=5 && t.material<=7", fn)          # the metal material types, projectile material_responses[5..7]
        self.assertIn("cinematic_projectile_stop(", fn)
        self.assertLess(LEVEL.index("cinematic_projectiles(frame);"), LEVEL.index("while(cinematic_pop_event(&event)) {"))
        for name in ("shz_vec3_magnitude", "shz_vec3_lerp", "shz_atan2f", "shz_asinf"):   # SH4ZAM for the maths
            self.assertIn(name, fn)


@unittest.skipUnless(BIN.exists(), "assets_build/a10 cinematics.bin not built")
class BuiltFileTests(unittest.TestCase):
    def test_x30_bolts_carry_the_hull_detonation_effect(self):
        data = BIN.read_bytes()
        magic, version, scenes, count, size, _ = struct.unpack_from("<4s5I", data, 0)
        self.assertEqual((magic, version, size), (b"DCCI", 1, 48))
        first, n = struct.unpack_from("<2I", data, 24 + 2 * 16)
        base = 24 + scenes * 16
        velocity = [struct.unpack_from("<4I8f", data, base + (first + i) * size) for i in range(n)]
        velocity = [e for e in velocity if e[1] == 29]
        self.assertGreaterEqual(len(velocity), 10)
        for e in velocity:
            self.assertGreater(e[7], 0.0, "metal types 5, 6, 7 of the covenant blast bolt detonate with an effe (value[3..5])")
            self.assertEqual((e[7], e[8]), (e[8], e[9]))


if __name__ == "__main__":
    unittest.main()
