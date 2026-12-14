"""The Halo 2 gun turret: the count of turret spawns each arena gets from its Halo 2 map
(Halo 2 places 2 on most, 1 on Dune). Zanzibar places none (its video memory, tracker row F-H2-TURRET).
Also its resting point and its armor column in the baked damage rows.

Reads the spawns from the Halo 2 maps (DCE_H2_MAPS or export/h2/maps) and the built host files;
skips when either is missing."""
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import export_vehicles as ev  # noqa: E402
import export_vehicles_h2 as evh  # noqa: E402
import h2_vehicle as hv  # noqa: E402
import h2map  # noqa: E402

TURRET_TYPE = 6   # vehicle type: turret (export_vehicles.py)
WANT = {
    "foundation": 2,
    "burial_mounds": 2,
    "zanzibar": 0,
    "headlong": 2,
    "waterworks": 2,
    "containment": 2,
    "deltatap": 2,
    "triplicate": 2,
    "dune": 1,
}
HOSTS = {
    "foundation": None,
    "burial_mounds": "bloodgulch",
    "zanzibar": "bloodgulch",
    "headlong": "bloodgulch",
    "waterworks": "bloodgulch",
    "containment": "bloodgulch",
    "deltatap": None,
    "triplicate": "bloodgulch",
    "dune": "bloodgulch",
}
ARMOR_HOSTS = {"foundation": "hangemhigh", "burial_mounds": "bloodgulch"}


def host_table(host):
    if host is None:
        return None
    path = ROOT / "assets_build" / host / "vehicles.bin"
    if not path.is_file():
        raise unittest.SkipTest(f"{host} not built")
    return path.read_bytes()


def h2_map(arena):
    path = h2map.find_map(arena + ".map")
    if path is None:
        raise unittest.SkipTest(f"Halo 2 map {arena} not extracted")
    return path


def turret_count(arena):
    with h2map.H2Map(h2_map(arena)) as m:
        blob, _ = evh.from_h2(m, host_table(HOSTS[arena]), evh.EXTRA_TYPES.get(arena, ()))
    table = ev.unpack(blob)
    types = table["types"]
    extra = evh.EXTRA_TYPES.get(arena, ())
    turrets = 0
    for p in table["placements"]:
        t = p["type"]
        if t < len(types):
            turrets += types[t]["vehicle_type"] == TURRET_TYPE
        else:
            turrets += "turret" in extra[t - len(types)]
    return turrets


def damage_rows(data):
    """weapons.bin: the damage records' turret column, in record order"""
    import mp_banshee as mb
    import mp_h2_weapons as mh
    h, b, _tail = mb.split_weapons(data)
    size = (h["projdmg_off"] - h["damage_off"]) // h["damage_count"]
    at = mh.D_MOD_OFF + 4 * mh.MAT_TURRET_HULL
    return [struct.unpack_from("<f", r, at)[0] for r in mb.rows(b["damage"], size)]


class TurretRest(unittest.TestCase):
    def test_lowest_collision_point_rests_on_the_floor(self):
        """src/vehicle.c drop_to_ground with the one baked mass point: the collision's lowest
        point on the floor, never the 1e9 drop of a type without points"""
        base = (None, b"", 0, 0, -0.2, -0.2, -0.05, 0.2, 0.2, 0.1)
        arm = (None, b"", 1, 0, -0.1, -0.1, 0.1, 0.1, 0.1, 0.5)
        point = hv.mass_point([arm, base])
        physics = hv.physics_row()
        self.assertEqual(point["node"], 0)
        self.assertEqual(point["position"][2], -0.05)
        self.assertEqual(hv.POINT_RADIUS, hv.GROUND_DEPTH)
        self.assertAlmostEqual(hv.resting_lift(point, physics), 0.0)
        table = ev.unpack(ev.pack(hv.vehicle_model([], 0.6, -1, 175.0, [], point)))
        self.assertEqual(table["types"][0]["point_count"], 1)


class TurretPlacements(unittest.TestCase):
    def test_turret_count_per_arena(self):
        for arena, want in WANT.items():
            with self.subTest(arena=arena):
                self.assertEqual(turret_count(arena), want)


class TurretArmor(unittest.TestCase):
    def test_baked_hull_column_holds_halo_2_multipliers(self):
        """The turret's hull material, and in that column of the arena's weapons file: the turret
        gun's own record (the last) at Halo 2's multiplier against the turret's armor, and the Halo
        2 guns' records at multipliers other than the Halo CE rows' 0 and 1"""
        import mp_h2_weapons as mh
        for arena, host in ARMOR_HOSTS.items():
            with self.subTest(arena=arena):
                folder = ROOT / "assets_build" / host
                weapons = folder / f"weapons_{arena}.bin"
                vehicles = folder / f"vehicles_{arena}.bin"
                if not weapons.is_file() or not vehicles.is_file():
                    self.skipTest(f"{arena} not built")
                types = ev.unpack(vehicles.read_bytes())["types"]
                turret = next(t for t in types if t["path"] == hv.TURRET)
                self.assertEqual(turret["hull_material"], mh.MAT_TURRET_HULL)
                column = damage_rows(weapons.read_bytes())
                with h2map.H2Map(h2_map(arena)) as m:
                    gun = hv.gun_numbers(m, hv.TURRET_GUN, hv.hull_armor(m, hv.TURRET)[1])
                self.assertAlmostEqual(column[-1], gun["hull"], places=6)
                self.assertTrue(any(v not in (0.0, 1.0) for v in column[:-1]))

    def test_no_other_vehicle_has_the_turret_hull_slot(self):
        """In every built vehicles*.bin of either host, only the turret has the turret's hull
        material, so a Halo CE vehicle cannot pick up the turret's armor column"""
        import mp_h2_weapons as mh
        files = []
        for host in ("hangemhigh", "bloodgulch"):
            files += sorted((ROOT / "assets_build" / host).glob("vehicles*.bin"))
        if not files:
            self.skipTest("no vehicle tables built")
        for path in files:
            with self.subTest(file=path.name):
                for vehicle in ev.unpack(path.read_bytes())["types"]:
                    if vehicle["path"] != hv.TURRET:
                        self.assertNotEqual(vehicle["hull_material"], mh.MAT_TURRET_HULL)


if __name__ == "__main__":
    unittest.main()
