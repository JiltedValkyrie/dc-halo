"""#320 "Move actor here": where a right click on the level puts the selected actor, and what is wrong with that spot. No Qt, no GL.

The click is a world ray; `skulls.pick_surface` finds the open point in front of the first solid collision it meets, `skulls.floor_under` the floor under it (the same
collision the game walks on, `bsp/<name>.dcc`). The actor keeps the height above the floor it had (a flying or hovering one stays up) and its facing (nothing here turns it).
The result is stored as the ordinary profile offset (State.set_offset: the move is NEW offset = old offset + the shift, at most cp.OFFSET_MAX per axis), so "changed from the
original" and Reset are the existing ones.

Every check text says (estimate). The collision checks are ESTIMATES from the collision tree alone (it holds no walk surfaces, scripts or AI firing positions): slope, the body inside solid, headroom, no floor.
"""
from __future__ import annotations

import math
import struct
from pathlib import Path

import numpy as np
from dataclasses import dataclass, field

from . import skulls as SK

WALK_SLOPE_DEG = 45.0      # a floor steeper than this is not walkable for a biped (estimate; the game's own limit lives in the biped's physics tag)
BODY_LOW = 0.3             # wu above the floor: a point inside the body (feet area)
HEAD_ROOM = 1.6            # wu above the floor an upright biped needs open (the Chief's pill is about 1.5 wu tall)
SLOPE_STEP = 0.4           # wu: the floor is sampled this far each side to get the slope
GROUND_REACH = 1.0         # wu: the actor's own floor is the one within this under its position, else it already floats or the BSP has none there


@dataclass
class Spot:
    point: tuple                         # (x, y, z) world: where the actor's origin goes
    floor: "float | None"                # collision floor z under the click (None: no floor found)
    slope: "float | None" = None         # degrees
    checks: list = field(default_factory=list)   # [(code, text)] problems at that spot (empty: nothing found)


def slope_degrees(coll, x, y, z, step=SLOPE_STEP):
    """Slope of the floor around (x, y) in degrees from four samples a step away (None when a sample finds no floor: a ledge counts as steep elsewhere)."""
    heights = []
    for dx, dy in ((step, 0.0), (-step, 0.0), (0.0, step), (0.0, -step)):
        f = SK.floor_under(coll, x + dx, y + dy, z, reach_up=2.0, depth=2.0)
        if f is None:
            return None
        heights.append(f)
    gx = (heights[0] - heights[1]) / (2.0 * step)
    gy = (heights[2] - heights[3]) / (2.0 * step)
    return math.degrees(math.atan(math.hypot(gx, gy)))


def own_ground(coll, position):
    """Height of an actor's origin above the floor under it (0 when none within GROUND_REACH)."""
    f = SK.floor_under(coll, position[0], position[1], position[2], reach_up=0.3, depth=GROUND_REACH)
    return 0.0 if f is None else max(0.0, round(position[2] - f, 3))


def spot_from_ray(coll, origin, direction, position):
    """The Spot an actor now at `position` gets for a click ray, or None when the ray hits nothing. Checks are filled in (see the module text)."""
    hit = SK.pick_surface(coll, origin, direction)
    if hit is None:
        return None
    floor = SK.floor_under(coll, hit[0], hit[1], hit[2], reach_up=0.3)
    lift = own_ground(coll, position)
    z = (hit[2] if floor is None else floor) + lift
    spot = Spot((round(hit[0], 3), round(hit[1], 3), round(z, 3)), floor)
    spot.checks = check_spot(coll, spot, lift)
    return spot


def check_spot(coll, spot, lift=0.0):
    """Problems at a Spot: [(code, text)]. `lift` = the actor's height above the floor (its body is measured from the floor, not from a floating origin)."""
    out = []
    x, y, z = spot.point
    if spot.floor is None:
        return [("move_no_floor", "There is no floor under that point in this level: the actor would float or fall (estimate).")]
    spot.slope = slope_degrees(coll, x, y, spot.floor)
    if spot.slope is None:
        out.append(("move_ledge", "That spot is at the edge of the floor (no floor a step away): the actor may fall (estimate)."))
    elif spot.slope > WALK_SLOPE_DEG:
        out.append(("move_not_walkable", f"Not walkable (estimate): the floor there is {spot.slope:.0f} degrees steep (over {WALK_SLOPE_DEG:g})."))
    base = spot.floor + lift
    column = [base + 0.1 * i for i in range(1, int(HEAD_ROOM / 0.1) + 1)]      # up the body, 0.1 wu apart
    if any(coll.solid((x, y, h)) for h in column if h <= base + BODY_LOW + 0.2):
        out.append(("move_inside_geometry", "Inside geometry (estimate): the actor's body would be in solid level collision."))
    elif any(coll.solid((x, y, h)) for h in column):
        out.append(("move_low_ceiling", f"Low ceiling (estimate): less than {HEAD_ROOM:g} wu of headroom over that spot."))
    return out


def leaf_clusters(dcv_path):
    """The leaf -> cluster table (int16, -1 = no cluster) of a built BSP's `.dcv` file (src/level.c loads it as leaf_clusters: 'DCPV' | count | words, the PVS, then 'DCLF' | leaf count,
    one int16 per leaf), or None when the file or the table is missing (a legacy map: the runtime then tests cluster boxes and the editor says nothing)."""
    try:
        data = Path(dcv_path).read_bytes()
        magic, count, words = struct.unpack_from("<4sII", data, 0)
        if magic != b"DCPV" or count > 256 or words != (count + 31) // 32:     # level.c: the whole PVS (and so the table after it) is dropped on a bad header
            return None
        off = 12 + count * words * 4
        tag, leaves = struct.unpack_from("<4sI", data, off)
        if tag != b"DCLF" or not 0 < leaves <= 65536:
            return None
        table = np.frombuffer(data, "<i2", leaves, off + 8)
        if len(table) != leaves or (table < -1).any() or (table >= count).any():   # level.c: an entry outside -1 .. cluster count discards the table (cluster_at then tests the boxes)
            return None
        return table
    except (OSError, struct.error, ValueError):
        return None


def nav_check(coll, clusters, point):
    """[(code, text)] when the AI has no nav cell at `point`: src/level.c cluster_at (coll_point_leaf, then leaf_clusters[leaf]) is -1 there. Without a cluster the port's pathing has no
    cell at the start, so the actor has no path to its first go-to. `coll.leaf(p)` is arena_bake.Coll's coll_point_leaf (-1 inside solid). No table: nothing is said."""
    if clusters is None:
        return []
    leaf = coll.leaf(point) if hasattr(coll, "leaf") else None
    if leaf is None:
        return []
    cluster = int(clusters[leaf]) if 0 <= leaf < len(clusters) else -1
    if cluster >= 0:
        return []
    return [("move_no_nav", "No nav cell at the start (estimate): the level has no cluster there, so the AI has no path to its first go-to (the same lookup the game uses, level.c cluster_at).")]


START_NEAR = 8.0          # wu: an AI spawn closer than this to a player start is where the player appears (estimate; distance only, no sight line)


def data_checks(entities, mover, point):
    """Problems that come from the scenario data alone: [(code, text)] for moving the AI spawn `mover` (a resolved Entity) to `point`. Uses the gameplay markers the editor already holds:
    START markers (player starting locations, same BSP) and TRIGGER volumes (the package's volume boxes, same BSP). Only for an AI spawn. NOT available from data: the AI's firing positions
    and the scripts that name the encounter or squad (the editor does not read ai.bin or the script bytecode), so those are not checked."""
    if mover is None or mover.source != "gameplay" or getattr(mover.marker, "spawn_id", None) is None:
        return []
    out = []
    bsp = mover.bsp
    p = np.asarray(point, np.float64)
    old = np.asarray(mover.position, np.float64)
    near = []
    inside = []
    for e in entities:
        mk = e.marker if e.source == "gameplay" else None
        if mk is None or (bsp is not None and e.bsp is not None and e.bsp != bsp):
            continue
        if mk.text == "START":
            d = float(np.linalg.norm(np.asarray(e.position, np.float64) - p))
            if d < START_NEAR and d < float(np.linalg.norm(np.asarray(e.position, np.float64) - old)):
                near.append(d)
        elif mk.text == "TRIGGER" and mk.matrix is not None and mk.switch is None:
            try:
                local = np.linalg.solve(np.asarray(mk.matrix, np.float64), np.append(p, 1.0))[:3]
            except np.linalg.LinAlgError:
                continue
            if all(lo <= v <= hi for v, lo, hi in zip(local, mk.lmin, mk.lmax)):
                inside.append(e.label)
    if near:
        out.append(("move_near_start", f"Near a player start: {min(near):.1f} wu away (under {START_NEAR:g} wu, and closer than before): the player would meet it on arrival (estimate, distance only)."))
    if inside:
        out.append(("move_in_volume", f"Inside trigger volume {', '.join(inside[:3])}{' and more' if len(inside) > 3 else ''}: a script that tests the volume will see this enemy there (estimate: the scripts are not read)."))
    return out
