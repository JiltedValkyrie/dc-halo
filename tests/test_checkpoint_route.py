"""Work item H, the checkpoint audit: tests/checkpoint_route_test.c and tests/save_world_test.c on the built a30 files.

The C route test drives the compiled a30 package through its first area and the cave with the real vehicle table and the real device model, takes a checkpoint at every
CAMP_CHECKPOINT the way src/level.c save_checkpoint does and kills the player at chosen moments (right after the bridge control was pulled, after the checkpoint that holds the
bridge out, with a dropship in the air and its squad aboard). The end state of each run is compared with the run that did not die. It also quits to the title and CONTINUES from the
VMU file format (src/save_world.c, the F11 vehicle table). See the header of tests/checkpoint_route_test.c for what is and is not covered.
"""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import campaign_maps

A30 = ROOT / "assets_build/a30"
# The cave bridge scene is bypassed when campaign_maps/a30.py CUTSCENE_BRIDGE_BYPASS is True: its save is then written at the pull, not after the scene.
BRIDGE_MODE = "bypass" if campaign_maps.load("a30").CINEMATIC_BYPASS else "scene"
CC = shutil.which(os.environ.get("CC", "gcc")) or ("C:/msys64/mingw64/bin/gcc.exe" if Path("C:/msys64/mingw64/bin/gcc.exe").exists() else None)
FILES = [A30 / "campaign/a30.dccp", A30 / "vehicles.bin", A30 / "vehpaths.bin", A30 / "campaign/controls.bin"]
SOURCES = ["src/campaign.c", "src/devices.c", "src/collision.c", "src/anim.c", "src/save_world.c", "src/savegame.c", "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"]


@unittest.skipUnless(CC and all(f.exists() for f in FILES), "a30 package / vehicles.bin / vehpaths.bin / controls.bin not built or no host compiler")
class CheckpointRouteTests(unittest.TestCase):
    def build(self, folder, name, extra=()):
        exe = Path(folder) / (name + ".exe")
        env = os.environ.copy()
        env["PATH"] = str(Path(CC).parent) + os.pathsep + env.get("PATH", "")
        build = subprocess.run([CC, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"),
                                "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / f"tests/{name}.c"), *[str(ROOT / s) for s in SOURCES], *extra, "-lm", "-o", str(exe)],
                               capture_output=True, text=True, cwd=ROOT, env=env)
        self.assertEqual(build.returncode, 0, build.stderr)
        return exe, env

    def test_deaths_and_continue_leave_the_route_where_it_was(self):
        with tempfile.TemporaryDirectory() as folder:
            exe, env = self.build(folder, "checkpoint_route_test")
            run = subprocess.run([str(exe), *map(str, FILES), BRIDGE_MODE], capture_output=True, text=True, cwd=ROOT, env=env)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            out = run.stdout
            self.assertIn("checkpoint route: passed", out)
            for scenario in ("death right after the bridge control", "death after the bridge checkpoint", "death in a dropship wave", "quit and continue in a dropship wave"):
                line = [l for l in out.splitlines() if l.startswith(scenario) and "died at frame" in l]
                self.assertTrue(line, scenario)
                self.assertTrue(all(l.endswith("yes") for l in line), line)
            self.assertIn("3 vehicles, 6 riders", out)   # the Continue carried ships mid path with their squads (6 riders since 44c4d5f: heroic places the average of min_count and max_count, it was 8)

    def test_devices_and_vehicles_through_the_save_format(self):
        with tempfile.TemporaryDirectory() as folder:
            exe, env = self.build(folder, "save_world_test", [str(ROOT / "src/vehicle.c")])
            run = subprocess.run([str(exe), str(FILES[0]), str(FILES[1]), str(FILES[2])], capture_output=True, text=True, cwd=ROOT, env=env)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("save_world: passed", run.stdout)
            self.assertNotIn("skipped", run.stdout)


if __name__ == "__main__":
    unittest.main()
