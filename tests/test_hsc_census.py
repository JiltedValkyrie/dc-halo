"""HSC census tool (vehicles spec P-A1): fixture scripts for the rules, the real a30 data for the numbers the spec quotes.

The tool is read-only; the real-data tests skip (never pass) when `assets_build/a30/campaign` is absent.
"""
import json
import os
from pathlib import Path
import struct
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import convert_campaign as cc
import hsc_census as hc

A30 = ROOT / "assets_build/a30/campaign"
NONE = cc.NONE


class Builder:
    """Nested lists -> hs nodes. ['op', args...]; numbers are reals, bools booleans, ('ref', type, data) a typed literal,
    ('script', index, 'name', args...) a call of a script by index (node flags 2), ('obj', index) an object name literal."""
    def __init__(self):
        self.nodes, self.counter = [], 1000

    def new(self):
        self.counter += 1
        return self.counter

    def build(self, x):
        d = self.new()
        if isinstance(x, bool):
            self.nodes.append({"datum": d, "flags": 9, "next": NONE, "type_id": 5, "data": int(x), "index_union": 5})
        elif isinstance(x, (int, float)):
            self.nodes.append({"datum": d, "flags": 9, "next": NONE, "type_id": 6, "data": struct.unpack("<I", struct.pack("<f", x))[0], "index_union": 6})
        elif isinstance(x, tuple) and x[0] == "ref":
            self.nodes.append({"datum": d, "flags": 9, "next": NONE, "type_id": x[1], "data": x[2], "index_union": 0})
        elif isinstance(x, tuple) and x[0] == "obj":
            self.nodes.append({"datum": d, "flags": 9, "next": NONE, "type_id": 43, "data": x[1], "index_union": 0})
        else:
            script = isinstance(x, tuple) and x[0] == "script"
            parts = list(x[2:]) if script else list(x[1:])
            text = x[2] if script else x[0]
            args = [self.build(a) for a in (parts[1:] if script else parts)]
            child = self.new()
            node = {"datum": d, "flags": 2 if script else 0, "child": child, "index_union": x[1] if script else 0, "next": NONE}
            self.nodes.append(node)
            self.nodes.append({"datum": child, "flags": 1, "text": text, "next": args[0] if args else NONE})
            by = {n["datum"]: n for n in self.nodes}
            for a, b in zip(args, args[1:]):
                by[a]["next"] = b
            self.calls.append((text, d, args))
        return d

    def script(self, name, body):
        self.calls = []
        root = self.build(body)
        return {"category": "script", "index": 0, "root": root, "name": name,
                "calls": [{"node": d, "name": n, "arguments": a, "script_call": False} for n, d, a in self.calls]}


def fixture(scripts, vehicles=(("jeep", 0), ("pelican_a", 1), ("pelican_b", 1), ("bean", 0)), extra_names=("grunt",)):
    """scripts: ordered {name: (type, body)}. Vehicles: (object name, palette index); palette = warthog, pelican."""
    names = [{"name": n, "object type": "vehicle", "object index": i} for i, (n, _) in enumerate(vehicles)]
    names += [{"name": n, "object type": "biped", "object index": 0} for n in extra_names]
    inv = {"object names": names, "vehicles": [{"type": t, "name": i, "not placed": 1} for i, (_, t) in enumerate(vehicles)],
           "vehicle palette": [{"name": {"path": "vehicles\\warthog\\warthog"}}, {"name": {"path": "vehicles\\pelican\\pelican"}}],
           "scripts": [{"name": n, "script type": t, "return type": "void", "parameters": []} for n, (t, _) in scripts.items()],
           "globals": [], "trigger volumes": [], "encounters": []}
    builder = Builder()
    expressions = [builder.script(n, body) for n, (_, body) in scripts.items()]
    for e in expressions:
        e["calls"] = list(e["calls"])
    entry = [i for i, (_, (t, _)) in enumerate(scripts.items()) if t in ("startup", "continuous")]
    data = {"expressions": expressions, "nodes": builder.nodes, "automatic_entrypoints": entry}
    return hc.Census(inv, data)


def idx(scripts, name):
    return list(scripts).index(name)


class FixtureRules(unittest.TestCase):
    def test_rejected_predicate_and_action_are_recorded_not_raised(self):
        scripts = {"a": ("startup", ["begin", ["bogus_action", 1.0], ["if", ["bogus_pred"], ["sleep", 1.0]]])}
        c = fixture(scripts)
        table = c.rejection_table()
        self.assertEqual({"bogus_action": "action", "bogus_pred": "predicate"}, {k: next(iter(v["kinds"])) for k, v in table.items()})
        self.assertEqual(["a"], c.scripts_with_rejection())

    def test_gated_wait_polarity(self):
        # (sleep_until pred) proceeds; (sleep_until (not pred)) proceeds; a comparison against a rejected value uses the table constant 0
        scripts = {"a": ("startup", ["begin",
                                      ["sleep_until", ["bogus_pred"], 1.0],
                                      ["sleep_until", ["not", ["bogus_pred"]], 1.0],
                                      ["sleep_until", ["not", ["not", ["bogus_pred"]]], 1.0],
                                      ["sleep_until", ["<", 0.0, ["bogus_value"]], 1.0],
                                      ["sleep_until", ["<", 0.0, ["bogus_value"]], 1.0, 90.0],
                                      ["sleep_until", ["or", ["bogus_pred"], ["game_all_quiet"]], 1.0]])}
        waits, partial = fixture(scripts).gated_waits()
        self.assertEqual([True, True, True, False, False], [w["passes"] for w in waits])
        self.assertEqual([False, False, False, True, False], [w["deadlock_risk"] for w in waits])
        self.assertEqual(90.0, waits[4]["timeout"])
        self.assertEqual({"a": 1}, dict(partial))   # the `or` with a supported predicate is partly rejected only

    def test_single_create_is_one_vehicle(self):
        s = {"a": ("startup", ["begin", ["object_create", ("obj", 0)], ["object_create", ("obj", 0)]])}
        r = fixture(s).vehicle_routes()
        self.assertEqual(1, r["routes"]["a"]["total"])   # create on a live name is a no-op (object_new_from_scenario)
        self.assertEqual(["jeep"], r["routes"]["a"]["survivors"])

    def test_destroy_and_delete_end_a_vehicle(self):
        s = {"a": ("startup", ["begin",
                               ["object_create", ("obj", 1)], ["object_create", ("obj", 2)],
                               ["object_destroy", ("obj", 1)],
                               ["object_create", ("obj", 0)],
                               ["recording_play_and_delete", ("obj", 2), ("ref", 15, 0)]])}
        r = fixture(s).vehicle_routes()["routes"]["a"]
        self.assertEqual(2, r["total"])                       # pelican_a + pelican_b, then pelican_b + jeep: never 3
        self.assertEqual({"pelican": 2, "warthog": 1}, r["peak"])
        self.assertEqual(["jeep"], r["survivors"])            # pelican_b left with its recording at the end of the thread

    def test_branches_take_the_max_and_union(self):
        s = {"a": ("startup", ["begin", ["if", ["game_all_quiet"],
                                         ["begin", ["object_create", ("obj", 0)], ["object_create", ("obj", 3)]],
                                         ["object_create", ("obj", 1)]]])}
        r = fixture(s).vehicle_routes()["routes"]["a"]
        self.assertEqual(2, r["total"])
        self.assertEqual({"bean", "jeep", "pelican_a"}, set(r["survivors"]))

    def test_wake_runs_the_child_from_the_callers_live_set(self):
        scripts = {"main": ("startup", None), "child": ("dormant", None)}
        order = list(scripts)
        scripts["main"] = ("startup", ["begin", ["object_create", ("obj", 0)], ["wake", ("ref", 10, idx(order, "child"))],
                                       ["object_create", ("obj", 3)]])
        scripts["child"] = ("dormant", ["begin", ["object_create", ("obj", 1)], ["recording_play_and_delete", ("obj", 1), ("ref", 15, 0)]])
        c = fixture(scripts)
        r = c.vehicle_routes()["routes"]["main"]
        self.assertEqual(2, r["total"])   # jeep + pelican_a while the child runs; pelican_a left with the child, then jeep + bean
        self.assertEqual({"bean", "jeep"}, set(r["survivors"]))
        loose = c.vehicle_routes(children_finish=False)["routes"]["main"]
        self.assertEqual(3, loose["total"])   # the child's pelican_a stays until the caller's thread ends
        self.assertEqual({"bean", "jeep"}, set(loose["survivors"]))   # a top-level thread end still deletes

    def test_wake_recursion_is_cut(self):
        scripts = {"main": ("startup", None), "loop": ("dormant", None)}
        order = list(scripts)
        scripts["main"] = ("startup", ["wake", ("ref", 10, idx(order, "loop"))])
        scripts["loop"] = ("dormant", ["begin", ["object_create", ("obj", 0)], ["wake", ("ref", 10, idx(order, "loop"))]])
        self.assertEqual(1, fixture(scripts).vehicle_routes()["routes"]["main"]["total"])

    def test_static_script_is_inlined(self):
        scripts = {"main": ("startup", None), "helper": ("static", ["object_create", ("obj", 0)])}
        order = list(scripts)
        scripts["main"] = ("startup", ["begin", ["helper_call_marker"], ("script", idx(order, "helper"), "helper")])
        self.assertEqual(["jeep"], fixture(scripts).vehicle_routes()["routes"]["main"]["survivors"])

    def test_placements_by_type(self):
        c = fixture({"a": ("startup", ["sleep", 1.0])})
        rows = c.vehicle_placements()
        self.assertEqual((2, 2), (rows["warthog"]["count"], rows["pelican"]["count"]))
        self.assertEqual(["jeep", "bean"], rows["warthog"]["names"])

    def test_dump_resolves_names(self):
        c = fixture({"a": ("startup", ["begin", ["object_create", ("obj", 0)]])})
        text = "\n".join(c.dump("a"))
        self.assertIn("(object_create @jeep)", text)


@unittest.skipUnless((A30 / "inventory.json").is_file() and (A30 / "scripts.json").is_file(), "assets_build/a30/campaign not built")
class RealA30(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.before = {p.name: p.stat().st_mtime_ns for p in A30.iterdir()}
        cls.census = hc.load("a30")
        cls.routes = cls.census.vehicle_routes()

    def test_tool_wrote_nothing(self):
        self.assertEqual(self.before, {p.name: p.stat().st_mtime_ns for p in A30.iterdir()})

    def test_vehicle_placements(self):
        rows = self.census.vehicle_placements()
        self.assertEqual({"warthog": 4, "banshee": 4, "pelican": 4, "c_dropship": 14, "lifepod_entry": 5, "lifepod": 0},
                         {k: v["count"] for k, v in rows.items()})
        self.assertEqual(31, sum(v["not_placed"] for v in rows.values()))   # every a30 vehicle is script-created
        self.assertEqual(31, sum(v["named"] for v in rows.values()))
        self.assertEqual({"jeep", "jeep2", "jeep3", "test_jeep_2"}, set(rows["warthog"]["names"]))

    def test_every_op_is_counted_once(self):
        usage = self.census.scripts["function_usage"]
        counts = self.census.op_counts()
        self.assertEqual({k: v for k, v in usage.items()}, {k: counts[k] for k in usage})
        self.assertEqual(148, len(usage))

    def test_vehicle_ops_counts_the_spec_quotes(self):
        c = self.census
        self.assertEqual(16, c.object_targets("object_create")["vehicle:c_dropship"])
        self.assertEqual(8, c.object_targets("object_create")["vehicle:warthog"])
        # 25 object_destroy calls: 8 vehicles (pelican 3, banshee 2, lifepod_entry 3), 17 other objects
        destroy = c.object_targets("object_destroy")
        self.assertEqual(8, sum(v for k, v in destroy.items() if k.startswith("vehicle:")))
        self.assertEqual(25, sum(destroy.values()))
        self.assertEqual(29, c.object_targets("vehicle_test_seat_list")["vehicle:warthog"])
        self.assertEqual(96, c.object_targets("vehicle_unload")["vehicle:c_dropship"])

    def test_the_warthog_exists_only_after_the_six_first_waves(self):
        """mission_first creates `jeep` after wave 6 has been woken and its gate global was waited on (the spec hypothesis)."""
        text = self.census.dump("mission_first")
        flat = [l.strip() for l in text]
        create = flat.index("(object_create @jeep)")
        for n in range(1, 7):
            self.assertIn(f"(wake #mission_first_wave_{n})", flat[:create], n)
            self.assertIn(f"$global_first_wave_{n}", " ".join(flat[:create]), n)
        # and no other script creates it
        creators = [e["name"] for e in self.census.scripts["expressions"]
                    for call in e["calls"] if call["name"] == "object_create" and self.census.object_arg(call["arguments"][0]) == "jeep"]
        self.assertEqual(["mission_first"], creators)

    def test_peak_concurrency_and_vehicle_max(self):
        self.assertEqual(["mission_a30"], [n for n, r in self.routes["routes"].items() if r["total"]])
        self.assertEqual(8, self.routes["worst_case_peak"])
        loose = self.census.vehicle_routes(children_finish=False)
        self.assertGreater(loose["worst_case_peak"], self.routes["worst_case_peak"])
        self.assertEqual({"jeep", "jeep2", "jeep3", "mid_banshee_1", "mid_banshee_2", "pass_banshee_1", "pass_banshee_2"},
                         set(self.routes["routes"]["mission_a30"]["survivors"]))
        if (ROOT / "docs/archive/feature/VEHICLES_SPEC.md").exists():
            spec = (ROOT / "docs/archive/feature/VEHICLES_SPEC.md").read_text(encoding="utf-8")
            self.assertIn(f"#define VEHICLE_MAX {self.routes['worst_case_peak'] + 2} ", spec)   # measured peak + 2, as the spec says

    def test_gated_wait_list(self):
        waits, partial = self.census.gated_waits()
        got = sorted((w["script"], tuple(w["rejected"]), w["passes"], w["deadlock_risk"]) for w in waits)
        # P-A4 made game_safe_to_save / game_safe_to_speak, ai_living_fraction and device_group_get real predicates: the 12 waits they gated are no longer
        # made only of skipped predicates, and the one DEADLOCK RISK row (mission_cave) is gone. P-B5 made vehicle_test_seat_list of a Warthog real: objective_cave
        # now really waits for the player to sit in the jeep (the Pelican seat tests of the extraction scripts stay skipped, but sit in `or`s, not in these waits)
        expected = sorted([
            ("tutorial_sniper", ("unit_has_weapon_readied",), True, False),
            # the second tutorial_sniper wait is no longer all-rejected: night vision is a real predicate (the census has no tag index, so weapon_readied still lists as rejected here)
            # work item E made ai_going_to_vehicle real (CAMP_P_VEH_GOING): the four `(= 0 (ai_going_to_vehicle @pelican))` waits of mission_first / _cliff / _rubble / _river wait for the
            # real boarding now and are not gated waits any more
        ])
        self.assertEqual(expected, got)
        self.assertEqual([], sorted({w["script"] for w in waits if w["deadlock_risk"]}))   # P-A4: device_group_get is real

    def test_rejected_op_classes(self):
        table = self.census.rejection_table()
        self.assertEqual([], sorted(op for op, row in table.items() if row["class"] == "unclassified"), "classify every new op")
        self.assertNotIn("vehicle_unload", table)   # P-C3: the 96 unloads of the dropship squads are real (CAMP_VEH_UNLOAD)
        # P-A2: begin_random compiles, so it is no longer rejected; #359: all 12 sites (8 children each) get OpenCE's random order (CAMP_P_RANDOM_PICK), no in-order fallback is left
        self.assertNotIn("begin_random", table)
        self.assertEqual([], [a for a in self.census.compiler.audit if a["operation"] == "begin_random"])
        self.assertEqual(12, self.census.compiler.random_sites)
        self.assertEqual(set(), {op for op in table if op in self.census.script_info})   # no static is skipped any more: cutscene_intro plays since P-C5 (F3), cutscene_bridge is a baked scene since C3
        self.assertNotIn("volume_test_objects", table)   # P-B5: the 27 tests over a named Warthog are real predicates (CAMP_P_VEH_IN_VOLUME)
        self.assertNotIn("vehicle_test_seat_list", table)   # P-C2: the Pelican riders (p-riderlf / p-riderrf of the three extraction scripts) are real predicates too
        # conversations 32..58 were past the 32 slot status table (P-A1: 28 call sites, 26 indices); P-A3 raised it to 64, so none is rejected now
        self.assertNotIn("ai_conversation", table)
        self.assertEqual(64, cc.MAX_CONVERSATIONS)

    def test_census_waits_are_the_compilers_own_gated_list(self):
        """The census model of the D1 rule and the compiler's recorded decisions agree on which waits proceed and which could deadlock."""
        waits, _ = self.census.gated_waits()
        ours = sorted((w["script"], w["passes"], w["deadlock_risk"]) for w in waits)
        theirs = sorted((w["script"], w["passes"], w["deadlock_risk"]) for w in self.census.compiler.gated)
        self.assertEqual(ours, theirs)

    def test_json_report_round_trips(self):
        data = json.loads(json.dumps(hc.as_json(self.census), default=sorted))
        self.assertEqual(8, data["vehicle_routes"]["worst_case_peak"])
        self.assertIn("rejected", data)


if __name__ == "__main__":
    unittest.main()
