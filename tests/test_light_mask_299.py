"""#299, her ask 2026-11-11 (x20: 'can we specify which lights affect what individually?'): a light's OBJECT MASK. Halo: DCE DEPARTURE (OpenCE object_lights.c picks the lights of an object
by distance and brightness only), editor opt-in, default OFF: nothing changes unless a placement row carries `light_mask`.

The chain pinned here, one link each:
  profile row `light_mask` (a list of the classes the light does NOT affect)  tools/assets/cutscene_profiles.py normalize_light_mask / set_placement_override / validate
  -> record `pl_light_mask` (bits)                                              tools/assets/convert_placements.py apply_profile
  -> bits 8..15 of the light's flags in bsp/<name>.dyl                          tools/assets/export_dynamic_lights.py (lights-only rebake: --only placements,dynamic-lights)
  -> dynlight_pick_for / dynlight_reach_for / dynlight_light_affects            src/dynlight.[ch] (host tested: tests/test_dynlight.py test_299_*)
  -> level.c asks once per object (dyn_class_of) and per chunk, never per vertex
The class table is one list in three places (profile names, bits, dynlight.h enum): the test compares them."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_placements as cpl  # noqa: E402
import cutscene_profiles as cp  # noqa: E402

KEY = {"kind": "scenery", "block_index": 3, "model_tag": 1975, "pos": [1.0, 2.0, 3.0]}


def record(**extra):
    base = {"id": "scenery:3", "kind": "scenery", "kind_id": 0, "block_index": 3, "name": None, "name_index": -1, "palette_index": 0, "model_tag": 1975, "pos": [1.0, 2.0, 3.0],
            "rot": [0.0, 0.0, 0.0], "placement_flags": 0, "not_automatic": False, "at_rest": False, "variant": 0, "on_bsp_flags": 2, "bsps": ["d20_exterior"], "in_campaign": True,
            "pl_representation": 0, "pl_lod": 0, "pl_cull": 0, "pl_disabled": False, "pl_hidden": False, "pl_nodraw": False, "pl_offset": [0.0, 0.0, 0.0], "pl_yaw_offset": 0,
            "pl_halo": None, "pl_light_mask": 0}
    base.update(extra)
    return base


class Profile(unittest.TestCase):
    def test_normalize(self):
        self.assertIsNone(cp.normalize_light_mask(None))
        self.assertIsNone(cp.normalize_light_mask([]))
        self.assertEqual(cp.normalize_light_mask(["Level", "characters", "level"]), ["characters", "level"])     # LIGHT_CLASSES order, no repeats, case folded
        self.assertEqual(cp.normalize_light_mask(("vehicles",)), ["vehicles"])
        for bad in ("characters", ["ghosts"], 5, ["characters", "vehicles", "scenery", "pickups", "level"]):
            with self.assertRaises(ValueError, msg=repr(bad)):
                cp.normalize_light_mask(bad)

    def test_bits_match_the_runtime_enum(self):
        self.assertEqual(cp.light_mask_bits(None), 0)
        self.assertEqual(cp.light_mask_bits(["characters", "level"]), 1 | 16)
        header = (ROOT / "src" / "dynlight.h").read_text(encoding="utf-8")
        self.assertIn("#define DYNLIGHT_MASK_SHIFT 8", header)
        enum = dict(re.findall(r"DYNLIGHT_CLASS_([A-Z]+) = (\d+)", header))
        self.assertEqual({k.lower(): int(v) for k, v in enum.items()}, {"character": 1, "vehicle": 2, "scenery": 4, "weapon": 8, "world": 16})
        self.assertEqual([cp.LIGHT_CLASS_BITS[n] for n in cp.LIGHT_CLASSES], [1, 2, 4, 8, 16])   # characters vehicles scenery pickups level = the enum's order

    def test_set_placement_override_writes_and_clears_the_row(self):
        profile = {"placements": []}
        cp.set_placement_override(profile, "scenery", 3, 1975, [1.0, 2.0, 3.0], None, light_mask=["level", "characters"])
        self.assertEqual(profile["placements"][0]["light_mask"], ["characters", "level"])
        cp.set_placement_override(profile, "scenery", 3, 1975, [1.0, 2.0, 3.0], None, light_mask=None)
        self.assertEqual(profile["placements"], [])                                  # Default everywhere: the row is gone

    def test_an_empty_mask_is_dropped_on_load(self):
        up = cp.upgrade_profile({"schema": 2, "id": "x", "name": "x", "actors": [], "placements": [dict(KEY, light_mask=[], disabled=True)]})
        self.assertNotIn("light_mask", up["placements"][0])

    def test_validation(self):
        issues = []
        cp._check_light_mask(dict(KEY, light_mask=["ghosts"]), "pl:scenery:3", issues)
        self.assertEqual([i.code for i in issues], ["light_mask_invalid"])
        self.assertEqual(issues[0].severity, cp.ERROR)
        self.assertEqual(cp._check_light_mask(dict(KEY, light_mask=["vehicles"]), "pl:scenery:3", []), ["vehicles"])
        self.assertIsNone(cp._check_light_mask(dict(KEY), "pl:scenery:3", []))


class Bake(unittest.TestCase):
    def test_apply_profile_puts_the_bits_on_the_record(self):
        records = [record(), record(id="scenery:4", block_index=4)]
        issues, _ = cpl.apply_profile(records, {"placements": [dict(KEY, light_mask=["characters", "level"])]})
        self.assertEqual([i for i in issues if i.severity == cp.ERROR], [])
        self.assertEqual(records[0]["pl_light_mask"], 1 | 16)
        self.assertEqual(records[1]["pl_light_mask"], 0)                              # a placement without the row: unchanged, default OFF

    def test_an_invalid_mask_stops_the_bake(self):
        records = [record()]
        issues, _ = cpl.apply_profile(records, {"placements": [dict(KEY, light_mask=["ghosts"])]})
        self.assertEqual([i.code for i in issues if i.severity == cp.ERROR], ["light_mask_invalid"])
        self.assertEqual(records[0]["pl_light_mask"], 0)

    def test_the_exporter_writes_the_mask_into_bits_8_to_15(self):
        text = (ROOT / "tools" / "assets" / "export_dynamic_lights.py").read_text(encoding="utf-8")
        self.assertIn('mask = int(r.get("pl_light_mask") or 0)', text)
        self.assertIn('row["flags"] = int(row["flags"]) | (mask << 8)', text)
        # the flare rows (a second, non-dynamic row) take no mask: they light nothing
        self.assertEqual(text.count("pl_light_mask"), 1)


class Runtime(unittest.TestCase):
    def setUp(self):
        self.level = (ROOT / "src" / "level.c").read_text(encoding="utf-8")

    def test_no_object_asks_for_lights_without_its_class(self):
        self.assertNotRegex(self.level, r"\bdynlight_pick\(")
        self.assertNotRegex(self.level, r"\bdynlight_reach\(")
        self.assertEqual(len(re.findall(r"\bdynlight_pick_for\(", self.level)), 1)
        self.assertEqual(len(re.findall(r"\bdynlight_reach_for\(", self.level)), 2)

    def test_the_classes_follow_the_placement_kinds(self):
        body = self.level[self.level.index("static inline uint32_t dyn_class_of("):]
        body = body[:body.index("\n}\n")]
        for text in ("m->character || m->chief || pl->actor >= 0", "shadow_is_vehicle_placement(pl->vehicle, pl->kind)", "pl->kind == 3 || pl->kind == 4"):
            self.assertIn(text, body)
        self.assertLess(self.level.index("static inline uint32_t dyn_class_of("), self.level.index("static const objlight_lighting_t *placement_lighting("))

    def test_the_world_passes_and_the_room_fold_skip_a_masked_light(self):
        self.assertEqual(self.level.count("dynlight_light_affects(fl->flags, DYNLIGHT_CLASS_WORLD)"), 2)   # dyn_chunk and the baked fold of lamp_bake_apply
        self.assertIn("dynlight_light_affects(fl->flags, cls)", self.level)                              # lamp_glow_object, SIMPLE's room fold
        self.assertIn("lamp_glow_object(cam, 0.25f, &fp_lit, 0, DYNLIGHT_CLASS_WEAPON)", self.level)       # the first person gun is a weapon

    def test_the_mask_is_asked_once_per_object_not_per_vertex(self):
        part = self.level[self.level.index("static __attribute__((noinline)) void dyn_chunk("):]
        part = part[:part.index("\n}\n")]
        self.assertNotIn("dyn_shade_chunk", part.split("dynlight_light_affects")[0])                      # the test sits in the per-light loop, before any vertex work


if __name__ == "__main__":
    unittest.main()
