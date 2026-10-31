#!/usr/bin/env python3
"""Cortana's extra clips for the DREAMCAST MAGIC viewer (ONI DATABASE): her a10 x20 cutscene clips (Halo 1) and her Halo 2 clips retargeted
onto her Halo 1 rig, appended to her gameplay graph in her gallery.pak row (build_gallery.py build_package_entry).

  python tools/assets/h2_cortana_anims.py [--assets DIR] [--json OUT]    # read only: build the graph, print the clip table and the checks

The user's ask (2026-10-27): "put in all of those 12 Halo 2 anims and I will approve them 1-by-1 in the viewer plus the 8 Halo 1 clips. Ignore the
talk, emote, phonemes for now." The catalogue: docs/dce_notes h2_cortana_animations.md in the HALO2_DECOMP clone.

DEPARTURE, not OpenCE (the gallery is one, docs/archive/feature/DREAMCAST_MAGIC.md): OpenCE plays her x20 clips only in the a10 cutscene and has no Halo 2
anything. Nothing here reaches the campaign: the clips live in her gallery.pak row only, and her a10 anims.pak (the game's graph) is not touched.

Her viewer graph = her a10 gameplay graph (anims.pak, byte for byte, so `stand unarmed idle` keeps its index and stays her start clip) with these
clips appended the way src/anim.c anim_set_append appends (append_graph):
  H1 x20     every clip of `cinematics\\animations\\cortana\\x20\\x20` (a10's tag, the same 41 nodes in the same order as her gameplay graph), as the
             tag holds it (compressed data expanded by anim_lib; the 3 clips a10 never calls are in it too).
  H2 body    her Halo 2 gameplay graph's idles (var0-3, var7-12) and posings (var1-14) and the two turns (01b_spacestation.map; the same graph is in
             05b, 07a, 07b and 08b). Not the overlays: talk, emotions, phonemes (her ask) and look, aim_still_down (codec 8 blend screens: 9 frame
             aiming grids, frame = aim direction, not time; an overlay the viewer's base clip list leaves out).
  H2 scenes  her 12 cutscene clips: 05b 05_intra1 cortana_01 / 03; 07b 07_intra1 cortana_06 / 07 / 08; 08b x10 cortana_02; 01b x02 cortana_04a / 04b /
             06 / 08; 07b 07_outro cortana_02; 01b 01_outro cortana_01.
Decoders: h2_codecs.py (codecs 1, 3, 4, 6, 7 of the Halo 2 decomp's g_47fb18; verified per clip: unit quaternions, sorted key runs, continuity).

Retarget (Halo 2 rig, 65 nodes -> her Halo 1 rig, 41 nodes; h2_cortana.BONE_MAP and fit()): her package mesh is the Halo 2 mesh with every vertex
put in its Halo 2 bone's frame on the Halo 1 node (h2_cortana.deform), so a Halo 1 node draws the mesh as Halo 2 does when its WORLD rotation is
the Halo 2 bone's world rotation. So:
  - the 22 fitted body bones (pelvis, spine, spine1, neck, head; thigh, calf, foot, toe, clavicle, upperarm, forearm, hand both sides): world
    rotation = the Halo 2 bone's world rotation; the joint positions stay the Halo 1 ones (her Halo 1 bone lengths);
  - the mitten `bip01 l/r finger0`: the mean change of index1 and ring1 relative to the hand (Halo 2 hand frame = Halo 1 hand frame), on its
    Halo 1 bind relative to the hand; the thumbs (on the hand) and index2 / ring2 are lost;
  - every other Halo 1 node (the face frames, the 4 hair nodes) keeps its Halo 1 bind relative to its parent: her eyes, cheeks, brows and jaw
    are not driven, and her hair moves only by the runtime hair overlay (h2_cortana.hair_overlay), as on every other clip;
  - the pelvis translation: its change from the Halo 2 bind, times fit()'s body scale (Halo 1 height / Halo 2 height), on the Halo 1 bind.
Halo 2 frames are taken as 30 Hz (LIKELY: the game tick; Halo 1 ANIM_FPS is 30 too), so a Halo 2 frame is a DCN2 frame (no resample).

Cutscene clips in place (the viewer is a turntable): every scene clip scales her pelvis (and so her whole body) as the hologram it is, 0.02 to
0.68, and 0 where she is not shown (CONFIRMED from the scale tracks). Per clip:
  - frames with pelvis scale < SCALE_HIDDEN (she is not drawn) are cut out; the clip is the frames she is seen in;
  - the clip splits into shots at a cut (the pelvis jumps over CUT_DISTANCE of her body height in one frame, or the cut-out frames), and each shot
    is turned about the vertical so its mean heading faces her bind heading (+x), and its pelvis drift in x y is removed (minus its own
    1 second moving mean: the sway stays, the walk across the stand goes);
  - the body is taken at scale 1 (the DCN2 has no scale channel): her lowest foot joint is put on the ground every frame (the projector's
    surface), her pose about it unchanged.
Gameplay clips (idles, posings, turns) are authored in place at scale 1 and are taken as they are (the turns keep their turn).
"""
from __future__ import annotations

import argparse
import json
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h2map  # noqa: E402
import h2_codecs  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
H1_MODEL = "characters\\cortana\\cortana"
H1_MAP = "a10"
H1_X20 = "cinematics\\animations\\cortana\\x20\\x20"
H1_X20_CLIPS = (("X20cortana01", "H1 X20 cortana 01"), ("cortana_cross_arms", "H1 X20 cross arms"), ("cortana_gesture1", "H1 X20 gesture 1"),
                ("cortana_gesture2", "H1 X20 gesture 2"), ("cortana_lookaround", "H1 X20 look around"), ("cortana_shift_weight", "H1 X20 shift weight"),
                ("cortana_turn", "H1 X20 turn"), ("cortana_weightshift", "H1 X20 weightshift"))
H1_C40_MAP = "c40"
H1_C40 = "cinematics\\animations\\cortana\\level_specific\\c40\\c40"   # c40's tag: every clip, the same 41 nodes (her halo_enhanced model there)
H2_MODEL = "objects\\characters\\cortana\\cortana"
H2_GRAPH = ("01b_spacestation.map", "objects\\characters\\cortana\\cortana")
H2_BODY_CLIPS = tuple((f"combat:unarmed:idle:var{v}", f"H2 idle {v}") for v in (0, 1, 2, 3, 7, 8, 9, 10, 11, 12)) \
    + tuple((f"combat:unarmed:posing:var{v}", f"H2 posing {v}") for v in range(1, 15)) \
    + (("combat:unarmed:turn_left", "H2 turn left"), ("combat:unarmed:turn_right", "H2 turn right"))
H2_SKIPPED = {"combat:look": "codec 8 blend screen: a 9 frame aiming grid overlay (frame = aim direction), not a clip to play",
              "combat:unarmed:aim_still_down": "codec 8 blend screen: a 9 frame aiming grid overlay (frame = aim direction), not a clip to play",
              "combat:talk": "her ask: no talk overlay for now", "emotions": "her ask: no emotions overlay for now",
              "phonemes": "her ask: no phonemes overlay for now"}
H2_SCENES = (("05b_deltatowers.map", "objects\\characters\\cortana\\05_intra1\\05_intra1", "cortana_01", "H2 05b 01"),
             ("05b_deltatowers.map", "objects\\characters\\cortana\\05_intra1\\05_intra1", "cortana_03", "H2 05b 03"),
             ("07b_forerunnership.map", "objects\\characters\\cortana\\07_intra1\\07_intra1", "cortana_06", "H2 07b 06"),
             ("07b_forerunnership.map", "objects\\characters\\cortana\\07_intra1\\07_intra1", "cortana_07", "H2 07b 07"),
             ("07b_forerunnership.map", "objects\\characters\\cortana\\07_intra1\\07_intra1", "cortana_08", "H2 07b 08"),
             ("08b_deltacontrol.map", "objects\\characters\\cortana\\x10\\x10", "cortana_02", "H2 08b 02"),
             ("01b_spacestation.map", "objects\\characters\\cortana\\x02\\x02", "cortana_04a", "H2 01b 04a"),
             ("01b_spacestation.map", "objects\\characters\\cortana\\x02\\x02", "cortana_04b", "H2 01b 04b"),
             ("01b_spacestation.map", "objects\\characters\\cortana\\x02\\x02", "cortana_06", "H2 01b 06"),
             ("01b_spacestation.map", "objects\\characters\\cortana\\x02\\x02", "cortana_08", "H2 01b 08"),
             ("07b_forerunnership.map", "objects\\characters\\cortana\\07_outro\\07_outro", "cortana_02", "H2 07b outro 02"),
             ("01b_spacestation.map", "objects\\characters\\cortana\\01_outro\\01_outro", "cortana_01", "H2 01b outro 01"))
NAME_MAX = 22                  # the viewer's list (gallery_fit at the panel width) and her ask: short names
SCALE_HIDDEN = 0.01            # pelvis scale below this: she is not drawn in that frame (the hologram's appear / vanish)
CUT_DISTANCE = 1.5             # a pelvis step over this many of her (scale 1) pelvis heights in one frame is a cut between shots (the cuts
                               # measured: 1.3 to 38; her fastest real motion 0.7)
CUT_TURN_DEG = 60.0            # ... or a pelvis turn over this in one frame
SWAY_WINDOW = 31               # frames of the moving mean taken out of a shot's pelvis x y (about 1 s)
FPS = 30.0
GRAPH_KEY = 0x80000000
# MONTAGES (her viewer UX 2026-10-27: the list is her approved sheets, played as montages; the viewer, src/level.c, blends between clips).
# The row's DCAP table gets a third entry, key MONTAGE_KEY | the graph's local antr id, blob 'DCMT' (montage_blob). A reader that does not know the
# key never looks it up (every DCAP lookup is by exact key), so old readers keep working: absent = no montage. MONTAGE_KEY's top nibble 0101 is used
# by no other DCAP key (convert_anims.py: 1000 0100 1100 0010 1010 1110 0011 0110 0111).
MONTAGE_KEY = 0x50000000
MONTAGE_HEAD = struct.Struct("<4sHHHH")     # 'DCMT', version 1, montage count, entry count, 0
MONTAGE_ROW = struct.Struct("<24sHHI")      # name (NUL padded, upper case), first entry, entry count, 0
MONTAGE_ENTRY = struct.Struct("<hBB")       # DCN2 clip index, montage, order within the montage
MONTAGES = ("IDLE", "H1 X20", "H1 C40", "HALO 2")
REPORT = []                    # the last build's per clip rows (gallery_anims), for build_gallery's log and the CLI


# ------------------------------------------------------------------------------------------------ maths (numpy, offline)
def quat_to_mat(q: np.ndarray) -> np.ndarray:
    """(..., 4) x y z w, standard (h2_cortana.quat_matrix, batched) -> (..., 3, 3)."""
    x, y, z, w = np.moveaxis(np.asarray(q, np.float64), -1, 0)
    n = x * x + y * y + z * z + w * w
    s = np.where(n > 1e-12, 2.0 / np.where(n > 1e-12, n, 1.0), 0.0)
    return np.stack([np.stack([1 - s * (y * y + z * z), s * (x * y - w * z), s * (x * z + w * y)], -1),
                     np.stack([s * (x * y + w * z), 1 - s * (x * x + z * z), s * (y * z - w * x)], -1),
                     np.stack([s * (x * z - w * y), s * (y * z + w * x), 1 - s * (x * x + y * y)], -1)], -2)


def mat_to_quat(m: np.ndarray) -> np.ndarray:
    """(..., 3, 3) rotations -> (..., 4) unit x y z w, standard (Shepperd: the largest of w x y z first, so 180 degree turns are exact)."""
    m = np.asarray(m, np.float64)
    t = np.stack([1 + m[..., 0, 0] + m[..., 1, 1] + m[..., 2, 2], 1 + m[..., 0, 0] - m[..., 1, 1] - m[..., 2, 2],
                  1 - m[..., 0, 0] + m[..., 1, 1] - m[..., 2, 2], 1 - m[..., 0, 0] - m[..., 1, 1] + m[..., 2, 2]], -1)
    k = t.argmax(-1)
    r = np.sqrt(np.maximum(np.take_along_axis(t, k[..., None], -1)[..., 0], 1e-12)) * 2.0
    q = np.empty(m.shape[:-2] + (4,))
    w_ = k == 0
    q[w_] = np.stack([(m[w_][:, 2, 1] - m[w_][:, 1, 2]), (m[w_][:, 0, 2] - m[w_][:, 2, 0]), (m[w_][:, 1, 0] - m[w_][:, 0, 1]), r[w_] * r[w_] / 4], -1) / r[w_][:, None]
    x_ = k == 1
    q[x_] = np.stack([r[x_] * r[x_] / 4, (m[x_][:, 0, 1] + m[x_][:, 1, 0]), (m[x_][:, 0, 2] + m[x_][:, 2, 0]), (m[x_][:, 2, 1] - m[x_][:, 1, 2])], -1) / r[x_][:, None]
    y_ = k == 2
    q[y_] = np.stack([(m[y_][:, 0, 1] + m[y_][:, 1, 0]), r[y_] * r[y_] / 4, (m[y_][:, 1, 2] + m[y_][:, 2, 1]), (m[y_][:, 0, 2] - m[y_][:, 2, 0])], -1) / r[y_][:, None]
    z_ = k == 3
    q[z_] = np.stack([(m[z_][:, 0, 2] + m[z_][:, 2, 0]), (m[z_][:, 1, 2] + m[z_][:, 2, 1]), r[z_] * r[z_] / 4, (m[z_][:, 1, 0] - m[z_][:, 0, 1])], -1) / r[z_][:, None]
    return q / np.linalg.norm(q, axis=-1, keepdims=True)


def rot_z(a: np.ndarray) -> np.ndarray:
    c, s = np.cos(a), np.sin(a)
    o, z = np.ones_like(a), np.zeros_like(a)
    return np.stack([np.stack([c, -s, z], -1), np.stack([s, c, z], -1), np.stack([z, z, o], -1)], -2)


def continuous(q: np.ndarray) -> np.ndarray:
    """(F, N, 4): each frame's quaternion in the hemisphere of the frame before (the runtime blends neighbours component-wise)."""
    q = q.copy()
    for f in range(1, len(q)):
        q[f] *= np.where((q[f] * q[f - 1]).sum(-1) < 0, -1.0, 1.0)[:, None]
    return q


def fk(parents, rot: np.ndarray, pos: np.ndarray) -> tuple:
    """local rotations (F, N, 3, 3) and translations (F, N, 3), parents first -> world rotations and positions."""
    wr, wp = np.empty_like(rot), np.empty_like(pos)
    for i, p in enumerate(parents):
        if p < 0:
            wr[:, i], wp[:, i] = rot[:, i], pos[:, i]
        else:
            wr[:, i] = wr[:, p] @ rot[:, i]
            wp[:, i] = wp[:, p] + np.einsum("fij,fj->fi", wr[:, p], pos[:, i])
    return wr, wp


def angle_deg(a: np.ndarray, b: np.ndarray) -> np.ndarray:
    return np.degrees(2.0 * np.arccos(np.clip(np.abs((a * b).sum(-1)), 0.0, 1.0)))


# ------------------------------------------------------------------------------------------------ rigs
def h1_rig(get_map, assets: Path) -> dict:
    """Her Halo 1 model's nodes (a10, the 41 node rig her package is skinned to) and her gameplay graph's node order."""
    import anim_lib as al
    import convert_anims as ca
    m = get_map(H1_MAP)
    model = next(t for t in m.tags if t.path == H1_MODEL and t.cls in ("mode", "mod2"))
    nodes = model.node["nodes"]
    names = [n["name"] for n in nodes]
    parents = [n["parent node index"] for n in nodes]
    rot = np.array([n["default rotation"] for n in nodes], np.float64)          # the H1 store: conjugate (src/anim.c anim_mat_from)
    pos = np.array([n["default translation"] for n in nodes], np.float64)
    local = quat_to_mat(rot * np.array([-1.0, -1.0, -1.0, 1.0]))
    wr, wp = fk(parents, local[None], pos[None])
    worlds = np.tile(np.eye(4), (len(names), 1, 1))
    worlds[:, :3, :3], worlds[:, :3, 3] = wr[0], wp[0]
    tags = ca.read_pak(Path(assets) / H1_MAP)
    graphs = {}
    for path in (H1_MODEL, H1_X20):
        antr = next(t for t in m.tags if t.cls == "antr" and t.path == path)
        graphs[path] = (antr.index, tags[antr.index][1])
    if (Path(assets) / H1_C40_MAP / "tags.pak").is_file():   # the second map read (c40's cutscene graph)
        mc = get_map(H1_C40_MAP)
        antr = next((t for t in mc.tags if t.cls == "antr" and t.path == H1_C40), None)
        if antr is not None:
            graphs[H1_C40] = (antr.index, ca.read_pak(Path(assets) / H1_C40_MAP)[antr.index][1])
    return dict(names=names, parents=parents, rot=rot, pos=pos, local=local, worlds=worlds, model_tag=model.index, graphs=graphs)


def h2_rig(mp: h2map.H2Map) -> dict:
    """Her Halo 2 render model's nodes (the bind; the plain quaternion convention, h2_cortana.bind_worlds)."""
    o = mp.tag_offset("mode", H2_MODEL)
    n, no = mp.block(o, 0x48)
    names, parents, rot, pos = [], [], [], []
    for k in range(n):
        b = no + 0x60 * k
        names.append(mp.sid(mp.u32(b)))
        parents.append(struct.unpack_from("<h", mp.m, b + 4)[0])
        pos.append(struct.unpack_from("<3f", mp.m, b + 0xC))
        rot.append(struct.unpack_from("<4f", mp.m, b + 0x18))
    rot, pos = np.array(rot, np.float64), np.array(pos, np.float64)
    local = quat_to_mat(rot)
    wr, wp = fk(parents, local[None], pos[None])
    worlds = np.tile(np.eye(4), (len(names), 1, 1))
    worlds[:, :3, :3], worlds[:, :3, 3] = wr[0], wp[0]
    return dict(names=names, parents=parents, rot=rot, pos=pos, local=local, worlds=worlds)


# ------------------------------------------------------------------------------------------------ Halo 2 clip -> Halo 1 clip
class Clip:
    """What convert_anims.bake_values reads of a clip."""
    def __init__(self, name, rot, pos, loop=0):
        self.name, self.rot, self.pos = name, rot.astype(np.float32), pos.astype(np.float32)
        self.frames, self.loop, self.next, self.type, self.data = len(rot), loop, -1, 0, True
        self.left_foot = self.right_foot = 0
        self.rot_flags = self.pos_flags = None


def h2_tracks(clip: dict, rig: dict, graph_nodes: list) -> tuple:
    """decoded clip -> local rotation matrices (F, 65, 3, 3), translations (F, 65, 3), pelvis scale (F,), in render model node order (a node with no
    channel keeps the bind)."""
    if graph_nodes != rig["names"]:
        raise h2_codecs.CodecError("the graph's nodes are not the render model's (order or names)")
    F = clip["frames"]
    q = np.repeat(rig["rot"][None], F, 0)
    p = np.repeat(rig["pos"][None], F, 0)
    for n, v in clip["rot"].items():
        q[:, n] = v
    for n, v in clip["pos"].items():
        p[:, n] = v
    scale = clip["scale"].get(0, np.ones(F))
    return quat_to_mat(q), p, np.asarray(scale, np.float64)


def scene_in_place(rot: np.ndarray, pos: np.ndarray, scale: np.ndarray, rig: dict) -> tuple:
    """A scene clip at scale 1, in place (module comment): -> (rot, pos, kept frame indices, shots, heading turns deg)."""
    keep = np.where(scale >= SCALE_HIDDEN)[0]
    if not len(keep):
        raise h2_codecs.CodecError("she is hidden in every frame")
    rot, pos, scale = rot[keep].copy(), pos[keep].copy(), scale[keep]
    parents = rig["parents"]
    feet = [rig["names"].index(n) for n in ("l_foot", "r_foot", "l_toe", "r_toe")]
    bind_ground = rig["worlds"][feet, 2, 3].min()
    bind_pelvis = rig["pos"][0]
    height = bind_pelvis[2] - bind_ground
    # shots: a gap left by cut-out frames, a pelvis jump or turn
    step = np.linalg.norm(np.diff(pos[:, 0], axis=0), axis=1) / np.maximum(scale[1:], 1e-3)
    turn = np.degrees(np.arccos(np.clip((np.trace(np.transpose(rot[1:, 0], (0, 2, 1)) @ rot[:-1, 0], axis1=1, axis2=2) - 1) / 2, -1, 1)))
    cut = (np.diff(keep) > 1) | (step > CUT_DISTANCE * height) | (turn > CUT_TURN_DEG)
    starts = [0] + [i + 1 for i in np.where(cut)[0]]
    shots = list(zip(starts, starts[1:] + [len(keep)]))
    bind_r = rig["worlds"][0, :3, :3]
    turns = []
    for a, b in shots:
        d = rot[a:b, 0] @ bind_r.T                                   # the pelvis' turn from its bind, model space
        h = np.arctan2(d[:, 1, 0], d[:, 0, 0])
        mean = np.arctan2(np.sin(h).mean(), np.cos(h).mean())        # circular mean heading of the shot
        turns.append(float(np.degrees(mean)))
        r = rot_z(np.array(-mean))
        rot[a:b, 0] = r @ rot[a:b, 0]
        xy = (pos[a:b, 0] @ r.T)[:, :2]
        k = min(SWAY_WINDOW, b - a)
        pad = np.pad(xy, ((k // 2, k - 1 - k // 2), (0, 0)), mode="edge")
        mean_xy = np.stack([np.convolve(pad[:, c], np.ones(k) / k, mode="valid") for c in range(2)], -1)
        pos[a:b, 0, :2] = bind_pelvis[:2] + (xy - mean_xy) / scale[a:b, None]
    # scale 1, the lowest foot joint on the ground
    pos[:, 0, 2] = 0.0
    _wr, wp = fk(parents, rot, pos)
    pos[:, 0, 2] = bind_ground - wp[:, feet, 2].min(1)
    return rot, pos, keep, shots, turns


def retarget(rot2: np.ndarray, pos2: np.ndarray, h2: dict, h1: dict, body: float) -> tuple:
    """Halo 2 local rotations / translations (F, 65, ...) -> Halo 1 local quaternions in the H1 store (conjugate) (F, 41, 4) and translations
    (F, 41, 3), Halo 1 node order (module comment)."""
    from h2_cortana import BONE_MAP
    F = len(rot2)
    W2, _ = fk(h2["parents"], rot2, pos2)
    i2 = {n: i for i, n in enumerate(h2["names"])}
    fitted = {BONE_MAP[n][0]: i2[n] for n in h2["names"] if BONE_MAP[n][1]}
    fingers = {h1n: ([i2[n] for n in h2["names"] if BONE_MAP[n][0] == h1n and ("index1" in n or "ring1" in n)]) for h1n in ("bip01 l finger0", "bip01 r finger0")}
    W2b = h2["worlds"][:, :3, :3]
    W1b = h1["worlds"][:, :3, :3]
    W1 = np.empty((F, len(h1["names"]), 3, 3))
    for i, name in enumerate(h1["names"]):
        p = h1["parents"][i]
        if name in fitted:
            W1[:, i] = W2[:, fitted[name]]
        elif name in fingers and fingers[name]:
            hand = h2["parents"][fingers[name][0]]
            acc = np.zeros((F, 4))
            for j in fingers[name]:
                rel = np.transpose(W2[:, hand], (0, 2, 1)) @ W2[:, j]
                rel_b = W2b[hand].T @ W2b[j]
                e = mat_to_quat(rel @ rel_b.T)
                acc += e * np.where(e[:, 3:4] < 0, -1.0, 1.0)
            e = quat_to_mat(acc / np.linalg.norm(acc, axis=1, keepdims=True))
            W1[:, i] = W1[:, p] @ e @ (W1b[p].T @ W1b[i])
        else:
            W1[:, i] = W1[:, p] @ h1["local"][i] if p >= 0 else h1["local"][i]
    L1 = np.empty_like(W1)
    for i, p in enumerate(h1["parents"]):
        L1[:, i] = W1[:, i] if p < 0 else np.transpose(W1[:, p], (0, 2, 1)) @ W1[:, i]
    q = mat_to_quat(L1) * np.array([-1.0, -1.0, -1.0, 1.0])             # the H1 store is the conjugate
    q = continuous(q * np.where(q[:, :, 3:4] < 0, -1.0, 1.0))
    pos = np.repeat(h1["pos"][None], F, 0)
    pos[:, 0] = h1["pos"][0] + (pos2[:, 0] - h2["pos"][0]) * body
    return q, pos, W1


# ------------------------------------------------------------------------------------------------ DCN2
def append_graph(base: bytes, extra: bytes) -> bytes:
    """src/anim.c anim_set_append in Python: base's clips keep their indices and bytes (their offsets move by the extra table), extra's follow."""
    def parse(b):
        assert b[:4] == b"DCN2"
        nn, na = struct.unpack_from("<HH", b, 4)
        return nn, na, 64 + ((nn * 2 + 3) & ~3)
    bn_nodes, bn, bt = parse(base)
    en_nodes, en, et = parse(extra)
    if bn_nodes != en_nodes or base[64:64 + bn_nodes * 2] != extra[64:64 + en_nodes * 2]:
        raise ValueError("append_graph: the graphs' node trees differ")
    bdata, edata = bt + bn * 48, et + en * 48
    shift = en * 48
    estart = (bt + (bn + en) * 48 + (len(base) - bdata) + 3) & ~3
    out = bytearray(estart + (len(extra) - edata))
    out[:bt] = base[:bt]
    struct.pack_into("<H", out, 6, bn + en)
    for i in range(bn):
        row = bytearray(base[bt + 48 * i:bt + 48 * (i + 1)])
        struct.pack_into("<I", row, 40, struct.unpack_from("<I", row, 40)[0] + shift)
        out[bt + 48 * i:bt + 48 * (i + 1)] = row
    for i in range(en):
        row = bytearray(extra[et + 48 * i:et + 48 * (i + 1)])
        struct.pack_into("<I", row, 40, estart + struct.unpack_from("<I", row, 40)[0] - edata)
        nxt = struct.unpack_from("<h", row, 36)[0]
        struct.pack_into("<h", row, 36, nxt + bn if nxt >= 0 else -1)
        out[bt + 48 * (bn + i):bt + 48 * (bn + i + 1)] = row
    out[bt + (bn + en) * 48:bt + (bn + en) * 48 + len(base) - bdata] = base[bdata:]
    out[estart:] = extra[edata:]
    return bytes(out)


def read_graph(blob: bytes) -> dict:
    """DCN2 -> dict(nodes, parents, clips [dict(name, frames, loop, next, type, offset, size)]), the reader of src/anim.c (anim_set_init + the
    48 B rows); size = the clip's data bytes (to the next clip's offset or the blob's end)."""
    if blob[:4] != b"DCN2":
        raise ValueError("not a DCN2 graph")
    nn, na = struct.unpack_from("<HH", blob, 4)
    table = 64 + ((nn * 2 + 3) & ~3)
    if nn > 64 or table + na * 48 > len(blob):
        raise ValueError("DCN2 header out of range")
    clips = []
    for i in range(na):
        name, frames, loop, nxt, typ, off = struct.unpack_from("<32sHHhHI", blob, table + 48 * i)
        clips.append(dict(name=name.split(b"\0")[0].decode("latin-1"), frames=frames, loop=loop, next=nxt, type=typ, offset=off))
    ends = sorted({c["offset"] for c in clips} | {len(blob)})
    for c in clips:
        c["size"] = ends[ends.index(c["offset"]) + 1] - c["offset"]
        flags = blob[c["offset"]:c["offset"] + nn]
        need = (-(-nn // 4) * 4) + nn * 20 + c["frames"] * sum((8 if f & 1 else 0) + (12 if f & 2 else 0) for f in flags)
        if c["offset"] + need > len(blob):
            raise ValueError(f"clip {c['name']}: data runs past the graph")
        c["need"] = need
    return dict(nodes=nn, parents=list(struct.unpack_from("<%dh" % nn, blob, 64)), clips=clips)


def sample_graph(blob: bytes, clip: int) -> np.ndarray:
    """The baked rotations of one clip, (frames, nodes, 4) int16 / 32767 (src/anim.c's data layout)."""
    g = read_graph(blob)
    c = g["clips"][clip]
    nn, off = g["nodes"], c["offset"]
    flags = blob[off:off + nn]
    d = off + (-(-nn // 4) * 4)
    defaults = []
    for n in range(nn):
        defaults.append(np.array(struct.unpack_from("<4h", blob, d + 20 * n), np.float64) / 32767.0)
    d += 20 * nn
    out = np.tile(np.array(defaults)[None], (c["frames"], 1, 1))
    for f in range(c["frames"]):
        for n in range(nn):
            if flags[n] & 1:
                out[f, n] = np.array(struct.unpack_from("<4h", blob, d), np.float64) / 32767.0
                d += 8
            if flags[n] & 2:
                d += 12
    return out


# ------------------------------------------------------------------------------------------------ the build
def check(name: str, q: np.ndarray, loops: bool, loop: int = 0) -> dict:
    """unit quaternions, the largest frame to frame turn of any node (deg), the loop seam (deg: the last frame to the loop frame, else frame 0)."""
    norm = float(np.abs(np.linalg.norm(q, axis=-1) - 1.0).max())
    step = float(angle_deg(q[1:], q[:-1]).max()) if len(q) > 1 else 0.0
    seam = float(angle_deg(q[loop if 0 < loop < len(q) - 1 else 0], q[-1]).max()) if len(q) > 1 else 0.0
    return dict(norm_dev=norm, max_step_deg=step, seam_deg=seam, loop_closes=bool(seam < 3.0) if loops else None)


def h2_clips(h1: dict) -> tuple:
    """-> ([Clip], [report rows]) for every Halo 2 clip whose map is found (h2map.find_map: DCE_H2_MAPS, export/h2/maps)."""
    import h2_cortana
    clips, rows = [], []
    opened = {}

    def open_map(name):
        if name not in opened:
            path = h2map.find_map(name)
            opened[name] = h2map.H2Map(path) if path else None
        return opened[name]
    mp = open_map(H2_GRAPH[0])
    if mp is None:
        rows.append(dict(name="(Halo 2)", source=H2_GRAPH[0], status="skipped: map missing (" + h2map.extract_command(H2_GRAPH[0]) + ")"))
        return clips, rows
    h2 = h2_rig(mp)
    body = h2_cortana.fit(dict(names=h2["names"], parents=h2["parents"], worlds=h2["worlds"]), dict(names=h1["names"], worlds=h1["worlds"]))["body"]
    gnodes = mp.animation_graph(H2_GRAPH[1])["nodes"]
    for src, label in H2_BODY_CLIPS:
        c = h2_codecs.decode(mp, H2_GRAPH[1], src)
        v = h2_codecs.verify(c)
        rot2, pos2, _scale = h2_tracks(c, h2, gnodes)
        q, p, _ = retarget(rot2, pos2, h2, h1, body)
        loops = "idle" in src
        clips.append(Clip(label, q, p, max(c["loop"], 0)))
        rows.append(dict(name=label, source=f"{H2_GRAPH[0][:3]} {src}", codec=c["codec"], frames=c["frames"], seconds=round(c["frames"] / FPS, 2),
                         status="OK", decode=v, baked=check(label, q, loops)))
    for src, why in H2_SKIPPED.items():
        c = h2_codecs.decode(mp, H2_GRAPH[1], src)
        rows.append(dict(name="-", source=f"{H2_GRAPH[0][:3]} {src}", codec=c["codec"], frames=c["frames"], seconds=round(c["frames"] / FPS, 2),
                         status="skipped: " + why, decode=h2_codecs.verify(c)))
    for mapname, graph, src, label in H2_SCENES:
        smp = open_map(mapname)
        if smp is None:
            rows.append(dict(name=label, source=f"{mapname[:3]} {graph.rsplit(chr(92), 1)[-1]} {src}",
                             status="skipped: map missing (" + h2map.extract_command(mapname) + ")"))
            continue
        c = h2_codecs.decode(smp, graph, src)
        v = h2_codecs.verify(c)
        rot2, pos2, scale = h2_tracks(c, h2, smp.animation_graph(graph)["nodes"])
        rot2, pos2, keep, shots, turns = scene_in_place(rot2, pos2, scale, h2)
        q, p, _ = retarget(rot2, pos2, h2, h1, body)
        clips.append(Clip(label, q, p, 0))
        rows.append(dict(name=label, source=f"{mapname[:3]} {graph.rsplit(chr(92), 1)[-1]} {src}", codec=c["codec"], frames=len(keep),
                         seconds=round(len(keep) / FPS, 2), source_frames=c["frames"], shots=len(shots), shot_turns_deg=[round(t) for t in turns],
                         status="OK" + (f" ({c['frames'] - len(keep)} hidden frames cut)" if len(keep) < c["frames"] else ""), decode=v,
                         baked=check(label, q, False)))
    return clips, rows


def c40_label(src: str) -> str:
    """'c40-clip05-sodoff' -> 'H1 C40 05 sodoff' (at most NAME_MAX characters)."""
    parts = src.replace("c40-clip", "").split("-", 1)
    return f"H1 C40 {parts[0]} {parts[1] if len(parts) > 1 else ''}".strip()[:NAME_MAX]


def h1_clips(h1: dict, path: str = H1_X20, wanted=H1_X20_CLIPS, source: str = "a10 x20") -> tuple:
    """A Halo 1 cutscene graph's clips (wanted: [(clip, label)], None = every clip with data, c40_label names), renamed, in her gameplay graph's node
    order (by name; a node the graph lacks keeps her bind)."""
    import anim_lib as al
    if path not in h1["graphs"]:
        return [], [dict(name="-", source=f"{source} (graph)", status="skipped: map not built (assets/<map>/tags.pak)")]
    _idx, raw = h1["graphs"][path]
    nodes, anims = al.load_antr(raw, decode_compressed=True)
    by_node = {n: i for i, (n, _) in enumerate(nodes)}
    by = {a.name: a for a in anims}
    if wanted is None:
        wanted = [(a.name, c40_label(a.name)) for a in anims if a.data is not None and a.frames > 0]
    clips, rows = [], []
    for src, label in wanted:
        a = by[src]
        F = a.frames
        rot = np.repeat(h1["rot"][None], F, 0)
        pos = np.repeat(h1["pos"][None], F, 0)
        for i, n in enumerate(h1["names"]):
            if n in by_node:
                rot[:, i], pos[:, i] = a.rot[:, by_node[n]], a.pos[:, by_node[n]]
        rot = continuous(rot * np.where(rot[:, :, 3:4] < 0, -1.0, 1.0))
        clips.append(Clip(label, rot, pos, a.loop))
        rows.append(dict(name=label, source=f"{source} {src}", codec="H1", frames=F, seconds=round(F / FPS, 2), status="OK",
                         missing_nodes=[n for n in h1["names"] if n not in by_node],
                         baked=check(label, rot, 0 < a.loop < a.frames - 1, a.loop)))
    return clips, rows


def montage_blob(clips: list, base_idle: int) -> tuple:
    """'DCMT' (MONTAGES): IDLE = the Halo 2 idles (var0..12 order) then her gameplay graph's stand idle (base_idle); H1 X20 = the 8 x20 clips;
    H1 C40 = the c40 clips in tag order; HALO 2 = the Halo 2 posings and turns, then the 12 cutscene clips. clips: [(DCN2 index, label)].
    -> (blob, {montage name: [labels]}).
      0 'DCMT', 4 version u16 (1), 6 montage_count u16, 8 entry_count u16, 10 0 u16
      12 montage_count x 32 B {name char[24] NUL padded, first u16 (into the entries), count u16, 0 u32}
      then entry_count x 4 B {clip s16 (DCN2 index into the row's graph), montage u8, order u8}, grouped by montage, in play order."""
    groups = {k: [] for k in range(len(MONTAGES))}
    for index, label in clips:
        if label.startswith("H2 idle"):
            groups[0].append((index, label))
        elif label.startswith("H1 X20"):
            groups[1].append((index, label))
        elif label.startswith("H1 C40"):
            groups[2].append((index, label))
        elif label.startswith("H2 "):
            groups[3].append((index, label))
    groups[0].append((base_idle, "stand unarmed idle"))
    rows, entries, names = bytearray(), bytearray(), {}
    first = 0
    for m, name in enumerate(MONTAGES):
        rows += MONTAGE_ROW.pack(name.encode("ascii"), first, len(groups[m]), 0)
        for order, (index, label) in enumerate(groups[m]):
            entries += MONTAGE_ENTRY.pack(index, m, order)
        names[name] = [label for _, label in groups[m]]
        first += len(groups[m])
    return MONTAGE_HEAD.pack(b"DCMT", 1, len(MONTAGES), first, 0) + bytes(rows) + bytes(entries), names


def read_montages(blob: bytes) -> list:
    """'DCMT' -> [(name, [(clip, montage, order)])]: the Python mirror of the viewer's reader."""
    magic, version, count, entries, _ = MONTAGE_HEAD.unpack_from(blob, 0)
    if magic != b"DCMT" or version != 1 or MONTAGE_HEAD.size + count * MONTAGE_ROW.size + entries * MONTAGE_ENTRY.size > len(blob):
        raise ValueError("not a DCMT v1 blob")
    at = MONTAGE_HEAD.size + count * MONTAGE_ROW.size
    out = []
    for m in range(count):
        name, first, n, _ = MONTAGE_ROW.unpack_from(blob, MONTAGE_HEAD.size + m * MONTAGE_ROW.size)
        if first + n > entries:
            raise ValueError("DCMT montage past the entries")
        out.append((name.split(b"\0")[0].decode("ascii"), [MONTAGE_ENTRY.unpack_from(blob, at + (first + k) * MONTAGE_ENTRY.size) for k in range(n)]))
    return out


def gallery_anims(assets, get_map) -> list:
    """[("rig", DCAR), ("graph", DCN2)] for her gallery.pak row: her a10 rig row as is, her a10 gameplay graph with the extra clips appended.
    [] when a10's anims.pak has no row for her (then build_gallery keeps its own path). REPORT holds the clip table."""
    import anim_lib as al
    import convert_anims as ca
    assets = Path(assets)
    REPORT.clear()
    pak = assets / H1_MAP / "anims.pak"
    if not pak.is_file():
        return []
    d = pak.read_bytes()
    table = {k: d[o:o + s] for k, o, s in (struct.unpack_from("<III", d, 8 + i * 12) for i in range(struct.unpack_from("<I", d, 4)[0]))}
    h1 = h1_rig(get_map, assets)
    rig = table.get(h1["model_tag"])
    if not rig or rig[:4] != b"DCAR":
        return []
    antr = struct.unpack_from("<I", rig, 4)[0]
    if antr != h1["graphs"][H1_MODEL][0] or GRAPH_KEY | antr not in table:
        return []
    base = table[GRAPH_KEY | antr]
    nodes, _ = al.load_antr(h1["graphs"][H1_MODEL][1])
    if [n for n, _ in nodes] != h1["names"]:
        raise ValueError("her gameplay graph's nodes are not her model's")
    c1, r1 = h1_clips(h1)
    c3, r3 = h1_clips(h1, H1_C40, None, "c40")
    c2, r2 = h2_clips(h1)
    c1, r1 = c1 + c3, r1 + r3
    names = [c.name for c in c1 + c2]
    if len(set(names)) != len(names) or max(len(n) for n in names) > NAME_MAX:
        raise ValueError(f"clip names must be unique and at most {NAME_MAX} characters: {names}")
    extra, count, _ = ca.bake_values(nodes, c1 + c2)
    graph = append_graph(base, extra)
    g = read_graph(graph)
    sizes = {c["name"]: c["size"] + 48 for c in g["clips"]}
    for r in r1 + r2:
        if r["status"].startswith("OK"):
            r["bytes"] = sizes[r["name"]]
    base_idle = next(i for i, c in enumerate(g["clips"]) if c["name"].startswith("stand unarmed idle"))
    montage, groups = montage_blob([(i, c["name"]) for i, c in enumerate(g["clips"]) if i >= len(g["clips"]) - count], base_idle)
    REPORT.extend(r1 + r2)
    REPORT.append(dict(name="(graph)", base_bytes=len(base), graph_bytes=len(graph), added_bytes=len(graph) - len(base),
                       clips=len(g["clips"]), base_clips=len(g["clips"]) - count, montage_bytes=len(montage), montages=groups))
    return [("rig", rig), ("graph", graph), ("montage", montage)]


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--assets", default=str(ROOT / "assets_build"))
    ap.add_argument("--json", help="write the clip table here")
    ns = ap.parse_args(argv)
    import halotags as ht
    cache = {}
    rows = gallery_anims(ns.assets, lambda name: cache.setdefault(name, ht.load_map(name)))
    if not rows:
        raise SystemExit("no a10 anims.pak row for her")
    for r in REPORT:
        print(json.dumps(r))
    if ns.json:
        Path(ns.json).write_text(json.dumps(REPORT, indent=1), encoding="utf-8")


if __name__ == "__main__":
    main()
