"""convert_object_collision.py / collision_parts.py on synthetic coll tags: one bsp per valid-region node, objcoll.pak layout."""
import io
import struct
import sys
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import collision_parts as cparts  # noqa: E402
import convert_object_collision as coc  # noqa: E402

NONE = 0xFFFFFFFF


class Bsp(dict):
    """A coll bsp node as halotags gives it: fields by key, struct offset as .off."""
    def __init__(self, off, points):
        super().__init__(vertices=[{"point": p} for p in points])
        self.off = off


def bsp_struct(base, node_count):
    """A collision bsp at `base` with node_count bsp3d nodes (all solid leaves) on one plane, no surfaces."""
    head = bytearray(96)
    nodes_at, planes_at = base + 96, base + 96 + 12 * node_count
    struct.pack_into("<III", head, 0, node_count, nodes_at, 0)
    struct.pack_into("<III", head, 12, 1, planes_at, 0)
    nodes = b"".join(struct.pack("<III", 0, 0xFFFFFFFF, 0x80000000) for _ in range(node_count))
    return bytes(head) + nodes + struct.pack("<4f", 0.0, 0.0, 1.0, 0.0)


def coll_tag(specs):
    """specs: per node (region, [bsp3d node count per bsp]) -> (raw blob, coll nodes)."""
    raw, nodes = b"", []
    for region, bsps in specs:
        items = []
        for count in bsps:
            items.append(Bsp(len(raw), [(0.0, 0.0, 0.0), (1.0, 2.0, 3.0)]))
            raw += bsp_struct(len(raw), count)
        nodes.append({"region": region, "bsps": items})
    return raw, nodes


def dcmd(node_translations):
    """A DCMD with just its node table: parent chain 0 <- 1 <- 2 ..., identity rotations."""
    blob = bytearray(40)
    struct.pack_into("<H", blob, 4, len(node_translations))
    struct.pack_into("<I", blob, 36, 40)
    for n, t in enumerate(node_translations):
        blob += struct.pack("<4h7f", n - 1, 0, 0, 0, *t, 0.0, 0.0, 0.0, 1.0) + bytes(8)   # 44 B node records
    return bytes(blob)


class Node(dict):
    pass


class Dep:
    def __init__(self, tag):
        self.id = tag


class Tag:
    def __init__(self, path):
        self.path = path


class FakePack:
    """Just what collect() reads of convert_campaign.Pack."""
    def __init__(self, objects, colls):
        self.tags, self.nodes, self.entries, data = {}, {}, {}, b""
        for tag, (path, model, coll) in objects.items():
            self.tags[tag] = Tag(path)
            self.nodes[tag] = Node({"model": Dep(model) if model != NONE else None,
                                    "collision model": Dep(coll) if coll != NONE else None})
        for tag, (path, raw, nodes) in colls.items():
            self.tags[tag] = Tag(path)
            self.nodes[tag] = {"nodes": nodes}
            self.entries[tag] = (len(data), len(raw))
            data += raw
        self.stream = io.BytesIO(data)

    def node(self, tag):
        return self.nodes[tag]

    def dep(self, node, key):
        value = node[key]
        return value.id if value else NONE


class NodePartsTests(unittest.TestCase):
    def test_one_bsp_per_valid_node(self):
        raw, nodes = coll_tag([(0, [2, 3, 4]),   # three permutations: bsps[0] only
                               (-1, [2]),        # region NONE: never tested
                               (1, []),          # no bsp
                               (8, [2]),         # region past MAXIMUM_REGIONS_PER_OBJECT
                               (0, [0]),         # empty bsp3d: skipped
                               (2, [1])])
        world = cparts.node_world(dcmd([(0, 0, 0)] * 6))
        parts = cparts.node_parts(raw, nodes, world)
        self.assertEqual([p[0] for p in parts], [0, 5])
        self.assertEqual(struct.unpack_from("<4sIII", parts[0][2]), (b"DCCB", 3, 2, 1))   # bsps[0] has 2 bsp3d nodes
        self.assertEqual(struct.unpack_from("<I", parts[1][2], 8)[0], 1)

    def test_node_count_is_min_of_coll_and_model(self):
        raw, nodes = coll_tag([(0, [1]), (0, [1]), (0, [1])])
        parts = cparts.node_parts(raw, nodes, cparts.node_world(dcmd([(0, 0, 0)] * 2)))
        self.assertEqual([p[0] for p in parts], [0, 1])

    def test_to_node_and_model_space_points(self):
        raw, nodes = coll_tag([(0, [1]), (0, [1])])
        world = cparts.node_world(dcmd([(10, 0, 0), (0, 5, 0)]))   # node 1 at (10, 5, 0) in model space
        parts = cparts.node_parts(raw, nodes, world)
        to_node = parts[1][1]
        self.assertEqual(cparts.apply(to_node, [10.0, 5.0, 0.0]), [0.0, 0.0, 0.0])
        self.assertEqual(parts[1][3][1], [11.0, 7.0, 3.0])


class PakTests(unittest.TestCase):
    def test_layout(self):
        blob_a, blob_b = b"DCCB" + b"\1" * 20, b"DCCB" + b"\2" * 40
        eye = [[1.0, 0.0, 0.0, 0.0], [0.0, 1.0, 0.0, 0.0], [0.0, 0.0, 1.0, 0.0]]
        moved = [[1.0, 0.0, 0.0, -2.0], [0.0, 1.0, 0.0, 0.0], [0.0, 0.0, 1.0, 0.0]]
        data = coc.build_pak([(70, [(eye, blob_b)], [0, 0, 0], [1, 1, 1]),
                              (9, [(eye, blob_a), (moved, blob_b)], [-1, -2, -3], [4, 5, 6]),
                              (50, [], None, None)])   # no part: left out
        self.assertEqual(struct.unpack_from("<4s3I", data), (b"DCOC", 2, 2, 0))
        self.assertEqual(struct.unpack_from("<3I6f", data, 16), (9, 0, 2, -1, -2, -3, 4, 5, 6))
        self.assertEqual(struct.unpack_from("<3I", data, 16 + 36), (70, 2, 1))
        parts_at = 16 + 2 * 36
        offsets = [struct.unpack_from("<12f2I", data, parts_at + i * 56)[12:] for i in range(3)]
        first = (parts_at + 3 * 56 + 15) & ~15
        self.assertEqual(offsets[0], (first, len(blob_a)))
        self.assertEqual(offsets[1], (first + 32, len(blob_b)))   # blob_a (24 B) padded to 32
        self.assertTrue(all(o % 16 == 0 for o, _ in offsets))
        self.assertEqual(struct.unpack_from("<12f", data, parts_at + 56)[3], -2.0)
        back = coc.read_pak(data)
        self.assertEqual([r[0] for r in back], [9, 70])
        self.assertEqual(back[0][3][0][1], blob_a)
        self.assertEqual(back[0][3][1][1], blob_b)
        self.assertEqual(back[1][3][0][1], blob_b)

    def test_empty(self):
        self.assertEqual(coc.build_pak([]), struct.pack("<4s3I", b"DCOC", 2, 0, 0))

    def test_scripted_table(self):
        eye = [[1.0, 0.0, 0.0, 0.0], [0.0, 1.0, 0.0, 0.0], [0.0, 0.0, 1.0, 0.0]]
        blob = b"DCCB" + b"\1" * 28
        data = coc.build_pak([(9, [(eye, blob)], [0, 0, 0], [1, 1, 1])],
                             [(9, (5.0, 6.0, 7.0)), (50, (1.0, 1.0, 1.0)), (9, (1.0, 2.0, 3.0))])   # 50: no collision, dropped
        self.assertEqual(struct.unpack_from("<4s3I", data), (b"DCOC", 2, 1, 2))
        self.assertEqual(coc.read_scripted(data), [(9, (1.0, 2.0, 3.0)), (9, (5.0, 6.0, 7.0))])
        self.assertEqual(struct.unpack_from("<I3f", data, 16 + 36), (9, 1.0, 2.0, 3.0))
        offset = struct.unpack_from("<12f2I", data, 16 + 36 + 32)[12]   # the part table follows the script table
        self.assertEqual(offset % 16, 0)
        self.assertEqual(coc.read_pak(data)[0][3][0][1], blob)


class CollectTests(unittest.TestCase):
    def test_palettes_census_and_bounds(self):
        raw, nodes = coll_tag([(0, [1, 1]), (-1, [])])
        pack = FakePack({1: ("scenery\\rocks\\boulder", 100, 200), 2: ("scenery\\shrubs\\shrub", 101, NONE),
                         3: ("levels\\b30\\holo control", 102, 200), 4: ("scenery\\other boulder", 100, 201),
                         5: ("light\\lamp", 103, 200)},
                        {200: ("boulder coll", raw, nodes), 201: ("other coll", raw, nodes)})
        scenario = {"scenery palette": [{"name": Dep(1)}, {"name": Dep(2)}, {"name": Dep(4)}, {"name": None}],
                    "scenery": [{"type": 0}, {"type": 0}, {"type": 1}, {"type": 2}],
                    "control palette": [{"name": Dep(3)}], "controls": [{"type": 0}],
                    "light fixture palette": [{"name": Dep(5)}], "light fixtures": []}
        blobs = {m: dcmd([(1.0, 0, 0), (0, 0, 0)]) for m in (100, 101, 102)}   # 103 missing from models.pak
        models, census = coc.collect(pack, scenario, blobs, NONE)
        by_tag = {m[0]: m for m in models}
        self.assertEqual(sorted(by_tag), [100, 102])
        self.assertEqual(len(by_tag[100][1]), 1)
        self.assertEqual((by_tag[100][2], by_tag[100][3]), ([1.0, 0.0, 0.0], [2.0, 2.0, 3.0]))
        rows = {r["object"]: r for r in census}
        self.assertEqual(rows["scenery\\rocks\\boulder"]["placed"], 2)
        self.assertEqual(rows["scenery\\rocks\\boulder"]["multi_bsp_nodes"], 1)
        self.assertIsNone(rows["scenery\\shrubs\\shrub"]["coll"])
        self.assertIn("shared", rows["scenery\\other boulder"]["note"])
        self.assertIn("models.pak", rows["light\\lamp"]["note"])
        self.assertEqual(rows["levels\\b30\\holo control"]["kind"], "control")

    def test_scripted_placements(self):
        """'not placed' bit 0 (OpenCE _scenario_object_placement_not_automatic_bit) -> (model, pos); other rows ignored."""
        pack = FakePack({1: ("scenery\\door blast collision", 100, 200), 3: ("control", 102, 200)}, {})
        scenario = {"scenery palette": [{"name": Dep(1)}, {"name": None}],
                    "scenery": [{"type": 0, "not placed": 1, "position": (1.0, 2.0, 3.0)},
                                {"type": 0, "not placed": 0, "position": (4.0, 5.0, 6.0)},
                                {"type": 0, "position": (7.0, 8.0, 9.0)},                     # field absent: automatic
                                {"type": 1, "not placed": 1, "position": (0.0, 0.0, 0.0)},   # palette entry without object
                                {"type": 5, "not placed": 1, "position": (0.0, 0.0, 0.0)}],  # bad palette index
                    "control palette": [{"name": Dep(3)}],
                    "controls": [{"type": 0, "not placed": 3, "position": (-1.0, 0.0, 2.5)}],
                    "light fixture palette": [], "light fixtures": []}
        self.assertEqual(coc.scripted_placements(pack, scenario, NONE), [(100, (1.0, 2.0, 3.0)), (102, (-1.0, 0.0, 2.5))])


if __name__ == "__main__":
    unittest.main()
