"""A far mesh stored as a recipe over the model's own near part, rebuilt at bake time.

The repo never holds a mesh made from game data. A recipe holds only numbers that mean nothing
without the user's own disc: for each far vertex the near vertex it starts from and a small offset,
for each far UV and each far corner normal the near vertex whose value it starts from and an offset,
and the far triangles as (vertex, UV, normal) indices into those lists. Corners that share a vertex
but not a normal (a hard edge) stay split. The near part comes from the map at bake time, so the
rebuild needs the disc; a recipe for a different near part (another stamp) is refused.

An offset is a whole number of FIXED_STEP units (2**-FIXED_BITS). Every rebuilt value is
float32(base + offset * FIXED_STEP) in float64 (0 when within ZERO_SNAP of it), so a recipe made
from a float32 mesh rebuilds every value of that mesh exactly: make() checks it before it returns.

  make(near_v, near_tris, positions, faces, ...) -> recipe dict (positions float32 (N, 3), faces
      [[(vertex, uv, normal) x 3], ...] with UVs and normals as float32 values)
  rebuild(near_v, near_tris, recipe) -> (v, vt, vn, groups), the same shape as
      import_3d.parse_obj_groups gives for an OBJ file
  source_stamp(near_v, near_tris) -> sha1 hex of the near part

UVs follow the OBJ convention of export_3d.py: u = stored u / 32767 * u scale, v = 1 - stored v /
32767 * v scale.
"""
from __future__ import annotations

import hashlib
import json
from pathlib import Path

import numpy as np

VERSION = 2
FIXED_BITS = 40
FIXED_STEP = 2.0 ** -FIXED_BITS
UV_FIXED = 32767.0
NORMAL_FIXED = 127.0
CORNER_WORDS = 3       # a face corner: vertex, UV, normal
ZERO_SNAP = 1e-9       # world units: a rebuilt coordinate this close to 0 is 0 (a far vertex
                       # flattened onto z = 0 sits on near vertices about 2e-13 off it)
ANCHOR_RADIUS = 0.05   # world units: a UV anchor is picked among near rows this close to the corner


class RecipeRefused(ValueError):
    """The recipe does not fit the near part on this disc, or is malformed."""


def source_stamp(near_v, near_tris):
    """sha1 over the near positions (little-endian float32 xyz) then the triangle list (uint32)."""
    h = hashlib.sha1()
    h.update(np.ascontiguousarray(near_v["p"], "<f4").tobytes())
    h.update(np.asarray(near_tris, "<u4").tobytes())
    return h.hexdigest()


def near_uvs(near_v, u_scale, v_scale):
    """The near rows' UVs as export_3d.py writes them, in float64."""
    uv = near_v["uv"].astype(np.float64) / UV_FIXED
    return np.stack([uv[:, 0] * u_scale, 1.0 - uv[:, 1] * v_scale], 1)


def _offsets(target, base):
    """Whole FIXED_STEP units from base to target (both float64 arrays)."""
    return np.rint((target - base) / FIXED_STEP).astype(np.int64)


def _apply(base, offsets):
    out = base + offsets.astype(np.float64) * FIXED_STEP
    out[np.abs(out) < ZERO_SNAP] = 0.0
    return out.astype(np.float32)


def _corner_list(faces, slot):
    """The distinct values of one corner slot (1 UV, 2 normal) as float32 rows, the first vertex
    each was seen on, and per face corner its index in that list."""
    values, first, index_of = [], [], {}
    per_face = []
    for face in faces:
        row = []
        for corner in face:
            key = tuple(np.asarray(corner[slot], np.float32).tolist())
            if key not in index_of:
                index_of[key] = len(values)
                values.append(key)
                first.append(int(corner[0]))
            row.append(index_of[key])
        per_face.append(row)
    return np.array(values, np.float32), first, per_face


def _anchored(values, first, dist, base):
    """[[near row, offsets...]] per value: the row nearest in value among the near rows within
    ANCHOR_RADIUS of the vertex the value was first seen on."""
    out = []
    for value, vertex in zip(values.astype(np.float64), first):
        close = np.flatnonzero(dist[vertex] <= max(ANCHOR_RADIUS, dist[vertex].min()))
        row = int(close[np.abs(base[close] - value).sum(1).argmin()])
        out.append([row] + [int(x) for x in _offsets(value, base[row])])
    return out


def near_normals(near_v):
    """The near rows' normals as read_part stores them (int8 / 127), in float64."""
    return near_v["n"].astype(np.float64) / NORMAL_FIXED


def make(near_v, near_tris, positions, faces, u_scale=1.0, v_scale=1.0, source=None,
         name="G0_P0", material=""):
    """A recipe that rebuilds positions, UVs, normals and faces exactly (see module doc). faces:
    [[(vertex, uv, normal) x 3], ...] with UVs and normals as float32 values."""
    pos = np.asarray(positions, np.float32)
    near_p = near_v["p"].astype(np.float64)
    pos64 = pos.astype(np.float64)
    dist = np.linalg.norm(pos64[:, None, :] - near_p[None], axis=2)
    anchor = dist.argmin(1)
    pos_off = _offsets(pos64, near_p[anchor])
    uvs, uv_first, uv_of = _corner_list(faces, 1)
    nrms, nrm_first, nrm_of = _corner_list(faces, 2)
    corners = []
    for face, uv_row, nrm_row in zip(faces, uv_of, nrm_of):
        corners.append([c for k in range(3) for c in (int(face[k][0]), uv_row[k], nrm_row[k])])
    recipe = dict(
        version=VERSION,
        source=dict(source or {}, vertices=len(near_v), triangles=len(near_tris) // 3,
                    sha1=source_stamp(near_v, near_tris)),
        fixed_bits=FIXED_BITS,
        uv_scale=[u_scale, v_scale],
        object=name,
        material=material,
        positions=[[int(a)] + [int(x) for x in o] for a, o in zip(anchor, pos_off)],
        uvs=_anchored(uvs, uv_first, dist, near_uvs(near_v, u_scale, v_scale)),
        normals=_anchored(nrms, nrm_first, dist, near_normals(near_v)),
        faces=corners,
    )
    v, vt, vn, _ = rebuild(near_v, near_tris, recipe)
    if not np.array_equal(v, pos):
        raise RecipeRefused("positions do not rebuild exactly")
    if not np.array_equal(vt, uvs):
        raise RecipeRefused("UVs do not rebuild exactly")
    if not np.array_equal(vn, nrms):
        raise RecipeRefused("normals do not rebuild exactly")
    return recipe


def check(recipe, near_v, near_tris):
    """Refuses a malformed recipe or one made for another near part."""
    if recipe.get("version") != VERSION or recipe.get("fixed_bits") != FIXED_BITS:
        raise RecipeRefused("unknown recipe version")
    if recipe["source"].get("sha1") != source_stamp(near_v, near_tris):
        raise RecipeRefused("the near part on this disc is not the one the recipe was made from")
    rows = len(near_v)
    for key in ("positions", "uvs", "normals"):
        if any(not 0 <= r[0] < rows for r in recipe[key]):
            raise RecipeRefused(f"a {key} anchor is outside the near part")
    counts = (len(recipe["positions"]), len(recipe["uvs"]), len(recipe["normals"]))
    for f in recipe["faces"]:
        if len(f) != CORNER_WORDS * 3:
            raise RecipeRefused("a face is not three (vertex, uv, normal) corners")
        if any(not 0 <= f[i] < counts[i % CORNER_WORDS] for i in range(len(f))):
            raise RecipeRefused("a face index is outside the recipe")


def rebuild(near_v, near_tris, recipe):
    """-> (v, vt, vn, groups) as import_3d.parse_obj_groups gives them for an OBJ with normals."""
    check(recipe, near_v, near_tris)
    pos = np.asarray(recipe["positions"], np.int64).reshape(-1, 4)
    v = _apply(near_v["p"].astype(np.float64)[pos[:, 0]], pos[:, 1:])
    uvs = np.asarray(recipe["uvs"], np.int64).reshape(-1, 3)
    vt = _apply(near_uvs(near_v, *recipe["uv_scale"])[uvs[:, 0]], uvs[:, 1:])
    nrm = np.asarray(recipe["normals"], np.int64).reshape(-1, 4)
    vn = _apply(near_normals(near_v)[nrm[:, 0]], nrm[:, 1:])
    faces = [tuple(tuple(f[k:k + CORNER_WORDS]) for k in range(0, len(f), CORNER_WORDS))
             for f in recipe["faces"]]
    groups = [dict(name=recipe["object"], mat=recipe["material"], faces=faces)]
    return v, vt, vn, groups


def load(path):
    return json.loads(Path(path).read_text())


def write(path, recipe):
    """One line per vertex, UV and face, so a diff of two recipes stays readable."""
    head = {k: recipe[k] for k in recipe if k not in ("positions", "uvs", "normals", "faces")}
    body = json.dumps(head, indent=1)[:-2]
    lines = [body + ","]
    for key in ("positions", "uvs", "normals", "faces"):
        rows = ",\n  ".join(json.dumps(r) for r in recipe[key])
        lines.append(f' "{key}": [\n  {rows}\n ]' + ("," if key != "faces" else ""))
    Path(path).write_text("\n".join(lines) + "\n}\n", newline="\n")
