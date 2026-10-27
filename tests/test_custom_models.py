"""Imported actors: library, package round trip, appending to the built files (tools/assets/custom_models.py,
tools/mapeditor/actors.py). The pak and package parts run on synthetic bytes; the end-to-end part exports the real grunt from
assets_build/a10, imports it into a TEMPORARY library and temporary copies of the built files (the real build is never
touched) and skips cleanly without the build."""
import json
import shutil
import struct
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "tools/assets"))
import custom_models as cu  # noqa: E402

ASSETS = ROOT / "assets_build" / "a10"
FILES = ("models.pak", "models.json", "bitmaps.pak", "bitmaps.json", "anims.pak", "tagindex.bin")
HAVE = all((ASSETS / f).exists() for f in FILES) and (ASSETS / "campaign/inventory.json").exists()
real = unittest.skipUnless(HAVE, "assets_build/a10 not built")

CUBE = """mtllib m.mtl
v 0 0 0
v 1 0 0
v 1 1 0
v 0 1 0
v 0 0 1
v 1 0 1
v 1 1 1
v 0 1 1
vt 0 0
vt 1 0
vt 1 1
vt 0 1
usemtl skin
f 1/1 2/2 3/3 4/4
f 5/1 6/2 7/3 8/4
usemtl cloth
f 1/1 2/2 6/3 5/4
"""


class PakFormats(unittest.TestCase):
    def test_pak_round_trips_keep_every_blob(self):
        rows = [(5, b"a" * 40), (900, b"b" * 7), (3115, b"")]
        self.assertEqual(cu.read_models(cu.write_models([(t, b"DCMD" + b) for t, b in rows])), [(t, b"DCMD" + b) for t, b in rows])
        self.assertEqual(cu.read_anims(cu.write_anims([(0x80000001, b"xy"), (7, b"z" * 33)])), [(0x80000001, b"xy"), (7, b"z" * 33)])
        bm = [(2, 0, 64, 64, 64, 0, 3, 7, b"q" * 100, 0), (2, 1, 8, 8, 8, 1, 1, 1, b"r" * 5, 0), (9, 0, 1024, 128, 512, 2, 3, 1, b"s" * 9, 64)]
        self.assertEqual(cu.read_bitmaps(cu.write_bitmaps(bm)), bm)
        self.assertEqual(cu.read_bitmaps(cu.write_bitmaps([r[:9] for r in bm[:2]])), bm[:2])   # rows without a height: squares
        ti = [(b"edom", "characters\\grunt\\grunt", 1), (b"\0\0\0\0", "custom\\unused", 0)]
        self.assertEqual(cu.read_tagindex(cu.write_tagindex(ti)), ti)
        with self.assertRaises(cu.CustomModelError):
            cu.read_models(b"nope")

    def test_borrowed_markers_lose_the_donor_region(self):
        """A custom model has one region and one permutation: a donor marker instance tied to a head permutation must stay present."""
        rec = lambda name, region, perm: name.ljust(32, b"\0") + struct.pack("<hBB4f3f4x", 3, region, perm, 0, 0, 0, 1, 0, 0, 0)
        markers = rec(b"head", 1, 7) + rec(b"head", 1, 2) + rec(b"right hand", 0, 0)
        header = b"DCMD" + struct.pack("<8H2I2f9I", 0, 3, 0, 0, 0, 0, 0, 1, 0, 0, 1.0, 1.0, 96, 96, 96, 96, 96, 96, 96, 96 + len(markers), 96 + len(markers))
        blob = header + b"\0" * (96 - len(header)) + markers
        parts = cu.donor_parts(blob)
        self.assertEqual(parts["marker_count"], 2)   # one record per name
        got = [parts["markers"][68 * i: 68 * (i + 1)] for i in range(2)]
        self.assertEqual([g[:32].rstrip(b"\0") for g in got], [b"head", b"right hand"])
        self.assertTrue(all(g[34:36] == b"\xff\xff" for g in got))
        self.assertEqual([struct.unpack_from("<h", g, 32)[0] for g in got], [3, 3])

    def test_obj_parser_groups_by_material_and_fans_polygons(self):
        groups = cu.parse_obj_materials(CUBE)
        self.assertEqual(set(groups), {"skin", "cloth"})
        self.assertEqual(len(groups["skin"]["faces"]), 4)      # two quads -> four triangles
        self.assertEqual(groups["cloth"]["v"].shape, (8, 3))
        with self.assertRaises(cu.CustomModelError):
            cu.parse_obj_materials("# nothing\n")


def tiny_donor(nodes: int = 30) -> bytes:
    """A DCMD rig donor: `nodes` identity nodes, no markers, one vertex (build_blob copies skinning from the nearest)."""
    node = struct.pack("<hhhh3f4f8x", -1, -1, -1, 0, 0, 0, 0, 0, 0, 0, 1)
    vert = np.zeros(1, cu.cm.VOUT).tobytes()
    noff = 96
    voff = noff + 44 * nodes
    header = b"DCMD" + struct.pack("<8H2I2f9I", nodes, 0, 0, 0, 0, 0, 0, 1, 1, 0, 1.0, 1.0,
                                   noff, voff, voff, voff, voff, voff, voff, voff, voff + len(vert))
    return header + b"\0" * (96 - len(header)) + node * nodes + vert


def hair_json(cap: float = 6.0, w: int = 32767, node: int = 26) -> str:
    keys = [[0, 0, 0, 32767], [57, 0, 0, w], [0, 57, 0, 32767]]
    return json.dumps({"format": 1, "period_ms": 3300, "cap_deg": cap,
                       "nodes": [{"node": node, "pivot": [0.0, 0.001, 0.17], "keys": keys}, {"node": 27, "pivot": [0.002, 0, 0.175], "keys": keys}]})


class HairSection(unittest.TestCase):
    """Cortana's hair loop (h2_cortana.hair_overlay -> package hair.json -> the DCMD HAIR section, src/level.c load_model_hair)."""

    def test_section_layout(self):
        sec = cu.hair_section(hair_json(), 30)
        self.assertEqual(sec[:4], b"HAIR")
        version, count, keys, period, cap_cos = struct.unpack_from("<5H", sec, 4)
        self.assertEqual((version, count, keys, period), (1, 2, 3, 3300))
        self.assertEqual(cap_cos, int(np.floor(np.cos(np.radians(3.0)) * 32767)))
        self.assertEqual(struct.unpack_from("<H2x3f", sec, 16)[0], 26)
        self.assertEqual(len(sec), 16 + 2 * 16 + 2 * 3 * 8)
        self.assertEqual(struct.unpack_from("<4h", sec, 48 + 8), (57, 0, 0, 32767))

    def test_refusals(self):
        with self.assertRaises(cu.CustomModelError):
            cu.hair_section(hair_json(node=30), 30)          # not a node of the rig
        with self.assertRaises(cu.CustomModelError):
            cu.hair_section(hair_json(w=32000), 30)          # a key past the 6 degree cap
        with self.assertRaises(cu.CustomModelError):
            cu.hair_section("{}", 30)

    def test_build_blob_names_the_section_from_a_partless_record(self):
        groups = cu.parse_obj_materials(CUBE)
        mats = {"skin": {"kind": "additive"}, "cloth": {"kind": "additive"}}
        sec = cu.hair_section(hair_json(), 30)
        plain, _ = cu.build_blob(tiny_donor(), groups, mats, {})
        blob, stats = cu.build_blob(tiny_donor(), groups, mats, {}, hair=sec)
        self.assertEqual(stats["hair_bytes"], len(sec))
        shaders, = struct.unpack_from("<H", blob, 12)
        self.assertEqual(shaders, struct.unpack_from("<H", plain, 12)[0] + 1)
        sh_off = struct.unpack_from("<9I", blob, 36)[4]
        tag, perm, kind, base, flags = struct.unpack_from("<IHHII", blob, sh_off + (shaders - 1) * 16)
        self.assertEqual((tag, kind, base, flags), (cu.NO_BITMAP, 2, cu.NO_BITMAP, cu.SHADER_HAIR))
        self.assertEqual(blob[perm * 32:perm * 32 + len(sec)], sec)
        po, bo = struct.unpack_from("<9I", plain, 36), struct.unpack_from("<9I", blob, 36)
        self.assertEqual(plain[po[7]:po[8]], blob[bo[7]:bo[8]])   # the vertices as without the loop


class LibraryAndPackages(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.dir = Path(self.tmp.name)

    def test_tags_are_allocated_contiguously_stably_and_below_65536(self):
        lib = cu.Library(self.dir / "lib")
        lib.start(3357)
        first = lib.allocate(3)
        second = lib.allocate(2)
        self.assertEqual((first, second), (3357, 3360))
        lib.save()
        again = cu.Library(self.dir / "lib")
        self.assertEqual(again.allocate(1), 3362)                  # a reloaded library never reuses a tag
        with self.assertRaises(cu.CustomModelError):
            again.allocate(70000)

    def test_package_zip_round_trip_and_validation(self):
        path = cu.write_package(self.dir / "a.dcactor", {"name": "x", "materials": {"skin": {"texture": "textures/skin.png"}}},
                                CUBE, {"textures/skin.png": b"png"})
        pkg = cu.read_package(path)
        self.assertEqual((pkg["meta"]["name"], pkg["obj"] == CUBE, pkg["files"]["textures/skin.png"]), ("x", True, b"png"))
        bad = self.dir / "bad.dcactor"
        with zipfile.ZipFile(bad, "w") as z:
            z.writestr("actor.json", json.dumps({"format": 1, "materials": {"m": {"texture": "../evil.png"}}}))
            z.writestr("model.obj", CUBE)
        with self.assertRaises(cu.CustomModelError):
            cu.read_package(bad)                                    # a texture path that escapes the package
        with self.assertRaises(cu.CustomModelError):
            cu.read_package(self.dir / "missing.dcactor")


@real
class EndToEnd(unittest.TestCase):
    """Real grunt -> .dcactor -> library -> appended build files, on temporary copies."""

    @classmethod
    def setUpClass(cls):
        from tools.mapeditor import catalog as K
        cls.catalog = K.Catalog.open(ROOT)

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.dir = Path(self.tmp.name)
        self.root = self.dir / "a10"
        (self.root / "campaign").mkdir(parents=True)
        for f in FILES:
            shutil.copy(ASSETS / f, self.root / f)
        shutil.copy(ASSETS / "campaign/inventory.json", self.root / "campaign/inventory.json")
        self.grunt = next(t for t, i in self.catalog.models.items() if i.name == "characters\\grunt\\grunt")
        self.retail = len(cu.read_tagindex((ASSETS / "tagindex.bin").read_bytes()))

    def package(self, **settings):
        from tools.mapeditor import actors as AC
        return AC.export_package(self.catalog, self.grunt, self.dir / "grunt.dcactor", settings, "my grunt")

    def test_export_contents(self):
        pkg = cu.read_package(self.package(representation="card", cull_distance=20.0))
        meta = pkg["meta"]
        self.assertEqual((meta["name"], meta["donor"], meta["settings"]), ("my_grunt", "characters\\grunt\\grunt",
                                                                            {"representation": "card", "cull_distance": 20.0}))
        self.assertIn("model.mtl", pkg["files"])
        groups = cu.parse_obj_materials(pkg["obj"])
        self.assertEqual(set(groups), set(meta["materials"]))
        self.assertTrue(any(m["texture"] for m in meta["materials"].values()))

    def test_import_appends_everything_and_is_idempotent(self):
        library = cu.Library(self.dir / "lib")
        record = cu.import_package(self.package(variant=3), library, self.root, name="Brute!")
        self.assertEqual((record["name"], record["tag"], record["settings"]), ("Brute", self.retail, {"variant": 3}))
        self.assertEqual(record["model_name"], "characters\\custom\\Brute")
        before = {f: (self.root / f).read_bytes() for f in FILES}
        report = cu.apply(self.root, library)
        self.assertEqual(report["tags"], {"Brute": self.retail})
        first = {f: (self.root / f).read_bytes() for f in FILES}
        cu.apply(self.root, library)
        self.assertEqual(first, {f: (self.root / f).read_bytes() for f in FILES})            # idempotent
        # retail entries survive byte for byte
        old_models, new_models = dict(cu.read_models(before["models.pak"])), dict(cu.read_models(first["models.pak"]))
        self.assertEqual({t: b for t, b in new_models.items() if t != record["tag"]}, old_models)
        self.assertEqual(dict(cu.read_anims(before["anims.pak"])).items() <= dict(cu.read_anims(first["anims.pak"])).items(), True)
        # the model: parses, has the donor's nodes, skinned, textured through the new bitmap tags
        from tools.mapeditor import formats as F
        d = F.parse_dcmd_blob(new_models[record["tag"]])
        donor = F.parse_dcmd_blob(old_models[self.grunt])
        self.assertEqual(len(d.nodes), len(donor.nodes))
        self.assertTrue(len(d.verts) > 100 and int(d.verts["n0"].max()) < len(d.nodes))
        bitmaps = {r[0] for r in cu.read_bitmaps(first["bitmaps.pak"])}
        self.assertTrue(set(record["bitmap_tags"].values()) <= bitmaps)
        # rig, names, json
        anims = dict(cu.read_anims(first["anims.pak"]))
        self.assertEqual(anims[record["tag"]], anims[self.grunt])
        names = cu.read_tagindex(first["tagindex.bin"])
        self.assertEqual(len(names), self.retail + 1 + len(record["bitmap_tags"]))
        self.assertEqual(names[record["tag"]][:2], (b"edom", "characters\\custom\\Brute"))
        self.assertTrue(all(c == b"mtib" for c, _, _ in names[record["tag"] + 1:]))
        info = {m["tag"]: m for m in json.loads((self.root / "models.json").read_text())}
        self.assertEqual((info[record["tag"]]["name"], info[record["tag"]]["donor"]), ("characters\\custom\\Brute", self.grunt))
        # removing the actor and applying again restores the retail files exactly (its tags stay burnt as unused rows)
        library.remove(record["id"])
        cu.apply(self.root, library)
        self.assertEqual(dict(cu.read_models((self.root / "models.pak").read_bytes())), old_models)
        self.assertEqual(dict(cu.read_anims((self.root / "anims.pak").read_bytes())), dict(cu.read_anims(before["anims.pak"])))
        rows = cu.read_tagindex((self.root / "tagindex.bin").read_bytes())
        self.assertEqual(len(rows), self.retail)                   # an empty library leaves exactly the retail rows

    def test_second_actor_gets_new_tags_and_a_bad_donor_is_refused(self):
        library = cu.Library(self.dir / "lib")
        a = cu.import_package(self.package(), library, self.root, name="one")
        b = cu.import_package(self.package(), library, self.root, name="one")                 # same name: made unique
        self.assertEqual((b["name"], b["tag"] > a["tag"] + len(a["bitmap_tags"])), ("one_2", True))
        with self.assertRaises(cu.CustomModelError):
            cu.import_package(self.package(), library, self.root, donor=a["tag"])              # an imported model is no donor
        with self.assertRaises(cu.CustomModelError):
            cu.import_package(self.package(), library, self.root, donor="characters\\nobody\\nobody")


if __name__ == "__main__":
    unittest.main()
