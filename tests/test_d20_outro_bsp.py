"""d20 cinematic_outro plays in d20_hangar (BSP 3): the script has no switch_bsp, and the camera and the Banshee of the baked scene sit inside the hangar's bounds, not d20_start's
(the default BSP 0 left the camera in empty space: Parity's black outro, 2026-11-05)."""
import json
import re
import struct
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BAKED = ROOT / "assets_build" / "d20"


def bounds(name):
    row = json.loads((BAKED / "bsp" / "bsp_index.json").read_text(encoding="utf-8"))[name]
    return row["lo"], row["hi"]


def inside(p, name, margin=1.0):
    lo, hi = bounds(name)
    return all(lo[i] - margin <= p[i] <= hi[i] + margin for i in range(3))


class OutroBsp(unittest.TestCase):
    def test_the_outro_names_the_hangar(self):
        text = (ROOT / "tools/assets/campaign_maps/d20.py").read_text(encoding="utf-8")
        m = re.search(r'\("outro", "cinematic_outro", \{([^}]*)\}', text)
        self.assertIsNotNone(m)
        self.assertIn('"bsp": 3', m.group(1))
        info = (ROOT / "src/map.c").read_text(encoding="utf-8")
        row = re.search(r'\{ "d20", "KEYES", 2, 0, 5, \{([^}]*)\}', info).group(1)
        self.assertEqual(re.findall(r'"([^"]+)"', row)[3], "d20_hangar", "BSP 3 of the d20 list")

    def test_the_baked_outro_camera_and_banshee_are_inside_the_hangar(self):
        if not (BAKED / "campaign" / "cinematics.bin").is_file() or not (BAKED / "bsp" / "bsp_index.json").is_file():
            self.skipTest("d20 not built")
        data = (BAKED / "campaign" / "cinematics.bin").read_bytes()
        _, _, scenes, events, size, _ = struct.unpack_from("<4s5I", data, 0)
        base = 24 + 16 * scenes
        rows = [struct.unpack_from("<4I8f", data, base + size * i) for i in range(events)]
        first, count, _, _ = struct.unpack_from("<4I", data, 24 + 16 * (scenes - 1))   # the outro is the last d20 scene
        points = [r[4:7] for r in rows[first:first + count] if r[1] in (2, 3, 5)]   # CAMERA, CREATE, MOVE
        self.assertGreaterEqual(len(points), 5)
        for p in points:
            self.assertTrue(inside(p, "d20_hangar"), f"{p} outside d20_hangar")
            self.assertFalse(inside(p, "d20_start"), f"{p} inside d20_start: the default BSP would have been right")


if __name__ == "__main__":
    unittest.main()
