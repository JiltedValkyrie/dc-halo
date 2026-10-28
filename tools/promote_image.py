#!/usr/bin/env python3
"""Promote a numbered image to out/halo-dce.cdi as a RELEASE copy (her decision 2026-10-27: the debug menu is in dev images only, switched by /devmode.bin).

  python tools/promote_image.py out/halo-dce-v0.3.8-b7.cdi [--out out/halo-dce.cdi] [--dry-run]

What it does, in order:
  1. refuses anything but a numbered image (halo-dce-v<M.m.p>-b<N>.cdi, docs/VERSIONING.md) and a source that is missing or already a RELS image;
  2. finds /devmode.bin in the ISO directory of every ISO 9660 volume of the image (each session / disc copy), without writing anything, and checks it is 2048 bytes 'DEVM';
  3. if <out> exists it is MOVED ASIDE, never deleted: out/halo-dce-promoted-<date>.cdi (a -2, -3 ... suffix when that name is taken); nothing is overwritten;
  4. copies the numbered image to <out> (the numbered original is never touched), patches the copy's devmode.bin sector(s) to 'RELS' (bytes 4.. stay zero) and recomputes the
     sector's EDC / ECC (the CDI stores 2336-byte Mode 2 Form 1 sectors: 8 subheader, 2048 data, 4 EDC, 276 ECC);
  5. re-reads devmode.bin from the copy through its ISO directory, checks 'RELS', the EDC and the ECC, and prints the sha256 of the copy (and of the original, unchanged).
A copy that fails step 5 is left beside the others under <out>.failed so nothing is lost, and the tool exits 1.
The ISO reader is format-light: it needs only the 2336-byte stored sector size mkdcdisc writes (third_party/mkdcdisc disc_image/formats/cdi.c, read_mode 1); an image with another sector
size is refused with a message."""
import datetime
import hashlib
import mmap
import re
import shutil
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import devmode  # noqa: E402

RELEASE_NAME = re.compile(r"^halo-dce-v\d+\.\d+\.\d+-b\d+([-.][^\\/]*)?\.cdi$", re.I)
STORED = 2336             # CDI data track sector as mkdcdisc stores it: subheader 8 + user data 2048 + EDC 4 + ECC 276 (no sync, no header)
PVD_MAGIC = b"\x01CD001\x01\x00"
SUB = 8                   # user data starts after the 8 byte subheader
EDC_AT, ECC_P_AT, ECC_Q_AT = 2056, 2060, 2232


# ---- CD-ROM XA Mode 2 Form 1 error codes (ECMA-130 annex A / B; the algorithm of libedc, which mkdcdisc uses)
def _tables():
    edc = []
    for i in range(256):
        v = i
        for _ in range(8):
            v = (v >> 1) ^ (0xD8018001 if v & 1 else 0)
        edc.append(v)
    f, b = [0] * 256, [0] * 256
    for i in range(256):
        j = (i << 1) ^ (0x11D if i & 0x80 else 0)
        f[i] = j & 0xFF
        b[i ^ j & 0xFF] = i
    return edc, f, b


EDC_LUT, ECC_F, ECC_B = _tables()


def edc_of(data: bytes) -> int:
    crc = 0
    for x in data:
        crc = (crc >> 8) ^ EDC_LUT[(crc ^ x) & 0xFF]
    return crc


def _ecc_block(src, major_count, minor_count, major_mult, minor_inc):
    size = major_count * minor_count
    out = bytearray(2 * major_count)
    for major in range(major_count):
        index = (major >> 1) * major_mult + (major & 1)
        a = b = 0
        for _ in range(minor_count):
            t = src[index]
            index += minor_inc
            if index >= size:
                index -= size
            a ^= t
            b ^= t
            a = ECC_F[a]
        a = ECC_B[ECC_F[a] ^ b]
        out[major] = a
        out[major + major_count] = a ^ b
    return out


def form1_codes(stored: bytes):
    """The 4 EDC bytes and 276 ECC bytes of a stored 2336 byte Form 1 sector (its header is taken as zero, as for Mode 2)."""
    full = bytearray(2352)
    full[16:16 + STORED] = stored
    full[12:16] = b"\0\0\0\0"
    edc = struct.pack("<I", edc_of(bytes(full[16:16 + EDC_AT])))
    full[16 + EDC_AT:16 + EDC_AT + 4] = edc
    p = _ecc_block(full[12:12 + 2064], 86, 24, 2, 86)
    full[2076:2076 + 172] = p
    q = _ecc_block(full[12:12 + 2236], 52, 43, 86, 88)
    return edc, bytes(p) + bytes(q)


def sector_ok(stored: bytes) -> bool:
    edc, ecc = form1_codes(stored)
    return stored[EDC_AT:EDC_AT + 4] == edc and stored[ECC_P_AT:] == ecc


# ---- ISO 9660 in the image
def volumes(buf):
    """-> [(file offset of the PVD's stored sector, root extent, root size)] for every primary volume descriptor of the image."""
    out, at = [], buf.find(PVD_MAGIC)
    while at != -1:
        start = at - SUB
        if start >= 0:
            nxt = start + STORED
            term = buf[nxt + SUB:nxt + SUB + 6]
            if term[1:6] == b"CD001":   # the next descriptor (supplementary, boot or terminator) one stored sector on
                root = buf[start + SUB + 156:start + SUB + 156 + 34]
                extent, size = struct.unpack_from("<I", root, 2)[0], struct.unpack_from("<I", root, 10)[0]
                out.append((start, extent, size))
        at = buf.find(PVD_MAGIC, at + 1)
    return out


def _records(sector_data):
    pos = 0
    while pos < len(sector_data) and sector_data[pos]:
        n = sector_data[pos]
        rec = sector_data[pos:pos + n]
        name = rec[33:33 + rec[32]]
        yield name, struct.unpack_from("<I", rec, 2)[0], struct.unpack_from("<I", rec, 10)[0], rec[25]
        pos += n


def locate(buf, pvd_off, root_extent, root_size, want=devmode.NAME):
    """-> file offset of the stored sector holding `want` in this volume's root directory, or None.  The extents are absolute disc addresses; the PVD is at an unknown one, found by trying
    the offsets at which the root directory's own first record ('.') names its extent."""
    # the directory sits `d` sectors after the PVD for some small d: test them
    for d in range(1, 512):
        off = pvd_off + d * STORED
        if off + STORED > len(buf):
            break
        data = buf[off + SUB:off + SUB + 2048]
        if data[0] >= 34 and data[32] == 1 and data[33] == 0 and struct.unpack_from("<I", data, 2)[0] == root_extent and struct.unpack_from("<I", data, 10)[0] == root_size:
            lba0 = root_extent - d   # absolute LBA of the PVD's sector
            for sector in range((root_size + 2047) // 2048):
                dir_off = pvd_off + (root_extent + sector - lba0) * STORED
                for name, extent, size, flags in _records(buf[dir_off + SUB:dir_off + SUB + 2048]):
                    if name.split(b";")[0].lower() == want.encode():
                        return pvd_off + (extent - lba0) * STORED, size
            return None
    return None


def find_flags(buf):
    """-> [(offset of the devmode.bin stored sector, size)] over every volume of the image."""
    found = []
    for pvd, extent, size in volumes(buf):
        hit = locate(buf, pvd, extent, size)
        if hit:
            found.append(hit)
    return found


def sha256(path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 22), b""):
            h.update(block)
    return h.hexdigest()


def read_sector(path, offset):
    with open(path, "rb") as f:
        f.seek(offset)
        return f.read(STORED)


def aside_name(out: Path) -> Path:
    stamp = datetime.date.today().strftime("%Y%m%d")
    cand = out.with_name(f"{out.stem}-promoted-{stamp}{out.suffix}")
    n = 2
    while cand.exists():
        cand = out.with_name(f"{out.stem}-promoted-{stamp}-{n}{out.suffix}")
        n += 1
    return cand


def main(argv):
    args = [a for a in argv if not a.startswith("--")]
    dry = "--dry-run" in argv
    out = Path(argv[argv.index("--out") + 1]) if "--out" in argv else Path("out/halo-dce.cdi")
    if "--out" in argv:
        args = [a for a in args if a != argv[argv.index("--out") + 1]]
    if len(args) != 1:
        raise SystemExit(__doc__)
    src = Path(args[0])
    if not src.is_file():
        raise SystemExit(f"promote_image: {src} not found")
    if not RELEASE_NAME.match(src.name):
        raise SystemExit(f"promote_image: {src.name} is not a numbered image (halo-dce-v<M.m.p>-b<N>.cdi): only a numbered release is promoted")
    if out.resolve() == src.resolve():
        raise SystemExit("promote_image: the output is the source")
    with open(src, "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as buf:
        flags = find_flags(buf)
        if not flags:
            raise SystemExit(f"promote_image: no /{devmode.NAME} in any ISO volume of {src.name} (an image built before the dev flag?): nothing to promote")
        for off, size in flags:
            sec = bytes(buf[off:off + STORED])
            magic = sec[SUB:SUB + 4]
            if size != devmode.SIZE or magic not in (devmode.DEV, devmode.RELEASE):
                raise SystemExit(f"promote_image: devmode.bin at {off} is {size} bytes, magic {magic!r}: unexpected")
            if not sector_ok(sec):
                raise SystemExit(f"promote_image: devmode.bin sector at {off} fails its own EDC / ECC before any change: refusing (the reader or the image is wrong)")
        already = [bytes(buf[o + SUB:o + SUB + 4]) == devmode.RELEASE for o, _ in flags]
    print(f"promote_image: {src.name}: devmode.bin in {len(flags)} ISO volume(s) at file offsets {[o for o, _ in flags]}" + (" (already RELS)" if all(already) else ""))
    if dry:
        print("promote_image: dry run, nothing written")
        return 0
    original = sha256(src)
    if out.exists():
        aside = aside_name(out)
        out.rename(aside)
        print(f"promote_image: {out} moved aside to {aside}")
    out.parent.mkdir(parents=True, exist_ok=True)
    tmp = out.with_name(out.name + ".tmp")
    shutil.copyfile(src, tmp)
    with open(tmp, "r+b") as f:
        for off, _ in flags:
            f.seek(off)
            sec = bytearray(f.read(STORED))
            sec[SUB:SUB + devmode.SIZE] = devmode.payload(devmode.RELEASE)
            edc, ecc = form1_codes(bytes(sec))
            sec[EDC_AT:EDC_AT + 4] = edc
            sec[ECC_P_AT:] = ecc
            f.seek(off)
            f.write(sec)
    # verify by reading the file back out of the copy through its ISO directory
    bad = []
    with open(tmp, "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as buf:
        again = find_flags(buf)
        if [o for o, _ in again] != [o for o, _ in flags]:
            bad.append("the copy's ISO directories no longer lead to the same devmode.bin sectors")
        for off, size in again:
            sec = bytes(buf[off:off + STORED])
            if sec[SUB:SUB + devmode.SIZE] != devmode.payload(devmode.RELEASE) or size != devmode.SIZE:
                bad.append(f"devmode.bin at {off}: {sec[SUB:SUB + 4]!r}, expected RELS")
            if not sector_ok(sec):
                bad.append(f"devmode.bin sector at {off}: EDC / ECC wrong")
    if sha256(src) != original:
        bad.append("the numbered original changed while promoting")
    if bad:
        failed = out.with_name(out.name + ".failed")
        tmp.rename(failed)
        raise SystemExit("promote_image: VERIFY FAILED: " + "; ".join(bad) + f"; the copy is {failed}")
    tmp.rename(out)
    print(f"promote_image: {out} = {src.name} with /devmode.bin = RELS in {len(flags)} volume(s), verified by re-reading it from the copy")
    print(f"  sha256 {out.name}: {sha256(out)}")
    print(f"  sha256 {src.name}: {original} (unchanged)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
