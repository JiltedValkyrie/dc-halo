"""Map editor core (tools/mapeditor: paths, formats, catalog, timeline): synthetic format and event-semantics tests, plus
checks against the real assets_build/a10 output that skip cleanly when it is missing. Headless, numpy only.

Set MAPEDITOR_TEST_OUT to a folder to keep the rendered PNG contact sheets the model tests make."""
import json
import math
import os
import random
import struct
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.mapeditor import formats as F  # noqa: E402
from tools.mapeditor import paths as P  # noqa: E402
from tools.mapeditor import catalog as K  # noqa: E402
from tools.mapeditor.timeline import CutsceneTimeline, CameraState  # noqa: E402

bi = F.bi
cbm = F.cbm
ASSETS = ROOT / "assets_build" / "a10"
HAVE_ASSETS = all((ASSETS / f).exists() for f in ("models.pak", "bitmaps.pak", "tags.pak", "campaign/inventory.json",
                                                    "bsp/bsp_index.json"))
HAVE_CINEMATICS = (ASSETS / "campaign/cinematics.bin").exists()
real = unittest.skipUnless(HAVE_ASSETS, "assets_build/a10 not built")
real_cinematics = unittest.skipUnless(HAVE_ASSETS and HAVE_CINEMATICS, "cinematics.bin not built")
_CATALOG = None


def catalog():
    global _CATALOG
    if _CATALOG is None:
        _CATALOG = K.Catalog.open(ROOT)
    return _CATALOG


def out_dir():
    d = os.environ.get("MAPEDITOR_TEST_OUT")
    if d:
        Path(d).mkdir(parents=True, exist_ok=True)
    return d


# ------------------------------------------------------------------------------------------------------ gameplay layers
class GameplayLayerTests(unittest.TestCase):
    """tools/mapeditor/gameplay.py on a synthetic DCAM package written with convert_campaign's own structs."""

    def package(self):
        from tools.mapeditor import ensure_asset_tools
        ensure_asset_tools()
        import convert_campaign as cc
        name = lambda s: s.encode().ljust(32, b"\0")  # noqa: E731
        volume = struct.pack("<32s15f", name("hall"), 10, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 4, 2, 3)
        switch = struct.pack("<3I", 0, 0, 1)
        points = [struct.pack("<32s5fI", name("flag_a"), 1, 2, 0, 0.5, 0, 0xFFFFFFFF),
                  struct.pack("<32s5fI", name("__start_0"), 0, 0, 0, 0, 0, 0)]
        wps = [3, 0, 0, 6, 0, 0] + [0] * 18
        spawns = [struct.pack(cc.SPAWN_ROW, 0, 0, 0, 0xFFFFFFFF, 208, 207, 0, 2, 2, 5, 5, 0, 1.0, 2, *wps, 0),
                  struct.pack(cc.SPAWN_ROW, 1, 0, 1, 0xFFFFFFFF, 2000, 2001, 1, 1, 1, 50, 5, 0, 0.0, 0, *[0] * 24, cc.SPAWN_FLAG_DISABLED)]
        # DOOR_ROW: a type-door machine (0) in power group 0, ungrouped position, tag velocities, bound sphere, no graph
        door = struct.pack(cc.DOOR_ROW, 2, 900, 0xFFFFFFFF, 1 | 2, 7, 7, 0, 0, 0.6, 1.8, 0, 1,
                           0, 0, 0, 0, 0, 0xFFFFFFFF, 0.0417, 0.0, 0.0417, 0.1667, 0.0, 0.0, 0.0, 45,
                           0.0, 0.0, 0.55, 0.9, 0.0, 0xFFFFFFFF)
        groups = [struct.pack(cc.GROUP_ROW, name("ship_power"), 1.0, 0)]
        tracks = [struct.pack("<3I32s", 0, 4, 1, name("mission_a"))]
        instr = [struct.pack("<4If", cc.OPS["wait"], 0, 1, 0, -1), struct.pack("<4If", cc.OPS["event"], cc.EVENT["spawn"], 0, 0, 0),
                 struct.pack("<4If", cc.OPS["event"], cc.EVENT["checkpoint"], 0, 0, 0), struct.pack("<4If", cc.OPS["end"], 0, 0, 0, 0)]
        preds = [struct.pack("<2If", cc.PRED["volume"], 0, 0)]
        globs = [struct.pack("<f", 0)] * 128
        parts = [[volume], [switch], points, spawns, [door], tracks, instr, preds, globs]
        return cc.pack_package(parts, groups, 0)   # DCAM 7: the spawn rows packed, their waypoints in the table after the groups

    def test_read_package_and_entities(self):
        from tools.mapeditor import ensure_asset_tools
        ensure_asset_tools()
        import convert_campaign as cc
        from tools.mapeditor import gameplay as G
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "a10.dccp"
            path.write_bytes(self.package())
            pkg = cc.read_package(path)
        self.assertEqual((pkg["version"], len(pkg["spawns"]), len(pkg["volumes"]), len(pkg["instructions"])), (cc.VERSION, 2, 1, 4))
        self.assertEqual((len(pkg["doors"][0]), pkg["groups"][0][1:]), (32, (1.0, 0)))
        self.assertEqual(pkg["spawns"][1][-1], cc.SPAWN_FLAG_DISABLED)
        audit = {"spawns": [{"id": 0, "encounter": "cryo", "squad": "grunts", "unit": "characters\\grunt\\grunt", "model": 208, "bsp": 0},
                            {"id": 1, "encounter": "cryo", "squad": "marines", "unit": "characters\\marine\\marine", "model": 2000, "bsp": 1}]}
        inv = {"encounters": [{"name": "cryo", "squads": [{"name": "grunts"}, {"name": "marines"}]}],
               "object names": [{"name": "a"}, {"name": "b"}, {"name": "door_1"}]}
        boxes = {0: ((-1, -1, -1), (20, 20, 20)), 1: ((40, -1, -1), (60, 20, 20))}
        inside = lambda p: [b for b, (lo, hi) in boxes.items() if all(lo[i] - 0.5 <= p[i] <= hi[i] + 0.5 for i in range(3))]  # noqa: E731
        ents = G.build_entities(pkg, audit, inv, ["a10a", "a10b"], inside, {208: "characters\\grunt\\grunt"})
        by = {e.key: e for e in ents}
        self.assertEqual(set(by), {"gp:spawn:0", "gp:spawn:1", "gp:volume:0", "gp:point:0", "gp:point:1", "gp:door:0",
                                   "gp:event:1", "gp:event:2"})
        s0 = by["gp:spawn:0"]
        self.assertEqual((s0.source, s0.kind, s0.model_tag, s0.bsp, s0.marker.layer, s0.marker.group), ("gameplay", "spawn", 208, 0, "encounters", ("cryo", "grunts")))
        self.assertEqual(s0.marker.points, ((3.0, 0.0, 0.0), (6.0, 0.0, 0.0)))
        self.assertEqual(s0.marker.color, G.COLOR["covenant"])
        self.assertIn("grunt", s0.label)
        self.assertEqual(dict(by["gp:spawn:1"].marker.details)["In the baked package"], "disabled")
        v = by["gp:volume:0"]
        self.assertEqual(v.position, (12.0, 1.0, 1.5))                              # origin + half extent (unit axes)
        self.assertEqual(v.marker.bsps, (0,))
        self.assertEqual(v.marker.switch, (0, 1))
        self.assertEqual(dict(v.marker.details)["Used by tracks"], "mission_a")
        np.testing.assert_allclose(v.matrix()[:3, 3], [10, 0, 0])
        np.testing.assert_allclose(v.matrix()[:3, :3], np.eye(3))
        self.assertEqual(by["gp:point:1"].kind, "start")
        self.assertEqual(by["gp:point:0"].bsp, 0)                                   # NONE in the package: by the chunk boxes
        d = by["gp:door:0"]
        self.assertEqual((d.label, d.marker.text), ("door_1", "DOOR"))
        details = dict(d.marker.details)
        self.assertEqual((details["Type"], details["Automatic"]), ("door", "yes"))
        self.assertIn("power ship_power (initial 1.00), position none", details["Groups"])
        np.testing.assert_allclose(d.marker.lmax, (0.6, 0.6, 1.8), rtol=1e-6)
        e1, e2 = by["gp:event:1"], by["gp:event:2"]
        self.assertEqual((dict(e1.marker.details)["Event"], e1.position), ("spawn", (5.0, 5.0, 0.0)))    # at the encounter's first spawn
        self.assertEqual((dict(e2.marker.details)["Event"], e2.position), ("checkpoint", (5.0, 5.0, 0.0)))  # the track's last anchor
        self.assertEqual(G.pickup_kind("powerups\\health pack\\health pack"), "health pack")
        self.assertEqual(G.pickup_kind("weapons\\assault rifle\\assault rifle"), "assault rifle")
        self.assertEqual(G.pickup_kind("weapons\\assault rifle\\assault rifle ammo"), "rifle ammo")
        self.assertIsNone(G.pickup_kind("weapons\\needler\\needler"))

    @real
    def test_real_package_layers(self):
        cat = catalog()
        ents = cat.gameplay()
        layers = {e.marker.layer for e in ents}
        self.assertEqual(layers, {"encounters", "triggers", "events", "doors", "starts", "skulls"})
        spawns = [e for e in ents if e.kind == "spawn"]
        self.assertTrue(200 < len(spawns) < 513)
        self.assertTrue(all(e.model_tag in cat.models for e in spawns))
        per_bsp = {b: len(cat.gameplay(b)) for b in range(len(cat.bsp_names))}
        self.assertTrue(all(n > 0 for n in per_bsp.values()), per_bsp)


# ------------------------------------------------------------------------------------------------------ rotation maths
def opence_matrix_rows(yaw, pitch, roll):
    """Independent transcription of source/math/matrix_math.c:656-686 (rows: forward, left, up)."""
    cr, sr, cp, sp, cy, sy = math.cos(roll), math.sin(roll), math.cos(pitch), math.sin(pitch), math.cos(yaw), math.sin(yaw)
    n = [[0.0] * 3 for _ in range(3)]
    n[0][0] = cy * cp
    n[0][1] = sy * cr - cy * (sp * sr)
    n[0][2] = cy * (sp * cr) + sy * sr
    n[1][0] = -(sy * cp)
    n[1][1] = sy * (sp * sr) + cy * cr
    n[1][2] = cy * sr - sy * (sp * cr)
    n[2][0] = -sp
    n[2][1] = -(cp * sr)
    n[2][2] = cp * cr
    return np.array(n)


def level_c_rotation(yaw, pitch, roll):
    """src/level.c:1299 rotation() as a column-vector matrix (row-major r)."""
    cy, sy, cp, sp, cr, sr = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch), math.cos(roll), math.sin(roll)
    return np.array([[cy * cp, cy * sp * sr - sy * cr, cy * sp * cr + sy * sr],
                     [sy * cp, sy * sp * sr + cy * cr, sy * sp * cr - cy * sr],
                     [-sp, cp * sr, cp * cr]])


class RotationConvention(unittest.TestCase):
    ANGLES = [(0.0, 0.0, 0.0), (0.7, 0.0, 0.0), (0.0, 0.4, 0.0), (0.0, 0.0, 0.5), (1.2, -0.3, 0.25), (-2.5, 0.6, -1.1)]

    def test_transform_point_is_x_forward_plus_y_left_plus_z_up(self):
        """matrix4x3_transform_point (matrix_math.c:762-781): p' = x*forward + y*left + z*up, rows of the C matrix."""
        for a in self.ANGLES:
            n = opence_matrix_rows(*a)
            m = F.opence_rotation(*a)
            for p in ((1, 0, 0), (0, 1, 0), (0, 0, 1), (0.3, -2.0, 5.0)):
                expected = p[0] * n[0] + p[1] * n[1] + p[2] * n[2]
                np.testing.assert_allclose(m @ p, expected, atol=1e-12)

    def test_pure_yaw_turns_counter_clockwise(self):
        m = F.opence_rotation(math.pi / 2, 0, 0)
        np.testing.assert_allclose(m @ (1, 0, 0), (0, 1, 0), atol=1e-12)      # forward turns to +Y (left of +X)
        np.testing.assert_allclose(m @ (0, 0, 1), (0, 0, 1), atol=1e-12)

    def test_pitch_and_roll_directions_pinned(self):
        # OpenCE: positive pitch raises forward, positive roll tips up toward -left (to the right)
        np.testing.assert_allclose(F.opence_rotation(0, 0.5, 0) @ (1, 0, 0), (math.cos(0.5), 0, math.sin(0.5)), atol=1e-12)
        np.testing.assert_allclose(F.opence_rotation(0, 0, 0.5) @ (0, 0, 1), (0, -math.sin(0.5), math.cos(0.5)), atol=1e-12)

    def test_is_a_proper_rotation(self):
        for a in self.ANGLES:
            m = F.opence_rotation(*a)
            np.testing.assert_allclose(m.T @ m, np.eye(3), atol=1e-12)
            self.assertAlmostEqual(float(np.linalg.det(m)), 1.0, places=12)

    def test_angles_round_trip(self):
        for a in self.ANGLES:
            back = F.rotation_to_angles(F.opence_rotation(*a))
            np.testing.assert_allclose(F.opence_rotation(*back), F.opence_rotation(*a), atol=1e-9)

    def test_differs_from_level_c_rotation_for_pitch(self):
        """Known mismatch (finding 'rotation'): src/level.c rotation() agrees for yaw only, differs in pitch sign and
        composition. The editor uses OpenCE; this pins that the two are NOT interchangeable."""
        np.testing.assert_allclose(level_c_rotation(0.8, 0, 0), F.opence_rotation(0.8, 0, 0), atol=1e-12)
        self.assertGreater(np.abs(level_c_rotation(0, 0.5, 0) - F.opence_rotation(0, 0.5, 0)).max(), 0.5)
        self.assertGreater(np.abs(level_c_rotation(0.3, 0.4, 0.5) - F.opence_rotation(0.3, 0.4, 0.5)).max(), 0.1)

    def test_entity_matrix_uses_opence_with_scale_and_position(self):
        e = K.Entity("k", "placement", "x", "scenery", 1, "m", (1.0, 2.0, 3.0), (0.3, 0.4, 0.5), scale=2.0)
        m = e.matrix()
        np.testing.assert_allclose(m[:3, :3], F.opence_rotation(0.3, 0.4, 0.5) * 2.0, atol=1e-12)
        np.testing.assert_allclose(m[:3, 3], (1, 2, 3))
        np.testing.assert_allclose(m[3], (0, 0, 0, 1))
        np.testing.assert_allclose(m @ (1, 0, 0, 1), np.r_[(1, 2, 3) + 2.0 * F.opence_rotation(0.3, 0.4, 0.5)[:, 0], 1])

    def test_shown_as(self):
        e = K.Entity("k", "placement", "x", "vehicle", 1, "vehicles\\a", (0, 0, 0), (0, 0, 0))
        self.assertEqual(e.shown_as, "model")   # Default is the model, vehicles included
        e.override = "mesh"
        self.assertEqual(e.shown_as, "model")
        e.override = "card"
        self.assertEqual(e.shown_as, "card")
        e.override = None
        self.assertEqual(e.shown_as, "model")

    def test_vehicle_names(self):
        self.assertTrue(K.is_vehicle_name("vehicles\\pelican\\pelican"))
        self.assertTrue(K.is_vehicle_name("scenery\\vehicles\\x\\y"))
        self.assertFalse(K.is_vehicle_name("characters\\marine_armored\\marine_armored"))


# ------------------------------------------------------------------------------------------------------ PVR / DCIM
def make_rgba(side, seed=3, colours=5):
    """A side x side RGBA image of big flat blocks of a few colours (so VQ is exact) with a transparent border."""
    rng = np.random.default_rng(seed)
    palette = rng.integers(0, 256, (colours, 4), np.uint8)
    palette[:, 3] = 255
    palette[0, 3] = 0
    img = np.zeros((side, side, 4), np.uint8)
    for y in range(0, side, 8):
        for x in range(0, side, 8):
            img[y:y + 8, x:x + 8] = palette[rng.integers(0, colours)]
    return img


def quantise_1555(img):
    px = cbm.pack_pixels(img, cbm.FMT_1555)
    return F._unpack_pixels(px, cbm.FMT_1555)


class PvrTextures(unittest.TestCase):
    def test_vq_twiddled_mipped_round_trip(self):
        img = make_rgba(64)
        data, side, flags, mips = F.encode_atlas_for_test(img)
        self.assertEqual(mips, 7)
        out = F.decode_pvr(data, side, cbm.FMT_1555, flags, mips)
        expected = quantise_1555(img)
        # fully transparent texels carry no colour; compare colour only where alpha is set and alpha everywhere
        np.testing.assert_array_equal(out[..., 3], expected[..., 3])
        solid = expected[..., 3] > 0
        np.testing.assert_array_equal(out[..., :3][solid], expected[..., :3][solid])

    def test_vq_without_mips(self):
        img = make_rgba(32, seed=9)
        px = [cbm.pack_pixels(img, cbm.FMT_1555)]
        data = cbm.vq_encode(px, cbm.FMT_1555)
        out = F.decode_pvr(data, 32, cbm.FMT_1555, cbm.F_TWIDDLE | cbm.F_VQ, 1)
        exp = quantise_1555(img)
        np.testing.assert_array_equal(out[..., 3], exp[..., 3])

    def test_raw_twiddled_with_and_without_mips(self):
        from PIL import Image
        img = make_rgba(16, seed=4)
        levels = cbm.mip_chain(Image.fromarray(img, "RGBA"), 16)
        px = [cbm.pack_pixels(np.asarray(l), cbm.FMT_565) for l in levels]
        mipped = cbm.raw_encode(px)
        flat = cbm.twiddled_bytes(px[0])
        a = F.decode_pvr(mipped, 16, cbm.FMT_565, cbm.F_TWIDDLE | cbm.F_MIPS, len(levels))
        b = F.decode_pvr(flat, 16, cbm.FMT_565, cbm.F_TWIDDLE, 1)
        np.testing.assert_array_equal(a, b)
        np.testing.assert_array_equal(a, F._unpack_pixels(px[0], cbm.FMT_565))
        self.assertTrue((a[..., 3] == 255).all())

    def test_pixel_formats(self):
        rgba = np.array([[[255, 0, 0, 255], [0, 255, 0, 0]], [[0, 0, 255, 255], [128, 128, 128, 255]]], np.uint8)
        for fmt in (cbm.FMT_1555, cbm.FMT_565, cbm.FMT_4444):
            px = cbm.pack_pixels(rgba, fmt)
            out = F._unpack_pixels(px, fmt)
            self.assertEqual(tuple(out[0, 0, :3]), (255, 0, 0))
            self.assertEqual(tuple(out[1, 0, :3]), (0, 0, 255))
            self.assertLessEqual(abs(int(out[1, 1, 0]) - 128), 8)
        self.assertEqual(F._unpack_pixels(cbm.pack_pixels(rgba, cbm.FMT_1555), cbm.FMT_1555)[0, 1, 3], 0)
        self.assertEqual(F._unpack_pixels(cbm.pack_pixels(rgba, cbm.FMT_565), cbm.FMT_565)[0, 1, 3], 255)

    def test_dcim_parse_and_atlas(self):
        img = make_rgba(64, seed=11)
        tex, side, flags, mips = F.encode_atlas_for_test(img)
        cels = 4
        table = b"".join(bi.CEL.pack(*d, *r, *u) for d, r, u in bi.views()[:cels])
        tex_at = (bi.HEADER.size + len(table) + 31) & ~31
        head = bi.HEADER.pack(b"DCIM", 1, cels, side, 8, cbm.FMT_1555, flags, mips, 0, 0.7, 0.9, 0.1, 0.0, 0.0, 0.3, tex_at,
                              len(tex))
        blob = head + table
        blob += b"\0" * (tex_at - len(blob)) + tex
        d = F.parse_dcim(blob)
        self.assertEqual((d.cels, d.side, d.grid), (4, 64, 8))
        self.assertAlmostEqual(d.half, 0.7, places=6)
        np.testing.assert_allclose(d.centre, (0, 0, 0.3), atol=1e-6)
        np.testing.assert_allclose(d.directions[0], (0, 0, 1), atol=1e-6)     # cel 0 looks straight down onto the top
        np.testing.assert_array_equal(d.atlas()[..., 3], quantise_1555(img)[..., 3])
        card = K.CardData(5, d.side, d.grid, d.half, d.radius, d.cutoff0, d.centre, d.directions, d.right, d.up, len(blob), d)
        self.assertEqual(card.pick((0, 0, 1)), 0)
        self.assertEqual(card.pick(d.directions[3] + 1e-3), 3)
        self.assertEqual(card.uv_rect(9), (1 / 8, 1 / 8, 2 / 8, 2 / 8))
        corners, cel, uv = card.quad((10, 0, 0), np.eye(3), 2.0, (10, 50, 0.3 * 2.0 + 0))
        self.assertEqual(corners.shape, (4, 3))
        np.testing.assert_allclose(corners.mean(0), (10, 0, 0.6), atol=1e-9)    # centre = pos + R * centre * scale

    def test_bad_blobs_raise(self):
        with self.assertRaises(ValueError):
            F.parse_dcim(b"NOPE" + b"\0" * 100)
        with self.assertRaises(ValueError):
            F.parse_dcmd_blob(b"NOPE")
        with self.assertRaises(ValueError):
            F.parse_dcpl(b"NOPE" + b"\0" * 4)


# ----------------------------------------------------------------------------------------------------------- DCBS strips
class BspStrips(unittest.TestCase):
    def test_strip_expansion_matches_converter(self):
        # two chunks; chunk 1 starts at vertex 4. Strip [0,1,2,3] = (0,1,2), (2,1,3) (every odd one turned round).
        stream = np.array([4, 0, 1, 2, 3, 3, 0, 1, 2, 4, 3, 2, 1, 0], np.uint16)
        chunks = np.zeros(2, F.BSP_CHUNK)
        chunks[0]["first_index"], chunks[0]["index_count"], chunks[0]["first_vertex"] = 0, 5, 0
        chunks[1]["first_index"], chunks[1]["index_count"], chunks[1]["first_vertex"] = 5, 9, 4
        dcb = F.Dcb(4, np.zeros(3), np.ones(3), 0, (0, 0, 0, 0), np.zeros(0, F.BSP_MATERIAL), np.zeros((0, 8), "<u4"), chunks,
                    np.zeros(8, F.BSP_VERTEX), stream, 0)
        idx, start, count = F.dcb_triangles(dcb)
        tris = idx.reshape(-1, 3).tolist()
        self.assertEqual(tris[:2], [[0, 1, 2], [2, 1, 3]])                        # every odd triangle of a strip is turned round
        self.assertEqual(tris[2:], [[4, 5, 6], [7, 6, 5], [5, 6, 4]])             # chunk 1: base vertex 4, strips [0,1,2] and [3,2,1,0]
        # compare to the converter's own expander on the same strips
        import convert_bsp as cb
        expected = [(a, b, c) for a, b, c in cb.strip_triangles(stream[0:5])]
        self.assertEqual([tuple(t) for t in tris[:2]], expected)
        expected2 = [tuple(x + 4 for x in t) for t in cb.strip_triangles(stream[5:14])]
        self.assertEqual([tuple(t) for t in tris[2:]], expected2)
        self.assertEqual(list(count), [2, len(expected2)])
        self.assertEqual(list(start), [0, 2])

    def test_empty_strip_stream(self):
        chunks = np.zeros(1, F.BSP_CHUNK)
        dcb = F.Dcb(4, np.zeros(3), np.ones(3), 0, (0, 0, 0, 0), np.zeros(0, F.BSP_MATERIAL), np.zeros((0, 8), "<u4"), chunks,
                    np.zeros(0, F.BSP_VERTEX), np.zeros(0, np.uint16), 0)
        idx, start, count = F.dcb_triangles(dcb)
        self.assertEqual(len(idx), 0)
        self.assertEqual(list(count), [0])


# ----------------------------------------------------------------------------------------------------------- missing assets
class AssetsMissingMessage(unittest.TestCase):
    def test_open_on_an_empty_workspace_explains_the_commands(self):
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "assets_build").mkdir()
            with self.assertRaises(P.AssetsMissing) as cm:
                K.Catalog.open(tmp)
        text = str(cm.exception)
        self.assertIn("python tools/assets/build_map.py --map a10 --only", text)
        self.assertIn("python tools/assets/bake_impostors.py", text)          # optional extras are listed too
        self.assertIn("python tools/assets/export_3d.py", text)
        self.assertIn("models.pak", text)
        self.assertIn("HALO_XISO", text)
        self.assertTrue(cm.exception.missing)
        self.assertTrue(cm.exception.commands)

    def test_optional_assets_degrade_with_hints(self):
        paths = P.Paths(ROOT)
        required, optional = paths.scan()
        hints = P.optional_hints([("impostors.pak", Path("x"), "python tools/assets/bake_impostors.py --map a10 --preview"),
                                  ("export/3d/textures", Path("y"), "python tools/assets/export_3d.py")])
        self.assertIn("bake_impostors.py", hints[0])
        self.assertIn("export_3d.py", hints[1])

    def test_workspace_root_finds_the_project_from_a_subfolder(self):
        self.assertEqual(P.workspace_root(ROOT / "tools" / "mapeditor"), ROOT)
        self.assertEqual(P.workspace_root(None), ROOT)


# ------------------------------------------------------------------------------------------------- synthetic timelines
class StubModel:
    def node_matrix(self, node):
        m = np.eye(4)
        m[:3, 3] = (0.0, 0.0, 1.0 * node)        # node n sits n units up
        return m


class StubCatalog:
    """Just what CutsceneTimeline asks a Catalog for."""
    bsp_names = ["a", "b", "c"]

    def __init__(self, events, ticks=600, templates=None, start_bsp=0):
        rows = np.zeros(len(events), F.CCI_EVENT)
        for i, (tick, op, arg, aux, *v) in enumerate(events):
            rows[i]["tick"], rows[i]["op"], rows[i]["arg"], rows[i]["aux"] = tick, op, arg, aux
            rows[i]["v"] = (list(v) + [0.0] * 8)[:8]
        self.cinematics = F.Dcci([(0, len(events), ticks, start_bsp), (len(events), 0, 0, 0), (len(events), 0, 0, 0)], rows, 1)
        self.cutscene_templates = templates or {}
        self.inventory = {"object names": [{"name": f"obj{i}"} for i in range(10)]}

    def model_name(self, tag):
        return {1: "characters\\marine_armored\\marine_armored", 2: "vehicles\\pelican\\pelican",
                3: "weapons\\pistol\\pistol"}.get(tag, "")

    def cinematic_clip(self, scene, model, clip):
        return ({0: ("idle", 60), 1: ("salute", 100)}.get(clip, (None, None)))

    def model(self, tag, variant=0, lod=0, cinematic=False, pose=True):
        return StubModel()


def create(tick, obj, model, pos=(0, 0, 0), rot=(0, 0, 0), scale=1.0, kind=1):
    return (tick, F.OP_CREATE, obj, model, *pos, *rot, scale, float(kind))


class TimelineSemantics(unittest.TestCase):
    def tl(self, events, **kw):
        return CutsceneTimeline(StubCatalog(events, **kw), "x10")

    def test_create_move_scale_destroy(self):
        t = self.tl([create(0, 1, 1, (1, 2, 3), (0.5, 0, 0), 1.0),
                     (100, F.OP_MOVE, 1, 0, 5.0, 6.0, 7.0, 1.0, 0.0, 0.0),
                     (200, F.OP_SCALE, 1, 0, 2.5),
                     (300, F.OP_DESTROY, 1, 0)])
        e = t.entities_at(0)
        self.assertEqual(len(e), 1)
        self.assertEqual(e[0].key, "cs:x10:1")
        self.assertEqual(e[0].position, (1.0, 2.0, 3.0))
        self.assertAlmostEqual(e[0].rotation[0], 0.5)
        self.assertEqual(e[0].kind, "biped")
        self.assertEqual(e[0].label, "obj1")
        self.assertEqual(t.entities_at(99)[0].position, (1.0, 2.0, 3.0))
        e = t.entities_at(100)[0]
        self.assertEqual(e.position, (5.0, 6.0, 7.0))
        self.assertAlmostEqual(e.rotation[0], 1.0)
        self.assertEqual(t.entities_at(199)[0].scale, 1.0)
        self.assertEqual(t.entities_at(200)[0].scale, 2.5)
        self.assertEqual(len(t.entities_at(300)), 0)       # events at the tick itself are applied
        self.assertEqual(len(t.entities_at(299)), 1)
        self.assertEqual(t.alive_range(1), (0, 300))

    def test_recording_token_guards_destroy(self):
        t = self.tl([create(0, 1, 1),
                     (10, F.OP_RECORDING, 1, 7),
                     (50, F.OP_DESTROY, 1, 9),              # a stale token: ignored
                     (60, F.OP_DESTROY, 1, 7),              # the matching token: destroys
                     create(70, 2, 1),
                     (80, F.OP_DESTROY, 2, 5)])             # token 5 but the actor has none (0): ignored
        self.assertEqual(len(t.entities_at(55)), 1)
        self.assertEqual(len(t.entities_at(65)), 0)
        self.assertEqual(len(t.entities_at(100)), 1)

    def test_unconditional_destroy_ignores_the_token(self):
        t = self.tl([create(0, 1, 1), (10, F.OP_RECORDING, 1, 7), (20, F.OP_DESTROY, 1, 0)])
        self.assertEqual(len(t.entities_at(25)), 0)

    def test_clear_removes_everyone(self):
        t = self.tl([create(0, 1, 1), create(0, 2, 2), (50, F.OP_CLEAR, 0, 0), create(60, 3, 3)])
        self.assertEqual({e.object_index for e in t.entities_at(10)}, {1, 2})
        self.assertEqual({e.object_index for e in t.entities_at(55)}, set())
        self.assertEqual({e.object_index for e in t.entities_at(61)}, {3})

    def test_recreate_resets_state(self):
        t = self.tl([create(0, 1, 1, (1, 1, 1)), (10, F.OP_SCALE, 1, 0, 3.0), (20, F.OP_ANIMATION, 1, 1, 30.0),
                     create(30, 1, 1, (9, 9, 9))])
        self.assertEqual(t.entities_at(25)[0].scale, 3.0)
        e = t.entities_at(35)[0]
        self.assertEqual(e.scale, 1.0)
        self.assertIsNone(e.clip)
        self.assertEqual(e.position, (9.0, 9.0, 9.0))
        self.assertEqual(t.actors[0].spans, [(0, 30), (30, None)])

    def test_animation_clip_and_frame(self):
        t = self.tl([create(0, 1, 1), (100, F.OP_ANIMATION, 1, 1, 100.0), (250, F.OP_ANIMATION, 1, F.NONE, 0.0)])
        self.assertIsNone(t.entities_at(99)[0].clip)
        e = t.entities_at(130)[0]
        self.assertEqual((e.clip, e.clip_index), ("salute", 1))
        self.assertAlmostEqual(e.clip_frame, 30.0)
        e = t.entities_at(249)[0]
        self.assertAlmostEqual(e.clip_frame, 99.0)         # clamps to frames - 1 like the runtime
        self.assertIsNone(t.entities_at(250)[0].clip)

    def test_a_finished_clip_gives_way_to_the_path(self):
        """src/cinematic.c end_custom_animations (OpenCE units.c:10492): an actor with a PATH leaves its custom clip at start + frames - 1;
        one without a path, or whose path a MOVE ended, holds the last frame."""
        t = self.tl([create(0, 1, 1), create(0, 2, 1), create(0, 3, 1),
                     (0, F.OP_ANIMATION, 1, 1, 100.0), (0, F.OP_ANIMATION, 2, 1, 100.0), (0, F.OP_ANIMATION, 3, 1, 100.0),
                     (50, 19, 1, 0, 0.0), (50, 19, 3, 0, 0.0), (60, F.OP_MOVE, 3, 0, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0)])
        at = lambda tick: {e.object_index: e for e in t.entities_at(tick)}   # noqa: E731
        self.assertEqual(at(98)[1].clip, "salute")
        self.assertIsNone(at(99)[1].clip)                     # path + frame 99 of 100: the path's clip (the editor shows the idle)
        self.assertEqual(at(150)[2].clip, "salute")           # no path: holds
        self.assertAlmostEqual(at(150)[2].clip_frame, 99.0)
        self.assertEqual(at(150)[3].clip, "salute")           # the teleport ended its path
        self.assertEqual(F.OP_PATH, 19)

    def test_variant_representation_and_source_defaults(self):
        events = [create(0, 1, 3), (0, F.OP_VARIANT, 1, 5), (0, F.OP_REPRESENTATION, 1, 2), create(0, 2, 3),
                  (0, F.OP_REPRESENTATION, 2, 1)]
        templates = {1: dict(model_tag=1, variant=0), 2: dict(model_tag=1, variant=100)}
        built = CutsceneTimeline(StubCatalog(events, templates=templates), "x10", source_defaults=False)
        by = {e.object_index: e for e in built.entities_at(0)}
        self.assertEqual((by[1].model_tag, by[1].variant, by[1].override), (3, 5, "card"))
        self.assertEqual((by[2].model_tag, by[2].variant, by[2].override), (3, 0, "mesh"))
        src = CutsceneTimeline(StubCatalog(events, templates=templates), "x10", source_defaults=True)
        by = {e.object_index: e for e in src.entities_at(0)}
        # the bin's model (aux 3 = an override), variant and representation are NOT trusted: source values instead
        self.assertEqual((by[1].model_tag, by[1].variant, by[1].override), (1, 0, None))
        self.assertEqual((by[2].model_tag, by[2].variant, by[2].override), (1, 100, None))
        self.assertEqual(by[1].model_name, "characters\\marine_armored\\marine_armored")

    def test_variant_is_signed_16_bit(self):
        t = CutsceneTimeline(StubCatalog([create(0, 1, 1), (0, F.OP_VARIANT, 1, 0xFFFF)]), "x10", source_defaults=False)
        self.assertEqual(t.entities_at(0)[0].variant, -1)

    def test_created_and_destroyed_in_one_tick_still_listed_in_all_entities(self):
        t = self.tl([create(5, 1, 1), (5, F.OP_DESTROY, 1, 0), create(6, 2, 2), (6, F.OP_VARIANT, 2, 3)])
        self.assertEqual([e.object_index for e in t.all_entities()], [1, 2])
        self.assertEqual(len(t.entities_at(10)), 1)
        built = CutsceneTimeline(StubCatalog([create(6, 2, 2), (6, F.OP_VARIANT, 2, 3), (6, F.OP_REPRESENTATION, 2, 2)]),
                                 "x10", source_defaults=False)
        first = built.all_entities()[0]
        self.assertEqual((first.variant, first.override), (3, "card"))      # same-tick follow-ups belong to the first create

    def test_models_by_bsp_groups_actors_across_bsp_switches(self):
        t = self.tl([create(0, 1, 1), create(0, 2, 1), (50, F.OP_BSP, 1, 0), create(60, 3, 2), (100, F.OP_DESTROY, 1, 0)])
        by = t.models_by_bsp()
        self.assertEqual(sorted(by[0][1]), [1, 2])
        self.assertEqual(sorted(by[1][1]), [1, 2])      # carried across the switch, like cinematic_model_tags
        self.assertEqual(by[1][2], [3])
        self.assertNotIn(2, by[0])

    def test_default_shown_as_is_model_for_every_kind(self):
        t = self.tl([create(0, 1, 1), create(0, 2, 2, kind=2), create(0, 3, 3, kind=4)])
        by = {e.object_index: e for e in t.entities_at(0)}
        self.assertEqual(by[1].default_shown_as, "model")
        self.assertEqual(by[2].default_shown_as, "model")   # vehicles too
        self.assertEqual(by[3].default_shown_as, "model")
        self.assertEqual(by[2].kind, "vehicle")
        self.assertEqual(by[3].kind, "weapon")

    def test_bsp_switches_and_markers(self):
        t = self.tl([(0, F.OP_BSP, 0, 0), create(10, 1, 1), (100, F.OP_BSP, 2, 0),
                     (200, F.OP_CAMERA, 0, 1, 0, 0, 0, 0, 0, 0, 1.0, 0.0)], start_bsp=0)
        self.assertEqual(t.bsp_at(50), 0)
        self.assertEqual(t.bsp_at(100), 2)
        self.assertEqual(t.bsp_at(199), 2)
        self.assertEqual(t.bsp_at(200), 1)                 # a CAMERA key carries its BSP
        self.assertEqual(t.entities_at(150)[0].bsp, 2)
        self.assertEqual(t.entities_at(150)[0].bsp_name, "c")
        self.assertEqual(t.bsp_events, [(100, 2), (200, 1)])
        self.assertEqual(t.actors[0].bsps, [0, 1, 2])

    def test_camera_interpolation_and_angle_wrap(self):
        t = self.tl([(0, F.OP_CAMERA, 0, 0, 0, 0, 0, 0, 0, 0, 1.0, 0.0),
                     (100, F.OP_CAMERA, 1, 0, 10, 20, 30, 0.2, -0.1, 0.0, 1.5, 100.0),
                     (300, F.OP_CAMERA, 2, 0, 0, 0, 0, -math.pi + 0.1, 0, 0, 1.0, 100.0)])
        self.assertEqual(t.camera_at(0).eye, (0.0, 0.0, 0.0))
        self.assertIsNone(self.tl([]).camera_at(0))
        mid = t.camera_at(150)
        np.testing.assert_allclose(mid.eye, (5, 10, 15), atol=1e-5)
        self.assertAlmostEqual(mid.yaw, 0.1, places=5)
        self.assertAlmostEqual(mid.fov, 1.25, places=5)
        end = t.camera_at(200)
        np.testing.assert_allclose(end.eye, (10, 20, 30), atol=1e-5)
        self.assertAlmostEqual(t.camera_at(250).yaw, 0.2, places=5)        # held after the key finished
        # 0.2 -> -pi+0.1 goes the short way round (through pi), not back through 0
        wrapped = t.camera_at(350)
        self.assertGreater(abs(wrapped.yaw), math.pi / 2)
        self.assertEqual(len(t.camera_events), 3)
        self.assertEqual(t.camera_events[1].duration, 100.0)
        f, u = t.camera_at(0).forward_up()
        np.testing.assert_allclose(f, (1, 0, 0), atol=1e-9)
        np.testing.assert_allclose(u, (0, 0, 1), atol=1e-9)

    def test_attach_follows_the_parent_node(self):
        # parent 1 at (10, 0, 0) turned 90 degrees; child 2 attached to node 2 with a (1, 0, 0) local offset, identity quaternion
        attach = (13 and (50, F.OP_ATTACH, 2, 1, 1.0, 0.0, 0.0, 0.0, 0.0, 0.0, 1.0, 2.0))
        t = self.tl([create(0, 1, 1, (10, 0, 0), (math.pi / 2, 0, 0)), create(0, 2, 3, (0, 0, 0)), attach,
                     (100, F.OP_MOVE, 1, 0, 20.0, 0.0, 0.0, math.pi / 2, 0.0, 0.0), (200, F.OP_DETACH, 2, 1)])
        before = {e.object_index: e for e in t.entities_at(10)}
        self.assertEqual(before[2].position, (0.0, 0.0, 0.0))
        e = {e.object_index: e for e in t.entities_at(60)}[2]
        # local (1,0,0) + node (0,0,2) in parent space, parent yawed 90 degrees: x -> +Y; so world = (10, 1, 2)
        np.testing.assert_allclose(e.position, (10.0, 1.0, 2.0), atol=1e-9)
        self.assertEqual(e.parent_object, 1)
        self.assertAlmostEqual(e.rotation[0], math.pi / 2, places=6)
        moved = {e.object_index: e for e in t.entities_at(150)}[2]
        np.testing.assert_allclose(moved.position, (20.0, 1.0, 2.0), atol=1e-9)    # follows the parent's MOVE
        gone = {e.object_index: e for e in t.entities_at(250)}[2]
        np.testing.assert_allclose(gone.position, (20.0, 1.0, 2.0), atol=1e-9)    # detach keeps the last attached pose
        self.assertIsNone(gone.parent_object)

    def test_attach_needs_a_live_parent_and_is_single(self):
        t = self.tl([create(0, 2, 3), (10, F.OP_ATTACH, 2, 1, 0, 0, 0, 0, 0, 0, 1, -1),         # parent 1 does not exist
                     create(20, 1, 1, (5, 5, 5)), (30, F.OP_ATTACH, 2, 1, 0, 0, 0, 0, 0, 0, 1, -1),
                     create(0, 4, 3)])
        self.assertIsNone([e for e in t.entities_at(15) if e.object_index == 2][0].parent_object)
        e = [e for e in t.entities_at(40) if e.object_index == 2][0]
        self.assertEqual(e.parent_object, 1)
        np.testing.assert_allclose(e.position, (5, 5, 5), atol=1e-9)

    def test_checkpoint_replay_equals_sequential_replay(self):
        rng = random.Random(5)
        events = []
        for obj in range(1, 8):
            events.append(create(rng.randrange(0, 300), obj, 1 + obj % 3, (rng.random(), 0, 0)))
        for _ in range(60):
            events.append((rng.randrange(0, 600), F.OP_MOVE, rng.randrange(1, 8), 0, rng.random() * 9, 0, 0, 0, 0, 0))
        for _ in range(8):
            events.append((rng.randrange(0, 600), F.OP_DESTROY, rng.randrange(1, 8), 0))
        events.sort(key=lambda e: e[0])
        t = self.tl(events)
        for tick in range(0, 601, 7):
            got = [(e.object_index, e.position) for e in t.entities_at(tick)]
            state = {}
            for ev in t._ev:
                if ev[0] <= tick:
                    t._apply(state, ev, record=False)
            want = [(o, tuple(float(x) for x in state[o].pos)) for o in sorted(state)]
            self.assertEqual(got, want, f"tick {tick}")

    def test_entities_are_independent_copies(self):
        t = self.tl([create(0, 1, 1)])
        a = t.entities_at(0)[0]
        a.override = "card"
        self.assertIsNone(t.entities_at(0)[0].override)

    def test_scrubbing_many_actors_is_fast(self):
        events = [create(0, o, 1) for o in range(1, 128)] + [(t, F.OP_MOVE, 1 + t % 127, 0, 1.0, 0, 0, 0, 0, 0)
                                                           for t in range(0, 6000, 3)]
        t = self.tl(sorted(events, key=lambda e: e[0]), ticks=6774)
        rng = random.Random(1)
        start = time.time()
        for _ in range(100):
            t.entities_at(rng.randrange(0, 6774))
        self.assertLess(time.time() - start, 1.0)


# ---------------------------------------------------------------------------------------------------- real data: models
def bake_dict(m, flip_v=False):
    """ModelData as bake_impostors.render_view wants it (so the editor mesh is rendered by the very code that baked the cards)."""
    pieces = [(b.material, 0, m.indices[b.index_start:b.index_start + b.index_count].reshape(-1, 3).astype(np.int64))
              for b in m.batches]
    shaders = [(mat.kind, mat.bitmap if mat.bitmap is not None else F.NO_BITMAP) for mat in m.materials]
    uv = m.uvs.astype(np.float64).copy()
    if flip_v:
        uv[:, 1] = 1.0 - uv[:, 1]
    return {"shaders": shaders, "pieces": pieces, "uscale": 1.0, "vscale": 1.0, "verts": {"uv": uv * 32767.0},
            "p": m.positions.astype(np.float64), "n": m.normals.astype(np.float64)}


def textures_for(cat, m, source="pak"):
    out = {}
    for mat in m.materials:
        if mat.bitmap is not None:
            img = cat.texture(mat.bitmap, source=source)
            out[mat.bitmap] = None if img is None else img.astype(np.float64)
    return out


def view_toward(d, ref=(0, 0, 1)):
    d = np.array(d, np.float64)
    d /= np.linalg.norm(d)
    f = -d
    r = np.cross(f, ref)
    r /= np.linalg.norm(r)
    return d, r, np.cross(r, f)


def render_sheet(cat, tags, size=192, source="auto"):
    from PIL import Image
    rows = []
    for tag in tags:
        m = cat.model(tag)
        md, tex = bake_dict(m), textures_for(cat, m, source)
        c = ((m.bounds_min + m.bounds_max) / 2).astype(np.float64)
        half = float((m.bounds_max - m.bounds_min).max()) * 0.6
        cells = []
        for d in ((1, 0, 0.15), (0, 1, 0.15), (-1, 0, 0.15), (1, -1, 0.8)):
            out = bi.render_view(md, tex, view_toward(d), size, c, half)
            a = out[..., 3:4] / 255.0
            bg = np.full((size, size, 3), (70, 80, 100), np.uint8)
            cells.append((out[..., :3] * a + bg * (1 - a)).astype(np.uint8))
        rows.append(np.concatenate(cells, 1))
    return Image.fromarray(np.concatenate(rows, 0))


@real
class RealModels(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cat = catalog()

    def test_all_77_models_load_with_sane_data(self):
        self.assertEqual(len(self.cat.models), 77)   # 76 retail + the skull ball (skull_model.py); the actor library is empty, so no custom actor row
        for tag, info in self.cat.models.items():
            m = self.cat.model(tag)
            self.assertEqual(m.positions.dtype, np.float32)
            self.assertEqual(m.normals.dtype, np.float32)
            self.assertEqual(m.uvs.dtype, np.float32)
            self.assertEqual(m.indices.dtype, np.uint32)
            self.assertEqual(len(m.positions), len(m.normals))
            self.assertEqual(len(m.positions), len(m.uvs))
            self.assertEqual(len(m.indices) % 3, 0, info.name)
            if len(m.indices):
                self.assertLess(int(m.indices.max()), len(m.positions), info.name)
                n = np.linalg.norm(m.normals, axis=1)
                np.testing.assert_allclose(n, 1.0, atol=1e-3, err_msg=info.name)
            self.assertTrue(np.isfinite(m.positions).all(), info.name)
            self.assertEqual(sum(b.index_count for b in m.batches), len(m.indices))
            self.assertEqual(sum(p.index_count for p in m.parts), len(m.indices))
            # per region only ONE permutation is drawn
            perms = {}
            for p in m.parts:
                perms.setdefault(p.region, set()).add(p.perm)
            self.assertTrue(all(len(v) == 1 for v in perms.values()), info.name)

    def test_marine_stands_up_with_feet_at_zero_facing_plus_x(self):
        m = self.cat.model(420)
        self.assertAlmostEqual(float(m.bounds_min[2]), 0.0, delta=0.05)      # feet on the origin plane
        self.assertTrue(0.5 < m.bounds_max[2] < 0.75)                         # ~6 ft 6 in tall in a 10 ft unit
        # Halo characters face +X: the idle pose reaches forward (hands, pistol) further than the pack goes back
        self.assertGreater(float(m.bounds_max[0]), -float(m.bounds_min[0]) + 0.05)
        # symmetrical about Y (left/right) within the arm swing
        self.assertLess(abs(float(m.bounds_max[1]) + float(m.bounds_min[1])), 0.15)
        self.assertTrue(m.posed)
        self.assertEqual(len({p.region for p in m.parts}), 4)                 # arms, head, legs, torso

    def test_vehicles_lie_along_x(self):
        for tag in (58, 1441):                                # pelican, warthog (the bomber's wings are wider than it is long)
            m = self.cat.model(tag)
            size = m.bounds_max - m.bounds_min
            self.assertGreater(size[0], size[1], self.cat.model_name(tag))      # longer than wide
            self.assertGreater(size[0], size[2])
            self.assertGreater(float(m.bounds_min[2]), -1.5)

    def test_winding_agrees_with_normals(self):
        """Triangles are wound front = (b-a)x(c-a) along the vertex normals (convert_models.py version 1): the geometry is
        right-handed and nothing is mirrored."""
        for tag in (420, 2651, 1913, 58, 1441, 2203):
            m = self.cat.model(tag)
            tri = m.indices.reshape(-1, 3)
            p = m.positions.astype(np.float64)
            f = np.cross(p[tri[:, 1]] - p[tri[:, 0]], p[tri[:, 2]] - p[tri[:, 0]])
            n = m.normals[tri].sum(1)
            ok = (f * n).sum(1) > 0
            solid = np.linalg.norm(f, axis=1) > 1e-9
            two_sided = np.zeros(len(tri), bool)
            for b in m.batches:
                if m.materials[b.material].two_sided:
                    two_sided[b.index_start // 3:(b.index_start + b.index_count) // 3] = True
            frac = ok[solid & ~two_sided].mean()
            self.assertGreater(frac, 0.9, f"{self.cat.model_name(tag)}: only {frac:.2f} of triangles face their normals")

    def test_materials_carry_shader_kind_and_bitmap(self):
        m = self.cat.model(420)
        self.assertTrue(any(mat.bitmap is not None for mat in m.materials))
        self.assertTrue(all(0 <= mat.kind <= 4 for mat in m.materials))
        # The armoured marine (420) is a hand cut per OBJECT DETAIL tier since c7f8404: models.pak, which the editor reads, carries the Performance cut = Halo's LOW geometry, and Halo's
        # low geometry has no marine_hud (additive visor) quad (the source model: medium, high and super high have one per helmeted head, low and super low none), so this model's
        # materials are the alpha tested helmet and opaque ones. The visor is in the Balanced and Fidelity cuts (models_b.pak / models_f.pak, below).
        self.assertEqual(sorted(mat.kind_name for mat in m.materials), ["alpha_tested", "opaque", "opaque", "opaque", "opaque"])
        self.assertTrue(any(mat.kind_name == "additive" for tag in self.cat.models for mat in self.cat.model(tag).materials))   # the additive kind is still read (the Pelican's lights, the sky ...)
        for side in ("models_b.pak", "models_f.pak"):
            path = ROOT / "assets_build/a10" / side
            data = path.read_bytes()
            self.assertEqual(data[:4], b"DCMT")
            count = struct.unpack_from("<I", data, 4)[0]
            rows = {struct.unpack_from("<4I", data, 8 + 16 * i)[0]: struct.unpack_from("<4I", data, 8 + 16 * i) for i in range(count)}
            _, offset, size, _ = rows[420]
            blob = F.parse_dcmd_blob(data[offset:offset + size])
            visor = [i for i, s in enumerate(blob.shaders) if s[2] == 2]   # kind 2 additive
            self.assertEqual(len(visor), 1, side)
            used = {blob.parts[first + q][0] for first, count_ in blob.geoms for q in range(count_)}
            self.assertIn(visor[0], used, f"{side}: the marine_hud visor quad is in the cut")
        two = [tag for tag in self.cat.models if any(x.two_sided for x in self.cat.model(tag).materials)]
        self.assertTrue(two, "no model has a two-sided material: the flag is not being read")

    def test_variants_choose_other_permutations(self):
        # sgt johnson is the variant 100 marine (build_cinematics.py: desired permutation 100): different perms, same regions
        base = self.cat.model(420, 0)
        johnson = self.cat.model(420, 100)
        self.assertEqual({p.region for p in base.parts}, {p.region for p in johnson.parts})
        self.assertNotEqual({(p.region, p.perm) for p in base.parts}, {(p.region, p.perm) for p in johnson.parts})

    def test_cinematic_only_parts_are_gated(self):
        gameplay = [self.cat.model(t) for t in self.cat.models]
        cinematic = [self.cat.model(t, cinematic=True) for t in self.cat.models]
        self.assertTrue(all(not p.cinematic_only for g in gameplay for p in g.parts))
        self.assertTrue(all(c.triangle_count >= g.triangle_count for g, c in zip(gameplay, cinematic)))
        extra = [c.name for g, c in zip(gameplay, cinematic) if c.triangle_count > g.triangle_count]
        self.assertEqual(extra == [], not any(p.cinematic_only for c in cinematic for p in c.parts))

    def baked_with_the_runtime_idle(self, tag):
        """True when bake_impostors.graph_world (which made the stored cards) posed this model with the clip src/anim.c
        anim_find_idle picks, as the editor does. Not for the grunt and two more graphs until bake_impostors.py gets the same
        '<name>%N' / 'alert unarmed idle' matching and the cards are rebaked (reported as a cross-area change)."""
        rig = self.cat.anims.get(tag)
        if not rig or rig[:4] != b"DCAR":
            return True
        antr, _count = struct.unpack_from("<IH", rig, 4)
        graph = self.cat.anims.get(F.GRAPH_KEY | antr)
        if graph is None:
            return True
        baker, editor = bi.graph_world(graph), F.graph_world(graph)
        if baker is None or editor is None:
            return baker is editor
        return bool(np.allclose(np.array(baker), np.array(editor)))

    def test_editor_mesh_renders_exactly_like_the_baked_card(self):
        """The strongest handedness / UV / permutation / pose check: bake_impostors.render_view over the EDITOR's mesh and
        textures must reproduce the cels the baker stored in impostors.pak (same geometry, same UV convention), and with V
        flipped it must NOT."""
        if self.cat.impostor_pak is None:
            self.skipTest("impostors.pak not built")
        for tag in (420, 208, 2651, 58):
            card = self.cat.card(tag)
            if card is None or not self.baked_with_the_runtime_idle(tag):
                continue
            m = self.cat.model(tag)
            tex = textures_for(self.cat, m, "pak")
            cell = card.side // card.grid
            good, bad = [], []
            for cel in (3 * 8 + 2, 3 * 8 + 6, 2 * 8 + 1, 12):
                view = (card.directions[cel], card.right[cel], card.up[cel])
                ref = card.cel_image(cel)
                for flip, bucket in ((False, good), (True, bad)):
                    im = bi.render_view(bake_dict(m, flip), tex, view, cell, card.centre, card.half)
                    both = (im[..., 3] > 0) & (ref[..., 3] > 0)
                    union = (im[..., 3] > 0) | (ref[..., 3] > 0)
                    iou = both.sum() / max(1, union.sum())
                    err = np.abs(im[..., :3].astype(float) - ref[..., :3].astype(float))[both].mean()
                    bucket.append((iou, err))
            self.assertGreater(min(i for i, _ in good), 0.97, self.cat.model_name(tag))     # same silhouette
            self.assertLess(max(e for _, e in good), 12.0, self.cat.model_name(tag))        # same colours (VQ noise only)
            self.assertGreater(min(e for _, e in bad), 2.0 * max(e for _, e in good), self.cat.model_name(tag))

    def test_idle_clip_is_the_one_the_runtime_picks(self):
        # finding: the editor (and the baked cards) picked 'CD-passengerL01 pistol idle', a vehicle-passenger sitting pose, for
        # the grunt: bake_impostors.graph_world matched exact names only, anim.c also accepts '<name>%N' and 'alert unarmed idle'.
        def graph_entries(graph):
            nn, na = struct.unpack_from("<HH", graph, 4)
            table = 64 + ((nn * 2 + 3) & ~3)
            out = []
            for i in range(na):
                name, frames = struct.unpack_from("<32sH", graph, table + 48 * i)
                out.append((name.split(bytes([0]))[0].decode("latin-1"), frames))
            return out
        wanted = {0x8000019d: "stand unarmed idle%1", 0x80000986: "stand pistol idle%0", 0x80000a68: "stand pistol idle%0",
                  0x800000ef: "stand pistol idle", 0x8000018f: "stand unarmed idle%1"}
        found = {}
        for key, blob in self.cat.anims.items():
            if key & F.GRAPH_KEY and blob[:4] == b"DCN2":
                entries = graph_entries(blob)
                i = F.find_idle(entries)
                found[key] = entries[i][0] if i is not None else None
        for key, name in wanted.items():
            if key in found:                                          # the build may carry fewer graphs
                self.assertEqual(found[key], name, hex(key))
        self.assertTrue(found, "no DCN2 graphs in anims.pak")

    def test_grunt_stands_on_the_floor_in_its_idle_pose(self):
        grunt = 2651
        m = self.cat.model(grunt)
        self.assertTrue(m.posed)
        self.assertGreater(float(m.bounds_min[2]), -0.05)             # was [-0.42, 0.13]: sitting in the floor in a passenger pose
        self.assertTrue(0.4 < float(m.bounds_max[2]) < 0.75)

    def test_contact_sheet_png(self):
        img = render_sheet(self.cat, (420, 2651, 208, 1441))
        self.assertEqual(img.size, (4 * 192, 4 * 192))
        d = out_dir()
        if d:
            img.save(Path(d) / "models.png")
        arr = np.asarray(img)
        self.assertGreater(float(arr.std()), 15.0)          # something was drawn

    def test_model_load_is_fast(self):
        tags = list(self.cat.models)
        start = time.time()
        for tag in tags:
            self.cat.model(tag, 7, pose=True)               # a variant not in the cache: forces real work
        per = (time.time() - start) / len(tags)
        self.assertLess(per, 0.1)
        start = time.time()
        self.cat.model(420, 33)
        self.assertLess(time.time() - start, 0.1)


@real
class ContextEntities(unittest.TestCase):
    """catalog.context_entities: the static .pl rows a cutscene still draws (level.c:1646, 1742, 4253, 4282-4284)."""

    @staticmethod
    def row(key, model, pos, in_campaign=True):
        return K.Entity(key, "placement", key, "scenery", model, f"m{model}", pos, (0.0, 0.0, 0.0), in_campaign=in_campaign)

    @staticmethod
    def actor(key, model, pos):
        return K.Entity(key, "cutscene", key, "biped", model, f"m{model}", pos, (0.0, 0.0, 0.0))

    def test_only_campaign_rows_survive_and_come_back_flagged_copies(self):
        rows = [self.row("pl:scenery:0", 1, (0, 0, 0)), self.row("pl:biped:0", 2, (1, 0, 0), in_campaign=False),
                self.row("pl:scenery:1", None, (2, 0, 0))]
        out = K.context_entities(rows, [])
        self.assertEqual([e.key for e in out], ["pl:scenery:0"])
        self.assertTrue(out[0].context)
        self.assertFalse(rows[0].context)                      # a copy: the catalog's row is untouched

    def test_hidden_by_the_same_model_within_a_tenth_of_a_world_unit(self):
        rows = [self.row("a", 7, (0.0, 0.0, 0.0)), self.row("b", 7, (5.0, 0.0, 0.0)), self.row("c", 8, (0.0, 0.0, 0.0))]
        for dx, hidden in ((0.0, True), (0.0999, True), (0.1, False), (0.5, False)):
            out = {e.key for e in K.context_entities(rows, [self.actor("x", 7, (dx, 0.0, 0.0))])}
            self.assertEqual(out, {"b", "c"} if hidden else {"a", "b", "c"}, dx)

    def test_distance_is_three_dimensional(self):
        rows = [self.row("a", 7, (0.0, 0.0, 0.0))]
        self.assertEqual(K.context_entities(rows, [self.actor("x", 7, (0.0, 0.0, 0.2))]) != [], True)

    @real
    def test_real_x10_hangar_gives_the_campaign_rows_not_all_of_them(self):
        cat = catalog()
        bsp = cat.bsp_index("x10hangar")
        rows = cat.placements(bsp)
        out = K.context_entities(rows, [])
        self.assertEqual({e.key for e in out}, {e.key for e in rows if e.in_campaign and e.model_tag is not None})
        self.assertLess(len(out), len(rows))                   # the biped and vehicle rows the campaign never loads are not there
        self.assertTrue(all(e.context and e.in_campaign for e in out))


class IdlePick(unittest.TestCase):
    """src/anim.c anim_find_idle / find_name_or_permutation, ported in formats.find_idle (synthetic clip lists)."""

    def pick(self, *names, frames=30):
        entries = [(n, frames) for n in names]
        i = F.find_idle(entries)
        return None if i is None else entries[i][0]

    def test_exact_name_beats_nothing_and_the_priority_order_holds(self):
        self.assertEqual(self.pick("walk", "alert pistol idle", "stand pistol idle"), "stand pistol idle")
        self.assertEqual(self.pick("alert rifle idle", "alert pistol idle"), "alert pistol idle")
        self.assertEqual(self.pick("first-person idle", "stand unarmed idle"), "stand unarmed idle")

    def test_permutation_suffix_is_accepted_and_percent_zero_wins(self):
        self.assertEqual(self.pick("stand pistol idle%2", "stand pistol idle%0", "stand pistol idle%1"), "stand pistol idle%0")
        self.assertEqual(self.pick("stand pistol idle%3", "stand pistol idle%1"), "stand pistol idle%3")      # the first one, no %0
        self.assertEqual(self.pick("stand pistol idle%12", "stand pistol idle%0"), "stand pistol idle%0")

    def test_the_grunts_vehicle_passenger_clip_loses_to_the_real_idle(self):
        # the finding's repro: graph 0x80000a68
        self.assertEqual(self.pick("CD-passengerL01 pistol idle", "stand pistol idle%0"), "stand pistol idle%0")
        self.assertEqual(self.pick("CD-passengerL01 pistol idle", "stand pistol idle%0", "alert pistol idle"), "stand pistol idle%0")

    def test_alert_unarmed_idle_is_in_the_list_and_alert_rifle_needs_no_special_case(self):
        self.assertEqual(self.pick("alert unarmed idle%1"), "alert unarmed idle%1")
        self.assertEqual(self.pick("alert rifle idle%0", "alert rifle idle%1"), "alert rifle idle%0")
        self.assertEqual(self.pick("alert rifle idle%1"), "alert rifle idle%1")

    def test_malformed_permutations_do_not_match(self):
        # one-frame clips so the generic 'any idle with motion' fallback cannot pick them either
        self.assertEqual(self.pick("stand pistol idle%", "stand pistol idle%a", "stand pistol idle%1x", "stand pistol idle %1",
                                   frames=1), None)
        self.assertEqual(self.pick("stand pistol idle2", frames=1), None)             # needs the '%'
        self.assertEqual(self.pick("stand pistol idle%", "stand pistol idle"), "stand pistol idle")

    def test_any_other_idle_with_motion_is_the_fallback(self):
        self.assertEqual(self.pick("carry idle", "run"), "carry idle")
        self.assertIsNone(F.find_idle([("carry idle", 1), ("run", 30)]))              # a one-frame 'idle' is not an animation
        self.assertIsNone(F.find_idle([]))

    def test_names_longer_than_the_entry_cap_are_not_permutation_matched(self):
        long_target = "x" * 30
        self.assertEqual(F.find_name_or_permutation([long_target + "%0"], long_target), -1)      # anim.c: target_len + 2 >= 32


class RealTextures(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        required, _ = P.Paths(ROOT).scan()
        if required:
            raise unittest.SkipTest("a10 catalog inputs missing: " + ", ".join(label for label, _, _ in required))
        cls.cat = catalog()

    def test_textures_decode_from_the_pak(self):
        m = self.cat.model(420)
        for mat in m.materials:
            if mat.bitmap is None:
                continue
            img = self.cat.texture(mat.bitmap, source="pak")
            self.assertIsNotNone(img, mat.bitmap)
            self.assertEqual(img.dtype, np.uint8)
            self.assertEqual(img.shape[2], 4)
            self.assertEqual(img.shape[0], img.shape[1])
            self.assertGreater(float(img[..., :3].std()), 3.0)

    def test_pak_decode_matches_the_exported_png(self):
        """Orientation proof for the twiddle/VQ decoder: the Dreamcast texture equals the full-resolution export, downsampled."""
        from PIL import Image
        pngs = self.cat._exported()
        if not pngs:
            self.skipTest("export/3d/textures not present")
        checked = 0
        for tag in sorted(pngs):
            pak = self.cat.texture(tag, source="pak")
            full = self.cat.texture(tag, source="export")
            if pak is None or full is None or pak.shape[0] < 32:
                continue
            a = np.asarray(Image.fromarray(full[..., :3]).resize((16, 16), Image.BOX), np.float64)
            b = np.asarray(Image.fromarray(pak[..., :3]).resize((16, 16), Image.BOX), np.float64)
            if a.std() < 8:
                continue
            err = np.abs(a - b).mean()
            flipped = np.abs(a - b[::-1]).mean()
            self.assertLess(err, 24.0, f"tag {tag}")
            self.assertLessEqual(err, flipped + 1e-6, f"tag {tag}: decoded upside down?")
            checked += 1
            if checked >= 12:
                break
        self.assertGreater(checked, 3)

    def test_auto_prefers_the_export_and_falls_back_to_the_pak(self):
        pngs = self.cat._exported()
        if pngs:
            tag = sorted(pngs)[0]
            full = self.cat.texture(tag)
            self.assertEqual(full.shape, self.cat.texture(tag, source="export").shape)
        only_pak = [mat.bitmap for tag in self.cat.models for mat in self.cat.model(tag).materials
                    if mat.bitmap is not None and mat.bitmap not in pngs]
        self.assertTrue(only_pak)
        self.assertIsNotNone(self.cat.texture(only_pak[0]))
        self.assertIsNone(self.cat.texture(None))
        self.assertIsNone(self.cat.texture(F.NO_BITMAP))
        self.assertIsNone(self.cat.texture(999999))

    def test_cache_returns_the_same_array(self):
        t = next(m.bitmap for m in self.cat.model(420).materials if m.bitmap is not None)
        self.assertIs(self.cat.texture(t), self.cat.texture(t))


@real
class RealCards(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cat = catalog()
        if cls.cat.impostor_pak is None:
            raise unittest.SkipTest("impostors.pak not built")

    def test_card_atlas_matches_the_preview_png(self):
        from PIL import Image
        previews = list((ASSETS / "preview").glob("impostor_0420_*.png"))
        if not previews:
            self.skipTest("no preview png for the marine")
        card = self.cat.card(420)
        self.assertEqual((card.side, card.grid, card.cels), (512, 8, 58))
        ref = np.asarray(Image.open(previews[0]).convert("RGBA"))
        got = card.atlas
        self.assertEqual(got.shape, ref.shape)
        self.assertGreater(((got[..., 3] > 0) == (ref[..., 3] > 0)).mean(), 0.97)
        both = (got[..., 3] > 0) & (ref[..., 3] > 0)
        self.assertLess(np.abs(got[..., :3].astype(float) - ref[..., :3].astype(float))[both].mean(), 14.0)

    def test_cels_and_geometry(self):
        card = self.cat.card(420)
        np.testing.assert_allclose(np.linalg.norm(card.directions, axis=1), 1.0, atol=1e-5)
        np.testing.assert_allclose((card.directions * card.right).sum(1), 0.0, atol=1e-5)
        np.testing.assert_allclose((card.directions * card.up).sum(1), 0.0, atol=1e-5)
        self.assertEqual(card.pick(card.directions[20]), 20)
        self.assertEqual(card.pick((0, 0, -1)), card.cels - 1)             # the last cel is straight below
        self.assertGreater(card.half, 0.1)
        # the card centre is inside the model's bounds
        m = self.cat.model(420)
        self.assertTrue(((card.centre >= m.bounds_min - 0.05) & (card.centre <= m.bounds_max + 0.05)).all())

    def test_missing_card_is_none(self):
        self.assertIsNone(self.cat.card(1206))                              # a first-person rig: excluded from baking

    def test_card_status_states(self):
        s = self.cat.card_status(420)
        self.assertEqual(s.state, K.READY)
        self.assertGreater(s.bytes, 80000)
        self.assertEqual(self.cat.card_status(390).state, K.EXCLUDED)       # Cortana: always her mesh (user ruling 2026-10-20)
        self.assertEqual(self.cat.card_status(1206).state, K.EXCLUDED)      # first-person rig
        self.assertEqual(self.cat.card_status(99999).state, K.EXCLUDED)
        no_opaque = self.cat.card_status(133)                               # hushed casket on
        self.assertEqual(no_opaque.state, K.EXCLUDED)
        self.assertIn("opaque", no_opaque.reason)

    def test_card_status_with_scene_counts_clips(self):
        s = self.cat.card_status(208, "x10")
        self.assertEqual((s.clips_have, s.clips_need), (9, 9))
        self.assertEqual(s.state, K.READY)
        self.assertGreater(s.bytes, 9 * 90000)
        self.assertEqual(self.cat.card_status(208, 0), self.cat.card_status(208, "x10"))
        hero = self.cat.card_status(402, "x10")
        self.assertEqual(hero.state, K.HERO_UNBAKED)
        self.assertEqual(hero.clips_need, 4)   # the captain's clips of x10: 3 + his alert idle (unit_set_seat "alert" is a looping clip since 3693f05)
        self.assertTrue(hero.bakeable)
        self.assertEqual(self.cat.card_status(402).state, K.READY)          # static atlas only outside a scene
        self.assertEqual(self.cat.card_status(169, "x10").state, K.READY)   # bomber: no clips

    def test_missing_static_and_scripted_are_reported(self):
        cat = K.Catalog(P.Paths(ROOT))
        cat._impostor_rows = {420: {"tag": 420, "name": "x", "skipped": None}}
        with mock.patch.object(K.Catalog, "impostor_pak", new_callable=mock.PropertyMock, return_value=None):
            s = cat.card_status(208)                                       # no row, no pak: needs a bake
        self.assertEqual(s.state, K.NEEDS_STATIC_BAKE)
        self.assertTrue(s.bakeable)
        self.assertGreater(s.bytes, 20000)
        cat = K.Catalog(P.Paths(ROOT))
        cat._scripted_rows = {(0, 208): [r for r in catalog().scripted_rows[(0, 208)] if r["clip"] < 4]}
        s = cat.card_status(208, "x10")
        self.assertEqual(s.state, K.NEEDS_SCRIPTED_BAKE)
        self.assertEqual((s.clips_have, s.clips_need), (4, 9))
        self.assertIn("5 of 9", s.reason)


# ------------------------------------------------------------------------------------------------------------ real BSPs
@real
class RealBsp(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cat = catalog()

    def test_names_follow_the_scenario_order(self):
        self.assertEqual(self.cat.bsp_names[:3], ["a10a", "a10b", "a10c"])
        self.assertEqual(self.cat.bsp_names[7:], ["a10_space", "x10hangar"])
        self.assertEqual(self.cat.bsp_index("a10b"), 1)
        self.assertEqual(self.cat.bsp_index(8), 8)

    def test_every_bsp_matches_the_converter_report(self):
        index = json.loads((ASSETS / "bsp" / "bsp_index.json").read_text())
        for i, name in enumerate(self.cat.bsp_names):
            b = self.cat.bsp(name)
            info = index[name]
            self.assertEqual(b.triangle_count, info["triangles"], name)
            self.assertEqual(len(b.positions), info["vertices"], name)
            self.assertEqual(b.chunk_count, info["chunks"], name)
            self.assertEqual(len(b.materials), info["materials"], name)
            np.testing.assert_allclose(b.bounds_min, info["lo"], atol=1e-4)
            np.testing.assert_allclose(b.bounds_max, info["hi"], atol=1e-4)
            self.assertLess(int(b.indices.max()), len(b.positions), name)
            self.assertEqual(b.positions.dtype, np.float32)
            self.assertEqual(b.colors.shape, (len(b.positions), 4))
            self.assertEqual(int(b.colors[:, 3].min()), 255)

    def test_chunk_boxes_contain_their_triangles_and_materials_are_valid(self):
        b = self.cat.bsp("a10a")
        for c in range(0, b.chunk_count, 7):
            idx = b.chunk_indices(c)
            if not len(idx):
                continue
            p = b.positions[idx]
            self.assertTrue((p >= b.chunk_min[c] - 1e-3).all() and (p <= b.chunk_max[c] + 1e-3).all(), c)
            self.assertLess(int(b.chunk_material[c]), len(b.materials))
        self.assertTrue(all(0 <= m.kind <= 4 for m in b.materials))
        self.assertTrue(any(m.bitmap is not None for m in b.materials))
        total = sum(len(v) for v in b.batches().values())
        self.assertEqual(total, len(b.indices))

    def test_baked_lighting_varies_and_uvs_exist(self):
        b = self.cat.bsp("a10b")
        self.assertGreater(float(b.colors[:, :3].std()), 5.0)
        self.assertGreater(float(b.uvs.std()), 0.01)

    def test_bsp_textures_decode(self):
        b = self.cat.bsp("a10a")
        found = 0
        for m in b.materials:
            if m.bitmap is not None and self.cat.texture(m.bitmap) is not None:
                found += 1
        self.assertGreater(found, len(b.materials) // 2)

    def test_load_is_fast(self):
        self.cat._bsp_cache.pop(0, None)
        start = time.time()
        self.cat.bsp("a10a")
        self.assertLess(time.time() - start, 1.5)


# ------------------------------------------------------------------------------------------------------------ placements
@real
class RealPlacements(unittest.TestCase):
    """Straight from inventory.json (placements.json ignored); the json path is compared in the last two tests."""

    @classmethod
    def setUpClass(cls):
        cls.cat = K.Catalog.open(ROOT)
        cls.cat.use_placements_json = False

    def test_keys_are_kind_and_block_index(self):
        pl = self.cat.placements()
        keys = [e.key for e in pl]
        self.assertEqual(len(keys), len(set(keys)))
        self.assertTrue(all(k.startswith("pl:") for k in keys))
        e = next(x for x in pl if x.key == "pl:vehicle:0")
        self.assertEqual(e.kind, "vehicle")
        self.assertEqual(e.block_index, 0)
        self.assertEqual(e.source, "placement")
        self.assertIsNone(e.object_index)
        kinds = {x.kind for x in pl}
        self.assertTrue({"scenery", "biped", "vehicle", "weapon", "machine", "equipment"} <= kinds)

    def test_named_objects_use_their_name_and_unnamed_a_model_label(self):
        inv = self.cat.inventory
        names = inv["object names"]
        pl = {e.key: e for e in self.cat.placements()}
        n = next(r for r in names if r["object type"] == "biped")
        self.assertEqual(pl[f"pl:biped:{n['object index']}"].label, n["name"])
        unnamed = next(e for e in pl.values() if e.kind == "equipment")
        self.assertRegex(unnamed.label, r"#\d+$")
        self.assertIn(unnamed.model_name.split("\\")[-1], unnamed.label)

    def test_positions_and_rotations_come_from_the_scenario(self):
        inv = self.cat.inventory
        pl = {e.key: e for e in self.cat.placements()}
        row = inv["scenery"][5]
        e = pl["pl:scenery:5"]
        np.testing.assert_allclose(e.position, row["position"], atol=1e-6)
        np.testing.assert_allclose(e.rotation, row["rotation"], atol=1e-6)
        self.assertEqual(e.variant, row["desired permutation"])
        self.assertEqual(e.script_created, bool(row["not placed"] & 1))

    def test_default_shown_as_is_model_for_vehicles_too(self):
        pl = self.cat.placements()
        self.assertTrue([e for e in pl if K.is_vehicle_name(e.model_name)])
        self.assertTrue(all(e.default_shown_as == "model" for e in pl))

    def disabled_keys(self):
        """Placements the pinned profile disables: convert_placements.py leaves them out of the .pl (placements.json pl_disabled)."""
        pj = ASSETS / "placements.json"
        if not pj.exists():
            return set()
        return {"pl:" + r["id"] for r in json.loads(pj.read_text(encoding="utf-8")) if r.get("pl_disabled")}

    def offsets(self):
        """The pinned profile's Offset per placement: convert_placements.py (:333) adds pl_offset to the position it writes into the .pl (the editor lists the tag position)."""
        pj = ASSETS / "placements.json"
        if not pj.exists():
            return {}
        return {"pl:" + r["id"]: r["pl_offset"] for r in json.loads(pj.read_text(encoding="utf-8")) if any(r.get("pl_offset") or ())}

    def test_bsp_filter_matches_the_pl_files(self):
        """Per BSP the editor lists exactly what convert_placements.py wrote into <bsp>.pl (position in a render chunk +-0.5),
        apart from the placements the pinned profile disables."""
        total_rows = 0
        disabled = self.disabled_keys()
        offsets = self.offsets()
        for i, name in enumerate(self.cat.bsp_names):
            pl_path = ASSETS / "bsp" / f"{name}.pl"
            if not pl_path.exists():
                continue
            rows = F.parse_dcpl(pl_path.read_bytes())
            ents = [e for e in self.cat.placements(name) if e.key not in disabled]
            self.assertTrue(all(e.bsp == i and e.bsp_name == name for e in ents))
            self.assertEqual(len(ents), len(rows), name)
            shift = lambda e: offsets.get(e.key, (0.0, 0.0, 0.0))   # a10's Recommended Settings move some placements (scenery:63 z -0.2)
            mine = sorted((e.model_tag, round(e.position[0] + shift(e)[0], 3), round(e.position[1] + shift(e)[1], 3), round(e.position[2] + shift(e)[2], 3)) for e in ents)
            theirs = sorted((int(r["model"]), round(float(r["pos"][0]), 3), round(float(r["pos"][1]), 3),
                             round(float(r["pos"][2]), 3)) for r in rows)
            self.assertEqual(mine, theirs, name)
            total_rows += len(rows)
        self.assertGreater(total_rows, 500)

    def test_placement_models_all_resolve_in_models_pak(self):
        for e in self.cat.placements():
            self.assertIn(e.model_tag, self.cat.models)

    def test_placements_json_path_gives_the_same_entities(self):
        """The placements step's placements.json and the direct inventory path must give identical Entities."""
        direct = self.cat.placements()
        rows = []
        for e in direct:
            rows.append({"id": f"{e.kind}:{e.block_index}", "kind": e.kind, "block_index": e.block_index, "name": None,
                         "model_tag": e.model_tag, "pos": list(e.position), "rot": list(e.rotation), "variant": e.variant,
                         "not_automatic": e.script_created, "bsps": self.cat.placement_bsps(e.key),
                         "in_campaign": e.in_campaign})
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "placements.json"
            p.write_text(json.dumps({"placements": rows}))
            with mock.patch.object(P.Paths, "placements_json", new_callable=mock.PropertyMock, return_value=p):
                cat2 = K.Catalog(P.Paths(ROOT))
                other = cat2.placements()
                self.assertEqual(len(other), len(direct))
                by = {e.key: e for e in other}
                for e in direct:
                    o = by[e.key]
                    self.assertEqual((o.model_tag, o.kind, o.block_index, o.variant, o.in_campaign),
                                     (e.model_tag, e.kind, e.block_index, e.variant, e.in_campaign))
                    np.testing.assert_allclose(o.position, e.position, atol=1e-6)
                    np.testing.assert_allclose(o.rotation, e.rotation, atol=1e-6)
                    self.assertEqual(o.bsp, e.bsp)
                self.assertEqual([x.key for x in cat2.placements("a10b")], [x.key for x in self.cat.placements("a10b")])
                cat2.close()

    def test_real_placements_json_matches_the_inventory_path_when_present(self):
        pj = ASSETS / "placements.json"
        if not pj.exists():
            self.skipTest("assets_build/a10/placements.json not written yet")
        direct = self.cat.placements()
        cat2 = K.Catalog(P.Paths(ROOT))
        other = cat2.placements()
        self.assertEqual({e.key for e in other}, {e.key for e in direct})
        by = {e.key: e for e in other}
        disabled = self.disabled_keys()
        for e in direct:
            o = by[e.key]
            # a disabled placement is in no .pl: placements.json says it is not loaded by the campaign
            in_campaign = False if e.key in disabled else e.in_campaign
            self.assertEqual((o.model_tag, o.label, o.script_created, o.in_campaign, o.bsp, o.variant),
                             (e.model_tag, e.label, e.script_created, in_campaign, e.bsp, e.variant), e.key)
            np.testing.assert_allclose(o.position, e.position, atol=1e-5)
            np.testing.assert_allclose(o.rotation, e.rotation, atol=1e-5)
        for name in cat2.bsp_names:
            self.assertEqual([x.key for x in cat2.placements(name)], [x.key for x in self.cat.placements(name)], name)
        cat2.close()


# ------------------------------------------------------------------------------------------------------------- real timelines
@real_cinematics
class RealTimeline(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cat = catalog()

    def test_scenes_and_durations(self):
        self.assertEqual(self.cat.scenes, ["x10", "x20", "x30"])
        # x10 6774 before camera_set ran in whole seconds (camera_scripting.c:283; the script sleeps on camera_time)
        self.assertEqual([self.cat.timeline(s).ticks for s in self.cat.scenes], [6694, 4372, 2508])   # x20 4186 + the 186 of x20_handover merged onto its end (0326010); x10 6694 since game_skip_ticks (7a254f7: its two calls of 5 ticks make later script events earlier), 6704 before

        self.assertEqual([self.cat.timeline(s).start_bsp for s in self.cat.scenes], [7, 1, 6])

    def test_actor_inventory_per_scene(self):
        counts = [len(self.cat.timeline(s).actors) for s in self.cat.scenes]
        # x10: +16 actors from the compiled hangar wakes (hogs, tank, pelican_3, running marines); +7 machines ('device machine' templates:
        # space_display, x10_light_1-4, x10_hangar_light_1/2). x30: +6 from the compiled pyro wakes (safe_pyro: main_cannon_fire, engine_fire,
        # spot_fire_1-3; approach_setup), 2026-10-21
        self.assertEqual(counts, [116, 12, 32])   # x20 +3 from the merged handover (keyesa10, pistola10, pilot_1), 0326010
        life = {a.object_index: a for a in self.cat.timeline("x10").actors}
        self.assertEqual(min(life), 205)
        a = life[238]
        self.assertEqual(a.name, "space_bomber_1")
        self.assertEqual(a.model_name, "vehicles\\fighterbomber\\fighterbomber")
        self.assertEqual(a.kind, "vehicle")

    def test_source_defaults_ignore_the_baked_overrides(self):
        tl = self.cat.timeline("x10")
        built = self.cat.timeline("x10", source_defaults=False)
        baked = int((self.cat.cinematics.events["op"] == F.OP_REPRESENTATION).sum())
        for tick in range(0, tl.ticks, 150):
            self.assertTrue(all(e.override is None for e in tl.entities_at(tick)))
        if baked:
            seen = {e.key for tick in range(0, built.ticks, 30) for e in built.entities_at(tick) if e.override}
            self.assertTrue(seen, "the bin has REPRESENTATION events but none showed")
            self.assertTrue(all(k.startswith("cs:x10:") or k.startswith("cs:x30:") for k in seen))

    def test_source_model_comes_from_the_scenario_not_the_bin(self):
        tl = self.cat.timeline("x10")
        for e in tl.entities_at(1305):
            tmpl = self.cat.cutscene_templates.get(e.object_index)
            if tmpl:
                self.assertEqual(e.model_tag, tmpl["model_tag"])
                self.assertEqual(e.variant, tmpl["variant"])

    def test_crewman_panic_and_bridge_crew_share_one_model_in_one_bsp(self):
        """The a10b bridge (the x10-alt abort): the four 'crew_panic' actors and the other crewmen are the SAME model (208)
        in the SAME BSP, so a card on one and a mesh on another is a mixed model there. models_by_bsp exposes exactly that."""
        tl = self.cat.timeline("x10")
        es = tl.entities_at(1305)
        crew = [e for e in es if e.model_tag == 208]
        self.assertTrue({"x10_crew_1l", "x10_crew_pr", "x10_crew_3l"} <= {e.label for e in crew})
        self.assertTrue(all(e.bsp == 1 and e.bsp_name == "a10b" for e in es))
        self.assertTrue(all(e.default_shown_as == "model" for e in crew))
        by_bsp = tl.models_by_bsp()
        names = {o: a.name for o in by_bsp[1][208] for a in tl.actors if a.object_index == o}
        self.assertTrue({"x10_crew_panic_1", "x10_crew_panic_2", "x10_crew_1l", "x10_crew_pr"} <= set(names.values()), names)
        self.assertTrue(set(by_bsp) <= set(range(9)))

    def test_bomber_vehicles_default_to_model(self):
        es = {e.label: e for e in self.cat.timeline("x10").entities_at(700)}
        bombers = [e for n, e in es.items() if n.startswith("space_bomber")]
        self.assertTrue(bombers)
        self.assertTrue(all(e.default_shown_as == "model" and e.kind == "vehicle" for e in bombers))

    def test_bsp_and_camera_per_tick(self):
        tl = self.cat.timeline("x10")
        self.assertEqual(tl.bsp_at(0), 7)
        self.assertEqual(tl.bsp_at(1400), 1)
        cam = tl.camera_at(0)
        self.assertIsNotNone(cam)
        self.assertEqual(cam.bsp, 7)
        first = tl.camera_events[0]
        self.assertEqual(first.tick, 0)
        np.testing.assert_allclose(cam.eye, first.eye, atol=1e-4)
        self.assertGreater(len(tl.camera_events), 50)
        self.assertEqual([e.tick for e in tl.camera_events], sorted(e.tick for e in tl.camera_events))
        mid = tl.camera_at(500)
        self.assertTrue(0.2 < mid.fov < 2.8)
        f, u = mid.forward_up()
        self.assertAlmostEqual(float(np.linalg.norm(f)), 1.0, places=6)
        self.assertAlmostEqual(float(np.dot(f, u)), 0.0, places=6)
        self.assertTrue(tl.bsp_events)

    def test_every_scene_replays_cleanly_at_the_end(self):
        for s in self.cat.scenes:
            tl = self.cat.timeline(s)
            end = tl.entities_at(tl.ticks)
            self.assertLessEqual(len(end), 128)
            for e in end:
                self.assertTrue(np.isfinite(e.position).all())
                self.assertIn(e.model_tag, self.cat.models)

    def test_attached_actors_follow_their_parent(self):
        tl = self.cat.timeline("x10")
        ev = tl.events
        attaches = [(int(e["tick"]), int(e["arg"]), int(e["aux"])) for e in ev if e["op"] == F.OP_ATTACH]
        self.assertTrue(attaches)
        checked = 0
        for tick, child, parent in attaches:
            es = {e.object_index: e for e in tl.entities_at(tick + 1)}
            if child in es and parent in es and es[child].parent_object == parent:
                self.assertTrue(np.isfinite(es[child].position).all())
                # the child is near its parent (a hand-held prop or a crew member in a seat), not at the world origin
                self.assertLess(float(np.linalg.norm(np.subtract(es[child].position, es[parent].position))), 30.0)
                checked += 1
        self.assertGreater(checked, 3)

    def test_animation_events_report_clip_and_frame(self):
        tl = self.cat.timeline("x10")
        ev = [e for e in tl.events if e["op"] == F.OP_ANIMATION and e["aux"] != F.NONE]
        self.assertTrue(len(ev) > 20)
        e0 = ev[0]
        tick = int(e0["tick"]) + 5
        es = {e.object_index: e for e in tl.entities_at(tick)}
        ent = es.get(int(e0["arg"]))
        if ent is not None and ent.clip is not None:
            self.assertGreaterEqual(ent.clip_frame, 0.0)
            self.assertLessEqual(ent.clip_frame, 5.0 + 1e-9)
            self.assertNotEqual(ent.clip, "")

    def test_scrubbing_performance(self):
        tl = self.cat.timeline("x10")
        rng = random.Random(7)
        start = time.time()
        for _ in range(100):
            tl.entities_at(rng.randrange(0, tl.ticks))
        self.assertLess(time.time() - start, 1.0)

    def test_timeline_construction_is_fast(self):
        start = time.time()
        CutsceneTimeline(self.cat, "x10")
        self.assertLess(time.time() - start, 1.0)

    def test_all_entities_one_per_actor(self):
        tl = self.cat.timeline("x10")
        ents = tl.all_entities()
        self.assertEqual(len(ents), len(tl.actors))
        self.assertEqual(len({e.key for e in ents}), len(ents))


@real
class RealCatalog(unittest.TestCase):
    def test_open_is_fast(self):
        start = time.time()
        cat = K.Catalog.open(ROOT)
        self.assertLess(time.time() - start, 1.0)
        self.assertEqual(len(cat.models), 77)
        cat.close()

    def test_reload_clears_caches(self):
        cat = K.Catalog.open(ROOT)
        cat.model(420)
        cat.bsp(0)
        cat.reload()
        self.assertEqual(cat._model_cache, {})
        self.assertEqual(cat._bsp_cache, {})
        self.assertEqual(len(cat.models), 77)
        self.assertIsNotNone(cat.model(420))
        cat.close()

    def test_worker_thread_and_ui_thread_can_share_the_catalog(self):
        import threading
        cat = K.Catalog.open(ROOT)
        errors = []

        def work(fn):
            try:
                fn()
            except Exception as e:  # noqa: BLE001
                errors.append(e)

        jobs = [lambda: cat.bsp("a10c"), lambda: [cat.model(t) for t in list(cat.models)[:20]],
                lambda: [cat.texture(m.bitmap) for m in cat.model(420).materials], lambda: cat.placements("a10c")]
        threads = [threading.Thread(target=work, args=(j,)) for j in jobs]
        [t.start() for t in threads]
        [t.join() for t in threads]
        self.assertEqual(errors, [])
        cat.close()

    def test_unknown_model_raises_keyerror(self):
        with self.assertRaises(KeyError):
            catalog().model(123456)

    def test_object_model_resolution_uses_tags_pak(self):
        cat = catalog()
        # scenery palette entry 0 of a10 is the single_marker_forward emitter (tag 158)
        self.assertEqual(cat.scenario_object("scenery", 0)["model_tag"], 158)
        self.assertEqual(cat.scenario_object("biped", 0)["kind"], "biped")
        self.assertIsNone(cat.scenario_object("biped", 99999))


# ------------------------------------------------------------------------------------------------ reflection materials
def env_blob(shaders, records):
    """A DCMD header + env table only (parse_dcmd_env reads nothing else): records {shader index: (cube, flags, ext)}."""
    head = bytearray(96)
    head[:4] = b"DCMD"
    struct.pack_into("<8H", head, 4, 0, 0, 0, 0, shaders, 0, 0, 2)
    table = b"".join(F.ENV_RECORD.pack(*((records[i][0], records[i][1], 1, 1, 1, 1, 1, 0.5, 0.5, 0.5, 1, 10, 12, 1.0, records[i][2])
                                         if i in records else (0xFFFFFFFF, 0, 0) + (0,) * 12)) for i in range(shaders))
    if records:
        struct.pack_into("<II", head, 80, 96, shaders)
    return bytes(head) + table


def world_env_dcb(path, cubes, version=6):
    """A DCBS file with a material table and a world_env table (the only sections the reflection reader touches)."""
    n = len(cubes)
    mats = b"".join(struct.pack("<IhHIHH", 100 + i, 0, 0, 0xFFFFFFFF, 0, 0) for i in range(n))
    env = b"".join(struct.pack("<I8fI", c, *([0.5] * 8), 1 if c != 0xFFFFFFFF else 0) for c in cubes)
    head = bytearray(128)
    head[:4] = b"DCBS"
    struct.pack_into("<II", head, 4, version, n)
    struct.pack_into("<I", head, 64, 128)
    struct.pack_into("<II", head, 116, 128 + len(mats), n)
    Path(path).write_bytes(bytes(head) + mats + env)


class ReflectionFormats(unittest.TestCase):
    def test_env_table_rows(self):
        rows = F.parse_dcmd_env(env_blob(3, {0: (43, 1, 0), 2: (222, 1, 4)}))
        self.assertEqual([r and (r["cube"], r["min_level"]) for r in rows], [(43, 1), None, (222, 4)])

    def test_no_table_and_not_eligible(self):
        self.assertEqual(F.parse_dcmd_env(env_blob(2, {})), [])
        self.assertEqual(F.parse_dcmd_env(env_blob(1, {0: (43, 0, 0)})), [None])   # flags without the eligible bit

    def test_bad_blobs(self):
        with self.assertRaises(ValueError):
            F.parse_dcmd_env(b"nope" * 30)
        blob = bytearray(env_blob(2, {0: (1, 1, 0)}))
        struct.pack_into("<I", blob, 84, 3)   # count != shaders
        with self.assertRaises(ValueError):
            F.parse_dcmd_env(bytes(blob))
        with self.assertRaises(ValueError):
            F.parse_dcmd_env(env_blob(2, {0: (1, 1, 0)})[:100])

    def test_world_env_file(self):
        with tempfile.TemporaryDirectory() as t:
            f = Path(t) / "x.dcb"
            world_env_dcb(f, [0xFFFFFFFF, 77, 0xFFFFFFFF])
            env = F.read_dcb_world_env_file(f)
            self.assertEqual(list(env["cube"]), [0xFFFFFFFF, 77, 0xFFFFFFFF])
            self.assertEqual(list(env["flags"]), [0, 1, 0])
            world_env_dcb(f, [5, 6], version=5)    # older file: every record none
            self.assertEqual(list(F.read_dcb_world_env_file(f)["cube"]), [0xFFFFFFFF] * 2)

    @real
    def test_real_chief_and_elite_env(self):
        cat = catalog()
        seen = {}
        for tag, info in cat.models.items():
            if info.name in ("characters\\cyborg\\cyborg", "characters\\elite\\elite"):
                seen[info.name] = F.parse_dcmd_env(cat.model_pak[tag])
        for name, rows in seen.items():
            d = F.parse_dcmd_blob(cat.model_pak[next(t for t, i in cat.models.items() if i.name == name)])
            self.assertTrue(not rows or len(rows) == len(d.shaders), name)
        if "characters\\cyborg\\cyborg" in seen:
            self.assertTrue(any(seen["characters\\cyborg\\cyborg"]))


class ReflectionCatalog(unittest.TestCase):
    CHIEF = "characters\\cyborg\\cyborg"

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.addCleanup(self._tmp.cleanup)
        a = self.root / "assets_build" / "a30"
        (a / "bsp").mkdir(parents=True)
        (a / "models.json").write_text(json.dumps([{"tag": 5, "name": self.CHIEF, "shaders": ["x\\armor", "x\\visor"]},
                                                   {"tag": 6, "name": "vehicles\\warthog\\warthog"}]))
        (a / "tag_manifest.json").write_text(json.dumps({"map": "a30", "tags": [[100, "senv", "levels\\a30\\shaders\\glass wall", True],
                                                                                [101, "senv", "levels\\a30\\shaders\\floor", True]]}))
        self.cat = K.Catalog(P.Paths(self.root, "a30"))
        self.refl = self.cat.paths.profiles / "reflection_materials.json"

    def models(self, built=None, side=None, choices=None):
        built = {"x\\armor": 3, "x\\visor": 1} if built is None else built
        if side is not None:
            (self.cat.paths.assets).joinpath("reflection_catalog.json").write_text(json.dumps({"models": {self.CHIEF: side}}))
        if choices is not None:
            self.refl.parent.mkdir(parents=True, exist_ok=True)
            self.refl.write_text(json.dumps({"version": 1, "models": {self.CHIEF: choices}}))
        with mock.patch.object(K.Catalog, "_model_env_built", return_value=built):
            return {r["key"]: r for r in self.cat.reflective_materials("model", 5)}

    def test_default_everything_built_reflects(self):
        rows = self.models()
        self.assertEqual({k: (r["kind"], r["built"], r["override"], r["effective"]) for k, r in rows.items()},
                         {"x\\armor": ("armor", True, None, True), "x\\visor": ("visor", True, None, True)})
        self.assertEqual(rows["x\\visor"]["label"], "visor")

    def test_off_entry_stays_listed_after_rebuild(self):
        rows = self.models(built={"x\\visor": 1}, side=["x\\armor", "x\\visor"], choices={"x\\armor": False})
        self.assertEqual((rows["x\\armor"]["built"], rows["x\\armor"]["override"], rows["x\\armor"]["effective"]), (False, False, False))
        self.assertTrue(rows["x\\visor"]["effective"])

    def test_rebuild_needed_states(self):
        rows = self.models(choices={"x\\armor": False})   # built but turned off: built != effective
        self.assertEqual((rows["x\\armor"]["built"], rows["x\\armor"]["effective"]), (True, False))
        rows = self.models(built={}, side=["x\\armor"], choices={"x\\armor": True})   # forced on again, not rebuilt yet
        self.assertEqual((rows["x\\armor"]["built"], rows["x\\armor"]["effective"]), (False, True))

    def test_true_never_invents_a_reflection(self):
        rows = self.models(built={"x\\visor": 1}, choices={"x\\floor": True, "x\\gone": False})
        self.assertNotIn("x\\floor", rows)
        self.assertFalse(rows["x\\gone"]["effective"])   # an off entry of a material no longer built is still listed

    def test_kinds(self):
        with mock.patch.object(K.Catalog, "_model_env_built", return_value={"v\\body": 3}):
            self.assertEqual(self.cat.reflective_materials("model", 6)[0]["kind"], "vehicle")
        with mock.patch.object(K.Catalog, "_model_env_built", return_value={"e\\head": 4}):
            self.assertEqual(self.cat.reflective_materials("model", 5)[0]["kind"], "sheen")

    def test_no_reflection_no_rows_and_bad_scope(self):
        self.assertEqual(self.models(built={}), {})
        with self.assertRaises(ValueError):
            self.cat.reflective_materials("sky", 5)
        with self.assertRaises(KeyError):
            self.cat.reflective_materials("model", 99)

    def test_bsp_built_sidecar_and_choices(self):
        f = self.cat.paths.bsp / "a30_a.dcb"
        world_env_dcb(f, [0x55, 0xFFFFFFFF])
        (self.cat.paths.assets / "reflection_catalog.json").write_text(json.dumps({"bsp": {"a30_a": [
            {"key": "0:levels\\a30\\shaders\\glass wall", "label": "glass wall"}, {"key": "1:levels\\a30\\shaders\\floor", "label": "floor"}]}}))
        self.refl.parent.mkdir(parents=True)
        self.refl.write_text(json.dumps({"version": 1, "bsp": {"a30_a": {"1:levels\\a30\\shaders\\floor": False}}}))
        rows = {r["key"]: r for r in self.cat.reflective_materials("bsp", "a30_a")}
        glass, floor = rows["0:levels\\a30\\shaders\\glass wall"], rows["1:levels\\a30\\shaders\\floor"]
        self.assertEqual((glass["kind"], glass["built"], glass["effective"], glass["label"]), ("wall", True, True, "glass wall"))
        self.assertEqual((floor["built"], floor["override"], floor["effective"]), (False, False, False))

    def test_bsp_without_sidecar_names_the_material(self):
        world_env_dcb(self.cat.paths.bsp / "a30_a.dcb", [0xFFFFFFFF, 0x55])
        self.cat._tag_paths = {101: "levels\\a30\\shaders\\floor"}
        (row,) = self.cat.reflective_materials("bsp", "a30_a")
        self.assertEqual(row["key"], "1:levels\\a30\\shaders\\floor")
        self.assertIn("floor", row["label"])

    def shader_blob(self, shaders):
        """A DCMD blob with only a shader table: shaders [(shader tag, base bitmap)] (everything else empty)."""
        head = bytearray(96)
        head[:4] = b"DCMD"
        struct.pack_into("<8H", head, 4, 0, 0, 0, 0, len(shaders), 0, 0, 2)
        struct.pack_into("<9I", head, 36, 96, 96, 96, 96, 96, 96, 96, 96, 96)
        table = b"".join(struct.pack("<IHHII", t, 0, 0, base, 0) for t, base in shaders)
        struct.pack_into("<II", head, 72, 96 + len(table), len(shaders))      # version 2 detail table (all zero)
        return bytes(head) + table + bytes(F.DCMD_DETAIL.size * len(shaders))

    def test_material_bitmap_of_a_model_shader(self):
        blob = self.shader_blob([(100, 0x31), (101, 0xFFFFFFFF), (999, 0x44)])
        self.cat._tag_paths = {100: "levels\\a30\\shaders\\glass wall", 101: "levels\\a30\\shaders\\floor"}
        with mock.patch.object(K.Catalog, "model_pak", new_callable=mock.PropertyMock, return_value={5: blob}):
            bitmap = lambda row: self.cat.reflective_material_bitmap("model", 5, row)
            self.assertEqual(bitmap("levels\\a30\\shaders\\glass wall"), 0x31)
            self.assertIsNone(bitmap("levels\\a30\\shaders\\floor"))      # shader without a base bitmap
            self.assertEqual(bitmap("x\\armor"), None)                    # unknown path
            self.assertIsNone(self.cat.reflective_material_bitmap("model", 6, "x\\armor"))   # model not in the pak

    def test_material_bitmap_falls_back_to_the_models_json_shader_name(self):
        blob = self.shader_blob([(777, 0x12), (778, 0x13)])       # tags the manifest does not know: models.json names them
        with mock.patch.object(K.Catalog, "model_pak", new_callable=mock.PropertyMock, return_value={5: blob}):
            self.assertEqual(self.cat.reflective_material_bitmap("model", 5, "x\\visor"), 0x13)
            self.assertEqual(self.cat.reflective_material_bitmap("model", 5, "x\\armor"), 0x12)

    def test_material_bitmap_of_a_bsp_material(self):
        f = self.cat.paths.bsp / "a30_a.dcb"
        world_env_dcb(f, [0x55, 0xFFFFFFFF])
        raw = bytearray(f.read_bytes())
        size = F.BSP_MATERIAL.itemsize
        struct.pack_into("<I", raw, 128 + 0 * size + 8, 0x66)             # material 0: base bitmap
        f.write_bytes(bytes(raw))
        bitmap = lambda row: self.cat.reflective_material_bitmap("bsp", "a30_a", row)
        self.assertEqual(bitmap("0:levels\\a30\\shaders\\glass wall"), 0x66)
        self.assertIsNone(bitmap("1:levels\\a30\\shaders\\floor"))        # base is NO_BITMAP
        self.assertIsNone(bitmap("7:levels\\a30\\shaders\\gone"))         # index past the table
        self.assertIsNone(bitmap("no index"))
        self.assertIsNone(self.cat.reflective_material_bitmap("bsp", "missing", "0:x"))

    def test_set_reflections_is_one_write(self):
        writes = []
        import reflection_materials as rm
        real = rm.save
        with mock.patch.object(rm, "save", side_effect=lambda *a, **k: (writes.append(1), real(*a, **k))[1]):
            self.cat.set_reflections("model", 5, [("x\\armor", False), ("x\\visor", True)])
            self.assertEqual(len(writes), 1)
            self.cat.set_reflections("model", 5, [("x\\armor", None)])
        doc = json.loads(self.refl.read_text())
        self.assertEqual(doc["models"], {self.CHIEF: {"x\\visor": True}})
        self.cat.set_reflections("model", 5, [("x\\visor", None)])
        self.assertEqual(json.loads(self.refl.read_text())["models"], {})
        self.cat.set_reflections("bsp", "a30_a", [("1:k", False)])
        self.assertEqual(json.loads(self.refl.read_text())["bsp"], {"a30_a": {"1:k": False}})

    def test_set_reflection_needs_the_assets_module_or_writes_it(self):
        import sys as _sys
        fake = mock.Mock()
        with mock.patch.dict(_sys.modules, {"reflection_materials": fake}):
            self.cat.set_reflection("model", 5, "x\\armor", False)
            self.cat.set_reflection("bsp", "a30_a", "1:k", None)
        fake.set_shader.assert_any_call("a30", "model", self.CHIEF, "x\\armor", False, self.root)
        fake.set_shader.assert_any_call("a30", "bsp", "a30_a", "1:k", None, self.root)

    def test_apply_command(self):
        cmd = self.cat.reflection_apply_command("model", 5)
        self.assertIn("convert_models.py", cmd[1])
        self.assertEqual(cmd[cmd.index("--only-model") + 1], "5")
        self.assertEqual(cmd[cmd.index("--map") + 1], "a30")
        cmd = self.cat.reflection_apply_command("bsp", "a30_a")
        self.assertTrue(cmd[1].endswith("convert_bsp.py"))
        self.assertEqual(cmd[-2:], ["--bsp", "a30_a"])

    def test_paths_match_the_build_tools(self):
        from tools.mapeditor import ensure_asset_tools
        ensure_asset_tools()
        try:
            import reflection_materials as rm
        except ImportError:
            self.skipTest("tools/assets/reflection_materials.py not landed yet")
        for m in ("a10", "a30", "a50"):
            self.assertEqual(rm.file_path(m, self.root), P.Paths(self.root, m).reflection_file)
            self.assertEqual(rm.project_dir(m, self.root), P.Paths(self.root, m).profiles)

    @real
    def test_real_a10_chief_lists_its_reflections(self):
        cat = catalog()
        tag = next((t for t, i in cat.models.items() if i.name == self.CHIEF), None)
        if tag is None:
            self.skipTest("no chief model")
        rows = cat.reflective_materials("model", tag)
        self.assertTrue(rows)
        self.assertTrue(all(r["built"] and r["effective"] and r["override"] is None for r in rows if r["built"]))
        kinds = {r["kind"] for r in rows}
        self.assertTrue(kinds & {"visor", "armor"})


class SharedReflectionRules(ReflectionCatalog):
    """The shared 'all maps' rule (tools/assets/reflection_materials.global_*): rows, writes, rebuild-all commands."""

    def setUp(self):
        super().setUp()
        self.shared = self.root / "assets_editable" / "dce-map-editor" / "reflection_all_maps.json"

    def test_name_key_matches_the_assets_module(self):
        from tools.mapeditor import ensure_asset_tools
        ensure_asset_tools()
        import reflection_materials as rm
        for text in ("levels\\a10\\shaders\\Panel Scuff", "3:levels/a30/shaders/Panel Scuff", "Panel Scuff (material 12)",
                     "  Glass  (Material 4) ", "plain", "7:x\\y\\Z (material 7)", ""):
            self.assertEqual(K.name_key(text), rm.name_key(text), text)
        self.assertEqual(K.name_key("3:levels\\a30\\shaders\\Panel Scuff"), "panel scuff")
        self.assertEqual(K.name_key("Panel Scuff (material 12)"), "panel scuff")

    def test_file_lives_in_the_shared_profile_folder(self):
        self.assertEqual(K.all_maps_path(self.root), self.root / "assets_editable" / "dce-map-editor" / "reflection_all_maps.json")
        self.cat.set_all_maps("Armor", False)
        self.assertEqual(json.loads(self.shared.read_text()), {"version": 1, "names": {"armor": False}})

    def test_rows_source_all_maps_and_effective(self):
        rows = self.models()
        self.assertEqual({k: (r["source"], r["all_maps"], r["effective"]) for k, r in rows.items()},
                         {"x\\armor": ("default", None, True), "x\\visor": ("default", None, True)})
        self.cat.set_all_maps("armor", False)
        rows = self.models()          # read on every call: nothing stale
        self.assertEqual((rows["x\\armor"]["source"], rows["x\\armor"]["all_maps"], rows["x\\armor"]["effective"]),
                         ("all_maps", False, False))
        self.assertEqual((rows["x\\armor"]["override"], rows["x\\visor"]["source"]), (None, "default"))
        self.cat.set_all_maps("armor", None)
        self.assertTrue(self.models()["x\\armor"]["effective"])

    def test_map_choice_beats_the_shared_rule(self):
        self.cat.set_all_maps("armor", False)
        rows = self.models(choices={"x\\armor": True})
        self.assertEqual((rows["x\\armor"]["source"], rows["x\\armor"]["all_maps"], rows["x\\armor"]["effective"]), ("map", False, True))
        self.cat.set_all_maps("visor", True)
        rows = self.models(choices={"x\\visor": False})
        self.assertEqual((rows["x\\visor"]["source"], rows["x\\visor"]["effective"]), ("map", False))

    def test_shared_true_never_invents_a_reflection(self):
        self.cat.set_all_maps("floor", True)
        rows = self.models(built={"x\\visor": 1})
        self.assertEqual(set(rows), {"x\\visor"})
        rows = self.models(built={"x\\visor": 1}, choices={"x\\floor": False})   # an off entry for a non-built one stays listed, still off
        self.assertEqual((rows["x\\floor"]["source"], rows["x\\floor"]["effective"]), ("map", False))

    def test_bsp_keys_use_the_name_after_the_index(self):
        self.cat.set_all_maps("glass wall", False)
        (self.cat.paths.assets / "reflection_catalog.json").write_text(json.dumps({"bsp": {"a30_a": [
            {"key": "4:levels\\a30\\shaders\\Glass Wall", "label": "Glass Wall (material 4)"}]}}))
        with mock.patch.object(K.Catalog, "_bsp_env_built", return_value={}):
            rows = self.cat.reflective_materials("bsp", "a30_a")
        self.assertEqual((rows[0]["source"], rows[0]["effective"]), ("all_maps", False))

    def test_set_all_maps_many_is_one_write_and_clears(self):
        self.cat.set_all_maps_many([("Armor", False), ("x\\visor", True), ("gone", None)])
        self.assertEqual(json.loads(self.shared.read_text())["names"], {"armor": False, "visor": True})
        self.assertTrue(self.shared.read_bytes().endswith(b"\n") and b"\r" not in self.shared.read_bytes())
        self.cat.set_all_maps_many([("armor", None)])
        self.assertEqual(json.loads(self.shared.read_text())["names"], {"visor": True})

    def test_set_all_maps_many_rejects_an_empty_name(self):
        with self.assertRaises(ValueError):
            self.cat.set_all_maps_many([("armor", False), (" (material 3)", True)])
        self.assertFalse(self.shared.exists())        # nothing half written

    def test_set_all_maps_needs_the_assets_module(self):
        import sys as _sys
        fake = mock.Mock()
        with mock.patch.dict(_sys.modules, {"reflection_materials": fake}):
            self.cat.set_all_maps("Armor", True)
        fake.set_global.assert_called_once_with("armor", True, self.root)

    def test_rows_read_the_file_without_the_assets_module(self):
        import sys as _sys
        self.shared.parent.mkdir(parents=True, exist_ok=True)
        self.shared.write_text(json.dumps({"version": 1, "names": {"armor": False, "bad": "x"}}))
        stub = mock.Mock(spec=["load", "save", "set_shader"])
        stub.load.return_value = {"models": {}, "bsp": {}}
        with mock.patch.dict(_sys.modules, {"reflection_materials": stub}):
            self.assertEqual(self.cat._reflection_globals(), {"armor": False})

    # -- rebuild all maps that use a material
    def build_maps(self):
        """a30 has a sidecar (chief armor), a40 has none (found by scanning), a50 has no material of that name. A sidecar never hides
        what is built: every map is scanned too."""
        build = self.root / "assets_build"
        for m in ("a30", "a40", "a50"):
            (build / m / "bsp").mkdir(parents=True, exist_ok=True)
            (build / m / "models.pak").write_bytes(b"")
        (build / "a30" / "models.json").write_text(json.dumps([{"tag": 5, "name": self.CHIEF, "shaders": []}]))
        (build / "a30" / "reflection_catalog.json").write_text(json.dumps({"models": {self.CHIEF: ["x\\Armor"]}}))
        (build / "a40" / "models.json").write_text(json.dumps([{"tag": 9, "name": "scenery\\panel\\panel", "shaders": []},
                                                              {"tag": 10, "name": "scenery\\other\\other", "shaders": []}]))
        (build / "a40" / "bsp" / "bsp_index.json").write_text(json.dumps({"0": {"path": "levels\\a40\\a40_a"}}))
        (build / "a50" / "models.json").write_text("[]")
        return build

    def scan_patches(self):
        envs = {9: {"y\\ARMOR": 2}, 10: {"y\\pipe": 1}}
        return (mock.patch.object(K.Catalog, "_model_env_built", lambda cat, tag: envs.get(tag, {})),
                mock.patch.object(K.Catalog, "_bsp_env_built", lambda cat, short: {3: "levels\\a40\\shaders\\Armor", 4: ""}))

    def test_rebuild_all_uses_sidecars_and_scans_maps_without_one(self):
        self.build_maps()
        closed = []
        real_close = K.Catalog.close
        a, b = self.scan_patches()
        with a, b, mock.patch.object(K.Catalog, "close", lambda cat: (closed.append(cat.map_id), real_close(cat))[1]):
            cmds, notes = self.cat.reflection_rebuild_all_commands("Armor (material 3)")
        self.assertEqual(notes, [])
        self.assertEqual(closed, ["a30", "a40", "a50"])  # every scanned map is released (Windows keeps pak files open)
        got = sorted((c[c.index("--map") + 1], c[1].replace("\\", "/").rsplit("/", 1)[-1]) for c in cmds)
        self.assertEqual(got, [("a30", "convert_models.py"), ("a40", "convert_bsp.py"), ("a40", "convert_models.py")])
        model = next(c for c in cmds if "--only-model" in c and "a40" in c)
        self.assertEqual(model[model.index("--only-model") + 1], "9")
        self.assertEqual(next(c for c in cmds if "--bsp" in c)[-2:], ["--bsp", "a40_a"])

    def test_rebuild_all_finds_built_items_a_sidecar_does_not_list(self):
        build = self.build_maps()
        (build / "a30" / "models.json").write_text(json.dumps([{"tag": 5, "name": self.CHIEF, "shaders": []},
                                                              {"tag": 6, "name": "vehicles\\wart\\wart", "shaders": []}]))
        envs = {6: {"y\\Armor": 2}}
        with mock.patch.object(K.Catalog, "_model_env_built", lambda cat, tag: envs.get(tag, {}) if cat.map_id == "a30" else {}),                 mock.patch.object(K.Catalog, "_bsp_env_built", return_value={}):
            cmds, notes = self.cat.reflection_rebuild_all_commands("armor")
        tags = sorted(c[c.index("--only-model") + 1] for c in cmds)
        self.assertEqual(tags, ["5", "6"])             # 5 from the sidecar (not built), 6 only from the built file
        self.assertEqual(notes, [])

    def test_rebuild_all_nothing_and_unreadable_map(self):
        self.build_maps()
        a, b = self.scan_patches()
        with a, b:
            self.assertEqual(self.cat.reflection_rebuild_all_commands("no such material"), ([], []))
        with mock.patch.object(K.Catalog, "_model_env_built", side_effect=OSError("locked")), \
                mock.patch.object(K.Catalog, "_bsp_env_built", return_value={}):
            cmds, notes = self.cat.reflection_rebuild_all_commands("armor")
        self.assertEqual(len(cmds), 1)                  # a30 from its sidecar still builds
        self.assertTrue(any(n.startswith("a40:") and "locked" in n for n in notes))

    def test_rebuild_all_lists_unresolved_models_as_notes(self):
        build = self.build_maps()
        (build / "a30" / "models.json").write_text("[]")
        a, b = self.scan_patches()
        with a, b:
            cmds, notes = self.cat.reflection_rebuild_all_commands("armor")
        self.assertEqual({c[c.index("--map") + 1] for c in cmds}, {"a40"})
        self.assertTrue(any("a30" in n and "not in models.json" in n for n in notes))

    def test_rebuild_all_with_the_assets_module_stubbed(self):
        import sys as _sys
        self.build_maps()
        fake = mock.Mock()
        fake.affected_items.return_value = [dict(map="a30", scope="model", key=self.CHIEF, shader_key="x\\armor")]
        fake.catalog_path.side_effect = lambda m, root: Path(root) / "assets_build" / m / "reflection_catalog.json"
        fake.apply_commands.return_value = ([["py", "one"]], ["a9: gone (no models.json)"])
        with mock.patch.dict(_sys.modules, {"reflection_materials": fake}):
            a, b = self.scan_patches()
            with a, b:
                cmds, notes = self.cat.reflection_rebuild_all_commands("Armor")
        self.assertEqual(cmds, [["py", "one"]])
        self.assertEqual(notes, ["skipped a9: gone (no models.json)"])
        self.assertEqual(fake.affected_items.call_args.args[0], "armor")
        scanned = fake.apply_commands.call_args.args[0]
        self.assertEqual(sorted((i["map"], i["scope"]) for i in scanned), [("a30", "model"), ("a40", "bsp"), ("a40", "model")])


if __name__ == "__main__":
    unittest.main()
