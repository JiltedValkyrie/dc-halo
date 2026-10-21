"""Vehicle sound (vehicles spec F7): the baker (tools/assets/vehicle_audio.py) and the runtime (src/vehsound.c, host tested with tests/vehsound_test.c).
Synthetic fixtures for the unit tests; the bake tests read the real assets_build/a30 output read-only and skip a map that is not built.
Run: python -m unittest tests.test_vehicle_audio"""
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
sys.path.insert(0, str(ROOT / "tools" / "audio"))


def load(name, folder="tools/assets"):
    spec = importlib.util.spec_from_file_location(name, ROOT / folder / f"{name}.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


va = load("vehicle_audio")
sa = load("sfx_areas")
A30 = ROOT / "assets_build" / "a30"


def fn(**k):
    return dict(flags=0, wave=0, transition=0, bounds=0, scale_by=0, add=0, scale_result=0, turn_off=-1, lower=0.0, upper=1.0, scale=0.0) | k


def att(**k):
    return dict(lsnd=5000, loop=0, marker=-1, function=-1, track_flags=3, gain=1.0, zero_gain=1.0, one_gain=1.0, natural_pitch=1.0, zero_pitch=1.0,
                one_pitch=1.0, min_dist=1.0, max_dist=100.0, fade_in=0.0, fade_out=0.0, max_bend=0.0) | k


def fixture_model(marker=-1):
    """The bank tests/vehsound_test.c expects: loops 0..3 = tags 301 302 303 305 in block vehl0 (clips A B C E), loop 4 = tag 304 in vehl1 (clip D)."""
    loops = [dict(block=0, entry=i, rate=8000) for i in range(4)] + [dict(block=1, entry=0, rate=8000)]
    fns = [fn(scale_by=1), fn(wave=1, scale_by=2), fn(flags=4, scale_by=3, turn_off=0), fn(flags=2, scale_by=4, bounds=2, upper=0.18),                 # jeep
           fn(flags=4, scale_by=1), fn(flags=4, scale_by=2), fn(flags=4, scale_by=3),                                                             # plane
           fn(scale_by=1), fn(wave=1, scale_by=2), fn(bounds=1, lower=0.1, upper=0.3, scale_by=3, turn_off=0), fn(flags=4, scale_by=4, turn_off=0)]   # fighter
    atts = [att(loop=0, marker=marker, function=2, gain=0.6, natural_pitch=1.25, one_pitch=2.0, min_dist=3.0, max_dist=15.0, fade_in=1.0, fade_out=1.0),
            att(loop=1, function=2, gain=0.75, natural_pitch=1.2, one_pitch=1.8, min_dist=15.0, max_dist=75.0, fade_in=2.0, fade_out=2.0),
            att(loop=2, function=0, gain=0.6, zero_gain=0.01, natural_pitch=1.0, min_dist=3.0, max_dist=30.0, fade_in=2.0, fade_out=2.0),
            att(loop=3, function=1, gain=0.25, zero_gain=0.01, natural_pitch=1.6, one_pitch=1.25, min_dist=3.0, max_dist=30.0, fade_in=2.0, fade_out=2.0),
            att(loop=0, function=-1, gain=1.0, min_dist=50.0, max_dist=200.0, fade_in=2.0, fade_out=2.0),
            att(loop=1, function=3, gain=0.9, natural_pitch=1.1, one_pitch=1.25, min_dist=4.0, max_dist=20.0, fade_in=2.0, fade_out=2.0, max_bend=1.0016),
            att(loop=2, function=2, gain=0.5, natural_pitch=1.5, one_pitch=1.5, min_dist=10.0, max_dist=40.0, fade_in=2.0, fade_out=2.0, max_bend=1.006),
            att(loop=4, function=-1, gain=1.0, min_dist=10.0, max_dist=100.0, track_flags=0)]
    types = [dict(modes=[[0, 1, 0], [0, 0, 0], [0, 0, 35], [0, 0, 0]], att_first=0, att_count=1, fn_first=0, fn_count=4, vehicle_type=1),
             dict(modes=[[0, 0, 33], [0, 0, 34], [0, 0, 35], [0, 0, 0]], att_first=1, att_count=3, fn_first=4, fn_count=3, vehicle_type=3),
             dict(modes=[[0, 0, 0]] * 4, att_first=4, att_count=1, fn_first=0, fn_count=0, vehicle_type=5),
             dict(modes=[[0, 1, 0], [0, 0, 0], [0, 0, 36], [0, 0, 35]], att_first=5, att_count=2, fn_first=7, fn_count=4, vehicle_type=5),
             dict(modes=[[0, 0, 0]] * 4, att_first=7, att_count=1, fn_first=0, fn_count=0, vehicle_type=1)]
    return dict(blocks=["vehl0", "vehl1"], loops=loops, types=types, fns=fns, atts=atts)


def clip(tag):
    return dict(tag=tag, data=bytes([tag & 255]) * 64, rate=8000, channels=1, samples=4000, loop=True)


def write_fixture(base):
    """base/sfx/{sfx_index.bin, group paks, vehsfx.bin and its broken variants} through the real writers."""
    sfx = base / "sfx"
    sfx.mkdir(parents=True)
    play = sa.PlayGroup()
    play.add_block("vehl0", [clip(301), clip(302), clip(303), clip(305)], ["bspA"])
    play.add_block("vehl1", [clip(304)], ["bspB"])
    areas = ["bspA", "bspB"]
    groups = {name: dict(entries=[]) for name in ["common", "script", *areas]}
    for name in groups:
        (sfx / f"sfx_{name}.bin").write_bytes(b"")
    groups["play"] = play.group()
    (sfx / "sfx_play.bin").write_bytes(play.pak)
    sa.write_index(sfx / "sfx_index.bin", groups, {a: dict(entries=[]) for a in areas}, areas, play.blocks)
    data = va.pack(fixture_model())
    (sfx / "vehsfx.bin").write_bytes(data)
    (sfx / "vehsfx_marker.bin").write_bytes(va.pack(fixture_model(marker=7)))
    (sfx / "vehsfx_trunc.bin").write_bytes(data[:20])
    (sfx / "vehsfx_magic.bin").write_bytes(b"XXXX" + data[4:])
    bad = fixture_model()
    bad["loops"][2]["block"] = 5
    (sfx / "vehsfx_loop.bin").write_bytes(va.pack(bad))
    mis = bytearray(data)
    struct.pack_into("<I", mis, 20 + 4, struct.unpack_from("<I", mis, 24)[0] + 1)   # off_atts one byte off its 4 byte alignment (still inside the file)
    (sfx / "vehsfx_align.bin").write_bytes(bytes(mis))
    bad = fixture_model()
    bad["atts"][1]["function"] = 7
    (sfx / "vehsfx_att.bin").write_bytes(va.pack(bad))
    return data


class FormatTests(unittest.TestCase):
    def test_struct_sizes_are_the_runtime_constants(self):
        self.assertEqual((va.HEADER.size, va.HEADER_V1.size, va.TYPE.size, va.FN.size, va.ATT.size, va.LOOP.size, va.SHOT.size), (40, 36, 20, 24, 56, 8, 24))
        text = (ROOT / "src/vehsound.c").read_text(encoding="utf-8")
        self.assertIn("sizeof(vehsnd_header_t) == 36 && sizeof(vehsnd_type_t) == 20 && sizeof(vehsnd_fn_t) == 24 && sizeof(vehsnd_att_t) == 56", text)

    def test_round_trip_keeps_every_field(self):
        model = fixture_model(marker=7)
        again = va.unpack(va.pack(model))
        self.assertEqual(again["blocks"], model["blocks"])
        self.assertEqual(again["loops"], model["loops"])
        self.assertEqual(again["types"], model["types"])
        for a, b in zip(again["atts"], model["atts"]):
            for k, v in b.items():
                self.assertAlmostEqual(a[k], v, places=5, msg=k)
        for a, b in zip(again["fns"], model["fns"]):
            for k, v in b.items():
                self.assertAlmostEqual(a[k], v, places=5, msg=k)
        self.assertEqual(va.pack(again), va.pack(model))

    def test_tables_are_four_byte_aligned_and_in_order(self):
        data = va.pack(fixture_model())
        offs = struct.unpack_from("<5I", data, 16)
        self.assertEqual(list(offs), sorted(offs))
        self.assertTrue(all(o % 4 == 0 for o in offs))
        self.assertEqual(len(data) % 4, 0)

    def test_the_reader_refuses_what_it_cannot_read(self):
        data = va.pack(fixture_model())
        for bad in (data[:20], b"XXXX" + data[4:], data[:4] + struct.pack("<H", 3) + data[6:]):
            with self.assertRaises(ValueError):
                va.unpack(bad)
        broken = bytearray(data)
        struct.pack_into("<I", broken, 24, len(data))                         # off_atts at the end: the table runs past it
        with self.assertRaises(ValueError):
            va.unpack(bytes(broken))

    def test_shots_round_trip_and_default_to_none(self):
        """version 2: two shot rows per type (vehi suspension sound, crash sound); a model without them packs NONE rows."""
        model = fixture_model()
        n = 2 * len(model["types"])
        self.assertEqual([r["tag"] for r in va.unpack(va.pack(model))["shots"]], [va.NONE32] * n)
        model["shots"] = [dict(tag=1407 + (i % 2), gain=0.9, zero_gain=0.2, one_gain=1.0, min_dist=1.0, max_dist=12.0) for i in range(n)]
        again = va.unpack(va.pack(model))["shots"]
        self.assertEqual([r["tag"] for r in again], [1407 + (i % 2) for i in range(n)])
        self.assertAlmostEqual(again[0]["zero_gain"], 0.2, places=5)
        model["shots"] = model["shots"][:1]
        with self.assertRaises(ValueError):
            va.pack(model)

    def test_version_1_files_still_read(self):
        """the runtime and the mirror read a bank built before the shot table (no shots key)."""
        data = bytearray(va.pack(fixture_model()))
        magic, version, nt, na, nf, nl, nb, *offs = va.HEADER.unpack_from(data, 0)
        v1 = bytearray(va.HEADER_V1.pack(magic, 1, nt, na, nf, nl, nb, *offs[:5])) + data[va.HEADER_V1.size:]
        out = va.unpack(bytes(v1))
        self.assertNotIn("shots", out)
        self.assertEqual(len(out["types"]), nt)
        text = (ROOT / "src/vehsound.c").read_text(encoding="utf-8")
        self.assertIn("h.version != 1 && h.version != 2", text)

    def test_the_writer_refuses_over_the_runtime_limits(self):
        model = fixture_model()
        model["types"][0]["att_count"] = va.MAX_ATT + 1
        with self.assertRaises(ValueError):
            va.pack(model)
        model = fixture_model()
        model["types"][0]["modes"] = [[0, 0, 300]] * 4
        with self.assertRaises(ValueError):
            va.pack(model)
        model = fixture_model()
        model["blocks"] = ["Bad Name"]
        with self.assertRaises(ValueError):
            va.pack(model)


DEFS = {"FunctionType": {"options": ["linear", "early", "very early", "late", "very late", "cosine"]},
        "FunctionBoundsMode": {"options": ["clip", "clip and normalize", "scale to fit"]}}


def tag_fn(**k):
    return {"flags": 0, "period": 1.0, "scale period by": "none", "function": "one", "scale function by": "none", "wobble function": "one", "wobble period": 0.0,
            "wobble magnitude": 0.0, "square wave threshold": 0.0, "step count": 0, "map to": "linear", "sawtooth count": 0, "add": "none",
            "scale result by": "none", "bounds mode": "clip", "bounds": (0.0, 1.0), "turn off with": -1, "scale by": 0.0} | k


class FakeDep:
    """A halotags dependency: truthy, with .cls, .path and .tag.index."""
    def __init__(self, cls, path, index):
        self.cls, self.path = cls, path
        self.tag = type("T", (), {"index": index})()

    def __bool__(self):
        return True


class ExportTests(unittest.TestCase):
    def test_sound_attachments_follow_attachments_new(self):
        ev = load("export_vehicles")
        v = {"attachments": [
            {"type": FakeDep("ligh", r"vehicles\warthog\headlights", 5), "marker": "headlights", "primary scale": "a out"},
            {"type": FakeDep("lsnd", r"sound\sfx\vehicles\warthog_7_engine", 1347), "marker": "", "primary scale": "c out"},
            {"type": None, "marker": "x", "primary scale": "none"},
            {"type": FakeDep("lsnd", r"sound\sfx\vehicles\lifeboat", 1706), "marker": "Engine", "primary scale": "none"}]}
        rows = ev.sound_attachments(v, ["body", "engine"])
        self.assertEqual([(r["index"], r["lsnd"], r["function"], r["marker"], r["marker_index"]) for r in rows],
                         [(1, 1347, 2, "", -1), (3, 1706, -1, "Engine", 1)])      # the light is not a sound; '' = node 0; the marker name is case blind
        self.assertEqual(rows[0]["path"], r"sound\sfx\vehicles\warthog_7_engine")
        v["attachments"][1]["primary scale"] = "e out"
        with self.assertRaises(ValueError):
            ev.sound_attachments(v, [])

    @unittest.skipUnless((A30 / "vehicles.json").exists(), "a30 vehicles.json not built")
    def test_the_review_report_lists_them(self):
        report = json.loads((A30 / "vehicles.json").read_text())["report"]["types"]
        found = {t["path"]: [(s["path"].split("\\")[-1], s["function"]) for s in t.get("sound_attachments", [])] for t in report}
        self.assertEqual(found.get(r"vehicles\warthog\warthog"), [("warthog_7_engine", 2)])
        self.assertEqual(found.get(r"vehicles\pelican\pelican"), [("pelican_engine", 2), ("pel_wind", 0), ("jetsweet", 1)])
        self.assertEqual(found.get(r"vehicles\c_dropship\c_dropship"), [("covydrop", 2)])


class CensusTests(unittest.TestCase):
    def test_function_rows_follow_the_tag_enums(self):
        rows = va.function_rows({"functions": [tag_fn(flags=4, **{"scale function by": "c in", "map to": "very early", "bounds mode": "clip and normalize",
                                                                   "bounds": (0.1, 0.3), "turn off with": 0, "function": "zero"})]}, DEFS, "x")
        r = rows[0]
        self.assertEqual((r["flags"], r["wave"], r["transition"], r["bounds"], r["scale_by"], r["turn_off"]), (4, 1, 2, 1, 3, 0))
        self.assertAlmostEqual(r["lower"], 0.1)
        self.assertAlmostEqual(r["upper"], 0.3)

    def test_what_the_runtime_does_not_evaluate_fails_the_build(self):
        for key, value in (("function", "cosine"), ("scale period by", "a in"), ("wobble magnitude", 0.2), ("square wave threshold", 0.5), ("step count", 4), ("sawtooth count", 3)):
            with self.assertRaises(ValueError, msg=key):
                va.function_rows({"functions": [tag_fn(**{key: value})]}, DEFS, "x")
        with self.assertRaises(ValueError):
            va.function_rows({"functions": [tag_fn(**{"scale function by": "e in"})]}, DEFS, "x")

    def test_dependencies_follow_scale_add_result_and_turn_off(self):
        fns = [dict(scale_by=1, add=0, scale_result=0, turn_off=-1), dict(scale_by=0, add=0, scale_result=0, turn_off=0),
               dict(scale_by=3, add=0, scale_result=5, turn_off=1), dict(scale_by=0, add=0, scale_result=0, turn_off=-1)]
        seen, incoming = va.dependencies(fns, 2)
        self.assertEqual(seen, {0, 1, 2})                                       # turn off with f1 -> f0; scale result by `a out` -> f0
        self.assertEqual(incoming, {0, 2})                                       # a in (f0), c in (f2)

    def test_a_mode_the_runtime_lacks_is_refused_only_when_the_chain_reads_it(self):
        fns = [dict(scale_by=1, add=0, scale_result=0, turn_off=-1), dict(scale_by=3, add=0, scale_result=0, turn_off=0)]
        ok = [("none", "driver seat power", "none"), ("none", "none", "none"), ("none", "none", "engine hack"), ("none", "none", "wingtip contrail")]
        va.check_modes("x", fns, 1, ok)                                          # `d in` (wingtip contrail) is not read by f1
        bad = list(ok)
        bad[2] = ("none", "none", "left tread position")
        with self.assertRaisesRegex(ValueError, "left tread position"):
            va.check_modes("x", fns, 1, bad)
        bad = list(ok)
        bad[0] = ("none", "aiming change", "none")
        with self.assertRaisesRegex(ValueError, "aiming change"):
            va.check_modes("x", fns, 1, bad)

    def test_the_pitch_range_nearest_the_middle_of_the_sweep_is_baked(self):
        warthog = [1.75, 1.25, 1.1, 2.3]                                         # med low idle high; the loop sweeps pitch 1 -> 2
        self.assertEqual(va.pick_range(warthog, 1.0, 2.0), 1)
        self.assertEqual(va.pick_range([1.2], 1.0, 1.8), 0)
        self.assertEqual(va.pick_range([1.0, 1.5], 1.0, 1.0), 0)
        self.assertEqual(va.pick_range([1.0, 1.5], 1.5, 1.5), 1)

    def test_a_map_without_vehicles_gets_nothing_and_loses_stale_output(self):
        for name in ("a10", "b40"):   # a50 has vehicles since J1, b30 since K2
            self.assertFalse(getattr(__import__("campaign_maps").load(name), "VEHICLES", False), name)
        with tempfile.TemporaryDirectory() as d:
            base = Path(d)
            (base / "sfx").mkdir()
            (base / "vehicle_audio").mkdir()
            for f in (base / "sfx" / va.BANK, base / "sfx" / va.SIDE_FILE, base / "vehicle_audio" / "loops.bin", base / "sfx" / "ambient.bin"):
                f.write_bytes(b"x")
            va.clean(base)
            self.assertFalse((base / "sfx" / va.BANK).exists() or (base / "sfx" / va.SIDE_FILE).exists() or (base / "vehicle_audio").exists())
            self.assertTrue((base / "sfx" / "ambient.bin").exists())             # only its own files


class WiringTests(unittest.TestCase):
    def test_build_steps_run_vehicle_audio_between_ambient_and_sfx_for_a_map_with_vehicles_only(self):
        bm = load("build_map")
        order = list(bm.steps("a30"))
        self.assertLess(order.index("audio"), order.index("vehicle-audio"))
        self.assertLess(order.index("ambient"), order.index("vehicle-audio"))
        self.assertLess(order.index("vehicle-audio"), order.index("sfx"))
        self.assertEqual(bm.steps("a30")["vehicle-audio"][-2:], ["--map", "a30"])
        for name in ("b40", "c40"):
            self.assertNotIn("vehicle-audio", bm.steps(name))
        self.assertIn("vehicle-audio", bm.steps("b30"))   # work item K2
        self.assertNotIn("vehicle-audio", (ROOT / "tools/assets/build_a10.py").read_text(encoding="utf-8"))   # a10: cutscene cards, no gameplay vehicles

    def test_staging_takes_the_bank_but_no_json(self):
        bm = load("build_map")
        self.assertTrue(bm.disc_file(Path("assets_build/a30/sfx/vehsfx.bin")))
        self.assertFalse(bm.disc_file(Path("assets_build/a30/sfx/play_blocks_vehsfx.json")))
        self.assertFalse(bm.disc_file(Path("assets_build/a30/vehicle_audio/vehicle_audio_report.json")))
        src = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        self.assertIn('(src / "sfx").glob("*.bin")', src)                         # vehsfx.bin and sfx_play.bin ride on the sfx glob

    def test_the_level_runs_the_module_beside_the_ambient_loops(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn('#include "vehsound.h"', level)
        for call in ("vehsound_load(map_file(\"sfx/vehsfx.bin\")", "vehsound_update(", "vehsound_shutdown()", "vehsound_set_paused(1)", "vehsound_set_paused(0)"):
            self.assertIn(call, level, call)
        self.assertLess(level.index("vehsound_shutdown();"), level.index("    sfx_shutdown();\n    if(campaign_mode && paused!=1)"))   # before the clips unload
        self.assertLess(level.index("ambient_init(name"), level.index("vehsound_load(map_file"))                            # after ambient: a map that overfills sound RAM loses vehicles first


@unittest.skipUnless((A30 / "sfx" / "vehsfx.bin").exists() and (A30 / "vehicles.json").exists() and (A30 / "sfx" / "sfx_index.bin").exists(),
                     "a30 vehicle audio not built (python tools/assets/build_map.py --map a30 --only vehicle-audio,sfx)")
class A30BakeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.bank = va.unpack((A30 / "sfx" / "vehsfx.bin").read_bytes())
        cls.veh = json.loads((A30 / "vehicles.json").read_text())
        cls.report = json.loads((A30 / "vehicle_audio" / "vehicle_audio_report.json").read_text())
        cls.blocks = json.loads((A30 / "sfx" / va.SIDE_FILE).read_text())["blocks"]
        cls.paths = [t["path"] for t in cls.veh["model"]["types"]]

    def atts_of(self, path):
        t = self.bank["types"][self.paths.index(path)]
        return [self.bank["atts"][t["att_first"] + i] for i in range(t["att_count"])]

    def test_one_type_row_per_palette_entry(self):
        self.assertEqual(len(self.bank["types"]), len(self.paths))
        self.assertEqual([t["vehicle_type"] for t in self.bank["types"]], [t["vehicle_type"] for t in self.veh["model"]["types"]])

    def test_every_lsnd_attachment_of_the_flown_vehicles_is_there_with_its_function(self):
        want = {r"vehicles\warthog\warthog": [2], r"vehicles\banshee\banshee": [3, 2], r"vehicles\pelican\pelican": [2, 0, 1],
                r"vehicles\c_dropship\c_dropship": [2], r"vehicles\lifepod_entry\lifepod_entry": [-1], r"vehicles\lifepod\lifepod": []}
        for path, functions in want.items():
            self.assertEqual([a["function"] for a in self.atts_of(path)], functions, path)
        self.assertEqual(len(self.bank["atts"]), 8)
        self.assertEqual(sum(1 for a in self.bank["atts"] if a["loop"] < 0), 0)                  # every attachment has a clip
        by_path = {a["type"] + "|" + a["lsnd"]: a for a in self.report["attachments"]}
        self.assertIn(r"vehicles\c_dropship\c_dropship|sound\sfx\vehicles\covydrop", by_path)
        self.assertEqual(by_path[r"vehicles\c_dropship\c_dropship|sound\sfx\vehicles\covydrop"]["skipped_tracks"], 1)   # covydrop2 is left out
        self.assertEqual(by_path[r"vehicles\warthog\warthog|sound\sfx\vehicles\warthog_7_engine"]["skipped_tracks"], 1)

    def test_the_clips_fit_the_aica_loop_counter_and_the_stereo_wind_is_mono(self):
        entries = [e for b in self.blocks if b["name"].startswith(va.BLOCK_LOOP) for e in b["entries"]]
        self.assertEqual(len(entries), 8)
        for e in entries:
            self.assertEqual(e["channels"], 1)
            self.assertLessEqual(e["samples"], 65534)
            self.assertEqual(e["offset"] % 32, 0)
            self.assertTrue(e["loop"])
        self.assertEqual({e["tag"] for e in entries}, {1349, 1491, 1493, 1639, 1641, 1643, 1661, 1707})
        wind = next(e for e in entries if e["tag"] == 1641)                                        # pelican_wind: a stereo pair in the tag
        self.assertEqual(wind["channels"], 1)
        covy = next(e for e in entries if e["tag"] == 1661)                                        # covydrop: 116448 samples in the tag
        self.assertEqual((covy["rate"], covy["samples"]), (7350, 65528))
        self.assertLessEqual(sum(e["size"] for e in entries), 200 * 1024)

    def test_the_pitch_range_and_numbers_come_from_the_tags(self):
        warthog = self.atts_of(r"vehicles\warthog\warthog")[0]
        self.assertAlmostEqual(warthog["natural_pitch"], 1.25, places=4)                          # porsche_low
        self.assertAlmostEqual(warthog["one_pitch"], 2.0)
        self.assertAlmostEqual(warthog["min_dist"], 3.0)
        self.assertAlmostEqual(warthog["max_dist"], 15.0)
        self.assertEqual(warthog["track_flags"], 3)
        self.assertAlmostEqual(warthog["fade_in"], 1.0)
        self.assertTrue(0.1 < warthog["gain"] <= 0.6 * 1.0001)                                     # track 0.6 x gain modifier 1 x permutation gain
        wind = self.atts_of(r"vehicles\pelican\pelican")[1]
        self.assertAlmostEqual(wind["zero_gain"], 0.01, places=4)
        self.assertAlmostEqual(wind["one_gain"], 1.0)
        banshee = self.atts_of(r"vehicles\banshee\banshee")
        self.assertAlmostEqual(banshee[0]["max_bend"], 1.0016, places=3)
        pod = self.atts_of(r"vehicles\lifepod_entry\lifepod_entry")[0]
        self.assertEqual((pod["function"], pod["marker"]), (-1, -1))
        self.assertAlmostEqual(pod["min_dist"], 50.0)

    def test_the_function_blocks_are_the_tags_and_the_modes_are_supported(self):
        pel = self.bank["types"][self.paths.index(r"vehicles\pelican\pelican")]
        self.assertEqual([m[2] for m in pel["modes"]], [33, 34, 35, 0])                           # hover, thrust, engine hack
        self.assertEqual(pel["fn_count"], 3)
        fns = [self.bank["fns"][pel["fn_first"] + i] for i in range(3)]
        self.assertTrue(all(f["flags"] & 4 and f["scale_by"] == i + 1 for i, f in enumerate(fns)))
        war = self.bank["types"][self.paths.index(r"vehicles\warthog\warthog")]
        self.assertEqual([m[1] for m in war["modes"]], [1, 0, 0, 0])                              # unit a in: driver seat power
        wf = [self.bank["fns"][war["fn_first"] + i] for i in range(war["fn_count"])]
        self.assertEqual(wf[2]["turn_off"], 0)                                                     # the engine turns off with the headlights = the driver seat
        self.assertEqual(wf[2]["scale_by"], 3)
        ban = self.bank["types"][self.paths.index(r"vehicles\banshee\banshee")]
        self.assertEqual([m[2] for m in ban["modes"]], [0, 1, 36, 35])                            # speed absolute, boost, engine hack
        bf = [self.bank["fns"][ban["fn_first"] + i] for i in range(ban["fn_count"])]
        self.assertEqual((bf[2]["bounds"], round(bf[2]["lower"], 3), round(bf[2]["upper"], 3)), (1, 0.1, 0.3))   # the contrail: clip and normalize

    def test_the_blocks_load_for_the_areas_that_have_the_vehicles(self):
        names = {b["name"]: b for b in self.blocks}
        self.assertIn("vehs0", names)
        self.assertIsNone(names["vehs0"]["bsps"])
        loop_blocks = [b for b in self.blocks if b["name"].startswith(va.BLOCK_LOOP)]
        self.assertTrue(all(b["bsps"] for b in loop_blocks))
        covered = {a for b in loop_blocks for a in b["bsps"]}
        self.assertEqual(covered, {"a30_a", "a30_b"})
        self.assertEqual(self.bank["blocks"], [b["name"] for b in loop_blocks])
        lifeboat = next(b for b in loop_blocks if any(e["tag"] == 1707 for e in b["entries"]))
        self.assertEqual(lifeboat["bsps"], ["a30_a"])                                              # the lifepods fall in the first BSP only

    def test_lifeboat_crash_is_a_playable_mono_one_shot(self):
        shot = next(e for b in self.blocks if b["name"] == "vehs0" for e in b["entries"])
        self.assertEqual((shot["tag"], shot["channels"]), (2827, 1))
        self.assertLessEqual(shot["samples"], 65534)
        self.assertFalse(shot.get("loop"))
        index = (A30 / "sfx" / "sfx_index.bin").read_bytes()
        magic, version, ng, ne, na, nt, npre = struct.unpack_from("<4s6I", index)
        rows = [struct.unpack_from("<IIIIHBBHH", index, 28 + ng * 24 + 24 * i) for i in range(ne)]
        crash = [r for r in rows if r[0] == 2827]
        self.assertEqual(len(crash), 1)
        self.assertEqual(crash[0][8] & sa.FLAG_UNPLAYABLE, 0)                                      # sfx_play can start it now
        loops = [r for r in rows if r[0] in (1349, 1491, 1493, 1639, 1641, 1643, 1661, 1707)]
        self.assertEqual(len(loops), 8)
        self.assertTrue(all(r[8] & sa.FLAG_LOOP and not r[8] & sa.FLAG_UNPLAYABLE for r in loops))

    def test_the_runtime_budget_still_fits(self):
        areas = json.loads((A30 / "sfx" / "sfx_areas.json").read_text())["report"]
        self.assertEqual(areas["runtime_over_budget"], [])
        for area, row in areas["runtime"].items():
            self.assertLess(row["total"], areas["runtime_budget_bytes"], area)
        self.assertLess(max(self.report["resident_bytes_per_area"].values()), 256 * 1024)         # the vehicle loops, one area


class RuntimeTests(unittest.TestCase):
    def test_vehsound_on_the_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as d:
            tmp = Path(d)
            write_fixture(tmp / "fx")
            exe = tmp / "vehsound_test.exe"
            subprocess.run([cc, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"),
                            str(ROOT / "tests/vehsound_test.c"), str(ROOT / "src/vehicle.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe), "fx"], capture_output=True, text=True, cwd=tmp)
            self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
            self.assertIn("vehsound_test: ok", out.stdout)


if __name__ == "__main__":
    unittest.main()
