"""campaign/bodies.bin: the scenario bipeds that are placed dead (OpenCE units.c unit_place, scenario unit flag _scenario_unit_dead_bit).

A biped placement whose `flags` bit 0 is set is created dead: unit_place starts the soft kill animation (damage direction BACK, part 0) and
puts it on frame MAX(0, frame_count - 4) at once, deletes its weapons and marks it _object_cannot_be_garbage_bit / _unit_placed_here_dead_bit.
The runtime (src/level.c placed_bodies_*) turns each row into a src/corpse.c body with `placed` set.

  'DCBD' | count u32 | count x ROW
  ROW (60 bytes, little endian): name i32 (scenario object name, -1 none), model_tag u32, bsp u32, x y z f32, yaw f32, flags u32,
        graph u32, pose char[24]
  flags bit 0: 'not automatic' (the placement is `not placed`: object_create makes the body, objects.c object_new_from_scenario skips it at
        load); bit 1: the position is an objects_attach target, not the placement's own.
  graph / pose: the custom_animation a script plays on the body (graph = antr tag index, 0xFFFFFFFF none, pose = the clip name). The runtime
        plays it when the model's own graph is that antr and has the clip, else the placed-dead kill clip.

Why this file and not the .pl: the .pl (convert_placements.py) cannot say where the object_create of a name that a script attaches to
another object puts it, and an a10 .pl must not move a byte. a10 has no bodies.bin (campaign_maps PLACED_DEAD_OBJECTS is a30's).

objects_attach (OpenCE objects.c:4126 object_attach_to_marker): with an empty child marker the child's origin and forward/up take the
parent marker's world transform. This tool bakes that transform once, for a scenery parent, at the parent's bind pose (the pod of
a30 does not animate): marker (model node chain x marker) rotated by the placement's yaw/pitch/roll, Rz(yaw) Ry(pitch) Rx(roll) like
src/level.c rotation(). The body's facing is the marker's forward axis (yaw only: corpses turn about Z).
"""
import math
import struct

import numpy as np

NONE = 0xFFFFFFFF
BODY_ROW = struct.Struct("<iIIffffII24s")
POSE_MAX = 23
FLAG_NOT_AUTOMATIC = 1
FLAG_ATTACHED = 2
DEAD_FLAG = 1   # scenario biped `flags` bit 0 (units.c _scenario_unit_dead_bit)


def rotation_matrix(yaw, pitch, roll):
    """Rz(yaw) * Ry(pitch) * Rx(roll), the matrix src/level.c rotation() builds for a placement."""
    cy, sy, cp, sp, cr, sr = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch), math.cos(roll), math.sin(roll)
    return np.array([[cy * cp, cy * sp * sr - sy * cr, cy * sp * cr + sy * sr],
                     [sy * cp, sy * sp * sr + cy * cr, sy * sp * cr - cy * sr],
                     [-sp, cp * sr, cp * cr]])


def dead_bipeds(inv):
    """{object name index: biped placement index} of the named bipeds that are placed dead."""
    out = {}
    for name_index, row in enumerate(inv.get("object names", [])):
        if row.get("object type") != "biped":
            continue
        placements = inv.get("bipeds") or []
        index = row.get("object index", -1)
        if 0 <= index < len(placements) and placements[index]["flags"] & DEAD_FLAG and placements[index]["name"] == name_index:
            out[name_index] = index
    return out


def marker_world(markers, scn, inv, parent_name, marker_name):
    """((x, y, z), yaw) of marker `marker_name` on the scenery placement that object name `parent_name` names, in the world.
    markers: cinematic_markers.Markers over the map; scn: the halotags scenario node."""
    import cinematic_markers as cmk
    row = inv["object names"][parent_name]
    if row.get("object type") != "scenery":
        raise ValueError(f"objects_attach parent {row.get('name')!r} is a {row.get('object type')}, only scenery parents are baked")
    placement = scn["scenery"][row["object index"]]
    model = markers.object_tag(parent_name).node["model"].tag
    node, local = markers.marker(model, marker_name)
    world = []
    for n in model.node["nodes"]:
        m = cmk.matrix(n["default rotation"], n["default translation"])
        parent = n["parent node index"]
        world.append(world[parent] @ m if parent >= 0 else m)
    full = (world[node] if node >= 0 else np.eye(4)) @ local
    rot = rotation_matrix(*[float(v) for v in placement["rotation"]])
    pos = np.array([float(v) for v in placement["position"]]) + rot @ full[:3, 3]
    forward = rot @ full[:3, 0]
    return tuple(float(v) for v in pos), math.atan2(forward[1], forward[0])


def body_table(inv, biped_models, attachments, customs, bsp_of, world_of, hidden=()):
    """-> (rows, notes). rows: packed BODY_ROW per placed-dead biped placement that a BSP holds; notes: one line per body (audit).

    biped_models: biped palette index -> model tag (or NONE); attachments: {child name: (parent name, parent marker)}; customs: {unit name:
    (antr tag index, clip name)}; bsp_of(pos) -> BSP index or None; world_of(parent name, marker) -> (pos, yaw); hidden: biped placement indexes the editor pin
    hides (cutscene_profiles.hidden_bodies; her pod hide 2026-11-20): no row, so the runtime makes no body and loads no model for it."""
    rows, notes = [], []
    names = inv.get("object names", [])
    for index, p in enumerate(inv.get("bipeds") or []):
        if not p["flags"] & DEAD_FLAG:
            continue
        palette = p["type"]
        model = biped_models[palette] if 0 <= palette < len(biped_models) else NONE
        label = names[p["name"]]["name"] if 0 <= p["name"] < len(names) else f"biped:{index}"
        if index in hidden:
            notes.append(f"{label}: hidden by the editor pin, no body")
            continue
        if model == NONE:
            notes.append(f"{label}: palette entry {palette} has no model, no body")
            continue
        pos, yaw, flags = [float(v) for v in p["position"]], float(p["rotation"][0]), (p["not placed"] & 1) * FLAG_NOT_AUTOMATIC
        if p["name"] in attachments:
            parent, marker = attachments[p["name"]]
            pos, yaw = world_of(parent, marker)
            flags |= FLAG_ATTACHED
        bsp = bsp_of(pos)
        if bsp is None:
            notes.append(f"{label}: no BSP holds {[round(v, 2) for v in pos]}, no body")
            continue
        graph, pose = customs.get(p["name"], (NONE, ""))
        if len(pose.encode("ascii")) > POSE_MAX:
            raise ValueError(f"{label}: clip name {pose!r} longer than {POSE_MAX}")
        rows.append(BODY_ROW.pack(p["name"], model, bsp, *pos, yaw, flags, graph, pose.encode("ascii").ljust(24, b"\0")))
        notes.append(f"{label}: BSP {bsp}, {'attached ' if flags & FLAG_ATTACHED else ''}"
                     f"{'script created' if flags & FLAG_NOT_AUTOMATIC else 'automatic'}"
                     f"{', custom ' + pose if pose else ''}")
    return rows, notes


def body_blob(rows):
    """campaign/bodies.bin; None when the map has no placed-dead body."""
    return b"DCBD" + struct.pack("<I", len(rows)) + b"".join(rows) if rows else None
