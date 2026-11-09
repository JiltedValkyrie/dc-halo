"""P-B1: the gameplay vehicle LOD policy of convert_models.py --vehicle-lod (vehicles spec D9; Halo-64 policy: one low geometry decimated to 600
triangles, a far version, never a card).  The slot rule is tested on synthetic permutations; the a30 numbers are read from the built
assets_build/a30/models.json and skip when it is absent (`build_map.py --map a30 --only models`)."""
import json
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
A30 = ROOT / "assets_build" / "a30"
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_models as cm  # noqa: E402

SLOTS = cm.SLOT_NAMES


def perm(**slots):
    """a region permutation row: geometry index per slot name (default none = -1)"""
    return {name: slots.get(name.replace(" ", "_"), -1) for name in SLOTS}


class SlotRuleTests(unittest.TestCase):
    GEOMS = list(range(12))

    def test_the_policy_constants_are_halo64_and_the_spec(self):
        self.assertEqual((cm.VEHICLE_BUDGET, cm.VEHICLE_FAR_MIN, cm.VEHICLE_MAX_TRIANGLES), (600, 250, 900))
        self.assertEqual(cm.VEHICLE_FAR_SHARE, 0.6)
        # Halo-64 LOD_PREFERENCE (low, super low, medium, high, super high) as OpenCE slot indices
        self.assertEqual([SLOTS[k] for k in cm.VEHICLE_SLOT_PREFERENCE], ["low", "super low", "medium", "high", "super high"])
        self.assertEqual(SLOTS, ("super low", "low", "medium", "high", "super high"))

    def test_warthog_low_and_super_low_are_one_geometry_so_far_is_the_near_geometry_decimated(self):
        # the warthog hull: super low 10, low 10, medium 7, high 4, super high 1
        near_slot, near, far_slot, far = cm.vehicle_slots(perm(super_low=10, low=10, medium=7, high=4, super_high=1), self.GEOMS)
        self.assertEqual((near_slot, near, far), (1, 10, 10))          # low, and the far mesh is that geometry again
        self.assertEqual(far_slot, 0)                                  # reported as the slot below

    def test_a_distinct_lower_slot_is_the_far_version(self):
        self.assertEqual(cm.vehicle_slots(perm(super_low=2, low=5, medium=7), self.GEOMS), (1, 5, 0, 2))
        # medium only near: the nearest lower slot with its own geometry
        self.assertEqual(cm.vehicle_slots(perm(low=3, medium=7), self.GEOMS), (1, 3, 0, 3))

    def test_the_preference_order_when_low_is_missing(self):
        self.assertEqual(cm.vehicle_slots(perm(super_low=4, medium=7, high=8), self.GEOMS)[:2], (0, 4))      # super low before medium
        self.assertEqual(cm.vehicle_slots(perm(medium=7, high=8), self.GEOMS)[:2], (2, 7))
        self.assertEqual(cm.vehicle_slots(perm(high=8, super_high=9), self.GEOMS)[:2], (3, 8))
        self.assertEqual(cm.vehicle_slots(perm(super_high=9), self.GEOMS)[:2], (4, 9))

    def test_a_permutation_without_geometry_is_none(self):
        self.assertEqual(cm.vehicle_slots(perm(), self.GEOMS), (-1, -1, -1, -1))
        self.assertEqual(cm.vehicle_slots(perm(low=99), self.GEOMS), (-1, -1, -1, -1))     # past the model's geometries

    def test_nothing_changes_without_the_flag(self):
        """a map that does not pass --vehicle-lod (a10, every Alpha map) keeps the old rule: the policy set is empty at import"""
        self.assertEqual(cm.VEHICLE_MODELS, set())
        self.assertEqual(cm.VEHICLE_UNLOCK, set())
        self.assertEqual(cm.GROUP_BUDGETS["vehi"], 1500)           # cutscene vehicles keep the group budget (models on x10 unless set to Card)
        text = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        self.assertIn('(["--vehicle-lod"] if vehicles else [])', text)


@unittest.skipUnless((A30 / "models.json").exists() and (A30 / "vehicles.json").exists(), "a30 models.json / vehicles.json not built")
class A30Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.models = {r["name"]: r for r in json.loads((A30 / "models.json").read_text())}
        cls.vehicles = json.loads((A30 / "vehicles.json").read_text())

    def test_every_placed_vehicle_is_halo_lods(self):
        """User ruling 2026-10-21 (convert_models HALO_LODS): every vehicle is Halo's own levels of detail, never decimated, so no budget gate;
        near = the low slot (vehicle.c VEHICLE_NEAR_SLOT), far = super low."""
        model = self.vehicles["model"]
        placed = {t["path"] for k, t in enumerate(model["types"]) if any(p["type"] == k for p in model["placements"])}
        self.assertEqual(len(placed), 5)                           # warthog, banshee, pelican, c_dropship, lifepod_entry (lifepod: no placement)
        for path in placed:
            lod = self.models[path].get("vehicle_lod")
            self.assertIsNotNone(lod, path)
            self.assertTrue(lod["halo_lods"], path)
            self.assertIsNone(lod["budget"], path)
            self.assertFalse(lod["far_decimated"], path)
            self.assertGreater(lod["near_tris"], 100, path)
            self.assertLessEqual(lod["far_tris"], lod["near_tris"] + 1, path)
            self.assertEqual(lod["near_slot_name"], "low", path)
            self.assertEqual([t["tier"] for t in self.models[path]["tiers"]], ["balanced", "fidelity", "xtreme"], path)
        # Halo has one 2956 triangle dropship geometry; the port draws its hand cuts (docs/archive/graphics/PROP_REDUCTIONS.md "Vehicle hand cuts")
        ship = self.models["vehicles\\c_dropship\\c_dropship"]["vehicle_lod"]
        self.assertEqual((ship["near_tris"], ship["far_tris"]), (1504, 537))

    def test_the_warthog_numbers(self):
        w = self.models["vehicles\\warthog\\warthog"]["vehicle_lod"]
        self.assertEqual((w["near_slot"], w["far_slot"], w["far_decimated"]), (1, 0, False))
        self.assertEqual((w["near_tris"], w["far_tris"]), (606, 606))   # Halo's low + the #176 glass (+18); its super low is the same geometry
        self.assertEqual([(t["tier"], t["triangles"]) for t in self.models["vehicles\\warthog\\warthog"]["tiers"]],
                         [("balanced", 924), ("fidelity", 1772), ("xtreme", 2798)])   # medium, high, super high

    def test_the_unplaced_palette_entry_keeps_the_old_rule(self):
        """vehicles\\lifepod\\lifepod has no a30 placement; a hard-surface model the decimator cannot bring under 700, so it is not converted with
        the vehicle policy (and a gate on it would fail the build for a vehicle nothing creates).  The report lists it as such."""
        self.assertNotIn("vehicle_lod", self.models["vehicles\\lifepod\\lifepod"])
        types = {t["path"]: t for t in self.vehicles["model"]["types"]}
        self.assertIn("vehicles\\lifepod\\lifepod", types)
        used = set(self.vehicles["report"]["budget"]["types_used_by_a_placement"])
        self.assertNotIn(self.vehicles["model"]["types"].index(types["vehicles\\lifepod\\lifepod"]), used)

    def test_no_other_model_carries_a_vehicle_entry(self):
        carrying = sorted(n for n, r in self.models.items() if "vehicle_lod" in r)
        self.assertEqual(carrying, ["vehicles\\banshee\\banshee", "vehicles\\c_dropship\\c_dropship", "vehicles\\lifepod_entry\\lifepod_entry",
                                    "vehicles\\pelican\\pelican", "vehicles\\warthog\\warthog"])

    def test_the_dcmd_of_a_vehicle_keeps_two_geometries_and_its_textures(self):
        """no format change: lod0 near, lod1 far, both with their shaders (a gameplay vehicle is never a flat card colour)"""
        data = (A30 / "models.pak").read_bytes()
        tag = self.models["vehicles\\warthog\\warthog"]["tag"]
        count = struct.unpack_from("<I", data, 4)[0]
        row = next(struct.unpack_from("<III", data, 8 + 12 * i) for i in range(count) if struct.unpack_from("<I", data, 8 + 12 * i)[0] == tag)
        blob = data[row[1]:row[1] + row[2]]
        self.assertEqual(blob[:4], b"DCMD")
        nodes, markers, regions, perms, shaders, geoms, parts, version = struct.unpack_from("<8H", blob, 4)
        self.assertEqual((nodes, regions), (18, 3))
        self.assertIn(version, (2, 3))   # 3: the shader texture animation table (phase C; the Warthog decal and needle slide)
        self.assertGreaterEqual(geoms, 2)
        shader_at = struct.unpack_from("<9I", blob, 36)[4]
        bitmaps = [struct.unpack_from("<IHHII", blob, shader_at + 16 * k)[3] for k in range(shaders)]
        self.assertTrue(any(b != 0xFFFFFFFF for b in bitmaps), "the vehicle shaders keep their base bitmaps")


if __name__ == "__main__":
    unittest.main()
