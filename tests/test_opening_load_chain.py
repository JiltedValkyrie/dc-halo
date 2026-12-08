"""The first minute of the compiled openings: which BSP switches and scenes the campaign VM raises, in order (FEATURE_GAPS F57, her c40 boot 2026-10-30: "3-4 load screens instead of 1").

tests/campaign_playthrough_test.c with PLAYTHROUGH_TRACE=<ticks> prints every event the VM raises (type, arg, aux) in tick order. c40's opening is exactly: tick 4 CAMP_BSP 2 (cutscene_insertion's
switch_bsp 2, run by the VM before the scene, convert_campaign scene_with_vm), tick 19 CAMP_MOVIE 0 (the baked insertion, after the 12 tick movie_settle), and no other BSP switch or scene before
the player has moved. So the VM does NOT chain scenes or repeat switches; the load screens come from the level glue (level.c campaign loop): the start BSP (0, the scenario's start location), the
VM's switch to BSP 2, the cinematics.bin load, and the scene's own BSP / actor load. OpenCE does the same switch (scenario.c:1056 scenario_switch_structure_bsp), hidden behind fade_out 0.
A map whose package is not built is skipped; without a host compiler the test skips."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "assets_build"
CC = shutil.which(os.environ.get("CC", "gcc"))
CAMP_MOVIE, CAMP_BSP = 0, 10   # src/campaign.h enum order


def trace(exe, map_name, ticks, raw=False):
    env = dict(os.environ, PLAYTHROUGH_TRACE=str(ticks))
    if raw:
        env["PLAYTHROUGH_NO_OPENING"] = "1"   # the script as compiled, without the opening rule
    run = subprocess.run([str(exe), str(BUILD), map_name], capture_output=True, text=True, env=env)
    rows = []
    for line in run.stdout.splitlines():
        parts = line.split()
        if len(parts) >= 11 and parts[0] == "trace":
            rows.append((int(parts[3]), int(parts[6]), int(parts[8]), int(parts[10])))   # tick, type, arg, aux
    return rows


@unittest.skipUnless(CC, "no host compiler")
class Openings(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = Path(cls.tmp.name) / "playthrough.exe"
        subprocess.run([CC, "-std=c99", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-Dmemalign(a,n)=malloc(n)",
                        str(ROOT / "tests/campaign_playthrough_test.c"), str(ROOT / "src/campaign.c"), str(ROOT / "src/autosave.c"), "-lm", "-o", str(cls.exe)], check=True, capture_output=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_c40_opening_is_one_switch_and_one_scene(self):
        if not (BUILD / "c40/campaign/c40.dccp").exists():
            self.skipTest("c40 package not built")
        raw = [r for r in trace(self.exe, "c40", 1600, raw=True) if r[1] in (CAMP_MOVIE, CAMP_BSP)]
        self.assertEqual([(8, CAMP_BSP, 2), (23, CAMP_MOVIE, 0)], [(t, ty, a) for t, ty, a, _ in raw], raw)   # the script: one switch to BSP 2, then the insertion, nothing chained

    def test_c40_starts_at_the_openings_bsp(self):
        """F61: with the rule the level starts in BSP 2, the script's own switch is a no-op, and the scene is the first thing raised: the loads of the start BSP 0 and of the switch are one."""
        if not (BUILD / "c40/campaign/c40.dccp").exists():
            self.skipTest("c40 package not built")
        out = subprocess.run([str(self.exe), str(BUILD), "c40"], capture_output=True, text=True, env=dict(os.environ, PLAYTHROUGH_TRACE="1600")).stdout
        self.assertIn("opening c40 bsp 2", out)
        rows = [r for r in trace(self.exe, "c40", 1600) if r[1] in (CAMP_MOVIE, CAMP_BSP)]
        self.assertEqual([(CAMP_MOVIE, 0)], [(ty, a) for _, ty, a, _ in rows][:1], rows)   # the first raised event of the two kinds is the scene
        self.assertTrue(all(ty != CAMP_BSP or t > 19 for t, ty, _, _ in rows), rows)   # no switch before the scene

    def test_c40_headless_pump_reaches_the_scene_with_its_checkpoint(self):
        """F61 headless opening (level.c campaign_headless_opening): the driver mirrors its event handling and the autosave machine. The scene is the next event (tick 22), the skip window's
        checkpoint (CAMP_CHECKPOINT mode 2, written two ticks after its request) exists BEFORE the scene, the window is open, every event was one the pump applies, and the BSP is already 2."""
        if not (BUILD / "c40/campaign/c40.dccp").exists():
            self.skipTest("c40 package not built")
        out = subprocess.run([str(self.exe), str(BUILD), "c40"], capture_output=True, text=True, env=dict(os.environ, PLAYTHROUGH_TRACE="1", PLAYTHROUGH_PUMP="1")).stdout
        self.assertIn("opening c40 bsp 2 headless 1", out)
        line = next(l for l in out.splitlines() if l.startswith("  pump c40"))
        fields = dict(zip(line.split()[2::2], map(int, line.split()[3::2])))
        self.assertEqual(22, fields["movie_tick"], line)   # the 2026-11-05 bake (cutscene music wakes, F-CINE-MUSIC-WAKE): 4 ticks later than the 18 before
        self.assertTrue(0 <= fields["checkpoint_write_tick"] < fields["movie_tick"], line)   # the revert target exists before the scene can be skipped
        self.assertEqual(1, fields["skip_window"], line)
        self.assertEqual(0, fields["stray"], line)
        self.assertEqual(2, fields["bsp"], line)

    def test_only_c40_is_headless(self):
        for name in ("a30", "a50", "b30", "b40", "c10", "c20", "d20", "d40"):
            if not (BUILD / name / "campaign" / f"{name}.dccp").exists():
                continue
            out = subprocess.run([str(self.exe), str(BUILD), name], capture_output=True, text=True, env=dict(os.environ, PLAYTHROUGH_TRACE="1")).stdout
            self.assertIn(f"opening {name} bsp -1 headless 0", out, name)

    def test_other_openings_are_left_alone(self):
        """Only a plain 'switch, then the scene' opening is changed: b40 (objects, vehicles and AI orders between), c20 / d20 / d40 (the scene first) keep their start BSP."""
        for name in ("a30", "a50", "b30", "b40", "c10", "c20", "d20", "d40"):
            if not (BUILD / name / "campaign" / f"{name}.dccp").exists():
                continue
            out = subprocess.run([str(self.exe), str(BUILD), name], capture_output=True, text=True, env=dict(os.environ, PLAYTHROUGH_TRACE="1")).stdout
            self.assertIn(f"opening {name} bsp -1", out, name)

    def test_openings_do_not_chain_scenes(self):
        for name in ("b40", "c20", "c40", "d20"):
            if not (BUILD / name / "campaign" / f"{name}.dccp").exists():
                continue
            movies = [r for r in trace(self.exe, name, 3000) if r[1] == CAMP_MOVIE]
            self.assertLessEqual(len(movies), 1, (name, movies))   # no second scene in the first 100 s of game time: the movie's one-way chain would show here

    def test_d20_double_switch_is_recorded(self):
        """d20 raises BSP 1 and, 4 ticks later, BSP 0 right after its scene: two loads in a row (the script's own switches). Pinned so a change shows."""
        if not (BUILD / "d20/campaign/d20.dccp").exists():
            self.skipTest("d20 package not built")
        rows = [(t, a) for t, ty, a, _ in trace(self.exe, "d20", 100) if ty == CAMP_BSP]
        self.assertEqual([(43, 1), (47, 0)], rows)   # was (27, 33): the skip window (F-D20-BOOT) and the 2026-11-05 bake (cutscene music wakes) moved the scene end


if __name__ == "__main__":
    unittest.main()
