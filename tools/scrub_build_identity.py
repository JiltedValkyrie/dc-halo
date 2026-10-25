"""Scrub the build machine's identity out of the linked ELF before the disc is made (docs/VERSIONING.md, "What a tester build must be").

KallistiOS prints a banner that its own build wrote into libkallisti: `user@host:/path/to/KallistiOS`. It ends up in .rodata and so in the disc's
1ST_READ.BIN. This replaces it IN PLACE with the same number of bytes (a neutral `kos@build:/KallistiOS`, padded with spaces) and then checks the
loadable image for any other `user@host:/` banner or absolute Windows / MSYS home-style path. Debug sections are not on the disc (mkdcdisc -e keeps
the loadable segments only), so only the whole file is rewritten, never moved.

    python tools/scrub_build_identity.py out/halo-dce.elf          scrub, then check; exit 1 when a leak is left
    python tools/scrub_build_identity.py --check out/halo-dce.elf  check only

Stdlib only (it runs from the MSYS2 make shell as well as from Windows Python)."""
import re
import sys

BANNER = re.compile(rb"[A-Za-z0-9._-]+@[A-Za-z0-9._-]+:/[A-Za-z0-9._/-]*KallistiOS")
NEUTRAL = b"kos@build:/KallistiOS"
# what must not survive in the loadable image: a user@host:/ banner, a Windows drive path under a user folder, an MSYS /d/ or /c/ style workspace path
LEAKS = (re.compile(rb"[A-Za-z0-9._-]+@[A-Za-z0-9._-]+:/[A-Za-z0-9._/-]{3,}"),
         re.compile(rb"[A-Za-z]:[\\/]Users[\\/]"),
         re.compile(rb"/[a-z]/Workspace[A-Za-z0-9._-]*/"),
         re.compile(rb"[A-Za-z]:[\\/]Workspace[A-Za-z0-9._-]*[\\/]"))


def scrub(data):
    """Returns (new bytes, number of banners replaced). Same length."""
    out = bytearray(data)
    n = 0
    for m in BANNER.finditer(data):
        old = m.group()
        if len(old) < len(NEUTRAL):
            raise SystemExit("banner shorter than the neutral text: %r" % old)
        out[m.start():m.end()] = NEUTRAL + b" " * (len(old) - len(NEUTRAL))
        n += 1
    assert len(out) == len(data)
    return bytes(out), n


def leaks(data):
    """The identity strings left in `data`, as (offset, text) pairs."""
    found = []
    for rx in LEAKS:
        for m in rx.finditer(data):
            if m.group().startswith(NEUTRAL[:-len(b"KallistiOS")]) or m.group().startswith(b"builder@build:/kos"):   # the neutral banner this script writes, or the byte patch already in libkallisti.a
                continue
            found.append((m.start(), data[max(0, m.start() - 10):m.end() + 20].decode("latin1")))
    return found


def main(argv):
    check_only = "--check" in argv
    paths = [a for a in argv[1:] if not a.startswith("--")]
    if len(paths) != 1:
        raise SystemExit(__doc__)
    path = paths[0]
    data = open(path, "rb").read()
    if not check_only:
        data2, n = scrub(data)
        if n:
            open(path, "wb").write(data2)
        print("scrub_build_identity: %d banner(s) replaced in %s" % (n, path))
        data = data2
    # the ELF also carries non-loadable debug strings (never on the disc): only the loadable part is gated, found by the section-less heuristic below
    left = [(o, t) for o, t in leaks(data) if not _in_debug_tail(data, o)]
    for o, t in left[:8]:
        print("LEAK @%d: %r" % (o, t))
    if left:
        print("scrub_build_identity: %d identity string(s) left in %s" % (len(left), path))
        return 1
    print("scrub_build_identity: clean")
    return 0


def _in_debug_tail(data, offset):
    """True for a hit past the ELF's last loadable byte (the section headers and .debug_* sit after the program data). Reads the ELF32 program headers."""
    if data[:4] != b"\x7fELF":
        return False
    import struct
    e_phoff, = struct.unpack_from("<I", data, 28)
    e_phentsize, e_phnum = struct.unpack_from("<HH", data, 42)
    end = 0
    for i in range(e_phnum):
        p_type, p_offset, _va, _pa, p_filesz = struct.unpack_from("<IIIII", data, e_phoff + i * e_phentsize)
        if p_type == 1:
            end = max(end, p_offset + p_filesz)
    return offset >= end


if __name__ == "__main__":
    sys.exit(main(sys.argv))
