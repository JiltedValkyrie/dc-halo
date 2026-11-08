"""Sound core: the index builder (tools/assets/sfx_areas.py) and the runtime (src/sfx.c, host tested with tests/sfx_test.c).
Synthetic fixtures only; no game data. Run: python -m unittest tests.test_sfx"""
import importlib.util
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "assets"))


def load(name):
    spec = importlib.util.spec_from_file_location(name, ROOT / "tools" / "assets" / f"{name}.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


sa = load("sfx_areas")


def clip(tag, perm, size, samples=100, channels=1, rate=11025, loop=False):
    """One entry; the data bytes are (tag + perm) & 255 so the C test can tell which clip it was handed."""
    return dict(tag=tag, perm=perm, data=bytes([(tag + perm) & 255]) * size, rate=rate, channels=channels, samples=samples, loop=loop)


def pack_group(entries):
    """(group dict, pak bytes) for a plain residency group: 32 byte aligned entries."""
    pak, rows = bytearray(), []
    for e in entries:
        while len(pak) % 32:
            pak.append(0)
        rows.append(dict(tag=e["tag"], perm=e["perm"], offset=len(pak), size=len(e["data"]), rate=e["rate"], channels=e["channels"],
                         samples=e["samples"], gain=1.0, loop=e["loop"]))
        pak += e["data"]
    return dict(entries=rows), bytes(pak)


def write_fixture(base, areas, common, area_entries, play, preload_ids=(), pitches=None):
    """Writes base/sfx/ with index + paks through the real writer; returns the index bytes."""
    sfx = base / "sfx"
    sfx.mkdir(parents=True)
    groups = {}
    for name, entries in [("common", common), ("script", [])] + [(a, area_entries.get(a, [])) for a in areas]:
        groups[name], pak = pack_group(entries)
        (sfx / f"sfx_{name}.bin").write_bytes(pak)
    if play.entries:
        groups["play"] = play.group()
        (sfx / "sfx_play.bin").write_bytes(play.pak)
    preload = {a: dict(entries=[["common", i] for i in preload_ids]) for a in areas}
    sa.write_index(sfx / "sfx_index.bin", groups, preload, areas, play.blocks, pitches)
    return (sfx / "sfx_index.bin").read_bytes()


def make_fixtures(tmp):
    play = sa.PlayGroup()
    play.add_block("steps", [clip(100, 0, 64), clip(100, 1, 50), clip(100, 2, 64), clip(101, 0, 96), clip(101, 1, 40)])
    play.add_block("amb", [clip(200, 0, 128, samples=200, loop=True), clip(201, 0, 64, loop=True)], bsps=["a"])
    play.add_block("voice", [clip(300, 0, 64)], bsps=["b"])
    common = [clip(5, 0, 64), clip(5, 1, 96), clip(5, 2, 64), clip(9, 0, 64, channels=2), clip(11, 0, 64)]
    # pitch rows (version 4): tag 5 (3 permutations) the departure, tag 11 its own range (tests/sfx_test.c test_play_pitch)
    v2 = write_fixture(tmp / "v2", ["a", "b"], common, {"a": [clip(7, 0, 64)]}, play, pitches={5: (960, 1040, sa.PITCH_ONE_PERM), 11: (800, 1200, 0)})
    tail = 4 + 4 + 12 * 2   # the (empty) gain table, then the two pitch rows

    # version 1 = the same file without the block table (what the previous builder wrote)
    shutil.copytree(tmp / "v2", tmp / "v1")
    nb = struct.unpack_from("<I", v2, len(v2) - tail - 4 - 32 * 3)[0]   # the file is version 4: blocks, then the gain and pitch tables
    assert nb == 3
    v1 = bytearray(v2[:len(v2) - tail - 4 - 32 * nb])
    struct.pack_into("<I", v1, 4, 1)
    (tmp / "v1/sfx/sfx_index.bin").write_bytes(bytes(v1))

    wide_play = sa.PlayGroup()
    wide_play.add_block("w", [clip(900, 0, 64), clip(900, 1, 64)])
    write_fixture(tmp / "wide", [f"w{i:02}" for i in range(21)], [clip(5, 0, 64)], {}, wide_play)   # common+script+21+play = 24

    shutil.copytree(tmp / "v2", tmp / "bad")
    (tmp / "bad/sfx/sfx_index.bin").write_bytes(v2[:len(v2) - tail - 4 - 32 * nb])   # still says version 4, block count missing
    (tmp / "bad2/sfx").mkdir(parents=True)
    (tmp / "bad2/sfx/sfx_index.bin").write_bytes(b"DCSX" + struct.pack("<6I", 2, 25, 0, 0, 0, 0) + bytes(25 * 24 + 4))
    # version 1, one group and 2**29 entries: 2**29 * 24 wraps to 0 in the 32 bit size arithmetic of the SH4, so an unchecked count
    # makes the tables "fit" a 52 byte file
    (tmp / "bad3/sfx").mkdir(parents=True)
    (tmp / "bad3/sfx/sfx_index.bin").write_bytes(b"DCSX" + struct.pack("<6I", 1, 1, 1 << 29, 0, 0, 0) + bytes(24))


class RuntimeTests(unittest.TestCase):
    def test_sfx_core_on_the_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as d:
            tmp = Path(d)
            make_fixtures(tmp)
            exe = tmp / "sfx_test.exe"
            subprocess.run([cc, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/sfx_test.c"),
                            "-o", str(exe)], check=True)
            out = subprocess.run([str(exe), "v2", "v1", "wide", "bad", "bad2", "bad3"], capture_output=True, text=True, cwd=tmp)
            self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
            self.assertIn("sfx_test: ok", out.stdout)


class IndexTests(unittest.TestCase):
    def test_version_2_block_table(self):
        with tempfile.TemporaryDirectory() as d:
            b = make_and_read(Path(d))
        magic, version, ng, ne, na, nt, npre = struct.unpack_from("<4s6I", b)
        self.assertEqual((magic, version, ng, na), (b"DCSX", 4, 5, 2))        # common script a b play
        entries = 28 + ng * 24
        rows = [struct.unpack_from("<IIIIHBBHH", b, entries + 24 * i) for i in range(ne)]
        self.assertEqual(rows[2][8], 0)
        self.assertEqual(rows[3][8], sa.FLAG_UNPLAYABLE)                      # the stereo clip
        loops = [r for r in rows if r[8] & sa.FLAG_LOOP]
        self.assertEqual([r[0] for r in loops], [200, 201])                    # bit1 = loop entry
        base = entries + ne * 24 + nt * 12 + na * 24 + npre * 4
        self.assertEqual(struct.unpack_from("<I", b, base)[0], 3)
        self.assertEqual(len(b), base + 4 + 3 * 32 + 4 + 4 + 12 * 2)   # + the version 3 gain count, the version 4 pitch count and the fixture's two pitch rows
        blocks = [struct.unpack_from("<16sIIII", b, base + 4 + 32 * i) for i in range(3)]
        names = [x[0].rstrip(b"\0").decode() for x in blocks]
        self.assertEqual(names, ["steps", "amb", "voice"])
        first_play = ne - 8
        self.assertEqual([x[1:3] for x in blocks], [(first_play, 5), (first_play + 5, 2), (first_play + 7, 1)])
        self.assertEqual([x[3] for x in blocks], [0xFFFFFFFF, 1, 2])           # all, area a, area b
        self.assertEqual([x[4] for x in blocks], [0, 1, 0])                    # flags bit0 = loop block
        play_rows = rows[first_play:first_play + 5]
        self.assertTrue(all(r[6] == 4 and r[1] % 32 == 0 for r in play_rows))   # group 4, aligned
        self.assertTrue(all(play_rows[i][1] + play_rows[i][2] <= play_rows[i + 1][1] for i in range(4)))

    def test_the_gain_table(self):   # version 3: the entries whose permutation gain is not 1 (OpenCE sound_manager.c :2332-2392), ascending, x1000
        e = lambda tag, off, gain: dict(tag=tag, offset=off, size=32, rate=11025, channels=1, samples=10, gain=gain)
        groups = {"common": dict(entries=[e(5, 0, 1.0), e(6, 32, 0.5), e(7, 64, 0.02), e(8, 96, 1.0)]), "script": dict(entries=[])}
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "i.bin"
            sa.write_index(path, groups, {}, [])
            b = path.read_bytes()
        magic, version, ng, ne, na, nt, npre = struct.unpack_from("<4s6I", b)
        self.assertEqual((magic, version, ne), (b"DCSX", 4, 4))
        count, = struct.unpack_from("<I", b, len(b) - 4 - 4 - 8 * 2)
        self.assertEqual(count, 2)
        rows = [struct.unpack_from("<IHH", b, len(b) - 4 - 16 + 8 * i) for i in range(2)]
        self.assertEqual(rows, [(1, 500, 0), (2, 20, 0)])

    def test_the_pitch_table(self):   # version 4: per tag {lo, hi, flags} x1000 ascending by tag; only packed tags
        e = lambda tag, off: dict(tag=tag, offset=off, size=32, rate=11025, channels=1, samples=10)
        groups = {"common": dict(entries=[e(5, 0), e(6, 32), e(9, 64)]), "script": dict(entries=[])}
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "i.bin"
            sa.write_index(path, groups, {}, [], pitches={9: (960, 1040, sa.PITCH_ONE_PERM), 5: (800, 1200, 0), 77: (900, 1100, 0)})
            b = path.read_bytes()
        count, = struct.unpack_from("<I", b, len(b) - 4 - 12 * 2)
        self.assertEqual(count, 2)
        rows = [struct.unpack_from("<IHHHH", b, len(b) - 24 + 12 * i) for i in range(2)]
        self.assertEqual(rows, [(5, 800, 1200, 0, 0), (9, 960, 1040, 1, 0)])

    def test_pitch_rows(self):   # OpenCE sound_scale_random_value: random(bounds) x zero pitch modifier; the departure for impacts of >1 permutation
        r = lambda cls, n, loop=False: [dict(cls=cls, loop=loop) for _ in range(n)]
        by_tag = {1: r(13, 3), 2: r(13, 1), 3: r(4, 3), 4: r(0, 2), 5: r(0, 2, loop=True), 6: r(18, 1)}
        bounds = {1: (0.8, 1.2, 1.0), 3: (0.0, 0.0, 0.0), 4: (1.0, 1.0, 0.0), 6: (0.9, 1.1, 0.5)}
        rows = sa.pitch_rows(by_tag, bounds.get)
        self.assertEqual(rows[1], (800, 1200, 0))                            # its own range wins
        self.assertNotIn(2, rows)                                            # one permutation: nothing to stand in for
        self.assertNotIn(3, rows)                                            # weapon fire, no range
        self.assertEqual(rows[4], (960, 1040, sa.PITCH_ONE_PERM))             # impact, 2 permutations, no range: the departure
        self.assertNotIn(5, rows)                                            # loops never
        self.assertEqual(rows[6], (450, 550, 0))                             # x the zero pitch modifier
        self.assertIn("#define SFX_PITCH_ONE_PERM 1u", (ROOT / "src/sfx.h").read_text())

    def test_the_class_rides_in_the_flags(self):   # bits 8-15: the snd!'s sound class for the instance limit (sound_classes.c, src/sfx.c class_admit)
        e = dict(tag=5, offset=0, size=32, rate=11025, channels=1, samples=10, cls=15)
        self.assertEqual(sa.entry_flags(e) >> 8, 15)
        self.assertEqual(sa.entry_flags(e) & 0xFF, 0)
        self.assertEqual(sa.entry_flags(dict(e, loop=True)) & 0xFF, sa.FLAG_LOOP)
        self.assertEqual(sa.entry_flags(dict(e, channels=2)) & 1, 1)
        self.assertEqual(sa.entry_flags({k: v for k, v in e.items() if k != "cls"}) >> 8, 0)

    def test_each_tag_in_one_group(self):
        e = lambda tag, off: dict(tag=tag, offset=off, size=32, rate=11025, channels=1, samples=10)
        groups = {"common": dict(entries=[e(5, 0)]), "script": dict(entries=[]), "a": dict(entries=[e(5, 0)])}
        with tempfile.TemporaryDirectory() as d, self.assertRaisesRegex(ValueError, "more than one group"):
            sa.write_index(Path(d) / "i.bin", groups, {"a": dict(entries=[])}, ["a"])
        groups = {"common": dict(entries=[e(5, 0), e(6, 32), e(5, 64)]), "script": dict(entries=[]), "a": dict(entries=[])}
        with tempfile.TemporaryDirectory() as d, self.assertRaisesRegex(ValueError, "not adjacent"):
            sa.write_index(Path(d) / "i.bin", groups, {"a": dict(entries=[])}, ["a"])

    def test_group_cap(self):
        groups = {"common": dict(entries=[]), "script": dict(entries=[])}
        areas = [f"a{i}" for i in range(23)]                                   # 25 groups
        groups.update({a: dict(entries=[]) for a in areas})
        with tempfile.TemporaryDirectory() as d, self.assertRaisesRegex(ValueError, "24"):
            sa.write_index(Path(d) / "i.bin", groups, {a: dict(entries=[]) for a in areas}, areas)

    def test_block_validation(self):
        p = sa.PlayGroup()
        p.add_block("one", [clip(1, 0, 40), clip(1, 1, 40)])
        with self.assertRaises(ValueError):
            p.add_block("one", [clip(2, 0, 40)])                                # duplicate name
        with self.assertRaises(ValueError):
            p.add_block("Bad Name", [clip(2, 0, 40)])
        with self.assertRaises(ValueError):
            p.add_block("empty", [])
        with self.assertRaises(ValueError):
            p.add_block("two", [clip(1, 2, 40)])                                # tag 1 already in block "one"
        with self.assertRaises(ValueError):
            p.add_block("two", [clip(2, 0, 40), clip(3, 0, 40), clip(2, 1, 40)])   # permutations split
        with self.assertRaises(ValueError):
            p.add_block("two", [clip(2, 0, 40, loop=True), clip(3, 0, 40)])     # mixed loop and one-shot
        with self.assertRaises(ValueError):
            p.add_block("two", [clip(2, 0, 40, channels=2, loop=True)])         # loops are mono
        with self.assertRaises(ValueError):
            p.add_block("two", [clip(2, 0, 40, samples=65535, loop=True)])      # and fit the AICA loop counter
        self.assertEqual(len(p.blocks), 1)                                      # failed adds leave nothing behind
        self.assertEqual([e["offset"] for e in p.entries], [0, 64])             # 32 byte aligned, in order
        b = p.add_block("two", [clip(2, 0, 33, loop=True)], bsps=["z", "a", "a"])
        self.assertEqual((b["first"], b["count"], b["loop"], b["bsps"]), (2, 1, True, ["a", "z"]))
        self.assertEqual(p.entries[2]["offset"], 128)
        with tempfile.TemporaryDirectory() as d, self.assertRaisesRegex(ValueError, "unknown area"):
            groups = {"common": dict(entries=[]), "script": dict(entries=[]), "a": dict(entries=[]), "play": p.group()}
            sa.write_index(Path(d) / "i.bin", groups, {"a": dict(entries=[])}, ["a"], p.blocks)   # block names area z


def make_and_read(d):
    make_fixtures(d)
    return (d / "v2/sfx/sfx_index.bin").read_bytes()


class SplitTests(unittest.TestCase):
    def test_two_area_tags_go_to_common_and_every_tag_is_unique(self):
        per = {"a": {1, 2, 3}, "b": {2, 4}, "c": {5}}
        common, script, area = sa.split_tags({9}, {3, 6}, per)
        self.assertEqual(common, {9, 2})                                        # tag 2: two areas
        self.assertEqual(script, {3, 6})
        self.assertEqual(area, {"a": {1}, "b": {4}, "c": {5}})
        every = [common, script, *area.values()]
        self.assertEqual(sum(len(x) for x in every), len(set().union(*every)))   # nothing twice

    def test_two_bsp_map_shares_tags_through_common(self):
        common, _, area = sa.split_tags(set(), set(), {"a": {1, 2}, "b": {2, 3}})   # a30/b30 have two BSPs: the old 3+ rule never fired
        self.assertEqual((common, area), ({2}, {"a": {1}, "b": {3}}))

    def test_excluded_tags_leave_every_group(self):
        common, script, area = sa.split_tags({1, 2}, {3}, {"a": {2, 4, 5}, "b": {4, 5}}, exclude={2, 3, 5})
        self.assertEqual(common, {1, 4})
        self.assertEqual(script, set())
        self.assertEqual(area, {"a": set(), "b": set()})

    def test_side_files(self):
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            self.assertEqual(sa.load_play_tags(d / "play_tags.json"), (set(), set()))   # absent = the old behaviour
            (d / "play_tags.json").write_text(json.dumps({"exclude": {"footsteps": [1, 2], "ambient": [3]}, "resident": [9]}))
            self.assertEqual(sa.load_play_tags(d / "play_tags.json"), ({1, 2, 3}, {9}))
            (d / "play_tags.json").write_text(json.dumps({"exclude": [4, 5]}))
            self.assertEqual(sa.load_play_tags(d / "play_tags.json"), ({4, 5}, set()))

    def test_play_blocks_json(self):
        with tempfile.TemporaryDirectory() as d:
            base = Path(d)
            (base / "ambient").mkdir()
            (base / "ambient/loop.bin").write_bytes(b"\x11" * 32 + b"\x22" * 96)
            sfx_bin = bytes(range(256)) * 4
            by_tag = {12: [dict(offset=0, size=40, rate=11025, channels=1, samples=80, sound=7, perm=0, gain=1.0),
                           dict(offset=64, size=40, rate=11025, channels=1, samples=80, sound=7, perm=1, gain=1.0),
                           dict(offset=128, size=40, rate=11025, channels=1, samples=80, sound=7, perm=2, gain=1.0)]}
            spec = {"blocks": [
                {"name": "steps", "bsps": None, "entries": [{"tag": 12, "max_perms": 2}]},
                {"name": "amb", "bsps": ["a10a"], "entries": [{"tag": 99, "file": "ambient/loop.bin", "offset": 32, "size": 96, "rate": 8000,
                                                                 "channels": 1, "samples": 192, "loop": True}]}]}
            (base / "play_blocks.json").write_text(json.dumps(spec))
            p = sa.PlayGroup()
            sa.load_play_blocks(base / "play_blocks.json", base, by_tag, sfx_bin, p)
            self.assertEqual([(b["name"], b["count"], b["loop"]) for b in p.blocks], [("steps", 2, False), ("amb", 1, True)])
            self.assertEqual(bytes(p.pak[:40]), sfx_bin[0:40])
            self.assertEqual(bytes(p.pak[64:104]), sfx_bin[64:104])             # perm 1; the third permutation was capped away
            self.assertEqual(p.tags, {12, 99})
            self.assertEqual(bytes(p.pak[p.entries[2]["offset"]:][:96]), b"\x22" * 96)
            spec["blocks"][1]["entries"][0]["file"] = "../outside.bin"
            (base / "play_blocks.json").write_text(json.dumps(spec))
            with self.assertRaisesRegex(ValueError, "outside the map folder"):
                sa.load_play_blocks(base / "play_blocks.json", base, by_tag, sfx_bin, sa.PlayGroup())
            spec = {"blocks": [{"name": "x", "entries": [{"tag": 404}]}]}
            (base / "play_blocks.json").write_text(json.dumps(spec))
            with self.assertRaisesRegex(ValueError, "no sound"):
                sa.load_play_blocks(base / "play_blocks.json", base, by_tag, sfx_bin, sa.PlayGroup())


class BudgetTests(unittest.TestCase):
    def test_runtime_budget_matches_the_engine(self):
        self.assertEqual(sa.runtime_budget_bytes(True), 1728 * 1024 + 0x30000 - 0x21100)   # campaign: pool 1915.75 (R2 reclaim) - streams 64 - margin 64
        self.assertEqual(sa.runtime_budget_bytes(False), 1792 * 1024 + 0x30000 - 0x21100)  # Alpha: no dialogue_init
        self.assertEqual(sa.CAMPAIGN_MAPS, {"a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"})
        src = (ROOT / "src/sfx.h").read_text()
        self.assertIn("#define SFX_AICA_POOL_BYTES (1856 * 1024)", src)   # the KOS default pool: what a refused reclaim keeps
        self.assertIn(f"#define SFX_AICA_RECLAIM_BASE {sa.AICA_RECLAIM_BASE:#x}u", src)
        self.assertIn("#define SFX_AICA_POOL_RECLAIMED_BYTES (2048u * 1024u - SFX_AICA_RECLAIM_BASE)", src)
        self.assertIn("#define SFX_MARGIN_BYTES (64 * 1024)", src)
        self.assertIn(f"#define SFX_MAX_GROUPS {sa.GROUP_CAP}", src)
        self.assertIn(f"#define SFX_ENTRY_UNPLAYABLE {sa.FLAG_UNPLAYABLE}u", src)
        self.assertIn(f"#define SFX_ENTRY_LOOP {sa.FLAG_LOOP}u", src)

    def test_runtime_report_counts_play_blocks_per_bsp_and_pinned_tags(self):
        p = sa.PlayGroup()
        p.add_block("steps", [clip(1, 0, 1000)])
        p.add_block("amb", [clip(2, 0, 3000, loop=True)], bsps=["a"])
        groups = {"common": pack_group([clip(5, 0, 500), clip(6, 0, 700), clip(7, 0, 900, channels=2)])[0], "script": dict(entries=[]),
                  "a": pack_group([clip(8, 0, 200)])[0], "b": pack_group([clip(10, 0, 300)])[0]}
        rep = sa.runtime_report(groups, ["a", "b"], p, {5, 7, 8}, 10000)
        self.assertEqual(rep["a"], dict(play=4000, pinned=500 + 200, total=4700, floor=4700, blocks=0, **{"yield": 0}))   # tag 7 is stereo: unplayable, not counted
        self.assertEqual(rep["b"], dict(play=1000, pinned=500, total=1500, floor=1500, blocks=0, **{"yield": 0}))        # tag 8 is only in area a's group

    def test_floor_calibration_knob(self):   # R1 gate: a boot that shows the model short re-plans ONE map (not in sfx_tiers.json's digest)
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "cal.json"
            p.write_text(json.dumps({"maps": {"a50": 64}}))
            self.assertEqual(sa.floor_calibration("a50", p), 64 * 1024)
            self.assertEqual(sa.floor_calibration("d40", p), 0)
            self.assertEqual(sa.floor_calibration("a50", Path(d) / "missing.json"), 0)
        # b12 (#53 #45, Lead 11-07: 0 NOT loaded): boot resident + the blocks left out - planned worst + 16 KB on the six maps short of chatter (c40's -24 of F142 option 2 replaced)
        self.assertEqual(json.loads(sa.FLOOR_CALIBRATION.read_text(encoding="utf-8"))["maps"], {"a30": 59, "a50": 113, "b30": 146, "b40": 93, "c40": 41, "d20": 81})
        bm = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")   # the four at the 11025 Hz floor already: their voices go to 8000 Hz
        self.assertIn('AIVOX_RATE_MAPS = {"a30": 8000, "b30": 8000, "b40": 8000, "c10": 8000, "c40": 8000, "d20": 8000}', bm)
        self.assertIn('(["--aivox-rate", str(AIVOX_RATE_MAPS[name])] if name in AIVOX_RATE_MAPS else [])', bm)
        self.assertIn("line -= calibration", (ROOT / "tools/assets/sfx_areas.py").read_text(encoding="utf-8"))

    def test_pinned_sounds_weapons_json_does_not_name(self):   # F142: the b25 boots pinned 288-322 KB more than the plan saw (src/level.c detonation, grenade, melee preloads)
        import struct
        import sfx_use
        psize, gsize = struct.calcsize(sfx_use.PROJECTILE), struct.calcsize(sfx_use.GRENADE)
        self.assertEqual(gsize, sfx_use.GRENADE_SIZE)
        p_off, g_off, m_off = 128, 128 + psize, 128 + psize + gsize
        blob = bytearray(m_off + sfx_use.MELEE_KINDS * sfx_use.MELEE_SIZE + 33 * 4)
        blob[:4] = b"DCWP"
        struct.pack_into("<6H", blob, 4, 14, 0, 0, 1, 0, 0)
        struct.pack_into("<5I", blob, 16, 0, 0, g_off, 0, 0)
        struct.pack_into("<H", blob, 36, 1)
        struct.pack_into("<I", blob, 40, p_off)
        struct.pack_into("<I", blob, 76, m_off)
        struct.pack_into("<2I", blob, p_off + 152, 101, sfx_use.NONE)   # detonation_sound, started_sound: the last two of the record's four u32
        row = [0] * 22
        row[17], row[20], row[21] = 201, 202, sfx_use.NONE
        struct.pack_into(sfx_use.GRENADE, blob, g_off, *row)
        for k in range(sfx_use.MELEE_KINDS):
            struct.pack_into("<2I", blob, m_off + k * sfx_use.MELEE_SIZE, sfx_use.NONE, sfx_use.NONE)
        struct.pack_into("<2I", blob, m_off, 301, 302)
        struct.pack_into("<2I", blob, m_off + sfx_use.MELEE_SIZE, 311, 312)
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "weapons.bin"
            path.write_bytes(bytes(blob))
            full, once = sfx_use.pinned_sounds(path)
            self.assertEqual(full, {101, 301, 302, 311, 312})
            self.assertEqual(once, {201, 202})
            self.assertEqual(sfx_use.pinned_sounds(path, 2)[0] & {311, 312}, set())   # a kind this map skips (sfxuse.bin) pins no melee
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        for pin in ("PRELOAD_ONCE(pd[i].detonation_sound)", "PRELOAD_ONCE(pd[i].started_sound)", "PRELOAD_ONCE(gd->explosion_sound)", "preload_sound(mel->anim_sound)"):
            self.assertIn(pin, level)
        self.assertIn("if (tag != 0xFFFFFFFFu && !earlier) sfx_preload(tag);", (ROOT / "src/vehsound.c").read_text(encoding="utf-8"))

    def test_a10_keeps_its_booted_plan(self):   # F142: a10 is booted and approved, its bake stays byte identical
        self.assertEqual(sa.UNSEEN_PINS_OLD_PLAN, {"a10"})

    def test_runtime_report_floor_and_yield(self):   # R1 (AUDIO_TIERS.md): response perms past 1, footstep perms past 1, ambd and chatter blocks yield
        p = sa.PlayGroup()
        p.add_block("footsteps", [clip(1, 0, 100), clip(1, 1, 100), clip(1, 2, 100)])
        p.add_block("ambl0", [clip(2, 0, 1000, loop=True)])
        p.add_block("ambd0", [clip(3, 0, 300)])
        p.add_block("v_grunt", [clip(4, 0, 200)])
        p.add_block("v_grunt_c", [clip(9, 0, 400)])
        groups = {"common": pack_group([clip(5, 0, 50), clip(5, 1, 60), clip(5, 2, 70), clip(6, 0, 500)])[0], "script": dict(entries=[]), "a": pack_group([])[0]}
        rep = sa.runtime_report(groups, ["a"], p, {5, 6}, 10 ** 6, floor_perms={5: 1}, play_caps={1: 1})
        self.assertEqual(rep["a"]["total"], 100 + 1000 + 300 + 200 + 400 + 180 + 500)   # footstep perms 2-3 never load in gameplay (GAMEPLAY_FOOT_PERMS)
        self.assertEqual(rep["a"]["yield"], 300 + 400 + 130)                        # ambd0, chatter, response perms 2-3
        self.assertEqual(rep["a"]["blocks"], 300 + 400)                             # #53: the whole yielding blocks (the quality plan's A steps count them)
        self.assertIn("#define GAMEPLAY_FOOT_PERMS 1u", (ROOT / "src/level.c").read_text(encoding="utf-8"))
        self.assertEqual(rep["a"]["floor"], rep["a"]["total"] - rep["a"]["yield"])
        self.assertEqual(sa.AICA_POOL, 2048 * 1024 - 0x21100)



class ReencodeBeforeOverBudget(unittest.TestCase):
    def test_reencode_is_asked_first(self):
        """c40 2026-10-30: audio converted at an older plan's rates is over budget, the plan at the new rates fits: exit 2 (re-encode), not the over-budget error."""
        src = (Path(__file__).resolve().parents[1] / "tools" / "assets" / "sfx_areas.py").read_text(encoding="utf-8")
        first = src.index('if report["runtime_over_budget"] and status == "re-encode":')
        self.assertLess(first, src.index('sys.exit(f"sfx runtime residency exceeds'))
        self.assertIn("sys.exit(2)", src[first:first + 1200])

if __name__ == "__main__":
    unittest.main()
