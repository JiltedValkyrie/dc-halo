"""SUPER XFAR of the retail characters (#265; Halo: DCE DEPARTURE, SH4 vertex cost): tools/assets/sxfar_chars.py builds one hand made body of at most 110 triangles, skinned to the
model's own bones, from import/3d/sxfar/<name>/<name>_sxfar.obj + .skin.json, into the map's models_x.pak.

The files are pinned (triangles, vertices equal the skin rows, node names unique); the builder runs on a FAKE model (a hand made base blob and tag, no game data) so the by-name node
mapping, the refusals (a node name the model lacks, a material without a shader, too many triangles) and the blob layout are proven without a map; the rows per map are checked against
a built assets_build/<map> when there is one."""
import json
import struct
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT))
import convert_models as cm  # noqa: E402
import sxfar_chars as sx  # noqa: E402

BS = chr(92)
NAMES = ("grunt", "sentinel", "elite", "marine", "jackal")
TRIS = {"grunt": 90, "sentinel": 80, "elite": 106, "marine": 88, "jackal": 106}   # faces of Cortana's OBJs (the build may add a few doubled faces: orient)


def faces_of(path):
    return sum(1 for line in path.read_text(encoding="utf-8").splitlines() if line.startswith("f "))


def verts_of(path):
    return sum(1 for line in path.read_text(encoding="utf-8").splitlines() if line.startswith("v "))


class Files(unittest.TestCase):
    def test_every_character_has_its_three_files_in_the_repository(self):
        for name in NAMES:
            d = sx.SXFAR_ROOT / name
            for ext in ("obj", "mtl", "skin.json"):
                self.assertTrue((d / f"{name}_sxfar.{ext}").exists(), f"{name}_sxfar.{ext}")
            self.assertEqual(sx.wanted(f"characters{BS}{name}{BS}{name}"), name)

    def test_triangles_and_skin_rows_pinned(self):
        for name in NAMES:
            obj, skin = sx.files(name)
            self.assertEqual(faces_of(obj), TRIS[name], name)
            self.assertLessEqual(faces_of(obj), sx.SXFAR_MAX_TRIS)
            doc = json.loads(skin.read_text(encoding="utf-8"))
            self.assertEqual(len(doc["vertices"]), verts_of(obj), name)           # one row per OBJ vertex
            self.assertEqual(len(set(doc["nodes"])), len(doc["nodes"]), name)      # a node name once
            w = np.array(doc["vertices"])[:, 5]
            self.assertTrue(((w > 0) & (w <= 1)).all(), name)

    def test_the_sentinel_has_one_material_and_the_jackal_shield_sits_on_its_frame(self):
        """Cortana's fixes of 2026-11-13: the unused sentinel_shield entry is out of the sentinel's mtl (one part), and every vertex of the Jackal's shield disc is on `frame shield`
        at weight 1.0 (three of them were on wrong bones)."""
        mtl = sx.files("sentinel")[0].with_suffix(".mtl").read_text(encoding="utf-8")
        self.assertEqual([line.split()[1] for line in mtl.splitlines() if line.startswith("newmtl ")], ["sentinel_metal"])
        obj, skin = sx.files("jackal")
        doc = json.loads(skin.read_text(encoding="utf-8"))
        shield = doc["nodes"].index("frame shield")
        used, mat = set(), None
        for line in obj.read_text(encoding="utf-8").splitlines():
            if line.startswith("usemtl "):
                mat = line.split()[1]
            elif line.startswith("f ") and mat == "jackal_shield":
                used.update(int(w.split("/")[0]) - 1 for w in line.split()[1:])
        self.assertGreaterEqual(len(used), 3)
        for i in sorted(used):
            row = doc["vertices"][i]
            self.assertEqual((int(row[3]), int(row[4]), row[5]), (shield, shield, 1.0), f"jackal shield vertex {i}")

    def test_no_local_path_in_the_files(self):
        for name in NAMES:
            for p in sx.files(name) + (sx.files(name)[0].with_suffix(".mtl"),):
                text = p.read_text(encoding="utf-8")
                self.assertNotIn(":" + chr(92), text, p.name)
                self.assertNotIn("Users", text, p.name)

    def test_the_model_table_names_the_five_retail_characters(self):
        self.assertEqual(set(sx.SXFAR_MODELS.values()), set(NAMES))
        self.assertEqual(sx.SXFAR_MAX_TRIS, 110)


def fake_model(name, shuffle=False, drop_node=None, shader_names=None):
    """A model with the skin's own node names (shuffled order: the build maps BY NAME) and one shader per OBJ material; its base blob holds only what build() borrows."""
    skin = json.loads(sx.files(name)[1].read_text(encoding="utf-8"))
    node_names = list(skin["nodes"])
    if shuffle:
        node_names = node_names[::-1]
    if drop_node is not None:
        node_names = [n for n in node_names if n != drop_node]
    mats = []
    for line in sx.files(name)[0].with_suffix(".mtl").read_text(encoding="utf-8").splitlines():
        if line.startswith("newmtl "):
            mats.append(line.split(None, 1)[1].strip())
    shaders = shader_names if shader_names is not None else [m.replace("_", " ") for m in mats]
    nodes = b"".join(struct.pack("<hhhh3f4ff4x", -1, -1, -1, 0, 0, 0, 0, 0, 0, 0, 1, 0) for _ in node_names)
    recs = b"".join(struct.pack("<IHHII", 100 + i, 0, 0, 200 + i, 0) for i in range(len(shaders)))
    off_nodes, off_shaders = 96, (96 + len(nodes) + 31) & ~31
    head = bytearray(b"DCMD" + struct.pack("<8H2I2f9I", len(node_names), 0, 1, 1, len(shaders), 1, 1, 2, 0, 0, 4.0, 4.0, off_nodes, 0, 0, 0, off_shaders, 0, 0, 0, 0))
    blob = bytearray(head) + b"\0" * (off_shaders - len(head)) + recs
    blob[96:96 + len(nodes)] = nodes
    tag = SimpleNamespace(path=f"characters{BS}{name}{BS}{name}", node={
        "nodes": [{"name": n} for n in node_names],
        "shaders": [{"shader": SimpleNamespace(path=f"characters{BS}{name}{BS}shaders{BS}{s}")} for s in shaders]})
    return tag, bytes(blob), node_names


def parse(blob):
    nodes, markers, regions, perms, shaders, geoms, parts, version = struct.unpack_from("<8H", blob, 4)
    vcount, icount = struct.unpack_from("<2I", blob, 20)
    offs = struct.unpack_from("<9I", blob, 36)
    verts = np.frombuffer(blob, cm.VOUT, vcount, offs[7])
    return dict(nodes=nodes, markers=markers, regions=regions, perms=perms, shaders=shaders, geoms=geoms, parts=parts, version=version, vcount=vcount, icount=icount, verts=verts,
                geom=struct.unpack_from("<HH", blob, offs[5]))


class Builder(unittest.TestCase):
    def test_an_ordinary_one_geometry_blob_under_110_triangles(self):
        for name in NAMES:
            tag, base, _ = fake_model(name)
            blob, stats = sx.build(cm, tag, base, name)
            d = parse(blob)
            self.assertEqual(blob[:4], b"DCMD")
            self.assertEqual((d["regions"], d["perms"], d["geoms"], d["markers"], d["version"]), (1, 1, 1, 0, 1), name)
            self.assertEqual(d["nodes"], len(tag.node["nodes"]), name)                # the node count equals the model's
            self.assertLessEqual(d["icount"] // 3, sx.SXFAR_MAX_TRIS, name)
            self.assertEqual(d["geom"], (0, d["parts"]), name)                        # one geometry holds every part
            self.assertEqual(stats["triangles"], d["icount"] // 3)
            self.assertGreaterEqual(d["icount"] // 3, TRIS[name], name)

    def test_nodes_are_mapped_by_name_not_by_position(self):
        name = "elite"
        tag_a, base_a, names_a = fake_model(name)
        tag_b, base_b, names_b = fake_model(name, shuffle=True)
        va = parse(sx.build(cm, tag_a, base_a, name)[0])["verts"]
        vb = parse(sx.build(cm, tag_b, base_b, name)[0])["verts"]
        for k in ("n0", "n1"):
            self.assertEqual([names_a[i] for i in va[k]], [names_b[i] for i in vb[k]])   # the same bones, whatever their order in the model
        self.assertNotEqual(list(va["n0"]), list(vb["n0"]))
        self.assertTrue((va["w"] > 0).all() and (va["w"] <= 32767).all())

    def test_a_missing_node_name_refuses(self):
        gone = json.loads(sx.files("grunt")[1].read_text(encoding="utf-8"))["nodes"][3]
        tag, base, _ = fake_model("grunt", drop_node=gone)
        with self.assertRaises(sx.SxfarError) as ctx:
            sx.build(cm, tag, base, "grunt")
        self.assertIn(gone, str(ctx.exception))

    def test_a_material_without_a_shader_refuses(self):
        tag, base, _ = fake_model("grunt", shader_names=["grunt torso", "grunt arms and legs"])   # no head and back
        with self.assertRaises(sx.SxfarError) as ctx:
            sx.build(cm, tag, base, "grunt")
        self.assertIn("grunt_head_and_back", str(ctx.exception))

    def test_more_than_110_triangles_refuses(self):
        tag, base, _ = fake_model("elite")
        old = sx.SXFAR_MAX_TRIS
        try:
            sx.SXFAR_MAX_TRIS = 100
            with self.assertRaises(sx.SxfarError):
                sx.build(cm, tag, base, "elite")
        finally:
            sx.SXFAR_MAX_TRIS = old

    def test_the_shader_records_are_the_models_own(self):
        tag, base, _ = fake_model("jackal")
        blob = sx.build(cm, tag, base, "jackal")[0]
        offs = struct.unpack_from("<9I", blob, 36)
        n = struct.unpack_from("<H", blob, 12)[0]
        tags = [struct.unpack_from("<IHHII", blob, offs[4] + 16 * i)[0] for i in range(n)]
        self.assertTrue(all(100 <= t < 100 + 7 for t in tags), tags)      # records copied from the base blob's shader table, renumbered


class SkinReader(unittest.TestCase):
    def test_a_bad_row_is_refused(self):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "x.skin.json"
            p.write_text(json.dumps({"nodes": ["a", "b"], "vertices": [[0, 0, 0, 0, 5, 1.0]]}), encoding="utf-8")
            with self.assertRaises(sx.SxfarError):
                sx.read_skin(p, ["a", "b"])                                   # node1 5 is outside the skin's node list
            p.write_text(json.dumps({"nodes": ["a", "b"], "vertices": [[0, 0, 0, 0, 1, 0.0]]}), encoding="utf-8")
            with self.assertRaises(sx.SxfarError):
                sx.read_skin(p, ["a", "b"])                                   # weight 0
            p.write_text(json.dumps({"nodes": ["a", "z"], "vertices": [[0, 0, 0, 0, 1, 1.0]]}), encoding="utf-8")
            with self.assertRaises(sx.SxfarError):
                sx.read_skin(p, ["a", "b"])                                   # 'z' is not a node of the model


class Wiring(unittest.TestCase):
    def test_convert_models_writes_the_row_into_models_x(self):
        text = (ROOT / "tools" / "assets" / "convert_models.py").read_text(encoding="utf-8")
        self.assertIn("import sxfar_chars as sxc", text)
        self.assertIn("sx_blob, sx_stats = sxc.build(sys.modules[__name__], t, blob, sxfar_name)", text)
        self.assertIn("xfar_rows.append((t.index, sx_blob, zlib.crc32(blob)))", text)
        self.assertIn('"--no-sxfar" not in argv', text)

    def test_rows_per_map_that_has_the_character(self):
        seen = 0
        for models_json in sorted((ROOT / "assets_build").glob("*/models.json")):
            out = models_json.parent
            if not (out / cm.XFAR_PAK).exists():
                continue
            rows = {r[0]: r for r in cm.read_tier_pak((out / cm.XFAR_PAK).read_bytes())}
            infos = json.loads(models_json.read_text(encoding="utf-8"))
            for info in infos:
                if sx.wanted(info.get("name", "")):
                    seen += 1
                    self.assertIn(info["tag"], rows, f"{out.name}: {info['name']} has no models_x.pak row")
                    self.assertLessEqual(info["sxfar"]["triangles"], sx.SXFAR_MAX_TRIS)
                    self.assertEqual(info["sxfar"]["nodes"], info["nodes"])      # the node count equals the model's
        if not seen:
            raise unittest.SkipTest("no built assets_build map with these characters")


if __name__ == "__main__":
    unittest.main()
