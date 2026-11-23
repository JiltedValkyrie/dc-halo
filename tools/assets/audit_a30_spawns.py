#!/usr/bin/env python3
"""Does everything the a30 scenario places or creates reach the Dreamcast build? (work item B, docs/CAMPAIGN_RUNTIME.md "Spawn audit").

  python tools/assets/audit_a30_spawns.py [--map a30] [--json] [--strict]

Reads the built package (assets_build/<map>: campaign/inventory.json, scripts.json, objects.bin, bodies.bin, runtime_audit.json, bsp/*.pl,
placements.json, weapons.json) and prints one section per object class with an OK / GAP line each:

  placements   every scenery / equipment / weapon / machine / control placement of the scenario against the .pl rows (exactly one BSP), the
               script-created ones against objects.bin, the one with no palette entry (OpenCE object_new_from_scenario creates nothing for it)
  pickups      the resident pickup budget: how many placed pickups can lie within the 3 wu spawn radius of one spot against GP_MAX_PICKUPS less
               the GP_MAX_DROP_RESIDENT resident drop slots (src/gameplay.h), and the persistent record budget against the most records one
               play can write (placed pickups + one drop per actor)
  bipeds       the 21 scenario bipeds: placed dead -> bodies.bin, the named ones the module attaches to a squad (a30 gunner, work item E) -> a spawn row of that squad, living ones the
               port has no unit object for (shotgun, chief ...)
  vehicles     the 31 scenario vehicles: whether any script creates each one, and whether the port simulates its type
  encounters   squads with no actor type (OpenCE encounters.c:3209 encounter_place_actor places nothing for them), encounters no script places
               and that are not initially created, encounters OpenCE creates at map load that the port places only when a script does

--strict exits 1 when a GAP is found that is not on the KNOWN list (each KNOWN entry carries its cause). Nothing is written.
"""
import argparse
import json
import math
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/assets"))

PICKUP_KINDS = ("equipment", "weapon")
CAMPAIGN_KINDS = ("scenery", "equipment", "weapon", "machine", "control")
OBJECT_NAME_TYPES = (23,) + tuple(range(36, 44))   # hs value types whose datum is a scenario object name index (hsc_census.py)
WPN_ITEM_HEALTH, WPN_ITEM_SHIELD, WPN_ITEM_GRENADE, WPN_ITEM_WEAPON, WPN_ITEM_AMMO, WPN_ITEM_POWERUP = range(6)   # src/weapon.h
PICKUP_RADIUS = 3.0   # src/level.c populate_pickups: dx*dx+dy*dy > 9 -> not spawned yet

# GAPs that are decisions, with their causes. A GAP not listed here fails --strict.
# Script calls that need no object: the bake puts an attached body at its parent's marker (campaign/bodies.bin), plays its clip from the same row and the port's AI never perceives a body.
# A scenery placement the map's pin disabled is no gap when every call naming it is one of these (a30 pod_of_death: only setup_dead's four objects_attach name it).
BAKED_REF_OPS = ("objects_attach", "objects_detach", "custom_animation", "ai_disregard")

KNOWN = {
    "scenery:469": "palette type -1: OpenCE objects.c object_new_from_scenario creates no object for a placement with no palette entry (not a missing spawn)",
    "bipeds:shotgun": "a living scripted biped (the tutorial shotgun marine of a cutscene prop): no unit object in the port",
    "bipeds:chief": "the cinematic Chief of cutscene_intro (a unit in a pod): the port draws the player's own body there, no placed unit",
    "encounters:the_last_stand": "flags 'not initially created' and no script ever ai_places it; its only squad `wolf` has no actor type (encounters.c:3209-3275: nothing is placed, OpenCE only prints a warning)",
}


def load(root):
    inv = json.loads((root / "campaign/inventory.json").read_text())
    scripts = json.loads((root / "campaign/scripts.json").read_text())
    placements = json.loads((root / "placements.json").read_text())
    audit = json.loads((root / "campaign/runtime_audit.json").read_text())
    weapons = json.loads((root / "weapons.json").read_text())
    objects = (root / "campaign/objects.bin").read_bytes()
    bodies = (root / "campaign/bodies.bin").read_bytes() if (root / "campaign/bodies.bin").exists() else b""
    pl = {}
    for path in sorted((root / "bsp").glob("*.pl")):
        data = path.read_bytes()
        count = struct.unpack_from("<I", data, 4)[0]
        pl[path.stem] = [struct.unpack_from("<I6fBBH", data, 8 + 48 * i) for i in range(count)]   # 48-byte rows: 32 base + 16 halo (convert_placements.py)
    return inv, scripts, placements, audit, weapons, objects, bodies, pl


def object_rows(blob):
    count = struct.unpack_from("<I", blob, 4)[0]
    return [struct.unpack_from("<IIIfffI", blob, 8 + 28 * i) for i in range(count)]


def script_refs(scripts, inv):
    """{object name index: [(script, function)]}: every call whose argument is a leaf naming that scenario object."""
    nodes = {n["datum"]: n for n in scripts["nodes"]}
    refs = {}
    for e in scripts["expressions"]:
        if e.get("category") != "script":
            continue
        for call in e["calls"]:
            for arg in call["arguments"]:
                n = nodes.get(arg)
                if n is None or not n["flags"] & 1 or n["flags"] & 4 or n["type_id"] not in OBJECT_NAME_TYPES:
                    continue
                index = n["data"] & 0xffff
                if index < len(inv["object names"]):
                    refs.setdefault(index, []).append((e["name"], call["name"]))
    return refs


def pickup_cluster(records):
    """(most placed pickups within PICKUP_RADIUS of one spot, the spot): the spot is any pickup or the midpoint of two pickups less than 2 radii
    apart (the circle that covers the most points can always be moved to touch two of them)."""
    points = [(r["pos"][0], r["pos"][1]) for r in records]
    centres = list(points)
    for i, a in enumerate(points):
        for b in points[i + 1:]:
            if math.dist(a, b) <= 2 * PICKUP_RADIUS:
                centres.append(((a[0] + b[0]) / 2, (a[1] + b[1]) / 2))
    best, where = 0, None
    for c in centres:
        n = sum(1 for p in points if math.dist(c, p) <= PICKUP_RADIUS + 1e-6)
        if n > best:
            best, where = n, c
    return best, [round(c, 1) for c in where]


def header_define(name):
    text = (ROOT / "src/gameplay.h").read_text(encoding="utf8")
    import re
    m = re.search(r"#define\s+" + name + r"\s+(\d+)", text)
    if m:
        return int(m.group(1))
    m = re.search(r"#define\s+" + name + r"\s+\((\w+) / (\d+)\)", text)
    return header_define(m.group(1)) // int(m.group(2))


def run(root, map_name="a30"):
    """-> list of (section, key, status, text); status 'ok', 'gap' (a decision listed in KNOWN) or 'FAIL'."""
    inv, scripts, placements, audit, weapons, objects_blob, bodies_blob, pl = load(root)
    out = []
    refs = script_refs(scripts, inv)

    def add(section, key, ok, text, known=None):
        status = "ok" if ok else "gap" if (known or key) in KNOWN else "FAIL"
        out.append((section, key, status, text if ok or status == "FAIL" else f"{text} -- {KNOWN[known or key]}"))

    # ---- placements
    rows = object_rows(objects_blob)
    names = inv["object names"]
    counts = {}
    for r in placements:
        if r["kind"] not in CAMPAIGN_KINDS:
            continue
        c = counts.setdefault(r["kind"], {"total": 0, "automatic_in_pl": 0, "script_created_in_pl": 0, "no_model": 0, "in_two_bsps": 0, "pin_disabled": 0})
        c["total"] += 1
        if r.get("pl_disabled") and (r["name"] is None or all(call in BAKED_REF_OPS for _, call in refs.get(r["name_index"], []))):
            c["pin_disabled"] += 1   # the map's own editor pin took this placement out of the .pl on purpose (F-MAP-PIN-BAKE); a script-named one falls through and fails, unless
            continue                 # the scripts only attach / pose bodies to it (BAKED_REF_OPS: her a30 pod, F-A30A-POD-HIDE)
        if r["model_tag"] is None:
            c["no_model"] += 1
            add("placements", r["id"], False, f"{r['id']} has no model (palette index {r['palette_index']})")
            continue
        if len(r["bsps"]) != 1:
            c["in_two_bsps"] += len(r["bsps"]) > 1
            add("placements", r["id"], False, f"{r['id']} at {[round(v, 1) for v in r['pos']]} is in {len(r['bsps'])} BSP .pl files {r['bsps']}")
            continue
        c["script_created_in_pl" if r["not_automatic"] else "automatic_in_pl"] += 1
        if r["not_automatic"]:
            kind_id = r["kind_id"]
            hit = [x for x in rows if x[1] == kind_id and x[2] == r["model_tag"] and all(abs(a - b) < 0.03 for a, b in zip(x[3:6], r["pos"]))]
            add("placements", r["id"], bool(hit) and hit[0][6] & 1 and r["name"] is not None,
                f"script-created {r['id']} ({r['name']}) must have an objects.bin row flagged not automatic")
    for kind, c in sorted(counts.items()):
        add("placements", f"count:{kind}", c["automatic_in_pl"] + c["script_created_in_pl"] + c["no_model"] + c["pin_disabled"] == c["total"] and not c["in_two_bsps"],
            f"{kind}: {c['total']} placed = {c['automatic_in_pl']} automatic + {c['script_created_in_pl']} script-created (absent until object_create) + {c['no_model']} without a model"
            + (f" + {c['pin_disabled']} disabled by the map's pin" if c["pin_disabled"] else ""))

    # ---- pickups
    items = {i["model"]: i for i in weapons["items"]}
    pickups = [r for r in placements if r["kind"] in PICKUP_KINDS and r["model_tag"] is not None and r["bsps"]]
    unknown = [r["id"] for r in pickups if r["model_tag"] not in items or items[r["model_tag"]]["kind"] not in (WPN_ITEM_HEALTH, WPN_ITEM_GRENADE, WPN_ITEM_WEAPON, WPN_ITEM_AMMO)]
    add("pickups", "items", not unknown, f"{len(pickups)} placed pickups, every one a health / grenade / weapon / ammo item of weapons.bin" if not unknown else f"pickups with no usable weapons.bin item: {unknown}")
    cluster, where = pickup_cluster(pickups)
    resident, drops = header_define("GP_MAX_PICKUPS"), header_define("GP_MAX_DROP_RESIDENT")
    add("pickups", "resident", cluster <= resident - drops,
        f"at most {cluster} placed pickups within {PICKUP_RADIUS} wu of one spot ({where}); {resident} resident slots less {drops} for drops leave {resident - drops}: "
        "a body's dropped weapon never takes the slot of a placed one")
    persistent = header_define("GP_MAX_PICKUP_SAVE")   # gameplay.h: the pickup records (GP_MAX_PERSISTENT is the actor record pool since the disc 2 spawn tables)
    spawns = len(audit["spawns"]) if isinstance(audit["spawns"], list) else int(audit["spawns"])
    add("pickups", "records", len(pickups) + spawns <= persistent,
        f"{len(pickups)} placed + {spawns} possible drops = {len(pickups) + spawns} pickup records against GP_MAX_PICKUP_SAVE {persistent}: spawn_pickup never answers GP_SPAWN_FULL")

    # ---- bipeds
    dead = [p for p in inv["bipeds"] if p["flags"] & 1]
    body_count = struct.unpack_from("<I", bodies_blob, 4)[0] if bodies_blob else 0
    hidden = {int(r["id"].split(":")[1]) for r in placements if r["kind"] == "biped" and r.get("pl_disabled")}   # map_pin keeps only HIDDEN_BODY_NAMES disabled: no body row on purpose
    shown = sum(1 for i, p in enumerate(inv["bipeds"]) if p["flags"] & 1 and i not in hidden)
    add("bipeds", "dead", body_count == shown, f"{len(dead)} bipeds placed dead, {len(dead) - shown} hidden by the map's pin, {body_count} in bodies.bin (corpse pool bodies, pinned, never fade)")
    named = {r["named"]: r for r in audit["spawns"] if isinstance(r, dict) and r.get("named")} if isinstance(audit["spawns"], list) else {}
    for i, p in enumerate(inv["bipeds"]):
        if p["flags"] & 1:
            continue
        label = names[p["name"]]["name"] if p["name"] >= 0 else f"biped:{i}"
        if label in named:
            r = named[label]
            out.append(("bipeds", f"bipeds:{label}", "ok", f"living biped {label}: spawn row {r['id']} of {r['encounter']}/{r['squad']} (OpenCE object_create + ai_attach), created by its object_create, seated by name (work item E)"))
            continue
        used = sorted({f"{s}:{f}" for s, f in refs.get(p["name"], [])}) if p["name"] >= 0 else []
        add("bipeds", f"bipeds:{label}", False, f"living biped {label} ({'not automatic, ' if p['not placed'] & 1 else ''}referenced by {used or 'no script'}) has no unit object")

    # ---- vehicles
    simulated = set()
    try:
        import campaign_maps
        simulated = set(campaign_maps.load(map_name).SIMULATED_VEHICLES)
    except Exception:  # noqa: BLE001 - a missing module only weakens this section
        pass
    creators = {"object_create", "object_create_anew"}
    never = []
    for i, p in enumerate(inv["vehicles"]):
        label = names[p["name"]]["name"] if p["name"] >= 0 else f"vehicle:{i}"
        kind = inv["vehicle palette"][p["type"]]["name"]["path"].split("\\")[-1]
        made = sorted({s for s, f in refs.get(p["name"], []) if f in creators}) if p["name"] >= 0 else []
        used = sorted({s for s, f in refs.get(p["name"], [])}) if p["name"] >= 0 else []
        if not (p["not placed"] & 1):
            continue   # automatic: created at load
        if not made:
            never.append((label, kind, used))
        if kind not in simulated:
            add("vehicles", f"vehicles:{label}", False, f"{label} ({kind}) is a type the port does not simulate")
    for label, kind, used in never:
        if used:
            add("vehicles", f"vehicles:{label}", False, f"{label} ({kind}) is never object_created; scripts that name it: {used}")
        else:
            out.append(("vehicles", f"vehicles:{label}", "ok", f"{label} ({kind}): `not placed` and named by no script, so it never exists in OpenCE either"))
    add("vehicles", "types", True, f"{len(inv['vehicles'])} vehicles, {len(inv['vehicles']) - len(never)} created by a script, types simulated: {sorted(simulated)}")

    # ---- encounters
    unresolved = audit.get("unresolved_spawns", [])
    for u in unresolved:
        add("encounters", f"encounters:{u['encounter']}", False, f"{u['encounter']}/{u['squad']}: actor type {u['actor_type']} resolves to no unit")
    placed = {}
    # a place event names its encounter in the low 16 bits; the compiled events are not in the audit, so count the script calls
    nodes = {n["datum"]: n for n in scripts["nodes"]}
    for e in scripts["expressions"]:
        if e.get("category") != "script":
            continue
        for call in e["calls"]:
            if call["name"] in ("ai_place", "ai_place_in_vehicle") and call["arguments"]:
                n = nodes.get(call["arguments"][0])
                if n is not None:
                    placed.setdefault(n["data"] & 0xffff, set()).add(e["name"])
    unresolved_names = {u["encounter"] for u in unresolved}
    at_load = set(audit.get("initial_encounters", []))   # runtime_audit.json: the encounters the package places on the first tick
    for i, e in enumerate(inv["encounters"]):
        initially = not e["flags"] & 1   # encounters.c:394 _encounter_not_initially_created_bit
        locations = sum(len(s["starting locations"]) for s in e["squads"])
        if not locations:
            out.append(("encounters", f"encounters:{e['name']}", "ok", f"{e['name']}: no starting location, ai_place places nothing (OpenCE the same)"))
        elif initially:
            if e["name"] in at_load:
                out.append(("encounters", f"encounters:{e['name']}", "ok",
                            f"{e['name']}: initially created by OpenCE (encounters.c:1742), placed by the package's first tick track ({locations} starting locations)"))
            else:
                add("encounters", f"encounters:{e['name']}", False,
                    f"{e['name']} is initially created by OpenCE ({locations} starting locations) but the package places it only when a script does ({sorted(placed.get(i, [])) or 'no script'})")
        elif i not in placed:
            if e["name"] not in unresolved_names:   # (an unresolved squad was reported above)
                out.append(("encounters", f"encounters:{e['name']}", "ok", f"{e['name']}: not initially created and no script places it ({locations} starting locations): unused in OpenCE too"))
    return out


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--map", default="a30")
    parser.add_argument("--assets", type=Path)
    parser.add_argument("--json", action="store_true")
    parser.add_argument("--strict", action="store_true")
    args = parser.parse_args(argv)
    root = args.assets or ROOT / "assets_build" / args.map
    rows = run(root, args.map)
    if args.json:
        print(json.dumps([dict(section=s, key=k, status=st, text=t) for s, k, st, t in rows], indent=1))
    else:
        section = None
        for s, k, st, t in rows:
            if s != section:
                print(f"== {s}")
                section = s
            if st != "ok" or not k.startswith(("scenery:", "equipment:", "weapon:", "machine:", "control:")):
                print(f"  {st.upper():4} {t}")
        print(f"{sum(1 for r in rows if r[2] == 'ok')} ok, {sum(1 for r in rows if r[2] == 'gap')} known gaps, {sum(1 for r in rows if r[2] == 'FAIL')} failures")
    return 1 if args.strict and any(r[2] == "FAIL" for r in rows) else 0


if __name__ == "__main__":
    sys.exit(main())
