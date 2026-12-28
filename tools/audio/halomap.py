#!/usr/bin/env python3
"""Read a Halo CE Xbox .map (build 2276/2342): zlib payload, tag index, sound tags.
Layouts follow OpenCE (source/sound/sound_definitions.h, port/linux/game/cache_file_formats.c)."""
import struct
import zlib

HEADER = 0x800
BASE_ADDR = 0x803A6000
PC_BASE_ADDR = 0x40440000


def version_chain(rng, version):
    """Permutations of one version of a sound range in playback order: the version's own permutation, then the
    next_permutation_index links (-1 ends the chain). OpenCE sound_manager.c update_channel_for_looping_sound :3003-3070 queues the
    chain and then picks the next version at random; sound_definitions.c sound_definition_next_permutation :227-354."""
    out, seen, j = [], set(), version
    while 0 <= j < len(rng["perms"]) and j not in seen:
        seen.add(j)
        out.append(rng["perms"][j])
        j = rng["perms"][j]["next"]
    return out


class HaloMap:
    def __init__(self, raw, sounds_map_path=None):
        if raw[:4] != b"daeh":
            raise ValueError("not a Halo cache file")
        self.version, self.file_length, _, self.tag_offset, self.tag_size = struct.unpack_from("<5I", raw, 4)
        if self.version not in (5, 7):
            raise ValueError(f"unsupported cache version {self.version}")
        self.is_pc = (self.version == 7)
        self.sounds_map_path = sounds_map_path
        self._sounds_data = None
        self.name = raw[0x20:0x40].split(b"\0")[0].decode("latin-1")
        if self.is_pc:
            self.data = raw
            self.base_addr = PC_BASE_ADDR
        else:
            self.data = raw[:HEADER] + zlib.decompressobj().decompress(raw[HEADER:])
            if len(self.data) != self.file_length:
                raise ValueError("decompressed size mismatch")
            self.base_addr = BASE_ADDR
        ix = self.tag_offset
        if self.is_pc:
            tag_arr_ptr, _base_id, _map_id, tag_count = struct.unpack_from("<4I", self.data, ix)
            self.tag_count = tag_count
            t_off = self.a2o(tag_arr_ptr)
        else:
            self.tag_count = struct.unpack_from("<I", self.data, ix + 0x0C)[0]
            t_off = ix + 0x24
        self.tags = []
        for i in range(self.tag_count):
            o = t_off + i * 32
            group = self.data[o:o + 4][::-1].decode("latin-1")
            name_addr, addr = struct.unpack_from("<II", self.data, o + 0x10)
            self.tags.append((i, group, self.cstr(name_addr), addr))

    @classmethod
    def from_pc(cls, map_path):
        from pathlib import Path
        p = Path(map_path)
        return cls(p.read_bytes(), sounds_map_path=p.parent / "sounds.map")

    def sound_raw(self, perm):
        foff, size, flags = perm["file_offset"], perm["size"], perm["flags"]
        if self.is_pc and (flags & 1):
            if self._sounds_data is None:
                from pathlib import Path
                self._sounds_data = Path(self.sounds_map_path).read_bytes()
            return self._sounds_data[foff:foff + size]
        return self.data[foff:foff + size]

    def a2o(self, addr):
        return self.tag_offset + (addr - self.base_addr)

    def cstr(self, addr):
        o = self.a2o(addr)
        return self.data[o:o + 256].split(b"\0")[0].decode("latin-1")

    def u16(self, o): return struct.unpack_from("<H", self.data, o)[0]
    def s16(self, o): return struct.unpack_from("<h", self.data, o)[0]
    def u32(self, o): return struct.unpack_from("<I", self.data, o)[0]

    def block(self, o, elem):
        """tag_block at file offset o -> list of element file offsets"""
        count, addr = struct.unpack_from("<II", self.data, o)
        base = self.a2o(addr) if count else 0
        return [base + i * elem for i in range(count)]

    def sounds(self):
        """yield dicts for every snd! tag with its permutations"""
        for idx, group, name, addr in self.tags:
            if group != "snd!":
                continue
            s = self.a2o(addr)
            rate = {0: 22050, 1: 44100}.get(self.s16(s + 6), 22050)
            enc = self.s16(s + 0x6C)  # 0 mono, 1 stereo
            comp = self.s16(s + 0x6E)
            perms, ranges = [], []
            for pr in self.block(s + 0x98, 0x48):
                # actual permutation count: the first N permutations are real
                # versions; the rest are continuation chunks reached through
                # "next permutation index" (s16 at +0x2A), -1 = end of chain.
                actual = self.s16(pr + 0x2C)
                rperms = []
                for i, p in enumerate(self.block(pr + 0x3C, 0x7C)):
                    pname = self.data[p:p + 32].split(b"\0")[0].decode("latin-1")
                    size, flags, foff, paddr = struct.unpack_from("<IIII", self.data, p + 0x40)
                    rperms.append(dict(name=pname, compression=self.s16(p + 0x28), size=size, flags=flags,
                                       file_offset=foff, address=paddr, gain=struct.unpack_from("<f", self.data, p + 0x24)[0],
                                       skip_fraction=struct.unpack_from("<f", self.data, p + 0x20)[0],
                                       index=i, next=self.s16(p + 0x2A)))
                perms.extend(rperms)
                ranges.append(dict(actual=min(max(actual, 0), len(rperms)), perms=rperms))
            yield dict(index=idx, name=name, rate=rate, channels=2 if enc == 1 else 1, compression=comp,
                       longest_permutation_ms=self.u32(s + 0x84),
                       sound_class=self.s16(s + 4), perms=perms, ranges=ranges)
