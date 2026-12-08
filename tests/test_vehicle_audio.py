"""Vehicle sound (vehicles spec F7): the baker (tools/assets/vehicle_audio.py) and the runtime (src/vehsound.c, host tested with tests/vehsound_test.c).
Synthetic fixtures for the unit tests; the bake tests read the real assets_build/a30 output read-only and skip a map that is not built.
Run: python -m unittest tests.test_vehicle_audio"""
import importlib.util
import json
import re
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


from tests import invader_defs   # the invader schema: a named skip before the first reader (a KeyError without the definitions)
INVADER = invader_defs.present()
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


def machine_model():
    """fixture_model() plus two machine types (version 3): type 5 an airlock door (position, change in position = the door's motion, power; the loop is clip B,
    tier 2: device_door), type 6 a klaxon (power; clip C, tier 1: device_machinery); machine tags 900 and 901."""
    model = fixture_model()
    base = len(model["fns"])
    model["fns"] += [fn(scale_by=1), fn(scale_by=2, turn_off=2), fn(scale_by=3)] * 2
    model["atts"] += [att(loop=1, function=1, tier=2, gain=1.0, zero_gain=0.0, one_gain=1.0, min_dist=0.9, max_dist=5.0, track_flags=2, fade_out=0.1),
                      att(loop=2, function=1, tier=1, gain=0.5, zero_gain=0.0, one_gain=1.0, min_dist=0.9, max_dist=5.0, track_flags=2, fade_out=0.1)]
    atts = len(model["atts"]) - 2
    model["types"] += [dict(modes=[[0, 0, 3], [0, 0, 4], [0, 0, 1], [0, 0, 0]], att_first=atts, att_count=1, fn_first=base, fn_count=3, vehicle_type=va.MACHINE),
                       dict(modes=[[0, 0, 1], [0, 0, 1], [0, 0, 1], [0, 0, 0]], att_first=atts + 1, att_count=1, fn_first=base + 3, fn_count=3, vehicle_type=va.MACHINE)]
    model["machines"] = [dict(tag=900, type=5), dict(tag=901, type=6)]
    return model


def actor_model():
    """machine_model() plus one actor type (the sentinel's biped, vehicle_type 0xFE), type 7, model tag 7777: the real tag's four functions (f0 a in `very early`; f1 b in
    = unit `aiming change`, turned off with f3; f2 c in = biped `flying velocity`, `does not deactivate below the lower bound`, turned off with f3; f3 d in = object `alive`),
    the laser loop (clip B, f1, pitch 1 -> 1.5) and the engine loop (clip C, f2, pitch 1 -> 1.3), both 1.4 .. 8 wu, 1 s fades, tier 3."""
    model = machine_model()
    base, first_att = len(model["fns"]), len(model["atts"])
    model["fns"] += [fn(scale_by=1, transition=2), fn(scale_by=2, turn_off=3), fn(flags=4, scale_by=3, turn_off=3), fn(scale_by=4)]
    model["atts"] += [att(loop=1, function=1, tier=3, gain=0.2, one_pitch=1.5, min_dist=1.4, max_dist=8.0, fade_in=1.0, fade_out=1.0, max_bend=1.006),
                      att(loop=2, function=2, tier=3, gain=0.2, one_pitch=1.3, min_dist=1.4, max_dist=8.0, fade_in=1.0, fade_out=1.0, max_bend=1.006)]
    model["types"].append(dict(modes=[[0, 0, 0], [0, va.UNIT_AIMING_CHANGE, 0], [0, 0, va.BIPED_FLYING_VELOCITY], [va.OBJ_ALIVE, 0, 0]], att_first=first_att, att_count=2,
                               fn_first=base, fn_count=4, vehicle_type=va.ACTOR))
    model["machines"].append(dict(tag=7777, type=7))
    return model


def clip(tag):
    return dict(tag=tag, data=bytes([tag & 255]) * 64, rate=8000, channels=1, samples=4000, loop=True)


def write_fixture(base):
    """base/sfx/{sfx_index.bin, group paks, vehsfx.bin and its broken variants} through the real writers."""
    sfx = base / "sfx"
    sfx.mkdir(parents=True)
    play = sa.PlayGroup()
    play.add_block("vehl0", [clip(301), clip(302), clip(303), clip(305)], ["bspA"])
    play.add_block("vehl1", [clip(304)], ["bspB"])
    # Halo: DCE DEPARTURE horn (vehicle_audio.HORN_IN_BLOCK one-shot "in", first byte 0; HORN_LOOP_BLOCK the loop, first byte 1); no area
    play.add_block(va.HORN_IN_BLOCK, [dict(clip(0x4F570000), loop=False)], [])
    play.add_block(va.HORN_LOOP_BLOCK, [clip(0x4F570001)], [])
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
    shots = fixture_model()   # 9c FFVSND: the jeep's suspension sound is tag 302 (clip B), type 4's is tag 304 (clip D); every other row none
    none = dict(tag=va.NONE32, gain=0.0, zero_gain=0.0, one_gain=0.0, min_dist=0.0, max_dist=0.0)
    shots["shots"] = [none] * (2 * len(shots["types"]))
    shots["shots"][0] = dict(none, tag=302, gain=1.0, one_gain=1.0, max_dist=20.0)
    shots["shots"][8] = dict(none, tag=304, gain=1.0, one_gain=1.0, max_dist=20.0)
    (sfx / "vehsfx_shots.bin").write_bytes(va.pack(shots))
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
    (sfx / "vehsfx_mach.bin").write_bytes(va.pack(machine_model()))
    broken = bytearray(va.pack(machine_model()))
    struct.pack_into("<H", broken, struct.unpack_from("<I", broken, 40)[0] + 4, 0)   # machine row 0 names type 0, a vehicle: the loader refuses it
    (sfx / "vehsfx_machbad.bin").write_bytes(bytes(broken))
    (sfx / "vehsfx_actor.bin").write_bytes(va.pack(actor_model()))
    broken = bytearray(va.pack(actor_model()))
    struct.pack_into("<H", broken, struct.unpack_from("<I", broken, 40)[0] + 8 * 2 + 4, 0)   # machine row 2 (the actor row) names type 0, a vehicle: the loader refuses it
    (sfx / "vehsfx_actorbad.bin").write_bytes(bytes(broken))
    return data


@unittest.skipUnless(INVADER, invader_defs.REASON)
class FormatTests(unittest.TestCase):
    def test_struct_sizes_are_the_runtime_constants(self):
        self.assertEqual((va.HEADER.size, va.HEADER_V1.size, va.HEADER_V3.size, va.TYPE.size, va.FN.size, va.ATT.size, va.LOOP.size, va.SHOT.size, va.MACH.size),
                         (40, 36, 48, 20, 24, 56, 8, 24, 8))
        text = (ROOT / "src/vehsound.c").read_text(encoding="utf-8")
        self.assertIn("sizeof(vehsnd_header_t) == 36 && sizeof(vehsnd_type_t) == 20 && sizeof(vehsnd_fn_t) == 24 && sizeof(vehsnd_att_t) == 56", text)
        self.assertIn("sizeof(vehsnd_loop_t) == 8 && sizeof(vehsnd_shot_t) == 24 && sizeof(vehsnd_mach_t) == 8", text)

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
        for bad in (data[:20], b"XXXX" + data[4:], data[:4] + struct.pack("<H", 4) + data[6:]):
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
        self.assertIn("h.version < 1 || h.version > 3", text)

    def test_version_3_round_trips_machines_and_tiers(self):
        """version 3: the machine table (tag -> type row), the tier of every attachment, the machine type rows after the vehicle rows."""
        model = machine_model()
        data = va.pack(model)
        self.assertEqual(struct.unpack_from("<H", data, 4)[0], 3)
        again = va.unpack(data)
        self.assertEqual(again["machines"], model["machines"])
        self.assertEqual([t["vehicle_type"] for t in again["types"]][-2:], [va.MACHINE, va.MACHINE])
        self.assertEqual([a["tier"] for a in again["atts"]], [va.TIER_DEFAULT] * 8 + [2, 1])             # a vehicle attachment without a tier is a vehicle engine
        self.assertEqual(va.pack(again), data)
        self.assertEqual(again["shots"][-1]["tag"], va.NONE32)                                          # the machine types have no shot rows of their own
        self.assertEqual(len(again["shots"]), 2 * len(model["types"]))
        offs = struct.unpack_from("<8I", data, 16)
        self.assertEqual(list(offs[:7]), sorted(offs[:7]))
        self.assertTrue(all(o % 4 == 0 for o in offs[:7]))

    def test_a_version_2_bank_has_no_tiers_and_the_writer_keeps_it_that_way(self):
        again = va.unpack(va.pack(fixture_model()))
        self.assertNotIn("machines", again)
        self.assertTrue(all("tier" not in a for a in again["atts"]))

    def test_a_machine_row_must_name_a_machine_type(self):
        model = machine_model()
        model["machines"][0]["type"] = 0
        with self.assertRaises(ValueError):
            va.pack(model)
        model = machine_model()
        model["machines"][1]["type"] = 99
        with self.assertRaises(ValueError):
            va.pack(model)
        model = machine_model()
        model["types"] += [dict(model["types"][-1])] * (va.MAX_TYPES - len(model["types"]) + 1)
        with self.assertRaises(ValueError):
            va.pack(model)

    def test_actor_rows_round_trip_beside_the_machines(self):
        """the sentinel's biped: a type row of vehicle_type 0xFE after the machine types, its machine table row keyed by the unit's model tag, modes [object, unit, biped]."""
        model = actor_model()
        data = va.pack(model)
        again = va.unpack(data)
        self.assertEqual(again["machines"], model["machines"])
        self.assertEqual([t["vehicle_type"] for t in again["types"]][-3:], [va.MACHINE, va.MACHINE, va.ACTOR])
        self.assertEqual(again["types"][-1]["modes"], [[0, 0, 0], [0, 3, 0], [0, 0, 1], [18, 0, 0]])
        self.assertEqual((va.ACTOR, va.OBJ_ALIVE, va.UNIT_AIMING_CHANGE, va.BIPED_FLYING_VELOCITY), (0xFE, 18, 3, 1))
        self.assertEqual(va.pack(again), data)
        self.assertEqual(len(again["shots"]), 2 * len(model["types"]))
        bad = actor_model()
        bad["machines"][2]["type"] = 0                                     # a vehicle's row is neither a machine nor an actor type
        with self.assertRaises(ValueError):
            va.pack(bad)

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


@unittest.skipUnless(INVADER, invader_defs.REASON)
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


@unittest.skipUnless(INVADER, invader_defs.REASON)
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

    def test_machine_function_rows_only_evaluate_what_a_sound_chain_reads(self):
        """A holo display's noise and jitter functions are for its shader: they are not evaluated, so they must not fail the build; the chain a sound reads is."""
        v = {"functions": [tag_fn(), tag_fn(**{"function": "cosine"}), tag_fn(**{"scale function by": "b in", "turn off with": 0})]}
        refs = va.raw_function_refs(v, "x")
        self.assertEqual([r["scale_by"] for r in refs], [0, 0, 2])
        seen, incoming = va.dependencies(refs, 2)
        self.assertEqual((seen, incoming), ({0, 2}, {1}))
        rows = va.machine_function_rows(v, DEFS, "x", seen)
        self.assertEqual((rows[2]["scale_by"], rows[2]["turn_off"], rows[1]["scale_by"], rows[1]["wave"]), (2, 0, 0, 0))   # f1 is inert
        with self.assertRaises(ValueError):
            va.machine_function_rows(v, DEFS, "x", {1})                                                    # a sound chain that reads the cosine function fails

    def test_machine_modes_follow_the_device_enum(self):
        v = {"a in": "none", "b in": "random constant", "c in": "none", "d in": "none", "device a in": "locked", "device b in": "none", "device c in": "change in position",
             "device d in": "delay"}
        modes, names = va.device_modes(v)
        self.assertEqual([m[2] for m in modes], [5, 0, 4, 6])
        refs = [dict(scale_by=3, add=0, scale_result=0, turn_off=-1), dict(scale_by=1, add=0, scale_result=0, turn_off=-1), dict(scale_by=2, add=0, scale_result=0, turn_off=-1)]
        va.check_machine_modes("x", refs, 0, names)                                                        # c in = change in position: computed
        with self.assertRaisesRegex(ValueError, "locked"):
            va.check_machine_modes("x", refs, 1, names)                                                    # a in = locked: refused
        with self.assertRaisesRegex(ValueError, "random constant"):
            va.check_machine_modes("x", refs, 2, names)                                                    # b in = the object's random constant: not computed

    def test_actor_modes_follow_the_tag_enums(self):
        """object / unit / biped modes of incoming value i: only alive, aiming change and flying velocity are computed (a chain that reads another fails the build)."""
        v = {"a in": "recent shield damage", "b in": "none", "c in": "none", "d in": "alive", "unit a in": "none", "unit b in": "aiming change", "unit c in": "none",
             "unit d in": "none", "biped a in": "none", "biped b in": "none", "biped c in": "flying velocity", "biped d in": "none"}
        defs = {"ObjectFunctionIn": {"options": ["none", "body vitality", "shield vitality", "recent body damage", "recent shield damage", "random constant", "umbrella shield vitality",
                                                 "shield stun", "recent umbrella shield vitality", "umbrella shield stun", "region", "region 1", "region 2", "region 3", "region 4",
                                                 "region 5", "region 6", "region 7", "alive", "compass"]},
                "UnitFunctionIn": {"options": ["none", "driver seat power", "gunner seat power", "aiming change", "mouth aperture"]},
                "BipedFunctionIn": {"options": ["none", "flying velocity"]}}
        modes, names = va.actor_incoming_modes(v, defs)
        self.assertEqual(modes, [[4, 0, 0], [0, 3, 0], [0, 0, 1], [18, 0, 0]])
        refs = [dict(scale_by=1, add=0, scale_result=0, turn_off=-1), dict(scale_by=2, add=0, scale_result=0, turn_off=3), dict(scale_by=3, add=0, scale_result=0, turn_off=3),
                dict(scale_by=4, add=0, scale_result=0, turn_off=-1)]
        va.check_actor_modes("x", refs, 1, names)                          # b in = aiming change, off with d in = alive: computed
        va.check_actor_modes("x", refs, 2, names)                          # c in = flying velocity: computed
        with self.assertRaisesRegex(ValueError, "recent shield damage"):
            va.check_actor_modes("x", refs, 0, names)                      # a in = the object's recent shield damage: not computed (the sound chains never read it)

    def test_the_tier_is_the_sound_class_priority(self):
        self.assertEqual([va.SOUND_CLASS_PRIORITY[k] for k in ("vehicle engine", "device door", "device machinery", "device computers", "ambient nature")], [3, 2, 1, 1, 1])
        self.assertEqual(va.snd_numbers({"sound class": "device door", "minimum distance": 0.0, "maximum distance": 0.0, "random gain modifier": (1.0, 1.0),
                                         "zero gain modifier": 0.0, "one gain modifier": 1.0, "zero pitch modifier": 1.0, "one pitch modifier": 1.0,
                                         "maximum bend per second": 0.0, "pitch ranges": []}, ["device door"])["priority"], 2)

    def test_the_pitch_range_nearest_the_middle_of_the_sweep_is_baked(self):
        warthog = [1.75, 1.25, 1.1, 2.3]                                         # med low idle high; the loop sweeps pitch 1 -> 2
        self.assertEqual(va.pick_range(warthog, 1.0, 2.0), 1)
        self.assertEqual(va.pick_range([1.2], 1.0, 1.8), 0)
        self.assertEqual(va.pick_range([1.0, 1.5], 1.0, 1.0), 0)
        self.assertEqual(va.pick_range([1.0, 1.5], 1.5, 1.5), 1)

    def test_a_map_with_nothing_to_play_loses_stale_output(self):
        for name in ("a10", "c20"):   # a50 has vehicles since J1, b30 since K2, b40 / c40 since 9c P5a, d20 since 2026-10-29; a10 and c20 still have the machines' loops (version 3)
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


@unittest.skipUnless(INVADER, invader_defs.REASON)
class WiringTests(unittest.TestCase):
    def test_build_steps_run_vehicle_audio_between_ambient_and_sfx_for_every_campaign_map(self):
        bm = load("build_map")
        order = list(bm.steps("a30"))
        self.assertLess(order.index("audio"), order.index("vehicle-audio"))
        self.assertLess(order.index("ambient"), order.index("vehicle-audio"))
        self.assertLess(order.index("vehicle-audio"), order.index("sfx"))
        self.assertEqual(bm.steps("a30")["vehicle-audio"][-2:], ["--map", "a30"])
        for name in ("b30", "b40", "c40", "d40"):   # K2; a map without gameplay vehicles still has the loops of its machines
            order = list(bm.steps(name))
            self.assertLess(order.index("ambient"), order.index("vehicle-audio"), name)
            self.assertLess(order.index("vehicle-audio"), order.index("sfx"), name)
            self.assertEqual(bm.steps(name)["vehicle-audio"][-2:], ["--map", name])
        steps = list(bm.A10_STEPS)
        self.assertLess(steps.index("ambient"), steps.index("vehicle-audio"))                                    # a10: cutscene cards, no gameplay vehicles, but machines
        self.assertLess(steps.index("vehicle-audio"), steps.index("sfx"))
        self.assertEqual(bm.A10_STEPS["vehicle-audio"][-2:], ["--map", "a10"])

    def test_multiplayer_vehicle_maps_bake_their_vehicle_sound(self):
        """F15.v: a multiplayer vehicle map has no campaign module but passes the gate (build_map.has_vehicles); a map with neither is cleaned and left."""
        from unittest import mock
        import halotags

        class Passed(Exception):
            pass
        bm = load("build_map")
        self.assertIn("vehicle-audio", bm.steps("bloodgulch"))
        with mock.patch.object(halotags, "audio_dir", side_effect=Passed), mock.patch.object(va, "clean") as clean:
            for name in ("bloodgulch", "sidewinder"):
                with self.assertRaises(Passed, msg=name):   # past the gate: the map's audio is read
                    va.build(name, plan_only=True)
            self.assertIsNone(va.build("beavercreek", plan_only=True))   # no vehicles, no campaign module
            clean.assert_called_once()

    def test_multiplayer_globals_vehicle_list_is_not_a_one_shot_user(self):
        """F15.v: a multiplayer map's globals list its vehicle types, so the other-users walk stops at a vehi tag there (else every engine loop is
        judged a one-shot of the globals and drives silent); a campaign map walks the whole graph as before."""
        from unittest import mock
        import ambient_bank
        import sfx_areas
        vehi = type("Tag", (), {"cls": "vehi", "index": 1})()
        with mock.patch.object(ambient_bank, "other_users", side_effect=lambda m, reach, scn: reach):
            reach = va.other_users(None, "bloodgulch", None)
            self.assertEqual(reach.deps_of(vehi), [])
            self.assertIs(type(va.other_users(None, "a30", None)), sfx_areas.Reach)

    def test_staging_takes_the_bank_but_no_json(self):
        bm = load("build_map")
        self.assertTrue(bm.disc_file(Path("assets_build/a30/sfx/vehsfx.bin")))
        self.assertFalse(bm.disc_file(Path("assets_build/a30/sfx/play_blocks_vehsfx.json")))
        self.assertFalse(bm.disc_file(Path("assets_build/a30/vehicle_audio/vehicle_audio_report.json")))
        src = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        self.assertIn('disc_sfx_files(src / "sfx")', src)                         # vehsfx.bin and sfx_play.bin ride on the sfx/*.bin of disc_sfx_files
        with tempfile.TemporaryDirectory() as tmp:
            sfx = Path(tmp)
            for name in ("vehsfx.bin", "sfx_play.bin", "weapon_charge.bin", "play_blocks_vehsfx.json"):
                (sfx / name).write_bytes(b"x")
            self.assertEqual({f.name for f in bm.disc_sfx_files(sfx)}, {"vehsfx.bin", "sfx_play.bin"})

    def test_the_level_runs_the_module_beside_the_ambient_loops(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn('#include "vehsound.h"', level)
        for call in ("vehsound_load(map_file(\"sfx/vehsfx.bin\")", "vehsound_update(", "vehsound_shutdown()", "vehsound_set_paused(1)", "vehsound_set_paused(0)"):
            self.assertIn(call, level, call)
        self.assertLess(level.index("vehsound_shutdown();"), level.index("    sfx_shutdown();\n    if(campaign_mode && paused!=1)"))   # before the clips unload
        campaign = level.index("const int vs_ok = vehsound_load(map_file")   # the campaign's load (FIREFIGHT's engine loops come first: 9c FFVSND, tests/test_firefight_vehicles.py)
        self.assertLess(level.index("ambient_init(name"), campaign)                                                        # after ambient: a map that overfills sound RAM loses vehicles first


@unittest.skipUnless((A30 / "sfx" / "vehsfx.bin").exists() and (A30 / "vehicles.json").exists() and (A30 / "sfx" / "sfx_index.bin").exists(),
                     "a30 vehicle audio not built (python tools/assets/build_map.py --map a30 --only vehicle-audio,sfx)")
@unittest.skipUnless(INVADER, invader_defs.REASON)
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
        n = len(self.paths)                                                                       # the vehicle rows first, then the machine types (version 3)
        self.assertGreater(len(self.bank["types"]), n)
        self.assertEqual([t["vehicle_type"] for t in self.bank["types"][:n]], [t["vehicle_type"] for t in self.veh["model"]["types"]])
        self.assertTrue(all(t["vehicle_type"] == va.MACHINE for t in self.bank["types"][n:]))
        self.assertEqual({m["type"] for m in self.bank["machines"]}, set(range(n, len(self.bank["types"]))))

    def test_every_lsnd_attachment_of_the_flown_vehicles_is_there_with_its_function(self):
        want = {r"vehicles\warthog\warthog": [2], r"vehicles\banshee\banshee": [3, 2], r"vehicles\pelican\pelican": [2, 0, 1],
                r"vehicles\c_dropship\c_dropship": [2], r"vehicles\lifepod_entry\lifepod_entry": [-1], r"vehicles\lifepod\lifepod": []}
        for path, functions in want.items():
            self.assertEqual([a["function"] for a in self.atts_of(path)], functions, path)
        n = len(self.paths)
        self.assertEqual(sum(t["att_count"] for t in self.bank["types"][:n]), 8)
        self.assertEqual(sum(1 for a in self.bank["atts"] if a["loop"] < 0), 0)                  # every attachment has a clip
        self.assertTrue(all(a["tier"] == 3 for t in self.bank["types"][:n] for a in self.bank["atts"][t["att_first"]:t["att_first"] + t["att_count"]]))   # vehicle_engine
        by_path = {a["type"] + "|" + a["lsnd"]: a for a in self.report["attachments"]}
        self.assertIn(r"vehicles\c_dropship\c_dropship|sound\sfx\vehicles\covydrop", by_path)
        self.assertEqual(by_path[r"vehicles\c_dropship\c_dropship|sound\sfx\vehicles\covydrop"]["skipped_tracks"], 1)   # covydrop2 is left out
        self.assertEqual(by_path[r"vehicles\warthog\warthog|sound\sfx\vehicles\warthog_7_engine"]["skipped_tracks"], 1)

    def test_the_clips_fit_the_aica_loop_counter_and_the_stereo_wind_is_mono(self):
        entries = [e for b in self.blocks if b["name"].startswith(va.BLOCK_LOOP) for e in b["entries"]]
        self.assertGreaterEqual(len(entries), 8 + 4)                                                # the vehicles' eight and the machines' (a30: bridge, beam emitter, computers)
        for e in entries:
            self.assertEqual(e["channels"], 1)
            self.assertLessEqual(e["samples"], 65534)
            self.assertEqual(e["offset"] % 32, 0)
            self.assertTrue(e["loop"])
        self.assertLessEqual({1349, 1491, 1493, 1639, 1641, 1643, 1661, 1707}, {e["tag"] for e in entries})
        wind = next(e for e in entries if e["tag"] == 1641)                                        # pelican_wind: a stereo pair in the tag
        self.assertEqual(wind["channels"], 1)
        covy = next(e for e in entries if e["tag"] == 1661)                                        # covydrop: 116448 samples in the tag
        self.assertEqual((covy["rate"], covy["samples"]), (7350, 65528))
        self.assertLessEqual(sum(e["size"] for e in entries), 300 * 1024)                          # 194 KB of vehicle loops + 98 KB of machine loops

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
            self.assertLess(row["floor"], areas["runtime_budget_bytes"], area)   # R1: the floor fits; a yield block that does not fit is refused (sfx.c make_room), so floor + yield may pass the budget; the boot's "SFX block ... NOT loaded" rows are the gate on what is lost (F-A30-AICA-YIELD)
        self.assertLess(max(self.report["resident_bytes_per_area"].values()), 320 * 1024)         # the vehicle and machine loops, one area


@unittest.skipUnless(INVADER, invader_defs.REASON)
class RuntimeFloorTests(unittest.TestCase):
    def test_every_baked_floor_leaves_the_lazy_headroom(self):
        headroom = int(re.search(r"#define AICA_LAZY_HEADROOM \((\d+)u \* 1024u\)", (ROOT / "src" / "level.c").read_text(encoding="utf-8")).group(1)) * 1024
        reports = sorted((ROOT / "assets_build").glob("*/sfx/sfx_areas.json"))
        if not reports:
            self.skipTest("no sfx bake")
        for path in reports:
            report = json.loads(path.read_text())["report"]
            for area, row in report.get("runtime", {}).items():
                self.assertLessEqual(row["floor"] + headroom, report["runtime_budget_bytes"], area)   # src/level.c: the yield loads under this headroom, sfx.c make_room stops at the budget


A10 = ROOT / "assets_build" / "a10"
A50 = ROOT / "assets_build" / "a50"


@unittest.skipUnless((A10 / "sfx" / "vehsfx.bin").exists() and (A50 / "sfx" / "vehsfx.bin").exists() and (A10 / "vehicle_audio" / "vehicle_audio_report.json").exists(),
                     "machine loops not built (python tools/assets/vehicle_audio.py --map a10 / a50)")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class MachineBakeTests(unittest.TestCase):
    """docs/archive/audio/AUDIO.md "Machine and control loops": the lsnd attachments of the machines and controls the scenario places."""
    def machine_types(self, name):
        bank = va.unpack((ROOT / "assets_build" / name / "sfx" / "vehsfx.bin").read_bytes())
        return bank, [t for t in bank["types"] if t["vehicle_type"] == va.MACHINE]

    def test_a10_has_no_vehicle_rows_and_four_machine_types(self):
        bank, machines = self.machine_types("a10")
        self.assertEqual((len(bank["types"]), len(machines), len(bank["machines"])), (4, 4, 4))                 # klaxon, airlock, blast door, shield generator
        self.assertEqual(sorted(a["tier"] for a in bank["atts"]), [1, 2, 2, 2])                                  # device machinery 1, device door 2
        by_mode = sorted(tuple(m[2] for m in t["modes"]) for t in machines)
        self.assertIn((5, 4, 4, 0), by_mode)                                                                     # a door: locked, change in position twice
        self.assertIn((1, 1, 1, 0), by_mode)                                                                     # the klaxon: power
        doors = [bank["atts"][t["att_first"]] for t in machines if tuple(m[2] for m in t["modes"]) == (5, 4, 4, 0)]
        self.assertEqual({a["function"] for a in doors}, {1})                                                    # b in = the door's change in position, off with function 2
        self.assertTrue(all(a["loop"] >= 0 and a["marker"] == -1 and a["max_dist"] == 5.0 for a in bank["atts"]))
        self.assertEqual([r["type"] for r in bank["machines"]], [0, 1, 2, 3])
        self.assertEqual([t["att_count"] for t in bank["types"]], [1, 1, 1, 1])
        self.assertTrue(all(s["tag"] == va.NONE32 for s in bank["shots"]))

    def test_the_machine_loops_are_mono_playable_blocks_of_the_areas_with_placements(self):
        blocks = json.loads((A10 / "sfx" / va.SIDE_FILE).read_text())["blocks"]
        loops = [e for b in blocks if b["name"].startswith(va.BLOCK_LOOP) for e in b["entries"]]
        self.assertEqual(len(loops), 4)
        self.assertTrue(all(e["channels"] == 1 and e["samples"] <= 65534 and e["loop"] and e["offset"] % 32 == 0 for e in loops))
        self.assertLess(max(json.loads((A10 / "vehicle_audio" / "vehicle_audio_report.json").read_text())["resident_bytes_per_area"].values()), 64 * 1024)

    def test_a50_holo_loops_are_always_on_and_the_prison_door_follows_its_motion(self):
        bank, machines = self.machine_types("a50")
        n = len(bank["types"]) - len(machines)
        self.assertEqual(len(machines), 6)                                                                       # holo control / dual / command / map / sphere, prison door
        self.assertGreater(n, 0)                                                                                 # the vehicles come first
        atts = [bank["atts"][t["att_first"]] for t in machines]
        self.assertEqual(sorted(a["function"] for a in atts), [-1, -1, -1, -1, -1, 1])
        self.assertTrue(all(a["tier"] == 2 for a in atts))                                                       # device_door class
        for t in machines:
            for f in bank["fns"][t["fn_first"]:t["fn_first"] + t["fn_count"]]:
                self.assertEqual(f["wave"], 0)                                                                   # the shader functions (noise, jitter, cosine) are inert rows


@unittest.skipUnless(INVADER, invader_defs.REASON)
class RuntimeTests(unittest.TestCase):
    def test_vehsound_on_the_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as d:
            tmp = Path(d)
            write_fixture(tmp / "fx")
            exe = tmp / "vehsound_test.exe"
            subprocess.run([cc, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/vehsound_test.c"), str(ROOT / "src/vehicle.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe), "fx"], capture_output=True, text=True, cwd=tmp)
            self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
            self.assertIn("vehsound_test: ok", out.stdout)


@unittest.skipUnless(INVADER, invader_defs.REASON)
class HornBakeTests(unittest.TestCase):
    """Halo: DCE DEPARTURE, the Warthog horn (tools/assets/vehicle_audio.py horn_clips): the Halo 2 clips of the user's own disc, AICA ADPCM. The clip
    tests read the disc's shared.map and skip without one (the repo has no Halo 2 data); the no-disc path is always tested."""

    def test_no_halo2_map_means_no_horn_and_one_line(self):
        import h2map
        from io import StringIO
        from contextlib import redirect_stdout
        saved = h2map.MAP_DIRS
        with tempfile.TemporaryDirectory() as d:
            h2map.MAP_DIRS = [Path(d)]
            try:
                buf = StringIO()
                with redirect_stdout(buf):
                    self.assertIsNone(va.horn_shared_map())
            finally:
                h2map.MAP_DIRS = saved
        lines = [ln for ln in buf.getvalue().splitlines() if ln.strip()]
        self.assertEqual(len(lines), 1)
        self.assertIn("no horn", lines[0])

    def test_an_unreadable_map_is_no_horn_not_an_error(self):
        with tempfile.TemporaryDirectory() as d:
            bad = Path(d) / "shared.map"
            bad.write_bytes(b"not a halo 2 map")
            from io import StringIO
            from contextlib import redirect_stdout
            buf = StringIO()
            with redirect_stdout(buf):
                self.assertIsNone(va.horn_clips(bad, Path(d)))
            self.assertIn("the game runs with no horn", buf.getvalue())

    def test_the_block_name_and_tags_fit_the_sfx_index(self):
        for block in (va.HORN_LOOP_BLOCK, va.HORN_IN_BLOCK):
            self.assertRegex(block, r"^[a-z0-9_]{1,15}$")
        self.assertEqual(va.HORN_TAG_BASE & 0xFFFF, 0)
        self.assertNotEqual(va.HORN_TAG_BASE, 0x4F560000)   # h2snd's outpost voices
        self.assertEqual(len(va.HORN_SNDS), 2)
        for snd in va.HORN_SNDS:
            self.assertTrue(snd.startswith(r"sound\vehicles\warthog\warthog_horn\horn_loop" + "\\"), snd)

    def test_adpcm_roundtrip_sanity_on_the_real_clips(self):
        import h2map
        found = h2map.find_map("shared.map")
        if found is None:
            self.skipTest("no Halo 2 shared.map extracted (HALO2_XISO): the horn clips are not checked")
        with tempfile.TemporaryDirectory() as d:
            clips = va.horn_clips(found, Path(d))
        self.assertIsNotNone(clips)
        seconds = [c["samples"] / c["rate"] for c in clips]
        self.assertAlmostEqual(seconds[0], 0.24, delta=0.03)     # the "in" clip, 6048 B at 44100 Hz
        self.assertAlmostEqual(seconds[1], 2.05, delta=0.05)     # the loop, 50760 B at 44100 Hz
        for c in clips:
            self.assertEqual(c["rate"], va.HORN_RATE)
            self.assertGreater(len(c["data"]), c["samples"] // 3)   # 4 bit ADPCM: about half a byte a sample
            self.assertLess(len(c["data"]), c["samples"])


if __name__ == "__main__":
    unittest.main()
