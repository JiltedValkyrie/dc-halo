"""F-A30A-POD-HIDE (her ruling 2026-11-20, her 2026-11-22 save adds the pilot): the a30 pod and everyone in it (pilot_intro, dead_marine_1..3) are hidden in her editor profile. map_pin keeps
`disabled` on exactly those four rows of a30, build_bodies leaves them out of campaign/bodies.bin (placed_bodies.body_table `hidden`); every other row and map is as before."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import cutscene_profiles as cp  # noqa: E402
import placed_bodies as pb  # noqa: E402

NAMES = ("pilot_intro", "dead_marine_1", "dead_marine_2", "dead_marine_3")


def pin_of(map_name, rows):
    orig = cp.load_selected_build_profile, cp.recommended_map_of
    cp.load_selected_build_profile = lambda assets=None, project_dir=None: {"id": "x", "placements": rows, "spawns": [], "actors": []}
    cp.recommended_map_of = lambda pdir: map_name
    try:
        return cp.map_pin(map_name)
    finally:
        cp.load_selected_build_profile, cp.recommended_map_of = orig


class Pin(unittest.TestCase):
    def rows(self):
        return [{"kind": "biped", "block_index": 12 + i, "name": n, "disabled": True} for i, n in enumerate(NAMES)] + [
            {"kind": "biped", "block_index": 20, "name": "marine_armored #9", "disabled": True}]

    def test_a30_keeps_only_the_four_named_bodies_disabled(self):
        pin = pin_of("a30", self.rows())
        self.assertEqual([bool(r["disabled"]) for r in pin["placements"]], [True, True, True, True, False])
        self.assertEqual(cp.hidden_bodies(pin), {12, 13, 14, 15})

    def test_other_maps_keep_the_actors_rule(self):
        pin = pin_of("b30", self.rows())
        self.assertFalse(any(r["disabled"] for r in pin["placements"]))
        self.assertEqual(cp.hidden_bodies(pin), set())
        self.assertEqual(cp.hidden_bodies(None), set())


class Table(unittest.TestCase):
    INV = {"object names": [{"name": "dead_a", "object type": "biped", "object index": 0}, {"name": "dead_b", "object type": "biped", "object index": 1}],
           "bipeds": [{"flags": 1, "name": 0, "type": 0, "position": [1.0, 2.0, 3.0], "rotation": [0.0, 0.0, 0.0], "not placed": 0},
                      {"flags": 1, "name": 1, "type": 0, "position": [4.0, 5.0, 6.0], "rotation": [0.0, 0.0, 0.0], "not placed": 0}]}

    def test_hidden_index_has_no_row_and_the_rest_is_byte_identical(self):
        every = pb.body_table(self.INV, [347], {}, {}, lambda pos: 0, None)
        none_hidden = pb.body_table(self.INV, [347], {}, {}, lambda pos: 0, None, ())
        one_hidden = pb.body_table(self.INV, [347], {}, {}, lambda pos: 0, None, {0})
        self.assertEqual(every, none_hidden)
        self.assertEqual(len(every[0]), 2)
        self.assertEqual(one_hidden[0], every[0][1:])
        self.assertIn("hidden by the editor pin", one_hidden[1][0])


class Wiring(unittest.TestCase):
    def test_build_bodies_passes_the_pin_hidden_rows(self):
        src = (ROOT / "tools" / "assets" / "convert_campaign.py").read_text(encoding="utf-8")
        self.assertIn("hidden = cp.hidden_bodies(cp.map_pin(directory.name, directory))", src)
        self.assertIn("placed_bodies.body_table(inv, biped_models, attach, compiler.body_custom, bsp_of, world_of, hidden)", src)

    def test_only_a30_is_listed(self):
        self.assertEqual(set(cp.HIDDEN_BODY_NAMES), {"a30"})
        self.assertEqual(cp.HIDDEN_BODY_NAMES["a30"], NAMES)


if __name__ == "__main__":
    unittest.main()
