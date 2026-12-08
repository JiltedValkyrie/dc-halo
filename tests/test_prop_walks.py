"""K2-C2: walking next to placed scenery on OpenCE's mover (tests/prop_walk_test.c), the props being features of collision_move_pill: no lip step, no post clip.

The reviewer finding behind it: the prop lip step (AMOVE_PROP_LIP) was the main prop mover (it fired in 61% of prop contacts), trapped the player on common props (a10b 'h oxy tank'), and the actors'
single plane prop post clip blocked them 1.5-9x more than the old mover. With the props as features (scratchpad sweeps, docs/PERF_NOTES.md "K2-C2": 258,318 walks of 12 BSPs) the player's hard blocks
are 1.06% against 5.71% of the HEAD mover and the actors' 1.19% against 15.85%. This test keeps a small, fast version of that sweep: 500 starts a BSP, the fallback slide as the other mover.
Needs assets_build/<map> (bsp/*.dcc / .dcm, campaign/objcoll.pak / objfeat.pak, placements.json) and host gcc; each BSP skips without them."""
import json
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CASES = (("a30", "a30_a"), ("b30", "b30a"), ("a10", "a10b"), ("a10", "x10hangar"))


def compiler():
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc and os.name == "nt" and Path("C:/msys64/mingw64/bin/gcc.exe").exists():
        cc = "C:/msys64/mingw64/bin/gcc.exe"
    if not cc:
        raise unittest.SkipTest("host C compiler missing")
    return cc


class PropWalks(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc = compiler()
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = Path(cls.tmp.name) / ("prop_walk_test.exe" if os.name == "nt" else "prop_walk_test")
        cls.env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", ""))
        subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Isrc", "-Ithird_party/SH4DER-PVR/third_party/sh4zam/include", "-Dmemalign(a,n)=malloc(n)", "tests/prop_walk_test.c", "src/actor_mover.c",
                        "src/bipmove.c", "src/objcoll.c", "src/collision.c", "-lm", "-o", str(cls.exe)], cwd=ROOT, env=cls.env, check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def sweep(self, map_name, bsp):
        root = ROOT / "assets_build" / map_name
        need = [root / "bsp" / f"{bsp}.dcc", root / "bsp" / f"{bsp}.dcm", root / "campaign/objcoll.pak", root / "campaign/objfeat.pak", root / "placements.json"]
        if not all(p.exists() for p in need):
            self.skipTest(f"{map_name} not built")
        rows = json.loads((root / "placements.json").read_text())
        scenery = Path(self.tmp.name) / f"{bsp}.txt"
        scenery.write_text("".join("%d %f %f %f %f %f %f\n" % (e["model_tag"], *e["pos"], *e["rot"]) for e in rows
                                   if bsp in e["bsps"] and e["model_tag"] is not None and not e.get("pl_disabled") and e["kind_id"] in (0, 6, 7)))
        run = subprocess.run([str(self.exe), str(need[0]), str(need[1]), str(need[2]), str(need[3]), str(scenery), "500"], cwd=ROOT, env=self.env, capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        walks = int(re.search(r"walks (\d+)", run.stdout).group(1))
        pl = [int(v) for v in re.search(r"player_hard_blocks_mover (\d+) fallback (\d+)", run.stdout).groups()]
        ac = [int(v) for v in re.search(r"actor_walks (\d+) actor_blocked_mover (\d+) fallback (\d+)", run.stdout).groups()]
        return walks, pl, ac

    def check(self, map_name, bsp):
        walks, (mover, fallback), (actor_walks, actor_mover, actor_fallback) = self.sweep(map_name, bsp)
        self.assertGreater(walks, 300, f"{bsp}: the sweep found {walks} prop-touching walks (vacuous)")
        self.assertGreater(fallback, 10, f"{bsp}: the comparison mover is never blocked: the sweep proves nothing")
        self.assertLessEqual(mover, fallback + 2, f"{bsp}: the player on the mover is blocked more often than the plain slide ({mover} vs {fallback} of {walks})")
        self.assertLessEqual(mover, 0.05 * walks, f"{bsp}: {mover} of {walks} walks hard blocked")
        self.assertLessEqual(actor_mover, actor_fallback + 2, f"{bsp}: actors on the mover are blocked more than on the plain slide ({actor_mover} vs {actor_fallback} of {actor_walks})")
        self.assertLessEqual(actor_mover, 0.02 * actor_walks, f"{bsp}: {actor_mover} of {actor_walks} actor walks hard blocked")

    def test_a30_start_cave(self):
        self.check("a30", "a30_a")

    def test_b30_a(self):
        self.check("b30", "b30a")

    def test_a10_b(self):
        self.check("a10", "a10b")

    def test_x10_hangar(self):
        self.check("a10", "x10hangar")


if __name__ == "__main__":
    unittest.main()
