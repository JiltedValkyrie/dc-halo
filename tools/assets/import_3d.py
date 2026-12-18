#!/usr/bin/env python3
"""Hand-decimated geometry from import/3d/ -> overrides for convert_models.py / convert_bsp.py.

  python tools/assets/import_3d.py [--map a10]      # dry run: report which files match which model/bsp

Layout (same as export/3d/, written by export_3d.py; copy the artist's files over, same relative paths):
  import/3d/<category>/<name>/<name>.obj    model; objects are named G<geometry>_P<part> (keep the names!)
  import/3d/level/<bsp>/<bsp>.obj           BSP;   objects are named C<cluster>_M<material>
Everything not present in import/ (or any object that is missing/empty in a file) keeps the automatic conversion.
convert_models.py / convert_bsp.py call model_overrides() / bsp_overrides() themselves; --no-import disables it.
Models: skinning (bone indices + weights) is copied from the nearest original vertex of the same part, normals from the
OBJ (or the nearest original vertex when the file has none). A hand cut may add a blended joint (an elbow loop, as Halo's own
shoulder rows): the sidecar beside each OBJ (skin_blend_file: <name>.skin.json, <name>_far.skin.json, <name>_xfar.skin.json,
<name>_arena.skin.json) holds {"G<n>_P<n>": [[x, y, z, node0, node1, weight of node 0], ...]} (load_skin_blends). Every corner of that
part at a position takes the row (skin_blends). All sidecar checks run in model_overrides, when the OBJ is read and before any model is
converted: a row that matches no vertex, a node the model does not have, a part not in the OBJ, or a bad sidecar raises
ImportMaterialError / ValueError, and convert_models' main loop has no try around model_overrides, so the build stops.
BSP: baked lightmap colour and lightmap UVs come from the nearest original vertex of the same chunk, so keep each chunk's outline (borders shared with neighbour chunks) intact.
"""
import json
import math
import os
import re
import shutil
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht  # noqa: E402

IMPORT = ht.ROOT / "import" / "3d"
EXPORT = ht.ROOT / "export" / "3d"
MODEL_RE = re.compile(r"G(\d+)_P(\d+)")
CHUNK_RE = re.compile(r"C(\d+)_M(\d+)")
KINDS = {"model": "models", "bsp": "bsp", "texture": "textures"}   # override kind -> overrides.json section


def clean(s):
    return re.sub(r"[^A-Za-z0-9_.+-]+", "_", s).strip("_")


def category(path):
    """Tag path -> export category folder."""
    p = path.split("\\")
    if p[0] == "levels":
        return "devices" if "devices" in p else "scenery"
    return clean(p[0])


def model_dir(path):
    """Tag path -> '<category>/<name>' (first-person weapons: '<weapon>_fp')."""
    p = path.split("\\")
    name = p[-1]
    if len(p) > 2 and name == "fp" and p[-2] == "fp":
        name = f"{p[-3]}_fp"
    elif len(p) > 2 and name == "fp":
        name = f"{p[-2]}_fp"
    return f"{category(path)}/{clean(name)}"


def model_names(tags):
    """tag index -> unique '<category>/<name>' (tag index appended on a clash)."""
    seen, out = {}, {}
    for t in tags:
        d = model_dir(t.path)
        if d in seen:
            d = f"{d}_{t.index}"
        seen[d] = t.index
        out[t.index] = d
    return out


def parse_obj(path, key_re, default=None):
    """-> {(a, b): dict(v=(N,3), vt=(N,2)|None, vn=(N,3)|None, tris=[(vi, ti, ni)...])} keyed by the object name groups.
    default: the key of a file whose objects carry no G<n>_P<n> name (her hand-made XFAR rocks): every face is that part's."""
    v, vt, vn = [], [], []
    objs, cur = ({default: []} if default is not None else {}), default
    for line in Path(path).read_text(errors="replace").splitlines():
        if not line or line[0] == "#":
            continue
        t = line.split()
        k = t[0]
        if k == "v":
            v.append([float(x) for x in t[1:4]])
        elif k == "vt":
            vt.append([float(x) for x in t[1:3]])
        elif k == "vn":
            vn.append([float(x) for x in t[1:4]])
        elif k in ("o", "g"):
            mt = key_re.search(" ".join(t[1:]))
            if mt:
                cur = tuple(int(x) for x in mt.groups())
                objs.setdefault(cur, [])
            elif k == "o":
                cur = default
        elif k == "f" and cur is not None:
            corners = []
            for tok in t[1:]:
                f = (tok.split("/") + ["", ""])[:3]
                corners.append(tuple((int(x) - 1 if int(x) > 0 else len(a) + int(x)) if x else -1
                                     for x, a in zip(f, (v, vt, vn))))
            for i in range(1, len(corners) - 1):
                objs[cur].append((corners[0], corners[i], corners[i + 1]))
    v, vt, vn = (np.array(a, np.float32) if a else None for a in (v, vt, vn))
    return {k: dict(v=v, vt=vt, vn=vn, faces=f) for k, f in objs.items() if f}


class ImportMaterialError(ValueError):
    """An imported model part that cannot be matched to a shader of the original model, has no UVs, or has UVs far outside the original part's
    (docs/ASSETS.md "How an imported mesh gets its texture"): the model step stops, nothing is built from a guess."""


REPORTS = {}   # (map id, model tag index, "model" | "far" | "arena" | "xfar") -> the part table rows of that model_overrides call (convert_models.py puts them in models.json "import_3d")
UV_TILES = 1.0   # an imported part's UV box may reach this many tiles past the original part's box (tiling is allowed and reported, more is an error)


def parse_obj_groups(path):
    """-> (v, vt, vn, groups): the file's arrays and one group per run of faces under the same object / group name and `usemtl` name:
    dict(name, mat, faces [(vi, ti, ni) x 3]).  Used by the model importer; the BSP importer keeps parse_obj."""
    v, vt, vn, groups = [], [], [], []
    name = mat = ""
    cur = None
    for line in Path(path).read_text(errors="replace").splitlines():
        if not line or line[0] == "#":
            continue
        t = line.split()
        k = t[0]
        if k == "v":
            v.append([float(x) for x in t[1:4]])
        elif k == "vt":
            vt.append([float(x) for x in t[1:3]])
        elif k == "vn":
            vn.append([float(x) for x in t[1:4]])
        elif k in ("o", "g"):
            name, cur = " ".join(t[1:]), None
        elif k == "usemtl":
            mat, cur = " ".join(t[1:]), None
        elif k == "f":
            if cur is None:
                cur = dict(name=name, mat=mat, faces=[])
                groups.append(cur)
            corners = []
            for tok in t[1:]:
                f = (tok.split("/") + ["", ""])[:3]
                corners.append(tuple((int(x) - 1 if int(x) > 0 else len(a) + int(x)) if x else -1 for x, a in zip(f, (v, vt, vn))))
            for i in range(1, len(corners) - 1):
                cur["faces"].append((corners[0], corners[i], corners[i + 1]))
    v, vt, vn = (np.array(a, np.float32) if a else None for a in (v, vt, vn))
    return v, vt, vn, groups


def _short(dep):
    return dep.tag.path.split("\\")[-1].lower() if dep is not None and dep.tag else ""


def original_parts(n):
    """The model's drawn parts: {(geometry, part): (shader index, shader short name, base bitmap tag index or None)}."""
    import convert_bsp as cb   # lazy: convert_bsp imports this module
    out = {}
    for gi, g in enumerate(n["geometries"]):
        for pi, p in enumerate(g["parts"]):
            if not (p["vertex count"] and p["triangle count"]):
                continue
            si = p["shader index"]
            sh = n["shaders"][si]["shader"] if 0 <= si < len(n["shaders"]) else None
            out[(gi, pi)] = (si, _short(sh), cb.base_map(sh)[0] if sh else None)
    return out


def resolve_parts(n, path, groups, xfar=False):
    """Which original part each OBJ group replaces: {(geometry, part): [groups]}.  In order:
    1. the object / group name carries G<g>_P<p> (the exporter's own): that part; a `usemtl` that names ANOTHER shader of the model is an error;
    2. `usemtl G<g>_P<p>`: that part;
    3. `usemtl <shader short name>` (the last word of the original shader's tag path, any case): every part of the model that uses that shader;
    4. _xfar.obj only, a single group with no such name or material: part 0 of every geometry (her one rock for a boulder's five permutations).
    Anything else is an error, never ignored."""
    parts = original_parts(n)
    shaders = {v[1] for v in parts.values()}
    res, problems = {}, []
    loose = [g for g in groups if not (MODEL_RE.search(g["name"]) or MODEL_RE.search(g["mat"]) or g["mat"].lower() in shaders)]
    for grp in groups:
        mn, mm = MODEL_RE.search(grp["name"]), MODEL_RE.search(grp["mat"])
        mat = grp["mat"].lower()
        if mn or mm:
            key = tuple(int(x) for x in (mn or mm).groups())
            if key not in parts:
                problems.append(f"{path.name}: object '{grp['name']}' material '{grp['mat']}' names G{key[0]}_P{key[1]}, which the original model does not have")
                continue
            if mn and mat and not mm and mat in shaders and mat != parts[key][1]:
                problems.append(f"{path.name}: G{key[0]}_P{key[1]} uses shader '{parts[key][1]}' in the original but the OBJ says material '{grp['mat']}'")
                continue
            targets = [key]
        elif mat in shaders:
            targets = sorted(k for k, v in parts.items() if v[1] == mat)
        elif xfar and len(loose) == 1:
            targets = sorted(k for k in parts if k[1] == 0)
            if not targets:
                problems.append(f"{path.name}: no part 0 in the original model")
                continue
        else:
            problems.append(f"{path.name}: object '{grp['name']}' (material '{grp['mat']}') matches no part: name it G<g>_P<p>, or use a material that is G<g>_P<p> or one of the original shaders "
                            f"({', '.join(sorted(x for x in shaders if x))})")
            continue
        for key in targets:
            res.setdefault(key, []).append(grp)
    if problems:
        raise ImportMaterialError("; ".join(problems))
    return res


def fit_uv(uv, us, vs, label):
    """The model stores UVs as int16 / 32767 of (u / base map u scale, (1 - v) / base map v scale): the quantized value must fit signed int16 (-32768..32767, never clipped silently).  A part that sticks out is
    moved by WHOLE tiles (textures repeat, so it looks the same), one shift for the whole part so seams stay continuous.  -> (uv, (tiles in u, tiles in v)); ImportMaterialError when one
    part spans more than the range."""
    out = np.array(uv, np.float64)
    shift = []
    for axis, (scale, flip) in enumerate(((us, False), (vs, True))):
        w = (1.0 - out[:, axis]) if flip else out[:, axis]   # the value that is divided by the scale
        lo, hi = float(w.min()), float(w.max())
        # Test the actual stored integers: -32768 / 32767 is a valid
        # endpoint emitted by the exporter, slightly below -1.
        def fits(a, b):
            return np.rint(a / scale * 32767) >= -32768 and np.rint(b / scale * 32767) <= 32767
        if fits(lo, hi):
            shift.append(0)
            continue
        if np.rint(hi / scale * 32767) - np.rint(lo / scale * 32767) > 65535:
            raise ImportMaterialError(f"{label}: UV {'uv'[axis]} spans {hi - lo:.3f} (range {lo:.3f}..{hi:.3f}) but the model stores {-scale:g}..{scale:g}: split the part or scale its UVs")
        k = -int(round((lo + hi) / 2))
        for cand in (k, k - 1, k + 1):
            if fits(lo + cand, hi + cand):
                k = cand
                break
        else:
            raise ImportMaterialError(f"{label}: UV {'uv'[axis]} range {lo:.3f}..{hi:.3f} cannot be moved by whole tiles into {-scale:g}..{scale:g}")
        shift.append(-k if flip else k)   # the tiles added to the OBJ's own u / v
        out[:, axis] = out[:, axis] - k if flip else out[:, axis] + k
    return out, tuple(shift)


def check_part(m, n, key, info, pos, uv, tris, path):
    """One resolved part: -> (report row, problems).  info: original_parts()[key]; pos / uv / tris: the welded imported part."""
    import convert_models as cm   # lazy
    si, shader, bitmap = info
    row = dict(part=f"G{key[0]}_P{key[1]}", shader=shader, bitmap=m.tags[bitmap].path.split("\\")[-1] if bitmap is not None and bitmap < len(m.tags) else None,
               triangles=int(len(tris)), vertices=int(len(pos)))
    problems = []
    if uv is None:
        if bitmap is not None:
            problems.append(f"{path.name}: {row['part']} has no UVs but its shader '{shader}' has a base map")
        return row, problems
    row["uv"] = [round(float(x), 3) for x in (uv[:, 0].min(), uv[:, 0].max(), uv[:, 1].min(), uv[:, 1].max())]
    if not np.isfinite(uv).all():
        problems.append(f"{path.name}: {row['part']} has non-finite UVs")
        return row, problems
    try:
        _, tiles = fit_uv(uv, n["base map u scale"] or 1.0, n["base map v scale"] or 1.0, f"{path.name}: {row['part']}")
    except ImportMaterialError as e:
        problems.append(str(e))
        return row, problems
    if tiles != (0, 0):
        row["uv_shift_tiles"] = list(tiles)
    if m is None:   # no map data (a host test's stub model): nothing to compare the UVs with
        return row, problems
    g = n["geometries"][key[0]]["parts"][key[1]]
    ov, _ = cm.read_part(m, g)
    us, vs = n["base map u scale"] or 1.0, n["base map v scale"] or 1.0
    ou = ov["uv"][:, 0].astype(np.float64) / 32767.0 * us
    ovv = 1.0 - ov["uv"][:, 1].astype(np.float64) / 32767.0 * vs   # the exporter's (and override's) OBJ v = 1 - stored v
    box = (ou.min(), ou.max(), ovv.min(), ovv.max())
    row["orig_uv"] = [round(float(x), 3) for x in box]
    for axis, (lo, hi) in enumerate(((box[0], box[1]), (box[2], box[3]))):
        a, b = row["uv"][2 * axis], row["uv"][2 * axis + 1]
        if a < lo - UV_TILES or b > hi + UV_TILES:
            problems.append(f"{path.name}: {row['part']} UV {'uv'[axis]} range {a}..{b} is more than {UV_TILES:g} tile outside the original part's {round(float(lo), 3)}..{round(float(hi), 3)} (shader '{shader}')")
    row["tiled"] = bool(row["uv"][0] < box[0] - 1e-3 or row["uv"][1] > box[1] + 1e-3 or row["uv"][2] < box[2] - 1e-3 or row["uv"][3] > box[3] + 1e-3)
    return row, problems


def weld(obj, use_vt=True, use_vn=True, with_vi=False, values=False):
    """Unique (position, uv, normal) corners -> (positions, uvs|None, normals|None, triangle index array)[, OBJ v index per corner].
    By index: corners naming the same v / vt / vn rows are one vertex.  values=True (model cuts off a10, model_overrides) also welds corners whose
    VALUES are equal although the file wrote them as separate rows (a writer that puts a vt / vn per face corner gave 3 vertices per triangle): one
    vertex per equal (position, uv, normal) inside one connected piece (mesh_pieces), so two rigid pieces that only touch at a seam, a UV seam or a
    hard edge never merge.  The skin rows and the part are the same for such corners (both follow position and piece), so the geometry drawn is the same."""
    table, corners, tris = {}, [], []
    for tri in obj["faces"]:
        row = []
        for vi, ti, ni in tri:
            key = (vi, ti if use_vt else -1, ni if use_vn else -1)
            if key not in table:
                table[key] = len(corners)
                corners.append(key)
            row.append(table[key])
        if len(set(row)) == 3:
            tris.append(row)
    c = np.array(corners, np.int64).reshape(-1, 3)
    pos = obj["v"][c[:, 0]]
    uv = obj["vt"][c[:, 1]] if obj["vt"] is not None and (c[:, 1] >= 0).all() else None
    nrm = obj["vn"][c[:, 2]] if obj["vn"] is not None and (c[:, 2] >= 0).all() else None
    tris = np.array(tris, np.int64).reshape(-1, 3)
    vi = c[:, 0]
    if values and len(tris):
        pieces = mesh_pieces(tris, vi)
        seen, keep, remap = {}, [], np.zeros(len(pos), np.int64)
        # equal as the game stores them: position to 1e-6 wu, uv to the int16 step (1 / 32767), the normal as its int8 direction (x 127)
        qp = np.rint(np.asarray(pos, np.float64) * 1e6).astype(np.int64)
        qu = np.rint(np.asarray(uv, np.float64) * 32767).astype(np.int64) if uv is not None else None
        if nrm is not None:
            nl = np.linalg.norm(nrm, axis=1, keepdims=True)
            qn = np.rint(nrm / np.where(nl > 0, nl, 1) * 127).astype(np.int64)
        for k in range(len(pos)):
            key = (qp[k].tobytes(), qu[k].tobytes() if uv is not None else b"", qn[k].tobytes() if nrm is not None else b"", int(pieces[k]))
            if key not in seen:
                seen[key] = len(keep)
                keep.append(k)
            remap[k] = seen[key]
        keep = np.array(keep, np.int64)
        pos, vi = pos[keep], vi[keep]
        uv = uv[keep] if uv is not None else None
        nrm = nrm[keep] if nrm is not None else None
        tris = remap[tris]
        tris = tris[(tris[:, 0] != tris[:, 1]) & (tris[:, 1] != tris[:, 2]) & (tris[:, 0] != tris[:, 2])]
    return (pos, uv, nrm, tris, vi) if with_vi else (pos, uv, nrm, tris)


def nearest(src, dst):
    """For every point of dst the index of the closest point of src (chunked brute force)."""
    out = np.zeros(len(dst), np.int64)
    if not len(src):
        return out
    for i in range(0, len(dst), 512):
        d = ((dst[i:i + 512, None, :] - src[None, :, :]) ** 2).sum(-1)
        out[i:i + 512] = d.argmin(1)
    return out


def skin_blend_file(f):
    """The sidecar of one OBJ: <name>.obj -> <name>.skin.json, likewise <name>_far.obj, <name>_xfar.obj and <name>_arena.obj (each OBJ has
    its own sidecar, read beside it; model_far_file / model_xfar_file / model_arena_file name the OBJs)."""
    return f.with_name(f.stem + ".skin.json")


def _is_int(x):
    return isinstance(x, int) and not isinstance(x, bool)


def _is_num(x):
    return isinstance(x, (int, float)) and not isinstance(x, bool)


def load_skin_blends(f):
    """{(geometry, part): float array (n, 6) of x y z node0 node1 weight0} from the OBJ's sidecar; {} when there is none.
    Format: {"G<n>_P<n>": [[x, y, z, node0, node1, weight], ...]}. Node indices are the post-divide indices 0..nodes-1 (convert_models
    read_part stores raw // 3; OpenCE rasterizer_xbox_transparent_geometry.c :3688-3690 stores node * 3), so 0..254 here; 255 is the
    engine's 'no node' and is not writable. weight is node 0's share (1 = node 0 only; convert_models VOUT, 32767 = 1), above 0 and at
    most 1; below 1 node1 is the other share and must differ from node0. With weight 1 node1 is still a field: write node0 there (the
    engine ignores it). Raises ValueError for every format fault, naming the row. The node count and the part's vertices are checked
    later, in check_skin_rows (model_overrides)."""
    path = skin_blend_file(f)
    if not path.exists():
        return {}
    try:
        doc = json.loads(path.read_text(encoding="utf-8"))
    except ValueError as e:
        raise ValueError(f"{path.name}: not valid JSON ({e})") from None
    if not isinstance(doc, dict):
        raise ValueError(f"{path.name}: the top level must be an object {{\"G<n>_P<n>\": [[x, y, z, node0, node1, weight], ...]}}, "
                         f"not a {type(doc).__name__}")
    out = {}
    for name, rows in doc.items():
        m = MODEL_RE.fullmatch(name)
        if not m:
            raise ValueError(f"{path.name}: '{name}' is not a part name (G<n>_P<n>, e.g. G16_P0)")
        if not isinstance(rows, list):
            raise ValueError(f"{path.name} {name}: the value must be a list of rows [x, y, z, node0, node1, weight]")
        for i, r in enumerate(rows):
            where = f"{path.name} {name} row {i}"
            if not isinstance(r, list) or len(r) != 6:
                raise ValueError(f"{where}: needs 6 values [x, y, z, node0, node1, weight of node 0], got {r!r}")
            if not all(_is_num(c) and math.isfinite(c) for c in r[:3]):
                raise ValueError(f"{where}: position x, y, z must be finite numbers, got {r[:3]!r}")
            if not (_is_num(r[5]) and math.isfinite(r[5])):
                raise ValueError(f"{where}: weight must be a finite number, got {r[5]!r}")
            if not 0 < r[5] <= 1:
                raise ValueError(f"{where}: bad weight {r[5]!r}: the weight of node 0 must be above 0 and at most 1 (1 = node 0 only)")
            if round(r[5] * 32767) < 1:
                raise ValueError(f"{where}: weight {r[5]!r} is too small to store (the smallest is 1/32767)")
            for k, label in ((3, "node0"), (4, "node1")):
                if not _is_int(r[k]):
                    raise ValueError(f"{where}: {label} {r[k]!r} is not an integer node index")
                if not 0 <= r[k] <= 254:
                    raise ValueError(f"{where}: {label} {r[k]} is outside 0..254 (255 is 'no node' and cannot be written from a sidecar)")
            if r[5] < 1 and r[3] == r[4]:
                raise ValueError(f"{where}: node0 and node1 are both {r[3]} at weight {r[5]}: a blend needs two different nodes (or weight 1)")
        out[(int(m.group(1)), int(m.group(2)))] = np.asarray(rows, np.float64).reshape(-1, 6)
    return out


def mesh_pieces(tris, vi):
    """Connected pieces of a welded part: -> piece id per welded vertex. Two welded corners are in one piece when a triangle joins them or they
    share the OBJ `v` (one position the file wrote once). Two pieces that merely touch (each wrote its own `v` at the seam) stay apart."""
    parent = list(range(len(vi)))

    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    def join(a, b):
        a, b = find(a), find(b)
        if a != b:
            parent[b] = a
    first = {}
    for k, v in enumerate(np.asarray(vi).tolist()):
        if v in first:
            join(first[v], k)
        else:
            first[v] = k
    for a, b, c in np.asarray(tris).reshape(-1, 3).tolist():
        join(a, b)
        join(a, c)
    return np.array([find(k) for k in range(len(vi))], np.int64)


def skin_row_of(pos, rows, where, pieces=None):
    """-> row index per welded vertex (-1: no row).  Every corner within 1e-3 wu of a row's position takes it.  Where two rows with other values
    reach one vertex (two rigid pieces of one part touching at a seam, each with its own node) and `pieces` is given (mesh_pieces), the vertex
    takes the row its own piece agrees on: the values of the piece's vertices that one row alone reaches; still ambiguous (no piece, no vote,
    or a tie inside one piece: a genuine duplicate) raises ValueError as before. Rows already passed the stale-row check."""
    cand = [[] for _ in range(len(pos))]
    for i, r in enumerate(rows):
        for h in np.flatnonzero(np.abs(pos - r[:3]).max(1) <= 1e-3).tolist():
            if not any(np.array_equal(rows[j][3:], r[3:]) for j in cand[h]):   # a repeated identical row (a loop's closing point) is harmless
                cand[h].append(i)
    out = np.full(len(pos), -1, np.int64)
    for h, c in enumerate(cand):
        if len(c) == 1:
            out[h] = c[0]
    for h, c in enumerate(cand):
        if len(c) < 2:
            continue
        r = rows[c[-1]]
        at = f"{where} row {c[-1]} at {r[:3].tolist()}"
        if pieces is None:
            raise ValueError(f"{at}: row {c[0]} already sits on this vertex with other values; one vertex takes one row")
        mine = {tuple(rows[out[k]][3:].tolist()) for k in np.flatnonzero((pieces == pieces[h]) & (out >= 0)).tolist()}
        agree = [j for j in c if tuple(rows[j][3:].tolist()) in mine]
        if len(agree) != 1:
            raise ValueError(f"{at}: row {c[0]} already sits on this vertex with other values and its piece of the part does not tell which "
                             f"(it agrees with {len(agree)} of them); one vertex takes one row")
        out[h] = agree[0]
    return out


def check_skin_rows(pos, rows, nodes, where, pieces=None):
    """Override time (model_overrides, before any model is converted): every row must sit on a welded vertex of its part (1e-3 wu; every corner
    at that position takes it), name nodes the model has (node0 < nodes; node1 < nodes when weight < 1), and no two rows may claim the same
    vertex (an identical repeated row is fine) unless the vertex's own piece settles it (skin_row_of with pieces: two rigid pieces of one part
    meeting at a seam). nodes: the tag's node count. Raises ValueError naming the part and the row."""
    for i, r in enumerate(rows):
        at = f"{where} row {i} at {r[:3].tolist()}"
        if not (np.abs(pos - r[:3]).max(1) <= 1e-3).any():
            raise ValueError(f"{at}: no vertex of this part is there (a stale row, or the cut moved): move the row onto a vertex or remove it")
        if int(r[3]) >= nodes:
            raise ValueError(f"{at}: node0 {int(r[3])} but the model has {nodes} nodes (0..{nodes - 1})")
        if r[5] < 1 and int(r[4]) >= nodes:
            raise ValueError(f"{at}: node1 {int(r[4])} but the model has {nodes} nodes (0..{nodes - 1}) and weight {r[5]} blends it in")
    skin_row_of(pos, rows, where, pieces)


def skin_blends(out, pos, rows, where, pieces=None):
    """Build time: write the rows onto the welded vertices at their positions (1e-3 wu; every corner of a position, a seam vertex the row of its
    own piece: skin_row_of); weight to the 32767 scale. check_skin_rows has already proven that every row finds a vertex, so a miss here is a bug,
    not a bad sidecar."""
    for r in rows:
        if not (np.abs(pos - r[:3]).max(1) <= 1e-3).any():
            raise ValueError(f"{where}: skin row at {r[:3].tolist()} matches no vertex of the cut")
    pick = skin_row_of(pos, rows, where, pieces)
    for h in np.flatnonzero(pick >= 0).tolist():
        r = rows[pick[h]]
        out["n0"][h], out["n1"][h], out["w"][h] = int(r[3]), int(r[4]), int(round(r[5] * 32767))


def skin_ties(src, src_tris, pos, tris, near):
    """nearest() for the skin, with ties settled: where several source vertices of different nodes share a position (the Wraith's hatch and gun
    touch the hull at 8 points), the vertex takes the one whose node its triangles agree on: two votes from each other vertex that is no tie, one
    from the source triangle whose centre is nearest the triangle's (a triangle of ties only), so a hand cut triangle never spans two bones (a
    Halo vehicle triangle is always one node; tools/assets/blender_cut_vehicle.py checks the source)."""
    at = {}
    for i, p in enumerate(np.round(src["p"], 4).tolist()):
        at.setdefault(tuple(p), []).append(i)
    ties = {}
    for j, p in enumerate(np.round(pos, 4).tolist()):
        c = at.get(tuple(p))
        if c and len({int(src["n0"][i]) for i in c}) > 1:
            ties[j] = c
    if not ties:
        return near
    near = near.copy()
    t = np.asarray(tris).reshape(-1, 3)
    st = np.asarray(src_tris).reshape(-1, 3)
    centres = src["p"][st].mean(1)
    for j, cands in ties.items():
        votes = {}
        for tri in t[(t == j).any(1)]:
            for w in tri:
                if w != j and w not in ties:
                    n0 = int(src["n0"][near[w]])
                    votes[n0] = votes.get(n0, 0) + 2
            k = int(((centres - pos[tri].mean(0)) ** 2).sum(1).argmin())
            n0 = int(src["n0"][st[k][0]])
            votes[n0] = votes.get(n0, 0) + 1
        if votes:
            node = max(votes, key=votes.get)
            pick = next((i for i in cands if int(src["n0"][i]) == node), None)
            if pick is not None:
                near[j] = pick
    return near


def export_root(map_id="a10"):
    """Where export_3d.py writes a map: a10 keeps the flat legacy folder, every other map has its own."""
    return EXPORT if map_id == "a10" else EXPORT / map_id


def import_root(map_id="a10"):
    return IMPORT if map_id == "a10" else IMPORT / map_id


def manifest_path(map_id="a10"):
    return import_root(map_id) / "overrides.json"


def load_manifest(map_id="a10"):
    """-> {"models": {key: {"enabled": bool}}, "bsp": {...}, "textures": {...}} (missing or broken file: empty sections)."""
    out = {sec: {} for sec in KINDS.values()}
    try:
        data = json.loads(manifest_path(map_id).read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return out
    if isinstance(data, dict):
        for sec in out:
            if isinstance(data.get(sec), dict):
                out[sec] = {k: v for k, v in data[sec].items() if isinstance(v, dict)}
    return out


def _section(kind):
    if kind not in KINDS:
        raise ValueError(f"unknown override kind {kind!r} (use model, bsp or texture)")
    return KINDS[kind]


def _write_manifest(map_id, data):
    path = manifest_path(map_id)
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_name(path.name + ".tmp")
    tmp.write_text(json.dumps(data, indent=1, sort_keys=True), encoding="utf-8")
    os.replace(tmp, path)


def set_override(map_id, kind, key, enabled):
    """Write the manifest entry (atomic replace)."""
    sec = _section(kind)
    data = load_manifest(map_id)
    data[sec][key] = {"enabled": bool(enabled)}
    _write_manifest(map_id, data)


def override_enabled(map_id, kind, key, default=False):
    """A manifest entry decides; an item without one keeps `default` (legacy: the file exists -> it applies)."""
    entry = load_manifest(map_id)[_section(kind)].get(key)
    return bool(entry.get("enabled", default)) if entry is not None else bool(default)


def model_file(map_id, key):
    return import_root(map_id) / key / f"{key.split('/')[-1]}.obj"


def bsp_file(map_id, short):
    return import_root(map_id) / "level" / short / f"{short}.obj"


def texture_file(map_id, name):
    return import_root(map_id) / "textures" / f"{name}.png"


def override_file(map_id, kind, key):
    _section(kind)
    return {"model": model_file, "bsp": bsp_file, "texture": texture_file}[kind](map_id, key)


def texture_override_path(map_id, name):
    f = texture_file(map_id, name)
    return f if f.exists() and override_enabled(map_id, "texture", name, True) else None


def import_files(map_id, kind, key, src, enable=True):
    """Copy the artist's file into import_root(map_id) (never touches export/ or assets_build/) and record the manifest entry."""
    _section(kind)
    src = Path(src)
    if not src.is_file():
        raise ValueError(f"file not found: {src}")
    dest = override_file(map_id, kind, key)
    convert = None
    if kind == "texture":
        from PIL import Image
        try:
            with Image.open(src) as im:
                im.load()
                if im.format != "PNG":
                    convert = im.convert("RGBA")
        except Exception as e:  # noqa: BLE001
            raise ValueError(f"{src.name} is not a readable image: {e}") from None
    else:
        try:
            objs = parse_obj(src, MODEL_RE if kind == "model" else CHUNK_RE)
        except Exception as e:  # noqa: BLE001
            raise ValueError(f"{src.name} is not a readable OBJ: {e}") from None
        if not objs:
            want = "G<n>_P<n>" if kind == "model" else "C<n>_M<n>"
            raise ValueError(f"{src.name} has no {want} objects with faces (keep the exported object names)")
    dest.parent.mkdir(parents=True, exist_ok=True)
    if convert is not None:
        convert.save(dest, "PNG")
    elif src.resolve() != dest.resolve():
        shutil.copyfile(src, dest)
    if kind != "texture":
        mtl = src.with_suffix(".mtl")   # keeps the material links when the user reopens the imported copy
        if mtl.is_file() and mtl.resolve() != dest.with_suffix(".mtl").resolve():
            shutil.copyfile(mtl, dest.with_suffix(".mtl"))
    set_override(map_id, kind, key, enable)
    return dest


def clear_override(map_id, kind, key, delete_file=False):
    """Disable the override (the imported file stays) or delete the imported file, its .mtl, its <name>.skin.json blend sidecar and its manifest entry."""
    sec = _section(kind)
    if not delete_file:
        set_override(map_id, kind, key, False)
        return
    f = override_file(map_id, kind, key)
    for g in (f, f.with_suffix(".mtl"), skin_blend_file(f), cut_rules_file(f)):   # a sidecar left behind would stop the next build (check_skin_rows: no vertex)
        if g.exists():
            g.unlink()
    data = load_manifest(map_id)
    if data[sec].pop(key, None) is not None:
        _write_manifest(map_id, data)


def apply_command(map_id, kind, key, tag_index=None):
    """argv (python = sys.executable, run from ht.ROOT) that rebuilds one item into assets_build/<map_id>."""
    _section(kind)
    tools = str(ht.ROOT / "tools" / "assets")
    if kind == "bsp":
        return [sys.executable, f"{tools}/convert_bsp.py", "--map", map_id, "--bsp", key]
    if tag_index is None:
        raise ValueError(f"{kind} apply needs the tag index")
    flags = []
    try:   # a map with scripted vehicles converts models and bitmaps with --vehicle-lod (build_map.py)
        import build_map
        if build_map.has_vehicles(map_id):
            flags = ["--vehicle-lod"]
    except Exception:  # noqa: BLE001
        pass
    script, opt = ("convert_models.py", "--only-model") if kind == "model" else ("convert_bitmaps.py", "--only-tag")
    return [sys.executable, f"{tools}/{script}", "--map", map_id, opt, str(int(tag_index)), *flags]


def far_recipe_file(f):
    """The recipe beside a far OBJ: <name>_far.obj -> <name>_far.recipe.json (far_recipe.py).
    When it exists the far mesh is rebuilt from it and the model's own near part, and the OBJ is
    not read."""
    return f.with_name(f.stem + ".recipe.json")


def rebuild_far_recipe(m, n, path):
    """(v, vt, vn, groups) of a far recipe, as parse_obj_groups gives them for an OBJ."""
    import convert_models as cm
    import far_recipe
    recipe = far_recipe.load(path)
    src = recipe["source"]
    part = n["geometries"][src["geometry"]]["parts"][src["part"]]
    near_v, near_tris = cm.read_part(m, part)
    try:
        return far_recipe.rebuild(near_v, near_tris, recipe)
    except far_recipe.RecipeRefused as e:
        raise ImportMaterialError(f"{path.name}: {e}") from e


def model_far_file(map_id, key):
    """The far-only hand cut of a model (tools/assets/blender_cut_vehicle.py): convert_models draws it for the far geometry alone."""
    return import_root(map_id) / key / f"{key.split('/')[-1]}_far.obj"


def model_arena_file(map_id, key):
    """The arena-tier hand cut of a prop (OUTPOST / FIREFIGHT, convert_models.py ARENA_PAK): written to models_a.pak only, models.pak keeps Halo's mesh."""
    return import_root(map_id) / key / f"{key.split('/')[-1]}_arena.obj"


def model_xfar_file(map_id, key):
    """The far-far hand cut of a prop (convert_models.py XFAR_PAK): written to models_x.pak only, models.pak keeps Halo's mesh. Her low-poly rocks name no G<n>_P<n> part: the file is part 0 of geometry 0."""
    return import_root(map_id) / key / f"{key.split('/')[-1]}_xfar.obj"


# Hand cuts that exist under a map's import root but must NOT apply there yet: map id -> model keys. 2026-10-30: a10's x10 cutscenes stay
# byte-identical while a perf regression is investigated, so the red point light cut (c10's, also written to the flat a10 root) waits; the c10 copy
# applies (c10's c_storage_large, approved 2026-10-30 and re-exported with fixed UVs, is released: its tag is on c10 only). A held key reads as
# "no file" (model_overrides returns {} for every variant), whatever the manifest says. Remove a key to release it.
HELD_CUTS = {"a10": frozenset({"scenery/red_point_light", "devices/door_small"})}   # door_small: a10's own door small is another model (2 shaders, cryo glass); held all the same


# weld(values=True) for every model cut except on these maps: a10's models stay byte-identical (2026-10-30, x10 perf regression hunt)
VALUE_WELD_OFF = frozenset({"a10"})


def cut_held(map_id, key):
    return key in HELD_CUTS.get(map_id, ())


def cut_rules_file(f):
    """The cut rules sidecar of one OBJ: <name>.obj -> <name>.cut.json (likewise _far / _xfar / _arena): {"drop": ["G<n>_P<n>", ...],
    "two_sided": ["G<n>_P<n>", ...]}.  drop: an original part the cut LEAVES OUT (a part missing from the OBJ otherwise keeps Halo's own part);
    two_sided: an OBJ part whose shader this model draws without back-face culling (the shader record's two sided bit, this model only)."""
    return f.with_name(f.stem + ".cut.json")


def load_cut_rules(f):
    """-> {"drop": set of (g, p), "two_sided": set of (g, p)} from the OBJ's cut.json; both empty without one.  ValueError for a format fault."""
    path = cut_rules_file(f)
    out = {"drop": set(), "two_sided": set()}
    if not path.exists():
        return out
    try:
        doc = json.loads(path.read_text(encoding="utf-8"))
    except ValueError as e:
        raise ValueError(f"{path.name}: not valid JSON ({e})") from None
    if not isinstance(doc, dict) or set(doc) - set(out):
        raise ValueError(f"{path.name}: must be an object with only the keys {sorted(out)}")
    for k, rows in doc.items():
        if not isinstance(rows, list):
            raise ValueError(f"{path.name} {k}: must be a list of part names (G<n>_P<n>)")
        for name in rows:
            mt = MODEL_RE.fullmatch(name) if isinstance(name, str) else None
            if not mt:
                raise ValueError(f"{path.name} {k}: {name!r} is not a part name (G<n>_P<n>)")
            out[k].add((int(mt.group(1)), int(mt.group(2))))
    return out


def drop_part(v, tris):
    """The override of a part a cut leaves out (cut.json "drop"): convert_models.py parts_of stores nothing for it."""
    return v[:0], []


drop_part.dropped = True


def model_overrides(m, tag, names, map_id="a10", far=False, arena=False, xfar=False):
    """Overrides {(geometry, part): callable(v, tris) -> (v, tris)} for one `mode` tag, from import/3d/<dir>/<name>.obj (far: <name>_far.obj,
    the far version only; the same manifest entry switches both).  A HELD_CUTS key gives {}.  The OBJ's cut.json (cut_rules_file) may drop
    original parts (drop_part, attribute `dropped`) and make an imported part's shader two sided (the callable's attribute `two_sided`)."""
    d = names[tag.index]
    f = model_xfar_file(map_id, d) if xfar else model_arena_file(map_id, d) if arena else model_far_file(map_id, d) if far else model_file(map_id, d)
    recipe = far_recipe_file(f) if far else None
    has_recipe = recipe is not None and recipe.exists()
    has_source = f.exists() or has_recipe
    if cut_held(map_id, d) or not has_source or not override_enabled(map_id, "model", d, True):
        return {}
    n = tag.node
    us, vs = n["base map u scale"] or 1.0, n["base map v scale"] or 1.0
    res = {}
    if has_recipe:
        v, vt, vn, groups = rebuild_far_recipe(m, n, recipe)
    else:
        v, vt, vn, groups = parse_obj_groups(f)
    resolved = resolve_parts(n, f, groups, xfar)
    parts = original_parts(n)
    blends = load_skin_blends(f)
    rules = load_cut_rules(f)
    value_weld = map_id not in VALUE_WELD_OFF   # weld equal corners by value (weld values=True); a10 stays as baked
    parsed, rows, problems = {}, [], []
    for key, grs in resolved.items():
        parsed[key] = dict(v=v, vt=vt, vn=vn, faces=[face for g in grs for face in g["faces"]])
    for (gi, pi) in sorted(set(blends) - set(parsed)):
        problems.append(f"{skin_blend_file(f).name}: G{gi}_P{pi} is not a part of {f.name} (a typo, or that part is not in the OBJ)")
    for (gi, pi) in sorted(rules["drop"]):
        if (gi, pi) not in parts:
            problems.append(f"{cut_rules_file(f).name}: drop G{gi}_P{pi}, which the original model does not have")
        elif (gi, pi) in parsed:
            problems.append(f"{cut_rules_file(f).name}: drop G{gi}_P{pi}, but {f.name} has that part (leave it out of the OBJ or out of drop)")
    for (gi, pi) in sorted(rules["two_sided"] - set(parsed)):
        problems.append(f"{cut_rules_file(f).name}: two_sided G{gi}_P{pi} is not a part of {f.name}")
    for (gi, pi), obj in sorted(parsed.items()):
        wpos, wuv, _, wtris, wvi = weld(obj, with_vi=True, values=value_weld)
        if (gi, pi) in blends:
            try:
                check_skin_rows(wpos, blends[(gi, pi)], len(n["nodes"]), f"{skin_blend_file(f).name} G{gi}_P{pi}", mesh_pieces(wtris, wvi))
            except ValueError as e:
                problems.append(str(e))
        if len(wtris):
            row, bad = check_part(m, n, (gi, pi), parts[(gi, pi)], wpos, wuv, wtris, f)
            if (gi, pi) in rules["two_sided"]:
                row["two_sided"] = True
            rows.append(row)
            problems += bad
    for (gi, pi) in sorted(rules["drop"] & set(parts) - set(parsed)):
        rows.append(dict(part=f"G{gi}_P{pi}", shader=parts[(gi, pi)][1], bitmap=None, dropped=True, triangles=0, vertices=0))
    if problems:
        raise ImportMaterialError("; ".join(problems))
    REPORTS[(map_id, tag.index, "xfar" if xfar else "arena" if arena else "far" if far else "model")] = rows
    if rows:
        print(f"  import/3d {tag.index} {d}: part -> shader (bitmap) -> triangles / UV range" + (" (xfar: one rock for every permutation)" if xfar else ""))
        for r in rows:
            print(f"    {r['part']} -> {r['shader'] or '?'} ({r['bitmap'] or 'no base map'}) -> {r['triangles']} triangles, UV {r.get('uv')}" + (" tiled past the original" if r.get("tiled") else ""))
    for (gi, pi), obj in parsed.items():
        pos, uv, nrm, tris, vi = weld(obj, with_vi=True, values=value_weld)
        pieces = mesh_pieces(tris, vi) if (gi, pi) in blends else None
        if not len(tris):
            continue
        if uv is not None:
            uv, _ = fit_uv(uv, us, vs, f"{f.name}: G{gi}_P{pi}")
        if len(pos) > 65535:
            raise ValueError(f"{f}: G{gi}_P{pi} has {len(pos)} vertices (max 65535 per part)")

        def build(v, old_tris, pos=pos, uv=uv, nrm=nrm, tris=tris, gi=gi, pi=pi, pieces=pieces):   # gi / pi bound per part: a late bound loop variable gave every part the LAST part's sidecar rows
            out = np.zeros(len(pos), v.dtype)
            out["p"] = pos
            near = skin_ties(v, old_tris, pos, tris, nearest(v["p"], pos))
            for k in ("n0", "n1", "w"):
                out[k] = v[k][near]
            if (gi, pi) in blends:
                skin_blends(out, pos, blends[(gi, pi)], f"{skin_blend_file(f).name} G{gi}_P{pi}", pieces)
            if nrm is not None:
                nl = np.linalg.norm(nrm, axis=1, keepdims=True)
                out["n"] = np.clip(np.rint(nrm / np.where(nl > 0, nl, 1) * 127), -127, 127).astype(np.int8)
            else:
                out["n"] = v["n"][near]
            if uv is not None:   # fit_uv has already moved the part by whole tiles into the stored range (check_part reported it), so the clip below never bites
                out["uv"] = np.clip(np.rint(np.stack([uv[:, 0] / us, (1.0 - uv[:, 1]) / vs], -1) * 32767), -32768, 32767).astype(np.int16)
            else:
                out["uv"] = v["uv"][near]
            return out, [int(i) for i in tris.reshape(-1)]
        build.skin_blended = (gi, pi) in blends   # convert_models.py blended_exempt: a part with sidecar rows is never decimated again
        build.two_sided = (gi, pi) in rules["two_sided"]   # convert_models.py: this part's shader is drawn two sided in this model
        res[(gi, pi)] = build
    for key in sorted(rules["drop"] & set(parts) - set(parsed)):
        res[key] = drop_part
    if res:
        print(f"  import/3d: {d}: {len(res)} part(s) replaced{' (far version)' if far else ''}")
    return res


def bsp_overrides(short, map_id="a10"):
    """Overrides {(cluster, material): callable(v, idx) -> (v, idx)} for one sbsp from import/3d/level/<short>/<short>.obj."""
    f = bsp_file(map_id, short)
    if not f.exists() or not override_enabled(map_id, "bsp", short, True):
        return {}
    res = {}
    for (ci, mi), obj in parse_obj(f, CHUNK_RE).items():
        pos, uv, _, tris = weld(obj, use_vn=False)
        if not len(tris):
            continue
        if len(pos) > 65535:
            raise ValueError(f"{f}: C{ci}_M{mi} has {len(pos)} vertices (max 65535 per chunk)")

        def build(v, idx, pos=pos, uv=uv, tris=tris):
            out = np.ones((len(pos), 10), np.float32)
            near = nearest(v[:, :3], pos)
            out[:] = v[near]
            out[:, :3] = pos
            if uv is not None:
                out[:, 3] = uv[:, 0]
                out[:, 4] = 1.0 - uv[:, 1]
            return out, tris.astype(np.int64)
        res[(ci, mi)] = build
    if res:
        print(f"  import/3d: level/{short}: {len(res)} chunk(s) replaced")
    return res


def main(argv):
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    m = ht.load_map(name)
    names = model_names(m.find("mode"))
    root = import_root(name)
    files = sorted(root.rglob("*.obj")) if root.exists() else []
    print(f"{len(files)} obj file(s) in {root}")
    known = {f"{d}/{d.split('/')[-1]}.obj" for d in names.values()}
    scn = m.find("scnr")[0].node
    known |= {f"level/{e['structure bsp'].path.split(chr(92))[-1]}/{e['structure bsp'].path.split(chr(92))[-1]}.obj"
              for e in scn["structure bsps"]}
    for f in files:
        rel = f.relative_to(root).as_posix()
        held = cut_held(name, rel.rsplit("/", 1)[0])
        print(("  HELD    " if held else "  ok      " if rel in known else "  UNKNOWN ") + rel + (" (HELD_CUTS: not applied on this map)" if held else ""))


if __name__ == "__main__":
    main(sys.argv[1:])
