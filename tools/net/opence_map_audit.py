#!/usr/bin/env python3
"""Per-map native crossplay audit: what a stock map asks of the Dreamcast client.

Reads the user's own Xbox maps and an existing bake, writes facts only (counts, tag paths, digests). Copies no
map bytes. Output belongs in private evidence; only src/net/copyleft/opence_maps.h's derived table is committed.
OpenCE 899219cc: game_engine.c:8832 item spawns, network_damage.c:606 static_target, network_objects.c.
Usage: python -m tools.net.opence_map_audit --bake <assets_build> --maps <folder of .map> [--out report.json]
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/assets"))
WORLD_CLASSES = ("bipd", "weap", "eqip", "vehi")
STATIC_CLASSES = ("scen", "mach", "ctrl", "lifi")
OBJECT_LIMIT, DEFINITION_LIMIT, DAMAGE_LIMIT, PROJECTILE_LIMIT = 128, 64, 48, 32


def _vitality(tag) -> tuple[float, float]:
    """Native object_get_maximum_{body,shield}_vitality: the collision model's maxima, 0 with no collision model."""
    collision = tag.node["collision model"]
    if not collision:
        return 0.0, 0.0
    node = collision.tag.node
    return float(node["maximum body vitality"]), float(node["maximum shield vitality"])


def _dep_path(dep) -> str | None:
    return dep.path if dep else None


def _slayer_row(types) -> bool:
    """src/mp_engine.h mp_match_game_type for Slayer; OpenCE game_engine.c:3569."""
    return any(t in (2, 12, 13, 14) for t in types)


def audit_map(name: str, raw: bytes, weapons_info: dict) -> dict:
    import halotags as ht
    from export_netgame import SPAWN_TYPES, enum_index
    m = ht.HaloMap(raw)
    scenario = m.by_id[m.scenario_id]
    node = scenario.node
    definitions = [t for t in m.tags if t.cls in WORLD_CLASSES]
    items = {row["object"] for row in weapons_info.get("items", [])}
    no_kind = {row["object"] for row in weapons_info.get("items", []) if row["kind"] == 3 and row["weapon_kind"] == 255}
    netgame_paths, slayer_paths, rows, slayer_rows = set(), set(), 0, 0
    for row in node["netgame equipment"]:
        rows += 1
        collection = row["item collection"]
        if not collection:
            continue
        types = [enum_index(row[f"type {k}"], SPAWN_TYPES) for k in range(4)]
        active = _slayer_row(types)
        slayer_rows += active
        for perm in collection.tag.node["permutations"]:
            if perm["item"]:
                netgame_paths.add((perm["item"].tag.index, perm["item"].path))
                if active:
                    slayer_paths.add((perm["item"].tag.index, perm["item"].path))
    vehicles = [_dep_path(e["name"]) for e in node["vehicle palette"] if e["name"]]
    placed_vehicles = len(node["vehicles"])
    statics = []
    for tag in m.tags:
        if tag.cls not in STATIC_CLASSES:
            continue
        body, shield = _vitality(tag)
        if body > 0 or shield > 0:
            statics.append({"class": tag.cls, "path": tag.path, "body": body, "shield": shield})
    return {
        "map": name, "scenario": scenario.path, "source_sha256": hashlib.sha256(raw).hexdigest(), "source_bytes": len(raw),
        "tags": len(m.tags), "definitions": len(definitions), "definitions_limit": DEFINITION_LIMIT,
        "definitions_by_class": {c: sum(t.cls == c for t in m.tags) for c in WORLD_CLASSES},
        "weapons_in_map": sorted(t.path for t in m.tags if t.cls == "weap"),
        "equipment_in_map": sorted(t.path for t in m.tags if t.cls == "eqip"),
        "netgame_rows": rows, "netgame_items": sorted(p for _, p in netgame_paths),
        "netgame_not_in_items": sorted(p for i, p in netgame_paths if i not in items),
        "weapons_converted": [row["path"] for row in weapons_info.get("weapons", []) if row.get("tag") not in (None, -1, 0xffffffff)],
        "slayer_rows": slayer_rows, "slayer_items": sorted(p for _, p in slayer_paths),
        "slayer_no_weapon_kind": sorted(p for i, p in slayer_paths if i in no_kind),
        "any_game_no_weapon_kind": sorted(p for i, p in netgame_paths if i in no_kind),
        "vehicle_palette": vehicles, "vehicles_placed": placed_vehicles,
        "static_targets": statics,
        "damage": len(weapons_info.get("damage", [])), "projectiles": len(weapons_info.get("projectiles", [])),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bake", type=Path, required=True)
    parser.add_argument("--maps", type=Path, required=True)
    parser.add_argument("--definitions", type=Path)
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    import mp_maps
    if args.definitions:
        import halotags
        halotags.DEFS = args.definitions
        halotags.SCHEMA = None
    report = []
    for name in mp_maps.MP_MAPS:
        info = json.loads((args.bake / name / "weapons.json").read_text())
        report.append(audit_map(name, (args.maps / (name + ".map")).read_bytes(), info))
    text = json.dumps(report, indent=1)
    if args.out:
        with args.out.open("x", encoding="utf8") as stream:
            stream.write(text + "\n")
    else:
        print(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
