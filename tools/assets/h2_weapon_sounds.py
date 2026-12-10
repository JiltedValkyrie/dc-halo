#!/usr/bin/env python3
r"""Every sound a Halo 2 weapon's tags reference, and where (read-only; writes nothing).

  python tools/assets/h2_weapon_sounds.py <map> [<weapon path>] [--gun <key>]

The Halo 2 weapon tag does not carry its sounds in one block: the fire and dry-fire sounds sit in the weapon tag, the pick-up sound too, the empty-trigger effect and the
material effects (the drop sounds, one per surface material) are tags the weapon names, and the first person graph names the reload, ready and melee sounds. This reads
each of those tags and lists the sounds it finds, so a new gun's row in mp_h2_guns.GUNS (its `sounds` and `unplayed`) can be written from the data instead of guessed:

  weapon          a word of the weapon tag that is a sound reference (offset in the tag)
  effect <name>   a sound reference inside an effect the weapon names (offset in that effect)
  foot <material> the drop sounds of the weapon's material effects: element 10 of the foot tag, one row per surface material
  graph           a sound reference of the weapon's first person graph (masterchief)

With --gun, each sound is also marked `baked` (the gun's table plays it from a weapons.bin slot) or `not baked` (nothing plays it yet: add a row, or list it under `unplayed`).
Which graph clip plays a graph sound (the sound events at a frame of a clip) is not read here: the table's graph slots (fp:<n>) stay a decision for the person adding the gun.
Offsets of the fields: dce_notes h2_battle_rifle.md."""
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

FOOT_DROP_ELEMENT = 10     # the foot (material effects) tag: 21 elements of 24 bytes, element 10 holds the drop sounds (24 bytes a row, material name string id at +16)


def _words(m, tag):
    """(offset in the tag, u32 word) of every aligned word of a tag's data"""
    o = m.off(tag[2])
    raw = m.m[o:o + tag[3]]
    return [(i, struct.unpack_from("<I", raw, i)[0]) for i in range(0, len(raw) - 3, 4)]


def references(m, weapon: str, graph: str | None = None) -> list:
    """-> [dict(sound=path, where=str)] in the order found; a sound found twice is listed twice"""
    sounds = {t[1]: t[4] for t in m.tags if t[0] == "snd!"}
    kinds = {t[1]: t for t in m.tags if t[0] in ("effe", "foot")}
    out = []
    w = m.tag("weap", weapon)
    for at, v in _words(m, w):
        if v in sounds:
            out.append(dict(sound=sounds[v], where=f"weapon +{at:#x}"))
        elif v in kinds and kinds[v][0] == "effe":
            for eat, ev in _words(m, kinds[v]):
                if ev in sounds:
                    out.append(dict(sound=sounds[ev], where=f"effect {kinds[v][4].split(chr(92))[-1]} +{eat:#x}"))
        elif v in kinds and kinds[v][0] == "foot":
            t = kinds[v]
            o = m.off(t[2])
            raw = m.m[o:o + t[3]]
            n, a = struct.unpack_from("<iI", raw, 0)
            e0 = m.off(a) - o
            if n > FOOT_DROP_ELEMENT:
                c, ad = struct.unpack_from("<iI", raw, e0 + 24 * FOOT_DROP_ELEMENT + 8)
                base = m.off(ad) - o if c > 0 else 0
                for i in range(max(c, 0)):
                    _g, d, _g2, _d2, sid, _f1, _f2 = struct.unpack_from("<4IIHH", raw, base + 24 * i)
                    if d in sounds:
                        out.append(dict(sound=sounds[d], where=f"foot {m.sid(sid) or hex(sid)}"))
    if graph:
        g = m.tag("jmad", graph)
        for at, v in _words(m, g):
            if v in sounds:
                out.append(dict(sound=sounds[v], where=f"graph +{at:#x}"))
    return out


def coverage(refs: list, gun: dict) -> list:
    """refs with `baked` set from the gun's table: the sound's leaf name is a row of gun["sounds"]"""
    baked = {s["name"] for s in gun["sounds"]}
    return [dict(r, baked=r["sound"].split("\\")[-1] in baked) for r in refs]


def main(argv):
    import h2map
    import mp_h2_guns as guns
    gun = None
    if "--gun" in argv:
        i = argv.index("--gun")
        gun = guns.gun(argv[i + 1])
        del argv[i:i + 2]
    if not argv:
        print(__doc__)
        return 2
    path = h2map.find_map(argv[0])
    weapon = argv[1] if len(argv) > 1 else gun["weapon"]
    graph = guns.graph_path(gun) if gun else None
    with h2map.H2Map(path) as m:
        refs = coverage(references(m, weapon, graph), gun) if gun else references(m, weapon, graph)
    for r in refs:
        mark = "" if "baked" not in r else ("   baked" if r["baked"] else "   not baked")
        print(f"{r['sound']:70} {r['where']}{mark}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
