"""Vehicle tyre / ground slip effects against OpenCE (units/vehicles.c create_slipping_effects :1820-1871, 2026-10-30 audit).

OpenCE plays the vehicle tag's `material effects` (vehicles\vehicle) on every grounded mass point that slips faster than 0.03 wu/tick; a vehicle tag with no `material effects`
makes none. Read from the cache maps (b40's vehi tags): warthog, banshee, scorpion, gun turret and ghost have it; wraith, pelican and c_dropship have NONE. matfx.json `vehis`
([vehi tag, recipe]) must list exactly those types, each with the map's `vehicle_foot` recipe. Reads the built assets_build maps; skipped without them.
"""
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BS = chr(92)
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


LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace(chr(13) + chr(10), chr(10))


class ThrusterDustTests(unittest.TestCase):
    """OpenCE units/vehicles.c create_ghost_effect :1224-1294 (the vehi `effect` at the `hover thrusters` markers), src/level.c vehicle_thruster_dust, export_matfx.py."""

    def test_the_effect_recipes_are_exported_under_the_high_bit_key(self):
        ran = 0
        for name in ("c40", "b40"):
            d = ROOT / "assets_build" / name
            if not (d / "matfx.json").exists():
                continue
            ran += 1
            report = json.loads((d / "matfx.json").read_text())
            self.assertIn(BS.join(("vehicles", "wraith", "wraith")), report["vehicle_thrusters"], name)
            self.assertIn(BS.join(("vehicles", "banshee", "banshee")), report["vehicle_thrusters"], name)
            vj = json.loads((d / "vehicles.json").read_text())
            keys = {int(t) for t, _ in report["vehis"]}
            for t, r in zip(vj["model"]["types"], vj["report"]["types"]):
                if r["path"].endswith((BS + "wraith" + BS + "wraith", BS + "banshee" + BS + "banshee")):
                    self.assertIn(t["vehi_tag"] | 0x80000000, keys, f"{name} {r['path']}")
        if not ran:
            self.skipTest("no built c40 / b40 matfx.json")

    def test_runtime_follows_create_ghost_effect(self):
        start = LEVEL.index("static void vehicle_thruster_dust(void) {")
        body = LEVEL[start:LEVEL.index(chr(10) + "}" + chr(10), start)]
        for needle in ("DCVH_VEHICLE_ALIEN_SCOUT", "DCVH_VEHICLE_ALIEN_FIGHTER", "matfx_vehicle_foot(t->vehi_tag | 0x80000000u)", '"hover thrusters"',
                       "v->seat_power[0]", "-fwd.z * (1.0f - tr.fraction) * power", "dir.x - 2.0f * dn * tr.normal[0]", "matfx_vehicle(foot, 0, 0, point, refl, scale"):
            self.assertIn(needle, body)
        self.assertIn("#define THRUSTER_CONE 0.2617994f", LEVEL)   # 15 degrees
        self.assertIn("const float b[3] = { w[0] + dir.x, w[1] + dir.y, w[2] + dir.z };", body)   # a ray of one wu
        self.assertIn("    vehicle_thruster_dust();", LEVEL[LEVEL.index("static void matfx_frame_update(float dt) {"):])


if __name__ == "__main__":
    unittest.main()
