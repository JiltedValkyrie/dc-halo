"""Change colours, step 1 (docs/ENEMY_BEHAVIOUR.md "Change colours, step 1"): the vertex-masked change colour of the Jackal skin, the Flood forms,
the marines' faces and the crewmen (convert_models.py CC_VERTEX_MODELS, SHADER_CC, PART_PAD_PACKED; src/level.c cc_part_vertices).

Tag checks need the cache maps (skipped without them); pak checks need a models.pak built with this converter (skipped when it predates it)."""
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tests"))

SHADER_CC, PART_PAD_PACKED = 8, 0x4000


def blob_shaders_parts(blob):
    """(shaders [(tag, kind, flags)], parts [(shader, flags, first vertex, count)], vertex pad bytes) of one DCMD blob."""
    (nn, nm, nr, npm, ns, ng, npt, ver) = struct.unpack_from("<8H", blob, 4)
    vcount, = struct.unpack_from("<I", blob, 20)
    offs = struct.unpack_from("<9I", blob, 36)
    shaders = [struct.unpack_from("<IHHII", blob, offs[4] + 16 * i) for i in range(ns)]
    shaders = [(t, k, f) for t, _, k, _, f in shaders]
    parts = [struct.unpack_from("<hHII", blob, offs[6] + 40 * i) for i in range(npt)]
    pads = blob[offs[7] + 15: offs[7] + 24 * vcount: 24]
    return shaders, parts, pads


def models_pak(name):
    path = ROOT / "assets_build" / name / "models.pak"
    if not path.exists():
        return None
    d = path.read_bytes()
    n, = struct.unpack_from("<I", d, 4)
    return {t: d[o:o + s] for t, o, s in (struct.unpack_from("<III", d, 8 + 12 * i) for i in range(n))}


def tag_index(name):
    d = (ROOT / "assets_build" / name / "tagindex.bin").read_bytes()
    n, = struct.unpack_from("<I", d, 4)
    out = {}
    for i in range(n):
        if d[8 + 12 * i:12 + 12 * i] != b"edom":   # render models only (the class is stored reversed; a biped shares the path)
            continue
        off, = struct.unpack_from("<I", d, 8 + 12 * i + 4)
        out[d[off:d.index(0, off)].decode("latin1")] = i
    return out


class Converter(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        try:
            import halotags as ht
            cls.m = ht.load_map("b30")
        except Exception as e:  # noqa: BLE001
            raise unittest.SkipTest(f"b30 tags unavailable: {e}")
        import convert_models as cm
        cls.cm = cm

    def shader(self, path):
        t = next(t for t in self.m.tags if t.path == path)
        return type("Dep", (), {"cls": t.cls, "tag": t, "path": t.path})()

    def test_sources(self):
        """The Jackal's skin shaders take change colour A (their `change color source`); the shield sotr, an Elite's armour (step 2) and a
        model outside the list take none."""
        jackal = "characters\\jackal\\jackal"
        for name in ("head", "arms", "torso", "legs"):
            self.assertEqual(self.cm.cc_vertex_source(self.shader(f"characters\\jackal\\shaders\\jackal {name}"), jackal), 0, name)
        self.assertIsNone(self.cm.cc_vertex_source(self.shader("characters\\jackal\\shaders\\jackal shield"), jackal))
        self.assertIsNone(self.cm.cc_vertex_source(self.shader("characters\\elite\\shaders\\elite torso"), "characters\\elite\\elite"))
        self.assertIsNone(self.cm.cc_vertex_source(self.shader("characters\\jackal\\shaders\\jackal head"), "characters\\elite\\elite"))


class BuiltPaks(unittest.TestCase):
    def check_model(self, name, path, want_packed):
        pak = models_pak(name)
        if pak is None:
            self.skipTest(f"{name} models.pak not built")
        tag = tag_index(name).get(path)
        if tag is None or tag not in pak:
            self.skipTest(f"{path} not in {name}")
        shaders, parts, pads = blob_shaders_parts(pak[tag])
        cc = [i for i, (_, _, f) in enumerate(shaders) if f & SHADER_CC]
        if not cc:
            self.skipTest(f"{name} models.pak predates change colours, step 1")
        packed = [p for p in parts if p[1] & PART_PAD_PACKED]
        for p in packed:
            self.assertIn(p[0], cc, "only a change colour shader's part packs its pad byte")
        if want_packed:
            self.assertTrue(packed, f"{path}: the sheen (RED) and the change colour share the pad byte on the near mesh")
        else:
            self.assertFalse(packed, f"{path}: no RED user, the mask has the whole byte")
        masked = [b for p in parts if p[0] in cc and not p[1] & PART_PAD_PACKED for b in pads[p[2]:p[2] + p[3]]]
        self.assertTrue(masked or packed, path)
        return shaders, cc

    def test_jackal_b30(self):
        shaders, cc = self.check_model("b30", "characters\\jackal\\jackal", True)
        self.assertTrue(all((shaders[i][2] >> 16) & 3 == 0 for i in cc), "change colour A")

    def test_flood_c40(self):
        for path in ("characters\\floodcombat_human\\floodcombat_human", "characters\\floodcarrier\\floodcarrier"):
            shaders, cc = self.check_model("c40", path, False)
            self.assertTrue(all((shaders[i][2] >> 16) & 3 == 1 for i in cc), f"{path}: change colour B")


if __name__ == "__main__":
    unittest.main()
