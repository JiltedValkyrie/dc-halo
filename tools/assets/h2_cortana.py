#!/usr/bin/env python3
"""Halo 2 Cortana (from the maintainer's own Halo 2 disc) retargeted onto the Halo 1 Cortana rig, as the import/prefer swap package.

  python tools/assets/h2_cortana.py              # writes import/prefer/characters/cortana/cortana.dcactor + export/h2/cortana/
  python tools/assets/h2_cortana.py --report     # read only: sizes, bone fit, weights
  python tools/assets/h2_cortana.py --prepare-map # fetch 01b_spacestation.map from HALO2_XISO into export/h2/maps/
  python tools/assets/h2_cortana.py --no-preview --out build/cortana_check.dcactor   # the package elsewhere: tools/build-game.ps1 compares it with the tracked one

Needs the maintainer's HALO2_XISO (an Xbox XISO or extracted disc folder). --prepare-map uses tools/audio/xiso.py for an
XISO, or copies maps/01b_spacestation.map from an extracted disc, into git-ignored export/h2/maps/. The full import
also needs built a10 (assets_build/a10: tags.pak for the Halo 1 rig and its animations).

How (the H2 rig is a re-proportioned copy of the H1 one: same bone axes, the same face frame rotations, 3.3x the size):
  1. h2map.py reads the H2 render_model `objects\\characters\\cortana\\cortana` at its best level (hollywood: arms 818, body 856,
     head 1014 triangles), skin weights through the section node maps, and the H2 bind skeleton (checked against the tag's own
     inverse bind matrices).
  2. Every main H2 bone (BONE_MAP rows with fit=True) is moved onto its H1 bone (deform()): its frame goes onto the H1 node, scaled
     by one body scale (H1 / H2 height), and its segment (origin to child joint) stretches along the bone to the H1 bone's length.
     So the joints land on the H1 joints, the arms come down from the H2 33 degree bind to the H1 one, and she is H1 tall and wide.
     Face, hair, finger and eye bones ride their fitted ancestor (head, hand) so the face keeps the H2 shape.
  3. Linear blend skinning with the H2 weights puts the mesh in the H1 bind pose; the weights go through BONE_MAP to H1 nodes and
     keep the two largest (DCMD vertices carry two bones).
  4. Detail tiers (tier_meshes): Halo 2's own lower sections, retargeted the same way: Performance (and far) its low LOD, Balanced
     its high one, Fidelity the hollywood one: teeth, eyeballs, mouth pocket and lid folds kept (HIDE_LAYERS off, 2026-10-27;
     hide_layers, which took them out for the no-depth draw, is kept but not used). Balanced and Fidelity share one face (tier_section,
     F-CORTANA-FACE 2026-11-06): the high LOD's head skin and eyes plus the hollywood teeth.
  5. Texture: one additive pass (src/level.c add_full, ONE+ONE, alpha ignored), so the H2 cortana_alpha colour is baked with its
     alpha: body colour where opaque, a faint still trace_a code in the circuit lines where clear. The moving rain (H2 plasma_alpha pass,
     a10 cortana_body's particle_stream slide) is a second additive pass over the same strips with a 128 px trace_a tile, uv x5 slid every
     3 s (src/level.c rain_replay; OBJECT DETAIL Balanced and Fidelity); the tile is the package's part-less "extras" texture.
Output: the package's skin.json carries the per-vertex H1 bones, so custom_models.build_blob takes those instead of guessing them
from the nearest donor vertex. export/h2/cortana/preview.npz feeds the Blender side-by-side check (blender_cortana_preview.py).

OpenCE: Halo 1 has no Halo 2 Cortana; the swap is request on the existing import/prefer path (apply_preferred_models.py).
Her animations stay the Halo 1 graph and cinematic clips (OpenCE behaviour); only the mesh and texture change, plus her Halo 2 idle's
hair motion as a small loop the runtime adds on the 4 hair nodes (hair_overlay, option A 2026-10-27; a departure like the mesh).
"""
from __future__ import annotations

import argparse
import io
import json
import os
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h2map  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
H2_MAP_NAME = "01b_spacestation.map"
H2_SOURCE = h2map.MAPS / H2_MAP_NAME
HALO2_REQUIRED = ("HALO2_XISO is required: set it to your own Halo 2 Xbox XISO or extracted disc folder; "
                  "DCE needs maps/01b_spacestation.map for Cortana.")
H2_MODEL = "objects\\characters\\cortana\\cortana"
H2_TEXTURE = "objects\\characters\\cortana\\bitmaps\\cortana_alpha"
H2_TRACE = "objects\\characters\\cortana\\bitmaps\\trace_a"
H1_MODEL = "characters\\cortana\\cortana"
H1_CINEMATIC_GRAPH = 1831            # a10 cutscene graph of her clips (assets_build/a10/campaign/cinematic_anims.json, model 390)
LOD = 5                              # permutation section slot: L6 hollywood (the H2 cutscene model)
OUTPUT = ROOT / "import" / "prefer" / "characters" / "cortana" / "cortana.dcactor"
PREVIEW = ROOT / "export" / "h2" / "cortana"

# H2 bone -> (H1 node, fit). fit: the bone's bind is moved onto the H1 node; else it follows its nearest fitted ancestor.
BONE_MAP = {
    "pelvis": ("bip01 pelvis", True), "physics_control": ("bip01 pelvis", False),
    "spine": ("bip01 spine", True), "spine1": ("bip01 spine1", True), "neck": ("bip01 neck", True), "head": ("bip01 head", True),
    "l_thigh": ("bip01 l thigh", True), "l_calf": ("bip01 l calf", True), "l_foot": ("bip01 l foot", True), "l_toe": ("bip01 l toe0", True),
    "r_thigh": ("bip01 r thigh", True), "r_calf": ("bip01 r calf", True), "r_foot": ("bip01 r foot", True), "r_toe": ("bip01 r toe0", True),
    "l_clavicle": ("bip01 l clavicle", True), "l_upperarm": ("bip01 l upperarm", True), "l_forearm": ("bip01 l forearm", True),
    "l_hand": ("bip01 l hand", True),
    "r_clavicle": ("bip01 r clavicle", True), "r_upperarm": ("bip01 r upperarm", True), "r_forearm": ("bip01 r forearm", True),
    "r_hand": ("bip01 r hand", True),
    # H1 has one finger bone (a mitten): index and ring curl with it, the thumb stays on the hand
    "l_index1": ("bip01 l finger0", False), "l_index2": ("bip01 l finger0", False), "l_ring1": ("bip01 l finger0", False),
    "l_ring2": ("bip01 l finger0", False), "l_thumb1": ("bip01 l hand", False), "l_thumb2": ("bip01 l hand", False),
    "r_index1": ("bip01 r finger0", False), "r_index2": ("bip01 r finger0", False), "r_ring1": ("bip01 r finger0", False),
    "r_ring2": ("bip01 r finger0", False), "r_thumb1": ("bip01 r hand", False), "r_thumb2": ("bip01 r hand", False),
    # face: the H1 "frame" nodes the talk / emotion clips drive
    "eye_left": ("bip01 head", False), "eye_right": ("bip01 head", False),
    "f_l_brow_inner": ("frame eyebrow left", False), "f_l_brow_outer": ("frame eyebrow left", False),
    "f_r_brow_inner": ("frame eybrow right", False), "f_r_brow_outer": ("frame eybrow right", False),
    "f_l_cheek": ("bip01 head", False), "f_r_cheek": ("bip01 head", False),
    "f_l_eyelid_upper": ("frame eyelid left upper", False), "f_l_eyelid_lower": ("frame eylid left lower", False),
    "f_r_eyelid_upper": ("frame eyelid right upper", False), "f_r_eyelid_lower": ("frame eyelid right lower", False),
    "f_l_lip_upper": ("frame lip up left", False), "f_r_lip_upper": ("frame lip up right", False),
    "f_l_mouth": ("frame mouth corner left", False), "f_r_mouth": ("frame mouth corner right", False),
    "jaw": ("frame jawbone", False), "f_l_lip_lower": ("frame lip lower left", False), "f_r_lip_lower": ("frame lip lower right", False),
    "hair_l_back1": ("frame hair back", False), "hair_l_back2": ("frame hair back", False),
    "hair_r_back1": ("frame hair back", False), "hair_r_back2": ("frame hair back", False),
    "hair_l_bangs1": ("frame hair front", False), "hair_l_bangs2": ("frame hair front", False),
    "hair_r_bangs1": ("frame hair front", False), "hair_r_bangs2": ("frame hair front", False),
    "hair_l_mid1": ("frame hair left side1", False), "hair_l_mid2": ("frame hair left side1", False),
    "hair_r_mid1": ("frame hair right side1", False), "hair_r_mid2": ("frame hair right side1", False),
}


# --------------------------------------------------------------------------------------------------------------- skeletons
def quat_matrix(q) -> np.ndarray:
    """Standard rotation of quaternion (x, y, z, w), scaled by 2/|q|^2 like OpenCE's."""
    x, y, z, w = (float(c) for c in q)
    n = x * x + y * y + z * z + w * w
    s = 2.0 / n if n > 1e-12 else 0.0
    return np.array([[1 - s * (y * y + z * z), s * (x * y - w * z), s * (x * z + w * y)],
                     [s * (x * y + w * z), 1 - s * (x * x + z * z), s * (y * z - w * x)],
                     [s * (x * z - w * y), s * (y * z + w * x), 1 - s * (x * x + y * y)]])


def bind_worlds(nodes: list, conjugate: bool) -> np.ndarray:
    """nodes [(parent, translation, rotation xyzw)] parent first -> (N, 4, 4) worlds. H1 stores the conjugate (src/anim.c anim_mat_from),
    H2 the plain quaternion (checked against the H2 tag's inverse bind matrices)."""
    out = []
    for parent, t, q in nodes:
        q = np.array(q, np.float64) * (np.array([-1, -1, -1, 1]) if conjugate else 1)
        m = np.eye(4)
        m[:3, :3] = quat_matrix(q)
        m[:3, 3] = t
        out.append(m if parent < 0 else out[parent] @ m)
    return np.array(out)


def prepare_map(source=None) -> Path:
    """Ensure the user-supplied Halo 2 Cortana map is in the ignored export cache."""
    if H2_SOURCE.is_file() and H2_SOURCE.stat().st_size > 0:
        return H2_SOURCE
    raw_source = source if source is not None else os.environ.get("HALO2_XISO", "")
    if not raw_source:
        raise SystemExit(HALO2_REQUIRED)
    disc = Path(raw_source).expanduser()
    if not disc.exists():
        raise SystemExit("HALO2_XISO does not name a readable Halo 2 Xbox XISO or extracted disc folder.")
    if disc.is_dir():
        candidates = (disc / "maps" / H2_MAP_NAME, disc / H2_MAP_NAME)
        source_map = next((p for p in candidates if p.is_file() and p.stat().st_size > 0), None)
        if source_map is None:
            raise SystemExit("HALO2_XISO extracted disc is missing a non-empty maps/01b_spacestation.map.")
        H2_SOURCE.parent.mkdir(parents=True, exist_ok=True)
        part = H2_SOURCE.with_suffix(H2_SOURCE.suffix + ".part")
        shutil.copyfile(source_map, part)
        os.replace(part, H2_SOURCE)
    else:
        H2_SOURCE.parent.mkdir(parents=True, exist_ok=True)
        result = subprocess.run([sys.executable, str(ROOT / "tools" / "audio" / "xiso.py"), "extract",
                                 str(disc), f"maps/{H2_MAP_NAME}", str(H2_SOURCE)])
        if result.returncode:
            raise SystemExit(f"Halo 2 map extraction failed (exit {result.returncode}).")
    if not H2_SOURCE.is_file() or H2_SOURCE.stat().st_size == 0:
        raise SystemExit("Halo 2 map extraction produced no usable export/h2/maps/01b_spacestation.map (0 bytes): check HALO2_XISO.")
    return H2_SOURCE


def load_h2(path: Path = H2_SOURCE, lod: int = LOD) -> dict:
    if not path.is_file():
        raise SystemExit(f"{path} missing: python tools/audio/xiso.py extract <Halo 2 iso> maps/{path.name} {path}")
    mp = h2map.H2Map(path)
    model = mp.render_model(H2_MODEL)
    pos, uv, nrm, bones, weights, tris, mats, regs = [], [], [], [], [], [], [], []
    base = 0
    for ri, region in enumerate(model["regions"]):
        sec = model["sections"][region["permutations"][0]["sections"][lod]]
        pos.append(sec["positions"]); uv.append(sec["uvs"]); nrm.append(sec["normals"])
        bones.append(sec["bones"]); weights.append(sec["weights"])
        tris.append(sec["triangles"] + base); mats.append(sec["materials"]); regs.append(np.full(len(sec["triangles"]), ri))
        base += len(sec["positions"])
    nodes = model["nodes"]
    worlds = bind_worlds([(n["parent"], n["translation"], n["rotation"]) for n in nodes], False)
    for k, n in enumerate(nodes):   # the tag's inverse bind must undo the world (else the convention guess is wrong)
        inv = n["inverse"]
        m = np.eye(4)
        m[:3, :3] = np.array([inv["forward"], inv["left"], inv["up"]]).T
        m[:3, 3] = inv["position"]
        err = min(np.abs(m @ worlds[k] - np.eye(4)).max(), np.abs(np.linalg.inv(m) @ np.linalg.inv(worlds[k]) - np.eye(4)).max(),
                  np.abs(np.block([[m[:3, :3].T, m[:3, 3:]], [np.zeros((1, 3)), np.ones((1, 1))]]) @ worlds[k] - np.eye(4)).max())
        if err > 1e-4:
            raise SystemExit(f"H2 bind of {n['name']} disagrees with its inverse matrix ({err:.2g})")
    return dict(map=mp, names=[n["name"] for n in nodes], parents=[n["parent"] for n in nodes], worlds=worlds,
                positions=np.concatenate(pos), uvs=np.concatenate(uv), normals=np.concatenate(nrm),
                bones=np.concatenate(bones), weights=np.concatenate(weights), triangles=np.concatenate(tris),
                materials=np.concatenate(mats), regions=np.concatenate(regs), region_names=[r["name"] for r in model["regions"]],
                shaders=model["materials"])


def load_h1(map_id: str = "a10") -> dict:
    import convert_models as cm
    import halotags as ht
    m = ht.load_map(map_id)
    tag = next(t for t in m.tags if t.path == H1_MODEL and t.cls in ("mode", "mod2"))
    nodes = tag.node["nodes"]
    worlds = bind_worlds([(n["parent node index"], n["default translation"], n["default rotation"]) for n in nodes], True)
    V, T, base = [], [], 0
    for p in tag.node["geometries"][0]["parts"]:
        v, tris = cm.read_part(m, p)
        V.append(v)
        T.append(np.array(tris, np.int64).reshape(-1, 3) + base)
        base += len(v)
    v = np.concatenate(V)
    us, vs = tag.node["base map u scale"] or 1.0, tag.node["base map v scale"] or 1.0
    return dict(names=[n["name"] for n in nodes], parents=[n["parent node index"] for n in nodes], worlds=worlds, tag=tag.index,
                positions=v["p"].astype(np.float64), triangles=np.concatenate(T),
                uvs=v["uv"].astype(np.float64) / 32767.0 * np.array([us, vs]),
                n0=v["n0"].astype(np.int64), n1=v["n1"].astype(np.int64), w=v["w"].astype(np.float64) / 32767.0)


# --------------------------------------------------------------------------------------------------------------- retarget
def fit(h2: dict, h1: dict) -> dict:
    """-> per H2 bone: the fitted bone it rides (itself when fitted), its H1 node, and the stretch of the fitted bones."""
    i1 = {n: i for i, n in enumerate(h1["names"])}
    i2 = {n: i for i, n in enumerate(h2["names"])}
    missing = [n for n in h2["names"] if n not in BONE_MAP]
    if missing:
        raise SystemExit(f"H2 bones without a BONE_MAP row: {missing}")
    W1, W2 = h1["worlds"], h2["worlds"]
    # body scale: head height over the feet, H1 / H2 (both stand on z = 0 with feet down)
    feet1 = (W1[i1["bip01 l foot"], 2, 3] + W1[i1["bip01 r foot"], 2, 3]) / 2
    feet2 = (W2[i2["l_foot"], 2, 3] + W2[i2["r_foot"], 2, 3]) / 2
    body = (W1[i1["bip01 head"], 2, 3] - feet1) / (W2[i2["head"], 2, 3] - feet2)
    fitted = {n for n, (_k, f) in BONE_MAP.items() if f}
    children = {}
    for j, p in enumerate(h2["parents"]):
        if p >= 0 and h2["names"][j] in fitted:
            children.setdefault(p, []).append(j)
    anchor = np.zeros(len(h2["names"]), np.int64)
    target = np.zeros(len(h2["names"]), np.int64)
    ratio = np.ones(len(h2["names"]))
    span = np.zeros(len(h2["names"]))
    lengths = {}
    for j, name in enumerate(h2["names"]):
        if name not in fitted:   # parents come first: ride the nearest fitted ancestor
            a = h2["parents"][j]
            while a >= 0 and h2["names"][a] not in fitted:
                a = h2["parents"][a]
            anchor[j] = a if a >= 0 else i2["pelvis"]
            continue
        anchor[j], target[j] = j, i1[BONE_MAP[name][0]]
        kids = children.get(j, [])
        if len(kids) == 1:   # a chain bone: its segment (origin to the child joint) stretches to the H1 bone's length
            c = kids[0]
            l2 = np.linalg.norm(W2[c, :3, 3] - W2[j, :3, 3])
            l1 = np.linalg.norm(W1[i1[BONE_MAP[h2["names"][c]][0]], :3, 3] - W1[target[j], :3, 3])
            if l2 > 1e-6:
                ratio[j], span[j] = l1 / (l2 * body), l2
                lengths[name] = (l1, l2 * body)
    for j, name in enumerate(h2["names"]):
        if name not in fitted:
            target[j] = target[anchor[j]]
    return dict(anchor=anchor, target=target, ratio=ratio, span=span, body=float(body), lengths=lengths)


def deform(f: dict, h2: dict, h1: dict, bones: np.ndarray, points: np.ndarray) -> np.ndarray:
    """H2 bind points, each moved by one H2 bone (bones[i]) -> H1 bind space. The bone's own frame is put on its H1 node and scaled
    by the body scale; along the bone (local x) the segment origin..child joint stretches by `ratio`, a point past the child joint
    only shifts with it and one behind the origin does not stretch (so a vertex partly weighted to a short, much stretched bone, the
    lower face on the neck, is not dragged)."""
    a = f["anchor"][bones]
    local = np.einsum("nij,nj->ni", np.linalg.inv(h2["worlds"])[a], np.c_[points, np.ones(len(points))])[:, :3]
    r, L = f["ratio"][a], f["span"][a]
    x = local[:, 0]
    local[:, 0] = np.where(x <= 0, x, np.where(x <= L, x * r, x + (r - 1) * L))
    local *= f["body"]
    return np.einsum("nij,nj->ni", h1["worlds"][f["target"][a]], np.c_[local, np.ones(len(local))])[:, :3]


def retarget(h2: dict, h1: dict) -> dict:
    f = fit(h2, h1)
    n = len(h2["positions"])
    pos = np.zeros((n, 3))
    nrm = np.zeros((n, 3))
    rot = np.einsum("nij,njk->nik", h1["worlds"][:, :3, :3][f["target"]], np.transpose(h2["worlds"][:, :3, :3], (0, 2, 1))[f["anchor"]])
    for s in range(3):
        b, w = h2["bones"][:, s], h2["weights"][:, s]
        pos += w[:, None] * deform(f, h2, h1, b, h2["positions"])
        nrm += w[:, None] * np.einsum("nij,nj->ni", rot[b], h2["normals"])
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-9)
    # weights -> H1 nodes, the two largest kept (DCMD: n0, n1, w = n0's share)
    i1 = {name: i for i, name in enumerate(h1["names"])}
    to_h1 = np.array([i1[BONE_MAP[name][0]] for name in h2["names"]])
    acc = np.zeros((n, len(h1["names"])))
    for s in range(3):
        np.add.at(acc, (np.arange(n), to_h1[h2["bones"][:, s]]), h2["weights"][:, s])
    order = np.argsort(-acc, axis=1)
    n0, n1 = order[:, 0], order[:, 1]
    w0, w1 = acc[np.arange(n), n0], acc[np.arange(n), n1]
    dropped = 1.0 - (w0 + w1) / acc.sum(1)
    share = w0 / np.maximum(w0 + w1, 1e-9)
    n1 = np.where(w1 > 1e-6, n1, n0)
    return dict(positions=pos, normals=nrm, n0=n0, n1=n1, w=share, dropped=dropped, fit=f)


# --------------------------------------------------------------------------------------------------------------- hidden layers
# H2 draws her with depth, so the parts under her skin never show: the eyeballs (only a front cap pokes through the closed lids),
# the teeth, the mouth pocket behind the lips, the lid folds under the eye caps. The DC draws her additive with no depth write
# (add_full; the TR list autosorts, so no per-object depth pre-pass), so each of those layers adds through her face: whole white
# eyeball discs and doubled lips (user boot 2026-10-20). hide_layers() takes them out of the mesh instead; no runtime cost.
# Off (2026-10-27: "undo the model setting that removed her teeth; use her original, unchanged model"): every tier ships
# Halo 2's own section as is, teeth, whole eyeballs, mouth pocket and lid folds included. hide_layers() stays for a look-back only.
HIDE_LAYERS = False
TEETH = "cortana_teeth"
BURIED = ("cortana_eyes",)                  # cut where they go inside the head shell
SHOWN_EPS = 2e-5                            # H2 units (head ~0.09 tall): ray start lift off the surface
FRONT = 0.26                                # judging views: within 75 degrees of her facing ...
FRONT_POWER = 4                             # ... weighted cos^4 off it
HIDE_RATIO = 3.0                            # drop a triangle hidden over 3 x where it is the nearest (shown under 25 % of drawn)


def _ray_hits(origins: np.ndarray, d: np.ndarray, P: np.ndarray, T: np.ndarray) -> np.ndarray:
    """(rays, tris) hit distances along d (Moller-Trumbore), inf where missed."""
    v0, e1, e2 = P[T[:, 0]], P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]
    d = np.broadcast_to(d, origins.shape)
    h = np.cross(d[:, None], e2[None])
    a = (e1[None] * h).sum(2)
    ok = np.abs(a) > 1e-15
    f = np.where(ok, 1.0 / np.where(ok, a, 1.0), 0.0)
    s = origins[:, None] - v0[None]
    u = f * (s * h).sum(2)
    q = np.cross(s, e1[None])
    v = f * (q * d[:, None]).sum(2)
    t = f * (q * e2[None]).sum(2)
    return np.where(ok & (u >= 0) & (v >= 0) & (u + v <= 1) & (t > SHOWN_EPS), t, np.inf)


def _surface_distance(points: np.ndarray, P: np.ndarray, T: np.ndarray) -> np.ndarray:
    """Distance from each point to the nearest triangle (closest point on triangle, Ericson 5.1.5)."""
    a, b, c = (P[T[:, k]][None] for k in range(3))
    p = points[:, None]
    ab, ac, ap = b - a, c - a, p - a
    d1, d2 = (ab * ap).sum(2), (ac * ap).sum(2)
    bp, cp = p - b, p - c
    d3, d4, d5, d6 = (ab * bp).sum(2), (ac * bp).sum(2), (ab * cp).sum(2), (ac * cp).sum(2)
    va, vb, vc = d3 * d6 - d5 * d4, d5 * d2 - d1 * d6, d1 * d4 - d3 * d2
    den = np.where(np.abs(va + vb + vc) > 1e-30, va + vb + vc, 1e-30)
    v, w = vb / den, vc / den
    best = a + ab * v[..., None] + ac * w[..., None]   # inside the face; the regions below override it
    def put(mask, q):
        nonlocal best
        best = np.where(mask[..., None], q, best)
    s = lambda n, m: n / np.where(np.abs(m) > 1e-30, m, 1e-30)
    put((va <= 0) & (d4 - d3 >= 0) & (d5 - d6 >= 0), b + (c - b) * s(d4 - d3, (d4 - d3) + (d5 - d6))[..., None])
    put((vb <= 0) & (d2 >= 0) & (d6 <= 0), a + ac * s(d2, d2 - d6)[..., None])
    put((vc <= 0) & (d1 >= 0) & (d3 <= 0), a + ab * s(d1, d1 - d3)[..., None])
    put((d6 >= 0) & (d5 <= d6), c)
    put((d3 >= 0) & (d4 <= d3), b)
    put((d1 <= 0) & (d2 <= 0), a)
    return np.linalg.norm(best - p, axis=2).min(1)


def _inside(points: np.ndarray, P: np.ndarray, T: np.ndarray) -> np.ndarray:
    """Inside the (neck-open) head shell: odd crossings on most of five axis rays (a ray down the open neck alone says nothing)."""
    votes = sum((np.isfinite(_ray_hits(points, np.array(d, float), P, T)).sum(1) % 2)
                for d in ((1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1)))
    return votes >= 3


def _coverage(P: np.ndarray, T: np.ndarray, dirs: np.ndarray, weights: np.ndarray, size: int = 384) -> tuple:
    """Orthographic depth-tested raster of T from each direction (front faces only, as the DC culls her): per triangle the pixels
    where it is the nearest (shown) and all the pixels it covers (drawn), summed over the directions times their weights."""
    shown, drawn = np.zeros(len(T)), np.zeros(len(T))
    centre = P[np.unique(T)].mean(0)
    half = np.linalg.norm(P[np.unique(T)] - centre, axis=1).max()
    yy, xx = np.mgrid[0:size, 0:size] + 0.5
    for d, wt in zip(dirs, weights):
        up = np.array([0.0, 0.0, 1.0]) if abs(d[2]) < 0.9 else np.array([1.0, 0.0, 0.0])
        right = np.cross(up, d)
        right /= np.linalg.norm(right)
        up = np.cross(d, right)
        q = P - centre
        u, v, depth = (q @ right / half * 0.5 + 0.5) * size, (q @ up / half * 0.5 + 0.5) * size, q @ d
        zb = np.full((size, size), -np.inf)
        ids = np.full((size, size), -1)
        for k, (a, b, c) in enumerate(T):
            area = (u[b] - u[a]) * (v[c] - v[a]) - (u[c] - u[a]) * (v[b] - v[a])
            if area <= 0:
                continue
            x0, x1 = int(max(0, min(u[a], u[b], u[c]))), int(min(size, max(u[a], u[b], u[c]) + 1))
            y0, y1 = int(max(0, min(v[a], v[b], v[c]))), int(min(size, max(v[a], v[b], v[c]) + 1))
            if x0 >= x1 or y0 >= y1:
                continue
            X, Y = xx[y0:y1, x0:x1], yy[y0:y1, x0:x1]
            w0 = ((u[b] - X) * (v[c] - Y) - (u[c] - X) * (v[b] - Y)) / area
            w1 = ((u[c] - X) * (v[a] - Y) - (u[a] - X) * (v[c] - Y)) / area
            inside = (w0 >= 0) & (w1 >= 0) & (w0 + w1 <= 1)
            drawn[k] += wt * inside.sum()
            z = w0 * depth[a] + w1 * depth[b] + (1 - w0 - w1) * depth[c]
            zz, ii = zb[y0:y1, x0:x1], ids[y0:y1, x0:x1]
            win = inside & (z > zz)
            zz[win], ii[win] = z[win], k
        shown += wt * np.bincount(ids[ids >= 0], minlength=len(T))
    return shown, drawn


def _sphere(n: int) -> np.ndarray:
    k = np.arange(n) + 0.5
    z = 1 - 2 * k / n
    r = np.sqrt(1 - z * z)
    phi = k * np.pi * (3 - np.sqrt(5))
    return np.c_[r * np.cos(phi), r * np.sin(phi), z]


def hide_layers(h2: dict, views: int = 96) -> dict:
    """h2 (load_h2) without the layers a depth-tested draw would hide: teeth dropped; eyes cut where they go into the head (vertex
    signed distance to the head shell, triangles clipped at its zero, new vertices interpolated); then head-zone triangles mostly
    hidden from the front views dropped."""
    short = [s.rsplit("\\", 1)[-1] for s in h2["shaders"]]
    mat_of = {s: i for i, s in enumerate(short)}
    P, T, M = h2["positions"], h2["triangles"], h2["materials"]
    head = T[M == mat_of["cortana_head"]]
    keep = M != mat_of.get(TEETH, -1)
    T, M, R = T[keep], M[keep], h2["regions"][keep]

    # signed distance to the head shell (negative inside) on the vertices of the buried materials
    cut = np.isin(M, [mat_of[b] for b in BURIED if b in mat_of])
    sd = np.ones(len(P))
    vs = np.unique(T[cut])
    near = vs[np.linalg.norm(P[vs] - P[np.unique(head)].mean(0), axis=1) < np.ptp(P[np.unique(head)], 0).max()]
    if len(near):
        sd[near] = _surface_distance(P[near], P, head) * np.where(_inside(P[near], P, head), -1.0, 1.0)

    cols = {k: [h2[k]] for k in ("positions", "uvs", "normals")}
    dense = np.zeros((len(P), len(h2["names"])))
    np.add.at(dense, (np.arange(len(P))[:, None].repeat(3, 1), h2["bones"]), h2["weights"])
    dense_new, split, n_new = [], {}, len(P)

    def cross(a, b):
        nonlocal n_new
        key = (min(a, b), max(a, b))
        if key not in split:
            t = sd[a] / (sd[a] - sd[b])
            for k in cols:
                cols[k].append((cols[k][0][a] * (1 - t) + cols[k][0][b] * t)[None])
            dense_new.append(dense[a] * (1 - t) + dense[b] * t)
            split[key] = n_new
            n_new += 1
        return split[key]

    out_t, out_m, out_r = [], [], []
    for tri, m, r in zip(T, M, R):
        out = [sd[v] >= 0 for v in tri]
        if not cut_tri(tri, out, cross, out_t):
            continue
        n_add = len(out_t) - len(out_m)
        out_m += [m] * n_add
        out_r += [r] * n_add
    T, M, R = np.array(out_t, np.int64).reshape(-1, 3), np.array(out_m), np.array(out_r)
    P = np.concatenate(cols["positions"])
    nrm = np.concatenate(cols["normals"])
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-12)
    if dense_new:
        dense = np.concatenate([dense, np.array(dense_new)])
    order = np.argsort(-dense, axis=1)[:, :3]
    weights = np.take_along_axis(dense, order, 1)
    weights /= np.maximum(weights.sum(1, keepdims=True), 1e-12)

    # Around the head (hair aside: it is meant to lie over her), a triangle drawn additive adds light where a depth test would hide it
    # and is right only where it is the nearest. Drop the ones mostly hidden (the mouth pocket ~4 % shown, the lid folds under the
    # eye caps ~7 %), worst first and again, since a drop uncovers what was behind it. Views: she faces +x and is watched from the
    # front, which counts most: the low model (no eyeballs) shows its eye slit walls 36 % of the time, and dropping them opened
    # black eye holes.
    hp = P[np.unique(head)]
    hcen, hr = hp.mean(0), np.linalg.norm(hp - hp.mean(0), axis=1).max()
    zone = np.where((np.linalg.norm(P[T].mean(1) - hcen, axis=1) < 1.2 * hr) & (M != mat_of["cortana_hair"]))[0]
    dirs = _sphere(views)
    dirs = dirs[dirs[:, 0] > FRONT]
    keep = np.ones(len(T), bool)
    for _ in range(30):
        live = zone[keep[zone]]
        shown, drawn = _coverage(P, T[live], dirs, dirs[:, 0] ** FRONT_POWER)
        ratio = (drawn - shown) / np.maximum(shown, 0.1)
        bad = (drawn > 0) & (ratio > HIDE_RATIO)
        if not bad.any():
            break
        keep[live[bad & (ratio >= 0.7 * ratio[bad].max())]] = False
    used = np.unique(T[keep])
    remap = np.full(len(P), -1)
    remap[used] = np.arange(len(used))
    return dict(h2, positions=P[used], uvs=np.concatenate(cols["uvs"])[used], normals=nrm[used], bones=order[used],
                weights=weights[used], triangles=remap[T[keep]], materials=M[keep], regions=R[keep])


def cut_tri(tri, out: list, cross, dst: list) -> bool:
    """Append the part of triangle `tri` on the kept side (out[k] True) to dst, splitting edges through cross(a, b) -> new vertex.
    Winding is kept. False when nothing is left."""
    if all(out):
        dst.append(list(tri))
        return True
    if not any(out):
        return False
    poly = []
    for k in range(3):
        a, b = tri[k], tri[(k + 1) % 3]
        if out[k]:
            poly.append(a)
        if out[k] != out[(k + 1) % 3]:
            poly.append(cross(a, b))
    for k in range(1, len(poly) - 1):
        dst.append([poly[0], poly[k], poly[k + 1]])
    return True


# --------------------------------------------------------------------------------------------------------------- detail tiers
# OBJECT DETAIL tiers (src/level.c hero_tier, the DCMD tier table), 2026-10-20: Halo 2's own levels of detail, each retargeted
# like the hollywood one. Decimating the hollywood mesh here gave fins on the arms (long triangles across the elbow) and broke the hair
# bob; Bungie's sections are made to deform. Permutation section slots: L1..L6 = 0..5; L1-L3 share the low sections, L4 is high.
TIER_LODS = {"performance": 0, "balanced": 3, "fidelity": LOD}   # the base section of each tier; Performance is also her far LOD
# Halo 2's own parts per slot: L1 (Performance) has no eyes and no teeth, L4 (Balanced) eyes (70 tris), L6 (Fidelity) eyes (110) and teeth (24).
# All of them use cortana_alpha (the eyes at uv 0.88-1.0, 0.88-1.0, the teeth 0.61-0.75, 0.42-0.49), so her one texture covers them.
# F-CORTANA-FACE (#34, 2026-11-06): drawn additive, L6's whole eyeballs and lid folds read through her face. One face for
# Balanced and up: L4's head skin and eyes (Balanced's own) plus L6's teeth. Balanced = L4 + L6 teeth (1844 tris / 1838 vertices);
# Fidelity = L6 body, arms and hair + that face (2510 / 1967; was 2688 / 1999). Performance stays L1 (1162 / 1569). Every slot has the
# same skeleton and shader list, so the parts join before retarget (fit reads the bones only).
FACE_SHADERS = ("cortana_head", "cortana_eyes")
TEETH_SHADER = "cortana_teeth"


def prepare(h2: dict) -> dict:
    """The mesh the package ships: Halo 2's section unchanged (HIDE_LAYERS off), else without its hidden layers."""
    return hide_layers(h2) if HIDE_LAYERS else h2


def _shader_mask(h2: dict, short: tuple) -> np.ndarray:
    names = [s.rsplit("\\", 1)[-1] for s in h2["shaders"]]
    return np.isin(h2["materials"], [i for i, n in enumerate(names) if n in short])


def _part(h2: dict, tris: np.ndarray) -> dict:
    """h2's triangles where `tris`, their vertices only, renumbered."""
    t = h2["triangles"][tris]
    used = np.unique(t)
    remap = np.full(len(h2["positions"]), -1, np.int64)
    remap[used] = np.arange(len(used))
    part = {k: h2[k][used] for k in ("positions", "uvs", "normals", "bones", "weights")}
    part.update(triangles=remap[t], materials=h2["materials"][tris], regions=h2["regions"][tris])
    return part


def _join(base: dict, *parts: dict) -> dict:
    """base (a load_h2 dict, its skeleton and shader list kept) with only parts' meshes, in order."""
    out = {k: v for k, v in base.items() if k not in ("positions", "uvs", "normals", "bones", "weights", "triangles", "materials", "regions")}
    for k in ("positions", "uvs", "normals", "bones", "weights", "materials", "regions"):
        out[k] = np.concatenate([p[k] for p in parts])
    offsets = np.cumsum([0] + [len(p["positions"]) for p in parts[:-1]])
    out["triangles"] = np.concatenate([p["triangles"] + o for p, o in zip(parts, offsets)])
    return out


def tier_section(tier: str, path: Path = H2_SOURCE) -> dict:
    """The tier's mesh as a load_h2 dict: Halo 2's slot, with the shared face (F-CORTANA-FACE) on Balanced and Fidelity."""
    h2 = load_h2(path, TIER_LODS[tier])
    if tier == "performance":
        return h2
    l4, l6 = (h2, load_h2(path, LOD)) if tier == "balanced" else (load_h2(path, TIER_LODS["balanced"]), h2)
    if [s for s in l4["shaders"]] != [s for s in l6["shaders"]] or l4["names"] != l6["names"]:
        raise SystemExit("Halo 2 Cortana L4 and L6 differ in shaders or bones: the shared face cannot join")
    teeth = _part(l6, _shader_mask(l6, (TEETH_SHADER,)))
    if tier == "balanced":
        return _join(l4, _part(l4, np.ones(len(l4["triangles"]), bool)), teeth)
    face6 = _shader_mask(l6, FACE_SHADERS + (TEETH_SHADER,))
    return _join(l6, _part(l6, ~face6), _part(l4, _shader_mask(l4, FACE_SHADERS)), teeth)


def tier_meshes(h1: dict, path: Path = H2_SOURCE) -> dict:
    """{"fidelity" | "balanced" | "performance": mesh dict(positions, normals, uvs, triangles, n0, n1, w)} in the H1 bind space."""
    out = {}
    for tier in TIER_LODS:
        h2 = prepare(tier_section(tier, path))
        r = retarget(h2, h1)
        out[tier] = dict(positions=r["positions"], normals=r["normals"], uvs=h2["uvs"], triangles=h2["triangles"],
                         n0=r["n0"], n1=r["n1"], w=r["w"])
    return out


# --------------------------------------------------------------------------------------------------------------- texture
STATIC_CODE = 0.3    # weight of the baked (still) code in the clear alpha: the moving rain tile (rain_texture) carries the rest
RAIN_SIZE = 128      # side of the rain tile; the DC stores it VQ (about 7.5 KB with mips)
RAIN_GAIN = 0.55     # its brightness: it adds over the whole body (Halo's streams are masked by the body alpha, which a second pass cannot read)
RAIN_TINT = (0.55, 0.75, 1.0)


def rain_texture(mp) -> "Image.Image":
    """H2 trace_a (the vertical code columns of the plasma_alpha pass) as a small additive tile the runtime scrolls (src/level.c rain_replay)."""
    from PIL import Image
    trace = mp.bitmap(H2_TRACE).convert("L").resize((RAIN_SIZE, RAIN_SIZE), Image.BOX)
    code = np.asarray(trace).astype(np.float64)[..., None] / 255.0 * np.array(RAIN_TINT) * RAIN_GAIN
    return Image.fromarray((np.clip(code, 0, 1) * 255 + 0.5).astype(np.uint8), "RGB").convert("RGBA")


# cortana2 (docs/plans/SH4DER_CORTANA.md, 2026-10-26): one alpha-blended pass instead of one additive pass. She always has
# this look from now on . The package and src/level.c's CORTANA2 code ship in the same image: apply_preferred_models
# refuses either one without the other (require_cortana2_engine, the HARD RULE).
CORTANA2 = True
C2_BODY = 0.62              # sh4der_holo.h SH4DER_HOLO_BODY: the vertex level away from the core; the flesh is baked 1 / this brighter
C2_FLESH_GAIN = 1.0 / C2_BODY * 1.6   # Halo 2 flesh is dim (mean 0.23, 0.23, 0.48); lifted so BODY x it reads like the Xbox
C2_H2_TINT = (0.41, 0.06, 1.0)        # Halo 2 shad cortana_body colour constant (LIKELY the tint; dce_notes h2_cortana_shader)
C2_TINT_MIX = 0.5           # flesh x (white mixed half way to the tint): violet-blue
C2_FLESH_ALPHA = 0.55       # translucent flesh: 55 % her. Alpha = Halo 2 alpha x this, so the circuit bands (H2 alpha 0) are clear,
                            # as in Halo 2's transparent\cortana_default_transparent_one_sided alpha-blend body pass (dce_notes h2_cortana_shader)
# CE's glint: lens flare 'he lense flare' of ligh 'characters\cortana\halo_enhanced\he light' (OpenCE rasterizer_lights.c:1059-1145):
# reflection 0, bitmap 5 of effects\particles\lens flare\bitmaps\soft flares (32 px), tint (rgb of its ARGB). The brightness (0.4, by
# camera depth) is the runtime's vertex colour (sh4der_core.h sh4der_glint, the shared glint), so the tile holds the tinted bitmap at full.
GLINT_BITMAP = "effects\\particles\\lens flare\\bitmaps\\soft flares"
GLINT_INDEX = 5
GLINT_TINT = (0.208, 0.475, 0.361)


# FACE FEATHER (2026-10-27: her eyes, teeth, mouth pocket and lid folds read through the face). Halo 2 hides them with its z_prepass
# (template pass 1: only her nearest surface blends); the PVR has no depth-only pass in the TR list and her draw writes no depth, so every
# layer of her head blends. Halo 2's own face is NOT more opaque than her body by shader: cortana_head and cortana_body share every pixel
# and vertex constant (dce_notes h2_cortana_shader); the head's texels are flesh (cortana_alpha mean 0.95 on the head island, 0.30 on the body).
# Smallest adaptation, bake only: the head island's alpha is lifted toward FACE_ALPHA at the front of the face, feathered back to the flesh
# alpha toward the ears, neck and crown, so the skin covers what lies behind it; the eyes and teeth (seen only through the lid and lip
# openings) take FACE_ALPHA too. Remaining difference: the face front is about 93 % opaque where Halo 2's is its flesh alpha over nothing.
FACE_ALPHA = 0.93           # the face front's alpha (ARGB4444: 14/15); 0.55 x Halo 2 alpha toward the sides
FACE_CENTRE_Z = 0.54        # Halo 2 bind z of the feather centre (eye 0.548 / teeth 0.526 height); x, y = the head's box centre
FACE_Z_SQUASH = 0.6         # z differences count 0.6: the face is taller than wide, so chin and brow stay front
FACE_FEATHER = (0.25, 0.60) # cosine to +x (her forward) of the squashed direction: below the first the flesh alpha, above the second FACE_ALPHA
FACE_DILATE = 3             # texels (of 512) the lift reaches past the head triangles' uv edges (bilinear / mip / VQ bleed)


def face_lift(h2: dict, size: int) -> tuple:
    """-> (lift, eyes): size x size maps of the head island's feather weight 0..1 (max over the head triangles, barycentric between their
    vertex weights) and the eye / teeth triangles' coverage (1 = FACE_ALPHA). From Halo 2's own bind mesh and uvs (every tier shares them)."""
    names = [s.split("\\")[-1] for s in h2["shaders"]]
    P, UV, F, mats = h2["positions"], h2["uvs"], h2["triangles"], h2["materials"]
    head = F[mats == names.index("cortana_head")]
    hv = P[np.unique(head)]
    c = np.array([(hv[:, 0].min() + hv[:, 0].max()) / 2, (hv[:, 1].min() + hv[:, 1].max()) / 2, FACE_CENTRE_Z])
    d = (P - c) * np.array([1.0, 1.0, FACE_Z_SQUASH])
    cos = d[:, 0] / np.maximum(np.linalg.norm(d, axis=1), 1e-9)
    x = np.clip((cos - FACE_FEATHER[0]) / (FACE_FEATHER[1] - FACE_FEATHER[0]), 0, 1)
    w = x * x * (3 - 2 * x)
    lift, eyes = np.zeros((size, size)), np.zeros((size, size))
    inner = [names.index(n) for n in ("cortana_eyes", "cortana_teeth") if n in names]

    def paint(tris, vw, dst):
        for t in tris:
            q = UV[t] * size - 0.5
            xa, xb = int(max(np.floor(q[:, 0].min()), 0)), int(min(np.ceil(q[:, 0].max()), size - 1))
            ya, yb = int(max(np.floor(q[:, 1].min()), 0)), int(min(np.ceil(q[:, 1].max()), size - 1))
            if xa > xb or ya > yb:
                continue
            gx, gy = np.meshgrid(np.arange(xa, xb + 1), np.arange(ya, yb + 1))
            (x0, y0), (x1, y1), (x2, y2) = q
            area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0)
            if abs(area) < 1e-12:
                continue
            b1 = ((gx - x0) * (y2 - y0) - (x2 - x0) * (gy - y0)) / area
            b2 = ((x1 - x0) * (gy - y0) - (gx - x0) * (y1 - y0)) / area
            b0 = 1 - b1 - b2
            m = (b0 >= -0.02) & (b1 >= -0.02) & (b2 >= -0.02)
            val = np.clip(b0 * vw[t[0]] + b1 * vw[t[1]] + b2 * vw[t[2]], 0, 1)
            dst[gy[m], gx[m]] = np.maximum(dst[gy[m], gx[m]], val[m])
    paint(head, w, lift)
    paint(F[np.isin(mats, inner)], np.ones(len(P)), eyes)

    def grow(a, n):   # max filter, n texels: the lift reaches the texels a sampler blends in at the island's edge
        for _ in range(n):
            p = np.pad(a, 1, mode="edge")
            a = np.maximum.reduce([p[1:-1, 1:-1], p[:-2, 1:-1], p[2:, 1:-1], p[1:-1, :-2], p[1:-1, 2:]])
        return a
    return grow(lift, FACE_DILATE), grow(eyes, FACE_DILATE)


def cortana2_texture(mp, h2: dict | None = None) -> "Image.Image":
    r"""cortana2: Halo 2 cortana_alpha -> RGBA for one alpha-blended pass (custom_models.encode_image makes it ARGB4444 VQ, both entries).
    Halo 2 draws her body alpha blended by cortana_alpha (shader template pass transparent\cortana_default_transparent_one_sided), so
    alpha = Halo 2 alpha x C2_FLESH_ALPHA: the circuit trim bands (Halo 2 alpha 0) are see-through, the flesh (alpha 1) 0.55. Colour: the
    flesh x the gain x the tint, blended by the Halo 2 alpha toward the bands' own colour (invisible at alpha 0). No code is baked in: the
    moving rain is the runtime's separate additive pass (rain_texture, src/level.c rain_replay), Halo 2's plasma_alpha pass. The
    storyboard's cortana2_texture is this plus its own 4444 dither (tools/sh4der_cortana_storyboard.py). With `h2` (load_h2's mesh) the
    FACE FEATHER lifts the head island's flesh alpha toward FACE_ALPHA at the face front, and the eyes / teeth islands to FACE_ALPHA."""
    from PIL import Image
    base = np.asarray(mp.bitmap(H2_TEXTURE)).astype(np.float64) / 255.0
    a, rgb = base[..., 3:4], base[..., :3]
    tint = 1.0 + C2_TINT_MIX * (np.array(C2_H2_TINT) - 1.0)
    flesh = np.clip(rgb * C2_FLESH_GAIN * tint, 0, 1)
    scale = np.full(a.shape, C2_FLESH_ALPHA)
    if h2 is not None:
        lift, eyes = face_lift(h2, a.shape[0])
        scale = (C2_FLESH_ALPHA + (FACE_ALPHA - C2_FLESH_ALPHA) * np.maximum(lift, eyes))[..., None]
    out = np.concatenate([a * flesh + (1 - a) * rgb, a * scale], axis=-1)
    return Image.fromarray((np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA")


def glint_texture(map_id: str = "a10") -> "Image.Image":
    """CE's glint tile: soft flares bitmap 5 of the built map's tags, x the reflection's tint, opaque (drawn additive: black adds nothing)."""
    from PIL import Image
    import convert_bitmaps as cbm
    import halotags as ht
    m = ht.load_map(map_id)
    tag = next(t for t in m.tags if t.cls == "bitm" and t.path == GLINT_BITMAP)
    img = np.asarray(cbm.decode(m, tag.node["bitmap data"][GLINT_INDEX]).convert("RGB")).astype(np.float64) / 255.0
    return Image.fromarray((np.clip(img * np.array(GLINT_TINT), 0, 1) * 255 + 0.5).astype(np.uint8), "RGB").convert("RGBA")


def texture(mp, h2: dict | None = None) -> "Image.Image":
    """Her texture: the cortana2 bake (CORTANA2), else the H2 cortana_alpha colour with its alpha baked for one additive pass: colour where
    opaque, trace_a code rain where clear (faint: STATIC_CODE)."""
    from PIL import Image
    if CORTANA2:
        return cortana2_texture(mp, h2)
    base = np.asarray(mp.bitmap(H2_TEXTURE)).astype(np.float64) / 255.0
    trace = np.asarray(mp.bitmap(H2_TRACE).convert("L")).astype(np.float64) / 255.0
    reps = (base.shape[0] // trace.shape[0] or 1, base.shape[1] // trace.shape[1] or 1)
    trace = np.tile(trace, reps)[:base.shape[0], :base.shape[1]]
    a = base[..., 3:4]
    code = trace[..., None] * np.array([0.55, 0.75, 1.0])
    rgb = base[..., :3] * a + (1.0 - a) * (0.35 * base[..., :3] + STATIC_CODE * code)
    return Image.fromarray((np.clip(rgb, 0, 1) * 255 + 0.5).astype(np.uint8), "RGB").convert("RGBA")


# --------------------------------------------------------------------------------------------------------------- package
def obj_text(mesh: dict, tier: str) -> str:
    lines = [f"# Halo 2 Cortana, {tier} tier, from the user's Halo 2 disc, retargeted onto the Halo 1 Cortana bind (h2_cortana.py)",
             "mtllib cortana.mtl"]
    lines += [f"v {x:.7g} {y:.7g} {z:.7g}" for x, y, z in mesh["positions"]]
    lines += [f"vt {u:.7g} {1.0 - v:.7g}" for u, v in mesh["uvs"]]   # OBJ v up; the H2 texcoord is top-down like the DCMD's
    lines += [f"vn {x:.5f} {y:.5f} {z:.5f}" for x, y, z in mesh["normals"]]
    lines.append("usemtl cortana")
    for a, b, c in np.asarray(mesh["triangles"]) + 1:
        lines.append(f"f {a}/{a}/{a} {b}/{b}/{b} {c}/{c}/{c}")
    return "\n".join(lines) + "\n"


def skin_json(mesh: dict, h1: dict) -> str:
    """Per OBJ `v`, in order: [n0, n1, w] (H1 node indices, n0's share 0..32767); custom_models.build_blob uses it as is."""
    rows = [[int(a), int(b), int(round(w * 32767))] for a, b, w in zip(mesh["n0"], mesh["n1"], mesh["w"])]
    return json.dumps({"format": 1, "nodes": h1["names"], "vertices": rows}, separators=(",", ":")) + "\n"


# FACE toggle of the DREAMCAST MAGIC viewer (2026-10-27: "Let me toggle between them in the gallery"): her texture WITHOUT the face
# feather (cortana2_texture(mp), flat C2_FLESH_ALPHA), viewer only. actor.json "gallery" names it; custom_models / apply_preferred_models never
# read that key, so the game's bitmaps are unchanged. build_gallery.py stores it at texture row data index 0xB1 (FACE_ORIGINAL_DATA_INDEX).
GALLERY_ORIGINAL = "textures/cortana_original.png"


def package(tiers: dict, h1: dict, tex, rain, out: Path = OUTPUT, glint=None, hair=None, original=None) -> Path:
    """model.obj + skin.json = Fidelity; the Performance and Balanced tiers as their own OBJ + skin (actor.json "tiers"). `glint`: CE's glint
    tile (glint_texture), shipped with CORTANA2 as a second part-less extra. `hair` (hair_overlay): hair.json, named by actor.json "hair".
    `original`: the texture without the face feather, GALLERY_ORIGINAL, named by actor.json "gallery" (the viewer's FACE toggle only)."""
    extras = {"cortana_rain": {"texture": "textures/cortana_rain.png", "kind": "additive"}}
    if glint is not None:
        extras["cortana_glint"] = {"texture": "textures/cortana_glint.png", "kind": "additive", "role": "glint"}
    meta = {
        "format": 1,
        "name": "H2_Cortana",
        "origin": "Halo 2 (Xbox) objects\\characters\\cortana\\cortana, hollywood LOD, from the user's own disc (tools/assets/h2_cortana.py)",
        "donor": H1_MODEL,
        "skin": "explicit",
        # H2 shader pass: transparent one sided; the DC draws her alpha blended (cortana2, the TR header) or additive (add_full)
        "materials": {"cortana": {"texture": "textures/cortana.png", "kind": "alpha" if glint is not None else "additive", "two_sided": False}},
        # part-less textures: the scrolling code rain tile and the glint (custom_models.build_blob extras, src/level.c MODEL_SHADER_RAIN / _GLINT)
        "extras": extras,
        "tiers": {t: {"obj": f"model_{t}.obj", "skin": f"skin_{t}.json"} for t in ("performance", "balanced")},
    }
    if hair is not None:
        meta["hair"] = "hair.json"   # her Halo 2 idle's hair loop on the 4 hair nodes (custom_models.hair_section, src/level.c cortana_hair_apply)
    if original is not None:   # gallery only: build_gallery.py reads it, the game never does (no material, no extra)
        meta["gallery"] = {"face_original": {"material": "cortana", "texture": GALLERY_ORIGINAL}}
    png = io.BytesIO()
    tex.save(png, "PNG")
    out.parent.mkdir(parents=True, exist_ok=True)
    tmp = out.with_suffix(".tmp")
    with zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED) as z:
        def put(name: str, data) -> None:
            """A fixed timestamp, so the same inputs give the same bytes: tools/build-game.ps1 regenerates the package on every build and
            apply_preferred_models' signature (the package's hash) then rebuilds her model only when something really changed."""
            info = zipfile.ZipInfo(name, date_time=(2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(info, data)
        put("actor.json", json.dumps(meta, indent=1) + "\n")
        put("model.obj", obj_text(tiers["fidelity"], "fidelity"))
        put("skin.json", skin_json(tiers["fidelity"], h1))
        for t in ("performance", "balanced"):
            put(f"model_{t}.obj", obj_text(tiers[t], t))
            put(f"skin_{t}.json", skin_json(tiers[t], h1))
        put("textures/cortana.png", png.getvalue())
        rain_png = io.BytesIO()
        rain.save(rain_png, "PNG")
        put("textures/cortana_rain.png", rain_png.getvalue())
        if glint is not None:
            glint_png = io.BytesIO()
            glint.save(glint_png, "PNG")
            put("textures/cortana_glint.png", glint_png.getvalue())
        if hair is not None:
            put("hair.json", hair_json(hair))
        if original is not None:
            original_png = io.BytesIO()
            original.save(original_png, "PNG")
            put(GALLERY_ORIGINAL, original_png.getvalue())
    tmp.replace(out)
    return out


# --------------------------------------------------------------------------------------------------------------- hair overlay
# Halo 2 moves her hair only by skeleton keyframes (docs/plans/SH4DER_CORTANA.md "Hair"; no physics, no cloth): 12 hair bones animated in
# every one of her clips. The package folds those 12 bones onto the 4 Halo 1 hair nodes (BONE_MAP), and her Halo 1 clips hold those nodes
# still against the head. So her Halo 2 idle's own hair motion is baked as a short loop per Halo 1 hair node, which the runtime (src/level.c
# cortana_hair_apply) multiplies onto whatever clip plays. Departure: Halo 1 has no Halo 2 Cortana; requested for her Halo 2 hair
# motion with no physics (2026-10-27).
HAIR_CLIP = "combat:unarmed:idle:var0"   # the one idle in codec 3 (decoded); 100 frames, frame 99 = frame 0 (a loop)
HAIR_GRAPH = "objects\\characters\\cortana\\cortana"
HAIR_FPS = 30.0                          # Halo 2 animation frames a second (its 30 Hz game tick): LIKELY
HAIR_SAMPLES = 50                        # the loop resampled to 50 keys (15 Hz over the 3.3 s loop)
HAIR_CAP_DEG = 6.0                       # no key turns a node more than this (the clip peaks under 2 degrees); the runtime refuses more
HAIR_SEAM_DEG = 0.5                      # the clip's last frame within this of its first: it is the loop's closing copy, dropped


def _qmul(a, b):
    x1, y1, z1, w1 = np.moveaxis(np.asarray(a, np.float64), -1, 0)
    x2, y2, z2, w2 = np.moveaxis(np.asarray(b, np.float64), -1, 0)
    return np.stack([w1 * x2 + x1 * w2 + y1 * z2 - z1 * y2, w1 * y2 - x1 * z2 + y1 * w2 + z1 * x2,
                     w1 * z2 + x1 * y2 - y1 * x2 + z1 * w2, w1 * w2 - x1 * x2 - y1 * y2 - z1 * z2], -1)


def _qconj(q):
    return np.asarray(q, np.float64) * np.array([-1.0, -1.0, -1.0, 1.0])


def _qangle(q) -> np.ndarray:
    return np.degrees(2.0 * np.arccos(np.clip(np.abs(np.asarray(q)[..., 3]), 0.0, 1.0)))


def _mat_quat(r: np.ndarray) -> np.ndarray:
    """3x3 rotation -> unit quaternion x y z w (quat_matrix's inverse)."""
    w = np.sqrt(max(1e-12, 1.0 + r[0, 0] + r[1, 1] + r[2, 2])) / 2.0
    q = np.array([(r[2, 1] - r[1, 2]) / (4 * w), (r[0, 2] - r[2, 0]) / (4 * w), (r[1, 0] - r[0, 1]) / (4 * w), w])
    return q / np.linalg.norm(q)


def _slerp(a, b, t: float) -> np.ndarray:
    b = b if np.dot(a, b) >= 0 else -b
    d = float(np.clip(np.dot(a, b), -1.0, 1.0))
    if d > 0.9999:
        q = a + (b - a) * t
    else:
        th = np.arccos(d)
        q = (np.sin((1 - t) * th) * a + np.sin(t * th) * b) / np.sin(th)
    return q / np.linalg.norm(q)


def hair_overlay(h2: dict, h1: dict, clip: str = HAIR_CLIP, samples: int = HAIR_SAMPLES) -> dict:
    """Her Halo 2 idle's hair motion on the 4 Halo 1 hair nodes -> dict(clip, period_ms, samples, nodes [dict(node, name, pivot, keys
    (samples, 4) x y z w, peak_deg)], offset_deg {name: degrees}).
    Per Halo 2 hair bone and frame: its rotation relative to the head (the chain's local rotations multiplied from the head down), as the
    head-frame rotation G = rel(t) rel_bind^-1 that takes its bind orientation to the clip's. The bones of one Halo 1 node (BONE_MAP: both
    back chains -> frame hair back, bangs -> front, left / right mid -> side1) are averaged, weighted by their skin weight in her mesh. The
    loop's own mean (a steady 2-10 degree hang the idle holds the hair in) is taken out: only the motion is kept, so the hair rests where the
    approved package puts it and sways about that (offset_deg reports the hang left out). G is carried into the Halo 1 bind model space by
    the head's bind frame (the package maps the Halo 2 head frame onto the Halo 1 head node, fit()); the pivot is the weighted bind origin of
    the node's Halo 2 root bones, put in Halo 1 bind space the way their vertices are (deform()). Keys are stored conjugated (the DCMD /
    src/anim.c anim_mat_from convention: R(q) transposed) so the runtime builds the matrix with anim_mat_from as is."""
    mp = h2["map"]
    graph = mp.animation_graph(HAIR_GRAPH)
    if graph["nodes"] != h2["names"]:
        raise SystemExit("Halo 2 Cortana: the animation graph's nodes are not the render model's (order or names)")
    frames, tracks = mp.animation_rotations(graph, clip)
    model = mp.render_model(H2_MODEL)
    bind_local = np.array([n["rotation"] for n in model["nodes"]], np.float64)
    head = h2["names"].index("head")
    parents = h2["parents"]

    def local(i):
        return tracks[i] if i in tracks else np.repeat(bind_local[i:i + 1], frames, 0)

    seam = _qangle(_qmul(_qconj(local(head)[0]), local(head)[-1]))
    cyc = frames - 1 if seam < HAIR_SEAM_DEG and all(_qangle(_qmul(_qconj(q[0]), q[-1])) < HAIR_SEAM_DEG for q in tracks.values()) else frames
    weight = np.zeros(len(h2["names"]))
    for s in range(h2["bones"].shape[1]):
        np.add.at(weight, h2["bones"][:, s], h2["weights"][:, s])
    i1 = {n: i for i, n in enumerate(h1["names"])}
    f = fit(h2, h1)
    head1 = h1["worlds"][i1["bip01 head"], :3, :3]
    nodes, offset = [], {}
    for h1_name in ("frame hair back", "frame hair front", "frame hair left side1", "frame hair right side1"):
        bones = [i for i, n in enumerate(h2["names"]) if BONE_MAP[n][0] == h1_name]
        if not bones:
            raise SystemExit(f"Halo 2 Cortana: no Halo 2 bone maps onto {h1_name!r}")
        acc = np.zeros((cyc, 4))
        for b in bones:
            chain, j = [], b
            while j != head:
                if j < 0:
                    raise SystemExit(f"Halo 2 Cortana: {h2['names'][b]} is not under the head")
                chain.append(j)
                j = parents[j]
            rel, rel_bind = np.tile([0.0, 0.0, 0.0, 1.0], (cyc, 1)), np.array([0.0, 0.0, 0.0, 1.0])
            for j in reversed(chain):
                rel, rel_bind = _qmul(rel, local(j)[:cyc]), _qmul(rel_bind, bind_local[j])
            g = _qmul(rel, _qconj(rel_bind))
            acc += weight[b] * g * np.sign(g[:, 3:4])
        avg = acc / np.linalg.norm(acc, axis=1, keepdims=True)
        mean = avg.sum(0) / np.linalg.norm(avg.sum(0))
        offset[h1_name] = float(_qangle(mean))
        dev = _qmul(avg, _qconj(mean)[None])        # the motion about the hang, head frame
        q_head = _mat_quat(head1)
        model_q = _qmul(_qmul(q_head[None], dev), _qconj(q_head)[None])   # into Halo 1 bind model space
        roots = [b for b in bones if parents[b] == head] or bones
        w_roots = np.array([max(weight[b], 1e-9) for b in roots])
        origin = (h2["worlds"][roots, :3, 3] * w_roots[:, None]).sum(0) / w_roots.sum()
        pivot = deform(f, h2, h1, np.array([roots[0]]), origin[None])[0]
        keys = np.array([_slerp(model_q[int(np.floor(t)) % cyc], model_q[(int(np.floor(t)) + 1) % cyc], t - np.floor(t))
                         for t in np.arange(samples) * (cyc / samples)])
        keys *= np.sign(keys[:, 3:4])
        peak = float(_qangle(keys).max())
        if peak > HAIR_CAP_DEG:
            raise SystemExit(f"Halo 2 Cortana hair: {h1_name} turns {peak:.1f} degrees, over the {HAIR_CAP_DEG} degree cap")
        nodes.append(dict(node=i1[h1_name], name=h1_name, pivot=pivot, keys=_qconj(keys), peak_deg=peak,
                          bones=[h2["names"][b] for b in bones]))
    return dict(clip=clip, period_ms=int(round(cyc / HAIR_FPS * 1000.0)), samples=samples, nodes=nodes, offset_deg=offset)


def hair_json(hair: dict) -> str:
    """The package's hair.json (custom_models.hair_section packs it into the DCMD)."""
    return json.dumps({
        "format": 1, "source": f"Halo 2 {HAIR_GRAPH} '{hair['clip']}' hair tracks (h2_cortana.py hair_overlay)",
        "period_ms": hair["period_ms"], "cap_deg": HAIR_CAP_DEG,
        "nodes": [{"node": n["node"], "name": n["name"], "pivot": [round(float(c), 7) for c in n["pivot"]],
                   "keys": [[int(v) for v in np.clip(np.rint(k * 32767.0), -32767, 32767)] for k in n["keys"]]} for n in hair["nodes"]],
    }, separators=(",", ":")) + "\n"


# --------------------------------------------------------------------------------------------------------------- preview
def h1_clips(map_id: str = "a10") -> list:
    """[(name, worlds (frames, nodes, 4, 4))]: the H1 Cortana gameplay graph clips and her a10 cinematic clips, model node order."""
    import anim_lib as al
    from convert_collision import read_pak
    import halotags as ht
    root = ROOT / "assets_build" / map_id
    tags = read_pak(root)
    m = ht.load_map(map_id)
    model = next(t for t in m.tags if t.path == H1_MODEL and t.cls in ("mode", "mod2"))
    names = [n["name"] for n in model.node["nodes"]]
    parents = [n["parent node index"] for n in model.node["nodes"]]
    defaults = [(n["default rotation"], n["default translation"]) for n in model.node["nodes"]]
    graphs = [t.index for t in m.tags if t.path == H1_MODEL and t.cls == "antr"] + [H1_CINEMATIC_GRAPH]
    out = []
    for g in graphs:
        if g not in tags:
            continue
        gnodes, anims = al.load_antr(tags[g][1], decode_compressed=True)
        by = {n: i for i, (n, _p) in enumerate(gnodes)}
        for a in anims:
            if a.data is None or not a.frames or a.type == 1:   # overlays (talk, look, emotions) are offsets over a base clip
                continue
            frames = np.zeros((a.frames, len(names), 4, 4))
            for f in range(a.frames):
                for i in range(len(names)):
                    gi = by.get(names[i])
                    q, t = (a.rot[f, gi], a.pos[f, gi]) if gi is not None else defaults[i]
                    local = np.eye(4)
                    local[:3, :3] = quat_matrix(np.array(q, np.float64) * np.array([-1, -1, -1, 1]))
                    local[:3, 3] = t
                    frames[f, i] = local if parents[i] < 0 else frames[f, parents[i]] @ local
            out.append((a.name, frames))
    return out


def write_preview(r: dict, h2: dict, h1: dict, tex, tiers: dict, out: Path = PREVIEW):
    out.mkdir(parents=True, exist_ok=True)
    tex.save(out / "cortana_h2.png")
    clips = h1_clips()
    np.savez_compressed(
        out / "preview.npz",
        h1_names=np.array(h1["names"]), h1_parents=np.array(h1["parents"]), h1_bind=h1["worlds"],
        h1_pos=h1["positions"], h1_tris=h1["triangles"], h1_uv=h1["uvs"], h1_n0=h1["n0"], h1_n1=h1["n1"], h1_w=h1["w"],
        h2_names=np.array(h2["names"]), h2_parents=np.array(h2["parents"]), h2_bind=h2["worlds"],
        h2_src_pos=h2["positions"], h2_tris=h2["triangles"], h2_uv=h2["uvs"],
        h2_pos=r["positions"], h2_n0=r["n0"], h2_n1=r["n1"], h2_w=r["w"],
        **{f"{t}_{k}": tiers[t][key] for t in tiers if t != "fidelity"
           for k, key in (("pos", "positions"), ("tris", "triangles"), ("uv", "uvs"), ("n0", "n0"), ("n1", "n1"), ("w", "w"))},
        clip_names=np.array([c[0] for c in clips]), clip_frames=np.array([len(c[1]) for c in clips]),
        clip_worlds=np.concatenate([c[1] for c in clips]) if clips else np.zeros((0, len(h1["names"]), 4, 4)),
    )
    return out / "preview.npz", [(c[0], len(c[1])) for c in clips]


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--report", action="store_true", help="read only: print the fit, write nothing")
    ap.add_argument("--no-preview", action="store_true", help="skip export/h2/cortana/preview.npz (the Blender check)")
    ap.add_argument("--prepare-map", action="store_true", help="extract/copy the required Halo 2 map, then stop")
    ap.add_argument("--out", type=Path, default=OUTPUT, help="where the package goes (default: the tracked import/prefer package); "
                    "tools/build-game.ps1 writes it under build/ and refuses an image when it differs from the tracked one")
    ns = ap.parse_args(argv)
    path = prepare_map()
    if ns.prepare_map:
        print(f"Halo 2 map ready: {path}")
        return
    h2 = prepare(load_h2())
    h1 = load_h1()
    r = retarget(h2, h1)
    f = r["fit"]
    print(f"H2 Cortana: {len(h2['positions'])} vertices, {len(h2['triangles'])} triangles, {len(h2['names'])} bones; "
          f"H1 rig {len(h1['names'])} nodes, H1 mesh {len(h1['positions'])} vertices {len(h1['triangles'])} triangles")
    print(f"body scale {f['body']:.4f}; height H1 {np.ptp(h1['positions'][:, 2]):.4f}, H2 fitted {np.ptp(r['positions'][:, 2]):.4f}; "
          f"width (y) H1 {np.ptp(h1['positions'][:, 1]):.4f}, H2 fitted {np.ptp(r['positions'][:, 1]):.4f}")
    for name, (l1, l2) in sorted(f["lengths"].items()):
        print(f"  {name:12} H1 {l1:.4f}  H2 x body {l2:.4f}  stretch {l1 / l2:.2f}")
    print(f"weight dropped by the two-bone limit: mean {r['dropped'].mean():.3f}, max {r['dropped'].max():.3f}, "
          f"vertices over 0.1: {(r['dropped'] > 0.1).sum()}")
    hair = hair_overlay(h2, h1)
    print(f"hair loop: Halo 2 '{hair['clip']}', {hair['period_ms']} ms, {hair['samples']} keys; " + ", ".join(
        f"{n['name']} peak {n['peak_deg']:.2f} deg (hang left out {hair['offset_deg'][n['name']]:.1f})" for n in hair["nodes"]))
    if ns.report:
        return
    tex = texture(h2["map"], h2)   # with the FACE FEATHER (Halo 2's hollywood mesh: its uvs cover every tier's head)
    tiers = tier_meshes(h1)
    for t, mesh in tiers.items():
        print(f"  {t:12} {len(mesh['triangles']):5} triangles {len(mesh['positions']):5} vertices  (Halo 2 section slot L{TIER_LODS[t] + 1})")
    original = cortana2_texture(h2["map"]) if CORTANA2 else None   # the viewer's FACE ORIGINAL: no face feather
    print(f"wrote {package(tiers, h1, tex, rain_texture(h2['map']), glint=glint_texture() if CORTANA2 else None, hair=hair, original=original, out=ns.out)}")
    if not ns.no_preview:
        shown = {t: m for t, m in tiers.items() if t != "fidelity"}
        path, clips = write_preview(r, h2, h1, tex, shown)
        print(f"wrote {path} ({len(clips)} H1 clips: " + ", ".join(f"{n} {c}" for n, c in clips) + ")")


if __name__ == "__main__":
    main()
