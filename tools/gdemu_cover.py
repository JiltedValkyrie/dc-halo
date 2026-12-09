"""The disc's cover in the openMenu launcher on a GDemu: writes the NA, EU or JP box art into GDMENU Card Manager's menu databases.

openMenu reads no picture from the disc. It finds a disc's art in three database files by the disc's product number (mkdcdisc -s), so
one product number has one cover. Each region writes under its own disc's number (DISC_KEYS: NA HALODCE001, EU HALODCE002), so one
card can hold both discs, each with its cover; JP has no disc yet and writes under HALODCE001. GDMENU Card Manager copies the three files from
its tools/openMenu/menu_data folder onto the SD card each time it rebuilds the card's menu:

  BOX_EX.DAT    box pictures, 256 x 256
  ICON_EX.DAT   icons, 128 x 128
  META.DAT      players, memory card blocks and a description for each disc

What this does, in order:
  1. Reads the three files. A missing or empty one stops everything: they hold every other disc's art, so a cover is never written
     from an empty base.
  2. Copies the three into a new backup folder and checks the copies byte for byte.
  3. Scales the region's 1080 x 1080 picture (assets_editable/halo-box-art-<REGION>.png, not in git) with Lanczos to a 256 x 256 box and
     a 128 x 128 icon, and turns each into a PVR texture (RGB565, square twiddled, a GBIX block: the format openMenu's own art uses).
  4. Adds this disc's entry to each database (an entry with the same key is replaced, all others kept) and swaps each file in whole:
     written beside it first, then renamed over it. META.DAT keeps an entry this disc already has; otherwise it gets one player and
     35 blocks (docs/GAME_GUIDE.md, the VMU table) with no description.

Then the card's menu has to be rebuilt in GDMENU Card Manager for the cover to reach the SD card.

    python tools/gdemu_cover.py --region NA --menu-data <Card Manager>/tools/openMenu/menu_data --backup <folder>

The launcher runs this with the build Python (it needs Pillow). Database layout: openMenu's packer, version 1: a 16 byte header ("DAT",
the byte 1, u32 chunk size, u32 entry count, u32 header chunks beyond the first), 16 bytes an entry (12 characters of key, NUL padded,
u32 chunk number), zeros to a chunk boundary, then the chunks, all one size. Little-endian.
"""
import argparse
import os
import struct
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
REGIONS = ("NA", "EU", "JP")
# openMenu's key is the disc's product number (mkdcdisc -s) without dashes. NA: the Makefile's HALODCE001. EU: HALODCE002, the EU copy of an
# image packed again with its own number and the EU cover inside (docs/BUILDS.md). JP has no disc of its own yet: it writes under HALODCE001
# and so replaces the NA cover on the US disc until a JP disc gets a number.
DISC_KEYS = {"NA": "HALODCE001", "EU": "HALODCE002", "JP": "HALODCE001"}
FILES = ("BOX_EX.DAT", "ICON_EX.DAT", "META.DAT")
BOX_SIDE, ICON_SIDE = 256, 128
GBIX_INDEX = 1001           # the global index openMenu's own art carries
PVR_RGB565, PVR_TWIDDLED = 0x01, 0x01
PVR_HEADER = 32             # GBIX block (16) and PVRT header (16)
HEADER, ENTRY = 16, 16
META_BYTES, META_TEXT = 384, 376
PLAYERS, VMU_BLOCKS = 1, 35


class CoverError(Exception):
    """A reason the cover was not written; nothing in menu_data has changed when it is raised before the swap."""


def source_picture(region, folder=None):
    return Path(folder or ROOT / "assets_editable") / f"halo-box-art-{region}.png"


def scaled(png, side):
    """The picture scaled to side x side with Lanczos, as RGB. Transparent pixels are laid on black (openMenu's art has no alpha)."""
    from PIL import Image
    with Image.open(png) as im:
        im.load()
        if im.size[0] != im.size[1]:
            raise CoverError(f"{Path(png).name} is {im.size[0]} x {im.size[1]}; the cover must be square")
        rgba = im.convert("RGBA")
    flat = Image.new("RGBA", rgba.size, (0, 0, 0, 255))
    flat.alpha_composite(rgba)
    return flat.convert("RGB").resize((side, side), Image.LANCZOS)


def twiddle_index(x, y):
    """Texel (x, y)'s place in a square twiddled texture: y's and x's bits interleaved, y's lowest first."""
    n = 0
    for bit in range(16):
        n |= ((y >> bit) & 1) << (2 * bit)
        n |= ((x >> bit) & 1) << (2 * bit + 1)
    return n


def to_pvr(img):
    """A square RGB picture as a PVR file: GBIX, PVRT, RGB565 twiddled, no mipmaps."""
    side = img.size[0]
    raw = img.tobytes()
    texels = [0] * (side * side)
    for y in range(side):
        for x in range(side):
            i = 3 * (y * side + x)
            texels[twiddle_index(x, y)] = ((raw[i] >> 3) << 11) | ((raw[i + 1] >> 2) << 5) | (raw[i + 2] >> 3)
    data = struct.pack(f"<{side * side}H", *texels)
    head = b"GBIX" + struct.pack("<III", 8, GBIX_INDEX, 0)
    head += b"PVRT" + struct.pack("<IBBHHH", len(data) + 8, PVR_RGB565, PVR_TWIDDLED, 0, side, side)
    return head + data


def dat_parse(blob, name):
    """(chunk size, {key: chunk}) in the file's order."""
    if len(blob) < HEADER or blob[:3] != b"DAT" or blob[3] != 1:
        raise CoverError(f"{name} is not an openMenu database (version 1)")
    chunk, count, _ = struct.unpack_from("<III", blob, 4)
    entries = {}
    for i in range(count):
        at = HEADER + ENTRY * i
        key = blob[at:at + 12].split(b"\0")[0].decode("ascii")
        number = struct.unpack_from("<I", blob, at + 12)[0]
        if chunk == 0 or (number + 1) * chunk > len(blob):
            raise CoverError(f"{name}: the entry {key} points past the end of the file")
        entries[key] = blob[number * chunk:(number + 1) * chunk]
    return chunk, entries


def dat_bytes(chunk, entries):
    """Lays a database out as openMenu's packer does: header, table, zeros to a chunk boundary, the chunks."""
    extra = (HEADER + ENTRY * len(entries)) // chunk
    out = b"DAT\x01" + struct.pack("<III", chunk, len(entries), extra)
    for i, key in enumerate(entries):
        out += key.encode("ascii").ljust(12, b"\0") + struct.pack("<I", extra + i + 1)
    out += b"\0" * ((extra + 1) * chunk - len(out))
    for key, data in entries.items():
        if len(data) != chunk:
            raise CoverError(f"the entry {key} is {len(data)} bytes; every entry of this database is {chunk}")
        out += data
    return out


def meta_record():
    """players, memory card blocks, an unused byte, network (none), genre and accessory flags (none), an empty description."""
    return struct.pack("<BBBBHH", PLAYERS, VMU_BLOCKS, 0, 0, 0, 0) + b"\0" * META_TEXT


def read_bases(menu_data):
    """{name: bytes} of the three databases; refuses a missing or empty one."""
    menu_data = Path(menu_data)
    bases = {}
    for name in FILES:
        path = menu_data / name
        if not path.is_file():
            raise CoverError(f"{name} is missing in {menu_data}: open GDMENU Card Manager once so it has its menu files, then try again")
        blob = path.read_bytes()
        if not dat_parse(blob, name)[1]:
            raise CoverError(f"{name} in {menu_data} has no entries: a cover is never written from an empty base")
        bases[name] = blob
    return bases


def backup(bases, backup_root, stamp=None):
    """Copies the three databases into a new folder under backup_root and checks each copy; returns the folder."""
    base = Path(backup_root) / (stamp or time.strftime("%Y%m%d-%H%M%S"))
    folder, n = base, 1
    while folder.exists():   # two writes in one second: a second folder, never into an old backup
        n += 1
        folder = base.with_name(f"{base.name}-{n}")
    folder.mkdir(parents=True)
    for name, blob in bases.items():
        (folder / name).write_bytes(blob)
        if (folder / name).read_bytes() != blob:
            raise CoverError(f"the backup of {name} in {folder} does not match: nothing was written")
    return folder


def merged(bases, picture, key):
    """{name: new bytes}: each database with the entry `key` (a disc's product number) added or replaced."""
    out = {}
    for name, side in (("BOX_EX.DAT", BOX_SIDE), ("ICON_EX.DAT", ICON_SIDE)):
        blob = to_pvr(scaled(picture, side))
        chunk, entries = dat_parse(bases[name], name)
        if chunk != len(blob):
            raise CoverError(f"{name} holds entries of {chunk} bytes; a {side} x {side} texture is {len(blob)}")
        entries[key] = blob
        out[name] = dat_bytes(chunk, entries)
    chunk, entries = dat_parse(bases["META.DAT"], "META.DAT")
    if chunk != META_BYTES:
        raise CoverError(f"META.DAT holds records of {chunk} bytes, not {META_BYTES}")
    entries.setdefault(key, meta_record())
    out["META.DAT"] = dat_bytes(chunk, entries)
    return out


def write_cover(region, menu_data, backup_root, source_folder=None, stamp=None):
    """Backs up and rewrites the three databases with the region's cover. Returns the lines of a short report."""
    region = region.upper()
    if region not in REGIONS:
        raise CoverError(f"the region is NA, EU or JP, not {region}")
    picture = source_picture(region, source_folder)
    if not picture.is_file():
        names = ", ".join(source_picture(r, source_folder).name for r in REGIONS)
        raise CoverError(f"no {region} cover picture: {picture.name} is not in {picture.parent}. The covers are {names} in that folder; they are not in git")
    menu_data = Path(menu_data)
    bases = read_bases(menu_data)
    key = DISC_KEYS[region]
    new = merged(bases, picture, key)   # everything that can fail on the picture or the databases fails here, before anything is written
    saved = backup(bases, backup_root, stamp)
    try:
        for name, blob in new.items():
            part = menu_data / (name + ".new")
            part.write_bytes(blob)
            os.replace(part, menu_data / name)
    except OSError as e:
        raise CoverError(f"{e}. The old files are in {saved}: copy them back into {menu_data}") from e
    counts = {name: len(dat_parse(blob, name)[1]) for name, blob in new.items()}
    return [f"Wrote the {region} cover for the disc {key} into {menu_data}.",
            "Entries: " + ", ".join(f"{n} {counts[n]}" for n in FILES) + ".",
            f"Backup of the old files: {saved}",
            "Rebuild the card's menu in GDMENU Card Manager to put it on the SD card."]


def main(argv=None):
    ap = argparse.ArgumentParser(description="Writes the NA, EU or JP cover into GDMENU Card Manager's openMenu databases (backup first).")
    ap.add_argument("--region", required=True, choices=REGIONS)
    ap.add_argument("--menu-data", required=True, help="GDMENU Card Manager's tools/openMenu/menu_data folder")
    ap.add_argument("--backup", required=True, help="a folder for the backups; each run makes a new dated folder in it")
    ap.add_argument("--source", help="the folder with halo-box-art-<REGION>.png (default: assets_editable)")
    a = ap.parse_args(argv)
    try:
        print("\n".join(write_cover(a.region, a.menu_data, a.backup, a.source)))
    except (CoverError, OSError, ValueError, struct.error, UnicodeError) as e:
        print(f"Cover not written: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
