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
        def body(sig):
            start = LEVEL.index(sig)
            return LEVEL[start:LEVEL.index(chr(10) + "}" + chr(10), start)]
        cast, loop = body("int thruster_cast("), body("static void vehicle_thruster_dust(float dt) {")
        for needle in ("-fwd.z * (1.0f - tr.fraction) * power", "dir.x - 2.0f * dn * tr.normal[0]", "matfx_vehicle(foot, 0, 0, point, refl, scale, ridden)",
                       "const float b[3] = { w[0] + dir.x, w[1] + dir.y, w[2] + dir.z };"):   # the last: a ray of one wu
            self.assertIn(needle, cast)
        for needle in ("DCVH_VEHICLE_ALIEN_SCOUT", "DCVH_VEHICLE_ALIEN_FIGHTER", "matfx_vehicle_foot(t->vehi_tag | 0x80000000u)", '"hover thrusters"', "v->seat_power[0]"):
            self.assertIn(needle, loop)
        self.assertIn("#define THRUSTER_CONE 0.2617994f", LEVEL)   # 15 degrees
        self.assertIn("    vehicle_thruster_dust(dt);", LEVEL[LEVEL.index("static void matfx_frame_update(float dt) {"):])

    def test_the_dust_is_budgeted(self):
        """Cost audit 2026-10-30: unbudgeted, 4 Banshees + 2 Wraiths near the ground (4 + 12 thrusters x 2-3 smoke sprites of 1.5 s x 30 frames) is ~1,000 sprites alive against the 256
        of the fx ring, which would wrap over every other effect. Now: 15 passes a second (a time, whatever the frame rate), at most 3 rays and 1 effect start in all (about 40 sprites a second, ~56 alive)."""
        import re
        value = lambda name: int(re.search(r"#define " + name + r" (\d+)", LEVEL).group(1))  # noqa: E731
        self.assertIn("#define THRUSTER_INTERVAL (1.0f / 15.0f)", LEVEL)
        self.assertEqual(3, value("THRUSTER_TRACES_MAX"))
        self.assertEqual(1, value("THRUSTER_STARTS_MAX"))
        start = LEVEL.index("static void vehicle_thruster_dust(float dt) {")
        loop = LEVEL[start:LEVEL.index(chr(10) + "}" + chr(10), start)]
        self.assertIn("thruster_clock += dt;", loop)
        self.assertIn("if (thruster_clock < THRUSTER_INTERVAL) return;", loop)
        self.assertIn("if (traces >= THRUSTER_TRACES_MAX || starts >= THRUSTER_STARTS_MAX) { thruster_cursor = (unsigned)slot + 1u; return; }", loop)
        self.assertIn("matfx_tier() <= 0", loop)
        sprites_per_second = value("THRUSTER_STARTS_MAX") * 3 * 15   # a start is 2-3 sprites, 15 passes a second
        self.assertLessEqual(sprites_per_second * 1.5, 80)                                      # alive at once (life 1.5 s) stays far under the 256 ring


if __name__ == "__main__":
    unittest.main()
