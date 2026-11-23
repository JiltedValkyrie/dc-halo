"""M4 player death: the Chief's third-person body (tools/assets/player_body.py) is in every map's paks, checked and counted.

Synthetic pak fixtures first (no retail assets), then the built a10 / Alpha map paks and the retail tags themselves."""
import inspect
import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import build_map  # noqa: E402
build_a10 = build_map   # a10's campaign_dependencies (until 2026-10-27 build_a10.py)
import player_body as pb  # noqa: E402

BODY = pb.BODY
MODEL, GRAPH, BIPD, CINE_GRAPH, BITMAP = 3, 5, 6, 7, 9   # tag indices of the synthetic tagindex
NODES = 4


from tests import xiso_config   # HALO_XISO: a named skip on each class; the module imports without the disc
XISO = xiso_config.present()
def pak(magic, entries):
    offset = 8 + len(entries) * 12
    table, payload = [], []
    for key, data in entries:
        table.append(struct.pack("<III", key, offset, len(data)))
        payload.append(data)
        offset += len(data)
    return magic + struct.pack("<I", len(entries)) + b"".join(table + payload)


def tagindex(names):
    """names: [(class, path)] in tag index order"""
    strings, rows = bytearray(), []
    for cls, path in names:
        rows.append(struct.pack("<4sII", cls[::-1].encode(), 8 + 12 * len(names) + len(strings), 1))
        strings.extend(path.encode() + b"\0")
    return b"DCTI" + struct.pack("<I", len(names)) + b"".join(rows) + bytes(strings)


def dcmd(nodes=NODES, bitmaps=(BITMAP,)):
    b = bytearray(96)
    b[:4] = b"DCMD"
    struct.pack_into("<HHHHHHHH", b, 4, nodes, 0, 1, 1, len(bitmaps), 1, 1, 2)
    struct.pack_into("<9I", b, 36, 96, 96, 96, 96, 96, 96, 96, 96, 96)
    for bm in bitmaps:
        b += struct.pack("<IHHII", 11, 0, 0, bm, 0)
    return bytes(b)


def dcn2(parents=(-1, 0, 1, 1), clips=((10, -1), (6, -1), (4, 1))):
    """clips: (data bytes, next); the data is zeros after the 48 byte records"""
    nodes = len(parents)
    head = bytearray(b"DCN2" + struct.pack("<HH", nodes, len(clips)))
    head += bytes(64 - len(head)) + struct.pack(f"<{nodes}h", *parents)
    head += bytes(-len(head) % 4)
    table = len(head)
    offset = table + 48 * len(clips)
    rows, data = bytearray(), bytearray()
    for i, (size, nxt) in enumerate(clips):
        rows += struct.pack("<32sHHhHI4x", f"c{i}".encode(), 5, 0, nxt, 0, offset + len(data))
        data += bytes(size)
    return bytes(head + rows + data)


def dcda(clips=3, kill=1, landing=2, airborne=0, variants=(BIPD,), chain=None):
    table = [-1] * pb.DAMAGE_TABLE
    table[pb.S_KILL_FRONT_GUT] = kill
    table_off = 32
    clips_off = table_off + 2 * pb.DAMAGE_TABLE
    variants_off = clips_off + 16 * clips
    rows = b"".join(struct.pack("<fhhBBHI", 1.0, (chain or {}).get(i, -1), i, 0, 1, 0, 0) for i in range(clips))
    var = b"".join(struct.pack("<IfffHHI", tag, 0, 0, 0, 9, 0, 0) for tag in variants)
    head = struct.pack("<4sHHhhHHIIII", b"DCDA", pb.DAMAGE_TABLE, clips, airborne, landing, len(variants), 1, table_off, clips_off,
                       variants_off, variants_off + len(var))
    return head + struct.pack(f"<{pb.DAMAGE_TABLE}h", *table) + rows + var


def dcar(antr=GRAPH, mapping=(0, 1, 2, 3)):
    return struct.pack("<4sIHH", b"DCAR", antr, len(mapping), 0) + bytes(mapping)


def bitmaps(tags=(BITMAP,)):
    rows = [struct.pack("<IIIHHHBBBBH8x", t, 0, 700, 128, 128, 128, 1, 7, 8, 0, 0) for t in tags]
    return b"DCBM" + struct.pack("<I", len(rows)) + b"".join(rows)


def write_map(root, **overrides):
    """a synthetic map: the body model + graph + rows, the cinematic graph for the DCAR; overrides replace/remove a piece (None)"""
    names = [("scnr", "x")] * MODEL + [("mode", BODY)] + [("scnr", "x")] + [("antr", BODY)] + [("bipd", BODY), ("antr", "cine"), ("scnr", "x"),
                                                                                                 ("bitm", "cyborg")]
    pieces = {
        "model": dcmd(), "graph": dcn2(), "damage": dcda(), "stance": bytes(40), "map": dcar(GRAPH), "cine": dcn2(clips=()),
        "bitmaps": bitmaps(), "names": tagindex(names),
    }
    pieces.update(overrides)
    Path(root).mkdir(parents=True, exist_ok=True)
    (root / "tagindex.bin").write_bytes(pieces["names"])
    (root / "models.pak").write_bytes(pak(b"DCMP", [] if pieces["model"] is None else [(MODEL, pieces["model"])]))
    rows = [(pb.GRAPH_KEY | CINE_GRAPH, pieces["cine"])]
    for key, name in ((pb.GRAPH_KEY | GRAPH, "graph"), (pb.DAMAGE_KEY | GRAPH, "damage"), (pb.STANCE_KEY | GRAPH, "stance"), (MODEL, "map")):
        if pieces[name] is not None:
            rows.append((key, pieces[name]))
    (root / "anims.pak").write_bytes(pak(b"DCAP", rows))
    (root / "bitmaps.pak").write_bytes(pieces["bitmaps"])
    return root


@unittest.skipUnless(XISO, xiso_config.REASON)
class PackFormat(unittest.TestCase):
    def test_keys_and_table_index_match_the_baker(self):
        import convert_anims as ca
        self.assertEqual((pb.GRAPH_KEY, pb.DAMAGE_KEY, pb.STANCE_KEY), (ca.GRAPH_KEY, ca.DAMAGE_KEY, ca.STANCE_KEY))
        self.assertEqual(pb.DAMAGE_TABLE, ca.DAMAGE_TABLE)
        self.assertEqual(pb.S_KILL_FRONT_GUT, 88)   # s-kill is type 2, front 0, gut 0

    def test_player_graph_name_is_the_one_convert_bitmaps_tints(self):
        import convert_bitmaps as cbm
        import convert_anims as ca
        self.assertEqual(pb.BODY, cbm.TINT_BIPED)
        self.assertEqual((pb.BODY,), ca.PLAYER_BIPEDS)


@unittest.skipUnless(XISO, xiso_config.REASON)
class SyntheticBody(unittest.TestCase):
    def report(self, **overrides):
        with tempfile.TemporaryDirectory() as d:
            return pb.report("fix", write_map(Path(d), **overrides))

    def test_complete_body_reports_every_piece_and_no_problems(self):
        r = self.report()
        self.assertEqual(r["problems"], [])
        self.assertEqual((r["model_tag"], r["graph_tag"], r["bipd_tag"]), (MODEL, GRAPH, BIPD))
        self.assertEqual((r["graph_key"], r["damage_key"], r["stance_key"], r["map_key"]),
                         (0x80000000 | GRAPH, 0xA0000000 | GRAPH, 0xC0000000 | GRAPH, MODEL))
        self.assertEqual((r["model_nodes"], r["graph_nodes"], r["graph_anims"], r["unmapped_nodes"]), (NODES, NODES, 3, 0))
        self.assertEqual((r["kill_clip"], r["landing_dead"], r["airborne_dead"], r["damage_row_for_player"]), (1, 2, 0, True))
        self.assertEqual((r["texture_tags"], r["texture_bytes"]), ([BITMAP], 700))
        self.assertEqual(r["ram_bytes"], r["model_bytes"] + r["graph_bytes"] + r["damage_bytes"] + r["stance_bytes"] + r["map_bytes"])
        self.assertIn("player body", pb.line(r))

    def test_each_missing_piece_is_a_problem(self):
        for piece, text in (("model", "not in models.pak"), ("graph", "player graph key"), ("damage", "DCDA"), ("map", "body rig map"),
                            ("bitmaps", "base bitmap")):
            with self.subTest(piece):
                r = self.report(**{piece: bitmaps(()) if piece == "bitmaps" else None})
                self.assertTrue(any(text in p for p in r["problems"]), r["problems"])

    def test_missing_stance_row_is_allowed(self):
        self.assertEqual(self.report(stance=None)["problems"], [])

    def test_rig_map_over_the_cinematic_graph_is_the_a10_case_and_accepted_only_for_the_same_node_tree(self):
        same = self.report(map=dcar(CINE_GRAPH), cine=dcn2(clips=()))
        self.assertEqual(same["problems"], [])
        self.assertEqual(same["dcar_graph_tag"], CINE_GRAPH)   # the loader must NOT take the graph from here
        other = self.report(map=dcar(CINE_GRAPH), cine=dcn2(parents=(-1, 0, 0, 0), clips=()))
        self.assertTrue(any("node tree differs" in p for p in other["problems"]), other["problems"])

    def test_rig_map_shape_problems(self):
        self.assertTrue(any("rig map has 3 nodes" in p for p in self.report(map=dcar(mapping=(0, 1, 2)))["problems"]))
        self.assertTrue(any("no graph node" in p for p in self.report(map=dcar(mapping=(0, 1, 2, 255)))["problems"]))
        self.assertTrue(any("past the player graph" in p for p in self.report(map=dcar(mapping=(0, 1, 2, 9)))["problems"]))

    def test_damage_row_must_match_the_graph(self):
        r = self.report(damage=dcda(clips=5, kill=1))
        self.assertTrue(any("baked for 5 clips" in p for p in r["problems"]), r["problems"])
        r = self.report(damage=dcda(kill=-1, landing=-1))
        self.assertTrue(any("neither" in p for p in r["problems"]), r["problems"])
        self.assertEqual(self.report(damage=dcda(kill=-1, landing=2))["problems"], [])   # the stand seat clip is the fallback
        self.assertFalse(self.report(damage=dcda(variants=(99,)))["damage_row_for_player"])   # row 0 default still works

    def test_no_cyborg_in_the_tagindex_is_a_problem_not_a_crash(self):
        r = self.report(names=tagindex([("scnr", "x")]))
        self.assertTrue(any("no model / antr" in p for p in r["problems"]))

    def test_check_raises_and_enforces_the_budget(self):
        with tempfile.TemporaryDirectory() as d:
            root = write_map(Path(d))
            self.assertEqual(pb.check("fix", root)["problems"], [])
            write_map(root, graph=dcn2(clips=((pb.PLAYER_BODY_LIMIT, -1), (6, -1), (4, 1))))
            with self.assertRaisesRegex(ValueError, "camera-only"):
                pb.check("fix", root)
            write_map(root, model=None)
            with self.assertRaisesRegex(ValueError, "incomplete"):
                pb.check("fix", root)

    def test_lean_graph_keeps_the_clips_the_kill_table_and_stand_seat_can_play(self):
        graph = dcn2(clips=((1000, -1), (2000, 2), (300, -1), (4000, -1)))
        damage = dcda(clips=4, kill=1, landing=3, airborne=3, chain={1: 2})
        head = len(graph) - (1000 + 2000 + 300 + 4000)
        self.assertEqual(pb.lean_bytes(graph, damage), head + 2000 + 300 + 4000)   # clip 1, its chain (2) and the seat clip 3
        self.assertIsNone(pb.lean_bytes(graph, b"junk"))


@unittest.skipUnless(XISO, xiso_config.REASON)
class FloorAccounting(unittest.TestCase):
    """build_map.campaign_dependencies (a10): a graph no DCAR names (the player's, 1393 on a10) is counted in every area"""

    def fixture(self, directory, with_body=True):
        root = Path(directory)
        (root / "campaign").mkdir()
        (root / "bsp").mkdir()
        (root / "campaign/a10.dccp").write_bytes(bytes(64))
        (root / "campaign/runtime_audit.json").write_text('{"spawns": []}')
        names = [("scnr", "x")] * MODEL + [("mode", BODY)] + [("scnr", "x")] + [("antr", BODY)] + [("bipd", BODY), ("antr", "cine"),
                                                                                                    ("scnr", "x"), ("bitm", "cyborg")]
        if not with_body:
            names = [("mode", "characters\\cyborg\\fp\\fp")]
        write_map(root, names=tagindex(names), model=dcmd() if with_body else None)
        if not with_body:
            (root / "models.pak").write_bytes(pak(b"DCMP", [(0, bytes(100))]))
            (root / "anims.pak").write_bytes(pak(b"DCAP", [(0x80000032, bytes(500))]))
        (root / "weapons.json").write_text('{"weapons": []}')
        for name in ("a10a", "a10b", "a10c", "a10d", "a10e", "a10f", "a10g", "a10_space", "x10hangar"):
            (root / f"bsp/{name}.dcb").write_bytes(bytes(1000))
            (root / f"bsp/{name}.dcc").write_bytes(bytes(200))
            (root / f"bsp/{name}.pl").write_bytes(b"DCPL" + struct.pack("<I", 0))
        return root

    def test_every_area_counts_the_body_model_graph_and_rows(self):
        with tempfile.TemporaryDirectory() as d:
            root = self.fixture(d)
            report = build_a10.campaign_dependencies(root, root)
            body = report["player_body"]
            self.assertEqual(body["model_tag"], MODEL)
            sizes = {k: v[1] for k, v in pb.read_index(root / "anims.pak", b"DCAP")[0].items()}
            rows = sizes[pb.GRAPH_KEY | GRAPH] + sizes[pb.DAMAGE_KEY | GRAPH] + sizes[pb.STANCE_KEY | GRAPH]
            for name, area in report["areas"].items():
                with self.subTest(name):
                    self.assertEqual(area["animation_graphs"], 1)        # the graph; no DCAR is reachable (the model is not placed)
                    self.assertEqual(area["animation_bytes"], rows)
                    self.assertEqual(area["model_bytes"], len(dcmd()))
                    self.assertEqual(area["player_body_bytes"], len(dcmd()) + rows)

    def test_tagindex_without_the_cyborg_is_unchanged(self):
        with tempfile.TemporaryDirectory() as d:
            root = self.fixture(d, with_body=False)
            report = build_a10.campaign_dependencies(root, root)
            self.assertIsNone(report["player_body"])
            self.assertEqual(report["areas"]["a10a"]["player_body_bytes"], 0)

    def test_an_incomplete_body_fails_staging(self):
        with tempfile.TemporaryDirectory() as d:
            root = self.fixture(d)
            write_map(root, names=(root / "tagindex.bin").read_bytes(), damage=None)
            with self.assertRaisesRegex(ValueError, "player body is incomplete"):
                build_a10.campaign_dependencies(root, root)

    def test_graph_bytes_counts_the_rows_beside_each_graph(self):
        anims = {0x80000005: (0, 100), 0xA0000005: (0, 7), 0xC0000005: (0, 3), 0x20000005: (0, 1), 0xA0000009: (0, 50), 0x80000009: (0, 10)}
        self.assertEqual(build_a10.graph_bytes(anims, {0x80000005}), 111)
        self.assertEqual(build_a10.graph_bytes(anims, {0x80000005, 0x80000009}), 171)

    def test_build_map_prints_and_enforces_the_body_after_the_anims_step(self):
        source = inspect.getsource(build_map.build)
        self.assertIn("player_body.check(name)", source)


@unittest.skipUnless(XISO, xiso_config.REASON)
class BuiltMaps(unittest.TestCase):
    """the real converted paks: the body is in every map that has been built, whether or not anything places it"""
    MAPS = sorted(build_map.MAPS)

    def built(self):
        return [m for m in self.MAPS if all((ROOT / "assets_build" / m / f).exists() for f in ("tagindex.bin", "models.pak", "anims.pak", "bitmaps.pak"))]

    def test_every_built_map_has_the_model_graph_rig_map_and_texture(self):
        maps = self.built()
        if not maps:
            self.skipTest("no built maps")
        for m in maps:
            with self.subTest(m):
                r = pb.report(m)
                # a map whose anims.pak was baked before DCDA existed lacks only that row (build_map.py --only anims adds it)
                self.assertEqual([p for p in r["problems"] if "DCDA" not in p], [], r["problems"])
                self.assertEqual((r["model_bytes"], r["texture_bytes"]), (246234, 23894))   # cyborg diffuse at HIRES_TEXTURE_LIMIT (convert_bitmaps.py HIRES_BITMAPS); 56656 before the visor reflection, 57664 with its table, 97536 with the armor reflection and the visor's two tessellated alternatives (+1138 vertices, +2080 triangles, tests/test_env_reflect.py), 216900 with the Balanced + Fidelity hero tiers (tests/test_model_tier.py), 254350 as Halo's own low / super low / medium / high / super high geometries, each visor with its own tessellations (2026-10-21), 254362 with the cinematic LOD ladder (3 cutoffs in the tier head, model_tier_cinematic), 246234 with the hand cut super high (blender_cut_chief.py)
                if r["graph_bytes"] != 778168:   # the whole graph (a10, or a map not rebuilt since the lean body graph): anything else is the lean one of a BODY_TRIM_MAPS map
                    import convert_anims
                    self.assertIn(m, convert_anims.BODY_TRIM_MAPS)
                    self.assertTrue(150000 < r["graph_bytes"] < 600000, r["graph_bytes"])   # tests/test_body_graph_trim.py: the same clips the port plays, byte for byte
                self.assertLessEqual(r["ram_bytes"], pb.PLAYER_BODY_LIMIT)

    def test_the_hero512_entry_is_the_cutscenes_and_not_the_resident_body_texture(self):
        """454c026 adds a second pak entry of the Chief's base bitmap (data index 0xB0, 89,430 B, 512 px VQ, cutscenes at Balanced and up): player_body.report keeps it out of
        texture_bytes (the 23,894 B resident texture) and reports it apart; the index is convert_bitmaps.HERO512_DATA_INDEX."""
        for m in self.built():
            with self.subTest(m):
                r = pb.report(m)
                self.assertEqual(r["texture_bytes"], 23894)
                self.assertIn(r["hero512_bytes"], (0, 89430))   # a map built before 454c026 has no such entry
        self.assertEqual(pb.HERO512_DATA_INDEX, 0xB0)

    def test_a10_has_the_player_graph_that_no_dcar_names(self):
        if "a10" not in self.built():
            self.skipTest("a10 not built")
        r = pb.report("a10")
        self.assertEqual(r["problems"], [])
        self.assertEqual((r["model_tag"], r["graph_tag"], r["bipd_tag"]), (1386, 1393, 3103))
        self.assertEqual(r["dcar_graph_tag"], 1911)             # the cinematic graph: why the loader takes the graph by name, not from the DCAR
        self.assertNotEqual(r["dcar_graph_tag"], r["graph_tag"])
        self.assertEqual((r["kill_clip"], r["landing_dead"], r["airborne_dead"]), (44, 61, 60))   # s-kill front gut, stand landing-dead / airborne-dead (the lean a10 body graph renumbers, F116: were 102, 119, 118; the same clips by name)
        self.assertTrue(r["damage_row_for_player"])
        self.assertLess(r["graph_bytes"], 400_000)   # F116 (2026-11-01): the follow-up is done, a10's body graph is baked lean like the other maps (was 778,168 B)
        self.assertLessEqual(r["lean_bytes"], r["graph_bytes"])

    def test_a10_floor_counts_the_body_in_every_area(self):
        staged = ROOT / "assets_build/disc/a10"
        if not (staged / "anims.pak").exists() or not (ROOT / "assets_build/a10/weapons.json").exists():
            self.skipTest("a10 not staged")
        report = build_a10.campaign_dependencies(ROOT / "assets_build/a10", staged)
        body = report["player_body"]
        self.assertEqual(body["graph_tag"], 1393)
        anims = {k: v for k, v in pb.read_index(staged / "anims.pak", b"DCAP")[0].items()}
        for name, area in report["areas"].items():
            with self.subTest(name):
                self.assertGreaterEqual(area["player_body_bytes"], body["graph_bytes"] + body["damage_bytes"])   # the model may already be placed
                self.assertGreaterEqual(area["animation_bytes"], anims[0x80000000 | 1393][1])


@unittest.skipUnless(XISO, xiso_config.REASON)
class RetailTags(unittest.TestCase):
    """the facts the loader contract rests on, read from the retail tags: one name for the model, the antr and the bipd"""

    @classmethod
    def setUpClass(cls):
        try:
            import halotags as ht
            cls.ht, cls.map = ht, ht.load_map("a10")
        except Exception as exc:   # no game image configured
            raise unittest.SkipTest(f"map unavailable: {exc}")

    def test_model_antr_and_bipd_of_the_player_share_a_name_and_the_bipd_uses_that_graph(self):
        by_class = {c: [t for t in self.map.find(c) if t.path == BODY] for c in ("mode", "antr", "bipd")}
        self.assertEqual({c: len(v) for c, v in by_class.items()}, {"mode": 1, "antr": 1, "bipd": 1})
        bipd = by_class["bipd"][0]
        self.assertEqual(bipd.node["model"].tag.index, by_class["mode"][0].index)
        self.assertEqual(bipd.node["animation graph"].tag.index, by_class["antr"][0].index)

    def test_cinematic_graph_has_the_same_nodes_so_the_rig_map_serves_the_player_graph(self):
        player = next(t for t in self.map.find("antr") if t.path == BODY)
        bipd_graphs = {t.node["animation graph"].tag.index for t in self.map.find("bipd")
                       if t.node["model"] and t.node["model"].tag.path == BODY and t.node["animation graph"]}
        self.assertIn(player.index, bipd_graphs)
        others = bipd_graphs - {player.index}
        self.assertTrue(others, "a10 has a second graph over the cyborg model (the cinematic one)")
        names = lambda t: [(n["name"], n["parent node index"]) for n in t.node["nodes"]]
        model = next(t for t in self.map.find("mode") if t.path == BODY)
        for other in others:
            self.assertEqual(names(next(t for t in self.map.find("antr") if t.index == other)), names(player))
        self.assertEqual([n["name"] for n in model.node["nodes"]], [n[0] for n in names(player)])

    def test_the_chiefs_tint_is_baked_into_the_base_bitmap_of_the_body_shaders(self):
        import convert_bitmaps as cbm
        tint = cbm.tint_table(self.map)
        self.assertTrue(tint, "no tinted Chief shader")
        model = next(t for t in self.map.find("mode") if t.path == BODY)
        tex = {s["shader"].tag.node["base map"].tag.index for s in model.node["shaders"]
               if s["shader"] and s["shader"].tag.cls == "soso" and s["shader"].tag.node["base map"]}
        self.assertTrue(tex & set(tint), "the body's base bitmap is not among the tinted ones")


if __name__ == "__main__":
    unittest.main()
