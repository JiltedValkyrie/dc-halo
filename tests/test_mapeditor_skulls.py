"""Map editor skull places (tools/mapeditor/skulls.py, GitHub #33): validation, atomic save + generated header, reach readout."""
import json
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from mapeditor import skulls as S  # noqa: E402
import gen_skull_places as G  # noqa: E402


class Skulls(unittest.TestCase):
    def setUp(self):
        self.dir = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.dir, True)
        self.json = self.dir / "skull_places.json"
        shutil.copy(S.E.PLACES, self.json)
        self.header = self.dir / "skull_places.h"
        self.skulls, self.places = S.load(self.json)

    def test_the_repo_json_is_valid(self):
        S.validate(self.skulls, self.places)

    def test_bad_rows_are_refused(self):
        def bad(**change):
            rows = [dict(p) for p in self.places]
            rows[0].update(change)
            with self.assertRaises(S.SkullError):
                S.validate(self.skulls, rows)
        bad(map="zz9")
        bad(skull="nope")
        bad(bsp=256)
        bad(bsp=1.5)
        bad(x=float("nan"))
        bad(z="1")
        rows = [dict(p) for p in self.places]
        rows[1]["skull"] = rows[0]["skull"]
        with self.assertRaises(S.SkullError):
            S.validate(self.skulls, rows)

    def test_save_writes_json_and_the_matching_header(self):
        rows = [dict(p) for p in self.places]
        rows[2]["x"], rows[2]["y"], rows[2]["z"] = -61.5, -2.2, 0.7   # all three set: her saved places (the shipped json) move the untouched ones
        text = S.save(self.skulls, rows, self.json, self.header)
        self.assertEqual(text, self.header.read_text(encoding="utf-8"))
        self.assertEqual(json.loads(self.json.read_text(encoding="utf-8"))["places"][2]["x"], -61.5)
        self.assertIn("-61.5f, -2.2f, 0.7f", text)
        self.assertEqual(G.expected(self.json), text)
        self.assertFalse(list(self.dir.glob("*.tmp")))

    def test_a_refused_save_changes_nothing(self):
        before = self.json.read_bytes()
        rows = [dict(p) for p in self.places]
        rows[0]["bsp"] = -1
        with self.assertRaises(S.SkullError):
            S.save(self.skulls, rows, self.json, self.header)
        self.assertEqual(before, self.json.read_bytes())
        self.assertFalse(self.header.exists())

    def test_unchanged_save_is_the_repo_header(self):
        self.assertEqual(S.save(self.skulls, self.places, self.json, self.header), (ROOT / "src" / "skull_places.h").read_text(encoding="utf-8").replace("\r\n", "\n"))

    def test_reach(self):
        place = {"z": 0.4}
        self.assertEqual(S.reach(place, 0.0), (0.0, 0.05, True))
        floor, dist, ok = S.reach({"z": 1.5}, 0.0)
        self.assertFalse(ok)
        self.assertEqual(S.reach(place, None), (None, None, False))


class FloorCollision:
    """arena_bake.Coll stand-in: solid below z = 0 (the floor) and inside the wall box x >= 10."""
    def solid(self, p):
        return p[2] < 0.0 or p[0] >= 10.0


class PickToPlace(unittest.TestCase):
    def test_a_ray_down_onto_the_floor_rests_the_skull_on_it(self):
        spot = S.place_from_ray(FloorCollision(), (3.0, 4.0, 5.0), (0.0, 0.0, -1.0))
        self.assertEqual(spot, (3.0, 4.0, 0.4))   # floor 0.0 + SKULL_RISE
        self.assertTrue(S.reach({"z": spot[2]}, 0.0)[2])

    def test_a_slanted_ray_lands_where_it_meets_the_floor(self):
        spot = S.place_from_ray(FloorCollision(), (0.0, 0.0, 2.0), (1.0, 0.0, -1.0))   # 45 degrees: floor at x = 2
        self.assertAlmostEqual(spot[0], 2.0, delta=0.05)
        self.assertEqual((spot[1], spot[2]), (0.0, 0.4))

    def test_a_wall_hit_falls_to_the_floor_below_it(self):
        spot = S.place_from_ray(FloorCollision(), (0.0, 0.0, 1.0), (1.0, 0.0, 0.0))   # level ray into the wall at x = 10
        self.assertAlmostEqual(spot[0], 10.0, delta=0.05)

    def test_no_hit_and_no_direction_give_nothing(self):
        self.assertIsNone(S.place_from_ray(FloorCollision(), (0.0, 0.0, 1.0), (0.0, 0.0, 1.0)))   # up into the sky
        self.assertIsNone(S.pick_surface(FloorCollision(), (0.0, 0.0, 1.0), (0.0, 0.0, 0.0)))

    def test_a_camera_inside_solid_first_leaves_it(self):
        spot = S.place_from_ray(FloorCollision(), (3.0, 4.0, -1.0), (0.0, 0.0, 1.0))   # starts under the floor, looks up: leaves it, then flies off
        self.assertIsNone(spot)

    def test_the_details_show_the_position(self):
        from mapeditor import gameplay as GP

        class Cat:
            map_id = "d40"
            bsp_names = ["d40a", "d40b"]
            paths = type("P", (), {"file": staticmethod(lambda rel: Path("/nonexistent") / rel)})()
        rows = dict(GP.skull_entities(Cat())[0].marker.details)
        self.assertIn("x -1.58", rows["Position"])
        self.assertNotIn("BSP", rows)


class Layer(unittest.TestCase):
    def test_the_layer_lists_the_maps_places_and_is_on_by_default(self):
        from mapeditor import gameplay as GP, state as ST

        class Cat:
            map_id = "d40"
            bsp_names = ["d40a", "d40b", "d40c"]
            paths = type("P", (), {"file": staticmethod(lambda rel: Path("/nonexistent") / rel)})()
        ents = GP.skull_entities(Cat())
        self.assertEqual([e.key for e in ents], ["gp:skull:grunt_birthday_party"])
        e = ents[0]
        self.assertEqual((e.bsp, e.bsp_name, e.position), (1, "d40b", (-1.58, 0.73, 0.08)))
        self.assertEqual(e.marker.layer, "skulls")
        self.assertIn(("Confidence", "low"), e.marker.details)
        self.assertIn("skulls", dict(GP.LAYERS))
        self.assertEqual(ST.LAYER_CATEGORY["skulls"], "Skull places")
        self.assertIn("Skull places", ST.CATEGORIES)


class InspectorFields(unittest.TestCase):
    """The SKULL PLACE boxes of the details panel (app.py set_skull_field) edit one field through S.with_field, then S.save."""
    place = {"map": "d40", "skull": "grunt_birthday_party", "bsp": 1, "x": -1.58, "y": 0.73, "z": 0.08, "confidence": "low", "source": "test"}

    def test_a_field_changes_alone_and_rounds_to_a_hundredth(self):
        row = S.with_field(self.place, "x", -1.5849999)
        self.assertEqual((row["x"], row["y"], row["z"], row["bsp"]), (-1.58, 0.73, 0.08, 1))
        self.assertEqual(S.with_field(self.place, "z", 0.081 + 0.05)["z"], 0.13)
        self.assertEqual(S.with_field(self.place, "bsp", 2.0)["bsp"], 2)
        self.assertEqual(self.place["x"], -1.58)   # the argument is never changed

    def test_bad_values_are_refused(self):
        for field, value in (("x", float("nan")), ("y", float("inf")), ("z", 4001.0), ("bsp", 256.0), ("bsp", -1.0), ("bsp", 1.5), ("skull", 1.0), ("map", 2.0)):
            with self.assertRaises(S.SkullError, msg=(field, value)):
                S.with_field(self.place, field, value)

    def test_the_arrow_step_is_one_small_nudge(self):
        self.assertEqual(S.STEP, 0.05)
        self.assertEqual(S.with_field(self.place, "z", self.place["z"] + S.STEP)["z"], 0.13)

    def test_an_edited_row_saves_and_the_header_follows(self):
        d = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, d, True)
        path, header = d / "skull_places.json", d / "skull_places.h"
        shutil.copy(S.E.PLACES, path)
        skulls, places = S.load(path)
        old = next(p for p in places if p["skull"] == "grunt_birthday_party")
        new = S.with_field(old, "y", 1.25)
        S.save(skulls, [new if p is old else p for p in places], path, header)
        self.assertEqual(next(p for p in S.load(path)[1] if p["skull"] == "grunt_birthday_party")["y"], 1.25)
        self.assertIn("1.25f", header.read_text(encoding="utf-8"))

    def test_the_inspector_wires_the_boxes(self):
        text = (ROOT / "tools" / "mapeditor" / "app.py").read_text(encoding="utf-8")
        for needle in ("skullFieldChanged", "def show_skull", "def set_skull_field", "_refresh_skull_box()", 'self.skull_spins[field_name] = spin'):
            self.assertIn(needle, text)


if __name__ == "__main__":
    unittest.main()
