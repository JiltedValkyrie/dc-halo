"""Put the official crossplay servers on a crossplay disc: XPPINS.CFG at the disc root.

Deployment identity never lives in the repository. mp-disc (MP_CHUPATHINGY=1) reads the
file XP_OFFICIAL_PINS_FILE names (make variable, else the config/config.local key of the
same name; layout in config/xppins.example.cfg). The rules are those of
crossplay_official_parse (src/net/crossplay_official.c):
  1 to 4 lines "<invite><TAB><name>", LF or CRLF, last line ending optional;
  invite 64 lowercase hex (first 32 = the host's key hash), name 1 to 15 printable ASCII;
  no blank line, no repeated key hash, at most 328 bytes.
A file that breaks one is refused here, so no disc carries one. Messages give line
numbers, never invites.

--disc SOURCE OUTPUT [--pins PATH]: copies PATH to OUTPUT/XPPINS.CFG and prints the
mkdcdisc -f arguments. No PATH and no file in SOURCE: one warning line, no arguments, and the
disc has no official server (broadband still lists every v42 server; a modem with crossplay on
joins nothing). A file already in the SOURCE stage must pass the rules, and match PATH when one
is given; it needs no duplicate. A staged file with no PATH is REFUSED (networking review C8,
2026-11-09): mkdcdisc packages the staged file as it is, so the disc would ship official servers
that the build's settings say are not there. The tool never deletes it; remove it by hand (to the
Recycle Bin) or set XP_OFFICIAL_PINS_FILE. SOURCE stays untouched.
--check PATH: the rules only.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import sys

NAME = "XPPINS.CFG"
PIN_MAX = 4
NAME_MAX = 15
INVITE_HEX = 64
HASH_HEX = 32
FILE_MAX = PIN_MAX * (INVITE_HEX + 1 + NAME_MAX + 2)  # CROSSPLAY_OFFICIAL_FILE_MAX
HEX = frozenset(b"0123456789abcdef")


def parse(data: bytes) -> list[tuple[str, str]]:
    """[(invite, name)] in file order, or ValueError."""
    if not data:
        raise ValueError("empty file")
    if len(data) > FILE_MAX:
        raise ValueError(f"longer than {FILE_MAX} bytes")
    lines = data.split(b"\n")
    if data.endswith(b"\n"):
        lines.pop()
    pins, hashes = [], set()
    for number, line in enumerate(lines, 1):
        if len(pins) == PIN_MAX:
            raise ValueError(f"more than {PIN_MAX} lines")
        ended = number < len(lines) or data.endswith(b"\n")
        if ended and line.endswith(b"\r"):  # CR only as part of CRLF
            line = line[:-1]
        if len(line) < INVITE_HEX + 2 or line[INVITE_HEX] != 0x09:
            raise ValueError(f"line {number}: want 64 hex, a tab, then a name")
        invite, name = line[:INVITE_HEX], line[INVITE_HEX + 1:]
        if any(c not in HEX for c in invite):
            raise ValueError(f"line {number}: invite must be 64 lowercase hex")
        if len(name) > NAME_MAX:
            raise ValueError(f"line {number}: name longer than {NAME_MAX} characters")
        if any(c < 0x20 or c > 0x7E for c in name):
            raise ValueError(f"line {number}: name must be printable ASCII")
        if invite[:HASH_HEX] in hashes:
            raise ValueError(f"line {number}: same key hash as an earlier line")
        hashes.add(invite[:HASH_HEX])
        pins.append((invite.decode("ascii"), name.decode("ascii")))
    return pins


def disc_args(source: Path, output: Path, pins: Path | None) -> list[str]:
    staged = source / NAME
    if staged.exists():
        data = staged.read_bytes()
        try:
            parse(data)
        except ValueError as e:
            raise ValueError(f"staged {NAME}: {e}") from None
        if pins is None:
            raise ValueError(f"staged {NAME} would ship official servers but XP_OFFICIAL_PINS_FILE is unset; "
                             "remove the staged file by hand (Recycle Bin) or set the pins file")
        if pins.read_bytes() != data:
            raise ValueError(f"staged {NAME} differs from XP_OFFICIAL_PINS_FILE")
        return []
    if pins is None:
        print("mp-disc: warning: XP_OFFICIAL_PINS_FILE not set; this disc has no official crossplay servers", file=sys.stderr)
        return []
    if not pins.is_file():
        raise ValueError("XP_OFFICIAL_PINS_FILE names no file")
    data = pins.read_bytes()
    parse(data)
    output.mkdir(parents=True, exist_ok=True)
    path = output / NAME
    path.write_bytes(data)
    return ["-f", str(path)]


def disc_words(args):
    """#338: the Makefile reads this list word-split ($$(tr -d '\\r' < exec_files.txt)): a space in a path would split it, so none may have one"""
    for a in args:
        if not a or any(ch.isspace() for ch in a):
            raise ValueError(f"disc list argument {a!r} has a space (the Makefile splits the list on spaces)")
    return " ".join(args)


def main(argv=None) -> int:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--disc", nargs=2, type=Path, metavar=("SOURCE", "OUTPUT"))
    p.add_argument("--pins", default="", help="the pins file; empty = none")
    p.add_argument("--check", type=Path)
    args = p.parse_args(argv)
    try:
        if args.check is not None:
            print(f"{NAME}: {len(parse(args.check.read_bytes()))} official servers")
        elif args.disc is not None:
            print(disc_words(disc_args(args.disc[0], args.disc[1], Path(args.pins) if args.pins else None)))
        else:
            p.error("give --disc or --check")
    except (ValueError, OSError) as e:
        print(f"{NAME}: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
