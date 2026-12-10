#!/usr/bin/env python3
"""List sound inventory of a map from the maintainer's disc. Usage: inventory.py <image> [map=a10]"""
import collections
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from halomap import HaloMap  # noqa: E402
from xiso import XIso  # noqa: E402

image = sys.argv[1]
mapname = sys.argv[2] if len(sys.argv) > 2 else "a10"
m = HaloMap(XIso(image).read_file(f"maps/{mapname}.map"))
sounds = list(m.sounds())
print(len(sounds), "sounds", sum(len(s["perms"]) for s in sounds), "permutations")
tot, cnt = collections.Counter(), collections.Counter()
for s in sounds:
    key = "/".join(s["name"].split("\\")[:3])
    for p in s["perms"]:
        tot[key] += p["size"]
        cnt[key] += 1
for k, v in tot.most_common(30):
    print(f"{v / 1e6:8.2f} MB  {cnt[k]:4d}  {k}")
print("total MB", sum(tot.values()) / 1e6)
print(collections.Counter((s["compression"], s["channels"], s["rate"]) for s in sounds))
for s in sounds[:2]:
    print(s["name"], s["perms"][:2])
