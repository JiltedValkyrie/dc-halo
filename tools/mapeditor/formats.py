"""Binary readers for the Dreamcast asset formats the editor shows.

Every layout here is the one the converters write (and src/ reads); the field offsets are copied from
tools/assets/convert_models.py (DCMD), convert_bsp.py (DCBS), convert_bitmaps.py (DCBM + PVR textures),
bake_impostors.py (DCIP/DCIM), bake_scripted_impostors.py (DCSP/DCIA), build_cinematics.py (DCCI) and
convert_placements.py (DCPL). Where a converter module already has a reader or an encoder it is imported, not copied:
bake_impostors.parse_dcmd's vertex layout, skin_pose, read_anims, convert_bitmaps' twiddle order. The idle clip is picked HERE
(find_idle, a port of src/anim.c anim_find_idle): bake_impostors.graph_world still matches exact names only.

numpy only. Halo world space: right-handed, +Z up, 1 unit = 10 feet.
"""
import json
import math
import struct
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np

from . import ensure_asset_tools

ensure_asset_tools()
import bake_impostors as bi  # noqa: E402  (VDT, mat_from, read_anims, pose, skin_pose, graph_world, EXCLUDE, HEADER)
import convert_bitmaps as cbm  # noqa: E402  (twiddle_order, FMT_*, F_* flags)

PART_CINEMATIC_ONLY = 0x8000
SHADER_KINDS = ("opaque", "alpha", "additive", "alpha_tested", "glass", "multiply")
NO_BITMAP = 0xFFFFFFFF
GRAPH_KEY = bi.GRAPH_KEY


# --------------------------------------------------------------------------------------------------------------- paks
class _Blob(bytes):
    """A pak's bytes in memory, with the close() the readers call on an mmap."""
    def close(self):
        pass


def _map_file(path):
    """The whole file read into memory, the handle closed at once. Not an mmap: on Windows a mapping keeps the file locked, so a game build
    (build_map.py --map a10 profile-bake rewrites models.pak and the other paks, also from the editor's own Build button) failed with Errno 22 while
    the editor was open. The a10 paks are about 60 MB together; F5 (reload) picks up rebuilt ones."""
    with open(path, "rb") as f:
        return _Blob(f.read())


class Pak:
    """A memory-mapped 'magic | count | count x {key u32, offset u32, size u32}' archive (DCMP, DCIP, DCSP, DCAP)."""

    def __init__(self, path, magic):
        self.path = Path(path)
        self._map = _map_file(self.path)
        if self._map[:4] != magic:
            self.close()
            raise ValueError(f"{self.path.name}: expected {magic!r}, found {bytes(self._map[:4])!r}")
        count = struct.unpack_from("<I", self._map, 4)[0]
        size = len(self._map)
        if count > 65536 or 8 + 12 * count > size:
            self.close()
            raise ValueError(f"{self.path.name}: invalid index")
        self.index = {}
        for i in range(count):
            key, off, length = struct.unpack_from("<III", self._map, 8 + 12 * i)
            if off > size or length > size - off:
                self.close()
                raise ValueError(f"{self.path.name}: entry {key} outside the file")
            self.index[key] = (off, length)

    def keys(self):
        return self.index.keys()

    def __contains__(self, key):
        return key in self.index

    def __getitem__(self, key):
        off, length = self.index[key]
        return bytes(self._map[off:off + length])

    def size_of(self, key):
        return self.index[key][1]

    def close(self):
        try:
            self._map.close()
        except Exception:  # noqa: BLE001
            pass


class TagPak:
    """tags.pak ('DCTG' | count | count x {tag u32, class 4s (reversed), start u32, size u32})."""

    def __init__(self, path):
        self.path = Path(path)
        self._map = _map_file(self.path)
        if self._map[:4] != b"DCTG":
            self.close()
            raise ValueError("tags.pak is not a DCTG pack")
        self.rows = {}
        for i in range(struct.unpack_from("<I", self._map, 4)[0]):
            tag, cls, start, size = struct.unpack_from("<I4sII", self._map, 8 + 16 * i)
            self.rows[tag] = (bytes(cls[::-1]).decode("latin-1"), start, size)

    def cls(self, tag):
        row = self.rows.get(tag)
        return row[0] if row else None

    def read(self, tag, offset, length):
        cls, start, size = self.rows[tag]
        if offset + length > size:
            raise ValueError("read past the tag")
        return bytes(self._map[start + offset:start + offset + length])

    def close(self):
        try:
            self._map.close()
        except Exception:  # noqa: BLE001
            pass


# Object.model dependency: schema offset 40 + 12 (tag id) in the packed tag, verified against halotags' Invader schema.
OBJECT_MODEL_OFFSET = 52
OBJECT_CLASSES = ("scen", "bipd", "vehi", "eqip", "weap", "mach", "ctrl", "lifi")


def object_model_tag(tags, object_tag):
    """The models.pak tag an object tag (scen/bipd/vehi/...) draws, or None."""
    cls = tags.cls(object_tag)
    if cls not in OBJECT_CLASSES:
        return None
    try:
        return struct.unpack("<I", tags.read(object_tag, OBJECT_MODEL_OFFSET, 4))[0] & 0xFFFF
    except (ValueError, KeyError):
        return None


# ---------------------------------------------------------------------------------------------------------- Halo maths
def opence_rotation(yaw, pitch, roll):
    """3x3 model-to-world matrix of OpenCE matrix4x3_rotation_from_angles (source/math/matrix_math.c:656-686).

    The C matrix rows n[0], n[1], n[2] are the forward, left and up vectors and matrix4x3_transform_point
    (matrix_math.c:762-781) is p' = x*forward + y*left + z*up, so the returned matrix has forward/left/up as COLUMNS and
    `M @ (x, y, z)` is the world offset. NOT src/level.c rotation() (known mismatch)."""
    cr, sr = math.cos(roll), math.sin(roll)
    cp, sp = math.cos(pitch), math.sin(pitch)
    cy, sy = math.cos(yaw), math.sin(yaw)
    forward = (cy * cp, sy * cr - cy * sp * sr, cy * sp * cr + sy * sr)
    left = (-(sy * cp), sy * sp * sr + cy * cr, cy * sr - sy * sp * cr)
    up = (-sp, -(cp * sr), cp * cr)
    return np.array([forward, left, up], np.float64).T


def rotation_to_angles(m):
    """Inverse of opence_rotation (matrix4x3_rotation_to_angles, matrix_math.c:688-712). -> (yaw, pitch, roll)."""
    n = np.asarray(m, np.float64)[:3, :3].T   # rows forward, left, up
    pitch = -math.asin(max(-1.0, min(1.0, n[2][0])))
    cp = math.cos(pitch)
    if cp > 0.0001:
        return (math.atan2(-n[1][0] / cp, n[0][0] / cp), pitch, math.atan2(-n[2][1] / cp, n[2][2] / cp))
    return (math.atan2(n[0][1], n[1][1]), pitch, 0.0)


def forward_up(yaw, pitch, roll):
    """vectors3d_from_euler_angles3d (real_math.c): the camera/forward and up unit vectors of an orientation."""
    m = opence_rotation(yaw, pitch, roll)
    return m[:, 0].copy(), m[:, 2].copy()


# ------------------------------------------------------------------------------------------------------------ DCMD
@dataclass
class Dcmd:
    """A parsed DCMD blob (convert_models.py doc), every section as numpy / python rows."""
    nodes: list            # (parent, tx, ty, tz, qx, qy, qz, qw)
    node_links: list       # (child, sibling)
    regions: list          # (name, first_perm, perm_count)
    perms: list            # (name, lod0, lod1, first_marker, marker_count, flags, variant)
    markers: list          # (name, node, (qx,qy,qz,qw), (tx,ty,tz))
    shaders: list          # (shader_tag, permutation, kind, base_bitmap, flags)
    geoms: list            # (first_part, part_count)
    parts: list            # (shader, flags, first_vertex, vertex_count, first_index, index_count, centroid)
    verts: np.ndarray      # bake_impostors.VDT
    indices: np.ndarray    # uint16
    uscale: float
    vscale: float
    version: int
    details: list = field(default_factory=list)   # v2, one per shader: (bitmap_tag, su, sv, far_sq, func, mask, flags)


def dcmd_tiers(b):
    """The detail tiers of a DCMD blob (see Catalog.model_tiers): a frozenset of 'super low', 'low', 'medium', 'high', 'super high'.
    The tier table is src/model_tier.h model_tier_table: @88 offset, @92 rows (low 16 bits, = permutations) | geometries per row (bits
    16-23, 0 = the two of a hands row) | MODEL_TIER_LADDER (0x100 << 16: a 20 byte head, else 8 with geometries); per row s16 each."""
    d = parse_dcmd_blob(b)
    near = any(p[1] >= 0 for p in d.perms)
    far = any(p[2] >= 0 and p[2] != p[1] for p in d.perms)
    tiers = set()
    if len(b) >= 96:
        off, count = struct.unpack_from("<II", b, 88)
        rows, flags = count & 0xFFFF, count >> 16
        words = flags & 0xFF
        head = (20 if flags & 0x100 else 8) if words else 0
        if words == 3 and rows == len(d.perms) and off >= 96 and off + head + 6 * rows <= len(b):
            for r in range(rows):
                balanced, fidelity, xtreme = struct.unpack_from("<3h", b, off + head + 6 * r)
                tiers.update(name for name, g in (("medium", balanced), ("high", fidelity), ("super high", xtreme)) if g >= 0)
            tiers.update(name for name, ok in (("super low", far), ("low", near)) if ok)
            return frozenset(tiers)
    tiers.update(name for name, ok in (("high", near), ("low", far)) if ok)
    return frozenset(tiers)


DCMD_DETAIL = struct.Struct("<I3fBBH")   # convert_models.DETAIL_ENTRY
DCMD_DETAIL_ELIGIBLE = 1


def _cstr(raw):
    return raw.split(b"\0")[0].decode("latin-1")


def parse_dcmd_blob(b):
    if b[:4] != b"DCMD":
        raise ValueError("not a DCMD blob")
    nodes, markers, regions, perms, shaders, geoms, parts, version = struct.unpack_from("<8H", b, 4)
    vcount, icount = struct.unpack_from("<II", b, 20)
    uscale, vscale = struct.unpack_from("<2f", b, 28)
    off = struct.unpack_from("<9I", b, 36)
    node_rows, links = [], []
    for i in range(nodes):
        parent, child, sibling = struct.unpack_from("<hhh", b, off[0] + 44 * i)
        node_rows.append((parent, *struct.unpack_from("<3f4f", b, off[0] + 44 * i + 8)))
        links.append((child, sibling))
    region_rows = []
    for r in range(regions):
        base = off[1] + 40 * r
        first, count = struct.unpack_from("<HH", b, base + 32)
        region_rows.append((_cstr(b[base:base + 32]), first, count))
    perm_rows = []
    for p in range(perms):
        base = off[2] + 48 * p
        lod0, lod1, fm, mc = struct.unpack_from("<hhHH", b, base + 32)
        flags = struct.unpack_from("<I", b, base + 40)[0]
        variant = struct.unpack_from("<h", b, base + 44)[0]
        perm_rows.append((_cstr(b[base:base + 32]), lod0, lod1, fm, mc, flags, variant))
    marker_rows = []
    for m in range(markers):
        base = off[3] + 68 * m
        node = struct.unpack_from("<h", b, base + 32)[0]
        marker_rows.append((_cstr(b[base:base + 32]), node, struct.unpack_from("<4f", b, base + 36),
                            struct.unpack_from("<3f", b, base + 52)))
    shader_rows = [struct.unpack_from("<IHHII", b, off[4] + 16 * i) for i in range(shaders)]
    geom_rows = [struct.unpack_from("<HH", b, off[5] + 8 * i) for i in range(geoms)]
    part_rows = []
    for q in range(parts):
        base = off[6] + 40 * q
        shader, flags, fv, nv, fi, ni = struct.unpack_from("<hHIIII", b, base)
        part_rows.append((shader, flags, fv, nv, fi, ni, struct.unpack_from("<3f", b, base + 24)))
    verts = np.frombuffer(b, dtype=bi.VDT, count=vcount, offset=off[7]) if vcount else np.zeros(0, bi.VDT)
    indices = np.frombuffer(b, dtype="<u2", count=icount, offset=off[8]) if icount else np.zeros(0, "<u2")
    details = []
    if version >= 2:   # detail table after the indices (convert_models.py doc); v1 blobs (custom models) have none
        detail_off, detail_count = struct.unpack_from("<II", b, 72)
        if detail_count != shaders or detail_off < off[8] + 2 * icount or detail_off + DCMD_DETAIL.size * detail_count > len(b):
            raise ValueError("DCMD detail table out of bounds")
        details = [DCMD_DETAIL.unpack_from(b, detail_off + DCMD_DETAIL.size * i) for i in range(detail_count)]
    return Dcmd(node_rows, links, region_rows, perm_rows, marker_rows, shader_rows, geom_rows, part_rows, verts, indices,
                uscale, vscale, version, details)


ENV_RECORD = struct.Struct("<IHH3ff3fffffI")   # env_reflect.ENV_ENTRY, 56 B per shader


def parse_dcmd_env(b):
    """The env (reflection) table of a DCMD blob (header @80 env_off, @84 env_count = shaders; convert_models.py): one
    row per shader, None for a shader without a record (cube tag 0xFFFFFFFF or not eligible), else
    {cube, flags, mapping, min_level}. [] when the blob has no table (no shader of the model reflects)."""
    if b[:4] != b"DCMD" or len(b) < 88:
        raise ValueError("not a DCMD blob")
    shaders = struct.unpack_from("<8H", b, 4)[4]
    off, count = struct.unpack_from("<II", b, 80)
    if not off or not count:
        return []
    if count != shaders or off < 96 or off + ENV_RECORD.size * count > len(b):
        raise ValueError("DCMD env table out of bounds")
    rows = []
    for i in range(count):
        v = ENV_RECORD.unpack_from(b, off + ENV_RECORD.size * i)
        eligible = v[0] != NO_BITMAP and (v[1] & 1)
        rows.append({"cube": v[0], "flags": v[1], "mapping": v[2], "min_level": (v[14] & 255) or 1} if eligible else None)   # ext bits 8..31: a ring sheen's mask tag (ring_sheen.py)
    return rows


def region_permutation(d, region, variant):
    """level.c region_permutation (src/level.c:1857-1874, OpenCE objects.c object_select_random_region_permutations_by_variant):
    an object without a variant keeps the region's first permutation; with one, the first permutation of that variant not
    flagged 'cannot be chosen randomly', else of variant 0, else the first. -> permutation index or None."""
    _, first, count = d.regions[region]
    if not count or first >= len(d.perms):
        return None
    if variant <= 0:
        return first
    want = variant
    while want >= 0:
        for k in range(first, min(first + count, len(d.perms))):
            flags, v = d.perms[k][5], d.perms[k][6]
            if not (flags & 1) and v == want:
                return k
        want = 0 if want else -1
    return first


def select_geometry(d, variant=0, lod=0, cinematic=False):
    """The parts level.c draw_regions draws (src/level.c:1939-1979): per region one permutation's geometry at `lod`
    (lod0 near, else the other), every part with a valid shader, cinematic-only parts only when `cinematic`.
    -> list of dicts {region, region_name, perm, perm_name, geom, shader, part, flags, first_vertex, vertex_count, tris
    (N,3 int64 absolute vertex indices)}"""
    out = []
    vcount = len(d.verts)
    for r, (rname, first, count) in enumerate(d.regions):
        perm = region_permutation(d, r, variant)
        if perm is None:
            continue
        pname, lod0, lod1 = d.perms[perm][:3]
        g = (lod0, lod1)[lod]
        g = g if g >= 0 else (lod0, lod1)[1 - lod]
        if g < 0 or g >= len(d.geoms):
            continue
        first_part, part_count = d.geoms[g]
        for q in range(part_count):
            if first_part + q >= len(d.parts):
                break
            shader, flags, fv, nv, fi, ni, _ = d.parts[first_part + q]
            if not (0 <= shader < len(d.shaders)) or fv + nv > vcount:
                continue
            if flags & PART_CINEMATIC_ONLY and not cinematic:
                continue
            idx = d.indices[fi:fi + ni]
            idx = idx[: len(idx) - len(idx) % 3].reshape(-1, 3).astype(np.int64)
            idx = idx[(idx < nv).all(1)]
            if not len(idx):
                continue
            out.append(dict(region=r, region_name=rname, perm=perm, perm_name=pname, geom=g, shader=shader,
                            part=first_part + q, flags=flags, first_vertex=fv, vertex_count=nv, tris=idx + fv))
    return out


def vertex_normals_from_faces(positions, tris):
    """Area-weighted vertex normals for blobs whose stored normals are empty."""
    n = np.zeros_like(positions, dtype=np.float64)
    p = positions.astype(np.float64)
    f = np.cross(p[tris[:, 1]] - p[tris[:, 0]], p[tris[:, 2]] - p[tris[:, 0]])
    for k in range(3):
        np.add.at(n, tris[:, k], f)
    length = np.linalg.norm(n, axis=1, keepdims=True)
    return np.where(length > 1e-12, n / np.maximum(length, 1e-12), np.array([0.0, 0.0, 1.0]))


# anim.c anim_find_idle (src/anim.c:65-77): the names tried in this order, each by find_name_or_permutation
IDLE_NAMES = ("stand pistol idle", "stand rifle idle", "alert pistol idle", "alert rifle idle", "stand unarmed idle",
              "alert unarmed idle", "first-person idle")
ANIM_NAME_CAP = 32            # anim.c entry_t.name


def find_name_or_permutation(names, target):
    """src/anim.c:40-58 over a list of animation names: the exact name (first 31 characters, anim_find), else a '<name>%N'
    permutation, preferring '%0' (the first other one if there is no '%0'). -> index or -1."""
    for i, n in enumerate(names):
        if n[:31] == target[:31]:
            return i
    if len(target) + 2 >= ANIM_NAME_CAP:
        return -1
    first = -1
    for i, n in enumerate(names):
        if not n.startswith(target) or len(n) <= len(target) or n[len(target)] != "%":
            continue
        digit = len(target) + 1
        if digit >= len(n) or not "0" <= n[digit] <= "9":
            continue
        while digit < ANIM_NAME_CAP and digit < len(n) and "0" <= n[digit] <= "9":
            digit += 1
        if digit == ANIM_NAME_CAP or digit < len(n):
            continue
        if first < 0:
            first = i
        if digit == len(target) + 2 and n[len(target) + 1] == "0":
            return i
    return first


def find_idle(entries):
    """src/anim.c anim_find_idle over [(name, frames), ...]: -> the index of the clip level.c poses a placement with, or None.
    bake_impostors.graph_world matched exact names only, which picked a vehicle-passenger clip for the grunt."""
    names = [e[0] for e in entries]
    for target in IDLE_NAMES:
        i = find_name_or_permutation(names, target)
        if i >= 0:
            return i
    return next((i for i, (name, frames) in enumerate(entries) if "idle" in name and frames > 1), None)


def graph_world(graph):
    """Frame 0 of the graph's idle clip (find_idle, then anim_orient_base / anim_world as bake_impostors.graph_world) -> world
    matrices, or None without an idle clip."""
    nn, na = struct.unpack_from("<HH", graph, 4)
    parents = struct.unpack_from("<%dh" % nn, graph, 64)
    table = 64 + ((nn * 2 + 3) & ~3)
    entries, offsets = [], []
    for i in range(na):
        name, frames, loop, nxt, kind, offset = struct.unpack_from("<32sHHhHI", graph, table + 48 * i)
        entries.append((name.split(b"\0")[0].decode("latin-1"), frames))
        offsets.append(offset)
    pick = find_idle(entries)
    if pick is None:
        return None
    flags_at = offsets[pick]
    flags = graph[flags_at:flags_at + nn]
    defaults = flags_at + ((nn + 3) & ~3)
    frame = defaults + nn * 20
    world = []
    for n in range(nn):
        q = np.array(struct.unpack_from("<4h", graph, defaults + 20 * n)) / 32767.0
        t = np.array(struct.unpack_from("<3f", graph, defaults + 20 * n + 8))
        if flags[n] & 1:
            q = np.array(struct.unpack_from("<4h", graph, frame)) / 32767.0
            frame += 8
        if flags[n] & 2:
            t = np.array(struct.unpack_from("<3f", graph, frame))
            frame += 12
        local = bi.mat_from(q, t)
        p = parents[n]
        world.append(world[p] @ local if n and 0 <= p < n else local)
    return world


WORLD_RELATIVE_SPARE = 0x4000   # src/anim.c anim_world_relative: DCN2 clip entry spare word, bit 14 alone (convert_anims.py; OpenCE model_animation_definitions.h:34 world_relative)


def graph_idle_world_relative(graph):
    """True when the graph's idle clip (find_idle, as graph_world) is world relative (#288): its node 0 is already in WORLD space, so the placement's position and facing are
    NOT applied on top (OpenCE objects.c object_compute_node_matrices skips the object's position and facing in the node matrix; the port draws such an actor with a zero
    position, src/level.c cinematic_models). False without an idle clip."""
    nn, na = struct.unpack_from("<HH", graph, 4)
    table = 64 + ((nn * 2 + 3) & ~3)
    entries, spares = [], []
    for i in range(na):
        name, frames = struct.unpack_from("<32sH", graph, table + 48 * i)
        entries.append((name.split(b"\0")[0].decode("latin-1"), frames))
        spares.append(struct.unpack_from("<H", graph, table + 48 * i + 46)[0])
    pick = find_idle(entries)
    return pick is not None and (spares[pick] & 0xC000) == WORLD_RELATIVE_SPARE


def idle_world_relative(tag, anims):
    """graph_idle_world_relative for a model tag's rig (DCAR -> graph); False without a rig."""
    rig = anims.get(tag) if anims else None
    if not rig or rig[:4] != b"DCAR":
        return False
    antr, count = struct.unpack_from("<IH", rig, 4)
    graph = anims.get(GRAPH_KEY | antr)
    return bool(graph) and graph_idle_world_relative(graph)


def idle_pose(d, tag, anims):
    """Skin the bind vertices the way level.c poses a placement (frame 0 of anim_find_idle, rig_skin).
    -> (positions float64 (V,3), normals float64 (V,3) unnormalised, posed bool)."""
    nodes = list(d.nodes)
    model = {"nodes": nodes, "verts": d.verts, "p": d.verts["p"].astype(np.float64), "n": d.verts["n"].astype(np.float64)}
    before = model["p"].copy()
    rig = anims.get(tag) if anims else None
    if rig and rig[:4] == b"DCAR":
        antr, count = struct.unpack_from("<IH", rig, 4)
        graph = anims.get(GRAPH_KEY | antr)
        world = graph_world(graph) if graph and count == len(nodes) else None
        if world is not None:
            bi.skin_pose(model, world, rig[12:12 + count])
    posed = not np.array_equal(before, model["p"])
    return model["p"], model["n"], posed


def bind_world(nodes):
    """(N,4,4) bind-pose world matrices of the node tree (anim.c mat_from along the parent chain)."""
    world = []
    for parent, tx, ty, tz, qx, qy, qz, qw in nodes:
        local = bi.mat_from((qx, qy, qz, qw), (tx, ty, tz))
        world.append(world[parent] @ local if 0 <= parent < len(world) else local)
    return np.array(world) if world else np.zeros((0, 4, 4))


def idle_node_world(tag, nodes, anims):
    """Per node world matrix in the idle pose (graph world[mapping[node]]), bind where a node has no mapping; None
    without a rig. Used for marker/attachment maths."""
    rig = anims.get(tag) if anims else None
    if not rig or rig[:4] != b"DCAR":
        return None
    antr, count = struct.unpack_from("<IH", rig, 4)
    graph = anims.get(GRAPH_KEY | antr)
    if not graph or count != len(nodes):
        return None
    world = graph_world(graph)
    if world is None:
        return None
    mapping = rig[12:12 + count]
    bind = bind_world(nodes)
    out = bind.copy()
    for i in range(count):
        if mapping[i] != 255 and mapping[i] < len(world):
            out[i] = world[mapping[i]]
    return out


# ---------------------------------------------------------------------------------------------------- PVR textures
_FORMATS = {0: "ARGB1555", 1: "RGB565", 2: "ARGB4444", 4: "PAL8"}


def _unpack_pixels(px, fmt):
    px = px.astype(np.uint16)
    out = np.zeros(px.shape + (4,), np.uint8)

    def expand(v, bits):
        v = v.astype(np.uint32)
        return ((v << (8 - bits)) | (v >> (2 * bits - 8))).astype(np.uint8)

    if fmt == cbm.FMT_565:
        out[..., 0] = expand((px >> 11) & 31, 5)
        out[..., 1] = expand((px >> 5) & 63, 6)
        out[..., 2] = expand(px & 31, 5)
        out[..., 3] = 255
    elif fmt == cbm.FMT_1555:
        out[..., 3] = np.where(px >> 15, 255, 0)
        out[..., 0] = expand((px >> 10) & 31, 5)
        out[..., 1] = expand((px >> 5) & 31, 5)
        out[..., 2] = expand(px & 31, 5)
    elif fmt == cbm.FMT_4444:
        out[..., 3] = ((px >> 12) & 15) * 17
        out[..., 0] = ((px >> 8) & 15) * 17
        out[..., 1] = ((px >> 4) & 15) * 17
        out[..., 2] = (px & 15) * 17
    else:
        raise ValueError(f"unknown pixel format {fmt}")
    return out


def decode_pvr(data, side, fmt, flags, mips, height=0):
    """Base level of a PowerVR texture as the converters write it (convert_bitmaps.py header: x on odd bits twiddle,
    VQ = 2 KB codebook of 256 x 2x2 texels then one index byte per 2x2 block, mip chain smallest first).
    height: a rectangle's rows (sky, single level, a row or column of twiddled squares); 0 = square.
    -> RGBA uint8 (height or side, side, 4)."""
    twiddled, vq, mipped = bool(flags & cbm.F_TWIDDLE), bool(flags & cbm.F_VQ), bool(flags & cbm.F_MIPS)
    if fmt == cbm.FMT_PAL8:   # #405: its own palette, one level
        return cbm.pal8_decode(data, side)
    if vq:
        book = np.frombuffer(data, "<u2", 1024).reshape(256, 4)
        h = height or side
        bw, bh = side // 2, h // 2
        start = 2048
        if mipped:   # the chain is stored smallest first: skip every level below the base
            start += sum(max(1, (side >> k) // 2) ** 2 for k in range(1, max(mips, 1)))
        index = np.frombuffer(data, np.uint8, bw * bh, start)
        if twiddled:
            t, lin = cbm.twiddle_order(bw, bh)
            plain = np.empty(bw * bh, np.uint8)
            plain[lin] = index[t]
            index = plain
        blocks = book[index].reshape(bh, bw, 4)
        px = np.empty((h, side), np.uint16)
        px[0::2, 0::2] = blocks[..., 0]
        px[1::2, 0::2] = blocks[..., 1]
        px[0::2, 1::2] = blocks[..., 2]
        px[1::2, 1::2] = blocks[..., 3]
    else:
        h = height or side
        raw = np.frombuffer(data, "<u2", side * h, len(data) - side * h * 2)
        if twiddled:
            t, lin = cbm.twiddle_order(side, h)
            px = np.empty(side * h, np.uint16)
            px[lin] = raw[t]
            px = px.reshape(h, side)
        else:
            px = raw.reshape(h, side).copy()
    return _unpack_pixels(px, fmt)


@dataclass
class BitmapEntry:
    tag: int
    offset: int
    size: int
    width: int
    height: int
    side: int
    fmt: int
    flags: int
    mips: int
    index: int
    rows: int = 0   # a rectangle's texture rows (sky); 0 = square side x side


class BitmapPak:
    """bitmaps.pak ('DCBM' | count | count x 32 B entries): entries per tag in bitmap-data order."""

    def __init__(self, path):
        self.path = Path(path)
        self._map = _map_file(self.path)
        if self._map[:4] != b"DCBM":
            self.close()
            raise ValueError("bitmaps.pak is not a DCBM pack")
        self.entries = {}
        for i in range(struct.unpack_from("<I", self._map, 4)[0]):
            tag, off, size, w, h, side, fmt, flags, mips, idx, rows = struct.unpack_from("<IIIHHHBBBBH", self._map, 8 + 32 * i)
            self.entries[(tag, idx)] = BitmapEntry(tag, off, size, w, h, side, fmt, flags, mips, idx, rows)

    def has(self, tag, index=0):
        return (tag, index) in self.entries

    def decode(self, tag, index=0):
        e = self.entries.get((tag, index))
        if e is None:
            return None
        return decode_pvr(bytes(self._map[e.offset:e.offset + e.size]), e.side, e.fmt, e.flags, e.mips, e.rows)

    def close(self):
        try:
            self._map.close()
        except Exception:  # noqa: BLE001
            pass


# --------------------------------------------------------------------------------------------------- impostor cards
@dataclass
class Dcim:
    """A parsed DCIM atlas blob (bake_impostors.py docstring)."""
    cels: int
    side: int
    grid: int
    fmt: int
    flags: int
    mips: int
    half: float
    radius: float
    cutoff0: float
    centre: np.ndarray        # (3,) model space
    directions: np.ndarray    # (cels,3) toward the camera, model space
    right: np.ndarray         # (cels,3)
    up: np.ndarray            # (cels,3)
    texture: bytes
    bytes: int = 0

    def atlas(self):
        return decode_pvr(self.texture, self.side, self.fmt, self.flags, self.mips)


def parse_dcim(blob):
    if blob[:4] != b"DCIM":
        raise ValueError("not a DCIM blob")
    (_, version, cels, side, grid, fmt, flags, mips, _pad, half, radius, cutoff0, cx, cy, cz, tex_off,
     tex_size) = bi.HEADER.unpack_from(blob, 0)
    if version != 1 or not cels or tex_off + tex_size > len(blob):
        raise ValueError("invalid DCIM header")
    table = np.frombuffer(blob, "<f4", cels * 9, bi.HEADER.size).reshape(cels, 9)
    return Dcim(cels, side, grid, fmt, flags, mips, half, radius, cutoff0, np.array([cx, cy, cz], np.float64),
                table[:, 0:3].astype(np.float64), table[:, 3:6].astype(np.float64), table[:, 6:9].astype(np.float64),
                blob[tex_off:tex_off + tex_size], len(blob))


def encode_atlas_for_test(rgba):
    """Round-trip helper for the tests: the same encoder bake_impostors.bake uses (VQ + twiddle + mips) -> (blob bytes,
    side, flags, mips). Exact when the image has <= 256 distinct 2x2 blocks per the converter's k-means."""
    from PIL import Image
    side = rgba.shape[0]
    levels = cbm.mip_chain(Image.fromarray(rgba, "RGBA"), side)
    px = [cbm.pack_pixels(np.asarray(lv), cbm.FMT_1555) for lv in levels]
    return cbm.vq_encode(px, cbm.FMT_1555), side, cbm.F_TWIDDLE | cbm.F_VQ | cbm.F_MIPS, len(levels)


DCIA_HEADER = struct.Struct("<4s4H5I")


def parse_dcia_header(blob):
    """Scripted animated-card blob header (bake_scripted_impostors.py): frames, poses, views + section offsets + CRCs."""
    if blob[:4] != b"DCIA":
        raise ValueError("not a DCIA blob")
    _, frames, poses, views, _pad, atlas_at, roots_at, poses_at, graph_crc, model_crc = DCIA_HEADER.unpack_from(blob, 0)
    return dict(frames=frames, poses=poses, views=views, atlas_at=atlas_at, roots_at=roots_at, poses_at=poses_at,
                graph_crc=graph_crc, model_crc=model_crc)


# ----------------------------------------------------------------------------------------------------------- DCBS
BSP_VERTEX = np.dtype([("p", "<f4", 3), ("uv", "<f4", 2), ("lm", "<f4", 2), ("argb", "<u4")])
BSP_CHUNK = np.dtype([("cluster", "<u2"), ("material", "<u2"), ("first_index", "<u4"), ("index_count", "<u4"),
                      ("first_vertex", "<u4"), ("vertex_count", "<u4"), ("lo", "<f4", 3), ("hi", "<f4", 3), ("pad", "<u4")])
BSP_MATERIAL = np.dtype([("shader", "<u4"), ("lightmap", "<i2"), ("flags", "<u2"), ("base", "<u4"), ("kind", "<u2"),
                         ("two_sided", "<u2")])
# DCBS v5 side blob (convert_bsp.py layout): per material 2 layers {bitmap_tag u32 (0xFFFFFFFF none), scale_u, scale_v,
# far_sq f32, func u32}; low func bits are the OpenCE detail function; bit 31 marks Dreamcast P8 bump relief. Layer 0 is
# primary/secondary detail or the fallback, layer 1 micro. Read-only here: the editor never writes DCBS.
BSP_DETAIL_LAYER = np.dtype([("bitmap", "<u4"), ("scale", "<f4", 2), ("far_sq", "<f4"), ("func", "<u4")])


@dataclass
class Dcb:
    version: int
    lo: np.ndarray
    hi: np.ndarray
    lightmap_tag: int
    start: tuple
    materials: np.ndarray
    clusters: np.ndarray
    chunks: np.ndarray
    vertices: np.ndarray
    indices: np.ndarray      # u16 strip stream, chunk relative
    portal_count: int
    detail_layers: np.ndarray = None   # (materials, 2) BSP_DETAIL_LAYER; all none for v2-4 files
    world_env: np.ndarray = None       # (materials,) BSP_WORLD_ENV; all none for v2-5 files


def read_dcb_detail(data, version, materials):
    """(materials, 2) BSP_DETAIL_LAYER from a DCBS file's bytes: offset / count in the header's spare words at 108 / 112
    (version 5+); every layer none (bitmap 0xFFFFFFFF) for older files or a count that does not match the materials."""
    off, count = struct.unpack_from("<II", data, 108) if version >= 5 and len(data) >= 116 else (0, 0)
    if off and count == materials and off + count * 2 * BSP_DETAIL_LAYER.itemsize <= len(data):
        return np.frombuffer(data, BSP_DETAIL_LAYER, count * 2, off).reshape(count, 2)
    out = np.zeros((materials, 2), BSP_DETAIL_LAYER)
    out["bitmap"] = 0xFFFFFFFF
    return out


# DCBS v6 side blob (convert_bsp.py WORLD_ENV, 40 B per material): cube bitmap tag u32 (0xFFFFFFFF none), perpendicular rgb,
# parallel rgb, perpendicular / parallel brightness f32, flags u32 (1 = reflects).
BSP_WORLD_ENV = np.dtype([("cube", "<u4"), ("perp", "<f4", 3), ("para", "<f4", 3), ("bright", "<f4", 2), ("flags", "<u4")])


def read_dcb_world_env(data, version, materials):
    """(materials,) BSP_WORLD_ENV from a DCBS file's bytes (header @116 offset, @120 count = materials, version 6+); every
    record none for older files or a table that does not fit."""
    off, count = struct.unpack_from("<II", data, 116) if version >= 6 and len(data) >= 124 else (0, 0)
    if off and not off & 3 and count == materials and off + count * BSP_WORLD_ENV.itemsize <= len(data):
        return np.frombuffer(data, BSP_WORLD_ENV, count, off)
    out = np.zeros(materials, BSP_WORLD_ENV)
    out["cube"] = NO_BITMAP
    return out


def read_dcb_world_env_file(path):
    """The world_env records of a .dcb on disk (header + that one table only, not the geometry)."""
    with open(path, "rb") as f:
        head = f.read(128)
        if head[:4] != b"DCBS":
            raise ValueError("not a DCBS file")
        version = struct.unpack_from("<I", head, 4)[0]
        materials = struct.unpack_from("<I", head, 8)[0]
        off, count = struct.unpack_from("<II", head, 116) if version >= 6 else (0, 0)
        if off and not off & 3 and count == materials:
            f.seek(off)
            raw = f.read(count * BSP_WORLD_ENV.itemsize)
            if len(raw) == count * BSP_WORLD_ENV.itemsize:
                return np.frombuffer(raw, BSP_WORLD_ENV, count)
    out = np.zeros(materials, BSP_WORLD_ENV)
    out["cube"] = NO_BITMAP
    return out


def read_dcb_header(f):
    """-> (version, counts, lo, hi, lightmap_tag, offsets, start) from an open file."""
    head = f.read(128)
    if head[:4] != b"DCBS":
        raise ValueError("not a DCBS file")
    version = struct.unpack_from("<I", head, 4)[0]
    counts = struct.unpack_from("<7I", head, 8)
    lo = np.array(struct.unpack_from("<3f", head, 36))
    hi = np.array(struct.unpack_from("<3f", head, 48))
    lm = struct.unpack_from("<I", head, 60)[0]
    offs = struct.unpack_from("<7I", head, 64)
    start = struct.unpack_from("<4f", head, 92)
    return version, counts, lo, hi, lm, offs, start


def read_dcb_chunk_boxes(path):
    """(lo (C,3), hi (C,3)) one AABB per cluster, the union of its chunks (what convert_placements/sfx_areas test placements
    against: sfx_areas.chunk_boxes; chunks are subcluster cells, too small for the 0.5 wu placement test)."""
    with open(path, "rb") as f:
        version, counts, lo, hi, lm, offs, start = read_dcb_header(f)
        f.seek(offs[2])
        chunks = np.frombuffer(f.read(counts[2] * BSP_CHUNK.itemsize), BSP_CHUNK)
    cl = chunks["cluster"]
    ids = np.unique(cl)
    ulo = np.array([chunks["lo"][cl == c].min(0) for c in ids], np.float64).reshape(-1, 3)
    uhi = np.array([chunks["hi"][cl == c].max(0) for c in ids], np.float64).reshape(-1, 3)
    return ulo, uhi


def read_dcb(path):
    data = Path(path).read_bytes()
    with open(path, "rb") as f:
        version, counts, lo, hi, lm, offs, start = read_dcb_header(f)
    nm, nc, nk, nv, ni, npo, npv = counts
    return Dcb(version, lo, hi, lm, start,
               np.frombuffer(data, BSP_MATERIAL, nm, offs[0]),
               np.frombuffer(data, "<u4", nc * 8, offs[1]).reshape(nc, 8) if nc else np.zeros((0, 8), "<u4"),
               np.frombuffer(data, BSP_CHUNK, nk, offs[2]),
               np.frombuffer(data, BSP_VERTEX, nv, offs[3]),
               np.frombuffer(data, "<u2", ni, offs[4]), npo, read_dcb_detail(data, version, nm),
               read_dcb_world_env(data, version, nm))


def dcb_triangles(dcb):
    """Expand every chunk's strip stream into triangles (convert_bsp.py strip_triangles: triangle k of a strip is
    (s[k], s[k+1], s[k+2]), every odd one turned round). -> (indices (T*3,) uint32 absolute vertex ids,
    tri_start (C,), tri_count (C,)) where chunk c owns triangles tri_start[c]..+tri_count[c]."""
    stream = dcb.indices
    starts, lengths, bases, owner = [], [], [], []
    for c, ch in enumerate(dcb.chunks):
        pos, end = int(ch["first_index"]), int(ch["first_index"]) + int(ch["index_count"])
        base = int(ch["first_vertex"])
        while pos < end:
            n = int(stream[pos])
            if n >= 3:
                starts.append(pos + 1)
                lengths.append(n)
                bases.append(base)
                owner.append(c)
            pos += 1 + n
    starts = np.array(starts, np.int64)
    lengths = np.array(lengths, np.int64)
    tris = np.maximum(lengths - 2, 0)
    total = int(tris.sum())
    tri_count = np.bincount(np.array(owner, np.int64), weights=tris, minlength=len(dcb.chunks)).astype(np.int64)
    tri_start = np.concatenate([[0], np.cumsum(tri_count)[:-1]]) if len(tri_count) else np.zeros(0, np.int64)
    if not total:
        return np.zeros(0, np.uint32), tri_start, tri_count
    strip = np.repeat(np.arange(len(starts)), tris)
    first_of = np.cumsum(tris) - tris
    k = np.arange(total) - first_of[strip]
    p = starts[strip] + k
    a, b, c = (stream[p].astype(np.int64), stream[p + 1].astype(np.int64), stream[p + 2].astype(np.int64))
    odd = (k & 1) == 1
    first = np.where(odd, b, a)
    second = np.where(odd, a, b)
    base = np.array(bases, np.int64)[strip]
    out = np.stack([first + base, second + base, c + base], 1).reshape(-1)
    return out.astype(np.uint32), tri_start, tri_count


# ----------------------------------------------------------------------------------------------------------- DCCI
CCI_EVENT = np.dtype([("tick", "<u4"), ("op", "<u4"), ("arg", "<u4"), ("aux", "<u4"), ("v", "<f4", 8)])
HELD_BASE = 0x8000   # build_cinematics.py HELD_BASE, src/cinematic.h CINEMATIC_HELD_BASE
PART_OBJECT_BASE = 0x7000   # build_cinematics.py PART_OBJECT_BASE: objects an effect part makes (x30's blast bolts), no scenario object
OP_BSP, OP_CAMERA, OP_CREATE, OP_DESTROY, OP_MOVE, OP_SCALE, OP_SOUND, OP_MUSIC, OP_MUSIC_STOP, OP_CLEAR = range(1, 11)
OP_SFX, OP_ANIMATION, OP_ATTACH, OP_DETACH, OP_VARIANT, OP_RECORDING, OP_BEAUTIFY, OP_REPRESENTATION = range(11, 19)
OP_PATH = 19         # a biped's baked recorded path from this tick (src/cinematic.c; timeline.py only notes that the actor has one)
OP_OFFSET = 26       # aux 1, value[0..3] dx dy dz wu + yaw radians added to the drawn pose (src/cinematic.c, profile 'offset' / 'yaw_offset')
OP_LOD = 21         # aux 1 high / 2 low: the actor's character LOD (src/cinematic.c, profile actor 'lod')
OP_HERO = 36        # aux 1 force the hero shadow volume on / 2 off (src/cinematic.c actor->shadow_hero, profile actor 'hero'; no timeline state)
OP_NEAR = 23         # cinematic_set_near_clip_distance: v0 the distance, 0 = default (no actor state; timeline.screen_events)
OP_FADE = 24         # fade_in (arg 0) / fade_out (arg 1): aux ticks, v0..v2 the colour (no actor state; timeline.screen_events)
NONE = 0xFFFFFFFF
SCENES = ("x10", "x20", "x30", "x20_handover")   # = cutscene_profiles.SCENES, a10's CINEMATIC_SCENES (tests/test_cinematic.py pins it)
EDITOR_SCENES = SCENES[:3]   # the scenes the editor lists: a10's movies; the x20 handover (a tail scene, a 6 s still shot) is compiled, not edited


@dataclass
class Dcci:
    scenes: list         # (first, count, ticks, start_bsp)
    events: np.ndarray   # CCI_EVENT
    version: int


def parse_dcci(data):
    magic, version, scene_count, event_count, event_size, zero = struct.unpack_from("<4s5I", data, 0)
    if magic != b"DCCI" or event_size != 48 or not 1 <= scene_count <= 8:
        raise ValueError("cinematics.bin is not a DCCI v1 file with 1 .. 8 scenes")
    # the scene's bsp word: its first BSP in the low byte, flags above (src/cinematic.h CINEMATIC_SCENE_BSP / _LOCKED)
    scenes = [(*struct.unpack_from("<3I", data, 24 + 16 * i), struct.unpack_from("<I", data, 36 + 16 * i)[0] & 0xFF) for i in range(scene_count)]
    events = np.frombuffer(data, CCI_EVENT, event_count, 24 + 16 * scene_count)
    return Dcci(scenes, events, version)


# ----------------------------------------------------------------------------------------------------------- DCPL
PL_ROW = np.dtype([("model", "<u4"), ("pos", "<f4", 3), ("rot", "<f4", 3), ("kind", "u1"), ("representation", "u1"),
                   ("cull", "<u2"), ("halo", "u1", 16)])   # bytes 30-31: draw distance in tenths of a wu, 0 = default (cutscene_profiles.CULL_UNIT); bytes 32-47: the halo block (cutscene_profiles.HALO_STRUCT), 48-byte rows
PL_LOD_SHIFT = 2     # byte 29 bits 2-3: character LOD (0 auto, 1 high, 2 low); bits 0-1 the representation
PL_KINDS = ("scenery", "biped", "vehicle", "equipment", "weapon", "machine", "control", "light_fixture")


def parse_dcpl(data):
    """.pl placement rows. Byte 29 bits 0-1 are the representation override (0 default, 1 mesh, 2 card), bits 2-3 the
    character LOD (pl_lod), bytes 30-31 the draw distance."""
    if data[:4] != b"DCPL":
        raise ValueError("not a DCPL file")
    count = struct.unpack_from("<I", data, 4)[0]
    if len(data) != 8 + PL_ROW.itemsize * count:
        raise ValueError("DCPL size mismatch")
    return np.frombuffer(data, PL_ROW, count, 8)


def pl_representation(rows):
    """Byte 29 bits 0-1 of parse_dcpl rows."""
    return rows["representation"] & 3


def pl_lod(rows):
    """Byte 29 bits 2-3 of parse_dcpl rows: 0 auto, 1 high, 2 low."""
    return (rows["representation"] >> PL_LOD_SHIFT) & 3


def load_json(path, default=None):
    try:
        return json.loads(Path(path).read_text(encoding="utf-8"))
    except FileNotFoundError:
        return default
