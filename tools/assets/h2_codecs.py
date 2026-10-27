#!/usr/bin/env python3
"""Halo 2 (Xbox retail) jmad animation codecs, decoded whole: every frame of every node's rotation and translation.

  python tools/assets/h2_codecs.py <map> <jmad tag> [clip ...]     # read only: decode and print each clip's verification

An asset source for the user-requested Halo 2 Cortana clips in the DREAMCAST MAGIC viewer (h2_cortana_anims.py), never gameplay
behaviour: OpenCE has no Halo 2 anything. h2map.animation_rotations (codecs 1 and 3, rotations only, base clips only) stays as it is
for the hair overlay; this module is the full reader.

Sources: the Halo 2 decomp clone (HALO2_DECOMP in config/config.local), matched sources:
  src/unknown_279d80.cpp      g_47fb18, the codec table (index = the codec byte, the first byte of a data block), and function_2798a0
                              (the blob layout: [static data][animated data][static node flags][animated node flags][movement data]; each
                              flag set is rotation, translation, scale bit arrays of ((node_count + 31) >> 3) & ~3 bytes; the static block
                              is read only for a base clip, type 0, with a static data size)
  include/unknown_1dacb0.h    s_animation (0x6c B): +0x10 type, +0x11 frame_info_type, +0x13 node_count, +0x14 frame_count, +0x24
                              resource index, +0x28 resource offset, +0x2E loop frame; +0x3C s_animation_data_sizes: static node flag
                              bytes u8, animated node flag bytes u8, movement data bytes s16, s16, static data size s16 (+0x42), s32,
                              animated data size s32 (+0x48)
  include/animation_channel_decoders.h   s_animation_frame_table (codecs 1, 2, 3, 8: 32 B header, translation_offset +0x0C, scale_offset
                              +0x10, rotation_stride +0x14, translation_stride +0x18, scale_stride +0x1C, rotations from +0x20) and
                              s_animation_keyframe_table (codecs 4 to 7: translation_runs_offset +0x0C, scale_runs_offset +0x10,
                              rotation / translation / scale frames offsets +0x14 +0x18 +0x1C, keys offsets +0x20 +0x24 +0x28, rotation
                              runs from +0x30); a key run is a dword: key count in the low 12 bits, first key index above them
  src/animation_channel_decoders.cpp     codec 1 (static: one quantized rotation per channel, translations at translation_offset), codec 3
                              (rotation tracks of frames x 8 B at rotations + stride x channel, translations at translation_offset + stride
                              x channel), codec 8 (blend screen: full float quaternions, 16 B, at rotations + stride x channel)
  src/animation_keyframe_decoders.cpp    codecs 4 / 6 (byte frame numbers) and 5 / 7 (word frame numbers): the last key at or before the frame
                              (binary search), blended toward the next key, rotation = normalize(wa a + wb b) with wa = next key frame -
                              frame, wb = frame - key frame (the _sample decoders, whole frames); translation = lerp. The reverse codecs
                              (6, 7) use the very same decoders (g_47fb18 rows 6, 7).
Channel numbering: the n-th set bit of a flag array is channel n of that codec (the codec header's counts match the flag counts on
every Cortana clip, CONFIRMED 2026-10-27).
Quantized rotations are int16 x4 (i j k w) normalized by the decoder (QUANTIZED_ROTATION_LOAD); the render model's convention
(h2map.animation_rotations): no conjugation.
"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h2map  # noqa: E402

CODEC_NAMES = ("_no_compression", "_uncompressed_static_data", "_uncompressed_animated_data", "_8byte_quantized_rotation_only",
               "byte_keyframe_lightly_quantized", "word_keyframe_lightly_quantized", "reverse_byte_keyframe_lightly_quantized",
               "reverse_word_keyframe_lightly_quantized", "_blend_screen")   # g_47fb18
FRAME_CODECS = (1, 3, 8)
KEYFRAME_CODECS = {4: 1, 5: 2, 6: 1, 7: 2}   # codec -> frame number size (byte / word)
ELEMENT = 0x6C
RUN_BITS = 12


class CodecError(h2map.H2Error):
    pass


def elements(mp: h2map.H2Map, graph_name: str) -> list:
    """jmad -> [dict(name, type, frame_info, node_count, frames, group, offset, loop, sflag, aflag, movement, static_size, animated_size)]."""
    m, o = mp.m, mp.tag_offset("jmad", graph_name)
    n, ao = mp.block(o, 0x2C)
    out = []
    for k in range(n):
        e = ao + ELEMENT * k
        typ, finfo, _bs, nodes = struct.unpack_from("<BbbB", m, e + 0x10)
        out.append(dict(index=k, name=mp.sid(mp.u32(e)), type=typ, frame_info=finfo, node_count=nodes,
                        frames=struct.unpack_from("<H", m, e + 0x14)[0], group=struct.unpack_from("<h", m, e + 0x24)[0],
                        offset=struct.unpack_from("<i", m, e + 0x28)[0], loop=struct.unpack_from("<h", m, e + 0x2E)[0],
                        sflag=m[e + 0x3C], aflag=m[e + 0x3D], movement=struct.unpack_from("<h", m, e + 0x3E)[0],
                        static_size=struct.unpack_from("<H", m, e + 0x42)[0], animated_size=struct.unpack_from("<I", m, e + 0x48)[0]))
    return out


def _bits(b: bytes) -> list:
    v = int.from_bytes(b, "little")
    return [i for i in range(len(b) * 8) if v >> i & 1]


def _quant(q: np.ndarray) -> np.ndarray:
    """int16 x4 -> unit quaternions (QUANTIZED_ROTATION_LOAD / _BLEND normalize)."""
    q = q.astype(np.float64)
    n = np.linalg.norm(q, axis=-1, keepdims=True)
    return q / np.where(n > 0, n, 1.0)


def _frame_table(d: bytes, rot_nodes: list, trans_nodes: list, frames: int, static: bool, scale_nodes=()) -> tuple:
    """codecs 1, 3, 8 -> ({node: (frames, 4)}, {node: (frames, 3)}, raw rotation norm deviation, {node: (frames,) scale})."""
    codec = d[0]
    toff, soff, rstride, tstride, sstride = struct.unpack_from("<5i", d, 12)
    rot, pos, dev, sca = {}, {}, 0.0, {}
    for c, node in enumerate(rot_nodes):
        if codec == 1:
            raw = np.frombuffer(d, "<i2", 4, 32 + 8 * c).reshape(1, 4)
        elif codec == 3:
            raw = np.frombuffer(d, "<i2", 4 * frames, 32 + rstride * c).reshape(frames, 4)
        else:   # 8 blend screen: float quaternions
            raw = np.frombuffer(d, "<f4", 4 * frames, 32 + rstride * c).reshape(frames, 4).astype(np.float64)
        norm = np.linalg.norm(raw.astype(np.float64) / (32767.0 if codec != 8 else 1.0), axis=1)
        dev = max(dev, float(np.abs(norm - 1.0).max()))
        q = _quant(raw)
        rot[node] = np.repeat(q, frames, 0) if static else q
    for c, node in enumerate(trans_nodes):
        if codec == 1:
            t = np.frombuffer(d, "<f4", 3, toff + 12 * c).reshape(1, 3).astype(np.float64)
            pos[node] = np.repeat(t, frames, 0)
        else:
            pos[node] = np.frombuffer(d, "<f4", 3 * frames, toff + tstride * c).reshape(frames, 3).astype(np.float64)
    for c, node in enumerate(scale_nodes):
        if codec == 1:
            sca[node] = np.repeat(np.frombuffer(d, "<f4", 1, soff + 4 * c).astype(np.float64), frames)
        else:
            sca[node] = np.frombuffer(d, "<f4", frames, soff + sstride * c).astype(np.float64)
    return rot, pos, dev, sca


def _keyframe_table(d: bytes, rot_nodes: list, trans_nodes: list, frames: int, scale_nodes=()) -> tuple:
    """codecs 4..7 (animation_codec_{byte,word}_keyframe_{rotation,translation,scale}_sample) -> ({node: (frames, 4)}, {node: (frames, 3)}, dev, info,
    {node: (frames,) scale})."""
    codec = d[0]
    fsize = KEYFRAME_CODECS[codec]
    ftype = "<u1" if fsize == 1 else "<u2"
    truns, sruns, rframes, tframes, sframes, rkeys, tkeys, skeys = struct.unpack_from("<8i", d, 12)
    rot, pos, dev, sca = {}, {}, 0.0, {}
    info = dict(keys=0, bad_runs=0)
    f = np.arange(frames)

    def run(word):
        return word >> RUN_BITS, word & ((1 << RUN_BITS) - 1)

    def locate(fr):
        """per frame: low (the last key at or before it, binary search as the decoder) and the blend weights."""
        low = np.clip(np.searchsorted(fr, f, side="right") - 1, 0, len(fr) - 1)
        nxt = np.minimum(low + 1, len(fr) - 1)
        exact = fr[low] == f
        wa = (fr[nxt] - f).astype(np.float64)
        wb = (f - fr[low]).astype(np.float64)
        return low, nxt, exact, wa, wb

    for c, node in enumerate(rot_nodes):
        start, count = run(struct.unpack_from("<I", d, 0x30 + 4 * c)[0])
        fr = np.frombuffer(d, ftype, count, rframes + start * fsize).astype(np.int64)
        raw = np.frombuffer(d, "<i2", 4 * count, rkeys + start * 8).reshape(count, 4).astype(np.float64)
        info["keys"] += count
        if count < 1 or fr[0] != 0 or np.any(np.diff(fr) <= 0) or fr[-1] > frames - 1:
            info["bad_runs"] += 1
        dev = max(dev, float(np.abs(np.linalg.norm(raw / 32767.0, axis=1) - 1.0).max()))
        low, nxt, exact, wa, wb = locate(fr)
        q = np.where(exact[:, None], raw[low], wa[:, None] * raw[low] + wb[:, None] * raw[nxt])
        rot[node] = _quant(q)
    for c, node in enumerate(trans_nodes):
        start, count = run(struct.unpack_from("<I", d, truns + 4 * c)[0])
        fr = np.frombuffer(d, ftype, count, tframes + start * fsize).astype(np.int64)
        keys = np.frombuffer(d, "<f4", 3 * count, tkeys + start * 12).reshape(count, 3).astype(np.float64)
        info["keys"] += count
        if count < 1 or fr[0] != 0 or np.any(np.diff(fr) <= 0) or fr[-1] > frames - 1:
            info["bad_runs"] += 1
        low, nxt, exact, _wa, _wb = locate(fr)
        span = np.maximum(fr[nxt] - fr[low], 1)
        t = np.where(exact | (nxt == low), 0.0, (f - fr[low]) / span)
        pos[node] = keys[low] + (keys[nxt] - keys[low]) * t[:, None]
    for c, node in enumerate(scale_nodes):
        start, count = run(struct.unpack_from("<I", d, sruns + 4 * c)[0])
        fr = np.frombuffer(d, ftype, count, sframes + start * fsize).astype(np.int64)
        keys = np.frombuffer(d, "<f4", count, skeys + start * 4).astype(np.float64)
        info["keys"] += count
        if count < 1 or fr[0] != 0 or np.any(np.diff(fr) <= 0) or fr[-1] > frames - 1:
            info["bad_runs"] += 1
        low, nxt, exact, _wa, _wb = locate(fr)
        span = np.maximum(fr[nxt] - fr[low], 1)
        t = np.where(exact | (nxt == low), 0.0, (f - fr[low]) / span)
        sca[node] = keys[low] + (keys[nxt] - keys[low]) * t
    return rot, pos, dev, info, sca


def decode(mp: h2map.H2Map, graph_name: str, clip) -> dict:
    """One clip -> dict(name, type, frames, loop, codec, static_codec, rot {node: (F, 4) xyzw}, pos {node: (F, 3)}, scale {node: (F,)}, dev, info).
    Nodes with no channel are absent (they keep the bind). clip: name or element index."""
    els = elements(mp, graph_name)
    a = next((e for e in els if e["name"] == clip or e["index"] == clip), None)
    if a is None:
        raise CodecError(f"{graph_name}: no animation {clip!r}")
    groups = mp.animation_graph(graph_name)["groups"]
    if a["group"] < 0:
        raise CodecError(f"{a['name']}: no resource group")
    size, locator = groups[a["group"]]
    ss, asz, sf, af, mv = a["static_size"], a["animated_size"], a["sflag"], a["aflag"], max(a["movement"], 0)
    if a["offset"] + ss + asz + sf + af + mv > size:
        raise CodecError(f"{a['name']}: data runs past its resource group")
    blob = mp.raw(locator, size)[a["offset"]:a["offset"] + ss + asz + sf + af + mv]
    fb = ((a["node_count"] + 31) >> 3) & ~3
    frames = a["frames"]
    rot, pos, scale, dev, info = {}, {}, {}, 0.0, {}
    out = dict(name=a["name"], type=a["type"], frames=frames, loop=a["loop"], codec=None, static_codec=None, frame_info=a["frame_info"],
               movement=mv)
    if a["type"] == 0 and ss:   # function_2798a0: the static block, base clips only
        flags = blob[ss + asz:ss + asz + sf]
        srot, stra, ssca = (_bits(flags[k * fb:(k + 1) * fb]) for k in range(3))
        d = blob[:ss]
        out["static_codec"] = d[0]
        if d[0] != 1 or d[1] != len(srot) or d[2] != len(stra):
            raise CodecError(f"{a['name']}: static codec {d[0]} counts {list(d[1:4])}, flags {len(srot)} {len(stra)} {len(ssca)}")
        r, p, dv, sc = _frame_table(d, srot, stra, frames, True, ssca)
        rot.update(r); pos.update(p); dev = max(dev, dv); scale.update(sc)
    if asz:
        flags = blob[ss + asz + sf:ss + asz + sf + af]
        arot, atra, asca = (_bits(flags[k * fb:(k + 1) * fb]) for k in range(3))
        d = blob[ss:ss + asz]
        codec = out["codec"] = d[0]
        if d[1] != len(arot) or d[2] != len(atra) or d[3] != len(asca):
            raise CodecError(f"{a['name']}: codec {codec} counts {list(d[1:4])}, flags {len(arot)} {len(atra)} {len(asca)}")
        if codec in FRAME_CODECS:
            r, p, dv, sc = _frame_table(d, arot, atra, frames, False, asca)
        elif codec in KEYFRAME_CODECS:
            r, p, dv, info, sc = _keyframe_table(d, arot, atra, frames, asca)
        else:
            raise CodecError(f"{a['name']}: codec {codec} ({CODEC_NAMES[codec] if codec < len(CODEC_NAMES) else '?'}) is not decoded")
        rot.update(r); pos.update(p); dev = max(dev, dv); scale.update(sc)
    out.update(rot=rot, pos=pos, scale=scale, dev=dev, info=info)
    return out


def verify(clip: dict, loops: bool = False) -> dict:
    """Checks on a decoded clip: unit quaternions (raw norm deviation before the decoder's normalize), the largest frame to frame turn of
    any node (continuity, degrees), and for a loop the first / last frame difference (degrees)."""
    def ang(a, b):
        d = np.abs(np.sum(a * b, axis=-1))
        return np.degrees(2.0 * np.arccos(np.clip(d, 0.0, 1.0)))
    step, seam, norm = 0.0, 0.0, 0.0
    for q in clip["rot"].values():
        norm = max(norm, float(np.abs(np.linalg.norm(q, axis=1) - 1.0).max()))
        if len(q) > 1:
            step = max(step, float(ang(q[1:], q[:-1]).max()))
            seam = max(seam, float(ang(q[0], q[-1])))
    return dict(raw_norm_dev=clip["dev"], norm_dev=norm, max_step_deg=step, seam_deg=seam)


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    if len(argv) < 2:
        print(__doc__)
        return
    mp = h2map.H2Map(Path(argv[0]))
    want = argv[2:]
    for e in elements(mp, argv[1]):
        if want and e["name"] not in want:
            continue
        try:
            c = decode(mp, argv[1], e["index"])
            v = verify(c)
            print(f"{e['name']:36} t{e['type']} f{e['frames']:4} codec {c['codec']} rot {len(c['rot'])} pos {len(c['pos'])} "
                  f"dev {v['raw_norm_dev']:.4f} step {v['max_step_deg']:.1f} seam {v['seam_deg']:.2f} {c['info']}")
        except h2map.H2Error as ex:
            print(f"{e['name']:36} ERROR {ex}")


if __name__ == "__main__":
    main()
