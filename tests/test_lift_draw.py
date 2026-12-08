"""A machine that rode away from its rest pose (c10 lift_a descending, d40 elevator, the energy bridge slabs) is still drawn.

draw_models culled a posed machine by the placement origin, radius and cluster bits of its bind pose, so the c10 lift model vanished once the platform went down the
shaft (collision and carry still worked) and was missing in the next BSP too. OpenCE updates an object's bounds from its animated nodes and finds it by those
(render_objects.c :423 find_rendered_objects -> structure_visibility.c :723 structure_visibility_find_objects). level.c device_posed_bounds is the union of the
posed collision boxes; draw_models reads range, cluster (like a leaked object) and frustum from it when the bounds left the bind sphere.
"""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which("gcc")


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class WiringTests(unittest.TestCase):
    def test_draw_models_reads_the_posed_bounds(self):
        level = read("src/level.c")
        draw = level[level.index("static void draw_models(int translucent) {"):]
        draw = draw[:draw.index("placement_order[n].d = dist2;")]
        self.assertIn("device_posed_bounds(pl, posed_centre, &posed_radius)", draw)
        self.assertIn("const int leaked = moved_away ||", draw)   # the rest-pose clusters and portal rectangles do not apply
        self.assertIn("posed_radius > m->radius*pl->scale", draw)   # the frustum test uses the posed size
        self.assertLess(draw.index("moved_away = "), draw.index("float reach = placement_reach("))   # the range test reads the posed distance


@unittest.skipUnless(CC, "host gcc not installed")
class HostTests(unittest.TestCase):
    def test_bounds_follow_the_boxes(self):
        level = read("src/level.c")
        start = level.index("static int device_posed_bounds(")
        end = level.index("\n}\n", start) + 3   # just this helper: level.c puts other draw helpers (cine_watched, jet glow) between it and draw_models
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "lift_draw_block.h").write_text(level[start:end], encoding="utf8")
            exe = Path(tmp) / "lift_draw_test.exe"
            build = subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-Dmemalign(a,n)=malloc(n)",
                            "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", tmp, str(ROOT / "tests/lift_draw_test.c"), "-lm", "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True, cwd=ROOT, env=dict(os.environ, TEMP=tmp, TMPDIR=tmp))
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("lift_draw: ok", run.stdout)


if __name__ == "__main__":
    unittest.main()
