"""Multiplayer start points in the map editor: read, edit and show the starts.

The profile holds only the edits (tools/assets/mp_starts.py documents the
`mp_starts` rows and applies them when mpgame*.bin is written). This module
turns source starts plus those rows into the list the editor shows, and makes
the edited rows for a move, a field change, a removal or a new start.
"""
from __future__ import annotations

from dataclasses import dataclass

from . import ensure_asset_tools

ensure_asset_tools()
import export_netgame as en  # noqa: E402
import mp_maps  # noqa: E402
import mp_starts as ms  # noqa: E402

from .paths import h2_name, is_h2_id  # noqa: E402

KEY_PREFIX = "gp:mpstart:"
NEW_PREFIX = "new:"
# src/mp_level.h MP_LEVEL_MAX_STARTS: a match keeps the first 64 starts of its game type
MAX_STARTS = 64
SPAWN_TYPES = en.SPAWN_TYPES
TEAM_NAMES = {-1: "none", 0: "red", 1: "blue"}


@dataclass(frozen=True)
class StartView:
    """One start point as the editor shows it."""
    key: str
    index: "int | None"      # source start index; None for a start added in the editor
    pos: tuple
    facing: float
    team: int
    bsp: int
    types: tuple
    removed: bool = False
    edited: bool = False

    @property
    def added(self) -> bool:
        return self.index is None


def mpgame_path(root, map_id: str):
    """assets_build file that holds a map's start rows: <map>/mpgame.bin.

    A Halo 2 map is in its CE host folder as <host>/mpgame_<name>.bin; None when it has no host."""
    from pathlib import Path
    base = Path(root) / "assets_build"
    if not is_h2_id(map_id):
        return base / map_id / "mpgame.bin"
    name = h2_name(map_id)
    host = mp_maps.MP_H2_ALL.get(name)
    return base / host / f"mpgame_{name}.bin" if host else None


def source_starts(root, map_id: str) -> list:
    """The starts the exporter reads from the map.

    That is the sidecar the exporter wrote, else the built mpgame file."""
    path = mpgame_path(root, map_id)
    if path is None:
        return []
    side = ms.read_source(path)
    if side is not None:
        return side
    if not path.is_file():
        return []
    return list(en.unpack(path.read_bytes())[0])


def _row_for(rows, index):
    return next((r for r in rows if r.get("index") == index), None)


def view(source, rows) -> list:
    """Every source start (removed ones flagged) then every added start, with the rows applied."""
    out = []
    for i, start in enumerate(source):
        row = _row_for(rows, i)
        if row is not None and not _stale(source, row):
            edited, _ = ms.apply_rows([start], [dict(row, index=0)])
            if row.get("remove"):
                pos, facing, team, bsp, types = start
                out.append(StartView(f"{KEY_PREFIX}{i}", i, tuple(pos), facing, team, bsp,
                                     tuple(types), removed=True))
                continue
            p, f, t, b, ty = edited[0]
            out.append(StartView(f"{KEY_PREFIX}{i}", i, tuple(p), f, t, b, tuple(ty), edited=True))
        else:
            p, f, t, b, ty = start
            out.append(StartView(f"{KEY_PREFIX}{i}", i, tuple(p), f, t, b, tuple(ty)))
    added = [r for r in rows if "index" not in r]
    for n, row in enumerate(added):
        p, f, t, b, ty = ms.apply_rows([], [row])[0][0]
        out.append(StartView(f"{KEY_PREFIX}{NEW_PREFIX}{n}", None, tuple(p), f, t, b, tuple(ty)))
    return out


def _stale(source, row) -> bool:
    index = row.get("index")
    if index is None or index >= len(source):
        return True
    return "was" in row and not ms.near(source[index][0], row["was"])


def count_kept(views) -> int:
    """Starts the exporter writes: not removed."""
    return sum(1 for v in views if not v.removed)


def parse_key(key: str):
    """('src', index) or ('new', n) for a start key, None for any other key."""
    if not key.startswith(KEY_PREFIX):
        return None
    tail = key[len(KEY_PREFIX):]
    if tail.startswith(NEW_PREFIX):
        return ("new", int(tail[len(NEW_PREFIX):]))
    return ("src", int(tail))


def _compact(row, source_start):
    """Drop fields equal to the source start; None when nothing is left to say."""
    keep = {}
    pos, facing, team, bsp, types = source_start
    if "pos" in row and list(row["pos"]) != [float(v) for v in pos]:
        keep["pos"] = list(row["pos"])
    if "facing" in row and float(row["facing"]) != float(facing):
        keep["facing"] = float(row["facing"])
    if "team" in row and row["team"] != team:
        keep["team"] = row["team"]
    if "bsp" in row and row["bsp"] != bsp:
        keep["bsp"] = row["bsp"]
    if "types" in row and list(row["types"]) != list(types):
        keep["types"] = list(row["types"])
    if not keep:
        return None
    keep["index"] = row["index"]
    keep["was"] = [float(v) for v in pos]
    return keep


def with_fields(rows, source, key: str, **fields) -> list:
    """New rows list with `fields` (pos, facing, team, bsp, types) set on the start `key`."""
    kind, n = parse_key(key)
    rows = [dict(r) for r in rows]
    if kind == "new":
        added = [r for r in rows if "index" not in r]
        added[n].update(_clean_fields(fields))
        return rows
    row = _row_for(rows, n)
    base = dict(row) if row and not row.get("remove") else {"index": n}
    base.update(_clean_fields(fields))
    base["index"] = n
    compact = _compact(base, source[n])
    rows = [r for r in rows if r.get("index") != n]
    if compact is not None:
        rows.append(compact)
    return rows


def _clean_fields(fields) -> dict:
    out = {}
    if "pos" in fields:
        out["pos"] = [float(v) for v in fields["pos"]]
    if "facing" in fields:
        out["facing"] = float(fields["facing"])
    for name in ("team", "bsp"):
        if name in fields:
            out[name] = int(fields[name])
    if "types" in fields:
        out["types"] = [int(v) for v in fields["types"]]
    return out


def with_removed(rows, source, key: str) -> list:
    """New rows list with start `key` removed.

    A source start gets a remove row; an added start is dropped."""
    kind, n = parse_key(key)
    rows = [dict(r) for r in rows]
    if kind == "new":
        added = [r for r in rows if "index" not in r]
        gone = added[n]
        return [r for r in rows if r is not gone]
    rows = [r for r in rows if r.get("index") != n]
    rows.append({"index": n, "remove": True, "was": [float(v) for v in source[n][0]]})
    return rows


def with_reset(rows, key: str) -> list:
    """New rows list with every edit of source start `key` forgotten (put back, moves undone)."""
    kind, n = parse_key(key)
    if kind != "src":
        return [dict(r) for r in rows]
    return [dict(r) for r in rows if r.get("index") != n]


def with_added(rows, pos, facing=0.0, team=ms.NO_TEAM, bsp=0, types=ms.DEFAULT_TYPES) -> list:
    """New rows list with one more start at `pos`."""
    row = {"pos": [float(v) for v in pos], "facing": float(facing), "team": int(team),
           "bsp": int(bsp), "types": [int(v) for v in types]}
    return [dict(r) for r in rows] + [row]


def _type_text(types) -> str:
    names = [SPAWN_TYPES[t] if 0 <= t < len(SPAWN_TYPES) else str(t) for t in types if t]
    return ", ".join(names) or "none"


def details(v: StartView) -> list:
    """Read-only Details rows of a start."""
    x, y, z = v.pos
    return [("Position", f"x {x:g}   y {y:g}   z {z:g}"),
            ("Facing", f"{v.facing:g} rad"),
            ("Team", TEAM_NAMES.get(v.team, str(v.team))),
            ("BSP", str(v.bsp)),
            ("Used by", _type_text(v.types)),
            ("State", _state_text(v))]


def _state_text(v: StartView) -> str:
    if v.removed:
        return "removed"
    if v.added:
        return "added"
    if v.edited:
        return "edited"
    return "as in the map"


def entity_of(v: StartView, bsp_names):
    """The viewport / outliner Entity of one start (a gameplay-layer marker, like a skull place)."""
    from .catalog import Entity
    from .gameplay import COLOR, Marker
    bsp = v.bsp if 0 <= v.bsp < len(bsp_names) else None
    number = v.index if v.index is not None else f"new {v.key.rsplit(':', 1)[-1]}"
    color = COLOR["mpstarts"]
    bsps = (bsp,) if bsp is not None else ()
    marker = Marker("mpstarts", (), details(v), "START", color, bsps=bsps)
    team = TEAM_NAMES.get(v.team, v.team)
    return Entity(key=v.key, source="gameplay", label=f"Start {number}  {team}",
                  kind="mpstart", model_tag=None, model_name="", position=tuple(v.pos),
                  rotation=(v.facing, 0.0, 0.0), bsp=bsp,
                  bsp_name=bsp_names[bsp] if bsp is not None else None, default_shown_as="model",
                  in_campaign=False, disabled=v.removed, marker=marker)


def entities(views, bsp_names) -> list:
    """Entities of every start."""
    return [entity_of(v, bsp_names) for v in views]


START_RISE = 0.05        # wu: a start rests this far above the collision floor
REACH_UP = 0.3           # wu: how far above the picked point the floor search may start


def spot_from_ray(coll, origin, direction):
    """(x, y, z) of a start on the collision floor under the point the ray hits, or None.
    `coll` is an arena_bake.Coll."""
    from . import skulls as SK
    hit = SK.pick_surface(coll, origin, direction)
    if hit is None:
        return None
    floor = SK.floor_under(coll, hit[0], hit[1], hit[2], reach_up=REACH_UP)
    if floor is None:
        return None
    return (round(hit[0], 2), round(hit[1], 2), round(floor + START_RISE, 2))
