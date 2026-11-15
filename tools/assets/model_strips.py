"""Strip-friendly triangle order for a model part (F-MODEL-STRIP-ORDER, Cortana 2026-11-15; PERF_PLAN phase 10 without the format change).

level.c draw_part joins a triangle onto the running strip when it shares the strip's LAST edge (mstrip_put: one vertex sent instead of three). That join only sees
the order the indices are stored in, and a model part came out of the source in an order that rarely continues an edge: 2.20 vertices sent per triangle on the
baked d40 models. This reorders the triangles of a part so the same runtime join finds longer strips: the same triangles, each triple only rotated (a cyclic
rotation keeps the winding, and back_facing is the triple product, which a rotation does not change), no new format, no loader or draw change.

Only a part drawn in the opaque or the alpha-tested list (shader kind 0 or 3) is reordered: the PVR z-buffers those, so a different triangle order draws the same
picture; a blended part's triangles blend in list order and stay as they are.

order_triangles(indices) -> indices (a flat list, 3 per triangle). Deterministic: the same input is the same output byte for byte."""
from collections import defaultdict

STRIP_KINDS = (0, 3)   # convert_bsp.base_map: 0 opaque, 3 alpha tested


def _edge(a, b):
    return (a, b) if a < b else (b, a)


def _canonical(t):
    """The rotation of a triple that starts at its smallest vertex: two triples are the same triangle with the same winding exactly when these are equal."""
    a, b, c = t
    m = min(a, b, c)
    return (a, b, c) if a == m else (b, c, a) if b == m else (c, a, b)


def order_triangles(indices):
    n = len(indices) // 3
    tris = [(indices[3 * i], indices[3 * i + 1], indices[3 * i + 2]) for i in range(n)]
    if n < 3:
        return list(indices)
    edge = defaultdict(list)
    for t, (a, b, c) in enumerate(tris):
        for e in (_edge(a, b), _edge(b, c), _edge(a, c)):
            edge[e].append(t)
    used = [False] * n

    def free_neighbours(t):
        a, b, c = tris[t]
        return sum(1 for e in (_edge(a, b), _edge(b, c), _edge(a, c)) for u in edge[e] if u != t and not used[u])

    start = sorted(range(n), key=lambda t: (free_neighbours(t), t))   # the most isolated triangle first: it has the fewest chances to join later
    out = []
    for st in start:
        if used[st]:
            continue
        used[st] = True
        a, b, c = tris[st]
        rot = (a, b, c)
        for r in ((a, b, c), (b, c, a), (c, a, b)):   # the strip starts as the triple is sent: its last edge is (r1, r2)
            if any(not used[u] for u in edge[_edge(r[1], r[2])]):
                rot = r
                break
        out.append(rot)
        s1, s2 = rot[1], rot[2]
        while True:
            pick, best = None, 1 << 30
            for u in edge[_edge(s1, s2)]:
                if used[u]:
                    continue
                d = free_neighbours(u)
                if d < best or (d == best and u < pick):
                    pick, best = u, d
            if pick is None:
                break
            used[pick] = True
            t = tris[pick]
            out.append(t)
            s1, s2 = s2, next(v for v in t if v != s1 and v != s2)
    if len(out) != n or sorted(map(_canonical, out)) != sorted(map(_canonical, tris)):
        raise ValueError("model_strips: the reordered part is not the same triangle set")
    return [v for t in out for v in t]


def vertices_sent(indices):
    """The vertices level.c draw_part sends for a part in this order, no culling and no clipping: the runtime join of mstrip_put (the last edge, in the three
    orders draw_part tests)."""
    sent, s1, s2, opened = 0, None, None, False
    for i in range(0, len(indices) - 2, 3):
        a, b, c = indices[i], indices[i + 1], indices[i + 2]
        nxt = None
        if opened:
            if (a == s1 and b == s2) or (a == s2 and b == s1):
                nxt = c
            elif (b == s1 and c == s2) or (b == s2 and c == s1):
                nxt = a
            elif (a == s1 and c == s2) or (a == s2 and c == s1):
                nxt = b
        if nxt is not None:
            sent += 1
            s1, s2 = s2, nxt
        else:
            sent += 3
            s1, s2 = b, c
            opened = True
    return sent
