"""#356 (the skip census, 2026-11-14): vehicle_load_magic of an `ai_actors` squad into a simulated covenant gun turret compiles to CAMP_VEH_LOAD_SQUAD with the seat mask of the
script's text (units.c vehicle_scripting_load_magic -> unit_enter_seat -> unit_update_driver_and_gunner), as the Wraith's and Ghost's (#272). Before, it fell to the "Omitted staging"
note: d40 enc7_7 (enc7_7_cov/left_gunner, right_gunner into enc7_7_turret_left / _right, the Maw's end turrets) and b40 ext_a_setup (ext_a_turret_a) stood empty and their gunners
fought on foot (b40 cinematic_ext_a_dropship_b: ext_a_dropship_turret too). The runtime seats them (src/vehicle.c vehicle_ride_load: a simulated, non-kinematic vehicle's gunner seat, sim_seat). The real-map checks read assets_build/d40, b40."""
import sys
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

TURRET = ("ref", 36, 0)
SQUAD = ("ref", 17, 0x80010003)

INVENTORY = {
    "globals": [], "trigger volumes": [], "scripts": [], "command lists": [],
    "object names": [{"name": "t1", "object type": "vehicle"}],
    "vehicles": [{"name": 0, "type": 0}],
    "vehicle palette": [{"name": {"path": "vehicles\\c gun turret\\c gun turret"}}],
}


def module(simulated=("c gun turret",)):
    return types.SimpleNamespace(threads=lambda inventory, scripts: (), SKIPPED_STATICS={}, MOVIES=(), SIMULATED_VEHICLES=simulated, DROPSHIP_INTERIM=False,
                                 SEAT_LABELS={"c gun turret": ("GT-gunner",)})


@unittest.skipUnless(INVADER, invader_defs.REASON)
class TurretLoad(unittest.TestCase):
    def compiler(self, *statements, mod=None):
        nodes, data = tvs.hs_nodes(*statements)
        c = cc.Compiler(INVENTORY, {"nodes": nodes, "expressions": []}, strict=False, module=mod or module())
        c.owner = "t"
        for d in data: c.statement(d)
        return c

    def events(self, c):
        return [tuple(r[2:]) for r in c.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["vehicle"]]

    def test_the_gunner_takes_the_turret_seat(self):
        c = self.compiler(["vehicle_load_magic", TURRET, ("text", "gunner"), ["ai_actors", SQUAD]])
        self.assertEqual(self.events(c), [(0x80010003, cc.VEH_OPS["load_squad"] | 0 << 8, 1.0)])   # GT-gunner: mask 1
        self.assertEqual([], [a for a in c.audit if a["operation"] == "vehicle_load_magic"])

    def test_a_map_that_does_not_simulate_the_turret_keeps_the_note(self):
        c = self.compiler(["vehicle_load_magic", TURRET, ("text", "gunner"), ["ai_actors", SQUAD]], mod=module(simulated=("warthog",)))
        self.assertEqual(self.events(c), [])
        self.assertEqual(1, sum(1 for a in c.audit if a["operation"] == "vehicle_load_magic"))


@unittest.skipUnless(INVADER, invader_defs.REASON)
class RealMaps(unittest.TestCase):
    """The d40 and b40 packages: the four turret loads compile, no turret load is left as a note (b40: ext_a_setup's ext_a_turret_a and cinematic_ext_a_dropship_b's
    ext_a_dropship_turret, the turret the ext_a dropship brings)."""
    CASES = {"d40": ("enc7_7", 2), "b40": ("ext_a_setup", 2)}

    def test_the_turret_loads_compile(self):
        for name, (script, loads) in self.CASES.items():
            if not (ROOT / f"assets_build/{name}/campaign/inventory.json").is_file():
                self.skipTest(f"assets_build/{name} not built")
            report = {}
            cc.package(ROOT / f"assets_build/{name}", None, campaign_maps.load(name), dry_run=True, report=report)
            comp = report["compiler"]
            left = [a for a in comp.audit if a["script"] == script and a["operation"] == "vehicle_load_magic"]
            self.assertEqual([], left, name)
            inv = comp.inv
            pal = [p["name"]["path"].replace("\\", "/").split("/")[-1] for p in inv["vehicle palette"]]
            turrets = {v["name"] for v in inv["vehicles"] if 0 <= v["type"] < len(pal) and pal[v["type"]] == "c gun turret"}
            got = [r for r in comp.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["vehicle"] and (r[3] & 0xff) == cc.VEH_OPS["load_squad"] and (r[3] >> 8) in turrets]
            self.assertEqual(loads, len(got), name)


if __name__ == "__main__":
    unittest.main()
