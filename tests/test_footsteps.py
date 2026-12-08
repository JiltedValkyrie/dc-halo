"""Footsteps (docs/archive/audio/AUDIO.md, "Footsteps"): DCCB v4 plane/sheet materials, the DCN2 foot frame bytes, the footsteps.bin exporter, the
sfx play block and the C runtime (tests/footstep_test.c over src/footstep.c, collision_test.c --material over src/collision.c).
Synthetic fixtures only; the real-map checks skip when the maps are not built. Run: python -m unittest tests.test_footsteps"""
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
from tests import invader_defs   # the invader schema: a named skip before the first reader (a KeyError without the definitions)
INVADER = invader_defs.present()
if INVADER:
    import anim_lib as al   # noqa: E402
else:
    al = None
if INVADER:
    import convert_anims as ca   # noqa: E402
else:
    ca = None
if INVADER:
    import convert_collision as cc   # noqa: E402
else:
    cc = None
if INVADER:
    import export_footsteps as ef   # noqa: E402
else:
    ef = None

LEAF = 0x80000000
NONE = 0xFFFFFFFF


# ---------------------------------------------------------------------------------------------------------------------------
# a synthetic sbsp: reflexive 'collision materials' at 164, 'collision bsp' at 176, the bsp struct with nodes/planes/surfaces/edges/vertices
# ---------------------------------------------------------------------------------------------------------------------------
from tests import xiso_config   # HALO_XISO: a named skip on each class; the module imports without the disc
XISO = xiso_config.present()
def build_sbsp(types, planes, surfaces, nodes):
    """types: runtime physics material type per collision material index; planes: (a, b, c, d); surfaces: (plane index | flip bit,
    flags, material index, square size); nodes: (plane, back, front). Every surface is a square ring of 4 edges in z = 0."""
    blob = bytearray(512)

    def reserve(size):
        while len(blob) % 16:
            blob.append(0)
        at = len(blob)
        blob.extend(bytes(size))
        return at

    mat_at = reserve(20 * len(types))
    for k, t in enumerate(types):
        struct.pack_into("<h", blob, mat_at + 20 * k + 18, t)
    bsp_at = reserve(108)
    node_at = reserve(12 * len(nodes))
    for k, n in enumerate(nodes):
        struct.pack_into("<III", blob, node_at + 12 * k, *n)
    plane_at = reserve(16 * len(planes))
    for k, p in enumerate(planes):
        struct.pack_into("<4f", blob, plane_at + 16 * k, *p)
    surf_at = reserve(12 * len(surfaces))
    edge_at = reserve(24 * 4 * len(surfaces))
    vert_at = reserve(16 * 4 * len(surfaces))
    for s, (plane, flags, mat, size) in enumerate(surfaces):
        first = s * 4
        struct.pack_into("<IIBBh", blob, surf_at + 12 * s, plane, first, flags, 0, mat)
        corners = [(0, 0, 0), (size, 0, 0), (size, size, 0), (0, size, 0)]
        for i in range(4):
            struct.pack_into("<3f", blob, vert_at + 16 * (s * 4 + i), *corners[i])
            struct.pack_into("<6I", blob, edge_at + 24 * (s * 4 + i), s * 4 + i, s * 4 + (i + 1) % 4, first + (i + 1) % 4, first + (i + 3) % 4, s, NONE)
    struct.pack_into("<III", blob, 164, len(types), mat_at, 0)
    struct.pack_into("<III", blob, 176, 1, bsp_at, 0)
    struct.pack_into("<III", blob, bsp_at, len(nodes), node_at, 0)
    struct.pack_into("<III", blob, bsp_at + 12, len(planes), plane_at, 0)
    struct.pack_into("<III", blob, bsp_at + 60, len(surfaces), surf_at, 0)
    struct.pack_into("<III", blob, bsp_at + 72, 4 * len(surfaces), edge_at, 0)
    struct.pack_into("<III", blob, bsp_at + 84, 4 * len(surfaces), vert_at, 0)
    return bytes(blob), bsp_at


FLIP = 0x80000000
PLANES = [(0, 0, 1, 0),      # 0 floor: a 2x2 patch of type 7 and a 1x1 patch of type 2
          (1, 0, 0, 0),      # 1 wall: type 2 (not a floor)
          (0, 0, -1, 0),     # 2 faces down, but its surface carries the flip bit: a floor
          (0, 0, 1, 5),      # 3 no surface at all
          (0, 0, 1, 9),      # 4 floor: NONE area 25 beats type 3 area 4
          (0, 0, -1, 12),    # 5 a ceiling (unflipped, down facing) and a floor patch (flipped) of the same plane: the floor wins
          (0, 0, -1, 14)]    # 6 only a wall-ish/ceiling surface: used when nothing faces up
TYPES = [7, 2, 3, 99, -1]   # material index 0..4; 99 is out of range -> NONE; index 5 is out of the table -> NONE
SURFACES = [(0, 0, 0, 2), (0, 0, 1, 1),            # plane 0: 4 + 1
            (1, 0, 1, 3),                          # plane 1 (wall)
            (2 | FLIP, 0, 0, 2),                   # plane 2 flipped -> faces up
            (4, 0, 4, 5), (4, 0, 2, 2),            # plane 4: type -1 (NONE) 25 vs type 3 4
            (5, 0, 1, 2),                          # plane 5, faces down unflipped: ceiling, type 2
            (5 | FLIP, 0, 0, 1),                   # plane 5 flipped: faces up, type 7 area 1 -> the floor wins over the bigger ceiling
            (6, 0, 3, 2)]                          # plane 6: material type 99 -> NONE; only surface
NODES = [(0, NONE, LEAF)]


@unittest.skipUnless(XISO, xiso_config.REASON)
@unittest.skipUnless(INVADER, invader_defs.REASON)
class PlaneMaterialTests(unittest.TestCase):
    def setUp(self):
        self.blob, self.bsp = build_sbsp(TYPES, PLANES, SURFACES, NODES)
        self.types = cc.collision_material_types(self.blob)

    def test_types_outside_the_table_are_none(self):
        self.assertEqual(self.types, [7, 2, 3, cc.MATERIAL_NONE, cc.MATERIAL_NONE])

    def test_dominant_floor_material_per_plane(self):
        stats = {}
        table = cc.plane_materials(self.blob, self.bsp, self.types, stats)
        self.assertEqual(list(table), [7, 2, 7, cc.MATERIAL_NONE, cc.MATERIAL_NONE, 7, cc.MATERIAL_NONE])
        self.assertEqual((stats["planes"], stats["walkable_planes"], stats["mixed_walkable_planes"]), (7, 4, 2))
        # walkable: plane 0 (4 + 1), plane 2 (4), plane 4 (25 NONE + 4), plane 5 (1)
        self.assertEqual(stats["walkable_area"], {"2": 1.0, "3": 4.0, "7": 9.0, "255": 25.0})

    def test_a_tie_goes_to_the_lower_type(self):
        blob, bsp = build_sbsp([7, 2], [(0, 0, 1, 0)], [(0, 0, 0, 2), (0, 0, 1, 2)], [(0, NONE, LEAF)])
        self.assertEqual(list(cc.plane_materials(blob, bsp, cc.collision_material_types(blob))), [2])

    def test_dccb_v4_layout(self):
        stats = {}
        data, nn, pn = cc.convert(self.blob, stats)
        self.assertEqual((data[:4], struct.unpack_from("<III", data, 4)), (b"DCCB", (4, 1, 7)))
        base = 16 + 16 + pn * 16
        self.assertEqual(struct.unpack_from("<4I", data, base)[0], 0)        # no two-sided surface
        self.assertEqual(len(data), base + 16 + (pn + 3) // 4 * 4)
        self.assertEqual(list(data[base + 16:base + 16 + pn]), list(cc.plane_materials(self.blob, self.bsp, self.types)))
        self.assertEqual(stats["walkable_planes"], 4)

    def test_without_types_the_file_stays_version_3(self):
        data, nn, pn = cc.convert_bsp(self.blob, self.bsp)
        self.assertEqual(struct.unpack_from("<I", data, 4)[0], 3)
        self.assertEqual(len(data), 16 + 16 + pn * 16 + 16)                  # no table: door and scenery models are unchanged

    def test_two_sided_sheet_carries_its_material(self):
        blob, bsp = build_sbsp([7, 2], [(0, 0, 1, 0)], [(0, 1, 1, 2), (0, 0, 0, 2)], [(0, NONE, LEAF)])   # surface 0 is two-sided, type 2
        data, _, pn = cc.convert_bsp(blob, bsp, cc.collision_material_types(blob))
        base = 16 + 16 + pn * 16
        count = struct.unpack_from("<I", data, base)[0]
        self.assertEqual(count, 2)                                           # one square = two triangles
        for i in range(count):
            sheet = data[base + 16 + 80 * i:base + 16 + 80 * (i + 1)]
            self.assertEqual(struct.unpack_from("<I", sheet, 76)[0], 2)
        old, _, _ = cc.convert_bsp(blob, bsp)
        self.assertEqual(struct.unpack_from("<f", old, base + 16 + 76)[0], 0.0)   # version 3 keeps the 0.0 pad

    def test_c_loader_reads_the_python_files(self):
        compiler = shutil.which(os.environ.get("CC", "gcc"))
        if not compiler:
            self.skipTest("host compiler unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            exe = tmp / "collision_test.exe"
            subprocess.run([compiler, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Dmemalign(a,n)=malloc(n)", "-I" + str(ROOT / "src"),
                            "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/collision_test.c"),
                            str(ROOT / "src/collision.c"), "-lm", "-o", str(exe)], check=True)
            v4, v3 = tmp / "v4.dcc", tmp / "v3.dcc"
            v4.write_bytes(cc.convert(self.blob)[0])
            v3.write_bytes(cc.convert_bsp(self.blob, self.bsp)[0])
            for path, expect in ((v4, 7), (v3, 255)):
                run = subprocess.run([str(exe), "--material", str(path), "1", "1", "1", "-1", str(expect)], capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, f"{path.name}: {run.stdout}{run.stderr}")
            run = subprocess.run([str(exe), "--material", str(v4), "1", "1", "3", "2", "-1"], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, "a trace that stays above the floor must miss: " + run.stdout)


# ---------------------------------------------------------------------------------------------------------------------------
class Dep:
    def __init__(self, index):
        self.tag = type("T", (), {"index": index})()

    def __bool__(self):
        return True


def fake_foot(rows):
    """rows: {(event, material): snd tag} -> a foot node for foot_table"""
    effects = []
    for e in range(6):
        mats = [{"sound": Dep(rows[(e, m)]) if (e, m) in rows else None} for m in range(32)]
        effects.append({"materials": mats})
    return {"effects": effects}


@unittest.skipUnless(XISO, xiso_config.REASON)
@unittest.skipUnless(INVADER, invader_defs.REASON)
class ExporterTests(unittest.TestCase):
    def test_vehicle_foot_roundtrip(self):
        got = ef.read_footsteps(vehicle_fixture())
        self.assertEqual(got["vehicle_foot"], 2)
        self.assertEqual(got["feet"][2][0][28], 7)
        self.assertEqual(got["snds"][7], (3000, 0))
        self.assertEqual(got["snd_ext"][7], (20, 16, 255))
        self.assertEqual(got["snd_ext"][0], (0, 0, 128))   # a biped sound: no distances, the gain at scale 1 equals its gain
        self.assertEqual(ef.read_footsteps(fixture())["vehicle_foot"], ef.NO_FOOT)

    def test_vehicle_table_keeps_only_the_water_row(self):
        effects = [{"materials": [{"sound": None} for _ in range(32)]} for _ in range(11)]
        for e, m, tag in ((9, 28, 1789), (9, 0, 50), (9, 3, 51), (10, 28, None), (10, 2, 52)):
            if tag:
                effects[e]["materials"][m]["sound"] = type("D", (), {"tag": type("T", (), {"index": tag})()})()
        table = ef.vehicle_table({"effects": effects}, {28, 0, 3, 2})
        self.assertEqual(table[0][28], 1789)
        self.assertEqual([row.count(None) for row in table], [30, 32, 32, 32, 32, 32])   # event 9 water and dirt; event 10 has none on water, dirt or sand here
        self.assertEqual((table[0][0], table[0][3], table[0][2]), (50, None, None))   # snow (3) and stone (2) are never vehicle rows
        self.assertEqual(ef.vehicle_table({"effects": effects}, {3, 2})[0], [None] * 32)   # a map whose floors have no water or dirt: no vehicle sound

    def test_material_sets_per_bsp(self):
        with tempfile.TemporaryDirectory() as tmp:
            for name, area in (("b30a", {"28": 990.0, "1": 10.0}), ("b30b", {"7": 980.0, "9": 20.0})):
                (Path(tmp) / f"{name}.materials.json").write_text(json.dumps({"walkable_area": area}), encoding="utf-8")
            sets = ef.material_sets(tmp)
        self.assertEqual(sets["b30a"], {28, 1})
        self.assertEqual(sets["b30b"], {7, 9})

    def test_file_roundtrip(self):
        table = [[ef.NO_SND] * 32 for _ in range(6)]
        table[1][7], table[3][7] = 0, 1
        clips = [(i, 0, i + 1, i + 2) for i in range(16)]
        data = ef.pack_footsteps([table, table], [(500, 1), (600, 0)], [(1001, 128), (1003, 255)], 0, (1.5, 5.0, 8.0, 0.6, 1.0), clips)
        self.assertEqual(len(data), ef.HEADER_SIZE + 2 * ef.FOOT_SIZE + 2 * ef.BIPD_SIZE + 2 * ef.SND_SIZE)
        got = ef.read_footsteps(data)
        self.assertEqual((got["feet"], got["bipds"], got["snds"], got["player_foot"]), ([table, table], [(500, 1), (600, 0)], [(1001, 128), (1003, 255)], 0))
        self.assertEqual([tuple(c) for c in got["clips"]], clips)
        for have, want in zip(got["landing"], (1.5, 5.0, 8.0, 0.6, 1.0)):
            self.assertAlmostEqual(have, want, places=5)
        with self.assertRaises(ValueError):
            ef.read_footsteps(data[:-1])
        with self.assertRaises(ValueError):
            ef.read_footsteps(b"XXXX" + data[4:])

    def test_clip_index_matches_the_runtime_layout(self):
        self.assertEqual([ef.clip_index(s, a, d) for s in (0, 1) for a in (0, 1) for d in range(4)], list(range(16)))

    def test_player_clips_from_the_graph(self):
        rows = {}
        for seat in ef.SEATS:
            for cls in ("unarmed", "pistol", "rifle", "missile"):
                for d in ef.DIRECTIONS:
                    rows[f"{seat} {cls} move-{d}"] = (20, 0, 3, 9)
        rows["crouch pistol move-left"] = (20, 0, 3, 10)
        del rows["stand unarmed move-back"]
        clips, problems, notes = ef.player_clips(rows)
        self.assertEqual(len(clips), 16)
        self.assertEqual(clips[ef.clip_index(0, 1, 2)], (20, 0, 3, 9))
        self.assertEqual(clips[ef.clip_index(0, 0, 1)], (0, 0, 0, 0))                 # missing -> no footsteps
        self.assertEqual(clips[ef.clip_index(1, 1, 2)], (20, 0, 3, 9))                # the rifle row wins over the one frame off pistol
        self.assertEqual(len(problems), 1)
        self.assertEqual(len(notes), 1)

    def test_antr_clips_reads_the_foot_bytes(self):
        count_off, anim_off = al.RF["animations"][0], 1024
        blob = bytearray(anim_off + 2 * al.ANIM_SIZE)
        struct.pack_into("<III", blob, count_off, 2, anim_off, 0)
        for k, (name, frames, loop, left, right) in enumerate([("stand rifle move-front", 20, 0, 0, 10), ("turn", 7, 3, 4, 8)]):
            b = anim_off + al.ANIM_SIZE * k
            blob[b:b + len(name)] = name.encode()
            struct.pack_into("<H", blob, b + al.AF["frame count"][0], frames)
            struct.pack_into("<H", blob, b + al.AF["loop frame index"][0], loop)
            blob[b + al.AF["left foot frame index"][0]] = left
            blob[b + al.AF["right foot frame index"][0]] = right
        self.assertEqual(ef.antr_clips(bytes(blob)), {"stand rifle move-front": (20, 0, 0, 10), "turn": (7, 3, 4, 8)})

    def test_material_set(self):
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            (d / "a.materials.json").write_text(json.dumps({"walkable_area": {"7": 986.0, "6": 12.0, "5": 2.0, "255": 5000.0, "9": 0.1}}))
            (d / "b.materials.json").write_text(json.dumps({"walkable_area": {"7": 30.0, "0": 3.0, "2": 0.2}}))   # 0: 9% but 3 wu^2 < 4
            kept, share = ef.material_set(d)
            # a: 7 is 98%, 6 is 1.2% (kept), 5 is 0.2% (out), 9 is nothing; the NONE area does not count. b: 0 is 9% of a 33 wu^2 BSP
            # but only 3 wu^2 (out), 2 is 0.6%
            self.assertEqual(kept, {7, 6})
            self.assertAlmostEqual(share[7], 0.986, places=2)
            self.assertAlmostEqual(share[0], 3.0 / 33.2, places=3)
        with tempfile.TemporaryDirectory() as d, self.assertRaises(SystemExit):
            ef.material_set(d)

    def test_foot_table_adds_materials_that_share_a_sound(self):
        foot = fake_foot({(1, 7): 301, (1, 6): 302, (1, 5): 302, (1, 2): 303, (1, 31): 301, (0, 7): 310, (4, 7): 311, (3, 7): 312})
        table = ef.foot_table(foot, (1, 3), {7, 6}, None)
        self.assertEqual(table[1][7], 301)
        self.assertEqual(table[1][6], 302)
        self.assertEqual(table[1][5], 302)             # hollow metal shares thin metal's grating: free
        self.assertEqual(table[1][31], 301)            # ice shares thick metal's sound
        self.assertIsNone(table[1][2])                 # stone has its own sound and is not kept
        self.assertIsNone(table[0][7])                 # walk was not asked for
        self.assertIsNone(table[4][7])
        self.assertEqual(table[3][7], 312)

    def test_merge_blocks_keeps_other_exporters_blocks(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "sfx" / "play_blocks.json"
            ef.merge_blocks(path, {"name": "footsteps", "bsps": None, "entries": [{"tag": 1, "max_perms": 3}]})
            data = json.loads(path.read_text())
            data["blocks"].append({"name": "ambl0", "bsps": ["a"], "entries": []})
            path.write_text(json.dumps(data))
            ef.merge_blocks(path, {"name": "footsteps", "bsps": None, "entries": [{"tag": 2, "max_perms": 3}]})
            blocks = {b["name"]: b for b in json.loads(path.read_text())["blocks"]}
            self.assertEqual(sorted(blocks), ["ambl0", "footsteps"])
            self.assertEqual(blocks["footsteps"]["entries"], [{"tag": 2, "max_perms": 3}])

    def test_drop_block_removes_only_the_footsteps_block(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "sfx" / "play_blocks.json"
            ef.drop_block(path, "footsteps")   # no file: nothing to do
            self.assertFalse(path.exists())
            ef.merge_blocks(path, {"name": "footsteps", "bsps": None, "entries": [{"tag": 1, "max_perms": 3}]})
            ef.merge_blocks(path, {"name": "ambl0", "bsps": ["a"], "entries": []})
            ef.drop_block(path, "footsteps")
            self.assertEqual([b["name"] for b in json.loads(path.read_text())["blocks"]], ["ambl0"])

    def test_sfx_builder_accepts_the_block(self):
        import importlib.util
        spec = importlib.util.spec_from_file_location("sfx_areas", ROOT / "tools/assets/sfx_areas.py")
        sa = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(sa)
        with tempfile.TemporaryDirectory() as d:
            base = Path(d)
            sfx_bin = bytes(range(256)) * 8
            by_tag = {1001: [dict(offset=64 * i, size=40, rate=11025, channels=1, samples=80, sound=1, perm=i, gain=1.0) for i in range(5)],
                      1003: [dict(offset=512, size=40, rate=11025, channels=1, samples=80, sound=2, perm=0, gain=1.0)]}
            (base / "play_blocks.json").write_text(json.dumps({"blocks": [{"name": "footsteps", "bsps": None, "entries": [
                {"tag": 1001, "max_perms": ef.MAX_PERMS}, {"tag": 1003, "max_perms": ef.MAX_PERMS}]}]}))
            play = sa.PlayGroup()
            sa.load_play_blocks(base / "play_blocks.json", base, by_tag, sfx_bin, play)
            self.assertEqual([(b["name"], b["count"], b["bsps"]) for b in play.blocks], [("footsteps", ef.MAX_PERMS + 1, None)])
            self.assertEqual(play.tags, {1001, 1003})


# ---------------------------------------------------------------------------------------------------------------------------
def fixture():
    """The footsteps.bin the C test reads: foot 0 = the player's (cyborg: gain 0.5), foot 1 = an alien (gain 1.0, run only).
    snd tags: walk 1000, run 1001, shuffle 1003, jump 1004, land 1005, dirt run 1010, alien run 2001."""
    snds = [(1000, 128), (1001, 128), (1003, 128), (1004, 128), (1005, 128), (1010, 128), (2001, 255)]
    cyborg = [[ef.NO_SND] * 32 for _ in range(6)]
    for event, snd in ((0, 0), (1, 1), (3, 2), (4, 3), (5, 4)):
        cyborg[event][7] = snd
    cyborg[1][0] = 5
    alien = [[ef.NO_SND] * 32 for _ in range(6)]
    alien[1][7] = 6
    clips = [(0, 0, 0, 0)] * 16
    clips[ef.clip_index(0, 0, 0)] = (20, 0, 11, 1)     # stand unarmed front
    clips[ef.clip_index(0, 1, 0)] = (20, 0, 0, 10)     # stand armed front: the left foot on frame 0
    clips[ef.clip_index(0, 1, 1)] = (5, 2, 3, 4)       # back: loops to frame 2
    clips[ef.clip_index(0, 1, 2)] = (20, 0, 17, 8)
    clips[ef.clip_index(0, 1, 3)] = (20, 0, 8, 17)
    clips[ef.clip_index(1, 0, 0)] = (6, 0, 1, 2)       # crouch unarmed front: consecutive foot frames
    clips[ef.clip_index(1, 1, 0)] = (30, 0, 29, 15)
    return ef.pack_footsteps([cyborg, alien], [(500, 1), (600, 0)], snds, 0, (1.5, 5.0, 8.0, 0.6, 1.0), clips)


def vehicle_fixture():
    """The fixture plus the vehicle foot (foot 2): event 9 on water (28) plays tag 3000, gain 0 at scale 0 and 1 at scale 1, 2.0 .. 8.0 wu; event 10 none."""
    snds = [(1000, 128), (1001, 128), (1003, 128), (1004, 128), (1005, 128), (1010, 128), (2001, 255), (3000, 0, 20, 16, 255), (3001, 0, 20, 16, 255)]
    cyborg = [[ef.NO_SND] * 32 for _ in range(6)]
    cyborg[1][7] = 1
    vehicle = [[ef.NO_SND] * 32 for _ in range(6)]
    vehicle[0][28] = 7
    vehicle[0][0] = 8
    vehicle[1][1] = 8
    return ef.pack_footsteps([cyborg, cyborg, vehicle], [(500, 1)], snds, 0, (1.5, 5.0, 8.0, 0.6, 1.0), [(0, 0, 0, 0)] * 16, vehicle_foot=2)


def dcn2_fixture():
    """A DCN2 with three clips baked by convert_anims.bake_values: foot frames 3/17, 0/9 and none."""
    clips = []
    for name, left, right in (("stand rifle move-front", 3, 17), ("stand pistol move-front", 0, 9), ("stand idle", 0, 0)):
        a = al.Anim()
        a.name, a.type, a.frames, a.loop, a.next, a.data = name, 0, 20, 0, -1, True
        a.rot = np.zeros((20, 1, 4), np.float32)
        a.rot[..., 3] = 1
        a.pos, a.scale = np.zeros((20, 1, 3), np.float32), np.ones((20, 1), np.float32)
        if left or right:
            a.left_foot, a.right_foot = left, right
        clips.append(a)
    return ca.bake_values([("root", -1)], clips)[0]


@unittest.skipUnless(XISO, xiso_config.REASON)
@unittest.skipUnless(INVADER, invader_defs.REASON)
class DcnFootBytesTests(unittest.TestCase):
    def test_bake_writes_the_foot_bytes_and_keeps_the_layout(self):
        blob = dcn2_fixture()
        table = 64 + ((1 * 2 + 3) & ~3)
        rows = [struct.unpack_from("<32sHHhHIBBH", blob, table + 48 * i) for i in range(3)]
        self.assertEqual([(r[6], r[7], r[8]) for r in rows], [(3, 17, 0), (0, 9, 0), (0, 0, 0)])
        self.assertEqual([(r[1], r[2], r[3], r[4]) for r in rows], [(20, 0, -1, 0)] * 3)
        self.assertEqual(rows[0][0].rstrip(b"\0"), b"stand rifle move-front")


@unittest.skipUnless(XISO, xiso_config.REASON)
@unittest.skipUnless(INVADER, invader_defs.REASON)
class VehicleWiringTests(unittest.TestCase):
    def test_level_calls_the_vehicle_foot_after_the_effect(self):
        text = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn("footstep_vehicle(ev.event, ev.material, ev.scale, ev.pos);", text)
        self.assertIn('"TYRE snd: %s', text)

    def test_exporter_keeps_the_vehicle_foot_out_of_the_foot_list(self):
        """export_matfx.py appends the vehicle foot to its own table: footsteps.json `feet` must not list it (the foot order test in test_matfx)."""
        text = (ROOT / "tools/assets/export_footsteps.py").read_text(encoding="utf8")
        self.assertIn('"feet": [feet[i][0].path for i in order]', text)
        self.assertEqual(ef.VEHICLE_MATERIALS, {28, 0, 1})   # water_tires and dirt_skid; water_driving (snow, ice) is never loaded
        self.assertEqual(ef.VEHICLE_DIRT_MAPS, {"c10"})   # dirt_skid on c10 only (the lead, 2026-10-24)
        self.assertEqual(ef.VEHICLE_EVENTS, (9, 10))


@unittest.skipUnless(XISO, xiso_config.REASON)
@unittest.skipUnless(INVADER, invader_defs.REASON)
class RuntimeTests(unittest.TestCase):
    def test_footstep_runtime_on_the_host(self):
        compiler = shutil.which(os.environ.get("CC", "gcc"))
        if not compiler:
            self.skipTest("host compiler unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            good = fixture()
            (tmp / "good.bin").write_bytes(good)
            (tmp / "truncated.bin").write_bytes(good[:-3])
            bad = bytearray(good)
            bad[ef.HEADER_SIZE:ef.HEADER_SIZE + 2] = struct.pack("<H", 99)          # a sound index past the table
            (tmp / "bad_index.bin").write_bytes(bytes(bad))
            (tmp / "dcn2.bin").write_bytes(dcn2_fixture())
            (tmp / "vehicle.bin").write_bytes(vehicle_fixture())
            exe = tmp / "footstep_test.exe"
            subprocess.run([compiler, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"),
                            "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/footstep_test.c"), str(ROOT / "src/footstep.c"),
                            str(ROOT / "src/spatial.c"), str(ROOT / "src/anim.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)],
                           check=True, cwd=ROOT)
            run = subprocess.run([str(exe), "good.bin", "truncated.bin", "bad_index.bin", "dcn2.bin", "vehicle.bin"], capture_output=True, text=True, cwd=tmp)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("footstep_test: ok", run.stdout)


ASSETS = ROOT / "assets_build" / "a10"


@unittest.skipUnless(XISO, xiso_config.REASON)
@unittest.skipUnless(INVADER, invader_defs.REASON)
class GainOnceTests(unittest.TestCase):
    """#258 (her b12: "I often don't hear my footsteps"): the snd!'s gain modifier is applied ONCE, by the sfx index entry (sfx_areas.py, sfx.c
    sfx_play_entry); the footsteps.bin gain bytes hold the scale value only (OpenCE sound_manager.c :2332-2392)."""
    def test_the_gain_byte_is_the_scale_value_only(self):
        self.assertEqual(ef.snd_gains({"random gain modifier": 0.5, "zero gain modifier": 1.0, "one gain modifier": 1.0}), (255, 255))   # a cyborg step: was 128
        self.assertEqual(ef.snd_gains({"random gain modifier": 0.2, "zero gain modifier": 0.0, "one gain modifier": 0.75}), (0, 191))   # a slip sound by speed

    def test_the_exporter_never_multiplies_the_gain_modifier_in(self):
        src = (ROOT / "tools" / "assets" / "export_footsteps.py").read_text(encoding="utf-8")
        body = src[src.index("    snd_rows, sound_tags = [], []"):src.index("    index = {row[0]: i for i, row in enumerate(snd_rows)}")]
        self.assertIn("gain, gain_one = snd_gains(node)", body)
        self.assertNotIn("random gain modifier", body)
        self.assertIn('node["random gain modifier"]', (ROOT / "tools" / "assets" / "sfx_areas.py").read_text(encoding="utf-8"))   # the one place it is applied
        self.assertIn("vol mean %lu", (ROOT / "src" / "footstep.c").read_text(encoding="utf-8"))   # the FOOT PLAYER proof row: 255 after the fix, 128 before

    def test_real_cyborg_steps(self):
        try:
            import halotags as ht
            m = ht.load_map("a10")
        except Exception as e:   # no retail map in this tree
            self.skipTest(f"a10 tags not readable: {e}")
        steps = [t for t in m.find("snd!") if "footsteps\\cyborg\\" in t.path and t.path.endswith(("walk", "run"))]
        self.assertGreater(len(steps), 10)
        for t in steps:
            self.assertEqual(float(t.node["random gain modifier"]), 0.5, t.path)   # the index's 0.5
            self.assertEqual(ef.snd_gains(t.node), (255, 255), t.path)              # nothing more here


@unittest.skipUnless(XISO, xiso_config.REASON)
@unittest.skipUnless((ASSETS / "sfx" / "footsteps.bin").exists() and (ASSETS / "footsteps.json").exists(), "a10 footsteps not exported")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class A10Tests(unittest.TestCase):
    def test_exported_file_is_consistent(self):
        got = ef.read_footsteps((ASSETS / "sfx" / "footsteps.bin").read_bytes())
        report = json.loads((ASSETS / "footsteps.json").read_text())
        self.assertEqual(got["player_foot"], 0)
        self.assertEqual(len(got["feet"]), len(report["feet"]))
        self.assertTrue(all(0 <= foot < len(got["feet"]) for _, foot in got["bipds"]))
        self.assertGreaterEqual(len([c for c in got["clips"] if c[0]]), 8)         # the stand/crouch armed and unarmed clips
        used = {s for foot in got["feet"] for row in foot for s in row if s != ef.NO_SND}
        self.assertEqual(used, set(range(len(got["snds"]))))                        # every sound row is referenced
        blocks = {b["name"]: b for b in json.loads((ASSETS / "sfx" / "play_blocks.json").read_text())["blocks"]}
        self.assertEqual({e["tag"] for e in blocks["footsteps"]["entries"]}, {t for t, _ in got["snds"]})
        self.assertIsNone(blocks["footsteps"]["bsps"])
        self.assertEqual(struct.unpack_from("<I", (ASSETS / "bsp" / "a10a.dcc").read_bytes(), 4)[0], 4)

    def test_a10_graphs_carry_foot_frames(self):
        pak = (ASSETS / "anims.pak").read_bytes()
        count = struct.unpack_from("<I", pak, 4)[0]
        found = 0
        for i in range(count):
            key, off, size = struct.unpack_from("<III", pak, 8 + 12 * i)
            if key & 0xF0000000 != 0x80000000 or pak[off:off + 4] != b"DCN2":
                continue
            nodes, anims = struct.unpack_from("<HH", pak, off + 4)
            table = off + 64 + ((nodes * 2 + 3) & ~3)
            for k in range(anims):
                name, frames, loop, nxt, kind, data, left, right, spare = struct.unpack_from("<32sHHhHIBBH", pak, table + 48 * k)
                if name.rstrip(b"\0").endswith(b"move-front") and name.startswith(b"stand ") and (left or right):
                    found += 1
        self.assertGreater(found, 0, "no stand move-front clip with foot frames: run convert_anims.py")


if __name__ == "__main__":
    unittest.main()
