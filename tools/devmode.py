#!/usr/bin/env python3
"""The flag file: /devmode.bin at the root of every disc. There are no dev builds (the user, 2026-10-28): every image is a release.

  python tools/devmode.py <disc assets dir>      write <dir>/devmode.bin as a RELS file (the Makefile `disc` target does, before verify_build_inputs and mkdcdisc)

Layout, read by src/ at boot as /cd/devmode.bin (ISO name DEVMODE.BIN): exactly 2048 bytes (one sector), bytes 0..3 the magic, the rest zero.
  'RELS'  a release image. Every image the build makes carries this.
  'DEVM'  a dev image: the debug menu is available. Not made by the build any more.
Anything else, a short file or no file is a release.  The file name, not the image name, is the flag: images keep their numbered names (docs/VERSIONING.md)."""
import sys
from pathlib import Path

NAME = "devmode.bin"
SIZE = 2048
DEV = b"DEVM"
RELEASE = b"RELS"


def payload(magic: bytes = DEV) -> bytes:
    if len(magic) != 4:
        raise ValueError("devmode magic is 4 bytes")
    return magic + b"\0" * (SIZE - 4)


def write_flag(folder, magic: bytes = DEV) -> Path:
    """<folder>/devmode.bin; rewritten only when its bytes differ (a generated file of the build, not a source)."""
    path = Path(folder) / NAME
    data = payload(magic)
    if not path.is_file() or path.read_bytes() != data:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    return path


def read_magic(path) -> bytes:
    """The first 4 bytes of a flag file, b'' when it is missing, short or unreadable (= release)."""
    try:
        data = Path(path).read_bytes()
    except OSError:
        return b""
    return data[:4] if len(data) == SIZE else b""


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    print(f"devmode: {write_flag(sys.argv[1], RELEASE)} = RELS ({SIZE} bytes)")
