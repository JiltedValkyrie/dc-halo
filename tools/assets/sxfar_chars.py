#!/usr/bin/env python3
"""SUPER XFAR of the retail characters (#265; her ruling, Halo: DCE DEPARTURE, SH4 vertex cost). A character far out on the map is drawn as ONE hand made body of at most
SXFAR_MAX_TRIS triangles (cap(name): 110, the Flood combat human 128), skinned to the model's own bones, so it still moves with the animation: Cortana's boxes (grunt, sentinel, elite, marine, jackal and the four Flood forms), kept in the repository as
import/3d/sxfar/<name>/<name>_sxfar.obj + .mtl + .skin.json.

convert_models.py calls build() once per character model; the result is an ordinary DCMD blob (version 1, as custom_models.py writes: no detail table, no tiers) of ONE region, ONE
permutation and ONE geometry, written into the map's models_x.pak with the row {tag, offset, size, crc32 of the models.pak blob}, the side pak every prop's XFAR cut already uses
(models.pak stays byte for byte). The blob borrows the model's own node table and the shader records of the materials the OBJ uses (matched by the shader's short name, 'grunt_torso' =
'grunt torso'); a material the model has no shader for, or a skin node name the model has no node for, stops the build.

The skin sidecar is one object {"model", "source_object", "nodes": [names], "vertices": [[x, y, z, node0, node1, weight0], ...]}: one row per OBJ `v` line, in that order; node indices
are positions in its own "nodes" list, mapped here BY NAME to the model's node indices (a model of another map has the same names, not always the same order). weight0 is node 0's share
(1 = node 0 only), 32767 in the blob."""
import json
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht  # noqa: E402
import import_3d as i3  # noqa: E402

BS = chr(92)
SXFAR_MAX_TRIS = 110
TRI_CAPS = {"floodcombat_human": 128}   # per file stem: her ruling 2026-11-13 allows the Flood combat human 118 triangles (the rest keep 110); the faces orient() doubles stay under 128
SXFAR_ROOT = ht.ROOT / "import" / "3d" / "sxfar"
# tag path -> the folder / file stem of its SUPER XFAR files (the retail five: characters\<n>\<n>; the Flood forms: the stem is the folder of Cortana's export, the tag path has a space or an underscore of its own)
SXFAR_MODELS = {f"characters{BS}{n}{BS}{n}": n for n in ("grunt", "sentinel", "elite", "marine", "jackal")}
SXFAR_MODELS[f"characters{BS}elite{BS}elite_special{BS}elite_special"] = "elite_special"   # F-LOD-ALL-TIERS: the elite box body on the elite special's bounds and texture
SXFAR_MODELS[f"characters{BS}hunter{BS}hunter"] = "hunter"   # F-LOD-ALL-TIERS: nine boxes on the far slot's bone groups
SXFAR_MODELS[f"characters{BS}pilot{BS}pilot"] = "pilot"   # F-LOD-ALL-TIERS: the marine box body on the pilot's bounds
SXFAR_MODELS[f"characters{BS}crewman{BS}crewman"] = "crewman"   # F-LOD-ALL-TIERS: the marine box body on the crewman's bounds
SXFAR_MODELS[f"characters{BS}monitor{BS}monitor"] = "monitor"   # F-LOD-ALL-TIERS: a 20 triangle icosphere on the monitor's bounds
SXFAR_MODELS[f"characters{BS}captain_ingame{BS}captain_ingame"] = "captain_ingame"   # F-LOD-ALL-TIERS: the marine box body on the in-game captain's bounds, arms angled down to his A pose
SXFAR_MODELS[f"characters{BS}marine_armored{BS}marine_armored"] = "marine_armored"   # F-LOD-ALL-TIERS (her 2026-11-15 rule): the armoured marine, one body of the far slot (arms, helmet, face, legs, torso)
SXFAR_MODELS.update({f"characters{BS}floodcombat_human{BS}floodcombat_human": "floodcombat_human", f"characters{BS}floodcombat elite{BS}floodcombat elite": "floodcombat_elite",
                     f"characters{BS}flood_infection{BS}flood_infection": "flood_infection", f"characters{BS}floodcarrier{BS}floodcarrier": "floodcarrier"})


def cap(name):
    """The most triangles the SUPER XFAR body of file stem `name` may have."""
    return TRI_CAPS.get(name, SXFAR_MAX_TRIS)
NO_BITMAP = 0xFFFFFFFF


class SxfarError(ValueError):
    pass


def files(name, root=None):
    """(obj, skin) of one character; either may be missing."""
    d = Path(root or SXFAR_ROOT) / name
    return d / f"{name}_sxfar.obj", d / f"{name}_sxfar.skin.json"


def wanted(tag_path, root=None):
    """The files stem when this model has SUPER XFAR files in the repository, else None."""
    name = SXFAR_MODELS.get(tag_path)
    if name is None:
        return None
    obj, skin = files(name, root)
    return name if obj.exists() and skin.exists() else None


MAX_CLAMPED_SHARE = 0.3   # a body whose UV corners outside the model's stored range are more than this share of its corners is refused, not clamped


def fit_or_clamp(uv, us, vs, label):
    """The part's UVs inside the model's stored range (int16 / 32767 of (u / us, (1 - v) / vs)): moved by whole tiles when that fits (import_3d.fit_uv), else the few corners just outside the
    range clamped onto its edge (a sliver of a far body's texture: Cortana's Flood boxes run up to 8 % past 0..1). -> (uv, clamped corner count). SxfarError past MAX_CLAMPED_SHARE."""
    try:
        return i3.fit_uv(uv, us, vs, label)[0], 0
    except i3.ImportMaterialError:
        lo = np.array([-us * 32768.0 / 32767.0 + 1e-4, 1.0 - vs + 1e-4])
        hi = np.array([us - 1e-4, 1.0 + vs * 32768.0 / 32767.0 - 1e-4])
        out = np.clip(np.asarray(uv, np.float64), lo, hi)
        moved = int((np.abs(out - uv) > 1e-9).any(1).sum())
        if moved > MAX_CLAMPED_SHARE * len(uv):
            raise SxfarError(f"{label}: {moved} of {len(uv)} UV corners are outside the stored range") from None
        return out, moved


def short_name(shader_path):
    return str(shader_path).replace("/", BS).split(BS)[-1].strip().lower()


def read_skin(path, node_names):
    """(float array (n, 6): x y z node0 node1 weight0, node indices already the model's). SxfarError for a node name the model does not have or a malformed row."""
    doc = json.loads(Path(path).read_text(encoding="utf-8"))
    if not isinstance(doc, dict) or not isinstance(doc.get("nodes"), list) or not isinstance(doc.get("vertices"), list):
        raise SxfarError(f"{Path(path).name}: expected {{\"nodes\": [...], \"vertices\": [...]}}")
    index = {name.strip().lower(): i for i, name in enumerate(node_names)}
    missing = [n for n in doc["nodes"] if str(n).strip().lower() not in index]
    if missing:
        raise SxfarError(f"{Path(path).name}: the model has no node named {', '.join(map(repr, missing))}")
    mapped = np.array([index[str(n).strip().lower()] for n in doc["nodes"]], np.int64)
    rows = np.array(doc["vertices"], np.float64)
    if rows.ndim != 2 or rows.shape[1] != 6:
        raise SxfarError(f"{Path(path).name}: every vertex row is [x, y, z, node0, node1, weight0]")
    for k in (3, 4):
        if (rows[:, k] != np.rint(rows[:, k])).any() or rows[:, k].min() < 0 or rows[:, k].max() >= len(mapped):
            raise SxfarError(f"{Path(path).name}: a node index outside 0..{len(mapped) - 1}")
    if (rows[:, 5] <= 0).any() or (rows[:, 5] > 1).any():
        raise SxfarError(f"{Path(path).name}: weight0 must be above 0 and at most 1")
    out = rows.copy()
    out[:, 3] = mapped[rows[:, 3].astype(np.int64)]
    out[:, 4] = mapped[rows[:, 4].astype(np.int64)]
    return out


def base_sections(blob):
    """(node bytes, node count, uscale, vscale, shader records [(tag, perm, kind, bitmap, flags)]) of the model's own models.pak blob."""
    if len(blob) < 96 or blob[:4] != b"DCMD":
        raise SxfarError("the base blob is not a DCMD model")
    nodes, _markers, _regions, _perms, shaders = struct.unpack_from("<5H", blob, 4)
    us, vs = struct.unpack_from("<2f", blob, 28)
    offs = struct.unpack_from("<9I", blob, 36)
    recs = [struct.unpack_from("<IHHII", blob, offs[4] + 16 * i) for i in range(shaders)]
    return blob[offs[0]:offs[0] + 44 * nodes], nodes, us, vs, recs


def build(cm, tag, base_blob, name, root=None):
    """The SUPER XFAR blob of one model: (blob bytes, stats). cm: the running convert_models module (VOUT, orient, name32: passed in, because convert_models runs as __main__);
    tag: the model's halotags tag (shaders, nodes); base_blob: its models.pak blob."""
    obj_path, skin_path = files(name, root)
    node_bytes, node_count, us, vs, recs = base_sections(base_blob)
    names = [n["name"] for n in tag.node["nodes"]]
    if len(names) != node_count:
        raise SxfarError(f"{tag.path}: the tag has {len(names)} nodes, the blob {node_count}")
    shader_names = [short_name(s["shader"].path if hasattr(s["shader"], "path") else s["shader"]) for s in tag.node["shaders"]]
    if len(shader_names) != len(recs):
        raise SxfarError(f"{tag.path}: the tag has {len(shader_names)} shaders, the blob {len(recs)}")
    skin = read_skin(skin_path, names)
    v, vt, vn, groups = i3.parse_obj_groups(obj_path)
    if len(v) != len(skin):
        raise SxfarError(f"{skin_path.name}: {len(skin)} rows but {obj_path.name} has {len(v)} vertices")
    by_mat = {}
    for g in groups:
        by_mat.setdefault(g["mat"], []).extend(g["faces"])
    used, V, I, parts = [], [], [], []   # used: base shader index per new shader
    uv_clamped = 0
    vcount = icount = 0
    for mat, faces in sorted(by_mat.items()):
        want = mat.strip().lower().replace("_", " ")
        found = [i for i, s in enumerate(shader_names) if s.replace("_", " ") == want]
        if not found:
            raise SxfarError(f"{obj_path.name}: material {mat!r} matches no shader of {tag.path} ({', '.join(sorted(set(shader_names)))})")
        si = found[0]
        pos, uv, nrm, tris, vi = i3.weld(dict(v=v, vt=vt, vn=vn, faces=faces), with_vi=True, values=True)
        if not len(tris):
            continue
        if len(pos) > 65535:
            raise SxfarError(f"{obj_path.name}: {mat} has {len(pos)} vertices")
        out = np.zeros(len(pos), cm.VOUT)
        out["p"] = pos
        row = skin[vi]
        out["n0"], out["n1"], out["w"] = row[:, 3].astype(np.uint8), row[:, 4].astype(np.uint8), np.rint(row[:, 5] * 32767).astype(np.uint16)
        tri = np.asarray(tris).reshape(-1, 3)
        if nrm is None:   # Cortana's bodies carry no normals: area weighted from the faces, the winding turned outward when most faces look at the body's own centre
            fn = np.cross(pos[tri[:, 1]] - pos[tri[:, 0]], pos[tri[:, 2]] - pos[tri[:, 0]])
            if float((fn * (pos[tri].mean(1) - pos.mean(0))).sum()) < 0.0:
                tri = tri[:, ::-1]
                fn = -fn
            tris = tri.reshape(-1)
            nrm = np.zeros_like(pos)
            for k in range(3):
                np.add.at(nrm, tri[:, k], fn)
        if nrm is not None:
            length = np.linalg.norm(nrm, axis=1, keepdims=True)
            out["n"] = np.clip(np.rint(nrm / np.where(length > 0, length, 1) * 127), -127, 127).astype(np.int8)
        if uv is not None:
            uv, clamped = fit_or_clamp(uv, us, vs, f"{obj_path.name}: {mat}")
            uv_clamped += clamped
            out["uv"] = np.clip(np.rint(np.stack([uv[:, 0] / us, (1.0 - uv[:, 1]) / vs], -1) * 32767), -32768, 32767).astype(np.int16)
        two = bool(recs[si][4] & 1)
        flat, weak = cm.orient(out, [int(i) for i in tris.reshape(-1)], not two)
        sides = int(two or weak > 0.25 * max(1, len(flat) // 3))
        if si not in used:
            used.append(si)
        tag_, perm, kind, bitmap, flags = recs[si]
        parts.append((used.index(si), 0, vcount, len(out), icount, len(flat), pos.mean(axis=0), flags | sides))
        V.append(out)
        I.append(np.array(flat, np.uint16))
        vcount += len(out)
        icount += len(flat)
    if not parts:
        raise SxfarError(f"{obj_path.name}: no triangles")
    tris_total = icount // 3
    if tris_total > cap(name):
        raise SxfarError(f"{obj_path.name}: {tris_total} triangles, at most {cap(name)}")
    shaders = []
    for si in used:
        tag_, perm, kind, bitmap, flags = recs[si]
        two = any(p[0] == used.index(si) and p[7] & 1 for p in parts)
        shaders.append((tag_, perm, kind, bitmap, flags | int(two)))
    Va, Ia = np.concatenate(V), np.concatenate(I)
    name32 = cm.name32
    sec = {
        "nodes": node_bytes,
        "regions": name32("default") + struct.pack("<HH4x", 0, 1),
        "perms": name32("base") + struct.pack("<hhHHIh2x", 0, 0, 0, 0, 0, 0),
        "markers": b"",
        "shaders": b"".join(struct.pack("<IHHII", *s) for s in shaders),
        "geoms": struct.pack("<HH4x", 0, len(parts)),
        "parts": b"".join(struct.pack("<hHIIII3f8x", sh, fl, fv, nv, fi, ni, *c) for sh, fl, fv, nv, fi, ni, c, _two in parts),
        "vertices": Va.tobytes(),
        "indices": Ia.astype("<u2").tobytes(),
    }
    order = ["nodes", "regions", "perms", "markers", "shaders", "geoms", "parts", "vertices", "indices"]
    pos_, offs = 96, []
    for k in order:
        pos_ = (pos_ + 31) & ~31
        offs.append(pos_)
        pos_ += len(sec[k])
    header = b"DCMD" + struct.pack("<8H2I2f9I", node_count, 0, 1, 1, len(shaders), 1, len(parts), 1, len(Va), len(Ia), us, vs, *offs[:9])
    blob = bytearray(header)
    for k, o in zip(order, offs):
        blob += b"\0" * (o - len(blob))
        blob += sec[k]
    stats = dict(name=name, nodes=node_count, parts=len(parts), shaders=len(shaders), vertices=len(Va), triangles=tris_total, bytes=len(blob), uv_clamped=uv_clamped)
    return bytes(blob), stats
