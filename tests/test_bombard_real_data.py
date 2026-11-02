"""F-BOMBARD: b6 boot printed matched 0. The bombarding actv of the real b40 ai.bin must be the firing variant of a vehicle weapon in the real b40 weapons.bin (weapons.bin: tests/gameplay layout, export_weapons.py)."""
import struct
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1] / "assets_build/b40"
AI, WEAPONS = ROOT / "campaign/ai.bin", ROOT / "weapons.bin"


@unittest.skipUnless(AI.is_file() and WEAPONS.is_file(), "b40 not baked")
class RealB40(unittest.TestCase):
    def test_a_vehicle_weapon_fires_the_bombarding_variant(self):
        ai, w = AI.read_bytes(), WEAPONS.read_bytes()
        if struct.unpack_from("<I", ai, 4)[0] != 3:
            self.skipTest("b40 ai.bin older than the bombardment tail, rebake")
        tag, reach = struct.unpack_from("<If", ai, len(ai) - 8)
        self.assertGreater(reach, 0.0)
        count = struct.unpack_from("<H", w, 80)[0]
        off, mounts = struct.unpack_from("<II", w, 84)
        row = (mounts - off) // count
        fired = [struct.unpack_from("<I", w, off + row * i)[0] for i in range(count)]
        self.assertGreater(fired.count(tag), 0, f"no vehicle weapon fires actv {tag}: {fired}")


if __name__ == "__main__":
    unittest.main()
