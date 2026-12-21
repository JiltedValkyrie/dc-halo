#!/usr/bin/env python3
"""OUTPOST / FIREFIGHT bot bodies (Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight, no bots, no recruits): the bodies her squad wears, each a
mesh bound to the Halo 1 cyborg's 19 node skeleton so every Chief clip plays on it (docs/plans/OUTPOST.md 3.8, 8.1). Hidden gallery.pak rows
(build_gallery.py, flag ROW_BODY), loaded only in FIREFIGHT and only for the bodies a match uses (src/level.c ff_bodies_*); the campaign never
reads them. The male Spartan is the Chief's own low body (the player body model, no row).

  python tools/assets/outpost_bodies.py [--assets DIR]   # read only: what each row would hold (triangles, vertices, model and map bytes)

Bodies (src/outpost_bodies.h OB_*; her picks by eye, 2026-10-25):
  0-2  male marine, heads marcus helmet / charles helmet / marcus cap: the armoured marine's signed-off Performance hand cut (558 / 558 / 542 tris),
       outpost_bodies_marine.json (taken from import/3d/b30, skin from the export's skin table).
  3-5  female marine, heads laura / lorraine / michelle ("B"): Halo 2's marine_female from her own Halo 2 disc (01b_spacestation.map): Halo 2's level 1
       body, legs, helmet and packs, her level 4 head, the level 4 hands as mitts (index and ring-chain fingers replaced by an octagonal fist prism round
       the gripped fingers, the thumb kept), level 1's rigid skin blended from the nearest level 4 vertex. 750 / 802 / 846 tris. Its outfit (body, legs,
       helmet, packs) carries a vertex change colour mask: a bot of a colour is drawn darkened toward it (REEF blue: a multiply cannot lighten).
  6    female Spartan "v4": the Halo 1 Chief's low geometry reshaped in place (narrower waist, slimmer limbs and shoulders, a flat chest plate a little
       forward), same vertices, UVs and skin (612 tris drawn: the low's 644 without the 32 light shield triangles, an effect shader). The cyborg base map
       untinted, with the three bot colour copies (data index 0xC0 + 45..47, the Chief bots' rows) baked as convert_bitmaps bakes them. Its visor
       carries KILN's reflection record (the visor soso's env_reflect entry, its cube baked to a 128 px sphere map of the row, the per vertex mask
       and the 4x / 16x alternatives), drawn under ARMOUR REFLECTIONS like the Chief's; the visor texels of the base map alone are near black.
Every body is bent from its own bind into the cyborg bind and each limb is stretched along its bone so the joints meet: the clips carry the cyborg's
node translations (src/anim.c bakes the defaults into every clip), so a body takes the Chief's bone lengths (2026-10-25, "Chief-sized").
"""
from __future__ import annotations

import json
import os
import struct
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

ROW_BODY = 64            # build_gallery / level.c GALLERY_ROW_BODY
CATALOG_BODY = 0xFE00    # the row's catalog = CATALOG_BODY | body id (src/outpost_bodies.h)
ID_BASE = 0xC00000       # each body row's own tag id space: ID_BASE + body * ID_STRIDE (build_gallery stats["id_base"])
ID_STRIDE = 0x100
MODEL_SRC = 0x7D2000     # source model id of body k (renumbered into its id space)
H2_MAP = "01b_spacestation.map"
FEMALE = "objects\\characters\\marine\\marine_female\\marine_female"
MARINE = "characters\\marine_armored\\marine_armored"
CYBORG = "characters\\cyborg\\cyborg"
H1_MAP = "a30"
CYB_NAMES = ["bip01 pelvis", "bip01 l thigh", "bip01 r thigh", "bip01 spine", "bip01 l calf", "bip01 r calf", "bip01 spine1", "bip01 l clavicle",
             "bip01 l foot", "bip01 neck", "bip01 r clavicle", "bip01 r foot", "bip01 head", "bip01 l upperarm", "bip01 r upperarm", "bip01 l forearm",
             "bip01 r forearm", "bip01 l hand", "bip01 r hand"]
CYB_PARENTS = [-1, 0, 0, 0, 1, 2, 3, 6, 4, 6, 6, 5, 9, 7, 10, 13, 14, 15, 16]   # the cyborg's node parents (Sources checks them against the a10 blob)
# The bone table (docs/plans/OUTPOST.md 3.8, O2b's first step): Halo 2's marine_female has 53 nodes; these are its 33 body and hand bones in the
# render model's order, each as (H2 name, H2 parent name, the cyborg node 0..18 its vertices end on). A bone of the same name ("l_upperarm" =
# "bip01 l upperarm") is fitted onto that node; a toe rides its foot and a finger its hand (the cyborg has no toe or finger node). The other 20 nodes
# (physics_control, the eyes, jaw and the 16 f_* face bones) are dropped: physics_control rides the pelvis and the face the head (female_levels).
# Read from 01b_spacestation.map with h2map.render_model; female_levels refuses a disc whose skeleton differs.
H2_BODY_BONES = [
    ("pelvis", None, 0), ("l_thigh", "pelvis", 1), ("r_thigh", "pelvis", 2), ("spine", "pelvis", 3), ("l_calf", "l_thigh", 4), ("r_calf", "r_thigh", 5),
    ("spine1", "spine", 6), ("l_foot", "l_calf", 8), ("r_foot", "r_calf", 11), ("l_clavicle", "spine1", 7), ("neck", "spine1", 9), ("r_clavicle", "spine1", 10),
    ("l_toe", "l_foot", 8), ("r_toe", "r_foot", 11), ("l_upperarm", "l_clavicle", 13), ("head", "neck", 12), ("r_upperarm", "r_clavicle", 14),
    ("l_forearm", "l_upperarm", 15), ("r_forearm", "r_upperarm", 16), ("l_hand", "l_forearm", 17), ("r_hand", "r_forearm", 18),
    ("l_index1", "l_hand", 17), ("l_ring1", "l_hand", 17), ("l_thumb1", "l_hand", 17), ("r_index1", "r_hand", 18), ("r_ring1", "r_hand", 18),
    ("r_thumb1", "r_hand", 18), ("l_index2", "l_index1", 17), ("l_ring2", "l_ring1", 17), ("l_thumb2", "l_thumb1", 17), ("r_index2", "r_index1", 18),
    ("r_ring2", "r_ring1", 18), ("r_thumb2", "r_thumb1", 18)]
H2_DROPPED = 20


def check_h2_bones(names, parents):
    """The disc's skeleton is the one the table was read from: 53 nodes, the 33 body bones in this order with these parents. -> {H2 index: cyborg node}."""
    if len(names) != len(H2_BODY_BONES) + H2_DROPPED:
        raise BodyError(f"marine_female has {len(names)} nodes, not {len(H2_BODY_BONES) + H2_DROPPED}")
    body = [i for i, n in enumerate(names) if n in {b[0] for b in H2_BODY_BONES}]
    got = [(names[i], names[parents[i]] if parents[i] >= 0 else None) for i in body]
    if got != [(b[0], b[1]) for b in H2_BODY_BONES]:
        raise BodyError(f"marine_female's body bones differ from the bone table: {got}")
    return {i: b[2] for i, b in zip(body, H2_BODY_BONES)}


BODIES = [("MARINE M MARCUS", "marine_m", "head_marcus"), ("MARINE M CHARLES", "marine_m", "head_charles"), ("MARINE M CAP", "marine_m", "head_marcus_cap"),
          ("MARINE F LAURA", "marine_f", "laura"), ("MARINE F LORRAINE", "marine_f", "lorraine"), ("MARINE F MICHELLE", "marine_f", "michelle"),
          ("SPARTAN F", "spartan_f", None), ("SPARTAN F MARK VI", "mark_vi_f", None), ("GRUNT", "grunt", None)]
GRUNT = "characters\\grunt\\grunt"      # the Covenant grunt's biped model tag (Halo 1 a30)
GRUNT_PERM = "base00"                  # the bare permutation (342 super low triangles; "shellback" carries the methane tank's shell)
GRUNT_PINK_ARGB = 0xFFFF10F0           # the fixed neon pink the grunt is baked in (2026-10-28): no player swatch, no change colour copies
GRUNT_SCALE_PM = 756                   # src/outpost_bodies.h OB_GRUNT_SCALE_PM: the per mille the bent body is scaled about the feet to be the grunt's real height (grunt() measures it and prints it; tests/test_outpost_bodies.py pins the two together)
FEMALE_TINTED = {"body", "legs", "helmet", "packs_abdomin", "packs_arms", "packs_chest", "packs_thigh"}   # the vertex change colour mask (255)
SHADER_CC, SHADER_CC_MAP = 8, 16       # convert_models.py
CHIEF_BOT_ROW0 = 45                    # convert_bitmaps.py CHIEF_BOT_ROW0 / CHIEF_BOT_COLOURS
MAP_SIDE = 256     # every body map at most this side (VQ, like the alt Chief row's gameplay map, h2_chief.ALT_SIDE)
MITT_PAD = 0.001                       # wu round the gripped fingers
# the female Spartan v4 (2026-10-25, "F spartan looks good"): radial factors per bone (start, middle, end), the torso profile by height
# (z, lateral, depth), the chest plate (forward push, its height, its fall above / below, its flat width and edge)
SPARTAN_V4 = dict(
    limbs={"bip01 l thigh": (0.96, 0.86, 0.91), "bip01 r thigh": (0.96, 0.86, 0.91), "bip01 l calf": (0.91, 0.87, 0.97), "bip01 r calf": (0.91, 0.87, 0.97),
           "bip01 l upperarm": (0.82, 0.82, 0.87), "bip01 r upperarm": (0.82, 0.82, 0.87), "bip01 l forearm": (0.88, 0.86, 0.92), "bip01 r forearm": (0.88, 0.86, 0.92)},
    hand=0.92,
    torso=[(0.33, 1.0, 1.0), (0.38, 0.97, 0.97), (0.415, 0.92, 0.94), (0.455, 0.74, 0.84), (0.49, 0.80, 0.88), (0.52, 0.87, 0.96), (0.56, 0.88, 1.0),
           (0.60, 0.87, 1.0), (0.65, 0.90, 1.0), (0.70, 1.0, 1.0)],
    chest=dict(amp=0.0075, z=0.56, z_up=0.03, z_dn=0.06, y_flat=0.03, y_fall=0.03, under=-0.002, under_z=0.495, under_zs=0.02))
SPARTAN_DROP = ("light shield", "light shield generator")   # effect shaders of the Chief, not armour


class BodyError(ValueError):
    pass


# ------------------------------------------------------------------------------------------------ skeleton maths
def h1_worlds(rots, poss, parents):
    """Halo 1 node rotations as the tags / DCMD store them: the conjugate (h2_chief.stored)."""
    import h2_chief as hc
    W = []
    for i in range(len(parents)):
        M = np.eye(4)
        x, y, z, w = rots[i]
        M[:3, :3] = hc.quat_matrix((-x, -y, -z, w))
        M[:3, 3] = poss[i]
        W.append(M if parents[i] < 0 else W[parents[i]] @ M)
    return np.array(W)


def lbs(P, B, WT, D):
    WT = WT / np.maximum(WT.sum(1, keepdims=True), 1e-9)
    ph = np.c_[P, np.ones(len(P))]
    return sum(WT[:, k:k + 1] * np.einsum("nij,nj->ni", D[B[:, k]], ph)[:, :3] for k in range(B.shape[1]))


def stretch_bend(W_src, cyb_of, ride_of, W_cyb, parents):
    """Bend matrices taking a source bind onto the cyborg bind: a uniform scale (head height ratio), then per node with one child an axial stretch
    along the bone so its child joint lands on the cyborg's; riders (toes, face, ponytail, fingers) follow their node rigidly."""
    N = len(W_src)
    src_of_cyb = {cyb_of[i]: i for i in range(N) if cyb_of[i] is not None}
    s = W_cyb[12][2, 3] / W_src[src_of_cyb[12]][2, 3]
    S = np.diag([s, s, s, 1.0])
    bend = np.zeros((N, 4, 4))
    for i in range(N):
        j = cyb_of[i]
        if j is None:
            continue
        kids = [c for c in range(len(parents)) if parents[c] == j]
        A = np.eye(4)
        if len(kids) == 1 and kids[0] in src_of_cyb:   # a source without hand nodes (the grunt's 17): its forearm keeps its length
            ci = src_of_cyb[kids[0]]
            t_src = (np.linalg.inv(W_src[i]) @ W_src[ci])[:3, 3] * s
            t_cyb = (np.linalg.inv(W_cyb[j]) @ W_cyb[kids[0]])[:3, 3]
            ls = np.linalg.norm(t_src)
            if ls > 1e-4:
                u = t_src / ls
                A[:3, :3] = np.eye(3) + (np.linalg.norm(t_cyb) / ls - 1) * np.outer(u, u)
        Ws = W_src[i].copy()
        Ws[:3, 3] *= s
        bend[i] = W_cyb[j] @ A @ np.linalg.inv(Ws) @ S
    for i in range(N):
        if cyb_of[i] is None:
            bend[i] = bend[ride_of[i]]
    return bend, float(s)


def vertex_normals(P, T):
    N = np.zeros_like(P)
    fn = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    for k in range(3):
        np.add.at(N, T[:, k], fn)
    return N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)


def two(B, WT):
    """(n, k) nodes / weights -> n0, n1, w (n0's share 0..1): the two largest, merged when one node."""
    B = np.asarray(B)
    WT = np.asarray(WT, float)
    n0, n1, w = np.zeros(len(B), np.int64), np.zeros(len(B), np.int64), np.ones(len(B))
    for v in range(len(B)):
        acc = {}
        for b, x in zip(B[v], WT[v]):
            acc[int(b)] = acc.get(int(b), 0.0) + float(x)
        top = sorted(acc.items(), key=lambda kv: -kv[1])[:2]
        n0[v] = top[0][0]
        if len(top) > 1 and top[1][1] > 0:
            n1[v] = top[1][0]
            w[v] = top[0][1] / (top[0][1] + top[1][1])
        else:
            n1[v] = n0[v]
    return n0, n1, w


# ------------------------------------------------------------------------------------------------ sources
class Sources:
    def __init__(self, assets: Path | None = None):
        import halotags as ht
        import h2_chief as hc
        self.ht, self.hc = ht, hc
        self.assets = Path(assets) if assets else ht.ROOT / "assets_build"
        blob = hc.cyborg_blob(self.assets, "a10")
        count, parents, W1, node_bytes, markers, _head = hc.cyborg_skeleton(blob)
        if count != 19:
            raise BodyError(f"the cyborg has {count} nodes, not 19")
        if list(parents) != CYB_PARENTS:
            raise BodyError(f"the cyborg's node parents {list(parents)} differ from CYB_PARENTS (the bone table's targets)")
        self.parents, self.W_cyb, self.node_bytes, self.markers = parents, W1, node_bytes, markers
        self._h1 = None
        self._h2 = None

    def h1(self):
        if self._h1 is None:
            self._h1 = self.ht.load_map(H1_MAP)
        return self._h1

    def h2(self):
        if self._h2 is None:
            import h2map
            self._h2 = h2map.H2Map(h2map.require_maps(H2_MAP)[H2_MAP])
        return self._h2

    def close(self):
        """Closes the Halo 2 map (and the shared maps it opened); the Halo 1 map holds no file."""
        if self._h2 is not None:
            self._h2.close()
            self._h2 = None


def h1_tag(src, path):
    return next(t for t in src.h1().find("mode") if t.path == path)


def h1_bitmap(src, idx):
    import convert_bitmaps as cbm
    m = src.h1()
    return cbm.decode(m, m.tags[idx].node["bitmap data"][0])


# ------------------------------------------------------------------------------------------------ bodies -> (parts [(material key, level dict)], maps {key: PIL}, mask)
def marine_m(src, head):
    """The male marine with one head: parts per material, cyborg-bound."""
    import convert_bsp as cb
    data = json.loads((HERE / "outpost_bodies_marine.json").read_text())
    tag = h1_tag(src, MARINE)
    nodes = tag.node["nodes"]
    names = [n["name"] for n in nodes]
    W_m = h1_worlds([n["default rotation"] for n in nodes], [n["default translation"] for n in nodes], [n["parent node index"] for n in nodes])
    cyb_of = [CYB_NAMES.index(n) if n in CYB_NAMES else None for n in names]
    ride_of = [None if c is not None else names.index("bip01 head") for c in cyb_of]
    bend, s = stretch_bend(W_m, cyb_of, ride_of, src.W_cyb, src.parents)
    to_cyb = np.array([c if c is not None else CYB_NAMES.index("bip01 head") for c in cyb_of])
    shader_of = {}
    for i, sh in enumerate(tag.node["shaders"]):
        if sh["shader"]:
            shader_of[sh["shader"].path.split("\\")[-1].replace(" ", "_")] = cb.base_map(sh["shader"])[0]
    parts, maps = [], {}
    for p in data["parts"]:
        if p["region"].startswith("head") and p["region"] != head:
            continue
        P = np.array(p["positions"])
        B = np.stack([p["n0"], p["n1"]], 1)
        WT = np.stack([p["w"], 1 - np.array(p["w"])], 1)
        bent = lbs(P, B, WT, bend)
        key = p["material"]
        bm = shader_of.get(key)
        if bm is None:
            raise BodyError(f"marine shader {key} has no base map")
        if key not in maps:
            maps[key] = h1_bitmap(src, bm)
        # the json keeps Halo 1's clockwise-front order: counter-clockwise here, as spartan_f (else the row is wound inside out)
        parts.append((key, dict(positions=bent, uvs=np.array(p["uvs"]), triangles=np.array(p["tris"])[:, [0, 2, 1]], n0=to_cyb[B[:, 0]], n1=to_cyb[B[:, 1]],
                                w=np.array(p["w"]), mask=None)))
    return parts, maps, dict(uniform_scale=round(s, 4))


def female_levels(src):
    """Her Halo 2 render model, the Halo 2 Chief's AIM finger curls applied to her own fingers (h2_chief_hands.grip), the bend to the cyborg."""
    import h2_chief as hc
    import h2_chief_hands as hh
    mp = src.h2()
    rm = mp.render_model(FEMALE)
    names = [n["name"] for n in rm["nodes"]]
    parents = [n["parent"] for n in rm["nodes"]]
    table = check_h2_bones(names, parents)
    W2 = hc.bind_worlds(rm["nodes"])
    poses = hc.load_poses()
    with hc.open_maps() as chief_map:
        cnodes = chief_map.render_model(hc.CHIEF)["nodes"]
    cn = [n["name"] for n in cnodes]
    cp = [n["parent"] for n in cnodes]
    Wc = hc.bind_worlds(cnodes)
    AIMc = hc.pose_frames(next(p for p in poses["poses"] if p["name"] == hc.GRIP_POSE))
    A = W2.copy()
    for i, nm in enumerate(names):
        if any(nm.endswith(f) for f in hh.FINGERS):
            k = cn.index(nm)
            bl = np.linalg.inv(Wc[cp[k]]) @ Wc[k]
            al = np.linalg.inv(AIMc[cp[k]]) @ AIMc[k]
            L = np.linalg.inv(W2[parents[i]]) @ W2[i]
            L[:3, :3] = L[:3, :3] @ (bl[:3, :3].T @ al[:3, :3])
            A[i] = A[parents[i]] @ L
    ride = {}
    for i, nm in enumerate(names):
        if nm in hc.H1_OF_H2 and not nm.endswith("_toe"):
            continue
        ride[i] = names.index(nm[0] + "_foot") if nm.endswith("_toe") else names.index("pelvis") if nm == "physics_control" else \
            names.index(nm[0] + "_hand") if any(nm.endswith(f) for f in hh.FINGERS) else names.index("head")
    cyb_of = [hc.H1_OF_H2[n] if n in hc.H1_OF_H2 and not n.endswith("_toe") else None for n in names]
    bend, s = stretch_bend(W2, cyb_of, [ride.get(i) for i in range(len(names))], src.W_cyb, src.parents)
    h1map = np.array([cyb_of[i] if cyb_of[i] is not None else cyb_of[ride[i]] for i in range(len(names))])
    if any(h1map[i] != c for i, c in table.items()):
        raise BodyError("the bend's node map differs from the bone table (H2_BODY_BONES)")
    return dict(rm=rm, names=names, W2=W2, A=A, bend=bend, h1map=h1map, scale=s)


def female_level(F, head, slot):
    """One level of the regions: positions, uvs (v down), bones / weights (n, 3), triangles, material names, region per triangle. Level 4's body
    skins 6 collar vertices to the pelvis (levels 1 and top skin them to spine1 / neck): those take the top level's skin."""
    rm, names, W2 = F["rm"], F["names"], F["W2"]
    reg = {r["name"]: {p["name"]: p["sections"] for p in r["permutations"]} for r in rm["regions"]}
    rows = [("arms", "female"), ("body", "female"), ("legs", "female"), ("helmet", "on"), ("packs_abdomin", "on"), ("packs_arms", "on"),
            ("packs_chest", "on"), ("packs_thigh", "on"), ("head", head)]
    out = dict(P=[], uv=[], B=[], WT=[], T=[], mat=[], reg=[])
    base = 0
    for r, perm in rows:
        s = rm["sections"][reg[r][perm][slot]]
        B, WT = s["bones"].copy(), s["weights"].copy()
        if r == "body":
            top = rm["sections"][reg["body"]["female"][5]]
            bad = np.where((B[:, 0] == names.index("pelvis")) & (WT[:, 0] > 0.99) & (s["positions"][:, 2] > W2[names.index("spine1")][2, 3]))[0]
            for v in bad:
                k = int(np.argmin(((top["positions"] - s["positions"][v]) ** 2).sum(1)))
                B[v], WT[v] = top["bones"][k], top["weights"][k]
        out["P"].append(s["positions"]); out["uv"].append(s["uvs"]); out["B"].append(B); out["WT"].append(WT)
        out["T"].append(s["triangles"] + base)
        out["mat"] += [rm["materials"][m].split("\\")[-1] for m in s["materials"]]
        out["reg"] += [r] * len(s["triangles"])
        base += len(s["positions"])
    lvl = {k: (np.concatenate(v) if k not in ("mat", "reg") else v) for k, v in out.items()}
    return lvl


def gripped(F, lvl):
    import h2_chief_hands as hh
    g = hh.grip(dict(positions=lvl["P"], normals=np.zeros_like(lvl["P"]) + [0, 0, 1.0], uvs=lvl["uv"], bones=lvl["B"], weights=lvl["WT"],
                     triangles=lvl["T"], materials=np.zeros(len(lvl["T"]), np.int64)), F["names"], F["W2"], F["A"])
    out = dict(lvl)
    WT = np.asarray(g["weights"], float)
    out.update(P=np.asarray(g["positions"], float), B=np.asarray(g["bones"]), WT=WT / np.maximum(WT.sum(1, keepdims=True), 1e-9))
    return out


def only(l, regions, keep=True):
    sel = np.array([(r in regions) == keep for r in l["reg"]])
    T = l["T"][sel]
    used = np.unique(T)
    remap = -np.ones(len(l["P"]), np.int64)
    remap[used] = np.arange(len(used))
    return dict(P=l["P"][used], uv=l["uv"][used], B=l["B"][used], WT=l["WT"][used], T=remap[T], mat=[m for m, k in zip(l["mat"], sel) if k],
                reg=[r for r, k in zip(l["reg"], sel) if k], used=used)


def merge(levels):
    out = dict(P=[], uv=[], B=[], WT=[], T=[], mat=[], reg=[])
    base = 0
    for l in levels:
        for k in ("P", "uv", "B", "WT"):
            out[k].append(np.asarray(l[k]))
        out["T"].append(np.asarray(l["T"]) + base)
        out["mat"] += l["mat"]
        out["reg"] += l["reg"]
        base += len(l["P"])
    return {k: (np.concatenate(v) if k not in ("mat", "reg") else v) for k, v in out.items()}


def mitts(F, L4, raw_bones, raw_weights):
    """Level 4's hands with the index and ring-chain fingers replaced by an octagonal fist prism (28 triangles a hand): its axis across the knuckles
    (index1 -> ring1), its cross-section the octagon of four slab pairs holding the gripped fingers' vertices, its UVs one finger-back triangle of
    the glove chart. The thumb and the palm stay Halo 2's own triangles."""
    names, W2 = F["names"], F["W2"]
    fingers = {names.index(s + n) for s in "lr" for n in ("_index1", "_index2", "_ring1", "_ring2")}
    arms = only(L4, {"arms"})
    used = arms["used"]
    dom = np.array([raw_bones[v, np.argmax(raw_weights[v])] for v in used])
    fing_v = np.isin(dom, list(fingers))
    T = arms["T"]
    drop = np.array([fing_v[t].any() for t in T])
    P, UV, B, WT = arms["P"], arms["uv"], arms["B"], arms["WT"]
    newP, newUV, newB, newW, newT = [P], [UV], [B], [WT], [T[~drop]]
    base = len(P)
    for side in "lr":
        h = names.index(side + "_hand")
        Wh = W2[h]
        mine = np.array([names[d][0] == side for d in dom])
        fv = np.where(fing_v & mine)[0]
        loc = (np.linalg.inv(Wh) @ np.c_[P[fv], np.ones(len(fv))].T).T[:, :3]
        k1 = (np.linalg.inv(Wh) @ W2[names.index(side + "_index1")])[:3, 3]
        k2 = (np.linalg.inv(Wh) @ W2[names.index(side + "_ring1")])[:3, 3]
        ax = (k2 - k1) / np.linalg.norm(k2 - k1)
        e1 = np.cross(ax, [0, 0, 1.0]) if abs(ax[2]) < 0.9 else np.cross(ax, [1.0, 0, 0])
        e1 /= np.linalg.norm(e1)
        e2 = np.cross(ax, e1)
        q, t = np.c_[loc @ e1, loc @ e2], loc @ ax
        dirs = [np.array([np.cos(a), np.sin(a)]) for a in np.arange(8) * np.pi / 4]
        hs = [float((q @ d).max()) + MITT_PAD for d in dirs]
        octv = [np.linalg.solve(np.array([dirs[k], dirs[(k + 1) % 8]]), [hs[k], hs[(k + 1) % 8]]) for k in range(8)]
        t0, t1 = t.min() - MITT_PAD, t.max() + MITT_PAD
        local = np.array([ax * tt + e1 * o[0] + e2 * o[1] for tt in (t0, t1) for o in octv])
        wc = (Wh @ np.c_[local, np.ones(16)].T).T[:, :3]
        c = wc.mean(0)
        ftris = [tt for tt in T[drop] if mine[tt].any()]
        area = [np.linalg.norm(np.cross(P[tt[1]] - P[tt[0]], P[tt[2]] - P[tt[0]])) for tt in ftris]
        ut = UV[ftris[int(np.argmax(area))]]
        quad = [ut[0], ut[1], ut[2], ut[2] + ut[0] - ut[1]]
        faces = [(k, (k + 1) % 8, 8 + (k + 1) % 8, 8 + k) for k in range(8)] + [tuple(range(8)), tuple(range(15, 7, -1))]
        for f in faces:
            ids = list(range(base, base + len(f)))
            newP.append(wc[list(f)])
            newUV.append(np.array([quad[k % 4] for k in range(len(f))]))
            newB.append(np.full((len(f), B.shape[1]), h))
            newW.append(np.tile(np.eye(B.shape[1])[0], (len(f), 1)))
            base += len(f)
            out = wc[list(f)].mean(0) - c
            for j in range(1, len(f) - 1):
                n = np.cross(wc[f[j]] - wc[f[0]], wc[f[j + 1]] - wc[f[0]])
                newT.append(np.array([[ids[0], ids[j], ids[j + 1]] if n @ out > 0 else [ids[0], ids[j + 1], ids[j]]]))
    Tm = np.concatenate(newT)
    return dict(P=np.concatenate(newP), uv=np.concatenate(newUV), B=np.concatenate(newB), WT=np.concatenate(newW), T=Tm,
                mat=["marine_standard"] * len(Tm), reg=["arms"] * len(Tm))


def marine_f(src, head, F=None):
    """B: Halo 2's level 1 body / legs / helmet / packs (their skin blended from the nearest level 4 vertex of the same region), level 4's head,
    level 4's hands as mitts; gripped, bent onto the cyborg."""
    F = F or female_levels(src)
    raw4 = female_level(F, head, 3)
    L4 = gripped(F, raw4)
    L1 = gripped(F, female_level(F, head, 0))
    body = only(L1, {"head", "arms"}, keep=False)
    l4v = {}
    for t, r in zip(L4["T"], L4["reg"]):
        for v in t:
            l4v.setdefault(r, set()).add(int(v))
    B, WT = body["B"].copy(), body["WT"].copy()
    seen = set()
    for t, r in zip(body["T"], body["reg"]):
        for v in t:
            if v in seen or r not in l4v or r == "helmet":
                continue
            seen.add(v)
            cand = np.array(sorted(l4v[r]))
            k = cand[np.argmin(((L4["P"][cand] - body["P"][v]) ** 2).sum(1))]
            B[v], WT[v] = L4["B"][k], L4["WT"][k]
    body["B"], body["WT"] = B, WT
    lvl = merge([body, only(L4, {"head"}), mitts(F, L4, raw4["B"], raw4["WT"])])
    bent = lbs(lvl["P"], lvl["B"], lvl["WT"], F["bend"])
    n0, n1, w = two(F["h1map"][lvl["B"]], lvl["WT"])
    mask = np.zeros(len(lvl["P"]), np.uint8)
    for t, r in zip(lvl["T"], lvl["reg"]):
        if r in FEMALE_TINTED:
            mask[t] = 255
    tex = {}
    mp = src.h2()
    parts = []
    mats = lvl["mat"]
    for key in sorted(set(mats)):
        sel = np.array([m == key for m in mats])
        if key not in tex:
            shader = next(s for s in F["rm"]["materials"] if s.split("\\")[-1] == key)
            bm = mp.shader_bitmaps(shader)
            if len(bm) < 3 or not bm[2]:
                raise BodyError(f"{shader}: no diffuse")
            tex[key] = mp.bitmap(bm[2])
        T = lvl["T"][sel]
        used = np.unique(T)
        remap = -np.ones(len(lvl["P"]), np.int64)
        remap[used] = np.arange(len(used))
        parts.append((key, dict(positions=bent[used], uvs=lvl["uv"][used], triangles=remap[T], n0=n0[used], n1=n1[used], w=w[used], mask=mask[used])))
    return parts, tex, dict(uniform_scale=round(F["scale"], 4))


def spartan_f(src):
    """The Chief's low geometry reshaped (SPARTAN_V4), its own skin; one map: the cyborg base map untinted + the bot colour copies."""
    import convert_models as cm
    import convert_bsp as cb
    import env_reflect as er
    m = src.h1()
    tag = h1_tag(src, CYBORG)
    n = tag.node
    us, vs = n["base map u scale"] or 1.0, n["base map v scale"] or 1.0
    g = n["regions"][0]["permutations"][0]["low"]
    W = src.W_cyb
    spine = {CYB_NAMES.index(x) for x in ("bip01 pelvis", "bip01 spine", "bip01 spine1")}
    xc = W[0][0, 3]
    V = SPARTAN_V4

    def limb(v, b):
        name = CYB_NAMES[b]
        hand = name.endswith("hand")
        if hand:
            name = name.replace("hand", "forearm")
            b = CYB_NAMES.index(name)
        if name not in V["limbs"]:
            return v
        child = [c for c in range(19) if src.parents[c] == b][0]
        a, e = W[b][:3, 3], W[child][:3, 3]
        L = np.linalg.norm(e - a)
        u = (e - a) / L
        t = (v - a) @ u
        c = a + np.outer(t, u)
        f0, f1, f2 = V["limbs"][name]
        tn = np.clip(t / L, 0, 1)
        f = np.where(tn < 0.5, f0 + (f1 - f0) * tn * 2, f1 + (f2 - f1) * (tn - 0.5) * 2)
        if hand:
            f = np.full(len(v), V["hand"])
        return c + (v - c) * f[:, None]

    def torso(v):
        k = np.array(V["torso"])
        out = v.copy()
        out[:, 1] = v[:, 1] * np.interp(v[:, 2], k[:, 0], k[:, 1])
        out[:, 0] = xc + (v[:, 0] - xc) * np.interp(v[:, 2], k[:, 0], k[:, 2])
        ch = V["chest"]
        front = np.clip((v[:, 0] - xc) / 0.03, 0, 1)
        dz = v[:, 2] - ch["z"]
        gz = np.clip(1 - np.where(dz > 0, dz / ch["z_up"], -dz / ch["z_dn"]), 0, 1)
        gy = np.clip((ch["y_flat"] + ch["y_fall"] - np.abs(v[:, 1])) / ch["y_fall"], 0, 1)
        uz = np.exp(-((v[:, 2] - ch["under_z"]) / ch["under_zs"]) ** 2)
        out[:, 0] += front * (ch["amp"] * gz * gy + ch["under"] * uz * np.exp(-(v[:, 1] / 0.05) ** 2))
        return out

    parts, base_map, env = [], None, {}
    for pi, p in enumerate(n["geometries"][g]["parts"]):
        if not p["vertex count"] or not p["triangle count"]:
            continue
        sh = n["shaders"][p["shader index"]]["shader"]
        key = sh.path.split("\\")[-1]
        if key in SPARTAN_DROP:
            continue
        v, tris = cm.read_part(m, p)
        P = v["p"].astype(float)
        n0 = v["n0"].astype(int)
        n1 = np.where(v["n1"].astype(int) >= 19, n0, v["n1"].astype(int))
        w = np.where(n0 == n1, 1.0, v["w"].astype(float) / 32767.0)
        Q = np.zeros_like(P)
        for bones, wt in ((n0, w), (n1, 1 - w)):
            for b in np.unique(bones):
                sel = (bones == b) & (wt > 0)
                if sel.any():
                    Q[sel] += wt[sel, None] * (torso(P[sel]) if b in spine else limb(P[sel], b))
        uv = v["uv"].astype(float) / 32767.0 * [us, vs]
        bm = cb.base_map(sh)[0]
        base_map = base_map or bm
        if bm != base_map:
            raise BodyError("the Chief low's parts name more than one base map")
        # Halo 1's strips are Direct3D clockwise-front (convert_models.strip_to_list keeps that order; convert_models.orient then winds them by the tag's
        # vertex normals). build_body takes the normals from the winding (vertex_normals: (b-a)x(c-a) out), so the triangles turn counter-clockwise
        # here; kept as read, every normal pointed in and Model.part's orient wound the whole body inside out (her playtest, build 513).
        T = np.array(tris).reshape(-1, 3)[:, [0, 2, 1]]
        if key == "visor":   # the Chief's visor reflection, as convert_models gives KILN (env_reflect ENV_SPECS[VISOR]): its soso and cube
            env[key] = er.shader_env_source(sh)
            if env[key] is None:
                raise BodyError("the Chief's visor shader has no readable reflection cube")
        parts.append((key, dict(positions=Q, uvs=uv, triangles=T, n0=n0, n1=n1, w=w, mask=None)))
    return parts, {"armor": h1_bitmap(src, base_map)}, dict(base_map=base_map, env=env)


def pink_bake(img):
    """The grunt's map in GRUNT_PINK_ARGB: the map's own light and dark kept (its luma, normalised to its 98th percentile) between 60 % and 100 % of the pink, alpha untouched.
    A change colour multiply (convert_bitmaps.apply_cc_copy) cannot lighten and leaves the unmasked skin as it was, so the whole map is rebuilt from the pink instead."""
    a = np.asarray(img.convert("RGBA")).astype(np.float64)
    lum = a[..., :3] @ np.array([0.299, 0.587, 0.114])
    ref = max(float(np.percentile(lum, 98)), 1.0)
    k = 0.6 + 0.4 * np.clip(lum / ref, 0.0, 1.0)
    pink = np.array([(GRUNT_PINK_ARGB >> 16) & 255, (GRUNT_PINK_ARGB >> 8) & 255, GRUNT_PINK_ARGB & 255], np.float64)
    out = a.copy()
    out[..., :3] = pink * k[..., None]
    from PIL import Image
    return Image.fromarray(np.rint(out).clip(0, 255).astype(np.uint8), "RGBA")


def grunt(src):
    """The Covenant grunt of a refused callsign (Halo: DCE DEPARTURE): ONLY its super low (far) geometry, base00, bound to the cyborg's 19 node rig by stretch_bend
    (the grunt's 17 nodes are the cyborg's first 17 by name and index, no hands), so every Chief clip drives it and the row needs no LOD logic (the single geometry is
    both LODs). The soles sit at z = 0. The bent body has the Chief's bone lengths; GRUNT_SCALE_PM brings it to the grunt's real height, applied at run time as a
    placement scale about the feet (src/outpost_bodies.h ob_body_scale). One fixed pink bake of its three maps."""
    import convert_models as cm
    import convert_bsp as cb
    t = h1_tag(src, GRUNT)
    n = t.node
    nodes = n["nodes"]
    names = [x["name"] for x in nodes]
    if len(names) != 17 or any(CYB_NAMES.index(x) != i for i, x in enumerate(names)):
        raise BodyError(f"the grunt's skeleton is not the cyborg's first 17 nodes: {names}")
    W_g = h1_worlds([x["default rotation"] for x in nodes], [x["default translation"] for x in nodes], [x["parent node index"] for x in nodes])
    cyb_of = list(range(17))
    bend, s = stretch_bend(W_g, cyb_of, [None] * 17, src.W_cyb, src.parents)
    us, vs = n["base map u scale"] or 1.0, n["base map v scale"] or 1.0
    m = src.h1()
    parts, raw, tex = [], [], {}
    for region in n["regions"]:
        perm = next(p for p in region["permutations"] if p["name"] == GRUNT_PERM)   # both regions (arms and legs, head and back) have it
        g = perm["super low"]
        for p in n["geometries"][g]["parts"]:
            if not p["vertex count"] or not p["triangle count"]:
                continue
            sh = n["shaders"][p["shader index"]]["shader"]
            key = sh.path.split("\\")[-1]
            v, tris = cm.read_part(m, p)
            P = v["p"].astype(float)
            n0 = v["n0"].astype(int)
            n1 = np.where(v["n1"].astype(int) >= 17, n0, v["n1"].astype(int))
            w = np.where(n0 == n1, 1.0, v["w"].astype(float) / 32767.0)
            if n0.max() > 16:
                raise BodyError("a grunt vertex rides a node past the 17th")
            Q = lbs(P, np.stack([n0, n1], 1), np.stack([w, 1 - w], 1), bend)
            T = np.array(tris).reshape(-1, 3)[:, [0, 2, 1]]   # counter-clockwise, as spartan_f (else wound inside out)
            if key not in tex:
                tex[key] = pink_bake(h1_bitmap(src, cb.base_map(sh)[0]))
            raw.append(P)
            parts.append((key, dict(positions=Q, uvs=v["uv"].astype(float) / 32767.0 * [us, vs], triangles=T, n0=n0, n1=n1, w=w, mask=None)))
    if not parts:
        raise BodyError("the grunt has no super low geometry")
    allq = np.concatenate([p["positions"] for _, p in parts])
    sole = float(allq[:, 2].min())
    for _, p in parts:
        p["positions"][:, 2] -= sole   # the soles at z = 0, so a scale about the feet keeps them on the ground
    bent_h = float(allq[:, 2].max()) - sole
    rawz = np.concatenate(raw)[:, 2]
    real_h = float(rawz.max() - rawz.min())
    k = real_h / bent_h
    return parts, tex, dict(uniform_scale=round(s, 4), scale=round(k, 4), scale_pm=int(round(k * 1000)), sole_shift=round(sole, 4))


def spartan_copies(src, base_map, img):
    """The bot colour copies of the untinted cyborg map: convert_bitmaps.apply_tint with the bots' colours (companions rows 45..47, recruits 30..44)."""
    import convert_bitmaps as cbm
    tint = cbm.tint_table(src.h1()).get(base_map)
    if tint is None:
        raise BodyError("the cyborg base map has no change colour mask")
    return {row: cbm.apply_tint(src.h1(), img.convert("RGBA"), (tint[0], col)) for row, col in cbm.bot_copy_colours()}


# ------------------------------------------------------------------------------------------------ rows
def small(img):
    from PIL import Image
    w, h = img.size
    k = MAP_SIDE / max(w, h)
    return img if k >= 1 else img.resize((max(1, round(w * k)), max(1, round(h * k))), Image.LANCZOS)


# The marine bodies' far geometry (#683): a cut of the body's own near mesh at bake time
# (far_cut.py, numpy only), about 400 vertices drawn; it keeps the near mesh's openings and
# opens no new hole.
# Drawn past the marine's near floor, as the campaign marines (model_tier.h model_tier_far).
FAR_BODY_CUTS = {
    "marine_m": {"ratio": 0.55, "maxerr": 1.0, "uv_tol": 1.0, "collapse_area_tol": 1.0,
                 "piece_floor": 0.0},
    "marine_f": {"ratio": 0.4, "maxerr": 1.0, "uv_tol": 1.0, "collapse_area_tol": 1.0,
                 "piece_floor": 0.0},
}
# the marine's super low cutoff (OpenCE models.c:1059-1063), when the tag gives none
FAR_FLOOR_PIXELS = 30.0


def far_cut_parts(parts, normals, spec):
    """The far cut of a body's near parts -> [(key, part dict)] with each part's near rows kept
    (position, UV, normal, skin), and far_cut's report."""
    import far_cut
    cut_in = []
    for (_key, p), nrm in zip(parts, normals):
        w = np.asarray(p["w"], np.float64)
        two_nodes = (np.asarray(p["n1"]) != np.asarray(p["n0"])) & (w < 1.0)
        cut_in.append(dict(positions=p["positions"], uvs=p["uvs"], normals=nrm,
                           triangles=p["triangles"], bones=p["n0"], blended=two_nodes))
    result, report = far_cut.cut(cut_in, spec)
    out = []
    for (key, p), nrm, (rows, tris) in zip(parts, normals, result):
        far = {name: np.asarray(p[name])[rows] for name in ("positions", "uvs", "n0", "n1", "w")}
        far["mask"] = None if p["mask"] is None else np.asarray(p["mask"])[rows]
        far["normals"] = nrm[rows]
        far["triangles"] = tris
        out.append((key, far))
    return out, report


def far_checksum(far):
    """sha1 over every far part's positions (float32) and triangles (uint32): the cut's pin."""
    import hashlib
    h = hashlib.sha1()
    for _key, fp in far:
        h.update(np.asarray(fp["positions"], "<f4").tobytes())
        h.update(np.asarray(fp["triangles"], "<u4").tobytes())
    return h.hexdigest()


def far_floor_head(src):
    """(far_pixels, radius) of the marine's near floor (convert_models.floor_head's numbers)."""
    import convert_models as cm
    tag = h1_tag(src, MARINE)
    slot = cm.SLOT_NAMES[len(cm.SLOT_NAMES) - 1 - cm.FLOOR_SLOT]
    far_pixels = float(tag.node[f"{slot} detail cutoff"] or 0.0) or FAR_FLOOR_PIXELS
    radius = next(float(t.node["bounding radius"]) for t in src.h1().tags
                  if t.cls == "bipd" and t.node["model"] and t.node["model"].tag.index == tag.index)
    return far_pixels, radius


def build_body(src, body, F=None):
    """-> one build_gallery item: (entry, map, model tag, DCMD blob, stats, maps, upgrades)."""
    import convert_models as cm
    import convert_bitmaps as cbm
    import env_reflect as er
    import h2_chief as hc
    label, kind, head = BODIES[body]
    if kind == "mark_vi_f":   # the female player's Mark VI (outpost_mark_vi_f.py): the Halo 2 armour reshaped, its own shaders and visor
        import outpost_mark_vi_f
        return outpost_mark_vi_f.build_item(src, body)
    copies = {}
    if kind == "marine_m":
        parts, tex, info = marine_m(src, head)
    elif kind == "marine_f":
        parts, tex, info = marine_f(src, head, F)
    elif kind == "grunt":
        parts, tex, info = grunt(src)
        if info["scale_pm"] != GRUNT_SCALE_PM:
            print(f"  outpost body GRUNT: measured scale {info['scale_pm']} per mille, GRUNT_SCALE_PM / OB_GRUNT_SCALE_PM say {GRUNT_SCALE_PM}: update both")
    else:
        parts, tex, info = spartan_f(src)
        copies = spartan_copies(src, info["base_map"], tex["armor"])
    all_uv = np.concatenate([p["uvs"] for _, p in parts])
    us = max(1.0, float(np.ceil(np.abs(all_uv[:, 0]).max())))
    vs = max(1.0, float(np.ceil(np.abs(all_uv[:, 1]).max())))
    model = hc.Model(cm, er, src.node_bytes, 19, us, vs)
    ids, maps, flags = {}, {}, []
    for key, img in tex.items():
        if img is None:
            continue
        ids[key] = 0x7D3000 + len(ids)
        maps[ids[key]] = (ids[key],) + hc.encode_vq_small(cbm, small(img)) + (None,)
    env = info.pop("env", {})   # (soso, cube tag) per shader key: tags, not row stats
    for key, (soso, cube) in env.items():   # the reflection's sphere map, baked as convert_bitmaps bakes the game's (raw 565, SPHERE_SIDE)
        ids["sphere " + key] = 0x7D3000 + len(ids)
        maps[ids["sphere " + key]] = (ids["sphere " + key],) + hc.encode_raw(cbm, er.sphere_for_tag(src.h1(), cube)) + (None,)
    tess = []
    near_shader, near_normals = [], []
    for key, p in parts:
        tid = ids.get(key, ids.get("armor"))
        sh = next((i for i, s in enumerate(model.shaders) if s[0] == tid and flags[i][0] == key), None)
        if sh is None:
            rec = None
            if key in env:   # KILN's record (convert_models: er.env_entry of the visor's soso), the sphere map the row's own
                rec = list(er.env_entry(env[key][0], env[key][1], er.ENV_SPECS[er.VISOR]))
                rec[0] = ids["sphere " + key]
            sh = model.shader(tid, None, tuple(rec) if rec else None)
            fl = 0
            if p["mask"] is not None and p["mask"].any():
                fl = SHADER_CC
            if kind == "spartan_f" and key == "armor":
                fl = SHADER_CC_MAP
            flags.append((key, fl))
        nrm = vertex_normals(p["positions"], p["triangles"])
        near_shader.append(sh)
        near_normals.append(nrm)
        v = hc.vout(cm, p["positions"], nrm, p["uvs"], p["n0"].astype(np.uint8), p["n1"].astype(np.uint8),
                    np.clip(np.rint(p["w"] * 32767), 0, 32767).astype(np.uint16), us, vs)
        if p["mask"] is not None:
            v["pad"] = p["mask"]
        if key in env:   # the reflection mask in the pad byte, and the 4x / 16x alternatives (convert_models emit_part / tessellate)
            def mask_fn(v2, t2, soso=env[key][0]):
                return er.part_vertex_mask(src.h1(), soso, v2, [int(i) for i in np.asarray(t2).reshape(-1)], us, vs)
            v["pad"] = mask_fn(v, p["triangles"])
            tess.append((model.part(sh, v, p["triangles"]), mask_fn))
        else:
            model.part(sh, v, p["triangles"])
    geometry_parts = len(model.parts)
    for (index, v, tris), mask_fn in tess:
        if er.ENV_SPECS[er.VISOR].tess:
            model.tessellate(index, v, np.asarray(tris), mask_fn)
    far_stats = None
    if kind in FAR_BODY_CUTS:
        far, report = far_cut_parts(parts, near_normals, FAR_BODY_CUTS[kind])
        first = len(model.parts)
        for (_key, fp), sh in zip(far, near_shader):
            if not len(fp["triangles"]):
                continue
            w = np.clip(np.rint(fp["w"] * 32767), 0, 32767).astype(np.uint16)
            v = hc.vout(cm, fp["positions"], fp["normals"], fp["uvs"], fp["n0"].astype(np.uint8),
                        fp["n1"].astype(np.uint8), w, us, vs)
            if fp["mask"] is not None:
                v["pad"] = fp["mask"]
            model.part(sh, v, fp["triangles"])
        geoms = [(0, geometry_parts), (first, len(model.parts) - first)]
        blob = bytearray(model.blob(geoms, tiers=[(-1,)], lods=(0, 1), markers=src.markers,
                                    tier_head=far_floor_head(src)))
        far_stats = dict(triangles=sum(len(fp["triangles"]) for _, fp in far),
                         vertices=sum(len(fp["positions"]) for _, fp in far), cut=report,
                         sha1=far_checksum(far))
    else:
        blob = bytearray(model.blob(geometry_parts, markers=src.markers))
    sh_off = struct.unpack_from("<9I", blob, 36)[4]
    for i, (_key, fl) in enumerate(flags):
        struct.pack_into("<I", blob, sh_off + i * 16 + 12, fl)
    stats = dict(triangles=sum(len(p["triangles"]) for _, p in parts), vertices=sum(len(p["positions"]) for _, p in parts),
                 row_flags=4 | ROW_BODY, anims=[], name=label, id_base=ID_BASE + body * ID_STRIDE, body=body, info=info)
    if far_stats:
        stats["far"] = far_stats
    if copies:
        stats["copies"] = {(ids["armor"], row): (ids["armor"],) + hc.encode_vq_small(cbm, small(img)) + (None,) for row, img in copies.items()}
    entry = dict(index=CATALOG_BODY | body, tab="HEROES", sub=0, label=label, tag=f"outpost\\bodies\\{kind}_{body}", alt=None, maps=0, h2=True, hidden=True)
    return (entry, "a10", MODEL_SRC + body, bytes(blob), stats, maps, {})


def build_items(assets: Path | None = None, bodies=None):
    """Every body row that its sources allow (the female marine needs her Halo 2 maps: missing, those three rows are left out with a note)."""
    src = Sources(assets)
    items, F = [], None
    for body in bodies if bodies is not None else range(len(BODIES)):
        if BODIES[body][1] == "marine_f":
            try:
                F = F or female_levels(src)
            except SystemExit as e:
                print(f"  outpost body {BODIES[body][0]}: skipped ({e})")
                continue
        if BODIES[body][1] == "mark_vi_f":   # needs her Halo 2 disc maps like the female marine
            try:
                items.append(build_body(src, body))
            except SystemExit as e:
                print(f"  outpost body {BODIES[body][0]}: skipped ({e})")
            continue
        items.append(build_body(src, body, F))
    return items


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    assets = Path(argv[argv.index("--assets") + 1]) if "--assets" in argv else None
    for entry, _map, _tag, blob, stats, maps, _ in build_items(assets):
        mb = sum(len(e[8]) for e in maps.values()) + sum(len(e[8]) for e in stats.get("copies", {}).values())
        print(f"{entry['label']:<20} {stats['triangles']:5d} tris {stats['vertices']:5d} verts  model {len(blob) / 1024:6.1f} KB  maps {mb / 1024:6.1f} KB"
              f"  ({len(maps)} + {len(stats.get('copies', {}))} copies)")
        if "scale_pm" in stats["info"]:
            print(f"{'':<20} real size scale {stats['info']['scale']} = {stats['info']['scale_pm']} per mille (src/outpost_bodies.h OB_GRUNT_SCALE_PM), uniform {stats['info']['uniform_scale']}, sole shift {stats['info']['sole_shift']}")


if __name__ == "__main__":
    main()
