"""#96 teleport rings (Cortana): a scene machine's attachment effect makes its object (proj) parts, as effect_new does.

OpenCE effects.c effect_generate_parts creates the projectile parts at the effect location along the marker's forward; c10 / c20's teleport machines
(cinematics\\effects\\teleportation\\teleportation and ... short) fire 6 / 12 `teleport ring` projectiles up from the device's `smoker` marker, 2 wu at
0.5 / 1.0 wu/s. build_cinematics.py machine_effect_objects bakes them as scene actors (CREATE, VELOCITY, DESTROY at the range). Built-map rows skip
until c10 / c20 cinematics are rebaked."""
import struct
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RING_MODEL = {"c10": 1556, "c20": 469}   # the ring's gbxmodel tag (cinematics\effects\teleportation\teleportation) in each map
RINGS = {"c10": (0, 36), "c20": (12, 6)}  # per scene: c10 x50 none, extraction 3 short machines x 12; c20 insertion 2 x 6, extraction 1 x 6


def scene_rings(m):
    b = (ROOT / "assets_build" / m / "campaign" / "cinematics.bin").read_bytes()
    _, _, ns, ne, _, _ = struct.unpack_from("<4s5I", b)
    scenes = [struct.unpack_from("<4I", b, 24 + 16 * i) for i in range(ns)]
    off = 24 + 16 * ns
    ev = [struct.unpack_from("<4I8f", b, off + 48 * i) for i in range(ne)]
    out = []
    for first, count, _, _ in scenes:
        rows = ev[first:first + count]
        made = [e for e in rows if e[1] == 3 and e[3] == RING_MODEL[m]]
        ids = {e[2] for e in made}
        out.append((made, [e for e in rows if e[1] == 29 and e[2] in ids]))
    return out


class Source(unittest.TestCase):
    def test_machine_effects_make_their_object_parts(self):
        src = (ROOT / "tools" / "assets" / "build_cinematics.py").read_text(encoding="utf-8")
        self.assertIn("self.machine_effect_objects(index, effect)", src)
        self.assertIn("def machine_effect_objects(self, index, effect):", src)
        self.assertIn('self.approximations["machine_effect_objects_not_made"] += 1', src)


class BuiltMaps(unittest.TestCase):
    def test_rings_rise_from_the_machines(self):
        seen = 0
        for m, want in RINGS.items():
            f = ROOT / "assets_build" / m / "campaign" / "cinematics.bin"
            if not f.exists():
                continue
            scenes = scene_rings(m)
            if not any(made for made, _ in scenes):
                continue   # a bake from before the ring rows
            seen += 1
            self.assertEqual(tuple(len(made) for made, _ in scenes), want, m)
            for made, vel in scenes:
                self.assertEqual(len(made), len(vel), m)
                for e in vel:
                    self.assertAlmostEqual(e[4], 0.0, places=3)
                    self.assertAlmostEqual(e[5], 0.0, places=3)
                    self.assertIn(round(e[6], 2), (0.5, 1.0), m)   # straight up, the long / short tag's speed
        if not seen:
            self.skipTest("c10 / c20 cinematics not rebaked with the ring rows")


if __name__ == "__main__":
    unittest.main()
