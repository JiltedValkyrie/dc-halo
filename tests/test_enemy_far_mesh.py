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
        checked = 0
        for name in ("a10", "a30", "c10", "c40"):
            path = ROOT / "assets_build" / name / "models.pak"
            if not path.exists():
                continue
            m = ht.load_map(name)
            data = path.read_bytes()
            rows = {t: data[o:o+n] for t, o, n in
                    (struct.unpack_from("<III", data, 8+12*i) for i in range(struct.unpack_from("<I", data, 4)[0]))}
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
                        for part in source.node["geometries"][valid[0]]["parts"]:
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
                        self.assertEqual(stored_vertices,vertices,(name,source.path,region["name"],perm["name"]))
                        self.assertEqual(actual, expected, (name,source.path,region["name"],perm["name"]))
                        checked += 1
        self.assertGreater(checked, 0)
