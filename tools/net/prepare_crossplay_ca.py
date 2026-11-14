"""Put the public game list's trust anchor on a stage: XPLISTCA.DER at the disc root.

The file is ISRG Root X2, the public root its certificate chains to. No secret.
Crossplay images only; a stage without it shows a missing certificate message.

For mp-disc, --disc SOURCE OUTPUT writes a missing anchor into the build's own
OUTPUT directory and prints mkdcdisc -f arguments. SOURCE stays untouched. An
anchor already in SOURCE must match the pin and needs no duplicate disc file.
"""
import argparse
import base64
import hashlib
from pathlib import Path

ROOT_PEM = Path(__file__).resolve().parent / "crossplay_roots" / "isrg-root-x2.pem"
ROOT_SHA256 = "69729b8e15a86efc177a57afb7171dfc64add28c2fca8cf1507e34453ccb1470"
MAX_ANCHOR = 2048  # src/net/crossplay_provider.c job buffer


def anchor():
    lines = ROOT_PEM.read_text().split()
    body = "".join(lines[lines.index("CERTIFICATE-----") + 1:lines.index("-----END")])
    der = base64.b64decode(body)
    if hashlib.sha256(der).hexdigest() != ROOT_SHA256 or len(der) > MAX_ANCHOR:
        raise ValueError("trust anchor does not match the pinned root")
    return der


def stage(directory: Path) -> Path:
    out = directory / "XPLISTCA.DER"
    out.write_bytes(anchor())
    return out


def disc_args(source: Path, output: Path) -> list[str]:
    """Supply the pinned anchor without changing the shared asset stage."""
    der = anchor()
    existing = source / "XPLISTCA.DER"
    if existing.exists():
        if existing.read_bytes() != der:
            raise ValueError("staged XPLISTCA.DER does not match the pinned root")
        return []
    output.mkdir(parents=True, exist_ok=True)
    path = output / "XPLISTCA.DER"
    path.write_bytes(der)
    return ["-f", str(path)]


def disc_words(args):
    """#338: the Makefile reads this list word-split ($$(tr -d '\\r' < exec_files.txt)): a space in a path would split it, so none may have one"""
    for a in args:
        if not a or any(ch.isspace() for ch in a):
            raise ValueError(f"disc list argument {a!r} has a space (the Makefile splits the list on spaces)")
    return " ".join(args)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("stage", type=Path)
    p.add_argument("--disc", type=Path, help="shared asset stage; emit mkdcdisc arguments")
    args = p.parse_args()
    if args.disc is None:
        print(stage(args.stage))
    else:
        print(disc_words(disc_args(args.disc, args.stage)))
