#!/usr/bin/env python3
"""Minimal read-only Halo 2 (Xbox retail, cache version 8) map reader: tag table, string ids, render_model geometry, bitmaps, animation
rotations (jmad codecs 1 and 3 only: animation_rotations).

  python tools/assets/h2map.py export/h2/maps/01b_spacestation.map [--find cortana]

Used by h2_cortana.py to lift the Halo 2 Cortana and by h2_chief.py to lift the Halo 2 Master Chief from the maintainer's own Halo 2 disc (maps
pulled with tools/audio/xiso.py into the git-ignored export/h2/maps/; DCE_H2_MAPS may name more folders, os.pathsep separated). Layouts: XboxChaos Assembly, src/Blamite/Formats/Halo2Xbox/Layouts/H2X_Layouts_Core.xml (header,
index, tag table) and src/Assembly/Plugins/Halo2/{mode,bitm,shad}.xml (tag fields). The section raw block layout (global geometry
section: parts, subparts, strip indices, vertex buffer descriptors, node map; then the vertex buffers) was read off the data and is
checked against each section's own vertex / triangle counts (render_model() raises on a mismatch).

Skinned vertex layouts (the position is int16 x3 against the compression bounds in all of them), read off the data 2026-10-22 and checked by posing:
  0x08  12 B  node u8 x3 (the section's node map), weight u8 x3 (/255)            Cortana, the Chief's body section
  0x06  12 B  2 zero bytes, node u8 x2, weight u8 x2 (the first 128..255)          the Chief's arms / legs at the top levels (two bone blend)
  0x04   8 B  node u8, one zero byte                                                the Chief's lower levels (rigid: a low level posed this way stays on
                                                                                    the top level's posed surface, 0.6 - 2 cm; the second byte as a node
                                                                                    or a half / half blend miss it by 2.5 - 10 cm)
  0x02   6 B  position only: rigid on the section node map's first node            the helmet (node map [head])
Bitmap format 17 is P8 BUMP: one byte per texel (Xbox swizzled) indexing a normal palette that the cache does not carry. Decoded by structure
2026-10-22 (p8_bump_normals): index 10 is flat (indices 0-9 unused), and from there the palette is a sunflower (Vogel) spiral: the tilt direction turns
by the golden angle per index, the tilt grows as sqrt(n). The direction law was measured against the diffuse map's own gradients (the step between
consecutive indices 240-253 is -136..-139 degrees); the radius law (sqrt, 0.8 at the last index) and the handedness are a fit the user validated by
eye on a lit render. It is an inference, not a table from the game.

OpenCE has no Halo 2 anything: this is an asset source for a user-requested model swap, never gameplay behaviour.
"""
from __future__ import annotations

import mmap
import os
import struct
import sys
from pathlib import Path
from types import SimpleNamespace

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
MAPS = ROOT / "export" / "h2" / "maps"
MAP_DIRS = [Path(p) for p in os.environ.get("DCE_H2_MAPS", "").split(os.pathsep) if p] + [MAPS]
# Raw locator top two bits -> the map the data lives in (Halo 2 Xbox: 0 this map, 1 mainmenu, 2 shared, 3 single player shared).
SHARED = {1: "mainmenu.map", 2: "shared.map", 3: "single_player_shared.map"}
# Vertex buffer descriptor types seen in skinned character sections (stride in the descriptor's second byte).
VB_SKINNED_POSITION = 0x08   # int16 x3 position (compression bounds), u8 x3 node (section node map), u8 x3 weight /255
VB_SKINNED_2 = 0x06          # int16 x3 position, 2 zero bytes, u8 x2 node, u8 x2 weight
VB_RIGID_NODE = 0x04         # int16 x3 position, u8 node, 1 zero byte
VB_RIGID = 0x02              # int16 x3 position (the node map's first node)
POSITION_TYPES = (VB_SKINNED_POSITION, VB_SKINNED_2, VB_RIGID_NODE, VB_RIGID)
VB_TEXCOORD = 0x19           # int16 x2 texcoord (compression bounds)
VB_TANGENT_SPACE = 0x1B      # 3 x packed 11:11:10 normal, binormal, tangent
BITMAP_FORMATS = {0: "a8", 1: "y8", 2: "ay8", 3: "a8y8", 6: "r5g6b5", 8: "a1r5g5b5", 9: "a4r4g4b4", 10: "x8r8g8b8",
                  11: "a8r8g8b8", 14: "dxt1", 15: "dxt3", 16: "dxt5", 17: "p8_bump"}
# The bitmap block (HALO2_DECOMP dce-notes docs/dce_notes/h2_bitmap_block.md)
BITMAP_BLOCK = 0x44       # bitm: the bitmaps block
BITMAP_ENTRY = 0x74       # bytes of one bitmap in it
BITMAP_SIZE_AT = 0x4      # i16 width, height
BITMAP_TYPE_AT = 0xA      # u16 type: 0 a 2D texture, 1 3D, 2 cube map
BITMAP_FORMAT_AT = 0xC    # u16 format, u16 flags
BITMAP_MIP_COUNT = 0x14   # u16 mip levels after the largest
BITMAP_LOCATOR_AT = 0x1C  # u32 data locator
BITMAP_BYTES_AT = 0x34    # u32 data size
BITMAP_TYPE_2D = 0
DXT_SIDE = 4              # a DXT block's side in pixels
DXT_BLOCK_BYTES = {"dxt1": 8, "dxt3": 16, "dxt5": 16}
BITMAP_BITS = {"a8": 8, "y8": 8, "ay8": 8, "a8y8": 16, "r5g6b5": 16, "a1r5g5b5": 16,
               "a4r4g4b4": 16, "x8r8g8b8": 32, "a8r8g8b8": 32}
GOLDEN_ANGLE = 137.5077640500378   # degrees
P8_FLAT, P8_LAST = 10, 255
P8_CUT = 255   # #163: in an alpha-test shader's bump, index 255 is outside the cut-out (the leaf mask of palm_frond_a / treefol, CONFIRMED by eye on both)


class H2Error(ValueError):
    pass


def convert_bitmaps():
    """tools/assets/convert_bitmaps.py, its folder put on sys.path once."""
    here = str(Path(__file__).resolve().parent)
    if here not in sys.path:
        sys.path.insert(0, here)
    import convert_bitmaps as cbm
    return cbm


def bitmap_level_bytes(fmt: str, w: int, h: int) -> int:
    """Bytes of one stored mip level of w x h pixels in format fmt."""
    if fmt in DXT_BLOCK_BYTES:
        blocks = ((w + DXT_SIDE - 1) // DXT_SIDE) * ((h + DXT_SIDE - 1) // DXT_SIDE)
        return blocks * DXT_BLOCK_BYTES[fmt]
    return w * h * BITMAP_BITS[fmt] // 8


FILE_ALIAS = {"h2_beavercreek.map": "beavercreek.map"}   # #594: an arena named apart from its Halo 2 map file (the Halo CE map holds beavercreek)


def find_map(name: str):
    """The first export folder holding `name` (DCE_H2_MAPS folders first, then export/h2/maps), or None."""
    name = FILE_ALIAS.get(name, name)
    for d in MAP_DIRS:
        if (d / name).is_file():
            return d / name
    return None


def extract_command(name: str) -> str:
    return f'python tools/audio/xiso.py extract "<your Halo 2 disc image>" maps/{name} export/h2/maps/{name}'


def require_maps(*names: str) -> dict:
    """{name: path} of every map, or SystemExit naming each missing one with the exact command that pulls it from the maintainer's own disc."""
    found = {n: find_map(n) for n in names}
    missing = [n for n, p in found.items() if p is None]
    if missing:
        raise SystemExit("Halo 2 map(s) missing: " + ", ".join(missing) + ". Extract them from your Halo 2 disc:\n  "
                         + "\n  ".join(extract_command(n) for n in missing))
    return found


class H2Map:
    def __init__(self, path: Path):
        self.path = Path(path)
        self._shared = {}
        self._shared_files = []
        self.m = None
        self._f = open(self.path, "rb")
        try:
            self._parse()
        except BaseException:
            self.close()   # a map that does not parse must not hold its file open
            raise

    def _parse(self) -> None:
        self.m = mmap.mmap(self._f.fileno(), 0, access=mmap.ACCESS_READ)
        m = self.m
        if m[:4] != b"daeh" or self.u32(4) != 8:
            raise H2Error(f"{self.path.name}: not a Halo 2 Xbox map (cache version 8)")
        meta_off, tag_data_off = self.u32(0x10), self.u32(0x14)
        group_addr, _ngroups, tag_addr, _scn, _matg, _, ntags, _magic = struct.unpack_from("<8I", m, meta_off)
        table = tag_addr - (group_addr - 0x20) + meta_off
        fcount, ftoff, ftsize, fidx = struct.unpack_from("<4I", m, 0x2C0)
        names = m[ftoff:ftoff + ftsize]
        index = struct.unpack_from(f"<{fcount}I", m, fidx)
        self.tags = []
        for i in range(ntags):
            group, datum, addr, size = struct.unpack_from("<4I", m, table + 16 * i)
            name = names[index[i]:names.index(b"\0", index[i])].decode("latin-1") if i < fcount else ""
            self.tags.append((struct.pack("<I", group)[::-1].decode("latin-1"), datum, addr, size, name))
        self.mask = self.tags[0][2] - (meta_off + tag_data_off)
        self.by_datum = {t[1] & 0xFFFF: t for t in self.tags}
        count, size, index_off, table_off = self.u32(0x164), self.u32(0x168), self.u32(0x16C), self.u32(0x170)
        self._sid_index = struct.unpack_from(f"<{count}I", m, index_off)
        self._sid_table = m[table_off:table_off + size]

    def close(self) -> None:
        """Releases the map and any shared maps it opened (raw data lives there). Safe to call twice; the object is unusable after."""
        for mm in list(getattr(self, "_shared", {}).values()):
            mm.close()
        for f in getattr(self, "_shared_files", []):
            f.close()
        self._shared = {}
        self._shared_files = []
        if getattr(self, "m", None) is not None:
            self.m.close()
            self.m = None
        if getattr(self, "_f", None) is not None:
            self._f.close()

    def __enter__(self) -> "H2Map":
        return self

    def __exit__(self, exc_type, exc, tb) -> None:
        self.close()

    def u32(self, off: int) -> int:
        return struct.unpack_from("<I", self.m, off)[0]

    def off(self, addr: int) -> int:
        return addr - self.mask

    def tag(self, group: str, name: str):
        for t in self.tags:
            if t[0] == group and t[4] == name:
                return t
        raise H2Error(f"{self.path.name}: no {group} tag {name!r}")

    def tag_offset(self, group: str, name: str) -> int:
        return self.off(self.tag(group, name)[2])

    def ref_name(self, datum: int) -> str:
        t = self.by_datum.get(datum & 0xFFFF)
        return t[4] if t and datum != 0xFFFFFFFF else ""

    def sid(self, value: int) -> str:
        i = value & 0xFFFFFF
        if not value or i >= len(self._sid_index):
            return ""
        o = self._sid_index[i]
        return self._sid_table[o:self._sid_table.index(b"\0", o)].decode("latin-1")

    def block(self, base: int, rel: int):
        """Tag block at base+rel -> (count, file offset of the first element)."""
        n, a = struct.unpack_from("<iI", self.m, base + rel)
        return (n, self.off(a)) if n > 0 else (0, 0)

    def raw(self, locator: int, size: int) -> bytes:
        where, off = (locator >> 30) & 3, locator & 0x3FFFFFFF
        if where == 0:
            return self.m[off:off + size]
        other = self._shared.get(where)
        if other is None:
            path = self.path.parent / SHARED[where]
            if not path.is_file():
                path = find_map(SHARED[where])
            if path is None:
                raise H2Error(f"raw data lives in {SHARED[where]}; extract it next to {self.path.name}: {extract_command(SHARED[where])}")
            f = open(path, "rb")
            self._shared_files.append(f)
            other = self._shared[where] = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
        return other[off:off + size]

    # ------------------------------------------------------------------------------------------------ render_model
    def render_model(self, name: str) -> dict:
        """-> dict(nodes, regions, materials, sections). Positions / uvs decompressed, strips turned into triangle lists."""
        m, o = self.m, self.tag_offset("mode", name)
        nodes = []
        n, no = self.block(o, 0x48)
        for k in range(n):
            b = no + 0x60 * k
            parent, child, sibling = struct.unpack_from("<3h", m, b + 4)
            t = struct.unpack_from("<3f", m, b + 0xC)
            q = struct.unpack_from("<4f", m, b + 0x18)
            inv = struct.unpack_from("<13f", m, b + 0x28)   # inverse scale, forward, left, up, position
            nodes.append(dict(name=self.sid(self.u32(b)), parent=parent, translation=t, rotation=q,
                              inverse=dict(scale=inv[0], forward=inv[1:4], left=inv[4:7], up=inv[7:10], position=inv[10:13])))
        regions = []
        n, ro = self.block(o, 0x1C)
        for r in range(n):
            pn, po = self.block(ro + 16 * r, 8)
            perms = [dict(name=self.sid(self.u32(po + 16 * k)), sections=struct.unpack_from("<6h", m, po + 16 * k + 4)) for k in range(pn)]
            regions.append(dict(name=self.sid(self.u32(ro + 16 * r)), permutations=perms))
        materials = []
        n, mo = self.block(o, 0x60)
        for k in range(n):
            materials.append(self.ref_name(struct.unpack_from("<I", m, mo + 0x20 * k + 0xC)[0]))
        cn, co = self.block(o, 0x14)
        bounds = np.array(struct.unpack_from("<14f", m, co), np.float64) if cn else None
        sections = []
        n, so = self.block(o, 0x24)
        for s in range(n):
            sections.append(self._section(so + 0x5C * s, name, s, bounds))
        return dict(name=name, nodes=nodes, regions=regions, materials=materials, sections=sections)

    def _section(self, sb: int, name: str, index: int, model_bounds) -> dict:
        m = self.m
        nverts, ntris = struct.unpack_from("<HH", m, sb + 4)
        cn, co = self.block(sb, 0x1C)   # a section's own compression bounds, else the model's (render models carry them there)
        bounds = np.array(struct.unpack_from("<14f", m, co), np.float64) if cn else model_bounds
        if bounds is None:
            raise H2Error(f"{name} section {index}: no compression bounds")
        locator, raw_size, header_size, _res_size = struct.unpack_from("<iIII", m, sb + 0x38)
        raw = self.raw(locator, raw_size)
        if raw[:4] != b"hklb":
            raise H2Error(f"{name} section {index}: raw block has no blkh header")
        base = 8 + header_size   # 'blkh' + size, the section header, then 'rsrc' and the resources (offsets count from 'rsrc')
        if raw[base:base + 4] != b"crsr":
            raise H2Error(f"{name} section {index}: raw block has no rsrc marker")
        rn, rro = self.block(sb, 0x48)
        blocks, buffers = {}, []
        for k in range(rn):
            kind, _u8, _u16, primary, secondary, size, off = struct.unpack_from("<BBhhhII", m, rro + 16 * k)
            data = raw[base + off:base + off + size]
            if kind == 0:
                blocks[primary] = (secondary, data)   # tag block: secondary = element size
            elif kind == 2:
                buffers.append((secondary, data))
        parts = []
        elem, data = blocks[0]
        for k in range(len(data) // elem):
            _type, flags, material, start, length = struct.unpack_from("<hhhHH", data, elem * k)
            parts.append(dict(material=material, start=start, length=length, flags=flags))
        strip = np.frombuffer(blocks[32][1], "<u2")
        descs = blocks[56][1]
        node_map = list(blocks[100][1]) if 100 in blocks else []
        vb = {}
        for k in range(len(descs) // 32):
            vtype, stride = descs[32 * k], descs[32 * k + 1]
            _idx, data = buffers[k]
            vb[vtype] = np.frombuffer(data, np.uint8).reshape(-1, stride)
        ptype = next((t for t in POSITION_TYPES if t in vb), None)
        if ptype is None or VB_TEXCOORD not in vb:
            raise H2Error(f"{name} section {index}: vertex buffer types {sorted(vb)} (need a position type {POSITION_TYPES} + texcoord)")
        pv = vb[ptype]
        if len(pv) != nverts:
            raise H2Error(f"{name} section {index}: {len(pv)} vertices, the section says {nverts}")

        def unpack(raw16, lo, hi):
            return lo + (raw16.astype(np.float64) + 32768.0) / 65535.0 * (hi - lo)

        p16 = pv[:, :6].copy().view("<i2").reshape(-1, 3)
        pos = np.stack([unpack(p16[:, a], bounds[2 * a], bounds[2 * a + 1]) for a in range(3)], -1)
        t16 = vb[VB_TEXCOORD][:, :4].copy().view("<i2").reshape(-1, 2)
        uv = np.stack([unpack(t16[:, a], bounds[6 + 2 * a], bounds[7 + 2 * a]) for a in range(2)], -1)
        local, weights = skin_columns(ptype, pv)
        if node_map and local.max() >= len(node_map):
            raise H2Error(f"{name} section {index}: node index {local.max()} past the node map ({len(node_map)})")
        bones = np.array(node_map, np.int64)[local] if node_map else local
        normals = None
        if VB_TANGENT_SPACE in vb:
            normals = unpack_normal(vb[VB_TANGENT_SPACE][:, :4].copy().view("<u4").reshape(-1))
        tris, mats = [], []
        for p in parts:
            s = strip[p["start"]:p["start"] + p["length"]]
            if p["flags"] & 8:   # 'override triangle list' (CONFIRMED on every BSP part, and on static models: big_wheel, flywheel, main_crane): 3 indices a triangle, no strip
                for i in range(0, len(s) - 2, 3):
                    tris.append((int(s[i]), int(s[i + 1]), int(s[i + 2])))
                    mats.append(p["material"])
                continue
            for i in range(len(s) - 2):
                a, b, c = (int(s[i]), int(s[i + 1]), int(s[i + 2])) if i % 2 == 0 else (int(s[i + 1]), int(s[i]), int(s[i + 2]))
                if a != b and b != c and a != c:
                    tris.append((a, b, c))
                    mats.append(p["material"])
        if len(tris) != ntris:
            raise H2Error(f"{name} section {index}: {len(tris)} strip triangles, the section says {ntris}")
        return dict(positions=pos, uvs=uv, normals=normals, bones=bones, weights=weights,
                    triangles=np.array(tris, np.int64), materials=np.array(mats, np.int64))

    # ------------------------------------------------------------------------------------------------ animation graph (jmad)
    def animation_graph(self, name: str) -> dict:
        """jmad -> dict(nodes [names], animations [dict(name, frames, group, offset, default_size, data_size)], groups [(size, locator)]).
        Field offsets (read off Cortana's graph 2026-10-27, docs/dce_notes h2_cortana_hair.md): +0x0C skeleton nodes (32 B, name string
        id first), +0x2C animations (108 B), +0xAC resource groups (20 B: owner datum, size, raw locator, ...). Animation element: +0x00
        name string id, +0x14 frame count u16, +0x24 resource group s16, +0x28 offset in the group s32, +0x42 default (static) data
        size u16, +0x48 animated data size u32. CONFIRMED by the sums: default + animated + the 72 B node flags fill the group exactly."""
        m, o = self.m, self.tag_offset("jmad", name)
        nn, no = self.block(o, 0x0C)
        an, ao = self.block(o, 0x2C)
        gn, go = self.block(o, 0xAC)
        groups = [struct.unpack_from("<II", m, go + 20 * k + 4) for k in range(gn)]
        anims = []
        for k in range(an):
            e = ao + 108 * k
            anims.append(dict(name=self.sid(self.u32(e)), frames=struct.unpack_from("<H", m, e + 0x14)[0],
                              group=struct.unpack_from("<h", m, e + 0x24)[0], offset=struct.unpack_from("<i", m, e + 0x28)[0],
                              default_size=struct.unpack_from("<H", m, e + 0x42)[0], data_size=struct.unpack_from("<I", m, e + 0x48)[0]))
        return dict(name=name, nodes=[self.sid(self.u32(no + 32 * k)) for k in range(nn)], animations=anims, groups=groups)

    def animation_rotations(self, graph: dict, name: str) -> tuple:
        """One animation's node rotations -> (frames, {node index: (frames, 4) quaternion x y z w}), the render model's convention (a
        static eye or toe track equals the bind rotation to 0.02 degrees). Nodes with no track are absent (they keep the bind rotation).
        Only the codecs read off the data (2026-10-27, Cortana's idle var0, turns, emotions, phonemes) are decoded:
          blob = [default data][animated data][node flags: static rot, trans, scale, animated rot, trans, scale; 12 B each, bit = node]
          codec header 32 B: type u8, rotation count u8, translation count u8, scale count u8, two floats, then u32 offsets / strides.
          type 1 (default data, static): int16 x4 per rotation (/32767) from +32, then float x3 per translation.
          type 3 (animated): u32 @12 translation data offset, @16 scale data offset, @20 rotation track stride (frames x 8), @24
          translation stride (frames x 12), @28 scale stride (frames x 4); the rotation tracks from +32, one per animated node, int16 x4 a frame.
        The keyframe codecs (types 4, 6, 8: most of her idles and posings) are not decoded: H2Error."""
        a = next((x for x in graph["animations"] if x["name"] == name), None)
        if a is None:
            raise H2Error(f"{graph['name']}: no animation {name!r}")
        size, locator = graph["groups"][a["group"]]
        blob = self.raw(locator, size)[a["offset"]:]
        ds, cs, frames = a["default_size"], a["data_size"], a["frames"]
        if a["offset"] + ds + cs + 72 > size:
            raise H2Error(f"{name}: data runs past its resource group")
        flags = blob[ds + cs:ds + cs + 72]
        def bits(b):
            v = int.from_bytes(b, "little")
            return [i for i in range(len(b) * 8) if v >> i & 1]
        static_rot, animated_rot = bits(flags[0:12]), bits(flags[36:48])
        out = {}
        d = blob[:ds]
        if static_rot:
            if d[0] != 1 or d[1] != len(static_rot):
                raise H2Error(f"{name}: default data codec {d[0]} with {d[1]} rotations (expected type 1, {len(static_rot)})")
            q = np.frombuffer(d, "<i2", 4 * len(static_rot), 32).reshape(-1, 4) / 32767.0
            for i, node in enumerate(static_rot):
                out[node] = np.repeat(q[i:i + 1], frames, 0)
        c = blob[ds:ds + cs]
        if animated_rot:
            if c[0] != 3:
                raise H2Error(f"{name}: animated codec {c[0]} is not decoded (only type 3, the 8 byte quantized rotations)")
            if c[1] != len(animated_rot):
                raise H2Error(f"{name}: codec says {c[1]} rotations, the flags {len(animated_rot)}")
            stride, = struct.unpack_from("<I", c, 20)
            if stride != frames * 8 or 32 + stride * len(animated_rot) > cs:
                raise H2Error(f"{name}: rotation stride {stride} does not fit {frames} frames")
            for i, node in enumerate(animated_rot):
                out[node] = np.frombuffer(c, "<i2", frames * 4, 32 + i * stride).reshape(frames, 4) / 32767.0
        for node, q in out.items():
            n = np.linalg.norm(q, axis=1)
            if np.abs(n - 1.0).max() > 0.01:
                raise H2Error(f"{name}: node {node} rotations are not unit quaternions ({n.min():.3f}..{n.max():.3f}): wrong layout")
            out[node] = q / n[:, None]
        return frames, out

    # ------------------------------------------------------------------------------------------------ shaders, bitmaps
    def p8_bump_indices(self, name: str, index: int = 0) -> np.ndarray:
        """bitm of format 17 -> (h, w) uint8 palette indices of its base level, unswizzled."""
        m, o = self.m, self.tag_offset("bitm", name)
        n, bo = self.block(o, 0x44)
        b = bo + 0x74 * index
        w, h = struct.unpack_from("<hh", m, b + 4)
        fmt, flags = struct.unpack_from("<HH", m, b + 0xC)
        if BITMAP_FORMATS.get(fmt) != "p8_bump":
            raise H2Error(f"{name}: format {fmt} is not P8 bump")
        locator, = struct.unpack_from("<I", m, b + 0x1C)
        data = np.frombuffer(self.raw(locator, w * h), np.uint8)
        if flags & 8:   # swizzled
            if w & (w - 1) or h & (h - 1):
                raise H2Error(f"{name}: swizzled P8 bump {w}x{h} is not a power of two")
            return data[morton_index(w, h)]
        return data.reshape(h, w)

    @staticmethod
    def p8_bump_image(indices: np.ndarray):
        """indices -> PIL RGB tangent space normal map, OpenGL convention (0.5 + 0.5 n, green = UP the image: the map approved in Blender)."""
        from PIL import Image
        nrm = p8_bump_normals(indices) * np.array([1.0, -1.0, 1.0])
        return Image.fromarray(np.clip(np.rint((nrm * 0.5 + 0.5) * 255.0), 0, 255).astype(np.uint8), "RGB")

    def shader_bitmaps(self, name: str) -> list:
        """shad -> bitmap tag names in the order of its postprocess definition (the cache drops the named parameters)."""
        m, o = self.m, self.tag_offset("shad", name)
        out = []
        n, po = self.block(o, 0x20)
        for k in range(n):
            bn, bo = self.block(po + 0x7C * k, 0x4)
            out += [self.ref_name(struct.unpack_from("<I", m, bo + 0xC * j)[0]) for j in range(bn)]
        return out

    def bitmap(self, name: str, index: int = 0):
        """bitm -> PIL RGBA image of the base mip of bitmap `index`."""
        cbm = convert_bitmaps()
        m, o = self.m, self.tag_offset("bitm", name)
        n, bo = self.block(o, 0x44)
        if index >= n:
            raise H2Error(f"{name}: bitmap {index} of {n}")
        b = bo + 0x74 * index
        w, h = struct.unpack_from("<hh", m, b + 4)
        fmt, flags = struct.unpack_from("<HH", m, b + 0xC)
        locator, = struct.unpack_from("<I", m, b + 0x1C)
        size, = struct.unpack_from("<I", m, b + 0x34)
        if fmt not in BITMAP_FORMATS:
            raise H2Error(f"{name}: bitmap format {fmt} not supported")
        if BITMAP_FORMATS[fmt] == "p8_bump":
            return self.p8_bump_image(self.p8_bump_indices(name, index))

        class Raw:
            data = self.raw(locator, size)
        return cbm.decode(Raw, {"width": w, "height": h, "format": BITMAP_FORMATS[fmt], "flags": flags,
                                "pixel data offset": 0, "pixel data size": size})

    def bitmap_levels(self, name: str, index: int = 0) -> list:
        """bitm -> PIL RGBA images of the mip levels Halo 2 stores for bitmap `index`, largest
        first. A compressed bitmap stops at its last level of 4 px or more (a smaller one is
        padded into a whole block). Empty for a 3D or cube bitmap, a P8 bump or a size that does
        not add up."""
        cbm = convert_bitmaps()
        m, o = self.m, self.tag_offset("bitm", name)
        n, bo = self.block(o, BITMAP_BLOCK)
        if index >= n:
            raise H2Error(f"{name}: bitmap {index} of {n}")
        b = bo + BITMAP_ENTRY * index
        w, h = struct.unpack_from("<hh", m, b + BITMAP_SIZE_AT)
        kind, = struct.unpack_from("<H", m, b + BITMAP_TYPE_AT)
        fmt_id, flags = struct.unpack_from("<HH", m, b + BITMAP_FORMAT_AT)
        extra, = struct.unpack_from("<H", m, b + BITMAP_MIP_COUNT)
        locator, = struct.unpack_from("<I", m, b + BITMAP_LOCATOR_AT)
        size, = struct.unpack_from("<I", m, b + BITMAP_BYTES_AT)
        fmt = BITMAP_FORMATS.get(fmt_id)
        if kind != BITMAP_TYPE_2D or fmt is None or fmt == "p8_bump":
            return []
        data = self.raw(locator, size)
        levels = []
        offset = 0
        for k in range(extra + 1):
            lw, lh = max(1, w >> k), max(1, h >> k)
            if fmt in DXT_BLOCK_BYTES and min(lw, lh) < DXT_SIDE:
                break
            nbytes = bitmap_level_bytes(fmt, lw, lh)
            if offset + nbytes > size:
                return []
            raw = SimpleNamespace(data=data[offset:offset + nbytes])
            levels.append(cbm.decode(raw, {"width": lw, "height": lh, "format": fmt,
                                           "flags": flags, "pixel data offset": 0,
                                           "pixel data size": nbytes}).convert("RGBA"))
            offset += nbytes
        return levels


def skin_columns(ptype: int, pv: np.ndarray):
    """-> (local node indices (n, 3), weights (n, 3) summing to 1) for a position buffer of one of POSITION_TYPES (layouts in the file comment)."""
    n = len(pv)
    local = np.zeros((n, 3), np.int64)
    weights = np.zeros((n, 3), np.float64)
    if ptype == VB_SKINNED_POSITION:
        local[:] = pv[:, 6:9]
        weights[:] = pv[:, 9:12]
    elif ptype == VB_SKINNED_2:
        local[:, :2] = pv[:, 8:10]
        weights[:, :2] = pv[:, 10:12]
    elif ptype == VB_RIGID_NODE:
        local[:, 0] = pv[:, 6]
        weights[:, 0] = 1.0
    else:
        weights[:, 0] = 1.0
    weights /= np.maximum(weights.sum(1, keepdims=True), 1e-9)   # bytes sum to 254..256: blend exactly (an unnormalised 0.4 % moves the face)
    return local, weights


def morton_index(w: int, h: int) -> np.ndarray:
    """(h, w) array of the swizzled (Xbox Morton) offset of each texel of a power of two level: x and y bits interleave while both axes have
    bits, the longer axis's remaining bits go on top (#163: the 512 x 128 palm_frond_a_bump; a square level is the plain interleave)."""
    x = np.arange(w)[None, :].repeat(h, 0)
    y = np.arange(h)[:, None].repeat(w, 1)
    out = np.zeros((h, w), np.int64)
    bx, by, o = (w - 1).bit_length(), (h - 1).bit_length(), 0
    for bit in range(max(bx, by)):
        if bit < bx:
            out |= ((x >> bit) & 1) << o
            o += 1
        if bit < by:
            out |= ((y >> bit) & 1) << o
            o += 1
    return out


def p8_bump_normals(indices: np.ndarray, rmax: float = 0.8) -> np.ndarray:
    """P8 bump indices (any shape) -> unit tangent space normals (..., 3): x along +u, y along +v of the texture as stored (rows run down), z out.
    The sunflower decode (file comment): n = index - 10; the tilt direction 39.8 - 137.5077 n degrees, its length rmax sqrt(n / 245); the normal leans AWAY
    from that direction (the 'neg' handedness selected)."""
    n = np.maximum(np.asarray(indices, np.int64) - P8_FLAT, 0).astype(np.float64)
    r = rmax * np.sqrt(n / float(P8_LAST - P8_FLAT))
    th = np.radians(39.8 - GOLDEN_ANGLE * n)
    x, y = -r * np.cos(th), -r * np.sin(th)
    z = np.sqrt(np.clip(1.0 - x * x - y * y, 0.0, 1.0))
    return np.stack([x, y, z], -1)


def unpack_normal(packed: np.ndarray) -> np.ndarray:
    """Xbox NORMPACKED3: x 11 bits, y 11 bits, z 10 bits, each signed."""
    def signed(v, bits):
        v = v.astype(np.int64)
        return np.where(v >= 1 << (bits - 1), v - (1 << bits), v) / float((1 << (bits - 1)) - 1)
    x = signed(packed & 0x7FF, 11)
    y = signed((packed >> 11) & 0x7FF, 11)
    z = signed((packed >> 22) & 0x3FF, 10)
    n = np.stack([x, y, z], -1)
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    if not argv:
        print(__doc__)
        return
    mp = H2Map(Path(argv[0]))
    want = argv[argv.index("--find") + 1].lower() if "--find" in argv else ""
    for group, datum, _addr, size, name in mp.tags:
        if want in name.lower():
            print(f"{group} {datum & 0xFFFF:5d} {size:7d} {name}")


if __name__ == "__main__":
    main()
