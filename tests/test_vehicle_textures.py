"""Vehicle textures (docs/archive/feature/VEHICLES.md "Textures"): the --vehicle-lod path of convert_bitmaps.py.

Synthetic tests need nothing built.  The a30 tests read the built assets_build/a30/bitmaps.pak and bitmaps.json (skipped when absent; rebuild
with `python tools/assets/build_map.py --map a30 --only bitmaps,vehicles`).  The a10 regeneration test runs only with
A10_BITMAPS_GOLDEN=<dir holding a10's bitmaps.pak> (skipped, never passed, when unset): it converts a10 bitmaps without the flag into a scratch
root and compares by SHA-256.  Nothing here writes outside a temporary directory."""
import hashlib
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
A30 = ROOT / "assets_build" / "a30"
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import build_map as bm  # noqa: E402
import convert_bitmaps as cbm  # noqa: E402

LUMA = np.array([0.299, 0.587, 0.114])


def pak_entries(path):
    data = Path(path).read_bytes()
    count = struct.unpack_from("<I", data, 4)[0]
    out = {}
    for i in range(count):
        tag, off, size, ow, oh, side, fmt, flags, mips, bi, height = struct.unpack_from("<IIIHHHBBBBH", data, 8 + 32 * i)
        out[(tag, bi)] = dict(blob=data[off:off + size], side=side, fmt=fmt, flags=flags, mips=mips, height=height, size=size)
    return out


def decode_level0(e):
    """The base level of a pak entry as float RGB 0..1 (VQ or raw twiddled; smallest mip first, so the base level is last)."""
    side, blob = e["side"], e["blob"]
    if e["flags"] & cbm.F_VQ:
        book = np.frombuffer(blob[:2048], "<u2").reshape(256, 4)
        n = side // 2
        pos = 2048 + sum(max(1, (side >> k) // 2) ** 2 for k in range(1, e["mips"]))   # the smaller levels come first
        tw = np.frombuffer(blob[pos:pos + n * n], np.uint8)
        t, lin = cbm.twiddle_order(n, n)
        idx = np.empty(n * n, np.uint8)
        idx[lin] = tw[t]
        blk = book[idx.reshape(n, n)]
        px = np.zeros((side, side), np.uint16)
        px[0::2, 0::2], px[1::2, 0::2], px[0::2, 1::2], px[1::2, 1::2] = blk[..., 0], blk[..., 1], blk[..., 2], blk[..., 3]
    else:
        count = side * side
        raw = np.frombuffer(blob[len(blob) - 2 * count:], "<u2")
        t, lin = cbm.twiddle_order(side, side)
        px = np.empty(count, np.uint16)
        px[lin] = raw[t]
        px = px.reshape(side, side)
    if e["fmt"] != cbm.FMT_565:
        raise ValueError("test decoder reads RGB565 only")
    return np.stack([((px >> 11) & 31) / 31.0, ((px >> 5) & 63) / 63.0, (px & 31) / 31.0], -1)


def soso(red=0.5, green=0.0, emitted=(0.0, 0.0, 0.0), cube=True):
    mp = SimpleNamespace(tag=SimpleNamespace(node={"bitmap data": ["mp"]}))
    node = {"multipurpose map": mp, "perpendicular tint color": (0.5, 0.5, 0.5), "perpendicular brightness": 1.0,
            "parallel tint color": (1.0, 1.0, 1.0), "parallel brightness": 1.0, "color of emitted light": emitted,
            "reflection cube map": SimpleNamespace(tag=SimpleNamespace(node={"bitmap data": ["cube"]})) if cube else None}
    return node, red, green


def fake_decode(red, green, cube_rgb=(0.8, 0.8, 0.8)):
    def decode(_m, bd):
        if bd == "mp":
            return Image.fromarray(np.full((4, 4, 4), (int(red * 255), int(green * 255), 0, 255), np.uint8), "RGBA")
        return Image.fromarray(np.full((4, 4, 4), (*[int(c * 255) for c in cube_rgb], 255), np.uint8), "RGBA")
    return decode


def solid(rgb, alpha=255, size=8):
    return Image.fromarray(np.full((size, size, 4), (*rgb, alpha), np.uint8), "RGBA")


class BakeTests(unittest.TestCase):
    def bake(self, img, node_red_green, **kw):
        node, red, green = node_red_green
        with patch.object(cbm, "decode", fake_decode(red, green, **kw)):
            return cbm.vehicle_bake(None, img, node)

    def test_reflection_is_the_cube_times_the_mean_of_the_two_fresnel_tints_times_the_red_mask(self):
        # cube 0.8 x mean(0.5, 1.0) = 0.6 x red 0.5 = +0.3 on a base of 0.4: 0.7, above the luma floor so no gain
        out, before, after = self.bake(solid((102, 102, 102)), soso(red=0.5))
        self.assertAlmostEqual(before, 0.4, places=2)
        self.assertAlmostEqual(after, 0.7, delta=0.02)
        self.assertTrue(np.allclose(np.asarray(out)[..., 0], np.asarray(out)[..., 2]))

    def test_self_illumination_adds_green_mask_times_emitted_colour(self):
        out, _, after = self.bake(solid((100, 100, 100)), soso(red=0.0, green=1.0, emitted=(0.2, 0.0, 0.0)), cube_rgb=(0.0, 0.0, 0.0))
        px = np.asarray(out)[0, 0]
        self.assertGreater(int(px[0]), int(px[1]) + 40)

    def test_a_dark_base_is_lifted_to_the_floor_by_at_most_the_gain_cap(self):
        out, before, after = self.bake(solid((10, 10, 10)), soso(red=0.0), cube_rgb=(0.0, 0.0, 0.0))
        self.assertLess(before, 0.05)
        self.assertAlmostEqual(after, before * cbm.VEHICLE_GAIN_MAX, delta=0.005)   # capped: 0.039 x 2 is still under the floor
        out, before, after = self.bake(solid((60, 60, 60)), soso(red=0.0), cube_rgb=(0.0, 0.0, 0.0))
        self.assertAlmostEqual(after, cbm.VEHICLE_LUMA_FLOOR, delta=0.01)

    def test_a_bright_base_and_the_alpha_channel_are_untouched(self):
        img = solid((200, 200, 200), alpha=255)
        out, before, after = self.bake(img, soso(red=0.0), cube_rgb=(0.0, 0.0, 0.0))
        self.assertTrue(np.array_equal(np.asarray(out), np.asarray(img)))
        px = np.asarray(solid((20, 20, 20), alpha=77).copy())
        out, _, _ = self.bake(Image.fromarray(px, "RGBA"), soso(red=0.0), cube_rgb=(0.0, 0.0, 0.0))
        self.assertTrue((np.asarray(out)[..., 3] == 77).all())

    def test_estimate_bytes_is_what_the_converter_writes(self):
        for side in (64, 128, 256):
            img = Image.fromarray(np.random.default_rng(side).integers(0, 255, (side, side, 4), dtype=np.uint8), "RGBA")
            px = [cbm.pack_pixels(np.asarray(l), cbm.FMT_565) for l in cbm.mip_chain(img, side)]
            self.assertEqual(len(cbm.vq_encode(px, cbm.FMT_565)), cbm.estimate_bytes(side), side)
        self.assertEqual(cbm.estimate_bytes(16), len(cbm.raw_encode([cbm.pack_pixels(np.asarray(l), cbm.FMT_565) for l in
                                                                      cbm.mip_chain(solid((1, 2, 3), size=16), 16)])))

    def test_a30_pod_pair_is_net_zero_vram(self):
        """F-A30-POD-TEX: lifepod_crashed 128 -> 256 (+16,384 B) is paid for by lifepod_burn 256 -> 128 (-16,384 B)."""
        crashed = "scenery\\vehicles\\lifepod_crashed\\bitmaps\\lifepod_crashed"
        burn = "vehicles\\lifepod_entry\\bitmaps\\lifepod_burn"
        self.assertIn(crashed, cbm.HIRES_BITMAPS)
        self.assertEqual(cbm.VEHICLE_SIDE_CAP, {burn: 128})
        grow = cbm.estimate_bytes(256) - cbm.estimate_bytes(128)
        self.assertEqual(grow, 16384)
        self.assertEqual(cbm.estimate_bytes(256), 23894)
        self.assertEqual(cbm.estimate_bytes(128), 7510)

    def test_library_holo_ring_256_on_b40_and_c40_only(self):
        """#108: the hologram ring's face 128 -> 256 on b40 / c40 (+16,384 B each), no other map."""
        ring = "scenery\\halo\\bitmaps\\halo inner ring"
        self.assertEqual({m for m, s in cbm.HIRES_BY_MAP.items() if ring in s}, {"b40", "c40"})
        self.assertNotIn(ring, cbm.HIRES_BITMAPS)
        bm_, bd = {"usage": "default", "type": "2d textures"}, {"format": "a8r8g8b8", "type": "2d texture"}
        for map_id, side in (("b40", 256), ("c40", 256), ("a10", 128), ("d40", 128)):
            with patch.object(cbm, "MAP_ID", map_id):
                self.assertEqual(cbm.choose(bm_, bd, ring)[1], side, map_id)
        self.assertEqual(cbm.estimate_bytes(256) - cbm.estimate_bytes(128), 16384)

    def test_spark_chrome_kept_in_every_map_he_is_in(self):
        """#108: Guilty Spark's cube map stays in the maps that have him (c10, c20, c40, d40), c40's insertion included."""
        self.assertEqual(cbm.ENV_MAP_KEEPS["characters\\monitor\\bitmaps\\cube map monitor"], ("c10", "c20", "c40", "d40"))

    def test_budgets_are_far_under_the_per_bsp_vram_limit(self):
        self.assertLess(sum(cbm.VEHICLE_TEXTURE_BUDGET.values()), 768 * 1024)   # export_vehicles.py LIMIT_VRAM_PER_BSP is 1 MB; the lazy reserve is 768 KB
        self.assertLessEqual(cbm.VEHICLE_TEXTURE_BUDGET["vehicles\\warthog\\warthog"], 256 * 1024)   # the one placed vehicle: 512 px hull


class FlagTests(unittest.TestCase):
    def test_only_a_map_with_vehicles_passes_the_flag(self):
        self.assertIn("--vehicle-lod", bm.steps("a30")["bitmaps"])
        self.assertNotIn("--vehicle-lod", bm.steps("a10")["bitmaps"])


@unittest.skipUnless((A30 / "bitmaps.pak").exists() and (A30 / "bitmaps.json").exists(), "a30 not built")
class A30Textures(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.info = {i["tag"]: i for i in json.loads((A30 / "bitmaps.json").read_text()) if "data" in i}
        cls.by_name = {i["name"]: i for i in cls.info.values()}
        cls.pak = pak_entries(A30 / "bitmaps.pak")

    def hull(self):
        return self.by_name["vehicles\\warthog\\bitmaps\\warthog"]

    def test_warthog_hull_is_512_px_vq_rgb565_mipmapped(self):
        d = self.hull()["data"][0]
        self.assertEqual((d["side"], d["fmt"], d["mips"], d["cat"]), (512, cbm.FMT_565, 10, "default"))
        self.assertTrue(d["flags"] & cbm.F_VQ and d["flags"] & cbm.F_TWIDDLE and d["flags"] & cbm.F_MIPS)
        self.assertEqual(d["bytes"], cbm.estimate_bytes(512))

    def test_warthog_hull_is_not_near_black(self):
        """The Xbox base map averages luma 0.157 (the report said 'nearly black' next to the Dreamcast's 0.45..1.0 vertex light); the baked
        reflection and the floor bring the decoded Dreamcast texture to 0.25..0.45."""
        e = self.pak[(self.hull()["tag"], 0)]
        luma = float((decode_level0(e) @ LUMA).mean())
        self.assertGreater(luma, 0.25)
        self.assertLess(luma, 0.45)
        self.assertGreater(float(np.percentile(decode_level0(e) @ LUMA, 90)), 0.35)   # some real highlights, not a flat grey

    def test_every_baked_vehicle_base_map_reaches_the_floor_without_blowing_out(self):
        rows = [(n, i["data"][0]) for n, i in self.by_name.items() if n.startswith("vehicles\\") and "luma_after" in i["data"][0]]
        self.assertGreaterEqual(len(rows), 12)
        for name, d in rows:
            self.assertGreaterEqual(d["luma_after"], min(cbm.VEHICLE_LUMA_FLOOR - 0.01, d["luma_before"] * cbm.VEHICLE_GAIN_MAX - 0.01), name)
            self.assertLess(d["luma_after"], 0.6, name)

    def test_vehicle_texture_budgets_hold(self):
        budget = json.loads((A30 / "vehicles.json").read_text())["report"]["budget"]
        self.assertGreaterEqual(len(budget["per_type"]), 5)
        for t in budget["per_type"]:
            if t["path"] in cbm.VEHICLE_TEXTURE_BUDGET:   # export_vehicles.py counts the eligible detail maps too (shared with the Chief), so a little over
                self.assertLessEqual(t["bitmap_bytes"], cbm.VEHICLE_TEXTURE_BUDGET[t["path"]] + 32 * 1024, t["path"])
        for bsp, used in budget["vram_per_bsp"].items():
            self.assertLess(used, 512 * 1024, bsp)   # well under the 1 MB gate and the 768 KB CARD_VRAM_RESERVE the lazy textures share
        self.assertEqual(budget["failed"], [])

    def test_only_the_vehicle_hull_maps_changed_side(self):
        """The a30 size policy: a 'default' texture above 128 px is a vehicle's, the Chief's first-person hands (KEEP_ORIGINAL), the exact HIRES lists, or a levels WORLD base map (up to
        WORLD_TEXTURE_LIMIT, 256: WORLD_LOOK item 1). Nothing else, and nothing above its limit; detail maps (by tag usage or by use in a shader's detail slot) stay 128."""
        big = [n for n, i in self.by_name.items() if i["data"][0].get("cat") == "default" and i["data"][0].get("side", 0) > 128]
        self.assertTrue(big)
        for n in big:
            side = self.by_name[n]["data"][0]["side"]
            special = n.startswith("vehicles\\") or n in cbm.KEEP_ORIGINAL or n in cbm.HIRES_BITMAPS or n.lower() in cbm.HIRES512_BITMAPS
            world = n.lower().startswith("levels\\") and side <= cbm.WORLD_TEXTURE_LIMIT
            self.assertTrue(special or world, n)
            if n in cbm.HIRES_BITMAPS:
                self.assertLessEqual(side, cbm.HIRES_TEXTURE_LIMIT, n)
        for n, i in self.by_name.items():
            if i["data"][0].get("cat") == "detail":
                self.assertLessEqual(i["data"][0]["side"], 128, n)
        self.assertEqual(self.by_name[chr(92).join(("levels", "a30", "bitmaps", "detail ground"))]["data"][0]["side"], 128)   # usage default, used as a micro detail map (convert_bitmaps.DETAIL_SLOT)


@unittest.skipUnless(os.environ.get("A10_BITMAPS_GOLDEN"), "A10_BITMAPS_GOLDEN is not set")
class A10BitmapsUnchanged(unittest.TestCase):
    def test_regenerated_a10_bitmaps_pak_matches_the_golden(self):
        golden = Path(os.environ["A10_BITMAPS_GOLDEN"]) / "bitmaps.pak"
        if not (ROOT / "config" / "config.local").exists():
            self.skipTest("config.local is missing")
        runner = (
            "import os, sys\nfrom pathlib import Path\nrepo = Path(sys.argv[1]); scratch = Path(sys.argv[2])\n"
            "sys.path.insert(0, str(repo / 'tools' / 'assets'))\ncfg = {}\n"
            "for line in (repo / 'config' / 'config.local').read_text().splitlines():\n"
            "    if '=' in line and not line.startswith('#'):\n        k, v = line.split('=', 1); cfg[k.strip()] = v.strip()\n"
            "os.environ['HALO_XISO'] = cfg['HALO_XISO']\nimport halotags as ht\nht.ROOT = scratch\n"
            "import convert_bitmaps as c\nc.main(['--map', 'a10'])\n")
        with tempfile.TemporaryDirectory() as tmp:
            script = Path(tmp) / "run.py"
            script.write_text(runner, encoding="utf-8")
            subprocess.run([sys.executable, str(script), str(ROOT), str(Path(tmp) / "root")], check=True, capture_output=True)
            got = (Path(tmp) / "root" / "assets_build" / "a10" / "bitmaps.pak").read_bytes()
        self.assertEqual(hashlib.sha256(got).hexdigest(), hashlib.sha256(golden.read_bytes()).hexdigest())


if __name__ == "__main__":
    unittest.main()
