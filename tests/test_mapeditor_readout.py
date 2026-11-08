"""#121 (Lead 2026-11-08): the map editor shows the camera and the clicked object / surface as plain game-world x, y, z (tools/mapeditor/readout.py),
so a tester can name the exact spot that blocks. The editor world is the game world (Z up, no flip): the Jeffrey hatch door bsp5_door is at
-54.79, -19.51, 2.04 in the .pl, the serial log and the editor alike. Editor only: no game RAM / VRAM / audio cost."""
import math
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from tools.mapeditor import readout  # noqa: E402

ASSETS = ROOT / "assets_build" / "a10"
DOOR = (-54.794029235839844, -19.514541625976562, 2.04350209236145)   # assets_build/a10/placements.json machine:223 bsp5_door (a10f.pl row floats)


def cam(x, y, z, yaw=0.0, pitch=0.0):
    return SimpleNamespace(position=(x, y, z), yaw=yaw, pitch=pitch)


class ReadoutText(unittest.TestCase):
    def test_xyz_is_the_serial_log_precision_in_game_axes(self):
        self.assertEqual(readout.xyz(DOOR), "x -54.79  y -19.51  z 2.04")
        self.assertEqual(readout.xyz((-54.79, -17.01, 2.04)), "x -54.79  y -17.01  z 2.04")   # the PARITYTEST hatch start point (campaign.c hatch_point)

    def test_facing_matches_the_game_yaw(self):
        # the hatch start point faces its door: yaw -1.5707964 rad in campaign.c, -90 deg here, forward = (cos yaw, sin yaw) = -Y
        self.assertIn("facing -90.0 deg", readout.facing(-1.5707964, 0.0))
        self.assertIn("pitch -18.0 deg", readout.facing(0.0, math.radians(-18)))

    def test_camera_line_always_there(self):
        out = readout.lines(cam(-55.2, -11.3, 2.7, -1.5707964))
        self.assertEqual(len(out), 1)
        self.assertTrue(out[0].startswith("camera   x -55.20  y -11.30  z 2.70"))

    def test_object_and_surface_lines(self):
        door = SimpleNamespace(key="pl:machine:223", label="bsp5_door", position=DOOR)
        out = readout.lines(cam(0, 0, 0), door, ("pl:machine:223", (-54.79, -19.4, 2.5)))
        self.assertEqual(out[1], "object   x -54.79  y -19.51  z 2.04   machine:223  bsp5_door")
        self.assertEqual(out[2], "surface  x -54.79  y -19.40  z 2.50")           # the click hit the selected object: no name repeated
        bank = SimpleNamespace(key="pl:scenery:144", label="h computer bank #144", position=(-54.11, -18.87, 2.23))
        out = readout.lines(cam(0, 0, 0), bank)
        self.assertEqual(out[1], "object   x -54.11  y -18.87  z 2.23   scenery:144  h computer bank #144")

    def test_surface_names_what_it_hit_when_nothing_is_selected(self):
        self.assertTrue(readout.lines(cam(0, 0, 0), None, (None, (1.0, 2.0, 3.0)))[1].endswith("z 3.00   level"))
        self.assertTrue(readout.lines(cam(0, 0, 0), None, ("pl:scenery:9", (1.0, 2.0, 3.0)))[1].endswith("z 3.00   scenery:9"))
        self.assertEqual(len(readout.lines(cam(0, 0, 0), None, ("pl:scenery:9", None))), 1)   # a click on the sky has no point

    def test_text_is_the_lines_for_the_clipboard(self):
        self.assertEqual(readout.text(cam(1, 2, 3)).count("\n"), 0)
        self.assertEqual(readout.text(cam(1, 2, 3), None, (None, (1, 2, 3))).count("\n"), 1)


def ent(key, label, auto, name_index, flags, pos=(0.0, 0.0, 0.0)):
    return SimpleNamespace(key=key, label=label, position=pos, script_created=not auto, name_index=name_index, placement_flags=flags)


class ObjectRows(unittest.TestCase):
    def rows(self, e, refs=(), creators=()):
        return dict(readout.object_rows(e, list(refs), creators))

    def test_the_hatch_bank_is_marked_never_placed(self):
        bank = self.rows(ent("pl:scenery:181", "bsp5_bank", False, 150, 1), creators=[])
        self.assertEqual(bank["ID"], "scenery:181")
        self.assertEqual(bank["Name index"], "150  bsp5_bank")
        self.assertEqual(bank["Placement flags"], "0x0001  (not automatic)")
        self.assertTrue(bank["OpenCE"].startswith("Not placed by OpenCE"))
        self.assertIn("no script or cutscene creates it", bank["OpenCE"])
        self.assertEqual(bank["Scripts"], "none")

    def test_an_automatic_unnamed_row_is_placed(self):
        bank = self.rows(ent("pl:scenery:144", "h computer bank #144", True, None, 0))
        self.assertEqual(bank["Name index"], "none (no scenario name)")
        self.assertEqual(bank["Placement flags"], "0x0000")
        self.assertEqual(bank["OpenCE"], "placed at level load (automatic)")

    def test_a_row_a_script_creates_says_which_script(self):
        r = self.rows(ent("pl:scenery:33", "blam_flame_1", False, 22, 1), ["mission_blam_burn: object (create)"], ["mission_blam_burn: object_create"])
        self.assertEqual(r["OpenCE"], "Not placed at load: a script creates it later")
        self.assertEqual(r["Scripts"].count("\n"), 1)
        self.assertIn("mission_blam_burn: object_create", r["Scripts"])

    def test_without_scripts_json_it_is_unknown_never_nothing(self):
        r = self.rows(ent("pl:scenery:33", "blam_flame_1", False, 22, 1), creators=None)
        self.assertIn("unknown", r["OpenCE"])
        self.assertNotIn("no script or cutscene creates it", r["OpenCE"])


class CreatorsFromScripts(unittest.TestCase):
    NAMES = [{"name": "blam_flame_1"}, {"name": "x10_rack_1a"}, {"name": "x10_rack_1b"}, {"name": "bsp5_bank"}]
    DOC = {"nodes": [{"datum": 1, "data": 0xFFFF0000}, {"datum": 2, "text": "x10_rack_1"}, {"datum": 3, "data": 0xFFFF0003}, {"datum": 4, "text": "x10_rack"}],
           "expressions": [{"name": "mission_blam_burn", "calls": [{"name": "object_create", "arguments": [1]}]},
                           {"name": "dressing_1", "calls": [{"name": "object_create_anew_containing", "arguments": [2]}]},
                           {"name": "tidy", "calls": [{"name": "object_destroy", "arguments": [3]}, {"name": "object_destroy_containing", "arguments": [4]}]}]}

    def test_names_and_containing_calls_create_destroys_do_not(self):
        out = readout.creators_from_scripts(self.DOC, self.NAMES)
        self.assertEqual(out[0], ["mission_blam_burn: object_create"])
        self.assertEqual(out[1], ["dressing_1: object_create_anew_containing"])   # strstr over the names, like convert_campaign.py / hs_library_external.c:549
        self.assertEqual(out[2], ["dressing_1: object_create_anew_containing"])
        self.assertNotIn(3, out)                                                   # bsp5_bank: only an object_destroy names it


@unittest.skipUnless(all((ASSETS / f).exists() for f in ("models.pak", "campaign/inventory.json", "bsp/bsp_index.json")), "no built a10 assets")
class RealRows(unittest.TestCase):
    def test_the_editor_entity_is_where_the_game_has_it(self):
        from tools.mapeditor.catalog import Catalog
        ents = {e.key: e for e in Catalog.open(ROOT, map_id="a10").placements(None)}
        door = ents["pl:machine:223"]
        self.assertEqual(door.label, "bsp5_door")
        self.assertEqual(readout.xyz(door.position), "x -54.79  y -19.51  z 2.04")   # same numbers as the .pl / serial log: no axis flip
        self.assertEqual(readout.xyz(ents["pl:scenery:181"].position), "x -54.64  y -19.16  z 2.23")   # bsp5_bank, 0.43 wu from the door
        bank, auto = ents["pl:scenery:181"], ents["pl:scenery:144"]
        self.assertEqual((bank.name_index, bank.script_created, bank.placement_flags & 1), (150, True, 1))   # bsp5_bank: not automatic, name 150
        self.assertEqual((auto.name_index, auto.script_created), (None, False))                               # the second bank: no name, OpenCE places it
        made = Catalog.open(ROOT, map_id="a10").script_creators()   # campaign/scripts.json: object_create / _anew / _containing by name
        flame = next(e for e in ents.values() if e.label == "blam_flame_1")
        rack = next(e for e in ents.values() if e.label == "x10_rack_1a")
        self.assertEqual(made[flame.name_index], ["mission_blam_burn: object_create"])
        self.assertIn("dressing_1: object_create_anew_containing", made[rack.name_index])
        self.assertNotIn(bank.name_index, made)                                                                # bsp5_bank: nothing creates it


if __name__ == "__main__":
    unittest.main()
