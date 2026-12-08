"""Ambient sound: the data exporter (tools/assets/ambient_bank.py) and the runtime (src/ambient.c, host tested with tests/ambient_test.c).
Synthetic fixtures for the unit tests; the census tests read the real assets_build/<map> output read-only and skip a map that is not built.
Run: python -m unittest tests.test_ambient"""
import importlib.util
import json
import math
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from fractions import Fraction
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools" / "audio"))


def load(name, folder="tools/assets"):
    spec = importlib.util.spec_from_file_location(name, ROOT / folder / f"{name}.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


ab = load("ambient_bank")
sa = load("sfx_areas")
halomap = load("halomap", "tools/audio")
MAPS = "a10 a30 a50 b30 b40 c10 c20 c40 d20 d40".split()


def trk(loop, gain, flags=0, fade_in=0, fade_out=0, mn=0.9, mx=5.0):
    return dict(loop=loop, flags=flags, fade_in_ms=fade_in, fade_out_ms=fade_out, gain=gain, min_dist=mn, max_dist=mx)


def det(tag, gain, lo, hi, longest=100, mn=0.9, mx=5.0):
    return dict(tag=tag, gain=gain, period_lo=lo, period_hi=hi, longest_ms=longest, min_dist=mn, max_dist=mx, flags=0)


def fixture_bank():
    """The bank tests/ambient_test.c expects. Clips: loops 0..5 = tags 101..106 (A B C D E F), detail tag 900."""
    loops = [dict(tag=101 + i, block=0, entry=i, rate=8000, flags=0) for i in range(6)]
    lsnds = [
        dict(tag=5000, flags=0, period_scale=1.0, max_dist=5.0, tracks=[trk(0, 0.5, 3, 1000, 1000), trk(1, 0.25, 2, 0, 500)],
             details=[det(900, 0.4, 1.0, 2.0)]),
        dict(tag=5001, flags=0, period_scale=1.0, max_dist=5.0, tracks=[trk(0, 0.8, 1, 1000, 1000), trk(2, 0.3)], details=[]),
        dict(tag=5002, flags=0, period_scale=1.0, max_dist=20.0, tracks=[trk(3, 1.0, 0, 0, 0, 1.0, 20.0)], details=[]),
        dict(tag=5003, flags=0, period_scale=1.0, max_dist=12.0, tracks=[trk(4, 0.8, 0, 0, 0, 2.0, 12.0)], details=[]),
        dict(tag=5004, flags=0, period_scale=1.0, max_dist=50.0, tracks=[trk(5, 0.6, 0, 0, 0, 1.0, 50.0)], details=[]),
        dict(tag=5005, flags=0, period_scale=1.0, max_dist=30.0, tracks=[], details=[det(900, 0.5, 0.5, 0.5, 100, 1.0, 30.0)]),
    ]
    bsp_a = dict(name="bspA", clusters=4, palette=[0, 1, -1],
                 ssce=[dict(pos=(10.0, 0.0, 0.0), lsnd=2), dict(pos=(30.0, 0.0, 0.0), lsnd=2), dict(pos=(5.0, 5.0, 0.0), lsnd=3),
                       dict(pos=(0.0, 10.0, 0.0), lsnd=4), dict(pos=(0.0, -20.0, 0.0), lsnd=5)],
                 blocks=[0, 1], pas=bytes([10, 127, 255, 0, 255, 50]))   # pairs (0,1) (0,2) (0,3) (1,2) (1,3) (2,3)
    bsp_b = dict(name="bspB", clusters=2, palette=[0], ssce=[], blocks=[0], pas=bytes([0]))
    return dict(blocks=["ambl0", "ambd0"], loops=loops, lsnds=lsnds, bsps=[bsp_a, bsp_b])


def write_fixture(base):
    """base/sfx/{sfx_index.bin, group paks, ambient.bin, ambient_trunc.bin, ambient_magic.bin, ambient_align.bin} through the real writers."""
    sfx = base / "sfx"
    sfx.mkdir(parents=True)
    play = sa.PlayGroup()
    play.add_block("ambl0", [dict(tag=101 + i, data=bytes([101 + i]) * 64, rate=8000, channels=1, samples=4000, loop=True) for i in range(6)], ["bspA"])
    play.add_block("ambd0", [dict(tag=900, data=bytes([900 & 255]) * 64, rate=8000, channels=1, samples=1000)], ["bspA"])
    areas = ["bspA", "bspB"]
    groups = {name: dict(entries=[]) for name in ["common", "script", *areas]}
    for name in groups:
        (sfx / f"sfx_{name}.bin").write_bytes(b"")
    groups["play"] = play.group()
    (sfx / "sfx_play.bin").write_bytes(play.pak)
    sa.write_index(sfx / "sfx_index.bin", groups, {a: dict(entries=[]) for a in areas}, areas, play.blocks)
    data = ab.pack_bank(fixture_bank())
    (sfx / "ambient.bin").write_bytes(data)
    (sfx / "ambient_trunc.bin").write_bytes(data[:150])
    (sfx / "ambient_magic.bin").write_bytes(b"XXXX" + data[4:])
    # the sound scenery section one byte off its 4 byte alignment (still inside the file): float rows would fault on the SH4
    ssce_off = struct.unpack_from("<I", data, 44 + 4 * 6)[0]
    misaligned = bytearray(data)
    struct.pack_into("<I", misaligned, 44 + 4 * 6, ssce_off + 1)
    (sfx / "ambient_align.bin").write_bytes(bytes(misaligned))


class RuntimeTests(unittest.TestCase):
    def test_ambient_on_the_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as d:
            tmp = Path(d)
            write_fixture(tmp / "fx")
            exe = tmp / "ambient_test.exe"
            subprocess.run([cc, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-Wno-format-truncation", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/ambient_test.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe), "fx"], capture_output=True, text=True, cwd=tmp)
            self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
            self.assertIn("ambient_test: ok", out.stdout)


class BankTests(unittest.TestCase):
    def test_round_trip(self):
        bank = fixture_bank()
        back = ab.read_bank(ab.pack_bank(bank))
        self.assertEqual(back["blocks"], bank["blocks"])
        self.assertEqual([l["tag"] for l in back["loops"]], [101 + i for i in range(6)])
        self.assertEqual([len(l["tracks"]) for l in back["lsnds"]], [2, 2, 1, 1, 1, 0])
        self.assertEqual(back["lsnds"][0]["details"][0]["tag"], 900)
        self.assertAlmostEqual(back["lsnds"][0]["tracks"][0]["gain"], 0.5)
        self.assertEqual(back["bsps"][0]["palette"], [0, 1, -1])
        self.assertEqual(back["bsps"][0]["pas"], bytes([10, 127, 255, 0, 255, 50]))
        self.assertEqual(back["bsps"][1]["blocks"], [0])
        self.assertEqual(back["bsps"][0]["ssce"][2]["lsnd"], 3)
        self.assertEqual(back["bsps"][0]["ssce"][2]["pos"], (5.0, 5.0, 0.0))

    def test_header_and_alignment(self):
        data = ab.pack_bank(fixture_bank())
        self.assertEqual(data[:4], b"DCAB")
        self.assertEqual(struct.unpack_from("<I", data, 4)[0], 1)
        offs = struct.unpack_from("<10I", data, 44)
        self.assertEqual(offs[0], ab.HEADER_BYTES)
        self.assertTrue(all(o % 4 == 0 for o in offs))
        self.assertEqual(offs, tuple(sorted(offs)))
        self.assertEqual(len(data) % 4, 0)

    def test_bad_input(self):
        bank = fixture_bank()
        bank["bsps"][0]["pas"] = b"\0" * 5   # 4 clusters need 6 bytes
        with self.assertRaises(ValueError):
            ab.pack_bank(bank)
        bank = fixture_bank()
        bank["blocks"][0] = "Bad Name"
        with self.assertRaises(ValueError):
            ab.pack_bank(bank)
        with self.assertRaises(ValueError):
            ab.read_bank(b"XXXX" + b"\0" * 100)


class PasTests(unittest.TestCase):
    def test_layout_matches_opence(self):
        # OpenCE structure_bsp_definitions.c :210-268: strict upper triangle in row order, n(n-1)/2 bytes
        n = 9
        pas = bytes(range(3, 3 + n * (n - 1) // 2))
        self.assertEqual(ab.pas_size(n), len(pas))
        i = 0
        for r in range(n):
            for c in range(r + 1, n):
                self.assertEqual(ab.pas_distance(pas, n, r, c), pas[i])
                self.assertEqual(ab.pas_distance(pas, n, c, r), pas[i])
                i += 1
        self.assertEqual(ab.pas_distance(pas, n, 4, 4), 0)

    def test_audible(self):
        # game_sound.c :1054-1086: (value & 0x7F) x 256/127 below 256, bit 7 is masked off
        for enc in range(256):
            self.assertEqual(ab.pas_audible(enc), Fraction((enc & 0x7F) * 256, 127) < 256)   # exact arithmetic, no float rounding at 127
        self.assertTrue(ab.pas_audible(126))
        self.assertFalse(ab.pas_audible(127))
        self.assertFalse(ab.pas_audible(255))


class SampleTests(unittest.TestCase):
    def test_pick_version(self):
        vs = [dict(seconds=s, n=i) for i, s in enumerate([3.0, 7.5, 9.0, 12.0])]
        self.assertEqual(ab.pick_version(vs)["n"], 1)                      # longest up to 8 s
        self.assertEqual(ab.pick_version(vs[2:])["n"], 2)                  # all too long: the shortest
        self.assertIsNone(ab.pick_version([]))
        self.assertIsNone(ab.pick_version([dict(seconds=0)]))

    def test_rate_fits_the_aica_loop_counter(self):
        self.assertEqual(ab.loop_rate(2.0), 11025)
        for s in (3.0, 5.2, 6.5, 7.9, 8.0):
            r = ab.loop_rate(s)
            self.assertTrue(ab.MIN_RATE <= r <= ab.MAX_RATE)
            self.assertLessEqual(s * r, ab.LOOP_MAX + 1)
        self.assertEqual(ab.loop_rate(30.0), ab.MIN_RATE)                    # longer: cut to LOOP_MAX by make_loop

    def test_make_loop_is_a_seamless_loop(self):
        rate = 8000
        t = np.arange(40000) / rate
        # a noise like signal whose tail does not match its head: a plain wrap would jump
        rng = np.random.default_rng(3)
        x = (np.cumsum(rng.normal(0, 80, len(t))) + 6000 * np.sin(2 * math.pi * 3 * t)).clip(-30000, 30000).astype(np.int16)
        loop, n = ab.make_loop(x, rate)
        self.assertEqual(len(loop), n)
        self.assertEqual(n % 8, 0)
        self.assertLessEqual(n, ab.LOOP_MAX)
        xf = int(ab.XFADE_SECONDS * rate)
        self.assertEqual(n, (len(x) - xf) & ~7)
        step = np.abs(np.diff(loop.astype(float)))
        wrap = abs(float(loop[0]) - float(loop[-1]))
        self.assertLess(wrap, 6 * step.mean() + 400)                           # the wrap is a normal step, not a jump
        self.assertGreater(abs(float(x[0]) - float(x[n - 1])), 0)
        # the middle of the loop is the source untouched
        self.assertTrue(np.array_equal(loop[xf:n], x[xf:n]))

    def test_make_loop_cuts_a_long_sound(self):
        x = (np.random.default_rng(1).normal(0, 3000, 200000)).astype(np.int16)
        loop, n = ab.make_loop(x, 7350)
        self.assertEqual(n, ab.LOOP_MAX & ~7)
        with self.assertRaises(ValueError):
            ab.make_loop(np.zeros(50, np.int16), 8000)

    def test_detail_perms(self):
        rows = [dict(size=1000 * (i + 1), samples=2000, channels=1) for i in range(20)]
        rows.append(dict(size=500, samples=70000, channels=1))   # too long to play
        rows.append(dict(size=500, samples=900, channels=2))     # stereo
        chosen = ab.pick_detail_perms(rows)
        self.assertLessEqual(len(chosen), ab.DETAIL_MAX_PERMS)
        self.assertLessEqual(sum(r["size"] for r in chosen), ab.DETAIL_CAP_BYTES)
        self.assertTrue(all(r["channels"] == 1 and r["samples"] <= 65534 for r in chosen))
        self.assertEqual(ab.pick_detail_perms([dict(size=100, samples=70000, channels=1)]), [])


class BedTwinTests(unittest.TestCase):
    OWN = [(0.0, 0.0, 0.0), (10.0, 0.0, 0.0)]

    def test_twin_rows_to_this_maps_tags(self):
        palette, rows = ab.twin_cluster_beds("x", self.OWN, [(0.5, 0.0, 0.0), (10.0, 0.9, 0.0)], [1, -1], [None, "bed"], {"bed": 77})
        self.assertEqual(palette, [None, 77])
        self.assertEqual(rows, [1, -1])

    def test_cluster_count_mismatch_fails(self):
        with self.assertRaises(ValueError):
            ab.twin_cluster_beds("x", self.OWN, self.OWN[:1], [0], ["bed"], {"bed": 77})

    def test_far_centre_fails(self):
        with self.assertRaises(ValueError):
            ab.twin_cluster_beds("x", self.OWN, [(0.0, 0.0, 0.0), (10.0, 0.0, ab.TWIN_CENTRE_TOLERANCE + 0.5)], [0, 0], ["bed"], {"bed": 77})

    def test_tag_missing_from_map_fails(self):
        with self.assertRaises(ValueError):
            ab.twin_cluster_beds("x", self.OWN, self.OWN, [0, 0], ["bed"], {})


class BlockTests(unittest.TestCase):
    def test_group_by_bsp_set(self):
        groups = ab.group_by_bsps({7: {"b", "a"}, 3: {"a", "b"}, 9: {"c"}, 1: {"a"}})
        self.assertEqual(groups, [(("a",), [1]), (("a", "b"), [3, 7]), (("c",), [9])])

    def test_merge_keeps_other_exporters_blocks(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "play_blocks.json"
            path.write_text(json.dumps({"blocks": [{"name": "footsteps", "bsps": None, "entries": []},
                                                    {"name": "ambl0", "bsps": ["old"], "entries": []}], "other": 1}))
            data = ab.merge_play_blocks(path, [{"name": "ambl0", "bsps": ["a"], "entries": []}, {"name": "ambd0", "bsps": ["a"], "entries": []}])
            self.assertEqual([b["name"] for b in data["blocks"]], ["footsteps", "ambl0", "ambd0"])
            self.assertEqual(data["other"], 1)
            self.assertEqual(json.loads(path.read_text())["blocks"][1]["bsps"], ["a"])
            ab.merge_play_blocks(path, [])   # a map without ambient sound drops its own blocks only
            self.assertEqual([b["name"] for b in json.loads(path.read_text())["blocks"]], ["footsteps"])
            fresh = Path(d) / "sub" / "play_blocks.json"
            ab.merge_play_blocks(fresh, [{"name": "ambl0", "bsps": None, "entries": []}])
            self.assertTrue(fresh.exists())

    def test_blocks_through_the_sfx_builder(self):
        """The blocks the exporter emits are what sfx_areas.py accepts: loop entries, per BSP lists, a tag in one block."""
        play = sa.PlayGroup()
        play.add_block("ambl0", [dict(tag=1, data=b"\1" * 64, rate=8000, channels=1, samples=4000, loop=True)], ["a", "b"])
        play.add_block("ambd0", [dict(tag=9, data=b"\2" * 64, rate=8000, channels=1, samples=900), dict(tag=9, data=b"\3" * 64, rate=8000, channels=1, samples=900)], ["a"])
        self.assertEqual([b["loop"] for b in play.blocks], [True, False])
        with self.assertRaises(ValueError):   # a loop longer than the AICA counter is refused
            sa.PlayGroup().add_block("ambl1", [dict(tag=2, data=b"\1" * 64, rate=8000, channels=1, samples=70000, loop=True)])


class WiringTests(unittest.TestCase):
    def test_build_steps_run_ambient_before_sfx(self):
        bm = load("build_map")
        order = list(bm.steps("a30"))
        self.assertLess(order.index("audio"), order.index("ambient"))
        self.assertLess(order.index("bsp"), order.index("ambient"))
        self.assertLess(order.index("ambient"), order.index("sfx"))
        self.assertEqual(bm.steps("a30")["ambient"][-2:], ["--map", "a30"])
        text = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        text = text[text.index("A10_STEPS = {"):text.index("A10_GROUPS = {")]
        self.assertIn('"ambient": ["tools/assets/ambient_bank.py"]', text)
        self.assertLess(text.index('"ambient":'), text.index('"sfx": ["tools/assets/sfx_areas.py"]'))

    def test_staging_takes_the_bank_but_no_json(self):
        bm = load("build_map")
        self.assertTrue(bm.disc_file(Path("x/sfx/ambient.bin")))
        self.assertFalse(bm.disc_file(Path("x/sfx/play_blocks.json")))
        self.assertFalse(bm.disc_file(Path("x/ambient/ambient_report.json")))

    def test_version_chain_follows_next_permutation(self):
        rng = {"perms": [dict(next=2), dict(next=-1), dict(next=3), dict(next=-1), dict(next=2)]}
        self.assertEqual([p for p in halomap.version_chain(rng, 0)], [rng["perms"][0], rng["perms"][2], rng["perms"][3]])
        self.assertEqual(len(halomap.version_chain(rng, 1)), 1)
        loop = {"perms": [dict(next=1), dict(next=0)]}   # a cycle stops at the first repeat
        self.assertEqual(len(halomap.version_chain(loop, 0)), 2)


class CensusTests(unittest.TestCase):
    """The real ambient data of every built map: PAS sizes, voice counts, loop limits, budget."""

    def built(self, name):
        base = ROOT / "assets_build" / name
        if not (base / "sfx" / "ambient.bin").exists() or not (base / "sfx" / "play_blocks.json").exists():
            self.skipTest(f"{name}: ambient not built")
        return base

    def test_every_map(self):
        checked = 0
        for name in MAPS:
            base = ROOT / "assets_build" / name
            if not (base / "sfx" / "ambient.bin").exists() or not (base / "sfx" / "play_blocks.json").exists():
                continue
            checked += 1
            with self.subTest(map=name):
                bank = ab.read_bank((base / "sfx" / "ambient.bin").read_bytes())
                blocks = {b["name"]: b for b in json.loads((base / "sfx" / "play_blocks.json").read_text())["blocks"]}
                for b in bank["blocks"]:
                    self.assertIn(b, blocks)
                    self.assertTrue(ab.OWN_BLOCK.match(b))
                for l in bank["loops"]:
                    self.assertTrue(blocks[bank["blocks"][l["block"]]]["entries"][l["entry"]]["loop"])
                    e = blocks[bank["blocks"][l["block"]]]["entries"][l["entry"]]
                    self.assertEqual(e["channels"], 1)
                    self.assertLessEqual(e["samples"], 65534)
                    self.assertEqual(e["samples"] % 8, 0)
                    self.assertTrue(ab.MIN_RATE <= e["rate"] <= ab.MAX_RATE)
                    self.assertEqual(e["rate"], l["rate"])
                    self.assertEqual(e["offset"] % 32, 0)
                self.assertGreater(len(bank["bsps"]), 0)
                for bsp in bank["bsps"]:
                    n = bsp["clusters"]
                    self.assertEqual(len(bsp["pas"]), ab.pas_size(n), bsp["name"])      # n(n-1)/2
                    # at most 4 bed voices: the loops of any two palette entries together (a cross fade)
                    pal = sorted({p for p in bsp["palette"] if p >= 0})
                    sets = [{t["loop"] for t in bank["lsnds"][p]["tracks"] if t["loop"] >= 0} for p in pal]
                    for a in sets:
                        for b in sets:
                            self.assertLessEqual(len(a | b), 4, bsp["name"])
                    for s in bsp["ssce"]:
                        self.assertLess(s["lsnd"], len(bank["lsnds"]))
                    resident = sum(e["size"] for k in bsp["blocks"] for e in blocks[bank["blocks"][k]]["entries"])
                    self.assertLess(resident, 400 * 1024, bsp["name"])                   # the sfx pool is 1728 KB, weapons take up to 471
                for lsnd in bank["lsnds"]:
                    for t in lsnd["tracks"]:
                        self.assertGreaterEqual(t["min_dist"], 0)
                        self.assertGreater(t["max_dist"], t["min_dist"])
        if not checked:
            self.skipTest("no map has ambient data built")

    def test_a30_has_two_bsps(self):
        base = self.built("a30")
        bank = ab.read_bank((base / "sfx" / "ambient.bin").read_bytes())
        self.assertEqual([b["name"] for b in bank["bsps"]], ["a30_a", "a30_b"])
        self.assertEqual(len(bank["bsps"][0]["palette"]), 14)



class ScenerySoundEmitters(unittest.TestCase):
    """FEATURE_GAPS "Looping sfx" G1 (dc-halo-vehicles, 2026-10-30): scenery with an lsnd ATTACHMENT (fire, steam, sparks, heavysmoke, the covenant shield generators and uplinks) is a sound
    emitter like a sound scenery. Source rules for the census; the planned effect on the built maps (`ambient_bank.py --plan`): ssce placements a50 16 -> 18, b30 22 -> 29, b40 21 -> 37,
    c10 47 -> 86, c20 250 -> 320, c40 19 -> 54, d20 51 -> 252, d40 74 -> 202, a30 unchanged. Bake: the ambient step of every map; watch the sfx budget gate."""

    def test_the_census_reads_the_scenery_palette(self):
        src = (Path(__file__).resolve().parents[1] / "tools" / "assets" / "ambient_bank.py").read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))
        self.assertIn('for e in scn["scenery palette"]:', src)
        self.assertIn('for p in scn["scenery"]:', src)
        self.assertIn('if p["not placed"] & 1 or not 0 <= k < len(scenery_palette) or not scenery_palette[k]:', src)

class SharedLoopTag(unittest.TestCase):
    """c40 wave-2 rebake: tag 717 was in the ambient block ambl9 AND the vehicle loop block vehl2 (add_block: a tag lives in one block)."""

    def entry(self, tag):
        return dict(tag=tag, data=b"\0" * 32, rate=22050, channels=1, samples=100, loop=True)

    def test_a_tag_in_two_blocks_goes_to_the_first_with_both_areas(self):
        import sfx_areas as sa
        play = sa.PlayGroup()
        play.add_block("ambl9", [self.entry(717)], ["c40_b3", "c40_b5"])
        left = sa.share_tags(play, "vehl2", [self.entry(5), self.entry(717)], ["c40_a", "c40_b"])
        self.assertEqual([e["tag"] for e in left], [5])
        self.assertEqual(play.blocks[0]["bsps"], ["c40_a", "c40_b", "c40_b3", "c40_b5"])
        play.add_block("vehl2", left, ["c40_a", "c40_b"])   # no longer raises
        play2 = sa.PlayGroup()
        play2.add_block("everywhere", [self.entry(7)], None)
        self.assertEqual(sa.share_tags(play2, "x", [self.entry(7)], ["a"]), [])
        self.assertIsNone(play2.blocks[0]["bsps"])

    @unittest.skipUnless((ROOT / "assets_build/c40/sfx/play_blocks_vehsfx.json").exists(), "c40 sfx not built")
    def test_the_real_c40_plan_loads(self):
        import sfx_areas as sa
        base = ROOT / "assets_build/c40"
        play = sa.PlayGroup()
        seen = set()
        for f in sa.play_side_files(base / "sfx", "play_blocks"):
            for b in json.loads(f.read_text(encoding="utf-8")).get("blocks", []):
                kept = sa.share_tags(play, b["name"], [dict(self.entry(e["tag"]), loop=e.get("loop", False)) for e in b["entries"]], b.get("bsps"))
                seen |= {e["tag"] for e in kept}
                if kept:
                    play.add_block(b["name"], kept, b.get("bsps"))
        self.assertIn(717, play.tags)
        self.assertEqual(sum(1 for e in play.entries if e["tag"] == 717), 1)


if __name__ == "__main__":
    unittest.main()
