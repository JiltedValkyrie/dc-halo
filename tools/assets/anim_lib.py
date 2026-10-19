"""Decode Halo `antr` (ModelAnimations) tag blobs from tags.pak: node lists and per-frame node transforms.

Uncompressed layout (flag 'compressed data' clear; the gameplay graphs are all uncompressed, only the cinematic ones are not):
  per animation, rotation/translation/scale flag bitmaps (64 bit each, bit n = node n animated).
  default data: for the nodes NOT animated: per node in order: rotation (int16 x4 quat xyzw, /32767), translation (3 f32), scale (f32)
  frame data (frame_count x frame_size): per animated node in order: rotation, translation, scale
"""
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht  # noqa: E402

SC = ht.schema()
AF = SC.fields("ModelAnimationsAnimation")
RF = SC.fields("ModelAnimations")
ANIM_SIZE = SC.struct_size("ModelAnimationsAnimation")
NODE_SIZE = SC.struct_size("ModelAnimationsAnimationGraphNode")


def cstr(b):
    return b.split(b"\0")[0].decode("latin-1")


def bits(lo, hi, n):
    v = lo | (hi << 32)
    return [bool(v >> i & 1) for i in range(n)]


class Anim:
    pass


def quaternion6(data, offset):
    """Xbox's packed 4x12-bit quaternion, per OpenCE quaternion_decompress_6byte."""
    a, b, c = struct.unpack_from("<3H", data, offset)
    words = [(a >> 12) | (a & 0xfff0), ((b >> 4) & 0xff0) | (a & 15) | (a << 12),
             ((((c >> 4) & 0xf00) | (b & 0xf0)) >> 4) | (b << 8), ((c >> 8) & 15) | (c << 4)]
    q = np.array([((v & 65535) ^ 32768) - 32768 for v in words], np.float32)
    norm = np.linalg.norm(q)
    return q / norm if norm > 0 else np.array([0, 0, 0, 1], np.float32)


def compressed_frames(data, count, frames, rotation_flags, translation_flags, scale_flags):
    """Expand source keyframes offline. Runtime retains its bounded DCN2 sampler.

    Layout follows OpenCE model_animations.c; frame zero uses the node default
    when its first explicit key lies later. Quaternion interpolation uses the
    shortest hemisphere and normalization, as the source engine does.
    """
    offsets = struct.unpack_from("<11I", data)
    if any(o > len(data) for o in offsets):
        raise ValueError("compressed animation offset outside frame data")
    output = []
    layouts = ((rotation_flags, 44, *offsets[:3], 6),
               (translation_flags, *offsets[3:7], 12),
               (scale_flags, *offsets[7:11], 4))
    for kind, (flags, headers, indices, defaults, values, size) in enumerate(layouts):
        dim = (4, 3, 1)[kind]
        result = np.empty((frames, count, dim), np.float32)
        adjusted = 0
        for node in range(count):
            def value(offset):
                if offset < 0 or offset + size > len(data):
                    raise ValueError("truncated compressed animation value")
                return quaternion6(data, offset) if kind == 0 else np.frombuffer(data, "<f4", dim, offset).copy()
            default = value(defaults + (adjusted if kind == 2 else node) * size) if kind != 2 or flags[node] else np.ones(1, np.float32)
            result[:, node] = default
            if not flags[node]:
                continue
            header = struct.unpack_from("<I", data, headers + adjusted * 4)[0]
            adjusted += 1
            first, length = header >> 12, header & 4095
            if not length:
                continue
            ticks = np.frombuffer(data, "<u2", length, indices + first * 2).astype(np.int32)
            if ticks[-1] >= frames or np.any(ticks[1:] <= ticks[:-1]):
                raise ValueError("invalid compressed keyframe order")
            keys = [value(values + (first + k) * size) for k in range(length)]
            if ticks[0] != 0:
                ticks = np.concatenate(([0], ticks)); keys.insert(0, default)
            keys = np.asarray(keys)
            if kind == 0:
                for k in range(1, len(keys)):
                    if np.dot(keys[k - 1], keys[k]) < 0:
                        keys[k] *= -1
            for component in range(dim):
                result[:, node, component] = np.interp(np.arange(frames), ticks, keys[:, component])
            if kind == 0:
                result[:, node] /= np.maximum(np.linalg.norm(result[:, node], axis=1, keepdims=True), 1e-20)
        if not np.isfinite(result).all():
            raise ValueError("non-finite compressed animation")
        output.append(result)
    return output[0], output[1], output[2][:, :, 0]


def device_animations(antr):
    """antr node (halotags) -> (position, power) antr animation indices of devices[0] (-1 none).  OpenCE devices.c
    device_preprocess_node_orientations: animations[0] is the position overlay, [1] the power overlay."""
    devices = antr["devices"]
    if not len(devices):
        return -1, -1
    slots = [x["animation"] for x in devices[0]["animations"]]
    pick = lambda k: slots[k] if k < len(slots) and slots[k] is not None and slots[k] >= 0 else -1  # noqa: E731
    return pick(0), pick(1)


def load_antr(blob, decode_compressed=False, model_nodes=None):
    """-> (nodes[(name, parent)], [Anim]) with Anim.name, type, frames, loop, next, flags, info (dx dy dyaw..), data

    model_nodes: the model's node dicts (halotags `nodes`, with "name" and "parent node index").  Machine graphs (doors) have no
    node list of their own: OpenCE animates the model's own nodes, so when the antr list is empty the graph's nodes are
    synthesised from the model's (names and parents) and the clips' node_count is checked against that."""
    nn, no, _ = struct.unpack_from("<III", blob, RF["nodes"][0])
    synth = None
    if nn == 0 and model_nodes is not None and len(model_nodes):
        synth = [(n["name"], int(n["parent node index"]) if n["parent node index"] is not None and n["parent node index"] >= 0 else -1) for n in model_nodes]
        nn = len(synth)
    na, ao, _ = struct.unpack_from("<III", blob, RF["animations"][0])
    nodes = list(synth) if synth else []
    for i in range(0 if synth else nn):
        b = no + NODE_SIZE * i
        nodes.append((cstr(blob[b:b + 32]), struct.unpack_from("<h", blob, b + 36)[0]))
    anims = []
    for k in range(na):
        b = ao + ANIM_SIZE * k
        g = lambda n, f: struct.unpack_from(f, blob, b + AF[n][0])  # noqa: E731
        a = Anim()
        a.name = cstr(blob[b:b + 32])
        a.type, a.frames, a.frame_size, a.info_type = g("type", "<H")[0], g("frame count", "<H")[0], g("frame size", "<H")[0], g("frame info type", "<H")[0]
        a.node_count = g("node count", "<H")[0]
        a.loop, a.next = g("loop frame index", "<H")[0], g("next animation", "<h")[0]
        a.flags = g("flags", "<H")[0]
        a.sound, a.sound_frame = g("sound", "<h")[0], g("sound frame index", "<h")[0]
        # bipeds.c animation_left/right_foot_frame_index (private_left_foot_frame_index): the frames that make a footstep; 0 and 0 = none
        a.left_foot, a.right_foot = g("left foot frame index", "<B")[0], g("right foot frame index", "<B")[0]
        a.compressed = bool(a.flags & 1)
        if (a.compressed and not decode_compressed) or a.node_count != nn:
            a.data = None
            anims.append(a)
            continue
        tf, rf, sf = (bits(*g(n, "<2I"), nn) for n in ("node transform flag data", "node rotation flag data", "node scale flag data"))
        a.rot_flags, a.pos_flags = rf, tf   # the tag's own animated-node flags (an overlay applies only these: models/model_animations.c overlay_animation_apply)
        def tag_data(n):
            size, _, _, off = g(n, "<4I")
            return blob[off:off + size]
        dd, fd, fi = tag_data("default data"), tag_data("frame data"), tag_data("frame info")
        if a.compressed:
            offset = g("offset to compressed data", "<I")[0]
            a.rot, a.pos, a.scale = compressed_frames(fd[offset:], nn, a.frames, rf, tf, sf)
            a.info, a.data = fi, True
            anims.append(a)
            continue
        # defaults
        rot = np.zeros((nn, 4), np.float32); rot[:, 3] = 1
        pos = np.zeros((nn, 3), np.float32)
        scl = np.ones(nn, np.float32)
        o = 0
        for n in range(nn):   # nodes in order; per node rotation, translation, scale (only the parts that are not animated)
            if not rf[n]:
                rot[n] = np.frombuffer(dd, "<i2", 4, o) / 32767.0; o += 8
            if not tf[n]:
                pos[n] = np.frombuffer(dd, "<f4", 3, o); o += 12
            if not sf[n]:
                scl[n] = np.frombuffer(dd, "<f4", 1, o)[0]; o += 4
        R = np.tile(rot, (a.frames, 1, 1)); P = np.tile(pos, (a.frames, 1, 1)); S = np.tile(scl, (a.frames, 1))
        for f in range(a.frames):
            o = f * a.frame_size
            for n in range(nn):
                if rf[n]:
                    R[f, n] = np.frombuffer(fd, "<i2", 4, o) / 32767.0; o += 8
                if tf[n]:
                    P[f, n] = np.frombuffer(fd, "<f4", 3, o); o += 12
                if sf[n]:
                    S[f, n] = np.frombuffer(fd, "<f4", 1, o)[0]; o += 4
        a.rot, a.pos, a.scale = R, P, S
        a.info = fi
        a.data = True
        anims.append(a)
    return nodes, anims


def quat_matrix(q):
    """xyzw -> 3x3 rotation matrix (standard convention)"""
    x, y, z, w = q / np.linalg.norm(q)
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
