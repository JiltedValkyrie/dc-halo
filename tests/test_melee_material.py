"""#187 a10 punch door: the melee hit sound of a machine (OpenCE units.c:9152 hit_material_type = collision.material_type of the object hit, :9320
unit_melee_sound). convert_door_collision.py stores the coll tag's one material type + 1 in the DCD2 part's pad word; add_door_boxes keeps it per box;
the campaign and MP melee take it when a device was struck. Source pins, plus the baked a10 pak (skipped when a10 is not baked or baked before #187)."""
import os
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
DOOR_MODEL = 2302   # a10 melee_door_2: levels\a10\devices\doors\door_small_noglass_bashed (coll tag 2304, one material: metal thin)


from tests import invader_defs   # the invader schema: a named skip before the first reader (a KeyError without the definitions)
INVADER = invader_defs.present()
def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


@unittest.skipUnless(INVADER, invader_defs.REASON)
class Pins(unittest.TestCase):
    def test_converter_stores_the_one_material(self):
        src = read("tools/assets/convert_door_collision.py")
        self.assertIn('code = ht.schema().defs["MaterialType"]["options"].index(mtypes[0]) + 1 if len(mtypes) == 1 else 0', src)
        self.assertIn("for n, matrix, blob, points, _ in found]", src)

    def test_runtime_takes_it_only_for_the_melee(self):
        level = read("src/level.c")
        self.assertIn("devices.boxes[devices.count-1].melee_material=(uint8_t)part->pad;", level)
        self.assertIn("if(r.device>=0 && r.material==0xFFFFu) r.material=devices_melee_material(&devices,(unsigned)r.device);", level)
        self.assertIn("if (hit.device >= 0 && hit.material == 0xFFFFu) hit.material = devices_melee_material(&devices, (unsigned)hit.device);", level)
        self.assertEqual(level.count("devices_melee_material("), 2)   # melee only: bullets and grenades keep their trace (world_trace_m untouched)
        dev = read("src/devices.c")
        self.assertIn("if (d->boxes[i].id == id && d->boxes[i].melee_material) return d->boxes[i].melee_material - 1u;", dev)
        self.assertIn("uint8_t melee_material;", read("src/devices.h"))

    def test_metal_thin_is_type_6(self):
        import halotags as ht
        self.assertEqual(ht.schema().defs["MaterialType"]["options"].index("metal thin"), 6)   # export_weapons.py MATERIAL_NAMES order, weapon_melee_hit_sound


@unittest.skipUnless(INVADER, invader_defs.REASON)
class Baked(unittest.TestCase):
    def test_a10_punch_door_carries_metal_thin(self):
        pak = ROOT / "assets_build" / "a10" / "campaign" / "doorcoll.pak"
        if not pak.exists():
            self.skipTest("a10 doorcoll.pak not baked")
        data = pak.read_bytes()
        self.assertEqual(data[:4], b"DCD2")
        n = struct.unpack_from("<I", data, 4)[0]
        heads = {tag: (first, count) for tag, first, count in struct.iter_unpack("<3I", data[8:8 + 12 * n])}
        self.assertIn(DOOR_MODEL, heads)
        import collision_parts as cparts
        first, count = heads[DOOR_MODEL]
        base = 8 + 12 * n
        pads = [cparts.PART_DOOR.unpack_from(data, base + (first + j) * cparts.PART_DOOR.size)[15] for j in range(count)]
        if not any(pads):
            self.skipTest("a10 doorcoll.pak baked before #187 (pads 0): rebake")
        self.assertEqual(pads, [7] * count)   # metal thin (6) + 1 on every part


if __name__ == "__main__":
    unittest.main()
