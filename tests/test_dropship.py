"""Vehicles spec P-C3: the c_dropship and its riders (docs/archive/feature/VEHICLES.md "Dropships and riders").

* The compiler: vehicle_load_magic of an `ai_actors` list into a c_dropship compiles to CAMP_VEH_LOAD_SQUAD (arg the ai reference, value the SEAT MASK of the script's
  substring over the type's labels), vehicle_unload to CAMP_VEH_UNLOAD (value the mask of one seat); the substring rule of units.c (a lower case `strstr`, the empty text
  matches every seat); a module that does not simulate the dropship keeps its old behaviour (skipped and logged, or the P-A5 interim landing when it is switched on).
* The real files: tests/dropship_route_test.c runs the compiled a30 package through its 12 dropship squads and the four fly-by ships with the real vehicle table
  (assets_build/a30/vehicles.bin + vehpaths.bin).
* The level wiring (src/level.c cannot be built on the host; the glue functions run in tests/test_vehicle_scripts.py section 9): source rules.
Nothing here touches a user directory: harnesses live in a temporary directory; assets_build is only read.
"""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import types
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tests"))
import convert_campaign as cc  # noqa: E402
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import test_vehicle_scripts as tvs   # noqa: E402
else:
    tvs = None

CC = shutil.which(os.environ.get("CC", "gcc"))
A30 = ROOT / "assets_build" / "a30"
LABELS = ("c_dropship driver", "CD-passengerL01", "CD-passengerL02", "CD-passengerL03", "CD-passengerL04", "CD-passengerR01", "CD-passengerR02", "CD-passengerR03",
          "CD-passengerR04", "gunseat", "cargo_ghost01", "cargo_ghost02", "cargo_ghost03", "cargo_wraith")
SHIP = ("ref", 36, 2)
SQUAD = ("ref", 17, 0x80010003)
FLAG = ("ref", 12, 5)
INVENTORY = {
    "globals": [], "trigger volumes": [], "scripts": [],
    "object names": [{"name": "jeep", "object type": "vehicle"}, {"name": "pelican", "object type": "vehicle"}, {"name": "ship", "object type": "vehicle"}],
    "vehicles": [{"name": 0, "type": 0}, {"name": 1, "type": 1}, {"name": 2, "type": 2}],
    "vehicle palette": [{"name": {"path": "vehicles\\warthog\\warthog"}}, {"name": {"path": "vehicles\\pelican\\pelican"}}, {"name": {"path": "vehicles\\c_dropship\\c_dropship"}}],
}


def module(simulated=("warthog", "pelican", "c_dropship"), interim=False, labels=True):
    return types.SimpleNamespace(threads=lambda inventory, scripts: (), SKIPPED_STATICS={}, MOVIES=(), SIMULATED_VEHICLES=simulated, DROPSHIP_INTERIM=interim,
                                 SEAT_LABELS={"c_dropship": LABELS} if labels else {})


@unittest.skipUnless(INVADER, invader_defs.REASON)
class CompilerTests(unittest.TestCase):
    def compiler(self, *statements, mod=None, strict=False):
        nodes, data = tvs.hs_nodes(*statements)
        c = cc.Compiler(INVENTORY, {"nodes": nodes, "expressions": []}, strict=strict, module=mod or module())
        c.owner = "t"
        for d in data: c.statement(d)
        return c

    def events(self, c):
        return [tuple(r[2:]) for r in c.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["vehicle"]]

    def test_the_squad_and_the_unload_compile_to_masks(self):
        c = self.compiler(["vehicle_load_magic", SHIP, ("text", "passenger"), ["ai_actors", SQUAD]],
                          ["vehicle_unload", SHIP, ("text", "cd-passengerl01")], ["vehicle_unload", SHIP, ("text", "cd-passengerr04")], ["vehicle_unload", SHIP, ("text", "")])
        self.assertEqual(c.skips, [])
        self.assertEqual(self.events(c), [(0x80010003, 12 | 2 << 8, float(0b0000000111111110)),                    # "passenger" is the eight CD-passenger seats
                                          (0, 13 | 2 << 8, float(1 << 1)), (0, 13 | 2 << 8, float(1 << 8)), (0, 13 | 2 << 8, float(0x3fff))])   # one seat each; the empty text is every seat
        self.assertEqual([r["unloads"] for r in c.dropship_rows], [3])
        self.assertTrue(c.dropship_rows[0]["rides"])

    def test_the_substring_rule_is_units_c(self):
        """units.c vehicle_scripting_unload / _find_available_seats: strstr over the lower case label, so "l0" matches the left seats and "R" only after lower casing"""
        c = self.compiler(["vehicle_unload", SHIP, ("text", "l0")], ["vehicle_unload", SHIP, ("text", "gun")], ["vehicle_unload", SHIP, ("text", "cargo")],
                          ["vehicle_unload", SHIP, ("text", "driver")], ["vehicle_unload", SHIP, ("text", "passengerr0")])
        self.assertEqual([int(e[2]) for e in self.events(c)], [0b0000000000011110, 1 << 9, 0b11110000000000, 1 << 0, 0b0000000111100000])

    def test_a_text_that_matches_no_seat_is_refused(self):
        c = self.compiler(["vehicle_unload", SHIP, ("text", "xyzzy")])
        self.assertEqual((self.events(c), [k["op"] for k in c.skips]), ([], ["vehicle_unload"]))
        with self.assertRaises(ValueError): self.compiler(["vehicle_unload", SHIP, ("text", "xyzzy")], strict=True)
        c = self.compiler(["vehicle_load_magic", SHIP, ("text", "xyzzy"), ["ai_actors", SQUAD]])
        self.assertEqual((self.events(c), len(c.skips)), ([], 1))

    def test_a_module_without_seat_labels_cannot_compile_a_squad(self):
        c = self.compiler(["vehicle_unload", SHIP, ("text", "cd-passengerl01")], mod=module(labels=False))
        self.assertEqual((self.events(c), len(c.skips)), ([], 1))

    def test_a_module_that_does_not_simulate_the_dropship_keeps_the_old_behaviour(self):
        mod = module(simulated=("warthog", "pelican"))
        c = self.compiler(["vehicle_load_magic", SHIP, ("text", "passenger"), ["ai_actors", SQUAD]], ["object_teleport", SHIP, FLAG],
                          ["vehicle_unload", SHIP, ("text", "cd-passengerl01")], mod=mod)
        self.assertEqual(self.events(c), [])
        self.assertEqual([k["op"] for k in c.skips], ["object_teleport", "vehicle_unload"])               # P-A5: skipped and logged
        self.assertFalse(c.dropship_rows[0].get("rides"))
        # the interim landing (Decision 3) still works there ...
        c = self.compiler(["vehicle_load_magic", SHIP, ("text", "passenger"), ["ai_actors", SQUAD]], ["object_teleport", SHIP, FLAG],
                          ["vehicle_unload", SHIP, ("text", "cd-passengerl01")], mod=module(simulated=("warthog", "pelican"), interim=True))
        self.assertEqual([r[4] for r in c.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["ai"]], [float(cc.AI_OPS["ai_land"])])
        # ... and is superseded where the ship is real, even with the flag on
        c = self.compiler(["vehicle_load_magic", SHIP, ("text", "passenger"), ["ai_actors", SQUAD]], ["object_teleport", SHIP, FLAG],
                          ["vehicle_unload", SHIP, ("text", "cd-passengerl01")], mod=module(interim=True))
        self.assertEqual([r for r in c.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["ai"]], [])
        self.assertEqual([e[1] & 255 for e in self.events(c)], [12, 2, 13])

    def test_the_other_dropship_ops_are_real_when_it_is_simulated(self):
        c = self.compiler(["object_teleport", SHIP, FLAG], ["vehicle_hover", SHIP, True], ["recording_play_and_hover", SHIP, ("ref", 15, 21)],
                          ["recording_play_and_delete", SHIP, ("ref", 15, 24)], ["vehicle_hover", SHIP, False])
        self.assertEqual(c.skips, [])
        self.assertEqual([e[1] & 255 for e in self.events(c)], [2, 8, 9, 9, 8])
        self.assertEqual([e[2] for e in self.events(c) if e[1] & 255 == 9], [0.0, 1.0])                  # hover at the end, delete at the end

    def test_the_header_names_the_two_ops(self):
        header = (ROOT / "src/campaign.h").read_text()
        self.assertIn("CAMP_VEH_LOAD_SQUAD = 12", header)
        self.assertIn("CAMP_VEH_UNLOAD = 13", header)
        self.assertEqual((cc.VEH_OPS["load_squad"], cc.VEH_OPS["unload"]), (12, 13))


@unittest.skipUnless(CC and (A30 / "vehicles.bin").exists() and (A30 / "vehpaths.bin").exists() and (A30 / "campaign/a30.dccp").exists(),
                     "a30 package / vehicles.bin / vehpaths.bin not built or no host compiler")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class DropshipRouteTests(unittest.TestCase):
    """tests/dropship_route_test.c: the compiled a30 package through its 12 dropship squads and four fly-bys, with the real vehicle table (see its header comment)."""

    def test_every_squad_rides_its_ship_and_leaves_it(self):
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / "dropship_route.exe"
            build = subprocess.run([CC, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-I", str(ROOT / "src"),
                                    "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/dropship_route_test.c"), str(ROOT / "src/campaign.c"), "-lm", "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe), str(A30 / "campaign/a30.dccp"), str(A30 / "vehicles.bin"), str(A30 / "vehpaths.bin")], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("dropship route: passed", run.stdout)
            self.assertIn("12 squads (71 units, 71 seated) emptied 12, 5 of 5 fine-frame squads unloaded exactly 5 ticks apart", run.stdout)   # normal difficulty: min_count per squad (encounters.c:2205), every rider has one of the 8 seats (the 3 seatless units of the old rule were its max count)
            self.assertIn("fly-bys: 4 ships played their recording and were deleted", run.stdout)
            self.assertIn("13 ships created by the scripts, 13 flown", run.stdout)


@unittest.skipUnless(INVADER, invader_defs.REASON)
class LevelWiringRules(unittest.TestCase):
    LEVEL = (ROOT / "src/level.c").read_text()

    def body(self, name):
        return re.search(rf"^static [^\n(]*\b{name}\([^\n]*\)\s*\{{[ \t]*\r?\n.*?^\}}", self.LEVEL, re.S | re.M).group()

    def test_populate_actors_keeps_the_riders_resident(self):
        body = self.body("populate_actors")
        self.assertIn("vehicle_ride_spawns(", body)
        self.assertRegex(body, r"riding\[s->id\] \? -1\.0f")                       # a rider sorts before every other candidate

    def test_the_riders_are_bound_and_flagged_each_frame(self):
        body = self.body("vehicle_riders_frame")
        self.assertIn("vehicle_ride_bind(&vehicles, vehicle_ride_slot, NULL);", body)
        self.assertIn("GP_AI_SEATED", body)
        self.assertLess(body.index("vehicle_ride_bind"), body.index("for (int slot = 0; slot < GP_MAX_ACTORS"))

    def test_the_two_events_are_handled(self):
        body = self.body("vehicle_script_event")
        for needle in ("CAMP_VEH_LOAD_SQUAD", "CAMP_VEH_UNLOAD", "vehicle_ride_load(", "vehicle_ride_unload(", "campaign_spawn_matches(", "vehicle_actor_place_at_seat("):
            self.assertIn(needle, body, needle)

    def test_an_unloaded_unit_lands_on_the_floor(self):
        body = self.body("vehicle_actor_place_at_seat")
        self.assertIn("coll_ground(feet, 40.0f)", body)

    def test_the_c_dropship_model_is_loaded_through_the_kinematic_mask(self):
        self.assertIn("vehicle_type_kinematic(&vehicle_defs, t)", self.body("vehicle_models_load"))

    def test_no_hand_written_math_was_added(self):
        src = (ROOT / "src/vehicle.c").read_text()
        start = src.index("/* ---- squads in a dropship (P-C3) ---- */")
        block = src[start:src.index("int vehicle_rider_count")]
        self.assertIsNone(re.search(r"\b(sinf|cosf|sqrtf|atan2f|fabsf|shz_)\w*\(", block))                  # seat bookkeeping only, no vector math


if __name__ == "__main__":
    unittest.main()
