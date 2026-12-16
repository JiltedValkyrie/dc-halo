"""Thins or removes punch-through foliage in a Halo 2 arena's level file.

Foliage is drawn as loose cards (leaves, fronds, vines): each card is a few triangles that
share vertices only with themselves. A card cannot be merged by the shell cut (every
vertex sits on an open edge), so this drops whole cards instead.

CUTS[arena] maps a shader name to the share of that shader's cards to drop (by vertices):
1.0 drops every card, less drops the smallest cards first. Cards that touch the outer
EDGE_SHARE of their chunk's box are kept, so the silhouette stays. A chunk keeps its place in
the file: its strips are rewritten without the dropped cards and its index count shrinks, so
the dropped vertices stay in the file but are never drawn. The kept data, the owners and the
collision are untouched. Run again on the same file: no change."""
import json
import struct
from pathlib import Path

import numpy as np

THIRD = 1.0 / 3.0
EDGE_SHARE = 0.1
CUTS = {
    "gemini": {"tree_ancient_leaves": 1.0},
    "cyclotron": {"bush_vine": THIRD, "alder_leaf": THIRD, "swordfern": THIRD, "salal": THIRD,
                  "palm_frond_a": THIRD, "phalaenopsis": THIRD},
    "warlock": {"weeds_brown": THIRD, "swordfern": THIRD, "grass_hang": THIRD,
                "tree_ancient_leaves": THIRD, "vines": THIRD},
    "zanzibar": {"treefol": THIRD, "palm_frond_a": THIRD},
    "h2_beavercreek": {"tree_leafy_leaves": THIRD},
}
CHUNK_BYTES = 48
MATERIAL_BYTES = 16
BASE_OFFSET = 8
VERTEX_FLOATS = 8
CHUNK_FIRST_INDEX = 4
CHUNK_INDEX_COUNT = 8
INDEX_BYTES = 2


def named_bases(report, names):
    rows = json.loads(Path(report).read_text())["h2_materials"]
    out = {}
    for r in rows:
        shader = r["shader"].split(chr(92))[-1]
        if shader in names and r["tag"] is not None:
            out[r["tag"]] = shader
    return out


def read_strips(indices):
    strips, i = [], 0
    while i < len(indices):
        n = int(indices[i])
        strips.append([int(x) for x in indices[i + 1:i + 1 + n]])
        i += 1 + n
    return strips


def cards_of(strips):
    """Strip numbers grouped by the vertices they share (union by vertex)."""
    parent = {}

    def find(x):
        while parent.setdefault(x, x) != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    for s in strips:
        for v in s[1:]:
            parent[find(v)] = find(s[0])
    groups = {}
    for k, s in enumerate(strips):
        groups.setdefault(find(s[0]), []).append(k)
    return list(groups.values())


def strip_area(pos, s):
    total = 0.0
    for k in range(len(s) - 2):
        a, b, c = pos[s[k]], pos[s[k + 1]], pos[s[k + 2]]
        total += 0.5 * float(np.linalg.norm(np.cross(b - a, c - a)))
    return total


def drop_plan(strips, pos, share):
    """Strip numbers to drop from one chunk: smallest cards first, outline cards kept."""
    cards = cards_of(strips)
    if share >= 1.0:
        return {k for card in cards for k in card}, len(cards)
    used = sorted({v for s in strips for v in s})
    lo, hi = pos[used].min(0), pos[used].max(0)
    edge = (hi - lo) * EDGE_SHARE
    info = []
    for card in cards:
        verts = {v for k in card for v in strips[k]}
        pts = pos[sorted(verts)]
        outline = bool(((pts < lo + edge) | (pts > hi - edge)).any())
        info.append((outline, sum(strip_area(pos, strips[k]) for k in card), len(verts), card))
    budget = share * sum(i[2] for i in info)
    dropped, spent = set(), 0
    for outline, area, nv, card in sorted((i for i in info if not i[0]), key=lambda i: (i[1], i[3][0])):
        if spent >= budget:
            break
        dropped.update(card)
        spent += nv
    return dropped, len(cards)


def apply_file(path, bases, cuts):
    """-> {shader: [cards before, cards dropped, vertices before, vertices after]}."""
    data = bytearray(Path(path).read_bytes())
    counts = struct.unpack_from("<7I", data, 8)
    offs = struct.unpack_from("<7I", data, 64)
    index = np.frombuffer(bytes(data), "<u2", counts[4], offs[4])
    verts = np.frombuffer(bytes(data), "<f4", counts[3] * VERTEX_FLOATS, offs[3]).reshape(-1, VERTEX_FLOATS)
    report = {}
    for i in range(counts[2]):
        at = offs[2] + CHUNK_BYTES * i
        material, first_index, index_count, first_vertex, vertex_count = struct.unpack_from("<2xHIIII", data, at)
        base = struct.unpack_from("<I", data, offs[0] + MATERIAL_BYTES * material + BASE_OFFSET)[0]
        if base not in bases or index_count == 0:
            continue
        shader = bases[base]
        strips = read_strips(index[first_index:first_index + index_count])
        pos = verts[first_vertex:first_vertex + vertex_count, :3].astype(np.float64)
        dropped, n_cards = drop_plan(strips, pos, cuts[shader])
        kept = [s for k, s in enumerate(strips) if k not in dropped]
        words = [w for s in kept for w in [len(s)] + s]
        before = len({v for s in strips for v in s})
        after = len({v for s in kept for v in s})
        row = report.setdefault(shader, [0, 0, 0, 0])
        row[0] += n_cards
        row[1] += len(cards_of(strips)) - len(cards_of(kept)) if kept else n_cards
        row[2] += before
        row[3] += after
        end = offs[4] + INDEX_BYTES * first_index
        data[end:end + INDEX_BYTES * len(words)] = struct.pack(f"<{len(words)}H", *words) if words else b""
        struct.pack_into("<I", data, at + CHUNK_INDEX_COUNT, len(words))
    Path(path).write_bytes(bytes(data))
    return report


def ensure(folder, name):
    """Applies CUTS[name] once: a no-op when <name>.h2b.json carries the same card_cut record."""
    folder = Path(folder)
    report = folder / f"{name}.h2b.json"
    if name not in CUTS or not report.is_file():
        return
    record = json.loads(report.read_text())
    if record.get("card_cut", {}).get("shaders") == CUTS[name]:
        return
    bases = named_bases(report, CUTS[name])
    done = {}
    for stem in (name, name + ".objects"):
        path = folder / f"{stem}.dcb"
        if path.is_file():
            done[stem] = apply_file(path, bases, CUTS[name])
    record["card_cut"] = {"shaders": CUTS[name], "result": done}
    report.write_text(json.dumps(record, indent=1))
    return done
