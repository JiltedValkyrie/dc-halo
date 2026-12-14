#!/usr/bin/env python3
"""A Halo 2 prop's looping motion as parts the engine turns (MULTIPLAYER; src/level.c prop_spin_*).

Halo: DCE DEPARTURE (Halo 2 data, no OpenCE counterpart). Visual only: the solids stay in the
level's collision. Only the props named in MOTIONS move; every other prop stays as h2_props.py
bakes it.

The clip: a scenery prop's "idle" (one frame a tick, looping back to frame 0 after the last), or a
machine's "device:position" (its device runs the position at the mach tag's rate, +0xC8, position a
second; the last frame is the first again). Each node that has triangles is one rigid part. A part
moves when its turn from frame 0 changes; it must turn about one model axis through a fixed point
(no translation), or the prop is left as it is.

  spin   the turn reaches a whole turn, one way, at the end of the loop: a constant rate (the
         Halo 2 keys are within a few degrees of it; the row lists the worst gap);
  swing  the turn comes back to frame 0 without wrapping: a keyed angle table, blended linearly;
  slide  (a machine whose one node only moves, along one model axis, and comes back): a keyed
         offset table in world units from frame 0, blended linearly. The clip's sound and shake
         events (h2_crusher.py) come with it.

Parts: the static nodes merge into one part ("<model>#static"); each moving node is its own part
("<model>#<node>"), its vertices at its frame-0 pose about its pivot (the node's position, model
space), placed at the prop's position + R.T @ pivot with the prop's angles (h2_gate.split does the
same). A one-node prop that moves keeps its whole model.

  motion(mp, pl, short) -> None, or dict(whole: kind or None, parts: [dict(key, mesh, pivot, kind)])
  kind: ("spin", axis, direction, ticks a turn)
        or ("swing", axis, ticks a cycle, angles (radians))
        or ("slide", axis, ticks a cycle, offsets (wu)); with it the dict has events (or None)"""
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

BS = chr(92)
TELEPORTER = BS.join(("objects", "multi", "2way_teleporter", "2way_teleporter"))
TELEPORTER_VARIANT = BS.join(("objects", "multi", "2way_teleporter_variant",
                              "2way_teleporter_variant"))
# Keyed by the level's own name (h2_props.collect): Beaver Creek's level is "beavercreek".
CRUSHER = BS.join(("scenarios", "objects", "multi", "waterworks", "main_crusher", "main_crusher"))
MOTIONS = {
    "ascension": (TELEPORTER,
                  BS.join(("scenarios", "objects", "multi", "ascension", "antenna", "antenna"))),
    "coagulation": (TELEPORTER,),
    "waterworks": (TELEPORTER, CRUSHER),
    "beavercreek": (TELEPORTER,),
    "warlock": (TELEPORTER,),
    "containment": (TELEPORTER,),
    "gemini": (TELEPORTER_VARIANT,),
    "midship": (BS.join(("scenarios", "objects", "covenant", "residential", "holo_panels",
                         "holo_hallway_signs", "holo_hallway_signs")),),
}
CLIPS = {"scenery": ("scen", "idle"), "machine": ("mach", "device:position")}
MACH_RATE = 0xC8          # mach: position a second (h2_props.spin)
TICKS_A_SECOND = 30.0
STILL = 1e-4              # a turn below this (matrix entries) is no motion
OFF_AXIS = 0.01           # a turn's matrix entries off its axis must stay below this
FIXED_PIVOT = 1e-3        # the pivot may drift this far (world units) over the clip
WHOLE_TURN = np.radians(1.0)   # a spin ends this close to a whole turn
CLOSED = 0.01             # a swing ends this close (radians) to where it began
SWING_KEYS_MAX = 255      # src/level.c: key_count is a u8
SLIDE_MIN = 0.01          # a slide shorter than this (wu) is no motion
SLIDE_OFF_AXIS = 0.01     # the other two axes may move this far (wu)
SLIDE_BIND = 0.01         # frame 0 may sit this far (wu) from the model's own pose


def _graph(mp, group, tag):
    """(render model, animation graph) of an object tag"""
    hl = mp.ref_name(mp.u32(mp.tag_offset(group, tag) + 0x38))
    h = mp.tag_offset("hlmt", hl)
    return mp.ref_name(mp.u32(h + 4)), mp.ref_name(mp.u32(h + 0x14))


def _axis_turn(D):
    """(axis, signed angles) of turns D (F, 3, 3) about one model axis, or None. Right-handed."""
    for a in range(3):
        b, c = (a + 1) % 3, (a + 2) % 3
        off = np.abs(D[:, a, [b, c]]).max() + np.abs(D[:, [b, c], a]).max()
        if off < OFF_AXIS and np.abs(D[:, a, a] - 1.0).max() < OFF_AXIS:
            return a, np.arctan2(D[:, c, b] - D[:, b, c], D[:, b, b] + D[:, c, c])
    return None


def _kind(axis, angles, ticks):
    """spin or swing for one loop of angles (the first frame repeated at the end), or None"""
    keys = np.unwrap(angles - angles[0])
    steps = np.diff(keys)
    total = keys[-1]
    if abs(abs(total) - 2 * np.pi) < WHOLE_TURN and (np.all(steps > 0) or np.all(steps < 0)):
        return ("spin", axis, 1 if total > 0 else -1, ticks)
    if abs(total) < CLOSED and np.abs(keys).max() < np.pi and len(keys) <= SWING_KEYS_MAX:
        keys[-1] = 0.0
        return ("swing", axis, ticks, keys)
    return None


def spin_gap(kind, angles):
    """the largest gap (degrees) between a spin's constant rate and the Halo 2 keys"""
    keys = np.unwrap(angles - angles[0]) * kind[2]
    even = np.linspace(0.0, 2 * np.pi, len(keys))
    return float(np.degrees(np.abs(keys - even).max()))


def motion(mp, pl, short):
    """the moving parts of placement `pl` (h2_objects.placements) in arena `short`, or None"""
    import h2_codecs
    import h2_gate
    import h2_objects as h2o
    if pl["tag"] not in MOTIONS.get(short, ()) or pl["kind"] not in CLIPS:
        return None
    if abs(pl["scale"] - 1.0) > 1e-4:
        return None
    group, clip_name = CLIPS[pl["kind"]]
    try:
        model, graph = _graph(mp, group, pl["tag"])
        nodes = mp.render_model(model)["nodes"]
        clip = h2_codecs.decode(mp, graph, clip_name)
        mesh = h2o.model_mesh(mp, model)
    except (h2o.h2map.H2Error, h2_codecs.CodecError):
        return None
    if any(abs(abs(n["rotation"][3]) - 1.0) > 1e-4 for n in nodes):
        return None
    tris = np.asarray(mesh["tris"], np.int64)
    tri_node = mesh["bones"][tris[:, 0]]
    if np.any(mesh["bones"][tris] != tri_node[:, None]):
        return None
    frames = clip["frames"]
    if pl["kind"] == "scenery":
        ticks = frames
        loop = list(range(frames)) + [0]
    else:
        rate, = struct.unpack_from("<f", mp.m, mp.tag_offset(group, pl["tag"]) + MACH_RATE)
        if not 0.001 < rate < TICKS_A_SECOND:
            return None
        ticks = int(round(TICKS_A_SECOND / rate))
        loop = list(range(frames))
    poses = [h2_gate._pose(nodes, clip, f) for f in range(frames)]
    bind = np.array([p[:3, 3] for p in h2_gate._pose(nodes, dict(pos={}, rot={}), 0)])
    if pl["kind"] == "machine":
        slide = _slide(tri_node, poses, bind, loop, ticks)
        if slide is not None:
            return dict(whole=slide, parts=[], gaps={}, events=_events(mp, pl, ticks))
    return _parts(model, nodes, mesh, tris, tri_node, poses, bind, loop, ticks)


def _slide(tri_node, poses, bind, loop, ticks):
    """("slide", axis, ticks, offsets) when the one node that has triangles only moves along one
    model axis and ends where it began (offsets: wu from frame 0), else None"""
    used = sorted(set(int(n) for n in tri_node))
    if len(used) != 1 or len(loop) > SWING_KEYS_MAX:
        return None
    node = used[0]
    t = np.array([poses[f][node][:3, 3] for f in loop])
    R = np.array([poses[f][node][:3, :3] for f in loop])
    if np.abs(R - np.eye(3)).max() > STILL:
        return None
    if np.abs(t[0] - bind[node]).max() > SLIDE_BIND or np.abs(t[-1] - t[0]).max() > FIXED_PIVOT:
        return None
    delta = t - t[0]
    span = delta.max(0) - delta.min(0)
    axis = int(span.argmax())
    if span[axis] < SLIDE_MIN or np.delete(span, axis).max() > SLIDE_OFF_AXIS:
        return None
    return ("slide", axis, ticks, delta[:, axis])


def _events(mp, pl, ticks):
    """the machine's clip events on its cycle (h2_crusher.events); None for any other machine"""
    import h2_crusher
    if pl["tag"] not in h2_crusher.CRUSHERS.values():
        return None
    return h2_crusher.events(mp, pl["tag"], ticks)


def _parts(model, nodes, mesh, tris, tri_node, poses, bind, loop, ticks):
    """motion()'s result from the posed nodes, or None"""
    import h2_gate
    positions = np.asarray(mesh["positions"], np.float64)
    normals = np.asarray(mesh["normals"], np.float64) if mesh["normals"] is not None else None
    posed = positions.copy()
    posed_n = normals.copy() if normals is not None else None
    moving = []
    for node in sorted(set(int(n) for n in tri_node)):
        t = np.array([poses[f][node][:3, 3] for f in loop])
        R = np.array([poses[f][node][:3, :3] for f in loop])
        if np.abs(t - t[0]).max() > FIXED_PIVOT:
            return None
        D = R @ R[0].T
        on = mesh["bones"] == node
        if np.abs(D - np.eye(3)).max() < STILL:
            posed[on] = (positions[on] - bind[node]) @ R[0].T + t[0]
            if posed_n is not None:
                posed_n[on] = normals[on] @ R[0].T
            continue
        turn = _axis_turn(D)
        if turn is None:
            return None
        kind = _kind(turn[0], turn[1], ticks)
        if kind is None:
            return None
        moving.append((node, kind, t[0], R[0], turn[1]))
    if not moving:
        return None
    if len(set(int(n) for n in tri_node)) == 1:
        return _whole(model, moving[0])
    parts, gaps = [], {}
    still = ~np.isin(tri_node, [m[0] for m in moving])
    if still.any():
        static = h2_gate.node_mesh(mesh, tris, still, posed, posed_n)
        parts.append(dict(key=f"{model}#static", mesh=static, pivot=np.zeros(3), kind=None))
    for node, kind, pivot, R0, angles in moving:
        on = mesh["bones"] == node
        local = positions.copy()
        local[on] = (positions[on] - bind[node]) @ R0.T
        local_n = None
        if normals is not None:
            local_n = normals.copy()
            local_n[on] = normals[on] @ R0.T
        key = f"{model}#{nodes[node]['name']}"
        part = h2_gate.node_mesh(mesh, tris, tri_node == node, local, local_n)
        parts.append(dict(key=key, mesh=part, pivot=pivot, kind=kind))
        gaps[key] = _gap(kind, angles)
    return dict(whole=None, parts=parts, gaps=gaps)


def _whole(model, move):
    """the one node's motion as the whole model's: about the model's origin, from the bind pose"""
    _node, kind, pivot, R0, angles = move
    if np.abs(pivot).max() > FIXED_PIVOT or np.abs(R0 - np.eye(3)).max() > STILL:
        return None
    return dict(whole=kind, parts=[], gaps={model: _gap(kind, angles)})


def _gap(kind, angles):
    """spin_gap of a spin, 0 for a swing (its keys are Halo 2's)"""
    return spin_gap(kind, angles) if kind[0] == "spin" else 0.0
