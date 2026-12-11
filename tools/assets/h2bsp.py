#!/usr/bin/env python3
"""Halo 2 Xbox (cache version 8) multiplayer structure BSP reader for the OUTPOST WAR GAMES maps
(docs/plans/OUTPOST_MISSIONS.md section 5).

  python tools/assets/h2bsp.py <map.map> [...]

Prints one summary per BSP. Maps are found as h2map.find_map does (DCE_H2_MAPS, export/h2/maps).

DEPARTURE, no OpenCE counterpart: OpenCE has no Halo 2. Every layout below is recorded, with its
confidence, in the Halo 2 decomp clone (branch dce-notes) docs/dce_notes/h2_mp_bsp.md and
addresses/h2_mp_bsp.csv. CONFIRMED = a matched decomp function or the retail default.xbe
disassembly AND the data of 10 BSPs (Lockout, Midship, Ivory Tower, Zanzibar,
01b_spacestation); LIKELY = the data is consistent; HYPOTHESIS = guess. Read only: this never
writes a map.

  scnr +0x210 'structure bsps' (0x44): +0 file offset, +4 size, +8 region base,
       +0x10 sbsp ref, +0x18 ltmp ref                                                 CONFIRMED
  region: 0x10 header {size, sbsp address, ltmp address, 'sbsp'};
       address -> file_off + address - base                                           CONFIRMED
  sbsp +0x0C coll materials (0x14), +0x14 collision bsp (0x40), +0x2C surface ranges (8),
       +0x4C triangle refs (8), +0x5C cluster portals (0x24), +0x9C clusters (0xB0),
       +0xA4 materials (0x20, shad ref +0x08), +0x138 instance definitions (0xC8),
       +0x140 instances (0x58)                                                        CONFIRMED
  geometry head (cluster and definition): u16 vertices, triangles, parts;
       +0x28 block info; +0x38 resource block (0x10)                                  CONFIRMED
  part flag 0x8: the indices are a triangle LIST (3 per triangle), not a strip        CONFIRMED
  vertex buffers 0x01 float3 position, 0x18 float2 texcoord,
                 0x1B tangent space (11:11:10 normal)                                 CONFIRMED
                 0x1F lightmap texcoord u16x2 / 32767 (LIKELY),
                 0x02 / 0x19 int16 compressed position / texcoord (LIKELY, bounds order),
                 0x30 incident light direction, 11:11:10 like 0x1B, zero where unlit
                 (LIKELY: on Ivory Tower 401 of 11,158 lit vertices lie within 10 degrees
                 of the sky sun)
  collision 3d node child: bytes 2-4 = BACK, bytes 5-7 = FRONT, 24 bit signed, bit 23 leaf,
       0xFFFFFF = NONE (solid). distance = n . p - d; distance >= 0 takes the SECOND
       (bytes 5-7) child: REVERSE of Halo CE (decomp 0x14a280 matched)                CONFIRMED
"""
from __future__ import annotations

import argparse
import importlib.util
import struct
import sys
from pathlib import Path

import numpy as np

_HERE = Path(__file__).resolve().parent
if "h2map" in sys.modules:
    h2map = sys.modules["h2map"]
else:
    _spec = importlib.util.spec_from_file_location("h2map", _HERE / "h2map.py")
    h2map = importlib.util.module_from_spec(_spec)
    sys.modules["h2map"] = h2map
    _spec.loader.exec_module(h2map)
H2Map = h2map.H2Map
H2Error = h2map.H2Error

SCNR_BSPS = 0x210
SCNR_BSP_ELEM = 0x44
# sbsp block offsets (rel, element size)
SB_COLL_MATERIALS = (0x0C, 0x14)
SB_COLLISION = (0x14, 0x40)
SB_PORTALS = (0x5C, 0x24)
SB_CLUSTERS = (0x9C, 0xB0)
SB_MATERIALS = (0xA4, 0x20)
SB_DEFS = (0x138, 0xC8)
SB_INSTANCES = (0x140, 0x58)
SB_SURFACE_RANGES = (0x2C, 8)
# collision and render bit fields
TRIANGLE_LIST_FLAG = 8
PLANE_FLIP_BIT = 0x8000
PLANE_INDEX_MASK = 0x7FFF
LEAF_INDEX_MASK = 0x7FFFFF
# collision bsp blocks: (name, rel, element size)
COLL = [
    ("nodes3d", 0x00, 8),
    ("planes", 0x08, 16),
    ("leaves", 0x10, 4),
    ("bsp2d_refs", 0x18, 4),
    ("bsp2d_nodes", 0x20, 16),
    ("surfaces", 0x28, 8),
    ("edges", 0x30, 12),
    ("vertices", 0x38, 16),
]
DEF_COLL = 0x70   # an instance definition carries its own collision bsp (same 8 blocks) here
# part types: 0 not drawn, 1 opaque shadow only, 2 opaque shadow casting,
# 3 opaque nonshadowing, 4 transparent, 5 lightmap only (LIKELY, Assembly)
PART_OPAQUE = (1, 2, 3)
PART_TRANSPARENT = (4,)


class Region:
    """One structure BSP's memory region (sbsp + ltmp tag data)."""

    def __init__(self, mp: H2Map, index: int):
        self.mp = mp
        self.m = mp.m
        so = mp.off(next(t for t in mp.tags if t[0] == "scnr")[2])
        n, b = mp.block(so, SCNR_BSPS)
        if not 0 <= index < n:
            raise H2Error(f"bsp {index} of {n}")
        self.count = n
        e = b + SCNR_BSP_ELEM * index
        self.file_off, self.size, self.base = struct.unpack_from("<3I", self.m, e)
        self.sbsp_name = mp.ref_name(struct.unpack_from("<I", self.m, e + 0x14)[0])
        self.ltmp_name = mp.ref_name(struct.unpack_from("<I", self.m, e + 0x1C)[0])
        hsize, sbsp_addr, ltmp_addr, magic = struct.unpack_from("<iIIi", self.m, self.file_off)
        if struct.pack(">i", magic) != b"sbsp":
            raise H2Error(f"bsp {index}: region header magic {magic:#x}")
        self.sbsp = self.off(sbsp_addr)
        self.ltmp = self.off(ltmp_addr) if ltmp_addr else None

    def off(self, addr: int) -> int:
        """File offset of a region address; raises H2Error outside the region."""
        o = self.file_off + addr - self.base
        if not self.file_off <= o < self.file_off + self.size:
            raise H2Error(f"address {addr:#x} outside the bsp region")
        return o

    def block(self, base: int, rel: int):
        """(count, file offset of the first element) of the block at base + rel;
        (0, 0) when empty."""
        n, a = struct.unpack_from("<iI", self.m, base + rel)
        return (n, self.off(a)) if n > 0 else (0, 0)


def incident_dirs(buf):
    """Unit light directions of a 0x30 buffer; zero where the vertex is unlit."""
    raw = buf[:, :4].copy().view("<u4").reshape(-1)
    dirs = h2map.unpack_normal(raw)
    return np.where((raw == 0)[:, None], 0.0, dirs)


def section(rg: Region, sb: int, label: str) -> dict:
    """A geometry section (a cluster at sbsp+0x9C or an instance definition at +0x138) ->
    vertex arrays, triangles and parts.

    Keys: positions (n,3) float64, uv (n,2) or None, lmuv (n,2) in 0..1 or None,
    normals (n,3) or None, tris (m,3) int64, tri_part (m,) part index,
    incident (n,3) light direction when the section has a 0x30 buffer,
    parts [{type, flags, material, start, length}], counts as the section declares them.
    An empty section has positions None."""
    m = rg.m
    mp = rg.mp
    nverts, ntris, nparts = struct.unpack_from("<3H", m, sb)
    klass = struct.unpack_from("<H", m, sb + 0x14)[0]
    lflags = struct.unpack_from("<H", m, sb + 0x26)[0]
    cn, co = rg.block(sb, 0x18)
    bounds = np.array(struct.unpack_from("<14f", m, co), np.float64) if cn else None
    locator, raw_size, header_size, _data = struct.unpack_from("<iIII", m, sb + 0x28)
    out = dict(
        label=label,
        vertices=nverts,
        triangles=ntris,
        part_count=nparts,
        classification=klass,
        lighting_flags=lflags,
        positions=None,
        uv=None,
        lmuv=None,
        normals=None,
        tris=np.zeros((0, 3), np.int64),
        tri_part=np.zeros(0, np.int64),
        parts=[],
        vb_types=[],
    )
    if raw_size == 0 or locator == -1 or nverts == 0:
        # an empty cluster points at one shared 80 B stub ('blkh' + 'blkf', no 'rsrc')
        return out
    raw = mp.raw(locator, raw_size)
    if raw[:4] != b"hklb" or raw[8 + header_size:12 + header_size] != b"crsr":
        raise H2Error(f"{label}: raw block markers missing")
    base = 8 + header_size
    rn, ro = rg.block(sb, 0x38)
    blocks = {}
    buffers = []
    for k in range(rn):
        kind, _u8, _u16, primary, secondary, size, off = struct.unpack_from(
            "<BBhhhII", m, ro + 16 * k)
        data = raw[base + off:base + off + size]
        if kind == 0:
            blocks[primary] = (secondary, data)
        elif kind == 2:
            buffers.append(data)
    descs = blocks.get(0x38, (32, b""))[1]
    vb = {}
    for k in range(len(descs) // 32):
        vtype = descs[32 * k]
        stride = descs[32 * k + 1]
        if k < len(buffers):
            vb[vtype] = np.frombuffer(buffers[k], np.uint8).reshape(-1, stride)
    for t, a in vb.items():
        if a.shape[0] != nverts:
            raise H2Error(
                f"{label}: vertex buffer {t:#x} has {a.shape[0]} rows, the section says {nverts}")
    out["vb_types"] = sorted(vb)

    def ranged(p16, lo_hi):
        """int16 columns mapped into the (lo, hi) ranges of lo_hi."""
        return np.stack([
            lo_hi[2 * a] + (p16[:, a] + 32768.0) / 65535.0 * (lo_hi[2 * a + 1] - lo_hi[2 * a])
            for a in range(p16.shape[1])
        ], -1)

    if 0x01 in vb:
        pos = vb[0x01].copy().view("<f4").reshape(-1, 3).astype(np.float64)
    elif 0x02 in vb and bounds is not None:
        # int16 x3 in the bounds block's position ranges (bounds[0:6]): LIKELY
        pos = ranged(vb[0x02][:, :6].copy().view("<i2").reshape(-1, 3), bounds[0:6])
    else:
        raise H2Error(f"{label}: no position buffer ({sorted(vb)})")
    out["positions"] = pos
    if 0x18 in vb:
        out["uv"] = vb[0x18][:, :8].copy().view("<f4").reshape(-1, 2).astype(np.float64)
    elif 0x19 in vb and bounds is not None:
        # int16 x2 in the uv ranges (bounds[6:10]): LIKELY
        out["uv"] = ranged(vb[0x19][:, :4].copy().view("<i2").reshape(-1, 2), bounds[6:10])
    if 0x1B in vb:
        out["normals"] = h2map.unpack_normal(vb[0x1B][:, :4].copy().view("<u4").reshape(-1))
    if 0x1F in vb:
        lm16 = vb[0x1F][:, :4].copy().view("<u2").reshape(-1, 2)
        out["lmuv"] = lm16.astype(np.float64) / 32767.0
    if 0x30 in vb:
        out["incident"] = incident_dirs(vb[0x30])
    pe, pdata = blocks[0]
    idx = np.frombuffer(blocks[0x20][1], "<u2")
    tris = []
    tri_part = []
    for k in range(len(pdata) // pe):
        ptype, pflags, material, start, length = struct.unpack_from("<hhhHH", pdata, pe * k)
        out["parts"].append(
            dict(type=ptype, flags=pflags, material=material, start=start, length=length))
        s = idx[start:start + length]
        if pflags & TRIANGLE_LIST_FLAG:
            # triangle list (CONFIRMED on every BSP part of 10 BSPs)
            for i in range(0, len(s) - 2, 3):
                tris.append((int(s[i]), int(s[i + 1]), int(s[i + 2])))
                tri_part.append(k)
            continue
        # a strip (not seen in a BSP; kept for completeness)
        for i in range(len(s) - 2):
            if i % 2 == 0:
                a, b, c = (int(s[i]), int(s[i + 1]), int(s[i + 2]))
            else:
                a, b, c = (int(s[i + 1]), int(s[i]), int(s[i + 2]))
            if a != b and b != c and a != c:
                tris.append((a, b, c))
                tri_part.append(k)
    out["tris"] = np.array(tris, np.int64).reshape(-1, 3)
    out["tri_part"] = np.array(tri_part, np.int64)
    if len(tris) != ntris:
        raise H2Error(f"{label}: decoded {len(tris)} triangles, the section says {ntris}")
    return out


def collision(rg: Region, cb: int) -> dict:
    """A collision bsp element (sbsp+0x14, or a definition's +0x70) -> its 8 blocks as numpy
    arrays (see the module doc for the node order)."""
    m = rg.m
    out = {}
    for name, rel, es in COLL:
        n, o = rg.block(cb, rel)
        out[name] = (n, o)
    n, o = out["nodes3d"]
    if n:
        nb = np.frombuffer(m, np.uint8, n * 8, o).reshape(-1, 8)
    else:
        nb = np.zeros((0, 8), np.uint8)
    plane = nb[:, 0:2].copy().view("<i2").reshape(-1).astype(np.int64)

    def child(b):
        """24 bit signed little endian child index."""
        v = (b[:, 0].astype(np.int64)
             | (b[:, 1].astype(np.int64) << 8)
             | (b[:, 2].astype(np.int64) << 16))
        return np.where(v & 0x800000, v - 0x1000000, v)
    back = child(nb[:, 2:5])
    front = child(nb[:, 5:8])
    pn, po = out["planes"]
    if pn:
        planes = np.frombuffer(m, "<f4", pn * 4, po).reshape(-1, 4).astype(np.float64)
    else:
        planes = np.zeros((0, 4))
    vn, vo = out["vertices"]
    if vn:
        verts = np.frombuffer(m, "<f4", vn * 4, vo).reshape(-1, 4)[:, :3].astype(np.float64)
    else:
        verts = np.zeros((0, 3))
    en, eo = out["edges"]
    if en:
        edges = np.frombuffer(m, "<i2", en * 6, eo).reshape(-1, 6).astype(np.int64)
    else:
        edges = np.zeros((0, 6), np.int64)
    sn, so = out["surfaces"]
    if sn:
        surf = np.frombuffer(m, "<i2", sn * 4, so).reshape(-1, 4).astype(np.int64)
    else:
        surf = np.zeros((0, 4), np.int64)
    return dict(
        node_plane=plane,
        node_back=back,
        node_front=front,
        planes=planes,
        verts=verts,
        edges=edges,
        surfaces=surf,
        counts={k: v[0] for k, v in out.items()},
    )


def surface_loops(col: dict):
    """Each collision surface as (vertex index loop, plane vector, surface flags, collision
    material); an open loop is skipped and counted. Returns (loops, open loop count)."""
    max_loop_edges = 64
    edges = col["edges"]
    surf = col["surfaces"]
    planes = col["planes"]
    loops = []
    bad = 0
    for s in range(len(surf)):
        first = int(surf[s, 1])
        loop = []
        e = first
        guard = 0
        while True:
            st, en, fw, rv, left, _right = (int(x) for x in edges[e])
            if left == s:
                loop.append(st)
                e = fw
            else:
                loop.append(en)
                e = rv
            guard += 1
            if e == first or guard > max_loop_edges or e < 0:
                break
        if e != first:
            bad += 1
            continue
        pi = int(surf[s, 0])
        flip = bool(pi & PLANE_FLIP_BIT)
        a, b, c, d = planes[pi & PLANE_INDEX_MASK]
        plane = np.array([-a, -b, -c, -d]) if flip else np.array([a, b, c, d])
        loops.append((loop, plane, int(surf[s, 2]) & 0xFF, int(surf[s, 3])))
    return loops, bad


def point_leaf(col: dict, p) -> int:
    """The bsp3d leaf index holding p, or -1 for NONE (solid / outside).
    Matched decomp 0x14a280: distance = n . p - d, >= 0 takes bytes 5-7."""
    max_depth = 4096
    node = 0
    planes = col["planes"]
    for _ in range(max_depth):
        pl = planes[col["node_plane"][node] & PLANE_INDEX_MASK]
        dist = pl[0] * p[0] + pl[1] * p[1] + pl[2] * p[2] - pl[3]
        c = int(col["node_front"][node] if dist >= 0 else col["node_back"][node])
        if c == -1:
            return -1
        if c < 0:
            return (c & LEAF_INDEX_MASK)
        node = c
    raise H2Error("bsp3d walk did not end")


def point_cluster(b, p) -> int:
    """The cluster holding p (collision leaf -> surface range cluster), or -1 when p is in
    solid / outside."""
    leaf = point_leaf(b.collision, p)
    return -1 if leaf < 0 or leaf >= len(b.leaf_cluster) else int(b.leaf_cluster[leaf])


def instance_transform(m: bytes, off: int):
    """(scale, R rows = forward, left, up, position) of an instance (transform4x3f).
    world = position + scale * (x forward + y left + z up)
    (CONFIRMED: retail 0x10cf80 and orthonormal rotations on 10 BSPs)."""
    scale = struct.unpack_from("<f", m, off)[0]
    f = np.array(struct.unpack_from("<3f", m, off + 4))
    l = np.array(struct.unpack_from("<3f", m, off + 0x10))
    u = np.array(struct.unpack_from("<3f", m, off + 0x1C))
    p = np.array(struct.unpack_from("<3f", m, off + 0x28))
    return scale, np.stack([f, l, u]), p


class Bsp:
    """One structure BSP, decoded: clusters, instance definitions and placements, materials,
    collision, lightmap group."""

    def __init__(self, mp: H2Map, index: int = 0):
        self.mp = mp
        rg = self.rg = Region(mp, index)
        sb = rg.sbsp
        self.name = rg.sbsp_name
        self.checksum = mp.u32(sb + 8)
        self._read_materials(rg, sb)
        cn, co = rg.block(sb, SB_COLLISION[0])
        self.collision = collision(rg, co) if cn else None
        n, o = rg.block(sb, SB_CLUSTERS[0])
        self.clusters = [section(rg, o + 0xB0 * k, f"cluster {k}") for k in range(n)]
        dn, do = rg.block(sb, SB_DEFS[0])
        self.defs = [section(rg, do + 0xC8 * k, f"definition {k}") for k in range(dn)]
        self.def_collision = []
        for k in range(dn):
            # the definition's collision element is the inline 0x40 struct at +0x70
            self.def_collision.append(collision(rg, do + 0xC8 * k + DEF_COLL))
        self._read_instances(rg, sb, dn)
        self._read_leaf_clusters(rg, sb)
        try:
            self.light = Lightmap(self) if rg.ltmp is not None else None
        except H2Error:
            self.light = None
        self._read_portals(rg, sb)

    def _read_materials(self, rg: Region, sb: int):
        """Render shader names and collision material shader names."""
        mp = self.mp
        n, o = rg.block(sb, SB_MATERIALS[0])
        # +0x08 tagref: group u32 then datum
        self.shaders = [mp.ref_name(struct.unpack_from("<I", mp.m, o + 0x20 * k + 0xC)[0])
                        for k in range(n)]
        n, o = rg.block(sb, SB_COLL_MATERIALS[0])
        self.coll_shaders = [mp.ref_name(struct.unpack_from("<I", mp.m, o + 0x14 * k + 0x10)[0])
                             for k in range(n)]

    def _read_instances(self, rg: Region, sb: int, dn: int):
        """Instance placements: definition, scale, rotation rows, position, lightmap policy."""
        mp = self.mp
        inn, io = rg.block(sb, SB_INSTANCES[0])
        self.instances = []
        for k in range(inn):
            ib = io + 0x58 * k
            di = struct.unpack_from("<h", mp.m, ib + 0x34)[0]
            if not 0 <= di < dn:
                raise H2Error(f"instance {k}: definition {di} of {dn}")
            scale, R, P = instance_transform(mp.m, ib)
            policy = struct.unpack_from("<H", mp.m, ib + 0x56)[0]
            self.instances.append(
                dict(definition=di, scale=scale, R=R, position=P, lightmap_policy=policy))

    def _read_leaf_clusters(self, rg: Region, sb: int):
        """leaf -> cluster from sbsp +0x2C surface ranges (8 B: s16 cluster, s16 count,
        s32 first triangle ref), one per collision leaf. CONFIRMED: decomp 0x1e1500
        actor_update_bsp_locations indexes it with the 0x14a280 leaf; data: count = leaves,
        cluster < cluster count."""
        rn, ro = rg.block(sb, SB_SURFACE_RANGES[0])
        if rn:
            ranges = np.frombuffer(self.mp.m, "<i2", rn * 4, ro).reshape(-1, 4)
            self.leaf_cluster = ranges[:, 0].astype(np.int64)
        else:
            self.leaf_cluster = np.zeros(0, np.int64)

    def _read_portals(self, rg: Region, sb: int):
        """Cluster portals: front and back cluster, plane, centre, radius, vertices."""
        mp = self.mp
        pn, po = rg.block(sb, SB_PORTALS[0])
        self.portals = []
        for k in range(pn):
            b = po + 0x24 * k
            front, back, plane = struct.unpack_from("<hhi", mp.m, b)
            centre = struct.unpack_from("<3f", mp.m, b + 8)
            radius = struct.unpack_from("<f", mp.m, b + 0x14)[0]
            vn, vo = rg.block(b, 0x1C)
            if vn:
                verts = np.frombuffer(mp.m, "<f4", vn * 3, vo).reshape(-1, 3).astype(np.float64)
            else:
                verts = np.zeros((0, 3))
            self.portals.append(dict(
                front=front, back=back, plane=plane, centre=centre, radius=radius, vertices=verts))

    def world_triangles(self):
        """Every drawn triangle in world space: yields (positions, tris, material per triangle,
        part type per triangle, source label) for each cluster and each placed instance."""
        for c in self.clusters:
            if c["positions"] is None:
                continue
            yield self._pack(c, c["positions"], c["label"])
        for i, inst in enumerate(self.instances):
            d = self.defs[inst["definition"]]
            if d["positions"] is None:
                continue
            wp = inst["position"] + inst["scale"] * (d["positions"] @ inst["R"])
            yield self._pack(d, wp, f"instance {i} of {d['label']}")

    @staticmethod
    def _pack(s, pos, label):
        pt = np.array([p["type"] for p in s["parts"]], np.int64)
        mat = np.array([p["material"] for p in s["parts"]], np.int64)
        return pos, s["tris"], mat[s["tri_part"]], pt[s["tri_part"]], label


def unswizzle(data: np.ndarray, w: int, h: int) -> np.ndarray:
    """One byte per texel, Xbox swizzle: x and y bits interleave over the shorter side, the
    longer side's higher bits run linearly above (CONFIRMED by the lightmap pages of Lockout:
    the atlas islands come out whole)."""
    bits = min(w, h).bit_length() - 1
    x = np.arange(w)[None, :].repeat(h, 0)
    y = np.arange(h)[:, None].repeat(w, 1)
    off = np.zeros((h, w), np.int64)
    for bit in range(bits):
        off |= ((x >> bit) & 1) << (2 * bit)
        off |= ((y >> bit) & 1) << (2 * bit + 1)
    if w > h:
        off |= (x >> bits) << (2 * bits)
    elif h > w:
        off |= (y >> bits) << (2 * bits)
    return data[off]


class Lightmap:
    """The first lightmap group of a BSP's ltmp (sbsp checksum matched): pages (format 18, P8 +
    group palettes), the (page, palette) of each cluster and of each instance. Layout in the
    Halo 2 clone dce_notes h2_mp_bsp.md section 5."""

    PAGE_FORMAT_P8 = 18
    PAGE_FLAG_SWIZZLED = 8

    def __init__(self, b: "Bsp"):
        rg = b.rg
        mp = b.mp
        gn, go = rg.block(rg.ltmp, 0x80)
        if not gn:
            raise H2Error("ltmp has no lightmap group")
        gb = go
        if mp.u32(gb + 4) != b.checksum:
            raise H2Error("ltmp checksum does not match the sbsp")
        self.mp = mp
        pn, po = rg.block(gb, 0x08)
        self.palettes = np.frombuffer(mp.m, "<u4", 256 * pn, po).reshape(pn, 256)
        bname = mp.ref_name(mp.u32(gb + 0x1C))
        o = mp.tag_offset("bitm", bname)
        self.pages, self.page_base = mp.block(o, 0x44)
        cn, co = rg.block(gb, 0x28)
        self.cluster = self._i16_pairs(co, cn)
        inn, io = rg.block(gb, 0x48)
        self.instance = self._i16_pairs(io, inn)
        self._cache = {}
        self._b = b
        self.bucket_count, self.bucket_base = rg.block(gb, 0x40)
        rn, ro = rg.block(gb, 0x50)
        if rn:
            refs = np.frombuffer(mp.m, "<u2", rn * 6, ro).reshape(-1, 6)
            self.instance_bucket = refs[:, 1].astype(np.int64)
        else:
            self.instance_bucket = np.zeros(0, np.int64)
        self._buckets = {}
        self._offsets = None

    def _i16_pairs(self, off: int, n: int):
        """(n, 2) int64 of n s16 pairs at off; empty (0, 2) when n is 0."""
        if n:
            return np.frombuffer(self.mp.m, "<i2", n * 2, off).reshape(-1, 2).astype(np.int64)
        return np.zeros((0, 2), np.int64)

    def bucket_rgb(self, k: int):
        """(n, 3) uint8: the 3 byte per-vertex colour buffer (the second vertex buffer,
        secondary 1) of geometry bucket k, or None when the bucket has only the 4 byte buffer
        (type 0x30, per-pixel lit geometry). The bucket's raw block is laid out like a render
        section's. CONFIRMED: the sizes equal the summed vertex counts of the instances that name
        the bucket on Lockout, Ivory Tower and Zanzibar. The meaning (a vertex RGB light) is
        LIKELY."""
        if k not in self._buckets:
            rg = self._b.rg
            mp = self.mp
            e = self.bucket_base + 0x38 * k
            loc, size, hs, _ds = struct.unpack_from("<iIII", mp.m, e + 0x0C)
            out = None
            if loc != -1 and size:
                raw = mp.raw(loc, size)
                base = 8 + hs
                rn, ro = rg.block(e, 0x1C)
                for r in range(rn):
                    kind, _a, _b2, _primary, secondary, rsize, roff = struct.unpack_from(
                        "<BBhhhII", mp.m, ro + 16 * r)
                    if kind == 2 and secondary == 1:
                        rgb = raw[base + roff:base + roff + rsize]
                        out = np.frombuffer(rgb, np.uint8).reshape(-1, 3)
            self._buckets[k] = out
        return self._buckets[k]

    def _bucket_or_none(self, bk: int):
        """bucket_rgb(bk) for a bucket index in range, else None."""
        return self.bucket_rgb(bk) if 0 <= bk < self.bucket_count else None

    def _build_offsets(self):
        """Each page-less instance's (bucket, first vertex) in its bucket."""
        b = self._b
        self._offsets = {}
        run = {}
        for i, inst in enumerate(b.instances):
            if (i < len(self.instance) and self.instance[i][0] < 0
                    and i < len(self.instance_bucket)):
                bk = int(self.instance_bucket[i])
                self._offsets[i] = (bk, run.get(bk, 0))
                run[bk] = run.get(bk, 0) + b.defs[inst["definition"]]["vertices"]
        # slack beyond the summed vertex counts leads the bucket (Ivory Tower bucket 0:
        # 7910 vertices for 7904); leading slack beats trailing: edge coherence 0.85 vs 0.56
        for i, (bk, off) in list(self._offsets.items()):
            data = self._bucket_or_none(bk)
            slack = 0
            if data is not None:
                slack = max(0, len(data) - run[bk])
            self._offsets[i] = (bk, off + slack)

    def instance_rgb(self, k: int):
        """(n, 3) 0..1 per-vertex light of instance k (n = its definition's vertex count), or
        None. An instance's run in its bucket starts after the runs of the lower numbered
        instances that name the same bucket and have no lightmap page, after any slack the
        bucket has beyond the summed vertex counts (HYPOTHESIS for the order and the leading
        slack; the totals match exactly on 8 of 9 buckets)."""
        b = self._b
        if self._offsets is None:
            self._build_offsets()
        if k not in self._offsets:
            return None
        bk, off = self._offsets[k]
        data = self._bucket_or_none(bk)
        n = b.defs[b.instances[k]["definition"]]["vertices"]
        if data is None or off + n > len(data):
            return None
        return data[off:off + n].astype(np.float64) / 255.0

    def page(self, k: int):
        """(indices (h, w) uint8, w, h) of page k."""
        if k not in self._cache:
            mp = self.mp
            bb = self.page_base + 0x74 * k
            w, h = struct.unpack_from("<hh", mp.m, bb + 4)
            fmt, flags = struct.unpack_from("<HH", mp.m, bb + 0xC)
            if fmt != self.PAGE_FORMAT_P8 or not flags & self.PAGE_FLAG_SWIZZLED:
                raise H2Error(
                    f"lightmap page {k}: format {fmt} flags {flags:#x}, not the P8 swizzled page")
            loc = mp.u32(bb + 0x1C)
            size = mp.u32(bb + 0x34)
            self._cache[k] = (unswizzle(np.frombuffer(mp.raw(loc, size), np.uint8), w, h), w, h)
        return self._cache[k]

    def sample(self, k: int, palette: int, uv) -> np.ndarray:
        """Linear RGB 0..1 of page k through palette at uv (n, 2) in 0..1 (bilinear over the
        palette colours; v is NOT flipped: 98 % of Lockout's vertices land on lit texels that
        way, 72 % flipped)."""
        idx, w, h = self.page(k)
        pal = self.palettes[palette]
        rgb = np.stack([(pal >> 16) & 255, (pal >> 8) & 255, pal & 255], -1)
        rgb = rgb.astype(np.float64) / 255.0
        u = np.clip(np.asarray(uv)[:, 0] * w - 0.5, 0, w - 1)
        v = np.clip(np.asarray(uv)[:, 1] * h - 0.5, 0, h - 1)
        x0 = np.floor(u).astype(int)
        y0 = np.floor(v).astype(int)
        x1 = np.minimum(x0 + 1, w - 1)
        y1 = np.minimum(y0 + 1, h - 1)
        fx = (u - x0)[:, None]
        fy = (v - y0)[:, None]

        def c(yy, xx):
            return rgb[idx[yy, xx]]
        top = c(y0, x0) * (1 - fx) + c(y0, x1) * fx
        bottom = c(y1, x0) * (1 - fx) + c(y1, x1) * fx
        return top * (1 - fy) + bottom * fy


def open_map(path_or_name) -> H2Map:
    """H2Map of a path, or of a map name found in export/h2/maps or DCE_H2_MAPS."""
    p = Path(path_or_name)
    if not p.exists():
        f = h2map.find_map(str(path_or_name))
        if f is None:
            raise H2Error(f"{path_or_name}: not found (export/h2/maps or DCE_H2_MAPS)")
        p = f
    return H2Map(p)


def summary(b: Bsp) -> dict:
    """Counts and world bounds of a decoded BSP, for the command line."""
    tris = sum(len(t[1]) for t in b.world_triangles())
    allp = [t[0] for t in b.world_triangles()]
    P = np.concatenate(allp)
    return dict(
        name=b.name,
        clusters=len(b.clusters),
        definitions=len(b.defs),
        instances=len(b.instances),
        materials=len(b.shaders),
        triangles=tris,
        lo=P.min(0).round(2).tolist(),
        hi=P.max(0).round(2).tolist(),
        collision=b.collision["counts"] if b.collision else None,
        portals=len(b.portals),
    )


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("maps", nargs="+")
    a = ap.parse_args(argv)
    for name in a.maps:
        mp = open_map(name)
        n = Region(mp, 0).count
        for i in range(n):
            print(Path(name).name, i, summary(Bsp(mp, i)))


if __name__ == "__main__":
    main()
