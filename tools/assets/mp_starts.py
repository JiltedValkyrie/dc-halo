"""Multiplayer start point edits: the map editor's saved profile to mpgame.bin start rows.

The editor stores its edits as `mp_starts` rows in a map's profile
(assets_editable/dce-map-editor/maps/<map>/, a Halo 2 map `midship` in `h2_midship`).
Each row is a dict:

  {"index": 3, "remove": true}                          drop source start 3
  {"index": 3, "pos": [x, y, z], "facing": 1.2,
   "team": 0, "bsp": 0, "types": [12, 0, 0, 0],
   "was": [x, y, z]}                                    change fields of source start 3
  {"pos": [x, y, z], "facing": 0.0, "team": -1,
   "bsp": 0, "types": [12, 0, 0, 0]}                    add a start

`index` counts the starts the exporter reads from the map. `was` is that start's own position
when the row was made: a row whose `was` no longer matches (the source changed) is skipped.
Added starts come last, in profile order. Both exporters (export_netgame.py for Halo CE,
export_netgame_h2.py for Halo 2) call apply_to_rows() before they pack the file, and write
the unedited starts to a `.starts.json` file beside it so the editor can show the source.
"""
from __future__ import annotations

import json
from pathlib import Path

PROFILE_KEY = "mp_starts"
WAS_TOLERANCE = 0.01             # world units: how far a source start may differ from a row's `was`
DEFAULT_TYPES = (12, 0, 0, 0)    # "all games" in the first slot, nothing in the other three
NO_TEAM = -1
TYPE_SLOTS = 4
FIELDS = ("pos", "facing", "team", "bsp", "types")


def storage_name(map_key: str) -> str:
    """The profile folder name of a map id: 'damnation' stays, 'h2/midship' becomes 'h2_midship'."""
    return str(map_key).replace("/", "_")


def sidecar_path(mpgame_path) -> Path:
    """The file with the unedited starts of an mpgame*.bin: mpgame.starts.json beside it."""
    path = Path(mpgame_path)
    return path.with_suffix(".starts.json")


def _is_number(value) -> bool:
    return isinstance(value, (int, float)) and not isinstance(value, bool)


def _clean_pos(value):
    if isinstance(value, (list, tuple)) and len(value) == 3 and all(_is_number(v) for v in value):
        return [float(v) for v in value]
    return None


def _clean_types(value):
    if not isinstance(value, (list, tuple)) or len(value) != TYPE_SLOTS:
        return None
    if all(isinstance(v, int) for v in value):
        return [int(v) for v in value]
    return None


def clean_row(row):
    """A valid copy of one profile row, or None when it cannot be applied."""
    if not isinstance(row, dict):
        return None
    out = {}
    index = row.get("index")
    if index is not None:
        if not isinstance(index, int) or isinstance(index, bool) or index < 0:
            return None
        out["index"] = index
    if row.get("remove"):
        return dict(out, remove=True) if "index" in out else None
    for key, clean in (("pos", _clean_pos), ("was", _clean_pos), ("types", _clean_types)):
        if key in row:
            value = clean(row[key])
            if value is None:
                return None
            out[key] = value
    for key in ("team", "bsp"):
        if key in row:
            if not isinstance(row[key], int) or isinstance(row[key], bool):
                return None
            out[key] = row[key]
    if "facing" in row:
        if not _is_number(row["facing"]):
            return None
        out["facing"] = float(row["facing"])
    if "index" not in out and "pos" not in out:
        return None          # an added start needs a position
    return out


def rows_of(profile) -> list:
    """The valid `mp_starts` rows of a profile dict (empty when there are none)."""
    rows = (profile or {}).get(PROFILE_KEY, [])
    if not isinstance(rows, list):
        return []
    return [r for r in map(clean_row, rows) if r is not None]


def near(a, b) -> bool:
    return all(abs(x - y) <= WAS_TOLERANCE for x, y in zip(a, b))


def _edited(start, row):
    pos, facing, team, bsp, types = start
    return (tuple(row.get("pos", pos)), row.get("facing", facing), row.get("team", team),
            row.get("bsp", bsp), tuple(row.get("types", types)))


def _added(row):
    return (tuple(row["pos"]), row.get("facing", 0.0), row.get("team", NO_TEAM),
            row.get("bsp", 0), tuple(row.get("types", DEFAULT_TYPES)))


def apply_rows(starts, rows):
    """-> (starts after the edits, [rows that were skipped]) for exporter start tuples
    (pos, facing, team, bsp, types)."""
    out = list(starts)
    removed = set()
    added = []
    skipped = []
    for row in rows:
        index = row.get("index")
        if index is None:
            added.append(_added(row))
        elif index >= len(out) or ("was" in row and not near(out[index][0], row["was"])):
            skipped.append(row)
        elif row.get("remove"):
            removed.add(index)
        else:
            out[index] = _edited(out[index], row)
    kept = [s for i, s in enumerate(out) if i not in removed]
    return kept + added, skipped


def profile_rows(map_key: str, assets=None) -> list:
    """The `mp_starts` rows of a map's build pin; empty when the map has no editor folder."""
    import cutscene_profiles as cp
    project_dir = cp.PROJECT / "maps" / storage_name(map_key)
    if not (project_dir / "project.json").is_file():
        return []
    pin = cp.map_pin(storage_name(map_key), assets)
    return rows_of(pin)


def apply_to_rows(rows, map_key: str, assets=None, label: str = ""):
    """The exporter's (starts, flags, items, collections, paths) with start edits applied."""
    starts, *rest = rows
    edits = profile_rows(map_key, assets)
    if not edits:
        return rows
    edited, skipped = apply_rows(starts, edits)
    for row in skipped:
        print(f"{label or map_key}: start row skipped, the source start changed: {row}")
    applied = len(edits) - len(skipped)
    print(f"{label or map_key}: {applied} start edit(s), {len(starts)} -> {len(edited)} starts")
    return (edited, *rest)


def write_source(mpgame_path, starts) -> Path:
    """Write the unedited starts beside an mpgame*.bin (the editor's source list)."""
    path = sidecar_path(mpgame_path)
    rows = [{"pos": list(s[0]), "facing": s[1], "team": s[2], "bsp": s[3],
             "types": list(s[4])} for s in starts]
    path.write_text(json.dumps(rows), encoding="utf-8")
    return path


def read_source(mpgame_path):
    """The unedited starts of an mpgame*.bin as exporter tuples; None without a sidecar."""
    path = sidecar_path(mpgame_path)
    if not path.is_file():
        return None
    rows = json.loads(path.read_text(encoding="utf-8"))
    return [(tuple(r["pos"]), r["facing"], r["team"], r["bsp"], tuple(r["types"])) for r in rows]
