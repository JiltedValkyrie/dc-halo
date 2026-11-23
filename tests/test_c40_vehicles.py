"""c40 vehicles (her b10 boot 2026-10-29: no Banshee, the Wraith cannot be piloted, vehicles are walk-through).

* The platform Banshees (ban_plat1_a / ban_plat2_a, created by e7_c / e53_a) belong to the small platform BSPs the player stands in (c40_c2 = 12, c40_b1 = 6): a placement
  exists only in the BSPs of its mask (level.c vehicles_reconcile), so a mask without them never made the Banshee (campaign_maps/c40.py VEHICLE_BSP_MARGIN).
* The Wraith driver seat is not enterable by the player: the Chief's graph has no `wraith-driver` seat, and OpenCE (units.c unit_find_nearby_seat ->
  unit_set_or_test_seat_and_weapon_label) offers a seat only when the unit's graph has the label, so the baker flags it (faithful, not a defect).
* Every vehicle type of the map with a coll tag has hull parts (convert_vehicle_collision.SOLID): the Ghost, Wraith and gun turret were walk-through.
Reads the built assets_build/c40; skipped without them.
"""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_vehicle_collision as cvc  # noqa: E402
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import export_vehicles as ev   # noqa: E402
else:
    ev = None

C40 = ROOT / "assets_build" / "c40"


@unittest.skipUnless((C40 / "vehicles.json").exists() and (C40 / "campaign" / "inventory.json").exists(), "no built c40")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class C40VehicleTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.vj = json.loads((C40 / "vehicles.json").read_text())
        cls.names = [n["name"] for n in json.loads((C40 / "campaign" / "inventory.json").read_text())["object names"]]

    def mask(self, name):
        return next(p["bsp_mask"] for p in self.vj["model"]["placements"] if p["name_index"] >= 0 and self.names[p["name_index"]] == name)

    def test_platform_banshees_exist_in_the_platform_bsps(self):
        for name, small in (("ban_plat1_a", 12), ("ban_plat2_a", 6)):
            m = self.mask(name)
            self.assertTrue(m >> small & 1, f"{name}: the platform BSP {small} must hold it (mask {m:#x})")
            self.assertTrue(m & 6, f"{name}: still in its own big BSP")

    def test_margin_is_a_c40_setting_and_leaves_the_default_alone(self):
        import campaign_maps
        self.assertEqual(campaign_maps.load("c40").VEHICLE_BSP_MARGIN, 6.5)
        self.assertEqual(ev.VEHICLE_BSP_MARGIN, 0.5)

    def test_wraith_seat_is_not_enterable_as_in_opence(self):
        wraith = next(t for t in self.vj["report"]["types"] if t["path"].endswith("wraith\\wraith"))
        self.assertEqual(wraith["enterable"], [])
        self.assertEqual(wraith["not_enterable"], ["wraith-driver"])

    def test_every_solid_family_has_hull_parts(self):
        pak = (C40 / "vehcoll.pak").read_bytes()
        count = int.from_bytes(pak[8:12], "little")
        parts = {}
        for i, t in enumerate(self.vj["report"]["types"]):
            parts[t["path"]] = int.from_bytes(pak[16 + 8 * i + 4:16 + 8 * i + 8], "little")
        self.assertEqual(count, len(parts))
        for path, n in parts.items():
            if path.lower().startswith(cvc.SOLID):
                self.assertGreater(n, 0, f"{path}: no hull parts (walk-through)")

    def test_small_parts_of_the_added_hulls_are_not_baked(self):
        """Dreamcast RAM departure (docs/archive/feature/VEHICLES.md "Cheaper hulls"): parts of the Ghost, Wraith, Scorpion and gun turret whose longest side is under 0.5 wu are dropped; the Warthog and Banshee stay exact; the Pelican and dropship have no hull."""
        pak = (C40 / "vehcoll.pak").read_bytes()
        counts = {t["path"].split("\\")[-1]: int.from_bytes(pak[16 + 8 * i + 4:16 + 8 * i + 8], "little") for i, t in enumerate(self.vj["report"]["types"])}
        self.assertEqual(counts, {"banshee": 4, "c gun turret": 2, "c_dropship": 0, "ghost": 2, "wraith": 5, "warthog": 16})
        self.assertEqual(cvc.SMALL_PART_WU, 0.5)
        self.assertEqual(sum(1 for s in cvc.SIMPLIFIED if "warthog" in s or "banshee" in s or "pelican" in s or "dropship" in s), 0)
        self.assertLessEqual((C40 / "vehcoll.pak").stat().st_size + (C40 / "vehfeat.pak").stat().st_size, 33776 + 19232)


if __name__ == "__main__":
    unittest.main()


B40 = ROOT / "assets_build" / "b40"


@unittest.skipUnless((B40 / "vehicles.json").exists() and (B40 / "campaign" / "inventory.json").exists(), "no built b40")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class B40VehicleMaskTests(unittest.TestCase):
    """b40's bridge turrets stand 2.0-2.6 wu outside the small BSPs b40_a1 / b40_a2 (VEHICLE_BSP_MARGIN 6.5, as c40): they must exist there too."""

    def test_bridge_turrets_are_in_the_neighbouring_small_bsps(self):
        import campaign_maps
        self.assertEqual(campaign_maps.load("b40").VEHICLE_BSP_MARGIN, 6.5)
        inv = json.loads((B40 / "campaign" / "inventory.json").read_text())
        bsps = [e["structure bsp"]["path"].split("\\")[-1] for e in inv["structure bsps"]]
        names = [n["name"] for n in inv["object names"]]
        masks = {names[p["name_index"]]: p["bsp_mask"] for p in json.loads((B40 / "vehicles.json").read_text())["model"]["placements"] if p["name_index"] >= 0}
        for turret, small in (("ext_a_bridge_turret_a", "b40_a2"), ("ext_a_bridge_turret_b", "b40_a2"), ("ext_a_bridge_turret_c", "b40_a1"), ("ext_a_bridge_turret_d", "b40_a1")):
            self.assertTrue(masks[turret] >> bsps.index(small) & 1, f"{turret} must exist in {small}")
            self.assertTrue(masks[turret] >> bsps.index("b40_a") & 1, turret)
