"""#45 vehicle sound gate: a campaign BSP with no vehicle placement (level.c vehicle_bsp_wanted, the test vehicle_models_load uses) loads its vehsfx loops (machines,
sentinel hum and laser) but no vehicle suspension / crash one-shot and no horn (src/vehsound.c vehsound_set_no_vehicles; host tested in tests/vehsound_test.c).
OpenCE plays those only from a vehicle object (units/vehicles.c, objects.c attachments_new). FIREFIGHT and MULTIPLAYER never set the gate.
The data half reads the built assets_build/<map>/vehicles.json; skipped without them."""
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")


def map_bsps():
    """src/map.c: map name -> its BSP names in index order (the bit order of a placement's bsp_mask)."""
    text = (ROOT / "src/map.c").read_text(encoding="utf-8", errors="replace")
    out = {}
    for m in re.finditer(r'\{\s*"(\w+)",\s*"[^"]*",[^{]*\{([^}]*)\}', text):
        out.setdefault(m.group(1), re.findall(r'"(\w+)"', m.group(2)))
    return out


def wanted(name):
    """The BSP indices vehicle_bsp_wanted answers 1 for (no BSP switch carry)."""
    vj = json.loads((ROOT / "assets_build" / name / "vehicles.json").read_text())
    bits = set()
    for p in vj["model"]["placements"]:
        if p["bsp_mask"] != 0xFFFF:
            bits |= {i for i in range(16) if p["bsp_mask"] >> i & 1}
    return bits


class Wiring(unittest.TestCase):
    def test_the_gate_is_campaign_only_and_cleared(self):
        at = LEVEL.index("vehsound_set_no_vehicles(campaign_mode && !firefight_mode && !mp_mode && !vehicle_bsp_wanted());")
        self.assertLess(at, LEVEL.index('ff_vs_ok = vehsound_load(map_file("sfx/vehsfx.bin")'))   # set before every vehsound_load of the view
        end = LEVEL.index("vehsound_set_no_vehicles(0);", at)
        self.assertLess(LEVEL.index('const int vs_ok = vehsound_load(map_file("sfx/vehsfx.bin")', at), end)   # the late load is inside, the next view starts clear
        self.assertEqual(LEVEL.count("vehsound_set_no_vehicles("), 2)

    def test_the_rule_is_vehicle_models_load_s(self):
        body = LEVEL[LEVEL.index("static int vehicle_bsp_wanted(void) {"):LEVEL.index("static void vehicle_models_load(")]
        self.assertIn("if (!vehicle_ready || vehicle_switch_carry) return vehicle_ready;", body)   # a switch carries a vehicle in: keep its sounds
        self.assertIn("pl->bsp_mask != 0xFFFF && loading_bsp >= 0 && loading_bsp < 16 && (pl->bsp_mask >> loading_bsp & 1)", body)
        self.assertIn("pl->bsp_mask != 0xFFFF && loading_bsp >= 0 && loading_bsp < 16 && (pl->bsp_mask >> loading_bsp & 1)", LEVEL[LEVEL.index("static void vehicle_models_load("):])

    def test_vehsound_keeps_the_loops(self):
        vs = (ROOT / "src/vehsound.c").read_text(encoding="utf-8")
        self.assertIn("if (!MASKED && !VS_DEFER && !vs_no_vehicles) vs_preload_shots();", vs)
        self.assertIn("if (!MASKED && !vs_no_vehicles && sfx_block_find(HORN_IN_BLOCK, &hi) >= 0", vs)
        self.assertEqual(vs.count("vs_no_vehicles"), 4)   # the flag, its setter and the two gates: the loop blocks never read it


class BuiltMaps(unittest.TestCase):
    """Every BSP that has a vehicle keeps its one-shots and the horn; d40's interior BSPs (no vehicle) drop them."""
    EXPECT = {   # map: BSPs with a vehicle placement (vehicles.json, her maps with a Warthog, Ghost, Banshee, Scorpion or turret)
        "a30": {"a30_a", "a30_b"}, "a50": {"a50_exterior"}, "b30": {"b30a"}, "c40": {"c40_a"},
        "d40": {"d40a", "d40f", "d40g", "d40h", "d40_terrain"},
    }

    def test_bsps_with_vehicles(self):
        bsps = map_bsps()
        ran = 0
        for name, need in self.EXPECT.items():
            if not (ROOT / "assets_build" / name / "vehicles.json").exists():
                continue
            ran += 1
            got = {bsps[name][i] for i in wanted(name) if i < len(bsps[name])}
            self.assertLessEqual(need, got, name)
        if not ran:
            self.skipTest("no built map")

    def test_d40_interior_has_none(self):
        if not (ROOT / "assets_build/d40/vehicles.json").exists():
            self.skipTest("no built d40")
        names = map_bsps()["d40"]
        self.assertEqual({names[i] for i in wanted("d40")} & {"d40b", "d40c", "d40d", "d40e", "d40_space"}, set())


if __name__ == "__main__":
    unittest.main()
