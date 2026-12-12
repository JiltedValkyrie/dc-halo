#!/usr/bin/env python3
"""The objects a Halo 2 multiplayer scenario places round its BSP (scenery, machines, crates), as static geometry for the converter (H2b P7, Zanzibar first).

Halo: DCE DEPARTURE, no OpenCE counterpart. Layouts and confidence live in the Halo 2 decomp clone (branch dce-notes, docs/dce_notes/h2_mp_bsp.md section 8). The BSP
carries only the level; the palms, bushes, concrete chunks, crates, and Zanzibar's wheel, gate, flywheels and blades are scenario placements of object tags.

  scnr +0x50 scenery (0x5C) with palette +0x58 (0x28), +0xA8 machines (0x48) with palette +0xB0, +0x328 crates (0x4C) with palette +0x330 (the palette element's tagref is
       at +4 of its 0x28 bytes)                                                                                                                   CONFIRMED (names resolve, positions lie in the play space)
  scnr +0xB8 controls with palette +0xC0: element 0x44 LIKELY (the object part 0x34, device groups and flags +0x34..+0x3B, control flags; only Zanzibar places one, so the
       stride is unchecked); position, rotation and palette as above CONFIRMED (Zanzibar's house_gate_control lands on the gate house wall)
  placement: s16 palette index +0, flags u32 +4, position f32 x3 +8, rotation f32 x3 +0x14 (yaw, pitch, roll in radians), scale f32 +0x20 (0 = 1)  LIKELY (Assembly order; data agrees)
  object tag (scen, bloc, mach, crea ...): the model tagref ('hlmt') at +0x34 (group word) / +0x38 (datum); hlmt +0 = the render model ('mode'), +8 = the collision model   CONFIRMED
  orientation: OpenCE's matrix4x3_rotation_from_angles (src/euler_ce.h) for the Halo 1 object; assumed the same engine routine for Halo 2 (HYPOTHESIS, objects rest on the floor
       in the check)
A model is posed as it is stored: the bind pose (a machine's moving parts stay where the model puts them: the "static stand-in" of ), permutation 0 of every region,
the detail level `lod` of its section list (3 of the six). Collision of these objects is NOT converted here."""
import math
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h2map  # noqa: E402
import h2_collision as h2c  # noqa: E402

BS = chr(92)
KINDS = (("scenery", 0x50, 0x5C, 0x58), ("machine", 0xA8, 0x48, 0xB0), ("crate", 0x328, 0x4C, 0x330), ("control", 0xB8, 0x44, 0xC0))
OBJECT_GROUPS = ("scen", "bloc", "mach", "crea", "ctrl", "lifi")
DEFAULT_LOD = 3


def euler_rotation(yaw: float, pitch: float, roll: float) -> np.ndarray:
    """Rows forward, left, up (OpenCE math/matrix_math.c:656-686, see src/euler_ce.h): world = position + x forward + y left + z up."""
    cy, sy, cp, sp, cr, sr = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch), math.cos(roll), math.sin(roll)
    return np.array([[cy * cp, sy * cr - cy * sp * sr, cy * sp * cr + sy * sr],
                     [-sy * cp, sy * sp * sr + cy * cr, cy * sr - sy * sp * cr],
                     [-sp, -cp * sr, cp * cr]])


def placements(mp) -> list:
    """Every placed scenery, machine, crate and control: dict(kind, index, tag (the object tag's name), position, R, angles (yaw, pitch, roll as stored), scale, flags)."""
    so = mp.off(next(t for t in mp.tags if t[0] == "scnr")[2])
    out = []
    for kind, rel, es, prel in KINDS:
        n, o = mp.block(so, rel)
        pn, po = mp.block(so, prel)
        palette = [mp.ref_name(mp.u32(po + 0x28 * i + 4)) for i in range(pn)]
        for i in range(n):
            b = o + es * i
            pi = struct.unpack_from("<h", mp.m, b)[0]
            if not 0 <= pi < len(palette) or not palette[pi]:
                continue   # a placement with no palette entry (an empty slot)
            yaw, pitch, roll = struct.unpack_from("<3f", mp.m, b + 0x14)
            scale = struct.unpack_from("<f", mp.m, b + 0x20)[0]
            out.append(dict(kind=kind, index=i, tag=palette[pi], position=np.array(struct.unpack_from("<3f", mp.m, b + 8), np.float64),
                            R=euler_rotation(yaw, pitch, roll), angles=(yaw, pitch, roll), scale=scale if scale > 0.0 else 1.0, flags=mp.u32(b + 4)))
    return out


def model_name(mp, tag: str):
    """The render model ('mode') name of an object tag, or None (no such object tag, no model)."""
    for g in OBJECT_GROUPS:
        try:
            o = mp.tag_offset(g, tag)
        except h2map.H2Error:
            continue
        hl = mp.ref_name(mp.u32(o + 0x38))
        if not hl:
            return None
        md = mp.ref_name(mp.u32(mp.tag_offset("hlmt", hl) + 4))
        return md or None
    return None


class _Tag:
    """The two attributes h2_collision.read_tables wants of a BSP: `rg.block(base, rel)` and `mp.m` (a tag's blocks resolve through the map itself)."""
    def __init__(self, mp):
        self.rg = self.mp = mp


def collision_tables(mp, tag: str) -> list:
    """The collision bsps of an object tag's collision model (hlmt +0x0C -> coll) as Halo CE layout tables (h2_collision.read_tables), permutation 0 of every region; [] when it has none.
    collision_bsps() is the same read with each bsp's node index."""
    return [t for _node, t in collision_bsps(mp, tag)]


def collision_bsps(mp, tag: str, groups=OBJECT_GROUPS) -> list:
    """[(node index, tables)] of collision_tables: a bsp element's first u16 is the model node whose local space the bsp is in (CONFIRMED on midship_platform_crate, 2 nodes: its bsp says
    node 1 'center_platform', translation (0.09, 1.03, -1.08); the bsp's bounds shifted by that translation equal the render mesh's bounds on all six faces, and the same model's top face then
    lies at the crate's walk surface).
    coll +0x1C regions (12 B: sid, permutations block at +4), permutation (20 B: sid, bsps block at +4), bsp element 0x44 with the eight tables from +4. CONFIRMED on Zanzibar
    (concrete chunk, palm, big wheel, house gate, crane: every bsp passes collision_features.Bsp.check; a chunk's centre is solid, a point 50 wu off is not)."""
    for g in groups:   # groups: the tag groups searched (a vehicle passes ("vehi",))
        try:
            o = mp.tag_offset(g, tag)
        except h2map.H2Error:
            continue
        cname = mp.ref_name(mp.u32(mp.tag_offset("hlmt", mp.ref_name(mp.u32(o + 0x38))) + 0x0C))
        if not cname:
            return []
        co = mp.tag_offset("coll", cname)
        out = []
        rn, ro = mp.block(co, 0x1C)
        for r in range(rn):
            pn, po = mp.block(ro + 12 * r, 4)
            if not pn:
                continue
            bn, bo = mp.block(po, 4)
            for k in range(bn):
                t = h2c.read_tables(_Tag(mp), bo + 0x44 * k + 4)
                t, dropped = h2c.drop_broken_surfaces(t)
                if dropped:
                    print(f"h2_objects: {cname}: {dropped} surfaces with an open edge ring dropped")
                if t["n3"] and t["surf"]:
                    out.append((struct.unpack_from("<H", mp.m, bo + 0x44 * k)[0], t))
        return out
    return []


def node_offsets(mp, name: str):
    """[translation (3,)] per node of a render model in its bind pose (the translation each node's local space sits at in model space: the parents' summed), or None for a node whose
    chain turns (a rotation other than identity) or scales: only a pure translation chain is posed here, so a rotated part's collision stays out rather than land wrong. The render mesh
    needs none of this (its vertices are stored in model space); a collision bsp is in its node's local space (collision_bsps). Midship's platform crate: root + 'center_platform'."""
    nodes = mp.render_model(name)["nodes"]
    out = []
    for i, n in enumerate(nodes):
        qx, qy, qz, qw = n["rotation"]
        if n["parent"] >= i:   # a parent after its child: not a bind pose this reads
            out.append(None)
            continue
        parent = out[n["parent"]] if n["parent"] >= 0 else np.zeros(3)
        if parent is None or abs(qx) + abs(qy) + abs(qz) > 1e-6 or abs(abs(qw) - 1.0) > 1e-6 or abs(n["inverse"]["scale"] - 1.0) > 1e-6:
            out.append(None)
        else:
            out.append(parent + np.array(n["translation"], np.float64))
    return out


def model_mesh(mp, name: str, lod: int = DEFAULT_LOD) -> dict:
    """The static mesh of a render model: positions (n, 3), uv (n, 2), normals (n, 3) or None, tris (m, 3), material per triangle as a SHADER NAME, bones (n,) each vertex's
    first (heaviest) node. Permutation 0 of each region, its section at `lod` (the nearest listed one when that is missing)."""
    r = mp.render_model(name)
    chosen = []
    for region in r["regions"]:
        if not region["permutations"]:
            continue
        secs = region["permutations"][0]["sections"]
        order = [lod] + [k for k in range(5, -1, -1) if k != lod]
        idx = next((secs[k] for k in order if 0 <= k < len(secs) and 0 <= secs[k] < len(r["sections"])), -1)
        if idx >= 0 and idx not in chosen:
            chosen.append(idx)
    pos, uv, nrm, tris, mats, bones, base = [], [], [], [], [], [], 0
    for idx in chosen:
        s = r["sections"][idx]
        pos.append(s["positions"])
        b = np.asarray(s["bones"], np.int64)
        bones.append(b[:, 0] if b.ndim == 2 else b)
        uv.append(s["uvs"])
        nrm.append(s["normals"] if s["normals"] is not None else np.zeros((len(s["positions"]), 3)))
        tris.append(s["triangles"] + base)
        mats += [r["materials"][m] if 0 <= m < len(r["materials"]) else "" for m in s["materials"]]
        base += len(s["positions"])
    if not pos:
        return dict(positions=np.zeros((0, 3)), uv=np.zeros((0, 2)), normals=None, tris=np.zeros((0, 3), np.int64), shaders=[], nodes=len(r["nodes"]),
                    bones=np.zeros(0, np.int64))
    nrm = np.concatenate(nrm)
    return dict(positions=np.concatenate(pos), uv=np.concatenate(uv), normals=nrm if np.linalg.norm(nrm, axis=1).min() > 0.5 else None,
                tris=np.concatenate(tris), shaders=mats, nodes=len(r["nodes"]), bones=np.concatenate(bones))
