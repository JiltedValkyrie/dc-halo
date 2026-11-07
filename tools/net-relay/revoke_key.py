#!/usr/bin/env python3
"""Operator, on the server, as root: revoke one key by its 16-hex key id, then restart the directory.
  python3 /opt/halo/relay/revoke_key.py <key id>
Removes it from approved.json and adds it to the refused list, so public sign-up cannot re-add it.
A listing it already holds ends within 90 s of the restart: listings live in memory."""
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys


def revoke(key, private, refused=None):
    if not re.fullmatch('[0-9a-f]{16}', key):
        raise SystemExit('key id is 16 lowercase hex characters')
    path = Path(private)/'approved.json'
    rows = json.loads(path.read_text())
    keep = [r for r in rows if hashlib.sha256(bytes.fromhex(r['public_key'].removeprefix('ed25519:'))).hexdigest()[:16] != key]
    temp = str(path)+'.new'
    with open(temp, 'w') as f:
        json.dump(keep, f, indent=1)
    shutil.copymode(path, temp)
    if os.geteuid() == 0:
        try:
            shutil.chown(temp, 'halo', 'halo')
        except LookupError:
            pass
    os.replace(temp, path)
    with open(refused or Path(private)/'revoked.txt', 'a') as f:
        f.write(key+'\n')
    return len(rows)-len(keep)


if __name__ == '__main__':
    removed = revoke(sys.argv[1], '/var/lib/halo/private', '/var/lib/halo/signup/revoked.txt')
    subprocess.run(['systemctl', 'restart', 'halo-directory'], check=True)
    print(f'Removed {removed} key.')
