"""Skull places for the map editor (GitHub #33): load, validate, reach readout, atomic save of tools/assets/skull_places.json.

tools/assets/skull_places.json is the one source (tools/assets/export_skulls.py reads it for assets_build/<map>/skulls.bin, tools/assets/gen_skull_places.py
writes src/skull_places.h from it). `save` validates every row, writes the json through a temp file and os.replace, then regenerates the header, so a failed
check leaves both files as they were. Reach: the runtime takes a skull inside 0.55 wu of the pill middle (src/gameplay.c; feet + 0.35 standing), so a place is
good when the collision floor under it is within REACH of z - PILL_MIDDLE."""
from __future__ import annotations

import json
import math
import os
from pathlib import Path

from . import ensure_asset_tools

ensure_asset_tools()
import export_skulls as E  # noqa: E402
import gen_skull_places as G  # noqa: E402

REACH = 0.55            # wu, gameplay.c skull pickup reach from the pill middle
PILL_MIDDLE = 0.35      # wu above the feet, standing
FIELDS = ("map", "skull", "bsp", "x", "y", "z", "confidence", "source")
KEEP = FIELDS + ("note",)


class SkullError(ValueError):
    pass


def load(path=E.PLACES):
    """(skull names, [place dict]) from the json."""
    return E.load(path)


def for_map(places, map_id):
    return [p for p in places if p["map"] == map_id]


def validate(skulls, places):
    """Raise SkullError naming the first bad row: known map, known skull id, int bsp 0..255, finite floats, no two places for one skull."""
    seen = set()
    for i, p in enumerate(places):
        where = f"place {i + 1}"
        for key in FIELDS:
            if key not in p:
                raise SkullError(f"{where}: missing '{key}'")
        if p["map"] not in E.CAMPAIGN:
            raise SkullError(f"{where}: unknown map {p['map']!r}")
        if p["skull"] not in skulls:
            raise SkullError(f"{where}: unknown skull {p['skull']!r}")
        if isinstance(p["bsp"], bool) or not isinstance(p["bsp"], int) or not 0 <= p["bsp"] <= 255:
            raise SkullError(f"{where}: bsp must be an integer 0..255")
        for axis in "xyz":
            v = p[axis]
            if isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v):
                raise SkullError(f"{where}: {axis} must be a finite number")
        if p["skull"] in seen:
            raise SkullError(f"{where}: skull {p['skull']!r} has two places")
        seen.add(p["skull"])
    if len(skulls) > 7:
        raise SkullError("more than 7 skulls (the profile has 7 found bits)")


def save(skulls, places, path=E.PLACES, header=G.HEADER):
    """Validate, write the json atomically, regenerate the header. Returns the header text."""
    validate(skulls, places)
    path = Path(path)
    old = json.loads(path.read_text(encoding="utf-8")) if path.exists() else {}
    doc = dict(old)
    doc["skulls"] = list(skulls)
    doc["places"] = [{k: p[k] for k in KEEP if k in p} for p in places]
    tmp = path.with_name(path.name + ".tmp")
    text = ""
    for i, p in enumerate(doc["places"]):
        text += ("  " if i else "") + json.dumps(p, ensure_ascii=False) + ",\n"
    body = '{\n "_comment": %s,\n "skulls": %s,\n "places": [\n  %s\n ]\n}\n' % (
        json.dumps(old.get("_comment", ""), ensure_ascii=False), json.dumps(list(skulls)), text.rstrip(",\n"))
    tmp.write_text(body, encoding="utf-8", newline="\n")
    os.replace(tmp, path)
    return G.write(path, header)


FIELD_LIMIT = 4000.0    # wu: far past any map (the inspector boxes stop here)
STEP = 0.05             # wu: one arrow press in the inspector's X / Y / Z boxes


def with_field(place, field, value):
    """A copy of `place` with x, y, z or bsp set (the inspector boxes): SkullError for any other field, a non-finite number or a bsp outside 0..255.
    Floats are rounded to 0.01 wu, as place_from_ray does, so a nudge never leaves float noise in the json."""
    if field not in ("x", "y", "z", "bsp"):
        raise SkullError(f"cannot edit {field!r}")
    if isinstance(value, bool) or not isinstance(value, (int, float)) or not math.isfinite(value):
        raise SkullError(f"{field} must be a finite number")
    row = dict(place)
    if field == "bsp":
        if value != int(value) or not 0 <= int(value) <= 255:
            raise SkullError("bsp must be an integer 0..255")
        row["bsp"] = int(value)
    else:
        if abs(value) > FIELD_LIMIT:
            raise SkullError(f"{field} must be within {FIELD_LIMIT:g} wu")
        row[field] = round(float(value), 2)
    return row


def reach(place, floor_z):
    """(floor z, distance from the pill middle in wu, ok) for a place; `floor_z` is the collision floor under it (None: no floor found)."""
    if floor_z is None:
        return None, None, False
    dist = round(abs(place["z"] - (floor_z + PILL_MIDDLE)), 3)
    return floor_z, dist, dist <= REACH


def floor_under(coll, x, y, z, reach_up=2.0, depth=12.0, step=0.1):
    """Highest open-over-solid surface at or below z + reach_up of an arena_bake.Coll, bisected to 0.005 wu, or None."""
    h = z + reach_up
    lo = z - depth
    while h > lo:
        if not coll.solid((x, y, h)) and coll.solid((x, y, h - step)):
            below, above = h - step, h
            for _ in range(5):
                mid = (below + above) * 0.5
                below, above = (mid, above) if coll.solid((x, y, mid)) else (below, mid)
            return round(above, 2)
        h -= step
    return None


SKULL_RISE = 0.4        # wu above the collision floor: the resting height of every place (floor + 0.4, 0.05 wu from the pill middle)


def pick_surface(coll, origin, direction, max_dist=400.0, step=0.1):
    """The last open point before the ray first meets solid collision (an arena_bake.Coll), within 1 / 64 of a step, or None.
    A ray that starts inside solid (a camera in a wall) first has to leave it."""
    o = [float(v) for v in origin]
    d = [float(v) for v in direction]
    norm = math.sqrt(sum(v * v for v in d))
    if norm == 0.0:
        return None
    d = [v / norm for v in d]
    at = lambda t: (o[0] + d[0] * t, o[1] + d[1] * t, o[2] + d[2] * t)
    t, open_before = 0.0, False
    while t <= max_dist:
        solid = coll.solid(at(t))
        if open_before and solid:
            lo, hi = t - step, t
            for _ in range(6):
                mid = (lo + hi) * 0.5
                lo, hi = (lo, mid) if coll.solid(at(mid)) else (mid, hi)
            return at(lo)   # the open side of the surface
        open_before = open_before or not solid
        t += step
    return None


def place_from_ray(coll, origin, direction):
    """(x, y, z) of a skull resting on the collision floor under the point the ray hits, or None (no hit, or no floor under it)."""
    hit = pick_surface(coll, origin, direction)
    if hit is None:
        return None
    floor = floor_under(coll, hit[0], hit[1], hit[2], reach_up=0.3)
    if floor is None:
        return None
    return (round(hit[0], 2), round(hit[1], 2), round(floor + SKULL_RISE, 2))
