"""MULTIPLAYER S4b (docs/archive/multiplayer/MP_PORT_PLAN.md; tracker F15): the Halo 2 netgame rows (tools/assets/export_netgame_h2.py) on a synthetic scnr, the
Slayer start filter (export_netgame.match_game_type = OpenCE game/game_engine.c:3670), and her Midship when DCE_H2_MAPS / export/h2/maps has midship.map.
The body alias of S5 (export_weapons.mp_player_body) on stand-in tags. Run: python -m unittest tests.test_export_netgame_h2"""
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import export_netgame as en  # noqa: E402
import export_netgame_h2 as h2  # noqa: E402


class FakeH2:
    """Just what from_h2 reads of an h2map.H2Map: tags (group, datum, address, size, name), off, m, block, ref_name, tag_offset. Address = file offset."""

    def __init__(self, starts, flags, items, collections, rules=()):
        buf = bytearray(0x400)
        self.tags = [("scnr", 0, 0, 0x400, "scenarios\\multi\\test\\test")]

        def put_block(rel, rows):
            at = len(buf)
            for r in rows:
                buf.extend(r)
            struct.pack_into("<iI", buf, rel, len(rows), at if rows else 0)

        put_block(h2.START_BLOCK, [struct.pack("<4f10h4I", *pos, fac, team, 0, *types, 0, 0, 0, 0, 0, 0, 0, 0) for pos, fac, team, types in starts])
        put_block(h2.FLAG_BLOCK, [struct.pack("<4f4h2I", *r[0], 0.0, r[1], r[2] if len(r) > 2 else 0, r[3] if len(r) > 3 else 0, 0, 0, 0) for r in flags])
        # item collections: one itmc tag each, its permutation rows (weight, 'weap' + datum of an item tag)
        datum = 1
        names = {}
        coll_datum = []
        for perms in collections:
            rows = []
            for weight, item in perms:
                names[datum] = item
                rows.append(struct.pack("<f4sII", weight, b"paew", datum, 0))
                datum += 1
            at = len(buf)
            buf.extend(bytes(16))
            names[datum] = f"multiplayer\\single_weapons\\c{datum}"
            self.tags.append(("itmc", datum, at, 16, names[datum]))
            coll_datum.append(datum)
            pa = len(buf)
            for r in rows:
                buf.extend(r)
            struct.pack_into("<iI", buf, at, len(rows), pa)
            datum += 1
        rows = []
        for pos, yaw, types, spawn, coll in items:
            e = bytearray(h2.EQUIP_SIZE)
            struct.pack_into("<I4h", e, 0, 0, *types)
            struct.pack_into("<h", e, h2.EQUIP_SPAWN, spawn)
            struct.pack_into("<4f", e, h2.EQUIP_POS, *pos, yaw)
            struct.pack_into("<4sI", e, h2.EQUIP_ITMC, b"cmti", 0xFFFFFFFF if coll is None else coll_datum[coll])
            rows.append(bytes(e))
        put_block(h2.EQUIP_BLOCK, rows)
        rule_rows = []
        for colls in rules:   # a weapon rule: the collections it names (index into `collections`), datum first in each 8 byte reference
            e = bytearray(h2.RULE_SIZE)
            for j, c in enumerate(colls):
                struct.pack_into("<I4s", e, h2.RULE_CHOICES + 8 * j, coll_datum[c], b"cmti")
            for j in range(len(colls), 5):
                struct.pack_into("<I4s", e, h2.RULE_CHOICES + 8 * j, 0xFFFFFFFF, b"\xff" * 4)
            rule_rows.append(bytes(e))
        put_block(h2.RULE_BLOCK, rule_rows)
        self.m = bytes(buf)
        self.names = names

    def off(self, a):
        return a

    def block(self, base, rel):
        n, a = struct.unpack_from("<iI", self.m, base + rel)
        return (n, a) if n > 0 else (0, 0)

    def ref_name(self, d):
        return self.names.get(d & 0xFFFF, "")

    def tag_offset(self, group, name):
        return next(t[2] for t in self.tags if t[0] == group and t[4] == name)


BR = "objects\\weapons\\rifle\\battle_rifle\\battle_rifle"
SWORD = "objects\\weapons\\melee\\energy_blade\\energy_blade"
NADE = "objects\\weapons\\grenade\\plasma_grenade\\plasma_grenade"


class H2Rows(unittest.TestCase):
    def test_synthetic_scnr(self):
        starts = [((1.0, 2.0, 3.0), 0.5, 8, (12, 0, 0, 0)), ((4.0, 5.0, 6.0), -1.0, 8, (1, 0, 0, 0))]
        items = [((7.0, 8.0, 9.0), 2.0, (12, 0, 0, 0), 90, 0), ((0.0, 1.0, 2.0), 0.0, (12, 0, 0, 0), 15, 1), ((3.0, 3.0, 3.0), 0.5, (12, 0, 0, 0), 30, 2),
                 ((-7.0, 8.0, 9.0), 1.0, (12, 0, 0, 0), 90, 0)]
        m = FakeH2(starts, [], items, [[(100.0, BR)], [(100.0, SWORD)], [(100.0, NADE)]])
        s, f, i, c, p = h2.from_h2(m)
        self.assertEqual([(x[0], x[1], x[2], x[4]) for x in s], [((1.0, 2.0, 3.0), 0.5, 8, (12, 0, 0, 0)), ((4.0, 5.0, 6.0), -1.0, 8, (1, 0, 0, 0))])
        self.assertEqual(f, [])
        self.assertEqual(p, [h2.ce_target(BR), h2.ce_target(SWORD), "weapons\\plasma grenade\\plasma grenade"])   # Scholar's swap; the Battle Rifle and the sword stay themselves when the engine has them as kinds (WPN_H2_ON)
        self.assertEqual([(x[0], x[1], x[4], x[6]) for x in i], [((7.0, 8.0, 9.0), 2.0, 90, 0), ((0.0, 1.0, 2.0), 0.0, 15, 1), ((3.0, 3.0, 3.0), 0.5, 30, 2),
                                                                  ((-7.0, 8.0, 9.0), 1.0, 90, 0)])
        self.assertEqual(len(c), 3)   # one collection per itmc, shared by the rows naming it
        data = en.pack(s, f, i, c, p)
        self.assertEqual(en.unpack(data)[0][0][4], (12, 0, 0, 0))   # the same mpgame.bin v1 the CE maps get
        self.assertEqual(sum(1 for x in s if en.slayer_start(x)), 1)

    def test_mode_flags(self):
        ring = [((float(x), float(y), 1.0), 12) for x, y in ((0, 0), (2, 0), (2, 2), (0, 2))]
        rows = [((1.0, 1.0, 1.0), 0, 0), ((2.0, 1.0, 1.0), 0, 1), ((3.0, 1.0, 1.0), 0, 8), ((1.0, 1.0, 1.0), 1, 0), ((4.0, 1.0, 1.0), 2, 0), ((5.0, 1.0, 1.0), 4, 8), ((6.0, 1.0, 1.0), 4, 8),
                ((7.0, 1.0, 1.0), 10, 0)] + ring + [((1.0, 1.0, 0.5), 12, 0, 1)]
        _, f, *_ = h2.from_h2(FakeH2([], rows, [], []))
        self.assertEqual([(x[2], x[3]) for x in f], [(0, 0), (0, 1), (2, 0), (2, 1)] + [(8, 1)] * 4)   # neutral flag, bomb, return, territory, the lone id 1 point: out

    def test_start_team_by_nearer_flag(self):
        starts = [((1.0, 0.0, 0.0), 0.0, 8, (12, 0, 0, 0)), ((9.0, 0.0, 0.0), 0.0, 8, (12, 0, 0, 0))]
        s, *_ = h2.from_h2(FakeH2(starts, [((0.0, 0.0, 0.0), 0, 1), ((10.0, 0.0, 0.0), 0, 0)], [], []))
        self.assertEqual([x[2] for x in s], [1, 0])
        s, *_ = h2.from_h2(FakeH2(starts, [], [], []))
        self.assertEqual([x[2] for x in s], [8, 8])   # no flags: rows as they are

    def test_type_mask(self):
        self.assertEqual(h2.type_mask([]), 0x03)   # no rows: Slayer, Team Slayer
        self.assertEqual(h2.type_mask([(0, 0, 0, 0)]), 0x03)   # one flag is no CTF
        self.assertEqual(h2.type_mask([(0, 0, 0, 0), (0, 0, 0, 1), (0, 0, 8, 0), (0, 0, 2, 0)]), 0x3F)
        self.assertEqual(h2.type_mask([(0, 0, 8, 1)]), 0x03)   # King starts on hill 0

    def test_header_matches_maps(self):
        import h2map
        if not all(h2map.find_map(n + ".map") for n in h2.H2_MAPS):
            self.skipTest("Halo 2 maps not extracted")
        self.assertEqual((ROOT / "src" / "mp_h2_types.h").read_text(), h2.types_header(h2.map_masks()))

    def test_hill_cut_to_ce_limit(self):
        import math
        ring = [(math.cos(i / 16 * math.tau), math.sin(i / 16 * math.tau), 0.0) for i in range(16)]
        cut = h2.hill_points(ring)
        self.assertEqual(len(cut), 12)
        self.assertTrue(set(cut) <= set(ring))
        self.assertEqual(h2.hill_points(ring[:12]), ring[:12])
        self.assertEqual(len(h2.hill_points(ring + ring[:4])), 12)   # doubled corners

    def test_unmapped_item_refused(self):
        m = FakeH2([], [], [((0.0, 0.0, 0.0), 0.0, (12, 0, 0, 0), 30, 0)], [[(100.0, "objects\\weapons\\unknown\\gun")]])
        with self.assertRaises(ValueError):
            h2.from_h2(m)

    def test_teleporters_one_way_by_identifier(self):   # #594: Beaver Creek's rows (team 1 / 8 sources, team 0 / 1 destinations), extra rows of an identifier dropped, unlinked ones skipped
        S, D = h2.H2_TELEPORT_TYPES
        rows = [((1.0, 0.0, 0.0), S, 1, 0), ((2.0, 0.0, 0.0), S, 8, 1), ((3.0, 0.0, 0.0), D, 0, 0), ((4.0, 0.0, 0.0), D, 1, 1), ((5.0, 0.0, 0.0), D, 0, 1),
                ((6.0, 0.0, 0.0), S, 0, 2), ((7.0, 0.0, 0.0), S, 0, 16), ((8.0, 0.0, 0.0), D, 0, 16)]   # identifier 2: no destination; 16: above 15, both skipped
        import contextlib
        import io
        with contextlib.redirect_stdout(io.StringIO()):
            _, flags, _, _, _ = h2.from_h2(FakeH2([], rows, [], []))
        tele = [(f[0][0], f[2], f[3]) for f in flags if f[2] in (h2.CE_FLAG_TELE_FROM, h2.CE_FLAG_TELE_TO)]
        self.assertEqual(tele, [(1.0, h2.CE_FLAG_TELE_FROM, 0), (3.0, h2.CE_FLAG_TELE_TO, 0), (2.0, h2.CE_FLAG_TELE_FROM, 1), (4.0, h2.CE_FLAG_TELE_TO, 1)])

    def test_empty_itmc_row_skipped_and_logged(self):   # Lockout: 2 equipment rows name no collection
        import contextlib
        import io
        items = [((1.0, 2.0, 3.0), 0.0, (12, 0, 0, 0), 30, 0), ((4.0, 5.0, 6.0), 0.0, (12, 0, 0, 0), 30, None), ((7.0, 8.0, 9.0), 0.0, (12, 0, 0, 0), 30, 0)]
        m = FakeH2([], [], items, [[(100.0, BR)]])
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            s, f, i, c, p = h2.from_h2(m)
        self.assertEqual([x[0] for x in i], [(1.0, 2.0, 3.0), (7.0, 8.0, 9.0)])
        self.assertEqual(out.getvalue().strip(), "export_netgame_h2: skipped 1 empty itmc")
        m = FakeH2([], [], items[:1] + items[2:], [[(100.0, BR)]])
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            h2.from_h2(m)
        self.assertEqual(out.getvalue(), "")   # none empty: no log row

    def test_starting_gun_is_a_path_without_a_row(self):   # the engine keeps a Halo 2 kind only when a path of the match names it (level.c mp_h2_kinds_skipped)
        m = FakeH2([], [], [], [[(100.0, BR)], [(100.0, SWORD)]], rules=[[0]])
        self.assertEqual(h2.start_weapons(m, 0), [BR])
        _, _, items, _, paths = h2.from_h2(m)
        self.assertEqual((items, paths), ([], [h2.ce_target(BR)]))
        swapped = next(k for k in h2.H2_TO_CE if k.startswith("objects\\weapons\\") and h2.ce_target(k) != k)
        m = FakeH2([], [], [], [[(100.0, BR)], [(100.0, swapped)]], rules=[[1]])   # a gun that swaps to a CE one needs no path
        self.assertEqual(h2.from_h2(m)[4], [])

    def test_swap_targets_are_ce_paths(self):
        for k, v in h2.H2_TO_CE.items():
            self.assertTrue((k.startswith("objects\\weapons\\") and v.startswith("weapons\\")) or (k.startswith("objects\\powerups\\") and v.startswith("powerups\\")), (k, v))


class SlayerFilter(unittest.TestCase):
    def test_match_game_type(self):   # game_engine.c:3670 + :632 (_game_engine_all 12, all non team 13, all normal 14)
        slayer = lambda *t: en.match_game_type(en.GT_SLAYER, t)
        self.assertTrue(slayer(12, 0, 0, 0) and slayer(13, 0, 0, 0) and slayer(14, 0, 0, 0) and slayer(2, 0, 0, 0) and slayer(1, 2, 0, 0))
        self.assertFalse(slayer(1, 0, 0, 0) or slayer(5, 0, 0, 0) or slayer(0, 0, 0, 0))
        self.assertFalse(en.match_game_type(en.GT_CTF, (13, 0, 0, 0)) or en.match_game_type(en.GT_RACE, (14, 0, 0, 0)))
        self.assertTrue(en.match_game_type(en.GT_RACE, (13, 0, 0, 0)))

    def test_counts_her_iso(self):
        """The counts the plan quotes (ISO 2026-11-03): Blood Gulch 16 of 71, Hang 'Em High 28 of 67 (mixes of the export_netgame census)."""
        bg = [(None, 0, 0, 0, (1, 0, 0, 0))] * 38 + [(None, 0, 0, 0, (5, 0, 0, 0))] * 17 + [(None, 0, 0, 0, (14, 0, 0, 0))] * 16
        heh = [(None, 0, 0, 0, (1, 0, 0, 0))] * 39 + [(None, 0, 0, 0, (13, 0, 0, 0))] * 28
        self.assertEqual(sum(map(en.slayer_start, bg)), 16)
        self.assertEqual(sum(map(en.slayer_start, heh)), 28)


class HerMidship(unittest.TestCase):
    def test_midship(self):
        import h2map
        path = h2map.find_map("midship.map")
        if path is None:
            self.skipTest("midship.map not extracted (DCE_H2_MAPS or export/h2/maps)")
        with h2map.H2Map(path) as m:
            s, f, i, c, p = h2.from_h2(m)
        self.assertEqual(len(s), 48)
        self.assertEqual(sum(1 for x in s if en.slayer_start(x)), 48)   # every row "all games" (12): the 48 vs Scholar's 16 is all game types
        self.assertEqual(sorted((x[2], x[3]) for x in f if x[2] != 8), [(0, 0), (0, 1), (2, 0), (2, 1), (2, 2)])
        self.assertEqual(sorted({x[3] for x in f if x[2] == 8}), [0, 1, 2, 3])   # four hills, 38 ring rows
        self.assertEqual({x[2] for x in s}, {0, 1})   # each start on the side of the nearer flag (CTF)
        self.assertEqual(len(i), 21)
        midship = ("grenade\\frag_grenade\\frag_grenade", "grenade\\plasma_grenade\\plasma_grenade", "melee\\energy_blade\\energy_blade", "pistol\\needler\\needler",
                   "pistol\\plasma_pistol\\plasma_pistol", "rifle\\battle_rifle\\battle_rifle", "rifle\\covenant_carbine\\covenant_carbine", "rifle\\plasma_rifle\\plasma_rifle",
                   "rifle\\shotgun\\shotgun")   # the Halo 2 items its collections name; each placed as itself when the engine has it as a kind, else its CE swap
        self.assertEqual(sorted(set(p)), sorted({h2.ce_target("objects\\weapons\\" + w) for w in midship}))


class BodyAlias(unittest.TestCase):
    """export_weapons.mp_player_body: a multiplayer scenario adds the matg multiplayer unit's body; a solo one adds nothing."""

    class Dep:
        def __init__(self, path):
            self.path = path

    class Node(dict):
        f = {}

    def fake(self, scenario_type):
        import export_weapons as ew
        scn = {"type": scenario_type}
        matg = {"multiplayer information": [{"unit": self.Dep("characters\\cyborg_mp\\cyborg_mp")}]}

        class Tag:
            def __init__(self, node):
                self.node = node

        class M:
            scenario_id = 1
            by_id = {1: Tag(scn)}

            def find(self, cls):
                return [Tag(matg)] if cls == "matg" else []

        class Bodies:
            def __init__(self):
                self.added = []

            def add(self, dep):
                self.added.append(dep.path)
                return 7

        return ew, M(), Bodies()

    def test_solo_adds_nothing(self):
        ew, m, b = self.fake(0)
        self.assertEqual(ew.mp_player_body(m, b), ew.NO_DEF)
        self.assertEqual(b.added, [])

    def test_multiplayer_adds_cyborg_mp(self):
        ew, m, b = self.fake(ew_mp := 1)
        self.assertEqual(ew_mp, ew.SCENARIO_MULTIPLAYER)
        self.assertEqual(ew.mp_player_body(m, b), 7)
        self.assertEqual(b.added, ["characters\\cyborg_mp\\cyborg_mp"])


if __name__ == "__main__":
    unittest.main()
