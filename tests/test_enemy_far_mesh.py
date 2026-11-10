"""Stored biped far meshes must retain the lowest authored geometry, not a decimation."""
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import convert_models as cm
import halotags as ht


class EnemyFarMeshTests(unittest.TestCase):
    def test_source_triangle_counts(self):
        maps = [name for name in ("a10", "a30", "c10", "c40")
                if (ROOT / "assets_build" / name / "models.pak").is_file()]
        if not maps:
            self.skipTest("no built campaign models.pak (a10, a30, c10, c40)")
        checked = 0
        for name in maps:
            path = ROOT / "assets_build" / name / "models.pak"
            m = ht.load_map(name)
            data = path.read_bytes()
            rows = {t: data[o:o+n] for t, o, n in
                    (struct.unpack_from("<III", data, 8+12*i) for i in range(struct.unpack_from("<I", data, 4)[0]))}
            cut = set()   # the hand cut characters (c7f8404): one whole blob per OBJECT DETAIL tier in models_b.pak, their far mesh is Halo's super low WITH its hand cut
            side = path.with_name("models_b.pak")
            if side.exists():
                blob_b = side.read_bytes()
                if blob_b[:4] == b"DCMT":
                    cut = {struct.unpack_from("<I", blob_b, 8 + 16 * i)[0] for i in range(struct.unpack_from("<I", blob_b, 4)[0])}
            tags = {t.node["model"].tag.index for t in m.find("bipd") if t.node["model"] and t.node["model"].tag.path not in cm.HERO_MODELS}
            for tag in tags:
                source, blob = m.tags[tag], rows[tag]
                offsets = struct.unpack_from("<9I", blob, 36)
                pi = 0
                for region in source.node["regions"]:
                    for perm in region["permutations"]:
                        valid = [perm[s] for s in cm.SLOT_NAMES if 0 <= perm[s] < len(source.node["geometries"])]
                        far = struct.unpack_from("<h", blob, offsets[2]+pi*48+34)[0]
                        pi += 1
                        if not valid:
                            self.assertEqual(far, -1)
                            continue
                        expected = vertices = 0
                        # CHARACTER_SLOT_LODS (55b9d15, her ruling: the Elite special): the far mesh is Halo's own far slot (low), whole, not the super low
                        geom = cm.slot_geometry(perm, source.node["geometries"], cm.CHARACTER_SLOT_LODS[source.path][1]) if source.path in cm.CHARACTER_SLOT_LODS else valid[0]
                        for part in source.node["geometries"][geom]["parts"]:
                            if not part["vertex count"] or not part["triangle count"]:
                                continue
                            v, triangles = cm.read_part(m,part)
                            vertices += len(v)
                            shader = part["shader index"]
                            shaders = source.node["shaders"]
                            double_weak = not (0 <= shader < len(shaders) and cm.shader_two_sided(shaders[shader]["shader"]))
                            expected += len(cm.orient(v,triangles,double_weak)[0])//3
                        first, count = struct.unpack_from("<HH", blob, offsets[5]+far*8)
                        actual = sum(struct.unpack_from("<I", blob, offsets[6]+part*40+16)[0]//3 for part in range(first,first+count))
                        stored_vertices = sum(struct.unpack_from("<I", blob, offsets[6]+part*40+8)[0] for part in range(first,first+count))
                        if tag in cut or source.path in cm.CHARACTER_FAR_CUTS:   # (CHARACTER_FAR_CUTS: the Jackal's far tier, #254, a hand cut kept in models.pak itself) not Halo's source geometry any more: the cut is Halo's super low reshaped by hand; never above the authored lowest PLUS her allowance
                            # (her ruling 2026-10-29, docs/archive/graphics/PROP_REDUCTIONS.md "Far arms of the Warthog crew"): the seated crew's far arms may gain up to 40 triangles (the plain marine's
                            # elbow loop and girth, +32 / +36 per arm part, a30 / a50 / c10); other cuts only ever shrink, so their allowance is the same bound and stays unused.
                            extra_tris, extra_verts = 40, 40
                            self.assertTrue(0 < stored_vertices <= vertices + extra_verts and 0 < actual <= expected + extra_tris, (name,source.path,region["name"],perm["name"],stored_vertices,vertices,actual,expected))
                            checked += 1
                            continue
                        self.assertEqual(stored_vertices,vertices,(name,source.path,region["name"],perm["name"]))
                        self.assertEqual(actual, expected, (name,source.path,region["name"],perm["name"]))
                        checked += 1
        self.assertGreater(checked, 0)
