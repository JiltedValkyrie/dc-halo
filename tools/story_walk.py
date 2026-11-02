"""Story walk (Junior, QA): static reachability of a baked campaign map's scripts.

Reads assets_build/<map>/campaign/scripts.json + slice.json (the converter's script dump) and reports, per map, story gaps:

  unwoken   a dormant script that no reachable script wakes or calls and no entry point (startup / continuous) starts: its beat can never run
  missing   a `wake` whose script index is not a script of the map (a dangling wake)
  uncalled  a static script (a callable helper) that no script calls (dead code, informational)

Static only: it bounds, never orders, execution (the dump's own warning). A gap is a list item for Scholar / Parity / Senior, not proof of a bug:
the engine can start a script too (a cutscene, a campaign hook).

Format read: nodes carry datum / next / child; a call is a list node whose child is the function symbol (`text`) followed by its argument
nodes; the argument of `wake` is a leaf of type_id 10 whose data low 16 bits are the script index (expressions[category == script].index).
"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ENTRY_TYPES = ("startup", "continuous")
SCRIPT_REF = 10   # node type_id of a script-name argument
NIL = 0xFFFFFFFF


def load(map_name, root=ROOT):
    base = Path(root) / "assets_build" / map_name / "campaign"
    return (json.loads((base / "scripts.json").read_text(encoding="utf-8")),
            json.loads((base / "slice.json").read_text(encoding="utf-8")))


def subtree(by, datum):
    """Every node under `datum`, preorder, following child and next."""
    out, stack = [], [datum]
    while stack:
        d = stack.pop()
        while d is not None and d != NIL and d in by:
            n = by[d]
            out.append(n)
            if n.get("child") is not None and n["child"] in by:
                stack.append(n.get("next"))   # resume the siblings after the child list
                d = n["child"]
                continue
            d = n.get("next")
    return out


def analyse(scripts, slice_):
    by = {n["datum"]: n for n in scripts["nodes"]}
    defined = [e for e in scripts["expressions"] if e["category"] == "script"]
    by_index = {e["index"]: e["name"] for e in defined}
    names = set(by_index.values())
    kinds = {s["name"]: s["type"] for s in slice_["scripts"]}
    kinds.update({s["name"]: s["type"] for s in slice_.get("extra_entrypoint_scripts", [])})
    wakes = {e["name"]: set() for e in defined}
    calls = {e["name"]: set() for e in defined}
    dangling = set()
    for e in defined:
        nodes = subtree(by, e["root"])
        for i, n in enumerate(nodes):
            if n.get("text") == "wake" and i + 1 < len(nodes):
                arg = nodes[i + 1]
                idx = (arg.get("data") or 0) & 0xFFFF
                if arg["type_id"] == SCRIPT_REF and idx in by_index:
                    wakes[e["name"]].add(by_index[idx])
                else:
                    dangling.add((e["name"], idx))
        for ref in e.get("script_references", []):
            if ref in by_index:
                calls[e["name"]].add(by_index[ref])
    entry = {n for n, k in kinds.items() if k in ENTRY_TYPES}   # extra_entrypoint_scripts also lists dormant scripts on some maps: only startup / continuous start by themselves
    entry |= {by_index[i] for i in scripts.get("automatic_entrypoints", []) if i in by_index}
    reach, todo = set(entry), list(entry)
    while todo:
        cur = todo.pop()
        for nxt in wakes.get(cur, set()) | calls.get(cur, set()):
            if nxt not in reach:
                reach.add(nxt)
                todo.append(nxt)
    called = {t for c in calls.values() for t in c} | {t for w in wakes.values() for t in w}
    return {
        "scripts": len(defined),
        "dormant": sum(1 for n in names if kinds.get(n) == "dormant"),
        "entries": sorted(entry),
        "unwoken": sorted(n for n in names if kinds.get(n) == "dormant" and n not in reach),
        "missing": sorted(f"{a} -> script #{i}" for a, i in dangling),
        "uncalled": sorted(n for n in names if kinds.get(n) == "static" and n not in called and n not in entry),
        "wakes": {k: sorted(v) for k, v in wakes.items() if v},
    }


KEYS = ("unwoken", "missing", "uncalled")


def main(argv):
    base = ROOT / "assets_build"
    maps = argv or sorted(p.name for p in base.iterdir() if (p / "campaign" / "scripts.json").exists())
    for m in maps:
        res = analyse(*load(m))
        print(f"{m}: {res['scripts']} scripts ({res['dormant']} dormant), {len(res['entries'])} entries; " + ", ".join(f"{k} {len(res[k])}" for k in KEYS))
        for key in KEYS:
            for item in res[key]:
                print(f"  {key}: {item}")


if __name__ == "__main__":
    main(sys.argv[1:])
