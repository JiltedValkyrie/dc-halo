#!/usr/bin/env python3
"""Read-only HSC census of a campaign map (vehicles spec phase P-A1, docs/archive/feature/VEHICLES_SPEC.md).

Runs the REAL `convert_campaign.Compiler` in its skip-and-log mode (`strict=False`, vehicles spec phase P-A2) over every script of
`assets_build/<map>/campaign` and prints:

* per-op counts, and which ops the compiler skips (D3 table input);
* the vehicle placements by type (inventory.json, the `.sc` vehicle block);
* the peak number of concurrently created vehicles per type along each route (model below);
* every `sleep_until` whose condition is made only of skipped predicates, and what the single D1 polarity rule does to it.

It never writes a file. P-A1 measured with a subclass of the then strict compiler; P-A2 made the mode real (the same skips are what
`convert_campaign.py --map a30 --dry-run` reports), so this tool is now a thin reader of the compiler's own skip log. Static scripts are
compiled where they are called (inlined), not as roots, so a helper's skipped op counts once per call site.

OpenCE tie-in (what the model assumes, each from OpenCE `hs/hs_runtime.c`, `objects/objects.c`, `cutscene/recorded_animations.c`):
* `hs_wake`: a woken script starts running in its own thread beside the caller (no queue).
* `object_new_from_scenario` + `object_name_list_lookup`: `object_create` on a name whose object is live is a no-op.
* `recorded_animation_play_and_delete`: the object is deleted when the recording ends.

Route model (a measured upper-ish estimate, not a simulation of time; every number it prints is labelled with it):
  - a route is an automatic entry point (startup or continuous script) and everything it wakes or calls;
  - statements run in order; `if` branches start from the same live set and their effects are merged (union of survivors, max of peaks);
  - `object_create` adds a vehicle name to the live set, `object_destroy` removes it, `recording_play_and_delete` removes it when the
    enclosing script thread ends (the recording length is not known offline, so it counts as live until then);
  - `wake X` runs X from the current live set: the peak while X runs is counted, afterwards the live set is the caller's plus the
    vehicles X leaves alive (X is assumed to finish before the caller's next create; a long-running child therefore UNDER-counts
    what it overlaps, and a short-lived one is over-counted by its survivors only);
  - static scripts are inlined at the call site; recursion is cut.
The headline figure `worst_case_peak` adds, to the peak of the busiest route, the vehicles that the OTHER routes leave alive for good
(banshees, jeeps): the routes can run in any order, so this is the worst order.
"""
import argparse
import collections
import json
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import campaign_maps
import convert_campaign as cc
import halotags as ht

NONE = cc.NONE
LOGIC = ("and", "or")
COMPARE_ARITH = ("=", "!=", "<", "<=", ">", ">=", "+", "-", "*", "max")
VEHICLE_OBJECT_TYPE = "vehicle"
OBJECT_NAME_TYPES = (23,) + tuple(range(36, 44))   # hs value types whose datum is a scenario object name index (checked against the name table)

# The D3 classes of docs/archive/feature/VEHICLES_SPEC.md plus the D12 vehicle ops, by op name. Not a decision, a label for the table; an op
# that is not here is printed as "unclassified" so a new a30 op can never hide.
CLASS = {}
for _op in ("switch_bsp", "ai_free_units", "ai_erase_all", "game_safe_to_save", "game_safe_to_speak", "device_group_get",
            "volume_teleport_players_not_inside"):
    CLASS[_op] = "implement now (runtime exists)"
for _op in ("ai_disregard", "ai_maneuver_enable", "ai_living_fraction", "object_set_collideable", "game_time", "camera_time",
            "begin_random"):
    CLASS[_op] = "implement now (new small op)"
# P-A4 implemented the rest of the two classes above; these three stay skipped (spec log 48): the c_dropship collision toggle, the cutscene camera time,
# and the four `ai_disregard` calls on named cutscene objects (setup_dead)
CLASS["object_set_collideable"] = "real since work item F: CAMP_VEH_COLLIDEABLE keeps the vehicle's no-collisions bit (nothing reads it yet: ships have no collision)"
CLASS["camera_time"] = "skip and log (P-A4: cutscene extraction scripts only)"
CLASS["ai_disregard"] = "implemented in P-A4 for ai references; the 4 rejected calls name cutscene objects (setup_dead): skip and log"
CLASS["game_speed"] = "skip and log"
CLASS["unit_has_weapon_readied"] = "real in the build (CAMP_P_WEAPON_READIED, tag path -> WPN_*); this census has no tag index, so it still lists it as rejected"
CLASS["unit_solo_player_integrated_night_vision_is_active"] = "implemented (CAMP_P_NIGHT_VISION, units.c:2432)"
CLASS["damage_object"] = "real since work item F for (player0): CAMP_PLAYER_DAMAGE (the census has no tag index, so it still lists it as rejected); (player1) is a single-player no-op"
for _op in ("activate_team_nav_point_object", "deactivate_team_nav_point_object",
            "cinematic_set_near_clip_distance", "camera_set_first_person",
            "camera_set_relative", "ai_allegiance", "ai_attach", "game_reverted", "list_count", "hud_show_motion_sensor",
            "custom_animation", "cinematic_skip_start_internal", "cinematic_skip_stop_internal", "cinematic_screen_effect_start",
            "cinematic_screen_effect_set_convolution"):
    CLASS[_op] = "skip and log"
for _op in ("object_teleport", "unit_set_enterable_by_player", "vehicle_test_seat_list", "vehicle_riders", "unit_enter_vehicle",
            "unit_exit_vehicle", "vehicle_load_magic", "vehicle_unload", "recording_play", "recording_play_and_delete",
            "recording_play_and_hover", "recording_time", "vehicle_hover", "ai_go_to_vehicle", "ai_going_to_vehicle",
            "objects_attach", "objects_detach", "wake"):
    CLASS[_op] = "vehicle class (D12)"
CLASS["object_destroy"] = "vehicle class (D12); the 4 `cont_*_kill` actor destroys skip and log"
CLASS["volume_test_objects"] = "vehicle class (D12 addition): a named vehicle list (jeep, jeep2, jeep3) in a volume"
CLASS["ai"] = "real since work item F: AI_OP_ACTIVE (OpenCE ai_globals_ai_active, ai.c:556; cutscene scripts only)"
CLASS["ai_conversation"] = "capacity (D2: 64 conversations) and sound durations (real compile has them)"
CLASS["if"] = "cutscene skip body (D3b): `(if (cinematic_skip_start) (cutscene))`"


# (op, index of the argument that names the object): the argument a vehicle shows up in
VEHICLE_OPS = (("object_create", 0), ("object_create_anew", 0), ("object_destroy", 0), ("object_teleport", 0),
               ("unit_set_enterable_by_player", 0), ("unit_enter_vehicle", 0), ("unit_enter_vehicle", 1), ("unit_exit_vehicle", 0),
               ("vehicle_test_seat_list", 0), ("vehicle_riders", 0), ("vehicle_load_magic", 0), ("vehicle_unload", 0),
               ("vehicle_hover", 0), ("recording_play", 0), ("recording_play_and_delete", 0), ("recording_play_and_hover", 0),
               ("recording_time", 0), ("ai_go_to_vehicle", 1), ("ai_going_to_vehicle", 0), ("objects_attach", 0), ("objects_detach", 0),
               ("object_set_collideable", 0), ("volume_test_objects", 1), ("volume_test_objects_all", 1))


FakeDurations = cc.DryRunDurations   # every sound has a duration (the real ones need the audio manifest); the census only cares about the call shapes


def census_compiler(inventory, scripts, module):
    """The real compiler in its skip-and-log mode (spec D1, P-A2): what it skips here is exactly what `convert_campaign.py --dry-run` skips."""
    return cc.Compiler(inventory, scripts, FakeDurations(), strict=False, module=module)


class Census:
    def __init__(self, inventory, scripts, module=None):
        self.inv, self.scripts = inventory, scripts
        self.module = module or campaign_maps.load("a30")
        self.compiler = census_compiler(inventory, scripts, self.module)
        self.nodes = self.compiler.nodes
        self.roots = {e["name"]: e for e in scripts["expressions"] if e["category"] == "script"}
        self.script_info = {s["name"]: s for s in inventory["scripts"]}
        self.names = inventory["object names"]
        self.skip_by_script = collections.defaultdict(list)
        self.analysed = []
        self.run()

    # --- compile every script in non-strict mode ---
    def run(self):
        comp = self.compiler
        for s in self.inv["scripts"]:
            name = s["name"]
            if name not in self.roots:
                continue
            if s["return type"] != "void" or s["parameters"] or s["script type"] == "static":
                continue   # a static script (value or procedure) is compiled where it is called: inlined at every call site (P-A2)
            comp.owner = name
            before = len(comp.skips)
            comp.statement(self.roots[name]["root"])
            self.skip_by_script[name] = comp.skips[before:]
            self.analysed.append(name)

    # --- text helpers ---
    def leaf_text(self, n):
        t, d = n["type_id"], n["data"] & 0xffff
        if n["flags"] & 4:
            return "$" + self.inv["globals"][d]["name"]
        if t in OBJECT_NAME_TYPES and d < len(self.names):
            return "@" + self.names[d]["name"]
        if t == 10 and d < len(self.inv["scripts"]):
            return "#" + self.inv["scripts"][d]["name"]
        if t == 11 and d < len(self.inv["trigger volumes"]):
            return "vol:" + self.inv["trigger volumes"][d]["name"]
        if t == 6:
            return "%g" % struct.unpack("<f", struct.pack("<I", n["data"]))[0]
        if t == 7:
            return str(struct.unpack("<h", struct.pack("<H", d))[0])
        if t == 5:
            return "true" if n["data"] & 0xff else "false"
        if t == 9:
            return '"%s"' % n.get("text")
        return "%d:%s" % (t, n.get("text") or d)

    def show(self, datum):
        name, args, n = self.compiler.parse(datum)
        if name is None:
            return self.leaf_text(n)
        return "(" + " ".join([name] + [self.show(a) for a in args]) + ")"

    def dump(self, script, indent=0, datum=None, out=None):
        """An indented s-expression of a script (the spec's 'decoded script'), names resolved."""
        out = [] if out is None else out
        datum = self.roots[script]["root"] if datum is None else datum
        name, args, _ = self.compiler.parse(datum)
        if name in ("begin", "if", "sleep_until", "begin_random", "and", "or", "not"):
            out.append(" " * indent + "(" + name)
            for a in args:
                self.dump(script, indent + 2, a, out)
            out.append(" " * indent + ")")
        else:
            out.append(" " * indent + self.show(datum))
        return out

    # --- op census ---
    def op_counts(self):
        """Call nodes per function name over every expression (matches the inspector's function_usage)."""
        counts = collections.Counter()
        for e in self.scripts["expressions"]:
            for call in e["calls"]:
                counts[call["name"]] += 1
        return counts

    def rejection_table(self):
        """op -> {uses, rejected, kinds, reasons}; a script call (static) shows as its own op with kind 'script'."""
        uses = self.op_counts()
        table = {}
        for skips in self.skip_by_script.values():
            for s in skips:
                row = table.setdefault(s["op"], {"rejected": 0, "kinds": set(), "reasons": collections.Counter(), "scripts": set()})
                row["rejected"] += 1
                row["kinds"].add(s["kind"] + (" (static script call)" if s["op"] in self.script_info and self.script_info[s["op"]]["script type"] == "static" else ""))
                row["reasons"][s["reason"].split(" at ")[0].split(": ", 1)[-1]] += 1
                row["scripts"].add(s["script"])
        for op, row in table.items():
            row["uses"] = uses.get(op, 0)
            row["class"] = CLASS.get(op, "static script skipped by the map module (D3b)" if op in self.script_info else "unclassified")
        return table

    def scripts_with_rejection(self):
        return sorted(n for n, s in self.skip_by_script.items() if s)

    # --- vehicles ---
    def vehicle_types(self):
        out = []
        for entry in self.inv["vehicle palette"]:
            out.append(entry["name"]["path"].replace("\\", "/").split("/")[-1])
        return out

    def vehicle_placements(self):
        """type name -> {count, not_placed, names (object name table order)}"""
        types = self.vehicle_types()
        rows = {t: {"count": 0, "not_placed": 0, "named": 0, "names": []} for t in types}
        for v in self.inv["vehicles"]:
            row = rows[types[v["type"]]]
            row["count"] += 1
            row["not_placed"] += bool(v["not placed"] & 1)
            if v["name"] != -1 and v["name"] < len(self.names):
                row["named"] += 1
                row["names"].append(self.names[v["name"]]["name"])
        return rows

    def vehicle_name_type(self):
        types = self.vehicle_types()
        out = {}
        for v in self.inv["vehicles"]:
            if v["name"] != -1 and v["name"] < len(self.names):
                out[self.names[v["name"]]["name"]] = types[v["type"]]
        return out

    def object_arg(self, datum):
        n = self.nodes[datum]
        if n["flags"] & 1 and n["type_id"] in OBJECT_NAME_TYPES and not n["flags"] & 4:
            d = n["data"] & 0xffff
            if d < len(self.names):
                return self.names[d]["name"]
        return None

    def object_targets(self, op, arg=0):
        """What the first (or `arg`th) argument of every `op` call names: 'vehicle:<type>', the object type, or 'other:<text>'."""
        vtype = self.vehicle_name_type()
        kinds = {o["name"]: o["object type"] for o in self.names}
        out = collections.Counter()
        for e in self.scripts["expressions"]:
            for call in e["calls"]:
                if call["name"] != op or len(call["arguments"]) <= arg:
                    continue
                datum = call["arguments"][arg]
                name = self.object_arg(datum)
                if name is None:
                    out["other:" + self.show(datum)[:24]] += 1
                else:
                    out[kinds[name] + (":" + vtype[name] if name in vtype else "")] += 1
        return dict(out)

    def vehicle_routes(self, children_finish=True):
        """Peak concurrently created vehicles along each route (module docstring).

        children_finish=False is the loose upper bound: a woken script never ends before its caller does, so the vehicles it
        deletes with `recording_play_and_delete` stay alive until the caller's thread ends too.
        """
        vtype = self.vehicle_name_type()
        comp = self.compiler

        def new_state(live):
            return {"live": set(live), "pending": set(), "peak": collections.Counter(), "total": 0, "peak_set": []}

        def note(state):
            by = collections.Counter(vtype[n] for n in state["live"])
            for t, k in by.items():
                state["peak"][t] = max(state["peak"][t], k)
            if len(state["live"]) > state["total"]:
                state["total"], state["peak_set"] = len(state["live"]), sorted(state["live"])

        def merge(state, other):   # fold a branch/child result into `state`
            for t, k in other["peak"].items():
                state["peak"][t] = max(state["peak"][t], k)
            if other["total"] > state["total"]:
                state["total"], state["peak_set"] = other["total"], other.get("peak_set", [])

        def run(script, live, stack, top=False):
            state = new_state(live)
            note(state)
            walk(self.roots[script]["root"], state, stack + (script,))
            if children_finish or top:
                state["live"] -= state["pending"]   # recording_play_and_delete: gone when the thread ends
                state["pending"] = set()
            return state

        def walk(datum, state, stack):
            name, args, n = comp.parse(datum)
            if name is None:
                return
            if name == "if":
                walk(args[0], state, stack)
                branches = []
                for a in args[1:]:
                    branch = new_state(state["live"]); branch["pending"] = set(state["pending"])
                    walk(a, branch, stack)
                    branches.append(branch)
                for b in branches:
                    merge(state, b)
                    state["live"] |= b["live"]
                    state["pending"] |= b["pending"]
                # no note(): the union is where the branches END UP, they never coexist; later steps count the union live set
            elif name in ("object_create", "object_create_anew", "object_destroy"):
                vehicle = self.object_arg(args[0])
                if vehicle in vtype:
                    if name == "object_destroy":
                        state["live"].discard(vehicle)
                    else:
                        state["live"].add(vehicle)
                    note(state)
            elif name == "recording_play_and_delete":
                vehicle = self.object_arg(args[0])
                if vehicle in vtype:
                    state["pending"].add(vehicle)
            elif name == "wake":
                target = self.inv["scripts"][self.nodes[args[0]]["data"] & 0xffff]["name"]
                if target in self.roots and target not in stack:
                    child = run(target, state["live"], stack)
                    merge(state, child)
                    state["live"] = set(child["live"])   # the child started from our live set, so ours is in it unless it destroyed one
                    state["pending"] |= child["pending"]   # empty unless children_finish is False
                    note(state)
            elif name in self.script_info and self.script_info[name]["script type"] == "static" and name in self.roots and name not in stack:
                walk(self.roots[name]["root"], state, stack + (name,))
            else:
                for a in args:
                    walk(a, state, stack)

        routes = {}
        for k in self.scripts["automatic_entrypoints"]:
            name = self.inv["scripts"][k]["name"]
            state = run(name, set(), (), top=True)
            routes[name] = {"peak": dict(state["peak"]), "total": state["total"], "peak_set": state["peak_set"], "survivors": sorted(state["live"])}
        survivors = set()
        for r in routes.values():
            survivors |= set(r["survivors"])
        for name, r in routes.items():
            others = set()
            for o, ro in routes.items():
                if o != name:
                    others |= set(ro["survivors"])
            r["others_survivors"] = sorted(others - set(r["survivors"]))
        busiest = max(routes, key=lambda n: routes[n]["total"] + len(routes[n]["others_survivors"]))
        by_type = collections.Counter()
        for n in set(routes[busiest]["survivors"]) | set(routes[busiest]["others_survivors"]):
            by_type[vtype[n]] += 1
        worst = routes[busiest]["total"] + len(routes[busiest]["others_survivors"])
        # the transient peak and the survivors of other routes can be of different types; add per type for the table
        per_type = collections.Counter()
        for t in set(vtype.values()):
            per_type[t] = routes[busiest]["peak"].get(t, 0) + sum(1 for n in routes[busiest]["others_survivors"] if vtype[n] == t)
        return {"routes": routes, "busiest": busiest, "worst_case_peak": worst, "worst_case_by_type": dict(per_type),
                "survivors_all": sorted(survivors)}

    # --- gated waits ---
    def gated_waits(self):
        """sleep_until conditions made ONLY of rejected predicates (and constants), with what the D1 rule does to them.

        A rejected predicate directly under and/or/not is a boolean gate: the rule emits the value that lets the gate pass
        (1 at even `not` depth, 0 at odd depth). Under a comparison or arithmetic it is a value: the table constant 0.
        `passes` evaluates the condition with those values; a wait that does not pass and has no timeout would deadlock.
        """
        comp = self.compiler
        waits, partial = [], collections.Counter()

        def classify(datum):
            """-> (value leaves, rejected leaves); a leaf is a call/global node."""
            name, args, n = comp.parse(datum)
            if name is None:
                return ([("global", datum)] if n["flags"] & 4 else []), []
            if name in LOGIC or name in COMPARE_ARITH or name == "not":
                vals, rej = [], []
                for a in args:
                    v, r = classify(a)
                    vals += v; rej += r
                return vals, rej
            if datum in comp.skipped_nodes:
                return [], [datum]
            return [("call", datum)], []

        def evaluate(datum, parity, direct):
            name, args, n = comp.parse(datum)
            if name is None:
                return comp.constant(datum)
            if name in LOGIC:
                values = [evaluate(a, parity, direct) for a in args]
                return float(all(values)) if name == "and" else float(any(values))
            if name == "not":
                return float(not evaluate(args[0], parity ^ 1, direct))
            if name in COMPARE_ARITH:
                values = [evaluate(a, parity, False) for a in args]
                acc = values[0]
                for v in values[1:]:
                    acc = {"=": float(acc == v), "!=": float(acc != v), "<": float(acc < v), "<=": float(acc <= v), ">": float(acc > v),
                           ">=": float(acc >= v), "+": acc + v, "-": acc - v, "*": acc * v, "max": max(acc, v)}[name]
                return acc
            if datum in comp.skipped_nodes:
                return 0.0 if (parity or not direct) else 1.0
            raise ValueError("not a rejected predicate")

        def scan(datum, script):
            name, args, n = comp.parse(datum)
            if name is None:
                return
            if name == "sleep_until":
                values, rejected = classify(args[0])
                if rejected:
                    timeout = None
                    if len(args) >= 3:
                        try: timeout = comp.constant(args[2])
                        except ValueError: timeout = "expression"
                    row = {"script": script, "node": datum, "condition": self.show(args[0]), "rejected": sorted({comp.parse(r)[0] for r in rejected}),
                           "timeout": timeout, "other_values": len(values)}
                    if not values:
                        row["passes"] = bool(evaluate(args[0], 0, True))
                        row["deadlock_risk"] = (not row["passes"]) and timeout is None
                        waits.append(row)
                    else:
                        partial[script] += 1
            for a in args:
                scan(a, script)

        for script in self.analysed:
            scan(self.roots[script]["root"], script)
        return waits, partial


def load(map_name):
    source = ht.ROOT / "assets_build" / map_name / "campaign"
    inventory = json.loads((source / "inventory.json").read_text())
    scripts = json.loads((source / "scripts.json").read_text())
    return Census(inventory, scripts, campaign_maps.load(map_name))   # the map's own module (a50 prunes globals, a30 and a10 behave as before)


def report(census, map_name):
    lines = [f"HSC census of {map_name}: {len(census.analysed)} void scripts compiled non-strict "
             f"({len(census.inv['scripts']) - len(census.analysed)} static or parameter scripts compiled where they are called)"]
    rejecting = census.scripts_with_rejection()
    lines.append(f"scripts with at least one rejected node: {len(rejecting)} of {len(census.analysed)}")
    counts = census.op_counts()
    lines.append(f"distinct ops: {len(counts)}, call nodes: {sum(counts.values())}")
    table = census.rejection_table()
    lines.append("")
    lines.append("REJECTED OPS (op, node uses in the map, rejected nodes, kind, class)")
    for op, row in sorted(table.items(), key=lambda kv: (-kv[1]["rejected"], kv[0])):
        lines.append(f"  {op:<45} uses {row['uses']:>4}  rejected {row['rejected']:>4}  {'/'.join(sorted(row['kinds'])):<20} {row['class']}")
    lines.append("")
    lines.append("VEHICLE PLACEMENTS (inventory)")
    for t, row in census.vehicle_placements().items():
        lines.append(f"  {t:<14} {row['count']:>3} placed rows, {row['not_placed']:>3} not placed, {row['named']:>3} named")
    routes = census.vehicle_routes()
    lines.append("")
    lines.append("VEHICLE ROUTES (peak concurrently created, route model of hsc_census.py)")
    for name, r in sorted(routes["routes"].items()):
        if r["total"]:
            lines.append(f"  {name:<20} peak {r['total']:>2} {dict(sorted(r['peak'].items()))}  leaves alive: {r['survivors']}")
            lines.append(f"  {'':<20} alive at the peak: {r['peak_set']}")
    lines.append(f"  busiest route: {routes['busiest']}; worst-case peak with the other routes' survivors: {routes['worst_case_peak']} "
                 f"(per-type peaks, not simultaneous: {routes['worst_case_by_type']})")
    loose = census.vehicle_routes(children_finish=False)
    lines.append(f"  loose upper bound (no woken script ends before its caller): {loose['worst_case_peak']}")
    lines.append(f"  VEHICLE_MAX = modelled peak {routes['worst_case_peak']} + 2 = {routes['worst_case_peak'] + 2}")
    lines.append("")
    lines.append("VEHICLE OPS BY TARGET (op[argument index]; object names resolve to their object type, a vehicle to its palette type)")
    for op, arg in VEHICLE_OPS:
        lines.append(f"  {op + ('[%d]' % arg if arg else ''):<32} {census.object_targets(op, arg)}")
    waits, partial = census.gated_waits()
    lines.append("")
    lines.append(f"GATED WAITS: {len(waits)} sleep_until made only of rejected predicates; {sum(partial.values())} more are partly rejected")
    for w in waits:
        lines.append(f"  {w['script']}: {w['condition']}  rejected={w['rejected']} timeout={w['timeout']} passes={w['passes']}" +
                     ("  DEADLOCK RISK" if w["deadlock_risk"] else ""))
    return "\n".join(lines)


def as_json(census):
    table = census.rejection_table()
    routes = census.vehicle_routes()
    waits, partial = census.gated_waits()
    return {
        "scripts_compiled": len(census.analysed),
        "scripts_with_rejection": census.scripts_with_rejection(),
        "op_counts": dict(census.op_counts()),
        "rejected": {op: {"uses": r["uses"], "rejected": r["rejected"], "kinds": sorted(r["kinds"]), "class": r["class"],
                          "scripts": sorted(r["scripts"]), "reasons": dict(r["reasons"])} for op, r in table.items()},
        "vehicle_placements": census.vehicle_placements(),
        "vehicle_routes": routes,
        "vehicle_routes_loose": census.vehicle_routes(children_finish=False),
        "vehicle_ops_by_target": {f"{op}[{arg}]": census.object_targets(op, arg) for op, arg in VEHICLE_OPS},
        "gated_waits": waits,
        "partial_gated_waits": dict(partial),
    }


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--map", default="a30")
    parser.add_argument("--json", action="store_true", help="print the census as JSON instead of the text report")
    parser.add_argument("--dump", action="append", default=[], metavar="SCRIPT", help="print a decoded script (repeatable)")
    args = parser.parse_args(argv)
    census = load(args.map)
    if args.dump:
        for name in args.dump:
            print("== " + name)
            print("\n".join(census.dump(name)))
        return
    if args.json:
        print(json.dumps(as_json(census), indent=1, default=sorted))
    else:
        print(report(census, args.map))


if __name__ == "__main__":
    main()
