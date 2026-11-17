"""Put the public DCE directory config on a disc with ONLINE SETUP: DIRDCE.CFG at the disc root (#339).

The config holds the directory's HTTPS origin, its pinned Ed25519 master public key and the DER trust anchor
(tools/net/configure_directory.py --family dce makes it). These are public values: the repo's config/dirdce.cfg is the default, never a secret in the
repository. The disc build (DIRECTORY_CONSOLE_SETUP=1) reads the file DIRECTORY_CONFIG_FILE names (make
variable or environment, else the config/config.local key of the same name, else config/dirdce.cfg).

--disc SOURCE OUTPUT [--config PATH]: checks PATH (a DCEDIR01 / DCEDIR02 header of this source's network
version), copies it to OUTPUT/DIRDCE.CFG and prints the mkdcdisc -f arguments. No PATH and no file in SOURCE:
one warning line, no arguments, the build goes on (the disc's ONLINE SETUP then says "This disc cannot go
online."; campaign and stock MP images stay as they were). A file already staged in SOURCE must match PATH when
one is given; mkdcdisc packages it as it is. SOURCE stays untouched.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from tools.net import configure_directory  # noqa: E402

NAME = "DIRDCE.CFG"


def check(data: bytes) -> None:
    """ValueError unless data is a DCE directory config of this source's network version (directory_runtime_endpoint's header)."""
    if len(data) < 46 or data[:8] not in (b"DCEDIR01", b"DCEDIR02"):
        raise ValueError("not a DCE directory config (make it with tools/net/configure_directory.py --family dce)")
    have, want = struct.unpack_from("<H", data, 8)[0], configure_directory.network_version("dce")
    if have != want:
        raise ValueError(f"version {have}, source says {want}; make it again with tools/net/configure_directory.py --replace")


def disc_args(source: Path, output: Path, config: Path | None) -> list[str]:
    staged = source / NAME
    if staged.exists():
        data = staged.read_bytes()
        check(data)
        if config is not None and config.read_bytes() != data:
            raise ValueError(f"staged {NAME} differs from DIRECTORY_CONFIG_FILE")
        return []
    if config is None:
        print(f"disc: warning: DIRECTORY_CONFIG_FILE not set; this disc has no {NAME}, ONLINE SETUP will say it cannot go online", file=sys.stderr)
        return []
    if not config.is_file():
        raise ValueError("DIRECTORY_CONFIG_FILE names no file")
    data = config.read_bytes()
    check(data)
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
    p.add_argument("--disc", nargs=2, type=Path, metavar=("SOURCE", "OUTPUT"), required=True)
    p.add_argument("--config", default="", help="the config file; empty = none")
    args = p.parse_args(argv)
    try:
        print(disc_words(disc_args(args.disc[0], args.disc[1], Path(args.config) if args.config else None)))
    except (ValueError, OSError) as e:
        print(f"{NAME}: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
