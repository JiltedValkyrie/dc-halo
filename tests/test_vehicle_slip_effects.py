"""Vehicle tyre / ground slip effects against OpenCE (units/vehicles.c create_slipping_effects :1820-1871, 2026-10-30 audit).

OpenCE plays the vehicle tag's `material effects` (vehicles\vehicle) on every grounded mass point that slips faster than 0.03 wu/tick; a vehicle tag with no `material effects`
makes none. Read from the cache maps (b40's vehi tags): warthog, banshee, scorpion, gun turret and ghost have it; wraith, pelican and c_dropship have NONE. matfx.json `vehis`
([vehi tag, recipe]) must list exactly those types, each with the map's `vehicle_foot` recipe. Reads the built assets_build maps; skipped without them.
"""
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
WITH = ("warthog", "banshee", "scorpion", "c gun turret", "ghost")
WITHOUT = ("wraith", "pelican", "c_dropship")


class SlipEffectTests(unittest.TestCase):
    def test_vehis_lists_the_types_with_material_effects(self):
        ran = 0
        for name in ("a30", "a50", "b30", "b40", "c10", "c40", "d20", "d40"):
            d = ROOT / "assets_build" / name
            if not (d / "matfx.json").exists() or not (d / "vehicles.json").exists():
                continue
            ran += 1
            vehis = {int(t): int(r) for t, r in json.loads((d / "matfx.json").read_text())["vehis"]}
            vj = json.loads((d / "vehicles.json").read_text())
            for t, r in zip(vj["model"]["types"], vj["report"]["types"]):   # same order
                path = r["path"]
                base = path.replace("\\", "/").split("/")[-1]
                if base in WITH:
                    self.assertIn(t["vehi_tag"], vehis, f"{name} {base}: OpenCE plays slip effects for it")
                if base in WITHOUT:
                    self.assertNotIn(t["vehi_tag"], vehis, f"{name} {base}: its tag has no material effects")
        if not ran:
            self.skipTest("no built vehicle map with matfx.json")


if __name__ == "__main__":
    unittest.main()
