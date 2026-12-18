#!/usr/bin/env python3
"""The Halo 2 Master Chief for DREAMCAST MAGIC (easter egg, 2026-10-22): the last, hidden row of the viewer's list.

  python tools/assets/h2_chief.py [--report]      # read only: what the entry and its hidden rows would hold (sizes, triangles, maps)

Built by build_gallery.py (source 'h2'); this module returns its items. Needs the maintainer's own Halo 2 disc: single_player_shared.map (the Chief's tags)
AND mainmenu.map (his raw geometry and maps live there) in export/h2/maps (h2map.require_maps names the exact extract commands when one is missing).

OpenCE has no Halo 2: this is an asset source for a , like the H2 Cortana, never gameplay. Departures, all hers or by:
  - Model: objects\\characters\\masterchief\\masterchief, its top level whole (3086 triangles, 2719 vertices; no machine decimation) minus the 44 emblem
    triangles (material 3: they address the player emblem atlas, maintainers asked for the pad without the ring), on his OWN skeleton (the 33 H2 nodes).
    DCMD vertices carry two bones: the body section's third weights (at most 26/255) are dropped and the pair renormalised.
  - Two geometries (2026-10-23, the viewer's MORE > DETAIL, DCMD tier table): HIGH the top level above, MEDIUM Halo 2's level 4 (2124 triangles) with the SMG's level 2
    (494); the viewer starts on MEDIUM (her 15 fps report). The lower levels stay hidden rows below.
  - Guns: the Halo 2 SMG (objects\\weapons\\rifle\\smg\\smg, top level 690 / 767), one mesh rigid on l_hand and one on r_hand, at the grip she posed.
  - Poses: no animation. Three ONE-FRAME clips of the entry's own graph: ICONIC (the Halo 2 key art, posed on hardware in Blender and read back), POSTER,
    AIM (h2_chief_poses.json: each node's posed world frame). The viewer's ANIMATION list shows them; the row flag START_FIRST opens ICONIC.
  - Shadows: the approved custom humanoid shell retargeted to these H2 bones, through the existing silhouette/cost gate;
    packed separately for CALIBUR / WORLD SERIES, never substituted for the visible body.
    POSTER and AIM re-posed on hardware in Blender and read back (2026-10-24).
  - Hands (her review 2026-10-24, h2_chief_hands.py): the fingers are baked into the AIM grip at CURL 0.75 and every finger bone folds into its hand, on
    every geometry (Halo 2's one ring chain carries the middle, ring and pinky fingers and tore the pinky when posed). The poses' finger frames no longer move
    any vertex: all three poses show the same grip.
  - Maps: his 512 px diffuse (DXT3; stored raw 565 since 2026-10-23, CHIEF_DIFFUSE_RAW) with the colour-change mask baked to the H2 olive, metal_dirty detail, the armour and visor cube maps baked to the
    port's sphere maps, and the bump map decoded from its P8 palette by structure (h2map.p8_bump_normals) as PVR S/R texels (row flag BUMP).
  - Look, tuned by eye with her (the cache keeps the shader numbers but not their names; tex_bump_env pixel constants read as: env weight 0.8 facing /
    0.3 grazing tinted (0.8, 0.76, 0.53) / (0.85, 0.84, 0.78) for the armour; (1, 0.91, 0.73) / (1, 0.84, 0.54) at 0.9 / 1.0 for the visor):
    armour env weight scaled to her matte setting and gated off the dark undersuit texels, visor amber with the reflection as glints.
  - Hidden rows (HIDDEN flag, catalog 0xFFFF: never listed or loaded; on the disc for later mods, referenced by nothing): his lower levels L1-L4,
    the first-person arms and body, the SMG's lower levels. They carry no maps of their own (their shaders name the visible row's map ids) except
    the first-person arms, whose atlas is their own (fp_arms 256, VQ).
"""
from __future__ import annotations

import json
import struct
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import h2map  # noqa: E402
import h2_chief_hands as hands  # noqa: E402

B = chr(92)
NEEDED = ("single_player_shared.map", "mainmenu.map")
CHIEF = "objects\\characters\\masterchief\\masterchief"
SMG = "objects\\weapons\\rifle\\smg\\smg"
FP_ARMS = "objects\\characters\\masterchief\\fp\\fp"
FP_BODY = "objects\\characters\\masterchief\\fp_body\\fp_body"
BMP = "objects\\characters\\masterchief\\bitmaps\\"
DIFFUSE, CC_MASK, BUMP = BMP + "masterchief", BMP + "masterchief_cc", BMP + "masterchief_bump"
DETAIL = "objects\\bitmaps\\detail_maps\\metal_dirty"
ARMOR_CUBE, VISOR_CUBE = "objects\\bitmaps\\reflection_maps\\masterchief_armor", "objects\\bitmaps\\reflection_maps\\mirror_surface"
FP_ARMS_DIFFUSE = "objects\\characters\\masterchief\\fp\\bitmaps\\fp_arms"
SMG_DIFFUSE, SMG_BUMP, SMG_CUBE = "objects\\weapons\\rifle\\smg\\bitmaps\\smg", "objects\\weapons\\rifle\\smg\\bitmaps\\smg_bump", "objects\\bitmaps\\reflection_maps\\monochrome_gunmetal"
POSES_FILE = HERE / "h2_chief_poses.json"
CUTS_FILE = HERE / "h2_chief_cuts.json"   # her Blender geometry: the Balanced cut and the low tier's visor backing (2026-10-24)
GRIP_POSE = "AIM"                         # the pose whose finger angles are baked into the hands
MODEL_TAG = "characters\\masterchief_h2\\masterchief_h2"     # the visible row (src/gallery.h, the hidden last catalog row)
EMBLEM_MATERIAL = 3
TOP = 5                                                       # permutation section slot of the best level (L5 = L6)
# The viewer's DETAIL row (MORE > DETAIL: MEDIUM / HIGH, this model only; src/gallery.h GALLERY_DETAIL_*): the visible row holds TWO geometries of the same
# skeleton, maps and poses. HIGH = his top level whole; MEDIUM = Halo 2's own level 4 (2124 of 3042 triangles, 70 %; the nearest the cache offers to two
# thirds: the next lower level is 732) with the SMG's level 2 (494 of 690), the default (the maintainer's 15 fps report, 2026-10-23). The DCMD tier table (model_tier.h,
# words 3: Balanced, Fidelity, Xtreme) names them: the viewer draws Fidelity for MEDIUM and Xtreme for HIGH.
MEDIUM_CHIEF = 3        # index in model_levels()["levels"] of the Chief's level 4 (distinct slots: L1..L4, then the top)
MEDIUM_SMG = 1          # the SMG's level 2 (levels: L1 86, L2 494, top 690)
# His 512 px diffuse as raw 565 (with its mip chain, 683 KB) instead of VQ (87 KB): hardware report "the texture looks low resolution". The map itself is 512 px
# (the Halo 2 cache's own size), so the loss is the VQ's 2x2 codebook (256 codes shared by every mip). The SMG map stays VQ and the bump texels keep their
# size: Chief 683 + SMG 23 + detail and two sphere maps 126 + bump 160 = 994 KB, under build_gallery.RAW_BUDGET_DEFAULT (1100 KB) and the viewer's ~1.24 MB pool (lead's numbers, 2026-10-22: raw Chief AND
# raw SMG made 1141 KB without the bump, 1301 KB with it, which did not fit). Set False to go back to the 87 KB VQ map.
# 2026-10-25: back to VQ ("Chief 2 is a slideshow" in the viewer; the 683 KB raw map crowds the viewer's ~1.24 MB pool). Raw 565 had been her fix for "looks low resolution".
CHIEF_DIFFUSE_RAW = False
OLIVE = np.array([0.36, 0.40, 0.20], np.float32)              # the H2 Chief's primary colour (the shipped olive)
SECONDARY = np.array([0.55, 0.45, 0.15], np.float32)
DETAIL_SCALE = 9.0                                            # masterchief shader vertex constant 0 (9, 9): read as the detail uv scale (inferred)
CLIP_NAMES = ("ICONIC", "POSTER", "AIM")


class H2ChiefError(ValueError):
    pass


# ------------------------------------------------------------------------------------------------ the source
def open_maps() -> h2map.H2Map:
    found = h2map.require_maps(*NEEDED)
    return h2map.H2Map(found["single_player_shared.map"])


def model_levels(mp: h2map.H2Map, tag: str) -> dict:
    """render_model -> dict(nodes, levels): levels[i] = the meshes of permutation slot i of every region, merged (positions, uvs, normals, bones (n, 3),
    weights (n, 3), triangles, materials). Distinct slots only (H2 repeats the last section for L5 / L6)."""
    rm = mp.render_model(tag)
    slots = []
    for slot in range(6):
        secs = tuple(r["permutations"][0]["sections"][slot] for r in rm["regions"])
        if secs not in [s for s, _ in slots]:
            slots.append((secs, slot))
    levels = []
    for secs, slot in slots:
        parts = [rm["sections"][i] for i in secs if i >= 0]
        base, tris = 0, []
        for s in parts:
            tris.append(s["triangles"] + base)
            base += len(s["positions"])
        levels.append(dict(slot=slot, positions=np.concatenate([s["positions"] for s in parts]), uvs=np.concatenate([s["uvs"] for s in parts]),
                           normals=np.concatenate([s["normals"] for s in parts]), bones=np.concatenate([s["bones"] for s in parts]),
                           weights=np.concatenate([s["weights"] for s in parts]), triangles=np.concatenate(tris),
                           materials=np.concatenate([s["materials"] for s in parts])))
    return dict(nodes=rm["nodes"], shaders=rm["materials"], levels=levels)


# ------------------------------------------------------------------------------------------------ the skeleton
def quat_matrix(q) -> np.ndarray:
    """(x, y, z, w) -> the standard 3x3 rotation."""
    x, y, z, w = (float(c) for c in q)
    n = x * x + y * y + z * z + w * w
    s = 2.0 / n if n > 1e-12 else 0.0
    return np.array([[1 - s * (y * y + z * z), s * (x * y - w * z), s * (x * z + w * y)],
                     [s * (x * y + w * z), 1 - s * (x * x + z * z), s * (y * z - w * x)],
                     [s * (x * z - w * y), s * (y * z + w * x), 1 - s * (x * x + y * y)]])


def matrix_quat(R: np.ndarray) -> np.ndarray:
    """3x3 rotation -> the standard quaternion (x, y, z, w), w >= 0."""
    w = np.sqrt(max(0.0, 1.0 + np.trace(R))) / 2.0
    if w > 1e-4:
        q = np.array([(R[2, 1] - R[1, 2]) / (4 * w), (R[0, 2] - R[2, 0]) / (4 * w), (R[1, 0] - R[0, 1]) / (4 * w), w])
    else:
        i = int(np.argmax(np.diag(R)))
        j, k = (i + 1) % 3, (i + 2) % 3
        x = np.sqrt(max(0.0, 1.0 + R[i, i] - R[j, j] - R[k, k])) / 2.0
        q = np.zeros(4)
        q[i] = x
        q[3] = (R[k, j] - R[j, k]) / (4 * x)
        q[j] = (R[j, i] + R[i, j]) / (4 * x)
        q[k] = (R[k, i] + R[i, k]) / (4 * x)
    q = q / np.linalg.norm(q)
    return q if q[3] >= 0 else -q


def stored(q) -> tuple:
    """A standard (x, y, z, w) rotation as the DCMD node / DCN2 clip stores it: the conjugate (src/anim.c anim_mat_from builds R(conjugate))."""
    return (-float(q[0]), -float(q[1]), -float(q[2]), float(q[3]))


def bind_worlds(nodes) -> np.ndarray:
    """H2 nodes (parent first; plain quaternions, h2_cortana.bind_worlds) -> (N, 4, 4) bind world matrices."""
    out = []
    for nd in nodes:
        m = np.eye(4)
        m[:3, :3] = quat_matrix(nd["rotation"])
        m[:3, 3] = nd["translation"]
        out.append(m if nd["parent"] < 0 else out[nd["parent"]] @ m)
    return np.array(out)


def node_rows(nodes) -> bytes:
    """The DCMD node table (convert_models layout, 44 B: parent, first child, next sibling, 0, local translation, local rotation as stored, distance)."""
    n = len(nodes)
    parents = [nd["parent"] for nd in nodes]
    if any(p >= i for i, p in enumerate(parents)):
        raise H2ChiefError("node table is not parent first")
    first_child, next_sibling = [-1] * n, [-1] * n
    for k in range(n - 1, -1, -1):
        p = parents[k]
        if p >= 0:
            next_sibling[k], first_child[p] = first_child[p], k
    out = bytearray()
    for k, nd in enumerate(nodes):
        t = [float(c) for c in nd["translation"]]
        out += struct.pack("<hhhh3f4ff4x", parents[k], first_child[k], next_sibling[k], 0, *t, *stored(nd["rotation"]), float(np.linalg.norm(t)))
    return bytes(out)


def two_bones(bones: np.ndarray, weights: np.ndarray):
    """(n, 3) bones / weights -> n0, n1, w (n0's share, 0..32767): the two largest, renormalised (DCMD vertices carry two bones)."""
    order = np.argsort(-weights, axis=1, kind="stable")[:, :2]
    r = np.arange(len(bones))[:, None]
    b, w = bones[r, order], weights[r, order]
    total = w.sum(1)
    share = np.where(total > 0, w[:, 0] / np.where(total > 0, total, 1.0), 1.0)
    n1 = np.where(w[:, 1] > 0, b[:, 1], b[:, 0])
    return b[:, 0].astype(np.uint8), n1.astype(np.uint8), np.clip(np.rint(share * 32767), 0, 32767).astype(np.uint16), float(weights[r[:, 0], np.argsort(-weights, axis=1)[:, 2]].max())


# ------------------------------------------------------------------------------------------------ geometry
def vout(cm, pos, nrm, uv, n0, n1, w, us, vs, pad=0):
    """convert_models.VOUT rows: H2 uvs already run down the image (no flip), scaled by the model's uv scale."""
    v = np.zeros(len(pos), cm.VOUT)
    v["p"] = pos
    length = np.linalg.norm(nrm, axis=1, keepdims=True)
    v["n"] = np.clip(np.rint(nrm / np.where(length > 0, length, 1.0) * 127), -127, 127).astype(np.int8)
    v["uv"] = np.clip(np.rint(np.stack([uv[:, 0] / us, uv[:, 1] / vs], -1) * 32767), -32768, 32767).astype(np.int16)
    v["n0"], v["n1"], v["w"], v["pad"] = n0, n1, w, pad
    return v


def subset(level: dict, keep_tri: np.ndarray):
    """The vertices / triangles of a level that keep_tri selects, indices remapped."""
    tris = level["triangles"][keep_tri]
    used = np.unique(tris)
    remap = -np.ones(len(level["positions"]), np.int64)
    remap[used] = np.arange(len(used))
    return used, remap[tris]


class Model:
    """Collects parts (one per shader) and writes the DCMD (convert_models layout, version 2: + the detail and env tables)."""

    def __init__(self, cm, er, nodes_bytes: bytes, node_count: int, us: float, vs: float):
        self.cm, self.er = cm, er
        self.nodes, self.node_count, self.us, self.vs = nodes_bytes, node_count, us, vs
        self.shaders, self.details, self.envs = [], [], []
        self.parts, self.V, self.I = [], [], []
        self.alt_of = {}
        self.vcount = self.icount = 0

    def shader(self, base_id: int, detail=None, env=None) -> int:
        self.shaders.append((base_id, base_id, 0))   # shader tag id = its base map's id (an entry local id: no Halo shader tag behind it)
        self.details.append(detail or self.cm.DETAIL_EMPTY)
        self.envs.append(env)
        return len(self.shaders) - 1

    def part(self, sh: int, v, tris, record=True):
        tris, _weak = self.cm.orient(v, [int(i) for i in tris.reshape(-1)], True)
        v, tris = self.cm.bone_sorted(v, tris)
        index = len(self.parts)
        self.parts.append((sh, 0, self.vcount, len(v), self.icount, len(tris), tuple(float(c) for c in v["p"].mean(axis=0))))
        self.V.append(v)
        self.I.append(np.array(tris, np.uint16))
        self.vcount += len(v)
        self.icount += len(tris)
        return index, v, tris

    def tessellate(self, part_index: int, v, tris, mask_fn):
        """The visor's 4x alternative (env_reflect.subdivide; the 16x is no longer baked, F-VISOR-4X-CAP), after every geometry part, linked from bytes 32..35 of the part record."""
        sh = self.parts[part_index][0]
        alts = []
        for level in self.er.TESS_LEVELS:
            v2, t2 = self.er.subdivide(v, tris, level)
            v2, t2 = self.cm.bone_sorted(v2, t2)
            v2 = v2.copy()
            v2["pad"] = mask_fn(v2, t2)
            self.parts.append((sh, 0, self.vcount, len(v2), self.icount, len(t2), self.parts[part_index][6]))
            self.V.append(v2)
            self.I.append(np.array(t2, np.uint16))
            self.vcount += len(v2)
            self.icount += len(t2)
            alts.append(len(self.parts))
        self.alt_of[part_index] = tuple(alts) + (0,) * (2 - len(alts))   # the 16x slot stays 0 (env_reflect.TESS_LEVELS, F-VISOR-4X-CAP)

    def blob(self, geometry_parts, tiers=None, lods=(0, 0), markers=(b"", 0), tier_head=None, extra=(-1, -1)) -> bytes:
        """geometry_parts: the part count of the one geometry (an int, parts 0..n-1) or [(first part, count), ...] one per geometry. tiers: None, or one
        (balanced, fidelity, xtreme) geometry index per permutation (the DCMD tier table, model_tier.h, words 3). lods: the permutation's (lod0, lod1);
        markers: (the marker section bytes, count); tier_head: None (no far switch),
        (far_pixels, radius) for a floor head (rows of one word), or
        (far_pixels, radius, (ladder x3)) for a MODEL_TIER_LADDER head.
        extra: (extra far, bot near) geometries, -1 none, in the permutation's last two bytes as index + 1 (level.c PERM_LOD2_BYTE / PERM_BOT_BYTE; 0 none,
        which every other blob's padding already reads as)."""
        cm, er = self.cm, self.er
        geoms = [(0, geometry_parts)] if isinstance(geometry_parts, int) else list(geometry_parts)
        Va, Ia = np.concatenate(self.V), np.concatenate(self.I)
        if len(Va) > 65535 and Ia.max() > 65535:
            raise H2ChiefError("too many vertices for 16 bit indices")
        sec = {
            "nodes": self.nodes,
            "regions": cm.name32("default") + struct.pack("<HH4x", 0, 1),
            "perms": cm.name32("base") + struct.pack("<hhHHIhBB", lods[0], lods[1], 0, 0, 0, 0, extra[0] + 1, extra[1] + 1),   # #chief-wiring
            "markers": markers[0],
            "shaders": b"".join(struct.pack("<IHHII", tag, 0, kind, base, 0) for tag, base, kind in self.shaders),
            "geoms": b"".join(struct.pack("<HH4x", first, count) for first, count in geoms),
            "parts": b"".join(struct.pack("<hHIIII3fHH4x", sh, fl, fv, nv, fi, ni, *c, *self.alt_of.get(k, (0, 0)))
                              for k, (sh, fl, fv, nv, fi, ni, c) in enumerate(self.parts)),
            "vertices": Va.tobytes(),
            "indices": Ia.astype("<u2").tobytes(),
            "detail": b"".join(cm.DETAIL_ENTRY.pack(*e) for e in self.details),
        }
        order = ["nodes", "regions", "perms", "markers", "shaders", "geoms", "parts", "vertices", "indices", "detail"]
        if any(self.envs):
            sec["env"] = b"".join(er.ENV_ENTRY.pack(*(e if e else er.ENV_EMPTY)) for e in self.envs)
            order.append("env")
        # the tier table: far_pixels f32, radius f32 (both 0: no far switch) [+ the ladder, 3 f32],
        # then per permutation one s16 per word
        if tiers:
            if tier_head is None:
                head = struct.pack("<ff", 0.0, 0.0)
            elif len(tier_head) == 2:   # a floor head (convert_models CHARACTER_FLOOR): rows of -1
                head = struct.pack("<ff", *tier_head)
            else:
                head = struct.pack("<5f", tier_head[0], tier_head[1], *tier_head[2])
            sec["tier"] = head + b"".join(struct.pack(f"<{len(row)}h", *row) for row in tiers)
            order.append("tier")
        pos, offs = 96, []
        for k in order:
            pos = (pos + 31) & ~31
            offs.append(pos)
            pos += len(sec[k])
        hdr = b"DCMD" + struct.pack("<8H2I2f9I2I", self.node_count, markers[1], 1, 1, len(self.shaders), len(geoms), len(self.parts), 2, len(Va), len(Ia),
                                    self.us, self.vs, *offs[:9], offs[9], len(self.shaders))
        out = bytearray(hdr)
        for k, o in zip(order, offs):
            out += b"\0" * (o - len(out))
            out += sec[k]
        if "env" in sec:
            out[80:88] = struct.pack("<II", offs[order.index("env")], len(self.shaders))
        if "tier" in sec:   # @88 tier_off, @92 tier_count: low 16 bits permutations, high 16 bits geometries per row (3)
            ladder = tier_head is not None and len(tier_head) == 3
            flags = len(tiers[0]) | (LADDER_FLAG if ladder else 0)
            out[88:96] = struct.pack("<II", offs[order.index("tier")], flags << 16 | len(tiers))
        return bytes(out)


# ------------------------------------------------------------------------------------------------ maps
# entry source ids (build_gallery renumbers them into the entry's own id space); one id per picture
ID_DIFFUSE, ID_DETAIL, ID_ARMOR_SPHERE, ID_VISOR_SPHERE, ID_SMG, ID_BUMP, ID_SMG_BUMP, ID_FP_ARMS = range(0x7E0001, 0x7E0009)
BUMP_SIDE, SMG_BUMP_SIDE = 256, 128
VISOR_AMBER = (0.42, 0.20, 0.02)


def tinted_diffuse(mp: h2map.H2Map, visor_uv_tris=None):
    """His 512 px diffuse with the colour-change mask baked (red = primary olive, green = secondary; black untinted) and, when given, the visor's
    uv triangles painted amber glass (her look: the base of the visor is amber, the reflection rides on it). -> RGB PIL image, the alpha (the armour's
    reflection mask, uint8) apart."""
    from PIL import Image, ImageDraw
    d = np.asarray(mp.bitmap(DIFFUSE).convert("RGBA")).astype(np.float32) / 255.0
    cc = mp.bitmap(CC_MASK).convert("RGB").resize((d.shape[1], d.shape[0]), Image.BILINEAR)
    cc = np.asarray(cc).astype(np.float32) / 255.0
    r, g = cc[..., 0:1], cc[..., 1:2]
    tint = r * OLIVE + g * SECONDARY + (1.0 - np.clip(r + g, 0.0, 1.0))
    rgb = np.clip(d[..., :3] * tint * 1.5, 0.0, 1.0)
    img = Image.fromarray(np.rint(rgb * 255).astype(np.uint8), "RGB")
    if visor_uv_tris is not None:
        draw = ImageDraw.Draw(img)
        w, h = img.size
        col = tuple(int(round(c * 255)) for c in VISOR_AMBER)
        for tri in visor_uv_tris:
            draw.polygon([(float(u) * w, float(v) * h) for u, v in tri], fill=col)
    return img, np.rint(d[..., 3] * 255).astype(np.uint8)


def encode_raw(cbm, img, side=None):
    """Uncompressed twiddled 16 bit (565) with the mip chain: the gallery's raw base map form. -> entry fields (ow, oh, side, height, fmt, flags, mips, data)."""
    img = img.convert("RGBA")
    side = side or cbm.side_for(img.width, img.height, 1024)
    levels = cbm.mip_chain(img, side)
    data = cbm.raw_encode([cbm.pack_pixels(np.asarray(lv), cbm.FMT_565) for lv in levels])
    return (img.width, img.height, side, 0, cbm.FMT_565, cbm.F_TWIDDLE | cbm.F_MIPS, len(levels), data)


def encode_vq(cbm, img):
    e = cbm.encode_hero512(img.convert("RGBA"))
    return (e["ow"], e["oh"], e["side"], 0, e["fmt"], e["flags"], e["mips"], e["blob"])


def encode_vq_small(cbm, img):
    """VQ with its own codebook and the mip chain at the authored side (a hidden row's small map)."""
    img = img.convert("RGBA")
    side = cbm.side_for(img.width, img.height, 1024)
    levels = cbm.mip_chain(img, side)
    blob = cbm.vq_encode([cbm.pack_pixels(np.asarray(lv), cbm.FMT_565) for lv in levels], cbm.FMT_565, None, cbm.VQ_KMEANS_ITERS)
    return (img.width, img.height, side, 0, cbm.FMT_565, cbm.F_TWIDDLE | cbm.F_MIPS | cbm.F_VQ, len(levels), blob)


def encode_bump(normals: np.ndarray, side: int):
    """Unit normals (h, w, 3; x along +u, y along +v as stored) -> PVR S/R bump texels, twiddled, no mips (convert_bitmaps FMT_BUMP)."""
    import convert_bitmaps as cbm
    import pvr_bump
    # #chief-wiring (2026-12-10): no y flip. With it the viewer lit the Halo 2 map upside down: its lighting matched the vertically mirrored map
    # (correlation 0.70..0.79 over four lights), not the map itself (-0.09..0.24). The stored rows go to pvr_bump.encode_vectors as they are.
    n = normals.astype(np.float32).copy()
    texels = pvr_bump.encode_vectors(n, side)
    return (normals.shape[1], normals.shape[0], side, 0, cbm.FMT_BUMP, cbm.F_TWIDDLE, 1, cbm.twiddled_bytes(texels.astype(np.uint16)))


def sphere_map(er, mp: h2map.H2Map, cube_tag: str):
    """An H2 cube map (64 px DXT1 faces, D3D order, mips) baked to the port's 128 px sphere map (env_reflect.bake_sphere) as a PIL image."""
    from PIL import Image
    o = mp.tag_offset("bitm", cube_tag)
    _n, bo = mp.block(o, 0x44)
    w, h = struct.unpack_from("<hh", mp.m, bo + 4)
    flags = struct.unpack_from("<H", mp.m, bo + 0xE)[0]
    locator, = struct.unpack_from("<I", mp.m, bo + 0x1C)
    size, = struct.unpack_from("<I", mp.m, bo + 0x34)
    mips = next((k for k in range(9) if er.face_stride(w, k, "dxt1") * 6 == size), None)
    if mips is None:
        raise H2ChiefError(f"{cube_tag}: {size} bytes is not six DXT1 faces")

    class Raw:
        data = mp.raw(locator, size)
    faces = er.read_cube(Raw, {"type": "cube map", "width": w, "height": h, "format": "dxt1", "mipmap count": mips, "pixel data size": size,
                               "pixel data offset": 0, "flags": flags})
    return Image.fromarray(er.bake_sphere(faces, er.SPHERE_SIDE), "RGB")


# ------------------------------------------------------------------------------------------------ the poses
class Clip:
    """A one-frame base clip for convert_anims.bake_values (its fields: name, frames, loop, next, type, data, rot, pos)."""

    def __init__(self, name, rot, pos):
        self.name, self.frames, self.loop, self.next, self.type, self.data = name, 1, 0, -1, 0, True
        self.rot, self.pos = rot[None], pos[None]


def load_poses(path: Path = POSES_FILE) -> dict:
    data = json.loads(Path(path).read_text(encoding="utf-8"))
    if [p["name"] for p in data["poses"]] != list(CLIP_NAMES):
        raise H2ChiefError(f"{path.name}: poses {[p['name'] for p in data['poses']]}, expected {list(CLIP_NAMES)}")
    return data


def pose_frames(pose: dict) -> np.ndarray:
    """A pose's posed world frames (N, 4, 4), the ground shift applied."""
    out = []
    for f in pose["frames"]:
        m = np.eye(4)
        w, x, y, z = f["rotation"]
        m[:3, :3] = quat_matrix((x, y, z, w))
        m[:3, 3] = np.array(f["translation"]) + np.array(pose["shift"])
        out.append(m)
    return np.array(out)


def clip_of(name: str, frames: np.ndarray, parents) -> Clip:
    """Posed world frames -> each node's local orientation (parent^-1 x node; the root's against the model origin), rotations as the graph stores them."""
    n = len(frames)
    rot, pos = np.zeros((n, 4), np.float32), np.zeros((n, 3), np.float32)
    for k in range(n):
        local = frames[k] if parents[k] < 0 else np.linalg.inv(frames[parents[k]]) @ frames[k]
        rot[k] = stored(matrix_quat(local[:3, :3]))
        pos[k] = local[:3, 3]
    return Clip(name, rot, pos)


def q16(q):
    return np.clip(np.round(np.asarray(q, np.float32) * 32767.0), -32767, 32767).astype("<i2")


def bake_graph(names, parents, clips) -> bytes:
    """One-frame base clips -> a DCN2 graph, byte for byte the layout of convert_anims.bake_values (not imported: it needs the Halo tag schema at
    import): 'DCN2', node count, clip count, 28 slots (-1), parents (padded to 4), 48 B per clip (name, frames 1, loop 0, next -1, type 0, data offset,
    feet 0 0), then per clip the node flags (all 0: a one-frame clip changes nothing, every node takes its default) and the defaults {rot q16 x4, pos f32 x3}."""
    nn = len(names)
    table_off = 64 + ((nn * 2 + 3) & ~3)
    base = table_off + 48 * len(clips)
    table, data = [], bytearray()
    for c in clips:
        while (base + len(data)) % 4:
            data.append(0)
        off = base + len(data)
        data += bytes(-(-nn // 4) * 4)
        for n in range(nn):
            data += q16(c.rot[0, n]).tobytes() + np.asarray(c.pos[0, n], "<f4").tobytes()
        table.append(struct.pack("<32sHHhHIBBxx", c.name.encode("latin-1")[:31], 1, 0, -1, 0, off, 0, 0))
    head = b"DCN2" + struct.pack("<HH", nn, len(clips)) + struct.pack("<28h", *([-1] * 28))
    head += struct.pack("<%dh" % nn, *parents) + b"\0" * (table_off - 64 - nn * 2)
    return head + b"".join(table) + bytes(data)


def rig_row(antr_tag: int, count: int) -> bytes:
    """The DCAR rig row (convert_anims.bake_map, identity: model node i is graph node i)."""
    raw = struct.pack("<4sIHH", b"DCAR", antr_tag, count, 0) + bytes(range(count))
    return raw + b"\0" * (-len(raw) % 4)


def graph_rows(poses: dict, names, parents, antr_tag: int):
    """-> (DCN2 graph blob, DCAR rig blob): the three one-frame clips over the model's own nodes."""
    clips = [clip_of(p["name"], pose_frames(p), parents) for p in poses["poses"]]
    return bake_graph(names, parents, clips), rig_row(antr_tag, len(names))


# ------------------------------------------------------------------------------------------------ the entries
ARMOR_ENV = ((0.8, 0.76, 0.53), 0.30, (0.85, 0.84, 0.78), 0.10)    # tints from the shader's constants, weights her matte setting (facing / grazing)
VISOR_ENV = ((1.0, 0.91, 0.73), 0.12, (1.0, 0.84, 0.54), 0.30)
DARK_GATE = (0.16, 0.42)    # diffuse luminance: below the first no armour reflection (undersuit, rubber), full from the second
ENV_LEVEL_VISOR, ENV_LEVEL_ARMOR = 1, 3
ANTR_PLACEHOLDER = 0x7D0001  # the graph's id in the item; build_gallery gives it the entry's local id
MODEL_IDS = 0x7F0000


def env_row(er, sphere_id, spec, level):
    perp, perp_b, para, para_b = spec
    return (sphere_id, er.ENV_ELIGIBLE, er.ENV_MAPPING_SPHERE_NEG_Z, *perp, perp_b, *para, para_b, 0.0, 0.0, 1.0, level)


def armour_mask(alpha: np.ndarray, rgb_img) -> np.ndarray:
    """The armour's reflection mask (uint8): the diffuse alpha, gated off the dark texels."""
    lum = np.asarray(rgb_img.convert("L")).astype(np.float32) / 255.0
    gate = np.clip((lum - DARK_GATE[0]) / (DARK_GATE[1] - DARK_GATE[0]), 0.0, 1.0)
    return np.rint(alpha.astype(np.float32) * gate).astype(np.uint8)


def build_items(mp: h2map.H2Map | None = None, poses: dict | None = None):
    """-> [build_gallery item]: (entry, map name, model tag, DCMD blob, stats, maps {id: entry fields + (None,)}, upgrades). The first is the visible
    row (catalog index filled in by build_gallery from src/gallery.h); the rest are the HIDDEN rows."""
    import convert_models as cm
    import convert_bsp as cb
    import convert_bitmaps as cbm
    import env_reflect as er
    import build_gallery as bg
    mp = mp or open_maps()
    poses = poses or load_poses()
    chief = model_levels(mp, CHIEF)
    smg = model_levels(mp, SMG)
    nodes = chief["nodes"]
    names = [nd["name"] for nd in nodes]
    if names != poses["nodes"]:
        raise H2ChiefError("the poses name other nodes than the model has")
    parents = [nd["parent"] for nd in nodes]
    W = bind_worlds(nodes)
    A = pose_frames(next(p for p in poses["poses"] if p["name"] == GRIP_POSE))
    top = hands.grip(chief["levels"][-1], names, W, A)
    mid = hands.grip(chief["levels"][MEDIUM_CHIEF], names, W, A)
    keep = top["materials"] != EMBLEM_MATERIAL
    keep_mid = mid["materials"] != EMBLEM_MATERIAL
    # the SMG in each hand, in the bind pose: hand bind x the grip she posed (h2_chief_poses.json) x the SMG's own vertices (the top level, and level 2 for MEDIUM)
    gtop = smg["levels"][-1]
    gmid = smg["levels"][MEDIUM_SMG]
    grips = {}
    for s in ("l", "r"):
        g = poses["grip"][s]
        qw, qx, qy, qz = g["rotation"]
        G = np.eye(4)
        G[:3, :3] = quat_matrix((qx, qy, qz, qw))
        G[:3, 3] = g["translation"]
        grips[s] = W[names.index(s + "_hand")] @ G

    def gun_in_hand(level, s):
        M = grips[s]
        return level["positions"] @ M[:3, :3].T + M[:3, 3], level["normals"] @ M[:3, :3].T
    all_uv = np.concatenate([top["uvs"], gtop["uvs"], mid["uvs"], gmid["uvs"]])
    us = max(1.0, float(np.ceil(np.abs(all_uv[:, 0]).max())))
    vs = max(1.0, float(np.ceil(np.abs(all_uv[:, 1]).max())))
    n0, n1, w16, dropped = two_bones(top["bones"], top["weights"])
    mn0, mn1, mw16, _ = two_bones(mid["bones"], mid["weights"])
    # maps (the visor's amber island is painted from both levels' visor triangles: level 4's outline is not the top level's)
    visor_uvs = np.concatenate([top["uvs"][top["triangles"][top["materials"] == 2]], mid["uvs"][mid["triangles"][mid["materials"] == 2]]])
    diffuse, alpha = tinted_diffuse(mp, visor_uvs)
    red = armour_mask(alpha, diffuse)
    bump_n = h2map.p8_bump_normals(mp.p8_bump_indices(BUMP))
    smg_bump_n = h2map.p8_bump_normals(mp.p8_bump_indices(SMG_BUMP))
    maps = {ID_DIFFUSE: (ID_DIFFUSE,) + (encode_raw(cbm, diffuse) if CHIEF_DIFFUSE_RAW else encode_vq(cbm, diffuse)) + (None,),
            ID_DETAIL: (ID_DETAIL,) + encode_raw(cbm, mp.bitmap(DETAIL)) + (None,),
            ID_ARMOR_SPHERE: (ID_ARMOR_SPHERE,) + encode_raw(cbm, sphere_map(er, mp, ARMOR_CUBE)) + (None,),
            ID_VISOR_SPHERE: (ID_VISOR_SPHERE,) + encode_raw(cbm, sphere_map(er, mp, VISOR_CUBE)) + (None,),
            ID_SMG: (ID_SMG,) + encode_vq_small(cbm, mp.bitmap(SMG_DIFFUSE)) + (None,),
            ID_BUMP: (ID_BUMP,) + encode_bump(bump_n, BUMP_SIDE) + (None,),
            ID_SMG_BUMP: (ID_SMG_BUMP,) + encode_bump(smg_bump_n, SMG_BUMP_SIDE) + (None,)}
    # No raw 16 bit upgrade of the SMG's map (lead 2026-10-22, 40's VRAM numbers: the viewer pool is about 1.24 MB after the 262 KB shadow list and the raw
    # 512 diffuse + raw SMG map (1141 KB of maps) + 160 KB of bump did not fit, the bump maps would be dropped). The Chief's own map is raw since 2026-10-23
    # (CHIEF_DIFFUSE_RAW: the SMG stays VQ, 992 KB in all); the maintainer's own words had been "512 VQ".
    upgrades = {}
    # the model
    model = Model(cm, er, node_rows(nodes), len(nodes), us, vs)
    detail = (ID_DETAIL, DETAIL_SCALE, DETAIL_SCALE, cb.DETAIL_FAR_UNLIMITED, cb.DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY, 0, cm.DETAIL_ELIGIBLE)
    sh_armour = model.shader(ID_DIFFUSE, detail, env_row(er, ID_ARMOR_SPHERE, ARMOR_ENV, ENV_LEVEL_ARMOR))
    sh_visor = model.shader(ID_DIFFUSE, None, env_row(er, ID_VISOR_SPHERE, VISOR_ENV, ENV_LEVEL_VISOR))
    sh_smg = model.shader(ID_SMG)

    def full(v, flat):
        return np.full(len(v), 255, np.uint8)

    def geometry(level, kept, bones, glevel):
        """One geometry's four parts (armour, visor, the two SMGs); -> (first part, count, the visor's part index, vertices, triangles)."""
        b0, b1, bw = bones

        def mesh_part(sh, tri_mask, pad_fn):
            used, tris = subset(level, tri_mask)
            v = vout(cm, level["positions"][used], level["normals"][used], level["uvs"][used], b0[used], b1[used], bw[used], us, vs)
            index, v, flat = model.part(sh, v, tris)
            v = v.copy()
            v["pad"] = pad_fn(v, flat)
            model.V[-1] = v
            return index, v, flat

        def armour_pad(v, flat):
            uv = v["uv"].astype(np.float64) / 32767.0 * np.array([us, vs])
            return er.fit_vertex_mask(red, uv, flat)
        first = len(model.parts)
        mesh_part(sh_armour, kept & (level["materials"] != 2), armour_pad)
        vi, vv, vt = mesh_part(sh_visor, level["materials"] == 2, full)
        for s in ("l", "r"):
            k = names.index(s + "_hand")
            p, nrm = gun_in_hand(glevel, s)
            nn = np.full(len(p), k, np.uint8)
            model.part(sh_smg, vout(cm, p, nrm, glevel["uvs"], nn, nn, np.full(len(p), 32767, np.uint16), us, vs), glevel["triangles"])
        return first, 4, (vi, vv, vt), int(kept.sum()) + 2 * len(glevel["triangles"]), int(len(level["positions"])) + 2 * len(glevel["positions"])
    f_hi, c_hi, vis_hi, tris_hi, verts_hi = geometry(top, keep, (n0, n1, w16), gtop)
    f_md, c_md, vis_md, tris_md, verts_md = geometry(mid, keep_mid, (mn0, mn1, mw16), gmid)
    geoms = [(f_hi, c_hi), (f_md, c_md)]
    model.tessellate(*vis_hi, full)
    model.tessellate(*vis_md, full)
    blob = model.blob(geoms, tiers=[(1, 1, 0)])   # Balanced and Fidelity = MEDIUM (geometry 1), Xtreme = HIGH (geometry 0); the viewer draws Fidelity or Xtreme
    dcn2, dcar = graph_rows(poses, names, parents, ANTR_PLACEHOLDER)
    stats = dict(triangles=tris_hi, vertices=verts_hi, medium_triangles=tris_md, medium_vertices=verts_md,   # the report and the pak's numbers are HIGH's
                 row_flags=bg.ROW_ANIMS | bg.ROW_START_FIRST | bg.ROW_BUMP | bg.ROW_DETAIL, anims=[("rig", dcar), ("graph", dcn2)],
                 bump_of={ID_BUMP: ID_DIFFUSE, ID_SMG_BUMP: ID_SMG}, dropped_third_weight=round(dropped, 4), name=MODEL_TAG)   # bump id -> its base map id
    # The same approved shadow shell as the CE characters, on the H2 node indices.
    # H2 calls CE's "bip01 l upperarm" "l_upperarm"; do not change the model's own skeleton.
    import shadow_proxy
    proxy, proxy_report = shadow_proxy.build_row(MODEL_TAG,
        ["bip01 " + name.replace("_", " ") for name in names], parents, blob)
    if proxy is None:
        raise H2ChiefError(f"H2 Chief shadow proxy failed its silhouette gate: {proxy_report}")
    stats.update(shadow_proxy=proxy, shadow_proxy_report=proxy_report)
    entry = dict(index=None, tab="HEROES", sub=0, label="MASTER CHIEF (HALO 2)", tag=MODEL_TAG, alt=None, maps=0, h2=True)
    items = [(entry, "a10", MODEL_IDS, blob, stats, maps, upgrades)]
    # hidden rows: on the disc for later mods, referenced by nothing; their shaders name the visible row's map ids, they carry no maps
    hidden = [("H2 CHIEF L%d" % (i + 1), MODEL_TAG + "_lod%d" % (i + 1), chief, lvl) for i, lvl in enumerate(chief["levels"][:-1])]
    for label, tag_path, src in (("H2 CHIEF FP ARMS", MODEL_TAG + "_fp_arms", model_levels(mp, FP_ARMS)),
                                 ("H2 CHIEF FP BODY", MODEL_TAG + "_fp_body", model_levels(mp, FP_BODY))):
        hidden.append((label, tag_path, src, src["levels"][-1]))
    for i, lvl in enumerate(smg["levels"][:-1]):
        hidden.append(("H2 SMG L%d" % (i + 1), "weapons\\smg_h2\\smg_h2_lod%d" % (i + 1), smg, lvl))
    for k, (label, tag_path, src, lvl) in enumerate(hidden):
        own = {ID_FP_ARMS: (ID_FP_ARMS,) + encode_vq_small(cbm, mp.bitmap(FP_ARMS_DIFFUSE).convert("RGB")) + (None,)} if label.endswith("FP ARMS") else {}
        items.append(hidden_item(cm, er, bg, label, tag_path, src, lvl, MODEL_IDS + 1 + k, src is smg, own))
    try:
        cyborg = cyborg_blob()
    except (OSError, H2ChiefError) as err:   # no built a10 models.pak: the row is left out (the game keeps the Halo 1 Chief)
        print(f"h2_chief: no alternate body row ({err})")
    else:
        items.append(alt_item(mp, poses, cyborg=cyborg))
    return items


# ------------------------------------------------------------------------------------------------ playing as him (patch A: the geometry; B: the rig and loader)
BACKING_MATERIAL = 4   # the low tier's black visor backing (no Halo 2 material uses 4 on the Chief)
PLAY_TIERS = ("performance", "balanced", "fidelity", "far")


def load_cuts(path: Path = CUTS_FILE) -> dict:
    return json.loads(Path(path).read_text(encoding="utf-8"))


def corner_level(cut: dict, skin_from: dict) -> dict:
    """A Blender cut (positions per vertex, uv and normal per corner) as a model_levels() level: split vertices per distinct (position, uv, normal), the skin of
    the skin_from level's vertex at the same position (the cut keeps Halo's own positions: every one is a top-level vertex, within 1e-6 wu)."""
    P = np.asarray(cut["positions"], float)
    src = np.asarray(skin_from["positions"], float)
    near = np.array([int(np.argmin(((src - p) ** 2).sum(1))) for p in P])
    key, pos, uvs, nrm, idx = {}, [], [], [], []
    for t, tu, tn in zip(cut["triangles"], cut["uvs"], cut["normals"]):
        row = []
        for v, u, n in zip(t, tu, tn):
            k = (v, round(u[0], 5), round(u[1], 5), round(n[0], 2), round(n[1], 2), round(n[2], 2))
            if k not in key:
                key[k] = len(pos)
                pos.append(v)
                uvs.append(u)
                nrm.append(n)
            row.append(key[k])
        idx.append(row)
    pos = np.array(pos)
    return dict(positions=P[pos], uvs=np.array(uvs, float), normals=np.array(nrm, float), bones=np.asarray(skin_from["bones"])[near[pos]],
                weights=np.asarray(skin_from["weights"], float)[near[pos]], triangles=np.array(idx), materials=np.asarray(cut["materials"]))


def low_with_visor(low: dict, top: dict, backing: dict) -> dict:
    """Halo 2's level 3 with its 6 triangle visor replaced by the top level's 66 ('the visor needs to be put on low as well') and the black backing behind
    it ('add some simple geometry behind and make it black'; 27 triangles, BACKING_MATERIAL), skinned like the top level's head."""
    head = [i for i, t in enumerate(top["triangles"]) if top["materials"][i] == 2]
    used = np.unique(np.asarray(top["triangles"])[head])
    remap = -np.ones(len(top["positions"]), np.int64)
    remap[used] = np.arange(len(used))
    visor = dict(positions=np.asarray(top["positions"])[used], normals=np.asarray(top["normals"])[used], uvs=np.asarray(top["uvs"])[used],
                 bones=np.asarray(top["bones"])[used], weights=np.asarray(top["weights"], float)[used], triangles=remap[np.asarray(top["triangles"])[head]],
                 materials=np.full(len(head), 2))
    back = corner_level(backing, top)
    back["materials"] = np.full(len(back["triangles"]), BACKING_MATERIAL)
    keep = np.asarray(low["materials"]) != 2
    parts = [dict(low, triangles=np.asarray(low["triangles"])[keep], materials=np.asarray(low["materials"])[keep]), visor, back]
    out, base, tris = {}, 0, []
    for key in ("positions", "normals", "uvs", "bones", "weights"):
        out[key] = np.concatenate([np.asarray(p[key]) for p in parts])
    for p in parts:
        tris.append(np.asarray(p["triangles"]) + base)
        base += len(p["positions"])
    out["triangles"] = np.concatenate(tris)
    out["materials"] = np.concatenate([np.asarray(p["materials"]) for p in parts])
    return out


def play_tiers(mp: h2map.H2Map | None = None, poses: dict | None = None, cuts: dict | None = None) -> dict:
    """The geometry of playing as him, each a model_levels level in the H2 bind with the grip baked and the finger bones folded into the hands (the
    emblem left out). Decision 2026-12-10 (#chief-wiring): Halo 2's own levels only, no hand cut.
      performance (gameplay at every OBJECT DETAIL, cutscenes at Low and Medium, the rider and the death body): Halo 2's level 3 + the top level's
                   visor + the black backing                                                                                         819 triangles
      fidelity (cutscenes at High and above): Halo 2's level 4, whole                                                                  2124
      far: Halo 2's level 2                                                                                                             378
      xfar (FIREFIGHT / OUTPOST only, past the 24 px line): Halo 2's level 1, its uvs clamped to 0..1 (12 forearm triangles reach 1.092)  198
      bot_visor: level 3's own 6 triangle visor; with performance's armour it is a FIREFIGHT bot's near body (no backing, no top visor)
    Patch B binds these to the Halo 1 skeleton (the rig) and writes chief_h2.pak."""
    mp = mp or open_maps()
    poses = poses or load_poses()
    cuts = cuts or load_cuts()
    chief = model_levels(mp, CHIEF)
    names = [nd["name"] for nd in chief["nodes"]]
    W = bind_worlds(chief["nodes"])
    A = pose_frames(next(p for p in poses["poses"] if p["name"] == GRIP_POSE))

    def no_emblem(level):
        keep = np.asarray(level["materials"]) != EMBLEM_MATERIAL
        used, tris = subset(level, keep)
        return dict(positions=level["positions"][used], normals=level["normals"][used], uvs=level["uvs"][used], bones=level["bones"][used],
                    weights=level["weights"][used], triangles=tris, materials=level["materials"][keep])
    lv = [no_emblem(level) for level in chief["levels"]]   # L1, L2, L3, L4, top
    top, l4, l3, l2, l1 = lv[-1], lv[MEDIUM_CHIEF], lv[MEDIUM_CHIEF - 1], lv[1], lv[0]
    l1 = dict(l1, uvs=np.clip(np.asarray(l1["uvs"], float), 0.0, 1.0))   # #chief-wiring: keeps the body's uv scale at 1 (a scale of 2 halves every tier's uv precision)
    visor3, _tris = subset(l3, np.asarray(l3["materials"]) == 2)
    bot_visor = dict(positions=l3["positions"][visor3], normals=l3["normals"][visor3], uvs=l3["uvs"][visor3], bones=l3["bones"][visor3],
                     weights=l3["weights"][visor3], triangles=_tris, materials=np.full(len(_tris), 2))
    out = dict(performance=hands.grip(low_with_visor(l3, top, cuts["visor_backing"]), names, W, A), fidelity=hands.grip(l4, names, W, A),
               far=hands.grip(l2, names, W, A), xfar=hands.grip(l1, names, W, A), bot_visor=hands.grip(bot_visor, names, W, A))
    return out


ROW_ALT = 32                  # build_gallery ROW_ALT (level.c GALLERY_ROW_ALT)
LADDER_FLAG = 0x100           # model_tier.h MODEL_TIER_LADDER (@92 high half)
ALT_TAG = MODEL_TAG + "_alt"  # the alternate body row (hidden; flag ROW_ALT): his play tiers on the Halo 1 cyborg skeleton
ALT_SIDE = 256                # its base map in FIREFIGHT / OUTPOST (the colour copies too); the campaign draws the 512 one (ALT_CAMPAIGN_DATA_INDEX)
ALT_CAMPAIGN_SIDE = 512       # #chief-wiring (decision 2026-12-10): the campaign's base map, in place of the 256 one (level.c alt_chief_prepare)
ALT_CAMPAIGN_DATA_INDEX = 0xB5   # level.c ALT_CAMPAIGN_DATA_INDEX: the campaign's base map, a second entry of the base map's id
ID_BLACK = 0x7E0010           # the low tier's visor backing: an 8 px black map
CYBORG = "characters\\cyborg\\cyborg"


def cyborg_blob(assets: Path | None = None, map_name: str = "a10") -> bytes:
    """The Halo 1 Chief's DCMD out of a built map's models.pak (its node table, markers and tier head are copied byte for byte)."""
    import halotags as ht
    assets = assets or ht.ROOT / "assets_build"
    m = ht.load_map(map_name)
    tag = next(t.index for t in m.find("mode") if t.path == CYBORG)
    d = (Path(assets) / map_name / "models.pak").read_bytes()
    for i in range(struct.unpack_from("<I", d, 4)[0]):
        t, off, size = struct.unpack_from("<III", d, 8 + 12 * i)
        if t == tag:
            return d[off:off + size]
    raise H2ChiefError(f"{map_name}/models.pak has no {CYBORG} row")


def cyborg_skeleton(blob: bytes):
    """-> (node count, parents, bind worlds (N, 4, 4), node bytes, (marker bytes, count), tier head (far_pixels, radius, ladder))."""
    nodes, markers = struct.unpack_from("<HH", blob, 4)
    offs = struct.unpack_from("<9I", blob, 36)
    node_bytes = blob[offs[0]:offs[0] + 44 * nodes]
    parents, W = [], []
    for k in range(nodes):
        parent, = struct.unpack_from("<h", node_bytes, 44 * k)
        t = struct.unpack_from("<3f", node_bytes, 44 * k + 8)
        x, y, z, w = struct.unpack_from("<4f", node_bytes, 44 * k + 20)   # stored: the conjugate (stored())
        M = np.eye(4)
        M[:3, :3] = quat_matrix((-x, -y, -z, w))
        M[:3, 3] = t
        parents.append(parent)
        W.append(M if parent < 0 else W[parent] @ M)
    tier_off, tier_count = struct.unpack_from("<II", blob, 88)
    head = struct.unpack_from("<5f", blob, tier_off) if tier_count >> 16 & LADDER_FLAG else (50.0, 0.45, (120.0, 250.0, 400.0))
    return nodes, parents, np.array(W), node_bytes, (blob[offs[3]:offs[3] + 68 * markers], markers), (head[0], head[1], tuple(head[2:5]))


H1_OF_H2 = {"pelvis": 0, "l_thigh": 1, "r_thigh": 2, "spine": 3, "l_calf": 4, "r_calf": 5, "spine1": 6, "l_clavicle": 7, "l_foot": 8, "neck": 9,
            "r_clavicle": 10, "r_foot": 11, "head": 12, "l_upperarm": 13, "r_upperarm": 14, "l_forearm": 15, "r_forearm": 16, "l_hand": 17, "r_hand": 18,
            "l_toe": 8, "r_toe": 11}   # Halo 1's cyborg node order (bip01 ...); the toes ride their foot; the fingers are folded into the hands (h2_chief_hands)


def to_cyborg(level: dict, names, W2: np.ndarray, W1: np.ndarray) -> dict:
    """A gripped level bent from the Halo 2 bind into the Halo 1 cyborg bind (linear blend skinning of each node's delta W1 . W2^-1; a toe keeps its own
    offset from its foot) and skinned to the 19 Halo 1 nodes."""
    map_ = np.array([H1_OF_H2.get(n, -1) for n in names])
    target = np.zeros_like(W2)
    for i, n in enumerate(names):
        j = map_[i]
        if j < 0:
            target[i] = W2[i]   # a folded finger bone: no vertex is weighted to it
        elif n.endswith("_toe"):
            f = names.index(n[0] + "_foot")
            target[i] = W1[j] @ np.linalg.inv(W2[f]) @ W2[i]
        else:
            target[i] = W1[j]
    bend = np.array([target[i] @ np.linalg.inv(W2[i]) for i in range(len(names))])
    B = np.asarray(level["bones"])
    WT = np.asarray(level["weights"], float)
    WT = WT / np.maximum(WT.sum(1, keepdims=True), 1e-9)
    P = np.c_[np.asarray(level["positions"], float), np.ones(len(B))]
    N = np.asarray(level["normals"], float)
    pos, nrm = np.zeros((len(B), 3)), np.zeros((len(B), 3))
    for k in range(3):
        pos += WT[:, k:k + 1] * np.einsum("nij,nj->ni", bend[B[:, k]], P)[:, :3]
        nrm += WT[:, k:k + 1] * np.einsum("nij,nj->ni", bend[B[:, k]][:, :3, :3], N)
    if (map_[B[WT > 0]] < 0).any():
        raise H2ChiefError("a vertex is weighted to a finger bone: grip() first")
    out = dict(level)
    out.update(positions=pos, normals=nrm / np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-9), bones=map_[B].clip(0), weights=WT)
    return out


def alt_item(mp: h2map.H2Map, poses: dict, cuts: dict | None = None, cyborg: bytes | None = None, viewer: bool = False):
    """The ALT BODY row (hidden, flag ROW_ALT; the game swaps it in for the Halo 1 Chief's model row when the player picks it): play_tiers on the cyborg
    skeleton, its markers and tier head. Geometries: 0 performance (lod0, and the balanced tier), 1 far (lod1), 2 fidelity (the fidelity tier; no xtreme
    entry: level.c caps the body below it), 3 xfar (the extra far), 4 a FIREFIGHT bot's near body (performance's armour part and level 3's own visor).
    Maps: the base at ALT_SIDE (VQ, FIREFIGHT / OUTPOST), the campaign's at ALT_CAMPAIGN_SIDE, the visor's sphere map, the backing's black. The armour has
    no reflection pass (decision 2026-12-10, #chief-wiring): its light is baked into the base map (outpost_mark_vi_f.armour_diffuse: the relief and the
    sheen); the visor keeps its own. No detail layer and no bump in play. VIEWER True: the gallery's own row also keeps the detail layer and the 512 twin
    (build_gallery.h2_items), never loaded by the game."""
    import convert_models as cm
    import convert_bsp as cb
    import convert_bitmaps as cbm
    import env_reflect as er
    import build_gallery as bg
    from PIL import Image
    cyborg = cyborg or cyborg_blob()
    count, _parents, W1, node_bytes, markers, head = cyborg_skeleton(cyborg)
    chief = model_levels(mp, CHIEF)
    names = [nd["name"] for nd in chief["nodes"]]
    W2 = bind_worlds(chief["nodes"])
    tiers = {k: to_cyborg(v, names, W2, W1) for k, v in play_tiers(mp, poses, cuts).items()}
    all_uv = np.concatenate([t["uvs"] for t in tiers.values()])
    us = max(1.0, float(np.ceil(np.abs(all_uv[:, 0]).max())))
    vs = max(1.0, float(np.ceil(np.abs(all_uv[:, 1]).max())))
    top = chief["levels"][-1]
    import outpost_mark_vi_f as mk6   # the Mark VI's look (darker forest green, the key light's bump relief baked in) and the player's colour copies
    visor_uvs = top["uvs"][top["triangles"][top["materials"] == 2]]
    diffuse, _alpha = mk6.armour_diffuse(mp, None, None, visor_uvs)
    small = diffuse.resize((ALT_SIDE, ALT_SIDE), Image.LANCZOS)
    maps = {ID_DIFFUSE: (ID_DIFFUSE,) + encode_vq_small(cbm, small) + (None,),
            ID_VISOR_SPHERE: (ID_VISOR_SPHERE,) + encode_raw(cbm, sphere_map(er, mp, VISOR_CUBE)) + (None,),
            ID_BLACK: (ID_BLACK,) + encode_raw(cbm, Image.new("RGB", (8, 8), (0, 0, 0))) + (None,)}
    if viewer:
        maps[ID_DIFFUSE | 0x100] = (ID_DIFFUSE | 0x100,) + encode_vq(cbm, diffuse) + (None,)
        maps[ID_DETAIL] = (ID_DETAIL,) + encode_raw(cbm, mp.bitmap(DETAIL)) + (None,)
    model = Model(cm, er, node_bytes, count, us, vs)
    detail = None if not viewer else (ID_DETAIL, DETAIL_SCALE, DETAIL_SCALE, cb.DETAIL_FAR_UNLIMITED, cb.DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY, 0, cm.DETAIL_ELIGIBLE)
    sh_armour = model.shader(ID_DIFFUSE, detail, None)   # #chief-wiring: no armour reflection row (its light is in the base map)
    sh_visor = model.shader(ID_DIFFUSE, None, env_row(er, ID_VISOR_SPHERE, VISOR_ENV, ENV_LEVEL_VISOR))
    sh_black = model.shader(ID_BLACK)

    def full(v, flat):
        return np.full(len(v), 255, np.uint8)

    def geometry(level, near):
        n0, n1, w16, _ = two_bones(level["bones"], level["weights"])
        mats = np.asarray(level["materials"])
        visor = None
        first = len(model.parts)
        for sh, mask in ((sh_armour, (mats != 2) & (mats != BACKING_MATERIAL)), (sh_visor, mats == 2), (sh_black, mats == BACKING_MATERIAL)):
            if not mask.any():
                continue
            used, tris = subset(level, mask)
            v = vout(cm, level["positions"][used], level["normals"][used], level["uvs"][used], n0[used], n1[used], w16[used], us, vs)
            index, v, flat = model.part(sh, v, tris)
            v = v.copy()
            v["pad"] = full(v, flat)   # no armour reflection: no vertex mask for it
            model.V[-1] = v
            if sh == sh_visor and near:
                visor = (index, v, flat)
        return (first, len(model.parts) - first), visor
    # #chief-wiring: the bot's own visor part goes right before performance's parts, so the bot body (its visor + performance's armour part) is one run
    bot_first = len(model.parts)
    geometry(tiers["bot_visor"], False)
    order = ("performance", "far", "fidelity", "xfar")   # geometry 0 lod0, 1 lod1, 2 the fidelity tier, 3 the extra far
    geoms, visors = [], []
    for k in order:
        g, vis = geometry(tiers[k], k in ("performance", "fidelity"))
        geoms.append(g)
        if vis:
            visors.append(vis)
    if geoms[0][0] != bot_first + 1:
        raise H2ChiefError("the bot body's parts are not one run")
    geoms.append((bot_first, 2))   # geometry 4: the bot's visor, performance's armour
    for vis in visors:
        model.tessellate(*vis, full)
    blob = mk6.mark_shader_flags(model.blob(geoms, tiers=[(0, 2, 2 if viewer else -1)], lods=(0, 1), markers=markers, tier_head=head, extra=(3, 4)))   # the viewer opens at its top tier: level 4
    stats = dict(triangles=len(tiers["fidelity"]["triangles"]), vertices=len(tiers["fidelity"]["positions"]), row_flags=bg.ROW_HIDDEN | ROW_ALT,
                 anims=[], name=ALT_TAG, hero512_of={ID_DIFFUSE | 0x100: ID_DIFFUSE} if viewer else {},
                 alt_triangles={k: len(v["triangles"]) for k, v in tiers.items()}, copies=mk6.swatch_copies(mp, ID_DIFFUSE, visor_uvs, ALT_SIDE))   # copies: 256 px swatches
    if not viewer:   # #chief-wiring: the campaign's 512 base map (level.c alt_chief_prepare swaps it in for the 256 one; FIREFIGHT / OUTPOST drop it)
        big = diffuse if diffuse.size == (ALT_CAMPAIGN_SIDE, ALT_CAMPAIGN_SIDE) else diffuse.resize((ALT_CAMPAIGN_SIDE, ALT_CAMPAIGN_SIDE), Image.LANCZOS)
        stats["extra_rows"] = [(ID_DIFFUSE, ALT_CAMPAIGN_DATA_INDEX, (ID_DIFFUSE,) + encode_vq_small(cbm, big) + (None,))]
    entry = dict(index=0xFFFF, tab="HEROES", sub=0, label="H2 CHIEF ALT", tag=ALT_TAG, alt=None, maps=0, h2=True, hidden=True)
    return (entry, "a10", MODEL_IDS + 0x80, blob, stats, maps, {})


def hidden_item(cm, er, bg, label, tag_path, src, lvl, model_id, is_smg, own_maps=None):
    us = max(1.0, float(np.ceil(np.abs(lvl["uvs"][:, 0]).max())))
    vs = max(1.0, float(np.ceil(np.abs(lvl["uvs"][:, 1]).max())))
    n0, n1, w16, _ = two_bones(lvl["bones"], lvl["weights"])
    model = Model(cm, er, node_rows(src["nodes"]), len(src["nodes"]), us, vs)
    shader_of = {}
    keep = np.ones(len(lvl["materials"]), bool) if is_smg else lvl["materials"] != EMBLEM_MATERIAL
    for mat in sorted(set(lvl["materials"][keep].tolist())):
        if mat not in shader_of:
            shader_of[mat] = model.shader(next(iter(own_maps)) if own_maps else ID_SMG if is_smg else ID_DIFFUSE)
        used, tris = subset(lvl, keep & (lvl["materials"] == mat))
        v = vout(cm, lvl["positions"][used], lvl["normals"][used], lvl["uvs"][used], n0[used], n1[used], w16[used], us, vs)
        model.part(shader_of[mat], v, tris)
    blob = model.blob(len(model.parts))
    entry = dict(index=0xFFFF, tab="HEROES", sub=0, label=label, tag=tag_path, alt=None, maps=0, h2=True, hidden=True)
    stats = dict(triangles=int(keep.sum()), vertices=int(len(lvl["positions"])), row_flags=bg.ROW_HIDDEN, anims=[], name=tag_path)
    return (entry, "a10", model_id, blob, stats, dict(own_maps or {}), {})


def main(argv=None):
    items = build_items()
    total = 0
    for entry, _map, _tag, blob, stats, maps, upgrades in items:
        mb = sum(len(e[8]) for e in maps.values())
        anim = sum(len(b) for _, b in stats.get("anims", []))
        total += len(blob) + mb + anim
        print("%-24s %5d tris %5d verts  model %4d KB  maps %4d KB  anims %d KB  flags %d"
              % (entry["label"], stats["triangles"], stats["vertices"], len(blob) // 1024, mb // 1024, anim // 1024, stats["row_flags"]))
        if "medium_triangles" in stats:
            print("%-24s %5d tris %5d verts  (the MEDIUM geometry of the same row: %d%% of the triangles, %d%% of the vertices)"
                  % ("  MEDIUM", stats["medium_triangles"], stats["medium_vertices"], round(100 * stats["medium_triangles"] / stats["triangles"]),
                     round(100 * stats["medium_vertices"] / stats["vertices"])))
    print("total %.2f MB (%s diffuse)" % (total / 1048576, "raw 565" if CHIEF_DIFFUSE_RAW else "VQ"))


if __name__ == "__main__":
    main()
