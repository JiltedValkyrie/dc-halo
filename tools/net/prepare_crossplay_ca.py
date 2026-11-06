"""Put the public game list's trust anchor on a stage: XPLISTCA.DER at the disc root.

The file is ISRG Root X2, the public root its certificate chains to. No secret.
Crossplay images only; a stage without it shows a missing certificate message.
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


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("stage", type=Path)
    print(stage(p.parse_args().stage))
