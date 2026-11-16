"""#385 (her v0.86 b2 boot: an Elite hid its grenade for the whole wind-up, the Grunts showed it): the elite model names its hands "left hand elite" / "right hand elite",
so the exact "left hand" (OpenCE units.c:7966, models.c:768 _stricmp) misses on it. level.c capture_held_grenade takes the elite's own left hand marker second."""
import struct
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "assets_build" / "a10"


def body(text, name):
    start = text.index("static void %s(" % name)
    return text[start:text.index("\n}\n", start)]


class GrenadeHand(unittest.TestCase):
    def test_elite_left_hand_second(self):
        grab = body((ROOT / "src/level.c").read_text(encoding="utf-8"), "capture_held_grenade")
        self.assertIn('model_marker(m, "left hand", 0, &node, &marker) || model_marker(m, "left hand elite", 0, &node, &marker)', grab)
        self.assertLess(grab.index('"left hand elite"'), grab.index("m->hand_ok"))   # the weapon hand (inside the gun) only when neither is there
        for alloc in ("malloc", "printf"):
            self.assertNotIn(alloc, grab)

    @unittest.skipUnless((ASSETS / "models.pak").exists(), "models.pak not built")
    def test_the_models_name_these_markers(self):
        data = (ASSETS / "models.pak").read_bytes()
        count = struct.unpack_from("<I", data, 4)[0]
        blobs = {struct.unpack_from("<I", data, 8 + 12 * i)[0]: struct.unpack_from("<II", data, 12 + 12 * i) for i in range(count)}

        def markers(tag):
            off, _ = blobs[tag]
            n = struct.unpack_from("<H", data, off + 6)[0]
            at = off + struct.unpack_from("<9I", data, off + 36)[3]
            return {data[at + 68 * i: at + 68 * i + 32].split(b"\0")[0].decode().lower() for i in range(n)}
        self.assertIn("left hand elite", markers(2415))   # elite
        self.assertNotIn("left hand", markers(2415))
        self.assertIn("left hand", markers(2651))         # grunt


if __name__ == "__main__":
    unittest.main()
