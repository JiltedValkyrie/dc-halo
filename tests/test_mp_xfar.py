"""MULTIPLAYER XFAR Spartan bake (F15.f; tools/assets/mp_xfar.py, mp_models.py): the models_x.pak row of the cyborg from Cortana's hand cut
(tools/assets/mp_xfar/). A synthetic cyborg DCMD always; the baked one of every MP map that has assets_build/<map>/models.pak (read only, nothing written there).
Run: python -m unittest tests.test_mp_xfar"""
import inspect
import json
import struct
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools"))
import build_map  # noqa: E402
import mp_maps  # noqa: E402
import mp_xfar  # noqa: E402

ORDER = ("nodes", "regions", "perms", "markers", "shaders", "geoms", "parts", "vertices", "indices")


def hand_cut():
    d = mp_xfar.DATA
    return ((d / "cyborg_xfar.obj").read_text(encoding="utf-8"), json.loads((d / "cyborg_xfar.skin.json").read_text(encoding="utf-8")),
            json.loads((d / "cyborg_xfar.pad.json").read_text(encoding="utf-8")))


def synthetic_cyborg():
    """A v2 DCMD with the cyborg's counts (19 nodes, 8 markers, 1 region, 1 permutation, 4 shaders) and one geometry of 4 parts, part 2 the armour (shader 2)."""
    nodes, markers, shaders = 19, 8, 4
    sec = {
        "nodes": bytes(range(44)) * nodes,
        "regions": struct.pack("<32xHH4x", 0, 1),
        "perms": struct.pack("<32xhh12x", 0, 0),
        "markers": b"\x07" * (68 * markers),
        "shaders": b"".join(struct.pack("<I12x", 150 + k) for k in range(shaders)),
        "geoms": struct.pack("<HH4x", 0, 4),
        "parts": b"".join(struct.pack("<hHIIII3f8x", s, 0x8001 if s == 2 else 0, 0, 0, 0, 0, 0.0, 0.0, 0.0) for s in (0, 1, 2, 3)),
        "vertices": b"",
        "indices": b"",
        "detail": struct.pack("<18xH", 3) * 2,
    }
    pos, offs = 96, []
    for k in ORDER + ("detail",):
        pos = (pos + 31) & ~31
        offs.append(pos)
        pos += len(sec[k])
    out = bytearray(mp_xfar.HEAD.pack(b"DCMD", nodes, markers, 1, 1, shaders, 1, 4, 2, 0, 0, 2.0, 2.0, *offs[:9], offs[9], 2, 0, 0, 0, 0))
    for k, o in zip(ORDER + ("detail",), offs):
        out += b"\0" * (o - len(out)) + sec[k]
    return bytes(out)


class XfarBlob(unittest.TestCase):
    def check_blob(self, src, blob, report):
        h = mp_xfar.HEAD.unpack_from(blob, 0)
        s = mp_xfar.HEAD.unpack_from(src, 0)
        self.assertEqual(h[0], b"DCMD")
        self.assertEqual(h[1:9], (s[1], s[2], 1, 1, s[5], 1, 1, 2))   # the source's nodes, markers, shaders; one region, permutation, geometry, part; version 2
        off = dict(zip(ORDER, h[13:22]))
        so = dict(zip(ORDER, s[13:22]))
        for k in ORDER:
            self.assertEqual(off[k] % 32, 0, k)
        for k, size in (("nodes", 44 * s[1]), ("markers", 68 * s[2]), ("shaders", 16 * s[5]), ("regions", 40)):
            self.assertEqual(blob[off[k]:off[k] + size], src[so[k]:so[k] + size], k)   # byte for byte: the level poses it with the cyborg's skin
        self.assertEqual(struct.unpack_from("<hh", blob, off["perms"] + 32), (0, 0))   # lod0 = lod1: draw_regions' far flag picks the same geometry
        self.assertEqual(struct.unpack_from("<HH", blob, off["geoms"]), (0, 1))
        shader, flags, v0, nv, i0, ni = struct.unpack_from("<hHIIII", blob, off["parts"])
        self.assertEqual((shader, flags & 0x8000, v0, i0), (2, 0, 0, 0))   # the armour shader (its change colour copies); not cinematic only
        self.assertEqual((nv, ni), (h[9], h[10]))
        self.assertEqual((report["triangles"], report["vertices"], report["positions"]), (84, 76, 64))   # Cortana's v3: 84 t / 64 positions
        idx = struct.unpack_from(f"<{ni}H", blob, off["indices"])
        self.assertLess(max(idx), nv)
        for k in range(nv):
            x, y, z, n0, n1, n2, pad, u, v, b0, b1, w = struct.unpack_from("<3f3bB2h2BH", blob, off["vertices"] + 24 * k)
            self.assertLess(max(b0, b1), s[1])
            self.assertEqual(w, 32767)   # rigid segments: weight 1
            self.assertGreater(n0 * n0 + n1 * n1 + n2 * n2, 100 * 100)
        dc = h[23]
        for k in range(dc):
            self.assertEqual(struct.unpack_from("<H", blob, h[22] + 20 * k + 18)[0] & 1, 0)   # no detail layer far away
        self.assertEqual(h[24:28], (0, 0, 0, 0))   # no reflection, no tier table
        self.assertEqual(report["bytes"], len(blob))

    def test_synthetic_cyborg(self):
        src = synthetic_cyborg()
        blob, report = mp_xfar.build_blob(src, *hand_cut())
        self.check_blob(src, blob, report)
        self.assertEqual(report["shader"], 2)

    def test_not_a_dcmd_stops(self):
        with self.assertRaises(SystemExit):
            mp_xfar.build_blob(b"DCMX" + bytes(92), *hand_cut())
        src = bytearray(synthetic_cyborg())
        struct.pack_into("<H", src, 18, 3)   # version 3
        with self.assertRaises(SystemExit):
            mp_xfar.build_blob(bytes(src), *hand_cut())

    def test_skin_row_missing_stops(self):
        obj, skin, pad = hand_cut()
        skin = {mp_xfar.PART_KEY: skin[mp_xfar.PART_KEY][1:]}
        with self.assertRaises(SystemExit):
            mp_xfar.build_blob(synthetic_cyborg(), obj, skin, pad)

    def test_baked_maps(self):
        done = 0
        for name in mp_maps.MP_MAPS:
            out = ROOT / "assets_build" / name
            if not (out / "models.pak").exists() or not (out / "models.json").exists():
                continue
            tags = [s["tag"] for s in json.loads((out / "models.json").read_text(encoding="utf-8")) if s.get("name") == mp_xfar.CYBORG]
            self.assertTrue(tags, name)
            src = mp_xfar.models_pak_blob((out / "models.pak").read_bytes(), tags[0])
            blob, report = mp_xfar.build_blob(src, *hand_cut())
            self.check_blob(src, blob, report)
            self.assertLess(len(blob), 5 * 1024, name)   # resident in a match: about 4.2 KB
            done += 1
        if not done:
            self.skipTest("no baked MP map (assets_build/<map>/models.pak)")


class XfarRows(unittest.TestCase):
    def test_add_rows_replaces_the_cyborg_row_only(self):
        src = synthetic_cyborg()
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "assets_build" / "bloodgulch"
            out.mkdir(parents=True)
            (out / "models.json").write_text(json.dumps([{"name": "scenery\\rocks\\boulder", "tag": 40}, {"name": mp_xfar.CYBORG, "tag": 151}]), encoding="utf-8")
            (out / "models.pak").write_bytes(b"DCMP" + struct.pack("<I", 1) + struct.pack("<III", 151, 20, len(src)) + src)
            (out / "models_x.pak").write_bytes(mp_xfar.write_tier_pak([(40, b"rock", 7), (151, b"old", 9)]))
            report = mp_xfar.add_rows("bloodgulch", root=tmp)
            rows = mp_xfar.read_tier_pak((out / "models_x.pak").read_bytes())
            self.assertEqual(sorted(r[0] for r in rows), [40, 151])
            rock = [r for r in rows if r[0] == 40][0]
            cyb = [r for r in rows if r[0] == 151][0]
            self.assertEqual((rock[1], rock[2]), (b"rock", 7))
            self.assertEqual(cyb[2], zlib.crc32(src))   # base crc = the models.pak blob's
            self.assertEqual(len(cyb[1]), report["bytes"])
            self.assertEqual(json.loads((out / "mp_xfar.json").read_text(encoding="utf-8"))["tag"], 151)
            again = mp_xfar.add_rows("bloodgulch", root=tmp)   # a later --only models: one row, the same bytes
            self.assertEqual(len(mp_xfar.read_tier_pak((out / "models_x.pak").read_bytes())), 2)
            self.assertEqual(again["bytes"], report["bytes"])

    def test_tier_pak_round_trip(self):
        rows = [(1, b"abc", 5), (2, b"", 0), (3, bytes(range(200)), 0xFFFFFFFF)]
        self.assertEqual([tuple(r) for r in mp_xfar.read_tier_pak(mp_xfar.write_tier_pak(rows))], rows)
        import convert_models
        self.assertEqual(mp_xfar.TIER_PAK_MAGIC, convert_models.TIER_PAK_MAGIC)


class XfarSteps(unittest.TestCase):
    @unittest.skipUnless("mp_xfar" in (ROOT / "tools/assets/mp_models.py").read_text(encoding="utf-8"), "PARKED 2026-11-03: mp_models.py runs no XFAR row (lod1 band, her pick)")
    def test_mp_maps_only_and_convert_models_is_untouched(self):
        for name in mp_maps.MP_MAPS:
            self.assertEqual(build_map.steps(name)["models"][0], "tools/assets/mp_models.py", name)
        for name in build_map.BUILDABLE:
            self.assertEqual(build_map.steps(name)["models"][0], "tools/assets/convert_models.py", name)
        import convert_models
        self.assertNotIn("mp_xfar", inspect.getsource(convert_models))   # a gallery input (GALLERY_SOURCES): byte-untouched
        import verify_build_inputs as vbi
        self.assertNotIn("tools/assets/mp_models.py", vbi.GALLERY_SOURCES)
        self.assertNotIn("tools/assets/mp_xfar.py", vbi.GALLERY_SOURCES)

    def test_data_files_lf(self):
        for p in mp_xfar.DATA.iterdir():
            self.assertNotIn(b"\r", p.read_bytes(), p.name)


if __name__ == "__main__":
    unittest.main()
