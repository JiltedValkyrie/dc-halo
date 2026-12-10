"""Props are Halo's own meshes (convert_models PROP_MODELS, user ruling 2026-10-21): no machine decimation of a prop's near or far version.
halo-64's rule (near at 800, far at 25%) turned the a10 oxy tank (one 335 triangle geometry in every LOD slot) into 90 triangles of floating shards.
The policy is tested on the converter's text and constants; the numbers are read from the built assets_build/<map>/models.json and skip when a
map is not built (`build_map.py --map X --only models`; a10: `convert_models.py --map a10`)."""
import json
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "assets_build"
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_models as cm  # noqa: E402

# Props (and one FAR_ONLY vehicle) with a hand cut in import/3d from tools/assets/blender_decimate_prop.py, each signed off in Blender
HAND_CUT_PROPS = {
    "scenery\\vehicles\\lifepod_crashed\\lifepod_crashed",
    "levels\\b30\\devices\\interior tech objects\\holo control room display\\holo control room display",
    "scenery\\vehicles\\pelican_crashed\\pelican_crashed",
    "levels\\a10\\devices\\h oxy tank\\h oxy tank",              # her hand cut 2026-10-28 (import/3d/devices/h_oxy_tank, collision-fit)
    "levels\\a10\\devices\\doors\\door blast\\door blast",       # her hand cut 2026-10-28 (import/3d/devices/door_blast)
    "scenery\\c_storage\\c_storage",                      # her hand cut 2026-10-29 (import/3d/<map>/scenery/c_storage, 104 triangles, six maps)
    # her approved cuts of 2026-10-30 (docs/archive/graphics/PROP_REDUCTIONS.md "Hand cuts of 2026-10-30"; never on a10: import_3d.HELD_CUTS)
    "levels\\c10\\scenery\\red point light\\red point light",
    "levels\\c10\\scenery\\cyan point light\\cyan point light",
    "levels\\a50\\devices\\light_ground\\light_ground",
    "levels\\b30\\devices\\light fixtures\\light fixture wall3\\light fixture wall3",
    "scenery\\plants\\plant fern\\plant fern",
    "levels\\c10\\scenery\\c10_smallplant\\c10_smallplant",
    "levels\\c10\\scenery\\c10_bigplant\\c10_bigplant",
    "levels\\c10\\scenery\\c10_plantclump\\c10_plantclump",
    "levels\\c10\\scenery\\c10_lilypadcluster\\c10_lilypadcluster",
    "levels\\c10\\scenery\\c10_lilypadclusterb\\c10_lilypadclusterb",
    "scenery\\c_storage_large\\c_storage_large",            # her primitive box, approved 2026-10-30 (c10 only)
    "levels\\b30\\devices\\doors\\door small\\door small",   # door small v2, approved 2026-10-30 (b30, b40, c10, c40; a10's door is another model)
}


from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
def built_models():
    for models in sorted(BUILD.glob("*/models.json")):
        yield models.parent.name, json.loads(models.read_text())


@unittest.skipUnless(INVADER, invader_defs.REASON)
class PropPolicyTests(unittest.TestCase):
    def test_classes_and_limit(self):
        self.assertEqual(cm.PROP_CLASSES, {"scen", "mach", "ctrl", "lifi", "plac", "ssce"})
        self.assertFalse(cm.PROP_CLASSES & cm.NON_PROP_CLASSES)
        self.assertEqual(cm.PROP_MAX_TRIANGLES, 3000)
        self.assertEqual(cm.PROP_MODELS, set())            # filled by main(): nothing changes for an importer of the module

    def test_a_prop_has_no_triangle_budget_so_no_far_share(self):
        """convert(): budget None for a prop -> ratio 1 and far_ratio 1, the far version is Halo's lowest slot whole (alias when it is the near geometry)."""
        text = (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf-8")
        self.assertRegex(text, r"budget = None if \(halo_lods or DECIMATE or only_low or \(prop and not plant_cut\) or hand_cut or")
        self.assertIn("prop = tag.index in PROP_MODELS and not vehicle and not only_low", text)
        self.assertIn("hand_cut = bool(OVERRIDE) and (tag.path in FAR_ONLY or tag.path in CHARACTER_TIERS_OFF)", text)   # #328 (5efa6ce8): the d20 Flood captain's hand cut too
        # the other groups keep halo-64's budgets
        self.assertEqual((cm.DEFAULT_BUDGET, cm.FAR_SHARE), (800, 0.25))
        self.assertEqual(cm.GROUP_BUDGETS["weap"], 600)

    def test_the_cut_table_names_every_hand_cut_model(self):
        text = (ROOT / "tools/assets/blender_decimate_prop.py").read_text(encoding="utf-8")
        table = text[text.index("CUTS = {"):text.index("RATIOS = ")]
        keys = set(re.findall(r'^    "([a-z_]+/[a-z_]+)":', table, re.M))
        self.assertEqual(keys, {"scenery/lifepod_crashed", "vehicles/lifepod", "devices/holo_control_room_display", "scenery/pelican_crashed"})

    def test_the_reduction_list_names_every_cut(self):
        """docs/archive/graphics/PROP_REDUCTIONS.md is the human twin of the CUTS table: one row per key, with the Halo triangle count and the cap"""
        if not (ROOT / "docs/archive/graphics/PROP_REDUCTIONS.md").exists():
            self.skipTest("docs/archive is git-ignored")
        text = (ROOT / "docs/archive/graphics/PROP_REDUCTIONS.md").read_text(encoding="utf-8")
        for key, halo, cap in (("vehicles/lifepod", 7486, 4590), ("scenery/lifepod_crashed", 6954, 3974),
                               ("devices/holo_control_room_display", 2720, 852), ("scenery/pelican_crashed", 4277, 2744)):
            row = next((line for line in text.splitlines() if f"(key `{key}`)" in line or f"(`{key}`)" in line), None)
            self.assertIsNotNone(row, key)
            self.assertIn(f"| {halo} |", row)
            self.assertIn(f"| {cap} |", row)

    def test_the_lifepods_are_sealed_cuts(self):
        """the user, 2026-10-21: the chart by chart cut left the lifepod interior "full of holes"; both pods are sealed, hole checked cuts whose
        OBJ holds only the cut parts (docs/archive/graphics/PROP_REDUCTIONS.md). The built numbers skip a map whose import/3d lacks the cut."""
        text = (ROOT / "tools/assets/blender_decimate_prop.py").read_text(encoding="utf-8")
        self.assertIn('HOLES = {"step": 0.08, "rays": 1000, "clear": 0.04, "margin": 0.3, "radius": 0.03, "rounds": 10}', text)
        for key in ("vehicles/lifepod", "scenery/lifepod_crashed"):
            self.assertIn(f'"{key}": {{"ratio": 0.2, "maxerr": 0.05, "uv_tol": 0.03, "holes": HOLES}}', text)
        want = {"vehicles\\lifepod\\lifepod": ("vehicles/lifepod", 4615, 6828),
                "scenery\\vehicles\\lifepod_crashed\\lifepod_crashed": ("scenery/lifepod_crashed", 4531, 6734)}
        seen = 0
        for name, models in built_models():
            for m in models:
                if m["name"] not in want or "error" in m:
                    continue
                key, tris, verts = want[m["name"]]
                if name != "a10":   # import_3d weld(values=True) off a10 (2026-10-30): 8 corners the OBJ wrote twice are one vertex
                    verts -= 8
                if not (ROOT / "import" / "3d" / ("" if name == "a10" else name) / key / f"{key.split('/')[-1]}.obj").exists():
                    continue
                seen += 1
                self.assertEqual((m["triangles"], m["vertices"]), (tris, verts), f"{name} {m['name']}")
        if not seen:
            self.skipTest("no built map with a lifepod cut in import/3d")

    def test_a_prop_over_the_limit_without_a_hand_cut_stops_the_build(self):
        rows = [{"name": "p", "prop_lod": {"near_tris": cm.PROP_MAX_TRIANGLES + 1, "far_tris": 5, "hand_cut": False}}]
        with self.assertRaises(SystemExit):
            cm.prop_census(rows)
        rows[0]["prop_lod"]["hand_cut"] = True
        cm.prop_census(rows)                                # a hand cut passes
        rows[0]["prop_lod"].update(near_tris=cm.PROP_MAX_TRIANGLES, hand_cut=False)
        cm.prop_census(rows)                                # at the limit passes
        cm.prop_census([{"name": "not a prop"}])            # nothing to say


import blender_cut_vehicle as bcv  # noqa: E402  (its Blender half needs bpy; imported here it is the tables only)
if INVADER:
    import export_vehicles as ev   # noqa: E402
else:
    ev = None

DROPSHIP, WRAITH = "vehicles\\c_dropship\\c_dropship", "vehicles\\wraith\\wraith"
SCORPION, PELICAN = "vehicles\\scorpion\\scorpion", "vehicles\\pelican\\pelican"
# (KEY, LOD) -> (CE triangles, CE vertices, game triangles, game vertices) as docs/archive/graphics/PROP_REDUCTIONS.md "Vehicle hand cuts" lists them (the Scorpion
# and the Pelican: their Halo low slot, every region as drawn; the Scorpion's treads ride along whole)
VEHICLE_ROWS = {("vehicles/c_dropship", "near"): (2956, 3056, 1504, 1737), ("vehicles/c_dropship", "far"): (2956, 3056, 537, 786),
                ("vehicles/wraith", "far"): (1086, 1200, 415, 581), ("vehicles/scorpion", "near"): (575, 1023, 423, 735),
                ("vehicles/scorpion", "far"): (575, 1023, 331, 538), ("vehicles/pelican", "far"): (972, 1409, 670, 1010)}


@unittest.skipUnless(INVADER, invader_defs.REASON)
class VehicleCutTests(unittest.TestCase):
    """The c_dropship and the Wraith (one Halo geometry in every LOD slot), the Scorpion and the Pelican (super low = low): hand cuts from
    blender_cut_vehicle.py, the user's 2026-10-21 requests."""

    def test_the_cut_table_and_the_list_agree(self):
        self.assertEqual(set(bcv.VEHICLE_CUTS), set(VEHICLE_ROWS))
        if not (ROOT / "docs/archive/graphics/PROP_REDUCTIONS.md").exists():
            self.skipTest("docs/archive is git-ignored")
        text = (ROOT / "docs/archive/graphics/PROP_REDUCTIONS.md").read_text(encoding="utf-8")
        for (key, lod), (ce_t, ce_v, t, v) in VEHICLE_ROWS.items():
            row = next((line for line in text.splitlines() if f"(key `{key}`, {lod})" in line), None)
            self.assertIsNotNone(row, (key, lod))
            self.assertIn(f"| {ce_t} / {ce_v} |", row)
            self.assertIn(f"| {t} / {v} |", row)
        for key, _ in VEHICLE_ROWS:
            self.assertTrue(set(bcv.VEHICLE_MAPS[key]))

    def test_the_low_slot_cuts(self):
        """The Scorpion and the Pelican are cut from Halo's low slot geometry (<name>_low.obj from export_3d geoms_only), not the best LOD:
        Scorpion tank G4 (treads G5 whole), Pelican G2; the barrel, gun and (far) turret bones stay whole."""
        import inspect
        import export_3d as e3
        self.assertIn("geoms_only", inspect.signature(e3.export_model).parameters)
        low = {k: s for k, s in bcv.VEHICLE_CUTS.items() if s.get("source") == "low"}
        self.assertEqual(set(low), {("vehicles/scorpion", "near"), ("vehicles/scorpion", "far"), ("vehicles/pelican", "far")})
        for (key, lod), spec in low.items():
            self.assertEqual({p.split("_")[0] for p in spec["parts"]}, {"G4"} if key == "vehicles/scorpion" else {"G2"}, (key, lod))
        self.assertTrue({9, 10} <= set(low[("vehicles/scorpion", "near")]["keep_nodes"]))
        self.assertTrue({8, 9, 10} <= set(low[("vehicles/scorpion", "far")]["keep_nodes"]))

    def test_the_converter_reads_a_far_cut_for_exactly_these_models(self):
        self.assertEqual(cm.VEHICLE_FAR_CUTS, {DROPSHIP, WRAITH, SCORPION, PELICAN})
        self.assertEqual({k.replace("/", "\\") for k, lod in bcv.VEHICLE_CUTS if lod == "far"},
                         {"vehicles\\c_dropship", "vehicles\\wraith", "vehicles\\scorpion", "vehicles\\pelican"})
        for path in (DROPSHIP, SCORPION, PELICAN):
            self.assertIsNotNone(cm.halo_lods_of(path))   # still Halo's slots: the cuts replace the geometry, not the LOD rule
        text = (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf-8")
        self.assertIn("FAR_OVERRIDE.update(i3.model_overrides(m, t, names, name, far=True))", text)
        self.assertIn("not has_far_cut(gi) and", text)    # a far cut is never aliased to the near geometry

    def test_the_invented_far_switch(self):
        """Dreamcast departure: both tags have all-zero detail_cutoff_pixels (OpenCE never leaves the near slot); lod_cutoff[1] is invented."""
        self.assertEqual(ev.INVENTED_FAR_PIXELS, {DROPSHIP: 100.0, WRAITH: 60.0, PELICAN: 115.0})
        self.assertEqual(ev.invented_far_cutoff(PELICAN, (0.0, 0.0, 0.0, 175.0, 300.0)), (0.0, 115.0, 0.0, 175.0, 300.0))   # the Pelican tag's own
        self.assertEqual(ev.invented_far_cutoff(SCORPION, (0.0, 20.0, 50.0, 100.0, 200.0)), (0.0, 20.0, 50.0, 100.0, 200.0))   # OpenCE's 20 px kept
        self.assertEqual(ev.invented_far_cutoff(DROPSHIP, (0.0,) * 5), (0.0, 100.0, 0.0, 0.0, 0.0))
        self.assertEqual(ev.invented_far_cutoff(WRAITH, (0.0,) * 5), (0.0, 60.0, 0.0, 0.0, 0.0))
        self.assertEqual(ev.invented_far_cutoff(DROPSHIP, (0.0, 40.0, 0.0, 0.0, 0.0)), (0.0, 40.0, 0.0, 0.0, 0.0))   # a tag cutoff wins
        self.assertEqual(ev.invented_far_cutoff("vehicles\\warthog\\warthog", (0.0,) * 5), (0.0,) * 5)

    def test_the_built_maps_carry_the_cuts(self):
        """models.json "triangles" / "vertices" are lod0 + lod1; the tier table repeats the near geometry. Skips a map whose import/3d lacks the cut."""
        # far: what lod1 adds to the pak. The Scorpion's far is 331 / 538 as drawn, but its treads (G5, 44 / 52) are one geometry near and far
        # (aliased), so lod1 adds 287 / 486; the Pelican's near (the tier row's Balanced = medium = its low slot) is Halo's own 972 / 1409.
        want = {DROPSHIP: ("vehicles/c_dropship", (1504, 1737), (537, 786)), WRAITH: ("vehicles/wraith", (1086, 1200), (415, 581)),
                SCORPION: ("vehicles/scorpion", (423, 735), (287, 486)), PELICAN: ("vehicles/pelican", (972, 1409), (670, 1010))}
        seen = 0
        for name, models in built_models():
            for m in models:
                if m["name"] not in want or "error" in m:
                    continue
                key, near, far = want[m["name"]]
                if not bcv.cut_file(name, key, "far").exists():
                    continue
                seen += 1
                tier = m["tiers"][0]
                self.assertEqual((tier["triangles"], tier["vertices"]), near, f"{name} {m['name']}")
                self.assertEqual((m["triangles"] - near[0], m["vertices"] - near[1]), far, f"{name} {m['name']}")
                if "vehicle_lod" in m:   # the report counts the far as drawn (every region): the Scorpion 287 + its treads 44
                    drawn_far = 331 if m["name"] == SCORPION else far[0]
                    self.assertEqual((m["vehicle_lod"]["near_tris"], m["vehicle_lod"]["far_tris"]), (near[0], drawn_far))
        if not seen:
            self.skipTest("no built map with a cut in import/3d")

    def test_vehicles_bin_carries_the_far_switch(self):
        seen = 0
        for path in sorted(BUILD.glob("*/vehicles.json")):
            for t in json.loads(path.read_text())["model"]["types"]:
                if t["path"] in ev.INVENTED_FAR_PIXELS:
                    seen += 1
                    self.assertAlmostEqual(t["lod_cutoff"][1], ev.INVENTED_FAR_PIXELS[t["path"]], places=3, msg=str(path))
        if not seen:
            self.skipTest("no vehicles.json with a dropship, Wraith or Pelican type")


@unittest.skipUnless((BUILD / "a10" / "models.json").exists(), "a10 models.json not built")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class OxyTankTests(unittest.TestCase):
    def test_the_oxy_tank_is_her_approved_hand_cut_in_one_geometry(self):
        """Her approved cut (2026-10-28, import/3d/devices/h_oxy_tank, fitted inside the collision model so bullet marks land): 198 triangles / 342 vertices in the
        tag's one geometry, no far copy (Halo's tag is 335 / 482; the machine far version once made it 425 / 657, a 90 triangle far copy)."""
        tank = next(m for m in json.loads((BUILD / "a10" / "models.json").read_text()) if m["name"].endswith("h oxy tank\\h oxy tank"))
        self.assertEqual((tank["triangles"], tank["vertices"]), (198, 342))
        self.assertEqual(tank["prop_lod"], {"near_tris": 198, "far_tris": 198, "hand_cut": True})


@unittest.skipUnless(INVADER, invader_defs.REASON)
class BuiltMapsTests(unittest.TestCase):
    def test_every_built_prop_is_whole_or_a_listed_hand_cut(self):
        seen = 0
        for name, models in built_models():
            for m in models:
                lod = m.get("prop_lod")
                if not lod:
                    continue
                seen += 1
                self.assertLessEqual(lod["far_tris"], lod["near_tris"] if m["name"] not in HAND_CUT_PROPS else 10 ** 9, f"{name} {m['name']}")
                if lod["near_tris"] > cm.PROP_MAX_TRIANGLES:
                    self.assertTrue(lod["hand_cut"], f"{name} {m['name']} over the limit without a hand cut")
                if lod["hand_cut"]:
                    self.assertIn(m["name"], HAND_CUT_PROPS, f"{name} {m['name']}")
        if not seen:
            self.skipTest("no built map carries prop_lod (rebuild the models)")


if __name__ == "__main__":
    unittest.main()
