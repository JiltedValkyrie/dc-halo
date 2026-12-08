"""#272 (her b2 / b13: no Wraith ever fires): vehicle_load_magic of an `ai_actors` squad into a simulated Wraith or Ghost compiles to CAMP_VEH_LOAD_SQUAD with the seat
mask of the script's text (units.c vehicle_scripting_load_magic), as the Banshee's and the dropship's. Before, it fell to the "Omitted staging" note and the Wraiths stood
empty (c40 e5_a, e46_a, e50_a, e62_a; b40 9 rows). A map that does not simulate the type keeps the note (a50, a30, d40, b30). The runtime seats them (src/vehicle.c
vehicle_ride_load: the driver seat, the Wraith's driver + gunner by the seat flags): tests/wraith_load_test.c on the real c40 table."""
import shutil
import subprocess
import sys
import tempfile
import types
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
C40_VEHICLES = ROOT / "assets_build" / "c40" / "vehicles.bin"
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tests"))
import convert_campaign as cc  # noqa: E402
import test_vehicle_scripts as tvs  # noqa: E402

WRAITH, GHOST = ("ref", 36, 0), ("ref", 36, 1)
SQUAD = ("ref", 17, 0x80010003)

INVENTORY = {
    "globals": [], "trigger volumes": [], "scripts": [], "command lists": [],
    "object names": [{"name": "w1", "object type": "vehicle"}, {"name": "g1", "object type": "vehicle"}],
    "vehicles": [{"name": 0, "type": 0}, {"name": 1, "type": 1}],
    "vehicle palette": [{"name": {"path": "vehicles\\wraith\\wraith"}}, {"name": {"path": "vehicles\\ghost\\ghost"}}],
}


def module(simulated=("ghost", "wraith")):
    return types.SimpleNamespace(threads=lambda inventory, scripts: (), SKIPPED_STATICS={}, MOVIES=(), SIMULATED_VEHICLES=simulated, DROPSHIP_INTERIM=False,
                                 SEAT_LABELS={"wraith": ("wraith-driver",), "ghost": ("G-driver", "G-driver elite")})


class WraithGhostLoad(unittest.TestCase):
    def compiler(self, *statements, mod=None):
        nodes, data = tvs.hs_nodes(*statements)
        c = cc.Compiler(INVENTORY, {"nodes": nodes, "expressions": []}, strict=False, module=mod or module())
        c.owner = "t"
        for d in data: c.statement(d)
        return c

    def events(self, c):
        return [tuple(r[2:]) for r in c.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["vehicle"]]

    def test_the_squad_goes_into_the_wraith_driver_seat(self):
        c = self.compiler(["vehicle_load_magic", WRAITH, ("text", "driver"), ["ai_actors", SQUAD]])
        self.assertEqual(self.events(c), [(0x80010003, cc.VEH_OPS["load_squad"] | 0 << 8, 1.0)])   # the one seat: mask 1

    def test_the_ghost_takes_both_driver_seats_by_text(self):
        c = self.compiler(["vehicle_load_magic", GHOST, ("text", "driver"), ["ai_actors", SQUAD]])
        self.assertEqual(self.events(c), [(0x80010003, cc.VEH_OPS["load_squad"] | 1 << 8, 3.0)])   # G-driver and G-driver elite match "driver"
        c = self.compiler(["vehicle_load_magic", GHOST, ("text", "elite"), ["ai_actors", SQUAD]])
        self.assertEqual(self.events(c), [(0x80010003, cc.VEH_OPS["load_squad"] | 1 << 8, 2.0)])

    @unittest.skipUnless(shutil.which("gcc") and C40_VEHICLES.exists(), "gcc or the baked c40 vehicles.bin unavailable")
    def test_the_runtime_seats_driver_and_gunner_on_c40(self):
        """tests/wraith_load_test.c on the real c40 vehicles.bin: the Wraith's wraith-driver (seat flags driver + gunner) gives its rider both slots, the Ghost's the driver."""
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "wraith_load_test.exe"
            subprocess.run(["gcc", "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/wraith_load_test.c"), "-lm", "-o", str(exe)], check=True, capture_output=True)
            run = subprocess.run([str(exe), str(C40_VEHICLES)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout)
        self.assertIn("8 checks, 0 failures", run.stdout)

    def test_a_map_that_does_not_simulate_the_type_keeps_the_note(self):
        c = self.compiler(["vehicle_load_magic", WRAITH, ("text", "driver"), ["ai_actors", SQUAD]], mod=module(simulated=("warthog",)))
        self.assertEqual(self.events(c), [])


if __name__ == "__main__":
    unittest.main()
