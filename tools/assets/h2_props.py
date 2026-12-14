#!/usr/bin/env python3
"""A Halo 2 arena's placed props (scenery, machines, crates) as separate placed objects: one model per distinct prop in the host folder's models.pak, one
.pl row per placement (the engine's placed-object path: src/level.c load_models, draw_models; convert_placements.py row format).

Halo: DCE DEPARTURE (no OpenCE counterpart: Halo 2 data). Decided 2026-12-10: the props are separate objects, as a Halo CE map's scenery is, not copies merged
into the level mesh: each model is held once, and each placement is culled on its own (OBJECT DISTANCE and the view).
  - the mesh: h2_objects.model_mesh, cut by h2_level_cut.cut_prop (convert_h2bsp.object_sources' cut);
  - the model: one static node (a Halo 2 prop's mesh is in model space), its shaders the arena's own material table (the bases in <short>.objects.h2bm,
    tag ids from convert_h2bsp.material_table), built as the Halo 2 guns and arms are (h2_chief.Model);
  - a placement whose scale is not 1 takes its own scaled copy of the model (a .pl row has no scale);
  - every row is kind 0 (scenery) at rest pose; a machine that turns on the spot (spin(): Zanzibar's blades, wheel and flywheels, Foundation's fans)
    gets a row in the spin table, and the engine turns its placements at the Halo 2 rate; Zanzibar's gate is split into its moving parts (h2_gate.py,
    the 'DCGT' table); a prop listed in h2_prop_motion.MOTIONS (the teleporters, Ascension's
    antennas, Midship's holo signs) is split into its moving parts, each a spin or swing row;
    the other machines that move otherwise (elevators) stand still;
  - weapons laid out as scenery are skipped (the port's guns are Halo CE's), as before;
  - the props' solids stay in the level's collision (convert_h2bsp.object_collision), unchanged.
Tags: MODEL_TAG_BASE + 256 x the arena's place in h2_maps.ARENAS + the model's number: one block per arena, so the arenas a host folder carries never share a tag.

  collect(b, mp, shaders) -> (protos, places, gates)      shaders: the material list, the props' shaders appended (as object_sources does)
  build(short, protos, places, mtable, none, gates, uvx) -> (archive, pl, spins, report, gate)   archive: a 'DCMP' of the models; pl: the 'DCPL' rows; spins: the 'DCSP' table;
                                                                                            gate: the 'DCGT' table or b\"\""""
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

BS = chr(92)
MODEL_TAG_BASE = 0x00F60000   # below the Halo 2 guns' 0x00F80000 (h2_weapon_model.MODEL_TAG_BASE)
PL_KIND_SCENERY = 0
PL_ROW = struct.Struct("<I3f3fBBH16x")   # convert_placements.py: model tag, x y z, yaw pitch roll, kind, representation, cull, halo (zero)
assert PL_ROW.size == 48
SPIN_HEAD = b"DCSP"                    # the machines that turn on the spot (spin(); src/level.c prop_spin_load): 'DCSP' | count u32 | count x 8 B rows
SPIN_ROW = struct.Struct("<IBbH")      # model tag, axis (0 x, 1 y, 2 z), direction (+1 / -1), ticks per turn (30 a second)
assert SPIN_ROW.size == 8
SWING_AXIS0 = 3                        # a swing row's axis byte: 3 + the axis (old engines skip it)
SLIDE_AXIS0 = 6                        # a slide row's axis byte: 6 + the axis (old engines skip it)
SWING_KEYS = struct.Struct("<HH")      # per swing and slide row, after the rows: count, 0, f32 keys
UNREADABLE = []                        # collect(): "model: reason", each unreadable model


def arena_number(short: str) -> int:
    import h2_maps
    return (h2_maps.ARENAS + tuple(n[:-4] for n in h2_maps.PACK_MAPS)).index(short)   # a Map Pack arena numbers after the retail ones


def _shader_rows(m, shaders, index):
    mt = []
    for s in m["shaders"]:
        if s not in index:
            index[s] = len(shaders)
            shaders.append(s)
        mt.append(index[s])
    return np.array(mt, np.int64)


def collect(b, mp, shaders):
    """-> (protos {(model name, scale): dict(mesh, mt (shader index per triangle), label)}, places [(key, position, (yaw, pitch, roll))], gates [h2_gate.split()]).
    The props' shaders are appended to `shaders` (index into it per triangle). A gate (h2_gate.GATES, #569) becomes one model per moving part, keyed
    ("<model>#<node>", 1.0), each placed where the closed gate puts it."""
    import h2_objects as h2o
    import h2_level_cut as h2lc
    import h2_gate
    import h2_prop_motion
    short = b.name.split(BS)[-1]
    index = {s: i for i, s in reversed(list(enumerate(shaders)))}
    meshes, protos, places, gates = {}, {}, [], []
    UNREADABLE.clear()
    for pl in h2o.placements(mp):
        gate = h2_gate.split(mp, pl, short)
        if gate is not None:
            for p in gate["parts"]:
                m, _rep = h2lc.cut_prop(p["mesh"])
                protos[(p["key"], 1.0)] = dict(mesh=m, mt=_shader_rows(m, shaders, index), label=p["key"].split(BS)[-1], spin=None)
                places.append(((p["key"], 1.0), np.asarray(p["rest"], np.float64), tuple(float(a) for a in pl["angles"])))
            gates.append(gate)
            continue
        move = h2_prop_motion.motion(mp, pl, short)
        if move is not None and move["parts"]:
            _add_parts(move, pl, protos, places, shaders, index)
            continue
        name = h2o.model_name(mp, pl["tag"])
        if not name or name.startswith("objects" + BS + "weapons" + BS):
            continue
        if name not in meshes:
            try:
                m = h2o.model_mesh(mp, name)
            except h2o.h2map.H2Error as exc:
                UNREADABLE.append(f"{name.split(BS)[-1]}: {exc}")
                m = None
            if m is not None and len(m["tris"]):
                m, _rep = h2lc.cut_prop(m)
            meshes[name] = m
        m = meshes[name]
        if m is None or not len(m["tris"]):
            continue
        key = (name, round(float(pl["scale"]), 4))
        if key not in protos:
            protos[key] = dict(mesh=m, mt=_shader_rows(m, shaders, index), label=name.split(BS)[-1], spin=spin(mp, pl["tag"]) if pl["kind"] == "machine" else None)
            if move is not None and move["whole"]:
                _set_motion(protos[key], move["whole"])
                protos[key]["events"] = move.get("events")
        places.append((key, np.asarray(pl["position"], np.float64), tuple(float(a) for a in pl["angles"])))
    return protos, places, gates


def _set_motion(proto, kind):
    """proto["spin"] = (axis, direction, ticks a turn), proto["swing"] = (axis, ticks, angles)
    or proto["slide"] = (axis, ticks, offsets)"""
    proto[kind[0]] = kind[1:]


def _add_parts(move, pl, protos, places, shaders, index):
    """a moving prop (h2_prop_motion.motion): one model and one row per part, each cut alone"""
    import h2_level_cut as h2lc
    angles = tuple(float(a) for a in pl["angles"])
    for p in move["parts"]:
        key = (p["key"], 1.0)
        if key not in protos:
            m, _rep = h2lc.cut_prop(p["mesh"])
            protos[key] = dict(mesh=m, mt=_shader_rows(m, shaders, index),
                               label=p["key"].split(BS)[-1], spin=None, gaps=move["gaps"])
            if p["kind"] is not None:
                _set_motion(protos[key], p["kind"])
        rest = np.asarray(pl["position"], np.float64) + pl["R"].T @ p["pivot"]
        places.append((key, rest, angles))


def spin_table(tags, protos):
    """the 'DCSP' table: the spin rows, the swing rows, the slide rows, each swing row's keys, each
    slide row's keys, then the events table (h2_crusher.table) when a prop has events"""
    import h2_crusher
    turning = sorted((tags[k], p) for k, p in protos.items() if k in tags and p["spin"])
    swinging = sorted((tags[k], p) for k, p in protos.items() if k in tags and p.get("swing"))
    sliding = sorted((tags[k], p) for k, p in protos.items() if k in tags and p.get("slide"))
    out = SPIN_HEAD + struct.pack("<I", len(turning) + len(swinging) + len(sliding))
    out += b"".join(SPIN_ROW.pack(t, *p["spin"]) for t, p in turning)
    out += b"".join(SPIN_ROW.pack(t, SWING_AXIS0 + p["swing"][0], 1, p["swing"][1])
                    for t, p in swinging)
    out += b"".join(SPIN_ROW.pack(t, SLIDE_AXIS0 + p["slide"][0], 1, p["slide"][1])
                    for t, p in sliding)
    for _t, p in swinging:
        out += _keys(p["swing"][2])
    for _t, p in sliding:
        out += _keys(p["slide"][2])
    out += h2_crusher.table([(t, p["events"]) for t, p in sliding if p.get("events")])
    return out, turning, swinging


def _keys(values):
    keys = np.asarray(values, np.float32)
    return SWING_KEYS.pack(len(keys), 0) + keys.astype("<f4").tobytes()


def spin(mp, tag):
    """(axis 0 x / 1 y / 2 z, direction +1 / -1, ticks per turn at 30 a second) of a machine that turns on the spot, or None (it moves some other way, or
    not at all). A spinner's graph is one node at the model's origin and one clip, device:position, whose frames turn that node about one model axis in
    even steps, the last frame back at the first: one turn per device position. Its device runs the position at the rate the mach tag holds at +0xC8
    (position per second: Zanzibar's blades and wheel 1/30, flywheels 0.2, Foundation's fans 1/30; the gate 0.2 and Cyclotron's elevator 0.4167 are
    the open and travel rates of machines that move otherwise; LIKELY, the field order of OpenCE devices/device_definitions.h). Quaternions are plain."""
    import h2_objects as h2o
    try:
        o = mp.tag_offset("mach", tag)
        hl = mp.ref_name(mp.u32(o + 0x38))
        model = mp.ref_name(mp.u32(mp.tag_offset("hlmt", hl) + 4)) if hl else ""
        graph = mp.ref_name(mp.u32(mp.tag_offset("hlmt", hl) + 0x14)) if hl else ""
        if not model or not graph:
            return None
        nodes = mp.render_model(model)["nodes"]
        g = mp.animation_graph(graph)
    except h2o.h2map.H2Error:
        return None
    if len(nodes) != 1 or np.abs(np.array(nodes[0]["translation"], np.float64)).max() > 1e-3 or len(g["animations"]) != 1 or g["animations"][0]["name"] != "device:position":
        return None
    a = g["animations"][0]
    size, locator = g["groups"][a["group"]]
    c = mp.raw(locator, size)[a["offset"] + a["default_size"]:a["offset"] + a["default_size"] + a["data_size"]]
    if len(c) < 32 or c[0] != 3 or c[1] != 1 or a["frames"] < 3 or 32 + a["frames"] * 8 > len(c):
        return None
    q = np.frombuffer(c, "<i2", a["frames"] * 4, 32).reshape(-1, 4) / 32767.0
    q = q * np.where(q[:, 3:4] < 0, -1.0, 1.0)   # q and -q are one rotation
    angles = 2 * np.arctan2(np.linalg.norm(q[:, :3], axis=1), q[:, 3])
    axis = int(np.abs(q[:, :3]).sum(0).argmax())
    if np.abs(np.delete(q[:, :3], axis, 1)).max() > 0.01 or angles[0] > 0.01 or angles[-1] > 0.01:
        return None   # not about one axis, or not a whole turn
    signed = angles * np.sign(q[:, axis] + 1e-12)
    step = np.angle(np.exp(1j * np.diff(signed)))   # each frame's turn, wrapped to (-pi, pi]
    if np.abs(step - step.mean()).max() > 0.01 or abs(abs(step.sum()) - 2 * np.pi) > 0.01:
        return None
    rate = struct.unpack_from("<f", mp.m, o + 0xC8)[0]
    if not 0.001 < rate < 30.0:
        return None
    return axis, 1 if step.sum() > 0 else -1, int(round(30.0 / rate))


def _normals(pos, tris, given):
    if given is not None:
        return np.asarray(given, np.float64)
    n = np.zeros_like(pos)
    f = np.cross(pos[tris[:, 1]] - pos[tris[:, 0]], pos[tris[:, 2]] - pos[tris[:, 0]])
    for k in range(3):
        np.add.at(n, tris[:, k], f)
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)


def model_blob(proto, scale, mtable, none, uvx=None):
    """One static DCMD: a root node, a part per shader used. uvx: shader -> its base map's uv transform (#602, convert_h2bsp.material_table), the identity when absent."""
    import convert_models as cm
    import h2_chief as hc
    m = proto["mesh"]
    tris = np.asarray(m["tris"], np.int64).reshape(-1, 3)
    used = np.unique(tris)
    remap = -np.ones(len(m["positions"]), np.int64)
    remap[used] = np.arange(len(used))
    pos = np.asarray(m["positions"], np.float64)[used] * scale
    uv = np.asarray(m["uv"], np.float64)[used] if m["uv"] is not None else np.zeros((len(used), 2))
    nrm = _normals(np.asarray(m["positions"], np.float64), tris, m["normals"])[used]
    tris = remap[tris]
    uvx = uvx or {}
    shaders = sorted(set(int(x) for x in proto["mt"]))
    part_uv = {sh: uv * np.array(uvx[sh][:2]) + np.array(uvx[sh][2:]) if sh in uvx else uv for sh in shaders}   # #602: each part's own base map transform
    spans = [np.abs(part_uv[sh][np.unique(tris[proto["mt"] == sh])]) for sh in shaders if (proto["mt"] == sh).any()]
    span = np.concatenate(spans) if spans else np.zeros((0, 2))
    us = max(1.0, float(np.ceil(span[:, 0].max()))) if len(span) else 1.0
    vs = max(1.0, float(np.ceil(span[:, 1].max()))) if len(span) else 1.0
    root = [dict(parent=-1, translation=(0.0, 0.0, 0.0), rotation=(0.0, 0.0, 0.0, 1.0))]
    model = hc.Model(cm, None, hc.node_rows(root), 1, us, vs)
    zero = np.zeros(len(pos), np.uint8)
    full = np.full(len(pos), 32767, np.uint16)
    v_cache = {}
    report = dict(vertices=0, triangles=0, shaders=0)
    for sh in shaders:
        key = uvx.get(sh)
        if key not in v_cache:
            v_cache[key] = hc.vout(cm, pos, nrm, part_uv[sh], zero, zero, full, us, vs)
        v_all = v_cache[key]
        tag, kind, _two = mtable[sh]
        sel = tris[proto["mt"] == sh]
        if not len(sel):
            continue
        keep = np.unique(sel)
        local = -np.ones(len(pos), np.int64)
        local[keep] = np.arange(len(keep))
        base = 0xFFFFFFFF if tag == none else int(tag)
        model.shaders.append((base, base, int(kind)))
        model.details.append(cm.DETAIL_EMPTY)
        model.envs.append(None)
        model.part(len(model.shaders) - 1, v_all[keep], local[sel])
        report["vertices"] += len(keep)
        report["triangles"] += len(sel)
        report["shaders"] += 1
    if not model.parts:
        return None, report
    blob = bytes(model.blob(len(model.parts)))
    report["bytes"] = len(blob)
    return blob, report


def build(short, protos, places, mtable, none, gates=(), uvx=None):
    """-> (archive: 'DCMP' of the prop models, pl: 'DCPL' rows, spins: 'DCSP' table, report, gate: the 'DCGT' table of the arena's gate or b"" (h2_gate.table))"""
    import h2_gate
    import h2_weapon_model as wm
    first = MODEL_TAG_BASE + 256 * arena_number(short)
    archive = b"DCMP" + struct.pack("<I", 0)
    tags, models = {}, {}
    for k, (key, proto) in enumerate(sorted(protos.items(), key=lambda kv: kv[0])):
        if k >= 256:
            raise ValueError(f"{short}: more than 256 prop models")
        blob, rep = model_blob(proto, key[1], mtable, none, uvx)
        if blob is None:
            continue
        wm.check(blob)
        tags[key] = first + k
        archive = wm.add_model_blob(archive, tags[key], blob)
        models[f"{proto['label']} x{key[1]:g}" if key[1] != 1.0 else proto["label"]] = dict(rep, tag=hex(tags[key]))
    rows = [PL_ROW.pack(tags[key], *[float(c) for c in pos], *ang, PL_KIND_SCENERY, 0, 0) for key, pos, ang in places if key in tags]
    pl = b"DCPL" + struct.pack("<I", len(rows)) + b"".join(rows)
    spins, turning, swinging = spin_table(tags, protos)
    report = dict(models=len(models), placements=len(rows), model_bytes=sum(r["bytes"] for r in models.values()),
                  vertices=sum(r["vertices"] for r in models.values()), per_model=models,
                  spin={p["label"]: dict(axis="xyz"[p["spin"][0]], direction=p["spin"][1], ticks_per_turn=p["spin"][2]) for _t, p in turning})
    if swinging:
        report["swing"] = {p["label"]: _swing_report(p["swing"]) for _t, p in swinging}
    sliding = [p for p in protos.values() if p.get("slide")]
    if sliding:
        report["slide"] = {p["label"]: _slide_report(p) for p in sliding}
    gaps = {k.split(BS)[-1]: round(v, 2) for _t, p in turning for k, v in p.get("gaps", {}).items()}
    if gaps:
        report["spin_gap_degrees"] = gaps
    if len(gates) > 1:
        raise ValueError(f"{short}: {len(gates)} gates, the engine moves one")
    gate = b""
    for g in gates:
        g = dict(g, parts=[p for p in g["parts"] if (p["key"], 1.0) in tags])   # a part cut to nothing has no model and no row
        gate = h2_gate.table(g, [tags[(p["key"], 1.0)] for p in g["parts"]])
        report["gate"] = h2_gate.report(g)
    return archive, pl, spins, report, gate


def _slide_report(proto):
    import h2_crusher
    axis, ticks, offsets = proto["slide"]
    report = dict(axis="xyz"[axis], ticks_per_cycle=ticks, frames=len(offsets),
                  travel=round(float(np.ptp(offsets)), 3))
    if proto.get("events"):
        report["events"] = h2_crusher.report(proto["events"])
    return report


def _swing_report(swing):
    axis, ticks, keys = swing
    deg = np.degrees(np.asarray(keys, np.float64))
    return dict(axis="xyz"[axis], ticks_per_cycle=ticks, frames=len(keys),
                min_deg=round(float(deg.min()), 2), max_deg=round(float(deg.max()), 2))


def merge(models_pak: bytes, archive: bytes) -> bytes:
    """the host's models.pak with every model of `archive` added (replaced when its tag is there)"""
    import h2_weapon_model as wm
    count, = struct.unpack_from("<I", archive, 4)
    for t, o, s in (struct.unpack_from("<III", archive, 8 + 12 * i) for i in range(count)):
        models_pak = wm.add_model_blob(models_pak, t, archive[o:o + s])
    return models_pak
