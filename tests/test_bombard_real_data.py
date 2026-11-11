"""F-BOMBARD: b6 boot printed matched 0. The bombarding actv of the real ai.bin must be the firing variant of a vehicle weapon in the same map's weapons.bin (weapons.bin: tests/gameplay layout, export_weapons.py).
#272: every map with a bombarding wraith pilot (a50, b40, c40), ai.bin version 4 (tag, range, super ballistic range)."""
import struct
import unittest
from pathlib import Path

BUILD = Path(__file__).resolve().parents[1] / "assets_build"


class RealMaps(unittest.TestCase):
    def test_a_vehicle_weapon_fires_the_bombarding_variant(self):
        seen = 0
        for name in ("a50", "b40", "c40"):
            ai_path, weapons_path = BUILD / name / "campaign/ai.bin", BUILD / name / "weapons.bin"
            if not (ai_path.is_file() and weapons_path.is_file()):
                continue
            ai, w = ai_path.read_bytes(), weapons_path.read_bytes()
            version = struct.unpack_from("<I", ai, 4)[0]
            if version not in (3, 4):
                continue   # older than the bombardment tail (a50 / c40 before #272): rebake
            tag, reach = struct.unpack_from("<If", ai, len(ai) - (12 if version == 4 else 8))
            self.assertGreater(reach, 0.0, name)
            if version == 4:
                self.assertEqual(struct.unpack_from("<f", ai, len(ai) - 4)[0], 30.0, name)   # the wraith pilot's super ballistic range
            count = struct.unpack_from("<H", w, 80)[0]
            off, mounts = struct.unpack_from("<II", w, 84)
            row = (mounts - off) // count
            fired = [struct.unpack_from("<I", w, off + row * i)[0] for i in range(count)]
            self.assertGreater(fired.count(tag), 0, f"{name}: no vehicle weapon fires actv {tag}: {fired}")
            seen += 1
        if not seen:
            self.skipTest("no map baked with the bombardment tail")


if __name__ == "__main__":
    unittest.main()
