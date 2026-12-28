#!/usr/bin/env python3
"""Halo CE Retail PC cache (.map, version 7) reader for optional PC-exclusive MP maps.

Reuses halotags.HaloMap and Invader HEK tag definitions while handling PC v7 specifics:
  - Uncompressed cache file, tag metadata base 0x40440000 (with self.regions for BSP windows)
  - mod2 (GBXModel) tags normalized to cls='mode' so downstream converters and the Dreamcast
    runtime see Xbox class names while Node parses GBXModel / GBXModelGeometryPart (132 B,
    local node indices)
  - External bitmap pixel data read lazily from bitmaps.map (bd['flags'] & 0x100)
  - External sound sample data read lazily from sounds.map (TagDataOffset flags & 1, offset @ +8)
  - Model vertex/index buffers inside the map at vert_off / vert_off + idx_off (68 B uncompressed)
  - BSP rendered/lightmap vertices in mat['uncompressed vertices'] (56 * rv + 20 * lv)

Usage:
  python tools/assets/pc_map.py --check [DIR]
"""
from __future__ import annotations

import mmap
import os
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
if str(Path(__file__).resolve().parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht  # noqa: E402

PC_TAG_BASE = 0x40440000
PC_HEADER_VERSION = 7
PC_MP_MAPS = ("dangercanyon", "deathisland", "gephyrophobia", "icefields", "infinity", "timberland")
BITM_EXTERNAL_FLAG = 0x100
SND_EXTERNAL_FLAG = 0x1

# Ensure mod2 maps to GBXModel in Invader schema lookup.
ht.CLASS_STRUCT["mod2"] = "GBXModel"


class PCTag(ht.Tag):
    """Tag whose .cls is normalized ('mod2' -> 'mode') while .node parses the raw PC struct."""

    def __init__(self, m, index, cls, tid, path, ptr, raw_cls=None, ext=0):
        super().__init__(m, index, cls, tid, path, ptr)
        self.raw_cls = raw_cls or cls
        self.ext = ext

    @property
    def node(self):
        if self._node is None:
            struct_name = ht.CLASS_STRUCT[self.raw_cls]
            self._node = ht.Node(self.m, struct_name, self.m.a2o(self.ptr))
        return self._node


class _ResourceMap:
    """Lazy read-only mmap view over PC bitmaps.map or sounds.map."""

    def __init__(self, path: Path):
        self.path = Path(path)
        self._fh = None
        self._mm = None

    def _ensure(self):
        if self._mm is None:
            self._fh = self.path.open("rb")
            self._mm = mmap.mmap(self._fh.fileno(), 0, access=mmap.ACCESS_READ)
        return self._mm

    def read(self, offset: int, size: int) -> bytes:
        if size <= 0:
            return b""
        mm = self._ensure()
        if offset < 0 or offset + size > len(mm):
            raise ValueError(f"{self.path.name}: slice [{offset:#x}:{offset + size:#x}] past EOF {len(mm):#x}")
        return bytes(mm[offset:offset + size])

    def close(self):
        if self._mm is not None:
            self._mm.close()
            self._mm = None
        if self._fh is not None:
            self._fh.close()
            self._fh = None

    def __del__(self):
        try:
            self.close()
        except Exception:
            pass


def resolve_pc_maps_dir(path_like: str | os.PathLike | None = None) -> Path | None:
    """Resolve HALO_PC_DIR to the folder directly containing *.map, bitmaps.map and sounds.map."""
    if path_like is not None:
        raw = path_like
    elif "HALO_PC_DIR" in os.environ:
        raw = os.environ["HALO_PC_DIR"]
    else:
        raw = ht.config().get("HALO_PC_DIR")
    if not raw:
        return None
    p = Path(raw)
    if not p.exists():
        return None
    candidates = [p, p / "maps", p / "MAPS", p / "Halo" / "maps", p / "Halo" / "MAPS"]
    for c in candidates:
        if c.is_dir() and (c / "bitmaps.map").is_file() and (c / "sounds.map").is_file():
            return c
    return None


def pc_maps_installed(path_like: str | os.PathLike | None = None, required=PC_MP_MAPS) -> bool:
    """True when bitmaps.map, sounds.map, and every required PC MP .map exist."""
    d = resolve_pc_maps_dir(path_like)
    if d is None:
        return False
    return all((d / f"{name}.map").is_file() for name in required)


class PCMap(ht.HaloMap):
    """Halo CE Retail PC cache file (version 7)."""

    is_pc = True

    def __init__(self, path: Path, maps_dir: Path | None = None):
        self.path = Path(path)
        self.maps_dir = Path(maps_dir) if maps_dir else self.path.parent
        self.bitmaps_map_path = self.maps_dir / "bitmaps.map"
        self.sounds_map_path = self.maps_dir / "sounds.map"
        self._bitmaps_res = _ResourceMap(self.bitmaps_map_path) if self.bitmaps_map_path.is_file() else None
        self._sounds_res = _ResourceMap(self.sounds_map_path) if self.sounds_map_path.is_file() else None

        raw = self.path.read_bytes()
        if raw[:4] != b"daeh":
            raise ValueError(f"{self.path}: not a Halo cache file")
        ver, length, _, idx_off, meta_sz = struct.unpack_from("<5I", raw, 4)
        if ver != PC_HEADER_VERSION:
            raise ValueError(f"{self.path}: expected PC cache version {PC_HEADER_VERSION}, got {ver}")
        self.version = ver
        self.file_length = length
        self.data = raw
        self.name = raw[0x20:0x40].split(b"\0")[0].decode("latin-1")
        self.build = raw[0x40:0x60].split(b"\0")[0].decode("latin-1")
        self.tag_offset = idx_off
        self.meta_off = idx_off
        self.meta_sz = meta_sz
        self.magic = PC_TAG_BASE
        self.regions = []

        (tag_arr_ptr, base_id, _map_id, tag_count,
         vert_cnt, vert_off, idx_cnt, rel_idx_off, model_sz, sgat) = struct.unpack_from("<9I4s", raw, idx_off)
        if sgat != b"sgat":
            raise ValueError(f"{self.path}: bad tag index signature {sgat!r}")
        self.scenario_id = base_id
        self.base_id = base_id
        self.vert_cnt = vert_cnt
        self.vert_off = vert_off
        self.idx_cnt = idx_cnt
        # On Halo PC v7, idx_off in the tag index header is relative to vert_off.
        self.idx_off = rel_idx_off
        self.model_sz = model_sz

        self.tags, self.by_id = [], {}
        t_off = self.a2o(tag_arr_ptr)
        for i in range(tag_count):
            c1, _c2, _c3, tid, nptr, dptr, ext, _pad = struct.unpack_from("<4s4s4sIIIII", raw, t_off + i * 32)
            raw_cls = c1[::-1].decode("latin-1")
            norm_cls = "mode" if raw_cls == "mod2" else raw_cls
            tpath = self.cstr(nptr)
            tag = PCTag(self, i, norm_cls, tid, tpath, dptr, raw_cls=raw_cls, ext=ext)
            self.tags.append(tag)
            self.by_id[tid] = tag

    def a2o(self, addr: int) -> int:
        for lo, hi, off in self.regions:
            if lo <= addr < hi:
                return off + addr - lo
        return (addr - self.magic) + self.meta_off

    def bitmap_bytes(self, bd) -> bytes:
        """Return raw pixel bytes for a bitmap data element (bitmaps.map when external)."""
        pos = int(bd["pixel data offset"])
        size = int(bd["pixel data size"])
        flags = int(bd["flags"])
        if flags & BITM_EXTERNAL_FLAG:
            if self._bitmaps_res is None:
                raise FileNotFoundError(f"missing {self.bitmaps_map_path} for external bitmap")
            return self._bitmaps_res.read(pos, size)
        return self.data[pos:pos + size]

    def sound_bytes(self, perm_node) -> bytes:
        """Return raw sample bytes for a snd! permutation node (sounds.map when external)."""
        off_sd = perm_node.off + perm_node.f["samples"][0]
        size, flags, file_off, _ptr = struct.unpack_from("<4I", self.data, off_sd)
        if flags & SND_EXTERNAL_FLAG:
            if self._sounds_res is None:
                raise FileNotFoundError(f"missing {self.sounds_map_path} for external sound")
            return self._sounds_res.read(file_off, size)
        return self.data[file_off:file_off + size]

    def model_part_raw(self, p):
        """Return (uncompressed_68B_vertex_bytes, strip_u16_tuple, local_node_indices_list_or_None)."""
        nv = int(p["vertex count"])
        tc = int(p["triangle count"])
        voff = int(p["vertex offset"])
        toff = int(p["triangle offset"])
        vbytes = self.data[self.vert_off + voff:self.vert_off + voff + nv * 68]
        if len(vbytes) != nv * 68:
            raise ValueError(f"{self.name}: model vertex slice truncated ({len(vbytes)} != {nv * 68})")
        idx_pos = self.vert_off + self.idx_off + toff
        ibytes = struct.unpack_from(f"<{tc + 2}H", self.data, idx_pos)
        local_nodes = None
        if "local node count" in p.f:
            lnc = int(p["local node count"])
            if lnc > 0:
                local_nodes = [int(x) for x in p["local node indices"][:lnc]]
        return vbytes, ibytes, local_nodes

    def close(self):
        if self._bitmaps_res is not None:
            self._bitmaps_res.close()
        if self._sounds_res is not None:
            self._sounds_res.close()


def load_pc_map(name: str, maps_dir: Path | None = None) -> PCMap:
    """Load one PC retail cache map by scenario stem (e.g. 'timberland')."""
    d = resolve_pc_maps_dir(maps_dir)
    if d is None:
        raise ht.MissingConfig("HALO_PC_DIR not set or missing bitmaps.map/sounds.map")
    p = d / f"{name}.map"
    if not p.is_file():
        raise FileNotFoundError(f"PC map not found: {p}")
    return PCMap(p, maps_dir=d)


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    target = argv[argv.index("--check") + 1] if "--check" in argv and argv.index("--check") + 1 < len(argv) else None
    d = resolve_pc_maps_dir(target)
    if d is None:
        print("PC maps not found (set HALO_PC_DIR or pass --check <dir>)")
        return 1
    missing = [n for n in PC_MP_MAPS if not (d / f"{n}.map").is_file()]
    print(f"PC maps dir: {d}")
    print(f"  bitmaps.map: {(d / 'bitmaps.map').stat().st_size:,} B")
    print(f"  sounds.map:  {(d / 'sounds.map').stat().st_size:,} B")
    print(f"  PC MP maps:  {len(PC_MP_MAPS) - len(missing)}/{len(PC_MP_MAPS)} present" + (f" (missing: {missing})" if missing else ""))
    for n in PC_MP_MAPS:
        if n in missing:
            continue
        m = load_pc_map(n, d)
        mode_n = len(m.find("mode"))
        bitm_n = len(m.find("bitm"))
        snd_n = len(m.find("snd!"))
        print(f"  {n:15} build={m.build} tags={len(m.tags)} mode={mode_n} bitm={bitm_n} snd!={snd_n}")
        m.close()
    return 0 if not missing else 1


if __name__ == "__main__":
    raise SystemExit(main())
