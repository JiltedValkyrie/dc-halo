#!/usr/bin/env python3
"""Export campaign evidence from relocated tags.pak; no game/runtime changes.

python tools/assets/inspect_campaign.py --map a10
Outputs local campaign/inventory.json, scripts.json and REPORT.md. These are
inspection artifacts, not a runnable mission or a claim of chronological order.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct

import halotags as ht

NONE = 0xFFFFFFFF
SECTIONS = (
    "object names", "scenery", "scenery palette", "bipeds", "biped palette",
    "vehicles", "vehicle palette", "weapons", "weapon palette", "equipment",
    "equipment palette", "machines", "machine palette", "controls", "control palette",
    "device groups", "player starting locations", "player starting profile",
    "trigger volumes", "bsp switch trigger volumes", "encounters", "command lists",
    "ai conversations", "cutscene flags", "cutscene camera points", "cutscene titles",
    "structure bsps", "references", "scripts", "globals", "source files",
)
EVENT_FUNCTIONS = {
    "sleep_until", "volume_test_objects", "volume_test_object", "wake", "sleep",
    "ai_place", "ai_erase", "ai_kill", "ai_living_count", "ai_command_list",
    "device_set_position", "device_set_power", "device_group_set",
    "switch_bsp", "game_save", "game_save_no_timeout", "game_save_totally_unsafe",
    "cinematic_start", "cinematic_stop", "camera_set", "player_enable_input",
    "sound_impulse_start", "sound_looping_start", "sound_looping_stop",
    "show_hud_help_text", "hud_set_help_text", "game_won", "map_name",
}
NAMED_TYPES = {10: "scripts", 11: "trigger volumes", 12: "cutscene flags",
               13: "cutscene camera points", 14: "cutscene titles", 16: "device groups",
               18: "command lists", 19: "player starting profile", 20: "ai conversations"}


def expression_text(datum, records, inventory, depth=0):
    """Review notation, not recompilable HSC. Keep unknown values explicit."""
    if depth > 48:
        return "<depth-limit>"
    r = records[datum]
    if not r["flags"] & 1:
        child = records[r["child"]]
        name = (inventory["scripts"][r["index_union"]]["name"] if r["flags"] & 2
                else child.get("text", "<unknown-function>"))
        args, nxt = [], child["next"]
        while nxt != NONE:
            args.append(expression_text(nxt, records, inventory, depth + 1))
            nxt = records[nxt]["next"]
        return "(" + " ".join([name, *args]) + ")"
    kind, value = r["type_id"], r["data"]
    if r["flags"] & 4:
        index = value & 0xFFFF
        if index < len(inventory.get("globals", [])):
            return "$" + inventory["globals"][index]["name"]
        return f"<external-global:0x{value:08x}>"
    if kind == 5:
        return "true" if value & 0xFF else "false"
    if kind == 6:
        return repr(struct.unpack("<f", struct.pack("<I", value))[0])
    if kind == 7:
        return str(struct.unpack("<h", struct.pack("<H", value & 0xFFFF))[0])
    if kind == 8:
        return str(struct.unpack("<i", struct.pack("<I", value))[0])
    if "text" in r:
        return json.dumps(r["text"])
    if kind in NAMED_TYPES:
        entries, index = inventory.get(NAMED_TYPES[kind], []), value & 0xFFFF
        if index < len(entries):
            return entries[index]["name"]
    if kind == 17:  # Halo AI datum: scope bits 30..31, sub-index bits 16..23.
        encounter, scope, sub = value & 0xFFFF, value >> 30, (value >> 16) & 0xFF
        entries = inventory.get("encounters", [])
        if encounter < len(entries):
            name = entries[encounter]["name"]
            if scope == 0:
                return name
            children = entries[encounter].get({1: "platoons", 2: "squads"}.get(scope, ""), [])
            if sub < len(children):
                return name + "/" + children[sub]["name"]
    return f"<type={kind},raw=0x{value:08x}>"


def span(data, offset, size, label):
    if offset < 0 or size < 0 or offset + size > len(data):
        raise ValueError(f"{label}: out of bounds ({offset}, {size}, {len(data)})")
    return data[offset:offset + size]


def cstring(data, offset):
    span(data, offset, 1, "string")
    end = data.find(b"\0", offset)
    if end < 0:
        raise ValueError(f"unterminated string at {offset}")
    return data[offset:end].decode("latin-1")


class PackedMap(ht.HaloMap):
    """Use existing schema decoder, with checked blob-relative pointers."""
    def __init__(self, blob, tags):
        self.data, self.by_id = blob, tags

    def a2o(self, address):
        return address

    def decode(self, field, offset):
        kind = field["type"]
        count = field.get("count", 1) * (2 if field.get("bounds") else 1)
        span(self.data, offset, ht.schema().size(kind) * count, field.get("name", kind))
        if kind == "TagReflexive":
            length, pointer = struct.unpack_from("<II", self.data, offset)
            if length:
                span(self.data, pointer, length * ht.schema().struct_size(field["struct"]), "reflexive")
        elif kind == "TagDataOffset":
            length, _, _, pointer = struct.unpack_from("<IIII", self.data, offset)
            if length:
                span(self.data, pointer, length, "tag data")
        return super().decode(field, offset)


def load_scenario(directory):
    index = (directory / "tagindex.bin").read_bytes()
    pak = (directory / "tags.pak").read_bytes()
    if index[:4] != b"DCTI" or pak[:4] != b"DCTG":
        raise ValueError("expected DCTI and DCTG inputs")
    span(index, 0, 8, "index header")
    span(pak, 0, 8, "pack header")
    count = struct.unpack_from("<I", index, 4)[0]
    span(index, 8, count * 12, "index entries")
    tags = {}
    for i in range(count):
        cls, offset, _ = struct.unpack_from("<4sII", index, 8 + i * 12)
        tags[i] = ht.Tag(None, i, cls[::-1].decode("latin-1"), i, cstring(index, offset), 0)
    count = struct.unpack_from("<I", pak, 4)[0]
    span(pak, 8, count * 16, "pack entries")
    scenarios = []
    for i in range(count):
        tag, cls, offset, size = struct.unpack_from("<I4sII", pak, 8 + i * 16)
        span(pak, offset, size, "pack blob")
        if cls == b"rncs":
            if tag not in tags:
                raise ValueError("scenario absent from tag index")
            scenarios.append((tag, pak[offset:offset + size]))
    if len(scenarios) != 1:
        raise ValueError(f"expected one scenario; got {len(scenarios)}")
    tag, blob = scenarios[0]
    span(blob, 0, ht.schema().struct_size("Scenario"), "scenario root")
    return ht.Node(PackedMap(blob, tags), "Scenario", 0), tags[tag], blob


def plain(value):
    if isinstance(value, ht.Node):
        return {k: plain(value[k]) for k in value.keys()}
    if isinstance(value, ht.Dep):
        return {"tag_index": value.id, "class": value.cls, "path": value.path}
    if isinstance(value, ht.Data):
        return {"bytes": value.size, "sha256": hashlib.sha256(value.bytes()).hexdigest()}
    if isinstance(value, (tuple, list)):
        return [plain(v) for v in value]
    return value


class Syntax:
    def __init__(self, data, strings):
        span(data, 0, 56, "syntax header")
        maximum, stride = struct.unpack_from("<HH", data, 32)
        if stride != 20 or (len(data) - 56) % 20:
            raise ValueError("invalid syntax stride/size")
        self.nodes = [struct.unpack_from("<4H3I", data, o) for o in range(56, len(data), 20)]
        if len(self.nodes) > maximum:
            raise ValueError("syntax exceeds declared capacity")
        self.strings = strings

    def get(self, datum):
        datum &= NONE
        if datum == NONE:
            return None
        index, salt = datum & 0xFFFF, datum >> 16
        if index >= len(self.nodes) or not salt or self.nodes[index][0] != salt:
            raise ValueError(f"invalid/stale syntax datum 0x{datum:08x}")
        return self.nodes[index]

    def walk(self, root):
        """Reachable expression nodes, preserving child/next graph, no execution."""
        result, active, done = [], set(), set()
        stack = [(root & NONE, False)]
        while stack:
            datum, leaving = stack.pop()
            if datum == NONE:
                continue
            if leaving:
                active.remove(datum)
                done.add(datum)
                continue
            if datum in active:
                raise ValueError(f"syntax cycle at 0x{datum:08x}")
            if datum in done:
                continue
            node = self.get(datum)
            active.add(datum)
            result.append(datum)
            stack.append((datum, True))
            stack.append((node[4], False))
            if not node[3] & 1:
                stack.append((node[6], False))
        return result

    def record(self, datum):
        salt, union, kind, flags, nxt, string, data = self.get(datum)
        row = dict(datum=datum, slot=datum & 0xFFFF, salt=salt, index_union=union,
                   type_id=kind, flags=flags, next=nxt, string_offset=string, data=data)
        if flags & 1 and kind in (2, 9):
            # Other offsets can be original source positions, NOT string offsets.
            row["text"] = cstring(self.strings, string)
        if not flags & 1:
            row["child"] = data
        return row


def analyze(scenario):
    inventory = {k: plain(scenario[k]) for k in SECTIONS if k in scenario}
    syntax = Syntax(scenario["script syntax data"].bytes(), scenario["script string data"].bytes())
    scripts = inventory["scripts"]
    results, records, all_functions = [], {}, Counter()
    roots = [("script", i, s["root expression index"]) for i, s in enumerate(scripts)]
    roots += [("global", i, g["initialization expression index"]) for i, g in enumerate(inventory["globals"])]
    for category, index, root in roots:
        reached = syntax.walk(root)
        calls, edges, functions = [], set(), Counter()
        for datum in reached:
            row = syntax.record(datum)
            records[datum] = row
            flags = row["flags"]
            if flags & 1:
                if row["type_id"] == 10 and not flags & 4:
                    target = row["data"] & 0xFFFF
                    if target != 0xFFFF:
                        if target >= len(scripts):
                            raise ValueError("script literal index out of bounds")
                        edges.add(target)
                continue
            child = syntax.get(row["child"])
            if child is None:
                raise ValueError("expression missing function child")
            name = cstring(syntax.strings, child[5])
            args, cursor, seen = [], child[4], set()
            while cursor != NONE:
                if cursor in seen:
                    raise ValueError("argument chain cycle")
                seen.add(cursor)
                args.append(cursor)
                cursor = syntax.get(cursor)[4]
            call = dict(node=datum, name=name, arguments=args, script_call=bool(flags & 2))
            if flags & 2:
                target = row["index_union"]
                if target >= len(scripts):
                    raise ValueError("script call index out of bounds")
                call["target"] = target
                call["name"] = scripts[target]["name"]
                edges.add(target)
            else:
                functions[name] += 1
            calls.append(call)
        all_functions.update(functions)
        results.append(dict(category=category, index=index, root=root & NONE,
                            name=inventory["scripts" if category == "script" else "globals"][index]["name"],
                            calls=calls, script_references=sorted(edges), functions=dict(sorted(functions.items())),
                            event_candidates=[c for c in calls if c["name"] in EVENT_FUNCTIONS]))
    switches = []
    volumes, bsps = inventory["trigger volumes"], inventory["structure bsps"]
    for i, switch in enumerate(inventory["bsp switch trigger volumes"]):
        v, a, b = (switch[k] for k in ("trigger volume", "source", "destination"))
        if not (0 <= v < len(volumes) and 0 <= a < len(bsps) and 0 <= b < len(bsps)):
            raise ValueError(f"BSP switch {i} has invalid references")
        switches.append(dict(index=i, trigger_index=v, trigger=volumes[v]["name"], source=a, destination=b))
    inventory["resolved bsp switches"] = switches
    for result in results:
        for call in result["event_candidates"]:
            call["review_expression"] = expression_text(call["node"], records, inventory)
    by_script = {r["index"]: r for r in results if r["category"] == "script"}
    entrypoints = [i for i, s in enumerate(scripts) if s["script type"] in ("startup", "continuous")]
    pending, possible = list(entrypoints), set()
    while pending:
        index = pending.pop()
        if index not in possible:
            possible.add(index)
            pending.extend(by_script[index]["script_references"])
    return inventory, dict(expressions=results, nodes=[records[k] for k in sorted(records)],
                           automatic_entrypoints=entrypoints, potentially_reachable_scripts=sorted(possible),
                           function_usage=dict(sorted(all_functions.items())),
                           warning="Static references are NOT execution order; branches/waits require interpretation. "
                                   "Embedded script tag datums retain original Xbox IDs; do not use as pak indices.")


def closure(inventory, scripts, root_name, lenient=False):
    """Static call closure from one script, with its opcode table.

    Entry scripts outside the closure (startup/continuous) and global initializers are
    reported separately because the engine runs them without a call from the root.
    """
    rows = [r for r in scripts["expressions"] if r["category"] == "script"]
    by_index = {r["index"]: r for r in rows}
    roots = [r["index"] for r in rows if r["name"] == root_name]
    if not roots:
        if not lenient:
            raise ValueError(f"root script not found: {root_name}")
        print(f"  root script {root_name} not found: the slice holds the automatic entry points only")

    def reach(starts):
        seen, pending = set(), list(starts)
        while pending:
            index = pending.pop()
            if index not in seen:
                seen.add(index)
                pending.extend(by_index[index]["script_references"])
        return seen

    def opcodes(indices):
        counts = Counter()
        for i in indices:
            counts.update(by_index[i]["functions"])
        return counts

    main = reach(roots)
    extra = reach(scripts["automatic_entrypoints"]) - main
    inits = Counter()
    for r in scripts["expressions"]:
        if r["category"] == "global":
            inits.update(r["functions"])
    main_ops, extra_ops = opcodes(main), opcodes(extra)
    script_info = lambda ids: [dict(name=by_index[i]["name"], type=inventory["scripts"][i]["script type"])
                               for i in sorted(ids, key=lambda i: by_index[i]["name"])]
    return dict(root=root_name, scripts=script_info(main), opcodes=dict(sorted(main_ops.items())),
                extra_entrypoint_scripts=script_info(extra),
                extra_entrypoint_opcodes=dict(sorted((k, v) for k, v in extra_ops.items() if k not in main_ops)),
                global_initializer_opcodes=dict(sorted((k, v) for k, v in inits.items()
                                                        if k not in main_ops and k not in extra_ops)),
                warning="Static closure includes dormant wakes and untaken branches; it bounds, not orders, execution.")


def report(inventory, scripts):
    lines = ["# Campaign evidence", "", "Scope: all scenario data; slice = full a10 escape (user confirmed 2026-10-14).",
             "No chronological route inferred. Event candidates need predicate/action review.", "",
             "## Inventory", ""]
    lines += [f"- {k}: {len(v)}" for k, v in inventory.items() if isinstance(v, list)]
    lines += ["", "## BSP transitions (scenario indices)", "", "| Trigger | Source | Destination |", "| --- | --- | --- |"]
    lines += [f"| {r['trigger']} | {r['source']} | {r['destination']} |" for r in inventory["resolved bsp switches"]]
    lines += ["", "## Script event candidates", "", "Argument node IDs and full call graphs: scripts.json.",
              "Prerequisites, completion conditions, checkpoint semantics: not yet interpreted.", "",
              "| Script | Type | Candidate operations |", "| --- | --- | --- |"]
    for r in scripts["expressions"]:
        if r["category"] == "script":
            ops = sorted({c["name"] for c in r["event_candidates"]})
            lines.append(f"| {r['name']} | {inventory['scripts'][r['index']]['script type']} | {', '.join(ops)} |")
    lines += ["", "## Candidate-operation inventory", "", "All scripts included, even test/debug scripts. "
              "Counts are static call sites, not runtime frequency or a minimal required subset.", ""]
    lines += [f"- `{name}`: {count}" for name, count in scripts["function_usage"].items()]
    slice_ = scripts.get("slice")
    if slice_:
        lines += ["", f"## Slice closure from `{slice_['root']}`", "", slice_["warning"], "",
                  f"- scripts: {len(slice_['scripts'])}", f"- opcodes: {len(slice_['opcodes'])}",
                  f"- extra entrypoint scripts: {len(slice_['extra_entrypoint_scripts'])}",
                  f"- extra entrypoint opcodes: {', '.join(slice_['extra_entrypoint_opcodes']) or 'none'}",
                  f"- global-initializer-only opcodes: {', '.join(slice_['global_initializer_opcodes']) or 'none'}",
                  "", "Full lists: slice.json."]
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--map", default="a10")
    parser.add_argument("--input", type=Path, help="directory containing tags.pak and tagindex.bin")
    parser.add_argument("--out", type=Path)
    parser.add_argument("--root", default="mission_a10", help="script whose static closure defines the slice")
    parser.add_argument("--lenient-root", action="store_true",
                        help="a missing root script is not an error (an Alpha map needs only inventory.json)")
    args = parser.parse_args()
    directory = args.input or ht.ROOT / "assets_build" / args.map
    output = args.out or directory / "campaign"
    scenario, tag, blob = load_scenario(directory)
    inventory, scripts = analyze(scenario)
    scripts["slice"] = slice_ = closure(inventory, scripts, args.root, args.lenient_root)
    inventory["provenance"] = dict(scenario=tag.path, tag_index=tag.index,
                                   scenario_sha256=hashlib.sha256(blob).hexdigest(),
                                   scope="entire scenario; slice = full escape through x30/game_won")
    output.mkdir(parents=True, exist_ok=True)
    scripts.pop("slice")  # written to slice.json, not duplicated in scripts.json
    for name, data in (("inventory", inventory), ("scripts", scripts), ("slice", slice_)):
        (output / f"{name}.json").write_text(json.dumps(data, indent=2, allow_nan=False) + "\n", encoding="utf-8")
    events = [dict(owner=r["name"], category=r["category"], **c)
              for r in scripts["expressions"] for c in r["event_candidates"]]
    (output / "events.json").write_text(json.dumps(events, indent=2, allow_nan=False) + "\n", encoding="utf-8")
    (output / "REPORT.md").write_text(report(inventory, dict(scripts, slice=slice_)), encoding="utf-8")
    print(f"{tag.path}: {len(inventory['scripts'])} scripts, {len(scripts['nodes'])} reachable syntax nodes, "
          f"{len(scripts['function_usage'])} functions -> {output}")


if __name__ == "__main__":
    main()
