"""Turn a captured public list into a committable test fixture: same row count, fields and
reasons, but names, rosters and invites replaced so no player or host name is stored.

usage: make_crossplay_fixture.py CAPTURE OUT
"""
import hashlib
import sys
from pathlib import Path

out = []
for i, line in enumerate(Path(sys.argv[1]).read_bytes().decode("utf8", "replace").split("\n")):
    if not line:
        continue
    f = line.split("\t")
    f[0] = hashlib.sha256(f[0].encode()).hexdigest()
    f[1] = "Game %d" % i
    if len(f) > 11:
        f[11] = ""  # roster
    out.append("\t".join(f))
Path(sys.argv[2]).write_text("\n".join(out) + "\n", encoding="utf8", newline="\n")
