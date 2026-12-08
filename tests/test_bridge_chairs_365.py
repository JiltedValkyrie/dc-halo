"""#365 (the skip census, 2026-11-14): the a10 bridge crew sit in their chairs. bridge_flavor object_creates the pod and pilot chairs (vehicle palette chair pod /
chair pilot: one seat, "pchair-driver" at marker "seat") and loads each crewman squad with (vehicle_load_magic <chair> "" (ai_actors bridge/<crewman>)) (OpenCE units.c
vehicle_scripting_load_magic -> unit_enter_seat). It was an "Omitted staging" note: the crew stood beside the chairs. Now each load is CAMP_ACTOR aux CAMP_ACTOR_SEAT, value the
chair's object name; src/level.c chair_seats_frame holds the living units at the chair's seat marker (GP_AI_SEATED) in "pchair-driver unarmed idle". Real a10: assets_build/a10."""
import os
import shutil
import subprocess
import sys
import tempfile
import types
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tests"))
import campaign_maps  # noqa: E402
import convert_campaign as cc  # noqa: E402
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import test_vehicle_scripts as tvs   # noqa: E402
else:
    tvs = None

CHAIR = ("ref", 0, 0x80000000)   # object name 0
SQUAD = 0x00010000
INVENTORY = {"globals": [], "trigger volumes": [], "scripts": [], "command lists": [], "object names": [{"name": "pod_2", "object type": "vehicle"}],
             "vehicles": [{"name": 0, "type": 0}], "vehicle palette": [{"name": {"path": "levels\\a10\\devices\\chairs\\chair pod\\chair pod"}}]}


def module(chairs=True):
    return types.SimpleNamespace(threads=lambda inventory, scripts: (), SKIPPED_STATICS={}, MOVIES=(), CHAIR_SEATS=chairs)


def seats(c):
    return [(r[2], r[3], r[4]) for r in c.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["actor"] and r[3] == cc.ACTOR_SEAT]


@unittest.skipUnless(INVADER, invader_defs.REASON)
class Compile(unittest.TestCase):
    def compiler(self, mod):
        nodes, data = tvs.hs_nodes(["vehicle_load_magic", CHAIR, ("text", ""), ["ai_actors", ("ref", 17, SQUAD)]])
        c = cc.Compiler(INVENTORY, {"nodes": nodes, "expressions": []}, strict=False, module=mod)
        c.owner = "bridge_flavor"
        for d in data: c.statement(d)
        return c

    def test_the_chair_load_is_a_seat_event(self):
        c = self.compiler(module())
        self.assertEqual(seats(c), [(SQUAD, cc.ACTOR_SEAT, 0.0)])
        self.assertEqual([], [a for a in c.audit if a["operation"] == "vehicle_load_magic"])

    def test_without_the_module_flag_it_stays_a_note(self):
        c = self.compiler(module(False))
        self.assertEqual(seats(c), [])
        self.assertEqual(1, sum(1 for a in c.audit if a["operation"] == "vehicle_load_magic"))

    def test_the_runtime_numbers(self):
        self.assertEqual(6, cc.ACTOR_SEAT)   # src/campaign.h CAMP_ACTOR_SEAT, after CAMP_ACTOR_FLASHLIGHT 5
        h = (ROOT / "src/campaign.h").read_text(encoding="utf-8")
        self.assertIn("CAMP_ACTOR_FLASHLIGHT,", h)
        self.assertIn("CAMP_ACTOR_SEAT };", h)
        level = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
        for needle in ('model_marker(m, "seat", chair->variant, &node, &marker)', '"pchair-driver unarmed idle%0"',
                       "else if(e.type==CAMP_ACTOR && e.aux==CAMP_ACTOR_SEAT) chair_seat_event(&e);",
                       "if (seat < 0 && a->occupied && a->state != GP_DEAD && chair_seat_index(a->id) >= 0) continue;",
                       "chair_seat_count = 0;   /* #365"):
            self.assertIn(needle, level)
        self.assertTrue(campaign_maps.load("a10").CHAIR_SEATS)
        self.assertIn("#define CHAIR_SEAT_DROP 0.35f", level)
        self.assertIn("#define VEHICLE_ACTOR_SEAT_DROP 0.35f", level)   # the chair seat drops the unit as a vehicle seat does

    def test_the_ram_offset(self):   # sky_layer's transformed vertices share the shadow scratch (9,216 B bss less)
        level = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn("float (*xv)[XF_STRIDE] = (float (*)[XF_STRIDE])sv_scratch_tris;", level)
        self.assertNotIn("static float xv[SKY_MAX_VERTICES][XF_STRIDE];", level)


@unittest.skipUnless(INVADER, invader_defs.REASON)
class RealA10(unittest.TestCase):
    def test_the_bridge_crew(self):
        d = ROOT / "assets_build/a10"
        if not (d / "campaign/inventory.json").is_file(): self.skipTest("assets_build/a10 not built")
        report = {}
        cc.package(d, None, campaign_maps.load("a10"), dry_run=True, report=report)
        comp = report["compiler"]
        names = [n["name"] for n in comp.inv["object names"]]
        got = [names[int(v)] for _, _, v in seats(comp)]
        self.assertEqual(got, [f"pod_{i}" for i in (1, 2, 3, 4, 5, 6, 8)] + ["pilot_1", "pilot_2"])   # bridge_flavor: pod_crewman_7 has no load
        self.assertEqual([], [a for a in comp.audit if a["operation"] == "vehicle_load_magic"])
        compiler = shutil.which(os.environ.get("CC", "gcc")) or ("C:/msys64/mingw64/bin/gcc.exe" if Path("C:/msys64/mingw64/bin/gcc.exe").exists() else None)
        if not compiler: self.skipTest("host C compiler missing")
        (ROOT / "build").mkdir(exist_ok=True)   # a fresh clone has no build/ (gitignored); the scratch stays off C:
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as tmp:   # the runtime accepts the package (campaign.c validates CAMP_ACTOR_SEAT)
            exe, pkg = Path(tmp) / "campaign.exe", Path(tmp) / "a10.dccp"
            pkg.write_bytes(report["files"]["a10.dccp"])
            env = dict(os.environ, PATH=str(Path(compiler).parent) + os.pathsep + os.environ.get("PATH", ""))
            subprocess.run([compiler, "-std=c99", "-fasm", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-Isrc", f"-I{ROOT / 'third_party/SH4DER-PVR/third_party/sh4zam/include'}",
                            "tests/campaign_test.c", "src/campaign.c", "-lm", "-o", str(exe)], cwd=ROOT, env=env, check=True)
            subprocess.run([str(exe), str(pkg), "load"], cwd=ROOT, env=env, check=True)


if __name__ == "__main__":
    unittest.main()
