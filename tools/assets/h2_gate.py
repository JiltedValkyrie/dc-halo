#!/usr/bin/env python3
r"""Zanzibar's house gate (#569, MULTIPLAYER): its moving parts as separate props, the table the engine moves them by (src/mp_gate.h), and its open sound.

  python tools/assets/h2_gate.py --map bloodgulch [--plan]     (the "h2-gate-audio" step: after "h2-ambience", before "sfx")
  The step also bakes Waterworks' crusher sounds (h2_crusher.py).

Halo: DCE DEPARTURE (Halo 2 data, no OpenCE counterpart). The engine follows OpenCE's device rules (devices/devices.c, device_controls.c; src/mp_gate.h says which).

What the map holds (zanzibar.map, read 2026-12-11):
  machine house_gate: 13 nodes, every vertex on one node (rigid parts: the two gate halves, two locks, four bars, two folding ramps of two pieces, the frame). Its graph has
    one clip, device:position, 16 frames. The clip's channels are OFFSETS from the bind pose: frame 0 is the bind pose, the gate closed (read as absolute values the
    halves would sit 0.48 below the floor); the last frame has the halves 2 m apart each way, the bars and locks pulled into the walls and the ramps folded flat over
    the threshold.
  The device floats (Halo 2 decomp src/devices.cpp, update 1225-1343), checked against OpenCE:
    +0xC0 / +0xC4 (0 / 900): the speed and acceleration the decomp's position path reads
    (1324-1343). The gate has no power group; with a speed of 0 this path would not move it.
    +0xC8 / +0xCC (0.2 / 900) powered and +0xD0 / +0xD4 (0 / 900) depowered position speed and
    acceleration, blended by power: what OpenCE's position update reads (devices/devices.c
    468-510: powered and depowered blend, delay ticks and delay effect, positive and negative
    stop effects) and what the port runs. The decomp calls this path power (1258-1307). The
    gate opens at 0.2 a second, full speed in one tick: 5 s. No scenario script moves the gate,
    so how Halo 2 itself opens it is not confirmed; the 5 s is OpenCE's rule on Halo 2 data.
  control house_gate_control (scnr +0xB8, h2_objects.KINDS): the keypad on the gate house wall. ctrl +0x118 type 0 (toggle), +0x11A triggers when 0 (touch),
    +0x124 the action string zanzibar_gate_action, whose English text is "Hold <action> to open the gate" (the map's English strings).
    Its model (keypad) has one marker group, "screenglow", and no "front" marker (mode +0x58, rows of 12 B: name string id, markers block): usable from both sides.
  scenario device part of a machine / control row +0x34 power group s16, +0x36 position group s16, +0x38 flags u32 (OpenCE devices.h:19-23 order) LIKELY:
    gate and keypad have power group -1 (a new group at 1.0, devices.c:1035-1039) and position group 0; the not usable bit (4) is clear.
  obje +0x04 bounding radius (keypad 0.2, gate 2.56), +0x08 bounding offset (gate 1.07 up): LIKELY (the values fit the meshes).
  the scenario's device group 0 "gate": initial value 0, flags 1 (changes only once); gate and keypad both name it.
  the open sound sound\ambience\device_machines\zanzibar_house_gate\house_gate_open: one permutation,
    6.08 s, 44.1 kHz stereo. It is the machine's positive start effect (+0xE0, a snd! tag; decomp
    devices.cpp 1297, OpenCE devices.c 521-522): it plays when the gate starts to move.
  the opened sound ...\house_gate_opened: one permutation, 8.64 s, 44.1 kHz stereo. It is the positive
    stop effect (+0xF0; decomp devices.cpp 1295, OpenCE devices.c 510-511): it plays when the gate
    reaches its end while opening. The negative effects (+0xE8, +0xF8) are empty: closing is silent.

Each part becomes a prop model whose vertices are in the part's own node space (model space less the node's bind position; every bind rotation is identity), placed at
rest where the bind pose puts it; the table gives, for each part and frame, the part's rotation and position in the gate's model space.

Table 'DCGT' (gate_<arena>.bin in the host folder, little endian, every field 4 byte aligned):
  head 100 B  'DCGT', version u32 (2), parts u32, frames u32, rate f32 (position a second), sound tag u32 (0xFFFFFFFF none),
              gate position f32 x3, gate yaw pitch roll f32 x3 (radians, as the .pl rows), gate centre f32 x3 (world, the sound's place),
              keypad centre f32 x3 (world), keypad forward f32 x3 (world, unit), keypad radius f32, keypad flags u32 (bit 0 usable from both sides, bit 1 not usable),
              acceleration f32 (position a second squared), opened sound tag u32 (0xFFFFFFFF none)
  parts       x 32 B { model tag u32, flags u32 (bit 0 solid while closed or moving), box lo f32 x3, box hi f32 x3 (the part's own space) }
  frames      parts x frames x 28 B { rotation quaternion f32 x4 (x y z w, standard), position f32 x3 }: the part's space -> the gate's model space

The sounds: one block `h2gate` (area zanzibar) with two entries, mono. SOUND_TAG (open) is baked
at SOUND_RATE (6.08 s fits the 65,534 sample cap below 10,778 Hz); SOUND_DONE_TAG (opened, 8.64 s)
at SOUND_DONE_RATE (the cap allows 7,584 Hz at most).
Output of the sound step (assets_build/<host>/): h2gate/open.dat, sfx/play_blocks_h2gate.json (read by sfx_areas.py), h2gate/h2gate.json (the report)."""
import json
import struct
import sys
import tempfile
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

BS = chr(92)
SOUND_DIR = ("sound", "ambience", "device_machines", "zanzibar_house_gate")
GATES = {
    "zanzibar": dict(machine=BS.join(("scenarios", "objects", "multi", "zanzibar", "house_gate", "house_gate")),
                     control=BS.join(("scenarios", "objects", "multi", "zanzibar", "gate_control", "house_gate_control")),
                     sound=BS.join(SOUND_DIR + ("house_gate_open",)),
                     opened=BS.join(SOUND_DIR + ("house_gate_opened",))),
}
HEAD = b"DCGT"
VERSION = 2
HEAD_ROW = struct.Struct("<4sIIIfI3f3f3f3f3ffIfI")
PART_ROW = struct.Struct("<II3f3f")
FRAME_ROW = struct.Struct("<4f3f")
assert HEAD_ROW.size == 100 and PART_ROW.size == 32 and FRAME_ROW.size == 28
PART_SOLID = 1
# apart from the other synthetic sfx tags (h2snd 0x4F560000, vehicle_audio 0x4F570000,
# h2_ambience 0x4F580000, mp_banshee_audio 0x4F5A0000, mp_h2_sounds 0x4D570000)
SOUND_TAG = 0x4F590000
SOUND_DONE_TAG = 0x4F590001   # the opened sound: the same block, a second entry
SOUND_RATE = 10500
SOUND_DONE_RATE = 7500      # 8.64 s x 7,500 = 64,808 samples, under the AICA's 65,534
SOUND_BLOCK = "h2gate"
MACH_RATE = 0xC8          # mach: powered position speed, position a second (h2_props.spin)
MACH_ACCEL = 0xCC         # mach: powered position acceleration, a second squared
KEY_BOTH_SIDES, KEY_NOT_USABLE = 1, 2   # src/mp_gate.h MP_GATE_KEY_*
MODE_MARKER_GROUPS = 0x58
DEVICE_PART = 0x34        # scnr machine / control row: power group s16, position group s16, flags u32
DEVICE_INITIALLY_OFF, DEVICE_NOT_USABLE = 1 << 1, 1 << 4   # OpenCE devices.h:19-23
OBJE_RADIUS, OBJE_OFFSET = 0x04, 0x08


def _tag(mp, group, name):
    return mp.tag_offset(group, name)


def _hlmt(mp, group, name):
    """(render model, graph) of an object tag"""
    hl = mp.ref_name(mp.u32(_tag(mp, group, name) + 0x38))
    h = mp.tag_offset("hlmt", hl)
    return mp.ref_name(mp.u32(h + 4)), mp.ref_name(mp.u32(h + 0x14))


def _sphere(mp, group, name, position, R):
    """(world centre, radius) of an object's bounding sphere: obje +0x04 radius, +0x08 offset in the object's frame (R rows forward, left, up)"""
    o = _tag(mp, group, name)
    radius, = struct.unpack_from("<f", mp.m, o + OBJE_RADIUS)
    offset = np.array(struct.unpack_from("<3f", mp.m, o + OBJE_OFFSET), np.float64)
    return position + R.T @ offset, float(radius)


def _has_marker(mp, model, name):
    """the render model has a marker group called `name` (mode +0x58: rows of 12 B, the name string id first)"""
    n, o = mp.block(mp.tag_offset("mode", model), MODE_MARKER_GROUPS)
    return any(mp.sid(mp.u32(o + 0x0C * k)) == name for k in range(n))


def _key_flags(mp, model, row):
    """MP_GATE_KEY_* of the keypad: both sides with no "front" marker (OpenCE devices.c:1075-1094); not usable when the scenario says so or its power
    group does not start at 1.0 (devices.c:895-927, :1035-1039). row: the control's scenario row (file offset)."""
    power, _position = struct.unpack_from("<hh", mp.m, row + DEVICE_PART)
    flags, = struct.unpack_from("<I", mp.m, row + DEVICE_PART + 4)
    so = mp.off(next(t for t in mp.tags if t[0] == "scnr")[2])
    if power >= 0:   # scnr +0xA0 device groups: rows of 0x2C (name 32 B, initial value f32, flags u32)
        n, go = mp.block(so, 0xA0)
        on = power < n and struct.unpack_from("<f", mp.m, go + 0x2C * power + 32)[0] == 1.0
    else:
        on = not flags & DEVICE_INITIALLY_OFF
    return (0 if _has_marker(mp, model, "front") else KEY_BOTH_SIDES) | (KEY_NOT_USABLE if flags & DEVICE_NOT_USABLE or not on else 0)


def _pose(nodes, clip, frame):
    """the 4x4 model-space world of every node at `frame`: bind translation + the clip's offset, the clip's rotation (bind rotations are identity)"""
    from h2_cortana_anims import quat_to_mat
    W = []
    for i, n in enumerate(nodes):
        t = np.array(n["translation"], np.float64)
        q = np.array(n["rotation"], np.float64)
        if i in clip["pos"]:
            t = t + np.asarray(clip["pos"][i][frame], np.float64)
        if i in clip["rot"]:
            q = np.asarray(clip["rot"][i][frame], np.float64)
        M = np.eye(4)
        M[:3, :3] = quat_to_mat(q)
        M[:3, 3] = t
        W.append(W[n["parent"]] @ M if n["parent"] >= 0 else M)
    return W


def node_mesh(mesh, tris, sel, positions, normals):
    """The triangles `sel` of `mesh` as a mesh of their own, vertices renumbered.
    positions, normals: the full per-vertex arrays to take them from (offset or posed already)."""
    used = np.unique(tris[sel])
    remap = -np.ones(len(mesh["positions"]), np.int64)
    remap[used] = np.arange(len(used))
    uv = np.asarray(mesh["uv"], np.float64)[used] if mesh["uv"] is not None else None
    return dict(positions=positions[used], uv=uv,
                normals=normals[used] if normals is not None else None,
                tris=remap[tris[sel]],
                shaders=[s for s, k in zip(mesh["shaders"], sel) if k],
                nodes=1)


def split(mp, pl, short):
    """The gate placement `pl` (h2_objects.placements) of arena `short` as parts, or None when it is not that arena's gate:
    dict(angles, position, R, rate, centre, radius, keypad dict(centre, forward, radius, flags) or None, parts [dict(node, name, key, mesh, rest, lo, hi, solid, q (F, 4), t (F, 3))])"""
    g = GATES.get(short)
    if not g or pl["kind"] != "machine" or pl["tag"] != g["machine"]:
        return None
    import h2_codecs
    import h2_objects as h2o
    from h2_cortana_anims import mat_to_quat
    model, graph = _hlmt(mp, "mach", g["machine"])
    nodes = mp.render_model(model)["nodes"]
    if any(abs(abs(n["rotation"][3]) - 1.0) > 1e-4 for n in nodes):
        raise ValueError(f"{short} gate: a node's bind rotation is not identity (the part spaces assume it)")
    clip = h2_codecs.decode(mp, graph, "device:position")
    frames = clip["frames"]
    poses = [_pose(nodes, clip, f) for f in range(frames)]
    bind = np.array([p[:3, 3] for p in _pose(nodes, dict(pos={}, rot={}), 0)])
    mesh = h2o.model_mesh(mp, model)
    tris = np.asarray(mesh["tris"], np.int64)
    tri_node = mesh["bones"][tris[:, 0]]
    if np.any(mesh["bones"][tris] != tri_node[:, None]):
        raise ValueError(f"{short} gate: a triangle spans two nodes (the parts must be rigid)")
    rate, accel = struct.unpack_from("<ff", mp.m, _tag(mp, "mach", g["machine"]) + MACH_RATE)
    assert MACH_ACCEL == MACH_RATE + 4
    centre, radius = _sphere(mp, "mach", g["machine"], pl["position"], pl["R"])
    parts = []
    for node in range(len(nodes)):
        sel = tri_node == node
        if not sel.any():
            continue
        normals = np.asarray(mesh["normals"], np.float64) if mesh["normals"] is not None else None
        offset = np.asarray(mesh["positions"], np.float64) - bind[node]
        part_mesh = node_mesh(mesh, tris, sel, offset, normals)
        pos = part_mesh["positions"]
        R = np.array([poses[f][node][:3, :3] for f in range(frames)])
        q = mat_to_quat(R)
        for f in range(1, frames):   # one hemisphere, so the runtime's normalised lerp takes the short way between frames
            if np.dot(q[f], q[f - 1]) < 0:
                q[f] = -q[f]
        t = np.array([poses[f][node][:3, 3] for f in range(frames)])
        moves = bool(np.abs(t - t[0]).max() > 1e-4 or np.abs(q - q[0]).max() > 1e-4)
        parts.append(dict(node=node, name=nodes[node]["name"], key=f"{model}#{nodes[node]['name']}", mesh=part_mesh,
                          rest=pl["position"] + pl["R"].T @ bind[node], lo=pos.min(0), hi=pos.max(0), solid=moves, q=q, t=t))
    keypad = None
    for c in h2o.placements(mp):
        if c["kind"] == "control" and c["tag"] == g["control"]:
            kc, kr = _sphere(mp, "ctrl", g["control"], c["position"], c["R"])
            kind = next(k for k in h2o.KINDS if k[0] == "control")
            row = mp.block(mp.off(next(t for t in mp.tags if t[0] == "scnr")[2]), kind[1])[1] + kind[2] * c["index"]
            keypad = dict(centre=kc, forward=c["R"][0] / np.linalg.norm(c["R"][0]), radius=kr, flags=_key_flags(mp, _hlmt(mp, "ctrl", g["control"])[0], row))
            break
    return dict(short=short, angles=pl["angles"], position=np.asarray(pl["position"], np.float64), R=pl["R"], rate=float(rate), accel=float(accel), frames=frames,
                centre=centre, radius=radius, keypad=keypad, parts=parts)


def table(gate, tags) -> bytes:
    """the 'DCGT' table of a split() gate; tags: the model tag of each part, in gate["parts"] order"""
    k = gate["keypad"] or dict(centre=np.zeros(3), forward=np.array([1.0, 0.0, 0.0]), radius=0.0, flags=0)
    out = bytearray(HEAD_ROW.pack(HEAD, VERSION, len(gate["parts"]), gate["frames"], gate["rate"], SOUND_TAG,
                                  *gate["position"], *gate["angles"], *gate["centre"],
                                  *k["centre"], *k["forward"], k["radius"], k["flags"],
                                  gate["accel"], SOUND_DONE_TAG))
    for p, tag in zip(gate["parts"], tags):
        out += PART_ROW.pack(tag, PART_SOLID if p["solid"] else 0, *p["lo"], *p["hi"])
    for p in gate["parts"]:
        for q, t in zip(p["q"], p["t"]):
            out += FRAME_ROW.pack(*q, *t)
    return bytes(out)


def report(gate) -> dict:
    return dict(parts=len(gate["parts"]), solid=sum(p["solid"] for p in gate["parts"]), frames=gate["frames"], rate=round(gate["rate"], 4), accel=round(gate["accel"], 4),
                keypad=None if gate["keypad"] is None else dict(centre=[round(float(v), 3) for v in gate["keypad"]["centre"]], radius=gate["keypad"]["radius"],
                                                                forward=[round(float(v), 3) for v in gate["keypad"]["forward"]], flags=gate["keypad"]["flags"]),
                table_bytes=HEAD_ROW.size + len(gate["parts"]) * (PART_ROW.size + gate["frames"] * FRAME_ROW.size))


# ---------------------------------------------------------------------------------------------------- the open sound
def arenas_of(host: str) -> list:
    import mp_maps
    import h2map
    return [a for a in GATES if mp_maps.MP_H2_HOSTED.get(a) == host and a in mp_maps.MP_H2_OBJECTS and h2map.find_map(a + ".map") is not None]


def bake_sound(mp, name: str, tmp: Path, out_rate: int = SOUND_RATE) -> dict:
    """the first permutation of `name`, mono at out_rate, AICA ADPCM:
    dict(data, size, rate, samples, seconds)"""
    import ambient_bank as ab
    import h2snd
    rate, enc, comp, perms = h2snd.read_leaf(mp, name)
    if rate is None or comp != h2snd.XBOX_ADPCM or enc not in (0, 1) or not perms:
        raise ValueError(f"{name}: encoding {enc} compression {comp} rate {rate} (expected mono or stereo Xbox ADPCM)")
    ch = 2 if enc == 1 else 1
    pcm = ab.decode_chain([perms[0][1]], 1, rate, ch, h2snd.ffmpeg_path(), out_rate, tmp, "h2gate")
    if len(pcm) > 65534:
        raise ValueError(f"{name}: {len(pcm)} samples at {out_rate} Hz, past the AICA's 65,534")
    data = ab.adpcm(pcm, out_rate, h2snd.kos_wav2adpcm(), tmp, "h2gate")
    seconds = round(len(pcm) / out_rate, 3)
    return dict(data=data, size=len(data), rate=out_rate, samples=len(pcm), seconds=seconds)


def export(host: str, plan_only: bool = False):
    import halotags as ht
    import h2map
    map_dir = ht.ROOT / "assets_build" / host
    stale = [map_dir / "sfx" / "play_blocks_h2gate.json", map_dir / "h2gate" / "open.dat", map_dir / "h2gate" / "h2gate.json"]
    arenas = arenas_of(host)
    if not arenas:
        if not plan_only:
            for f in stale:
                f.unlink(missing_ok=True)
        print(f"h2_gate {host}: no gate arena: no gate sound")
        return None
    blocks, data, rep = [], bytearray(), dict(map=host, arenas={})
    for arena in arenas:
        mp = h2map.H2Map(h2map.find_map(arena + ".map"))
        try:
            with tempfile.TemporaryDirectory() as t:
                s = bake_sound(mp, GATES[arena]["sound"], Path(t))
                done = bake_sound(mp, GATES[arena]["opened"], Path(t), SOUND_DONE_RATE)
        finally:
            mp.close()
        while len(data) % 32:
            data.append(0)
        entries = []
        for tag, sound in ((SOUND_TAG, s), (SOUND_DONE_TAG, done)):
            while len(data) % 32:
                data.append(0)
            entries.append(dict(tag=tag, file="h2gate/open.dat", offset=len(data),
                                size=sound["size"], rate=sound["rate"],
                                channels=1, samples=sound["samples"]))
            data += sound["data"]
        blocks.append(dict(name=SOUND_BLOCK, bsps=[arena], entries=entries))
        aica = sum((x["size"] + 31) // 32 * 32 for x in (s, done))
        rep["arenas"][arena] = dict(
            bytes=s["size"] + done["size"], aica_bytes=aica,
            open=dict(bytes=s["size"], seconds=s["seconds"], rate=s["rate"]),
            opened=dict(bytes=done["size"], seconds=done["seconds"], rate=done["rate"]))
        for label, sound in (("open", s), ("opened", done)):
            kb = sound["size"] / 1024
            how = "planned only" if plan_only else "written"
            print(f"h2_gate {host}: {arena} {label} sound {sound['seconds']} s at "
                  f"{sound['rate']} Hz, {kb:.1f} KB of AICA ({how})")
    if len(blocks) > 1:
        raise ValueError(f"h2_gate {host}: one block name, {len(blocks)} arenas")
    if not plan_only:
        (map_dir / "h2gate").mkdir(parents=True, exist_ok=True)
        (map_dir / "sfx").mkdir(parents=True, exist_ok=True)
        (map_dir / "h2gate" / "open.dat").write_bytes(bytes(data))
        (map_dir / "sfx" / "play_blocks_h2gate.json").write_text(json.dumps({"blocks": blocks}, indent=1), encoding="utf-8")
        (map_dir / "h2gate" / "h2gate.json").write_text(json.dumps(rep, indent=1), encoding="utf-8")
    return rep


def main(argv=None):
    import argparse
    import bake_limits
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--map", required=True, help="the host map folder (assets_build/<map>), e.g. bloodgulch")
    ap.add_argument("--plan", action="store_true", help="bake in a temp folder and print the numbers; writes nothing")
    a = ap.parse_args(argv)
    bake_limits.apply()
    export(a.map, a.plan)
    import h2_crusher   # Waterworks' crusher sounds ride this step (their own block and report)
    h2_crusher.export(a.map, a.plan)


if __name__ == "__main__":
    main()
