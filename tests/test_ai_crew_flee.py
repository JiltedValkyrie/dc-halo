"""F-A10-CREW-FLEE (#11): a10 containment_1's flee_crewman flees into the box the script waits for (tests/ai_crew_flee_test.c).

The squad's initial state is "fleeing" with no command list and no move positions; the mission script waits for it to stand inside volume containment_1_trigger_3
(`volume_test_objects_all`, instr 193, no timeout) before the door closes. The port's crew has no flee action (src/ai.c squad_mask / squad_tick / cover_tick), so it stands
at the spawn, 3.8 wu south of the box. src/ai.c crew_flee (2026-11-07) runs OpenCE's initial flee (actions.c:914-918, :980-1000: a forced panic flee to the defending
guard group's firing positions); this pins it over the real a10a BSP, ai.bin and src/ai.c + src/gameplay.c."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
BSP = ROOT / "assets_build/a10/bsp"
AIBIN = ROOT / "assets_build/a10/campaign/ai.bin"
INVENTORY = ROOT / "assets_build/a10/campaign/inventory.json"
SPAWN_SQUAD = "flee_crewman"


def volume_and_spawn():
    inv = json.loads(INVENTORY.read_text(encoding="utf-8"))
    vol = next(v for v in inv["trigger volumes"] if v["name"] == "containment_1_trigger_3")
    assert vol["rotation vector forward"] == [1.0, 0.0, 0.0] and vol["rotation vector up"] == [-0.0, -0.0, 1.0], "the volume is axis aligned"
    lo = vol["starting corner"]
    hi = [a + b for a, b in zip(lo, vol["ending corner offset"])]
    squad = next(s for e in inv["encounters"] for s in e["squads"] if s["name"] == SPAWN_SQUAD)
    return lo, hi, squad


def run_harness():
    compiler = shutil.which(os.environ.get("CC", "gcc"))
    if not compiler and os.name == "nt":
        candidate = Path("C:/msys64/mingw64/bin/gcc.exe")
        if candidate.exists():
            compiler = str(candidate)
    if not compiler:
        raise unittest.SkipTest("host C compiler missing")
    for need in (BSP / "a10a.dcc", BSP / "a10a.dcb", BSP / "a10a.dcv", BSP / "a10a.dcm", AIBIN, INVENTORY):
        if not need.exists():
            raise unittest.SkipTest("built a10 assets missing: %s" % need)
    lo, hi, squad = volume_and_spawn()
    spawn = squad["starting locations"][0]["position"]
    env = os.environ.copy()
    env["PATH"] = str(Path(compiler).parent) + os.pathsep + env.get("PATH", "")
    with tempfile.TemporaryDirectory() as temp:
        binary = Path(temp) / ("ai_crew_flee" + (".exe" if os.name == "nt" else ""))
        subprocess.run([compiler, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Isrc", "-Ithird_party/SH4DER-PVR/third_party/sh4zam/include", "-Dmemalign(a,n)=malloc(n)",
                        "tests/ai_crew_flee_test.c", "src/ai.c", "src/ai_nav.c", "src/campaign.c", "src/gameplay.c", "src/weapon.c", "src/collision.c",
                        "src/actor_mover.c", "src/bipmove.c", "src/objcoll.c", "-lm", "-o", str(binary)], cwd=ROOT, env=env, check=True)
        args = [str(BSP / "a10a.dcc"), str(BSP / "a10a.dcb"), str(BSP / "a10a.dcv"), str(AIBIN)] + ["%.4f" % v for v in (*spawn, *lo, *hi)]
        out = subprocess.run([str(binary), *args], cwd=ROOT, env=env, capture_output=True, text=True)
    return out, lo, hi, spawn


class CrewFlee(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.out, cls.lo, cls.hi, cls.spawn = run_harness()
        cls.values = {}
        for line in cls.out.stdout.splitlines():
            parts = line.split()
            if len(parts) >= 2:
                try:
                    cls.values[parts[0]] = [float(x) for x in parts[1:]]
                except ValueError:
                    pass

    def test_the_harness_passes_over_real_data(self):
        self.assertEqual(self.out.returncode, 0, self.out.stdout + self.out.stderr)
        self.assertIn("ok", self.out.stdout)

    def test_the_spawn_is_outside_the_box_the_script_waits_for(self):
        # source pin: the spawn is south of the volume's lower y (3.8 wu, the evidence in #11); if the data moves, the row needs a look
        self.assertLess(self.spawn[1], self.lo[1] - 3.0)
        self.assertGreater(self.hi[1], self.lo[1] + 8.0)

    def test_the_crew_flees_into_the_box(self):
        v = self.values
        self.assertGreater(v["crew_path"][0], 3.8, "it stood still: the crew flee is gone")
        self.assertGreaterEqual(v["crew_inside_tick"][0], 0.0)
        self.assertLess(v["crew_inside_tick"][0], 180.0)   # within the forced 6 s (action_flee.c:355)
        x, y = v["crew_end"]
        self.assertTrue(self.lo[0] <= x <= self.hi[0] and self.lo[1] <= y <= self.hi[1], (x, y))
        self.assertEqual(v["crew_dead"][0], 0.0)

    def test_source_crew_only(self):
        ai = (ROOT / "src/ai.c").read_text(encoding="utf-8")
        self.assertIn("    if (a->kind == GP_CREW && crew_flee(s, d, g, w, u, a, slot, slice)) return;\n    uint32_t mask = squad_mask(", ai)
        gp = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")
        self.assertIn("if (gameplay_actor_panic_defense(a) || a->kind == GP_CREW) {", gp)   # the crew keeps ai.c's flee bits (defensive_crouch_update)
        self.assertIn("if (!try_to_panic(s, d, w, g, u, a, slot, AI_PANIC_INITIAL_FLEE, 1)) return 0;", ai)   # forced, as action_flee_setup(..., TRUE, ...)
        self.assertIn("u->state = AI_STATE_NONE;", ai)   # the initial state is used once (actions.c:914-918)


if __name__ == "__main__":
    unittest.main()
