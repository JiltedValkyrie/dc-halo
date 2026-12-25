#!/usr/bin/env python3
"""Minimal read-only XDVDFS (Xbox disc) reader. Reads the maintainer's own disc image; nothing is copied unless asked.

  python tools/audio/xiso.py list <image>
  python tools/audio/xiso.py extract <image> <path-in-image> <out-file>
"""
import os
import struct
import sys

SECTOR = 2048
MAGIC = b"MICROSOFT*XBOX*MEDIA"


class XIso:
    def __init__(self, path):
        self.f = open(path, "rb")
        self.base = None
        for off in (0, 0x18300000, 0xFD90000, 0x2080000):  # raw, XGD1, XGD2, XGD3 video partition offsets
            self.f.seek(off + 32 * SECTOR)
            if self.f.read(20) == MAGIC:
                self.base = off
                break
        if self.base is None:
            raise SystemExit("not an Xbox disc image (no XDVDFS volume descriptor)")
        self.f.seek(self.base + 32 * SECTOR + 20)
        self.root_sector, self.root_size = struct.unpack("<II", self.f.read(8))

    def _read(self, sector, size, rel=0):
        self.f.seek(self.base + sector * SECTOR + rel)
        return self.f.read(size)

    def walk(self, sector=None, size=None, prefix=""):
        sector = self.root_sector if sector is None else sector
        size = self.root_size if size is None else size
        data = self._read(sector, size)
        seen = set()

        def entry(off):
            if off in seen or off + 14 > len(data):
                return
            seen.add(off)
            left, right, start, length, attr, nlen = struct.unpack_from("<HHIIBB", data, off)
            if left == 0xFFFF and right == 0xFFFF and start == 0xFFFFFFFF:
                return
            name = data[off + 14:off + 14 + nlen].decode("latin-1")
            if left:
                yield from entry(left * 4)
            full = prefix + name
            if attr & 0x10:
                yield (full + "/", 0, start, True)
                yield from self.walk(start, length, full + "/")
            else:
                yield (full, length, start, False)
            if right:
                yield from entry(right * 4)

        yield from entry(0)

    def find(self, path):
        path = path.replace("\\", "/").lower()
        for name, length, start, is_dir in self.walk():
            if name.lower() == path and not is_dir:
                return start, length
        raise FileNotFoundError(path)

    def close(self):
        self.f.close()

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()

    def read_file(self, path, offset=0, size=None):
        start, length = self.find(path)
        size = length - offset if size is None else size
        return self._read(start, size, offset)


if __name__ == "__main__":
    if len(sys.argv) >= 3 and sys.argv[1] == "list":
        for name, length, start, d in XIso(sys.argv[2]).walk():
            print(f"{length:12d}  {name}")
    elif len(sys.argv) == 5 and sys.argv[1] == "extract":
        with XIso(sys.argv[2]) as iso:
            data = iso.read_file(sys.argv[3])
        part = sys.argv[4] + ".part"
        with open(part, "wb") as out:
            out.write(data)
        os.replace(part, sys.argv[4])
    else:
        print(__doc__)
