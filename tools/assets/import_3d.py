#!/usr/bin/env python3
"""Hand-decimated geometry from import/3d/ -> overrides for convert_models.py / convert_bsp.py.

  python tools/assets/import_3d.py [--map a10]      # dry run: report which files match which model/bsp

Layout (same as export/3d/, written by export_3d.py; copy the artist's files over, same relative paths):
  import/3d/<category>/<name>/<name>.obj    model; objects are named G<geometry>_P<part> (keep the names!)
  import/3d/level/<bsp>/<bsp>.obj           BSP;   objects are named C<cluster>_M<material>
Everything not present in import/ (or any object that is missing/empty in a file) keeps the automatic conversion.
convert_models.py / convert_bsp.py call model_overrides() / bsp_overrides() themselves; --no-import disables it.
Models: skinning (bone indices + weights) is copied from the nearest original vertex of the same part, normals from the
OBJ (or the nearest original vertex when the file has none). BSP: baked lightmap colour and lightmap UVs come from the
nearest original vertex of the same chunk, so keep each chunk's outline (borders shared with neighbour chunks) intact.
"""
import re
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht  # noqa: E402

IMPORT = ht.ROOT / "import" / "3d"
EXPORT = ht.ROOT / "export" / "3d"
MODEL_RE = re.compile(r"G(\d+)_P(\d+)")
CHUNK_RE = re.compile(r"C(\d+)_M(\d+)")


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


def parse_obj(path, key_re):
    """-> {(a, b): dict(v=(N,3), vt=(N,2)|None, vn=(N,3)|None, tris=[(vi, ti, ni)...])} keyed by the object name groups."""
    v, vt, vn = [], [], []
    objs, cur = {}, None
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
                cur = None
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


def weld(obj, use_vt=True, use_vn=True):
    """Unique (position, uv, normal) corners -> (positions, uvs|None, normals|None, triangle index array)."""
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
    return pos, uv, nrm, np.array(tris, np.int64).reshape(-1, 3)


def nearest(src, dst):
    """For every point of dst the index of the closest point of src (chunked brute force)."""
    out = np.zeros(len(dst), np.int64)
    if not len(src):
        return out
    for i in range(0, len(dst), 512):
        d = ((dst[i:i + 512, None, :] - src[None, :, :]) ** 2).sum(-1)
        out[i:i + 512] = d.argmin(1)
    return out


def model_overrides(m, tag, names):
    """Overrides {(geometry, part): callable(v, tris) -> (v, tris)} for one `mode` tag, from import/3d/<dir>/<name>.obj."""
    d = names[tag.index]
    f = IMPORT / d / f"{d.split('/')[-1]}.obj"
    if not f.exists():
        return {}
    n = tag.node
    us, vs = n["base map u scale"] or 1.0, n["base map v scale"] or 1.0
    res = {}
    for (gi, pi), obj in parse_obj(f, MODEL_RE).items():
        pos, uv, nrm, tris = weld(obj)
        if not len(tris):
            continue
        if len(pos) > 65535:
            raise ValueError(f"{f}: G{gi}_P{pi} has {len(pos)} vertices (max 65535 per part)")

        def build(v, old_tris, pos=pos, uv=uv, nrm=nrm, tris=tris):
            out = np.zeros(len(pos), v.dtype)
            out["p"] = pos
            near = nearest(v["p"], pos)
            for k in ("n0", "n1", "w"):
                out[k] = v[k][near]
            if nrm is not None:
                nl = np.linalg.norm(nrm, axis=1, keepdims=True)
                out["n"] = np.clip(np.rint(nrm / np.where(nl > 0, nl, 1) * 127), -127, 127).astype(np.int8)
            else:
                out["n"] = v["n"][near]
            if uv is not None:
                out["uv"] = np.clip(np.rint(np.stack([uv[:, 0] / us, (1.0 - uv[:, 1]) / vs], -1) * 32767), -32768, 32767).astype(np.int16)
            else:
                out["uv"] = v["uv"][near]
            return out, [int(i) for i in tris.reshape(-1)]
        res[(gi, pi)] = build
    if res:
        print(f"  import/3d: {d}: {len(res)} part(s) replaced")
    return res


def bsp_overrides(short):
    """Overrides {(cluster, material): callable(v, idx) -> (v, idx)} for one sbsp from import/3d/level/<short>/<short>.obj."""
    f = IMPORT / "level" / short / f"{short}.obj"
    if not f.exists():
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
    files = sorted(IMPORT.rglob("*.obj")) if IMPORT.exists() else []
    print(f"{len(files)} obj file(s) in {IMPORT}")
    known = {f"{d}/{d.split('/')[-1]}.obj" for d in names.values()}
    scn = m.find("scnr")[0].node
    known |= {f"level/{e['structure bsp'].path.split(chr(92))[-1]}/{e['structure bsp'].path.split(chr(92))[-1]}.obj"
              for e in scn["structure bsps"]}
    for f in files:
        rel = f.relative_to(IMPORT).as_posix()
        print(("  ok      " if rel in known else "  UNKNOWN ") + rel)


if __name__ == "__main__":
    main(sys.argv[1:])
