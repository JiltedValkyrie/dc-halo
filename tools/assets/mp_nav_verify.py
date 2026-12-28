#!/usr/bin/env python3
"""Verify a baked MP bot nav (mpnav.bin, tools/assets/mp_nav_bake.py) against its map (host, read-only, no runtime cost).

  python tools/assets/mp_nav_verify.py [--assets <assets_build>] [map ...]       (default: the 13 MP maps; nothing is written)
  python tools/assets/mp_nav_verify.py --map <host> --arena <h2 map>             (a hosted Halo 2 map: mpnav_<h2>.bin + mpgame_<h2>.bin)

Per map: nodes, links (walk / drop / teleport), and for every netgame point the bots go to (player starts, flags, item spots) the node mp_nav_nearest would pick (height x3):
  FAR      the nearest node is more than NEAR_MAX wu from the point (a bot walks the last stretch straight: a platform step or a wall may be in the way)
  ISLAND   the point's node is not reachable (directed links, drops one way) from the biggest strongly connected piece of the graph: a bot cannot get there
  TRAP     the point's node is reachable but the biggest piece is not reachable from it: a bot gets there and can never leave
and, with the map's placed scenery (objcoll.pak + placements.json, as mp_nav_bake.SceneryColl): nodes inside a scenery solid, walk links through one.
Exit status 1 when a map has a start or a CTF flag that is FAR, a ladder segment (a CLIMBABLE surface of the .dcm) with no climb route, or a scenery violation (an item or another netgame point that is FAR is reported with its reason as a known exception, TRAP and ISLAND are reported only: TRAP = a point in a big piece the baker cannot leave, the b8 climb topic; ISLAND: an ISLAND is a deck a bot can leave by a drop but not climb back onto; HYPOTHESIS: the
real mover may climb a step the baker does not link)."""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import mp_nav_bake as nb  # noqa: E402

NEAR_MAX = nb.NEAR_MAX   # wu a netgame point may be from its nearest node before it is reported FAR (the bake's prune guard uses the same number)
MP_MAPS = ("beavercreek", "sidewinder", "damnation", "ratrace", "prisoner", "hangemhigh", "chillout", "carousel", "boardingaction", "bloodgulch", "wizard", "putput", "longest")


components, reach = nb.components, nb.reach


def analyse(nodes, out, points):
    """-> (biggest piece size, [(label, point, node, distance, status)]) for the named netgame points [(label, (x, y, z))]."""
    comp, ncomp = components(out)
    sizes = [0] * ncomp
    for c in comp:
        sizes[c] += 1
    big = max(range(ncomp), key=lambda c: sizes[c]) if ncomp else -1
    rep = next((v for v in range(len(nodes)) if comp[v] == big), None)
    rev = [[] for _ in out]
    for v, row in enumerate(out):
        for w, k, c in row:
            rev[w].append((v, k, c))
    forward = reach(out, rep) if rep is not None else set()
    backward = reach(rev, rep) if rep is not None else set()
    rows = []
    for label, p in points:
        n = nb.nearest(nodes, p)
        d = ((nodes[n][0] - p[0]) ** 2 + (nodes[n][1] - p[1]) ** 2 + (nodes[n][2] - p[2]) ** 2) ** 0.5
        status = "ok" if n in forward and n in backward else "ISLAND" if n not in forward else "TRAP"
        if status == "ok" and d > NEAR_MAX:
            status = "FAR"
        rows.append((label, p, n, d, status))
    return sizes[big] if big >= 0 else 0, rows


def points_of(mpgame):
    import export_netgame
    starts, flags, items, _c, _p = export_netgame.unpack(Path(mpgame).read_bytes())
    return ([(f"start {i}", tuple(s[0])) for i, s in enumerate(starts)] + [(f"{'ctf flag' if f[2] == 0 else 'flag'} {i}", tuple(f[0])) for i, f in enumerate(flags)]
            + [(f"item {i}", tuple(it[0])) for i, it in enumerate(items)])


def nb_coll(dcc):
    import arena_bake
    return arena_bake.Coll(Path(dcc))


def far_reason(coll, p, node):
    """Why a point is far from its node: no floor under it / the nearest node is on another level / the floor does not take a body / just far on the same level."""
    floor = coll.floor(p[0], p[1], p[2], below=1.0, above=0.5)
    dz = node[2] - p[2]
    if floor is None:
        return "no floor under the point"
    if abs(dz) > 1.0:
        return f"other level: the nearest node is {abs(dz):.1f} wu {'below' if dz < 0 else 'above'}"
    if not nb.standable(coll, p[0], p[1], floor) and not nb.standable_crouched(coll, p[0], p[1], floor):
        return "a floor no standing or crouching body fits"
    return f"far from every node ({((node[0] - p[0]) ** 2 + (node[1] - p[1]) ** 2) ** 0.5:.1f} wu on the same level)"


def verify(root, name, arena=None, quiet=False):
    """Returns (violations, report lines). A violation is a FAR start / CTF flag or a scenery hit; a FAR item / other point (with its reason), TRAP and ISLAND are reported only."""
    dcc, mpgame, mpnav = nb.map_paths(name, root, arena)
    nodes, out = nb.unpack(Path(mpnav).read_bytes())
    kinds = [k for row in out for _w, k, _c in row]
    big, rows = analyse(nodes, out, points_of(mpgame))
    lines = [f"{(arena or name):14} {len(nodes):5} nodes {len(kinds):5} links (walk {kinds.count(nb.LINK_WALK)}, crouch {kinds.count(nb.LINK_WALK_CROUCH)}, climb {kinds.count(nb.LINK_CLIMB)}, drop {kinds.count(nb.LINK_DROP)}, teleport {kinds.count(nb.LINK_TELEPORT)}), "
             f"biggest piece {big} of {len(nodes)}"]
    bad = 0
    coll = None
    for label, p, n, d, status in rows:
        if status == "ok":
            continue
        if status == "FAR":
            if label.startswith(("start ", "ctf flag ")):
                lines.append(f"   FAR    {label:11} at {p[0]:.1f},{p[1]:.1f},{p[2]:.1f}: node {n} {d:.1f} wu away   GATE (a start / a CTF flag must be served)")
                bad += 1
            else:   # an item or another netgame point: reported with its reason, not a gate (Lead 2026-11-09)
                coll = coll or nb_coll(dcc)
                lines.append(f"   FAR    {label:11} at {p[0]:.1f},{p[1]:.1f},{p[2]:.1f}: node {n} {d:.1f} wu away   known exception: {far_reason(coll, p, nodes[n])}")
            continue
        lines.append(f"   {status:6} {label:11} at {p[0]:.1f},{p[1]:.1f},{p[2]:.1f}: node {n} {d:.1f} wu away")   # TRAP / ISLAND: reported (the climb topic)
    segments, missing = ladder_hits(dcc, Path(root) / name, nodes, out, is_pc=(not arena and name in nb.PC_MP_MAPS))
    if segments is not None:
        lines.append(f"   ladders: {segments} segments, {missing} without a climb route")
        bad += missing
    if not arena:
        inside, through = scenery_hits(Path(root) / name, nodes, out)
        if inside is not None:
            lines.append(f"   scenery: {inside} nodes inside a solid, {through} walk links through one")
            bad += inside + through
    return bad, lines


def ladder_hits(dcc, map_dir, nodes, out, is_pc=False):
    """(ladder segments, segments with no climb route), or (None, None) when the map has no .dcm / no ladder. A segment = two consecutive landings of a ladder (nb.ladder_plan: a CLIMBABLE
    surface of the .dcm): each needs a node within 0.6 wu and a path between them over LINK_CLIMB links only (the bake's landing - shaft - landing chain)."""
    dcm = Path(dcc).with_suffix(".dcm")
    if not dcm.is_file():
        return None, None
    import arena_bake
    scenery = nb.load_scenery(map_dir)
    coll = nb.scenery_coll(dcc, scenery) if scenery else arena_bake.Coll(Path(dcc))
    lad_max = nb.PC_LADDER_HEIGHT_MAX if is_pc else nb.LADDER_HEIGHT_MAX
    plan = nb.ladder_plan(coll, dcm, max_height=lad_max)
    if not plan:
        return None, None
    climb = [[w for w, kind, _c in row if kind == nb.LINK_CLIMB] for row in out]

    def node_near(p):
        best = min(range(len(nodes)), key=lambda i: nb.math.dist(nodes[i], p)) if nodes else None
        return best if best is not None and nb.math.dist(nodes[best], p) <= 0.6 else None
    segments = missing = 0
    for _ladder, landings in plan:
        for (_za, pa), (_zb, pb) in zip(landings, landings[1:]):
            segments += 1
            a, b = node_near(pa), node_near(pb)
            seen, todo = {a}, [a]
            while a is not None and todo:
                for w in climb[todo.pop()]:
                    if w not in seen:
                        seen.add(w)
                        todo.append(w)
            if a is None or b is None or b not in seen:
                missing += 1
    return segments, missing


def scenery_hits(map_dir, nodes, out):
    """(nodes inside a placed solid, walk links through one), or (None, None) when the map has no objcoll.pak / placements.json."""
    scenery = nb.load_scenery(map_dir)
    if not scenery:
        return None, None
    coll = nb.SceneryIndex(scenery)
    crouched = {w for row in out for w, kind, _c in row if kind == nb.LINK_WALK_CROUCH} | {i for i, row in enumerate(out) if any(kind == nb.LINK_WALK_CROUCH for _w, kind, _c in row)}
    inside = {i for i, (x, y, z) in enumerate(nodes) if any(coll.solid((x, y, z + h)) for h in (nb.NAV_HEAD_CROUCH if i in crouched else nb.NAV_HEAD))}   # a crouched node: its own head samples
    through = 0
    for i, row in enumerate(out):
        if i in inside:
            continue
        for w, kind, _c in row:
            if kind not in (nb.LINK_WALK, nb.LINK_WALK_CROUCH) or w in inside:
                continue
            for ch in ((nb.CHEST_CROUCH, nb.HEAD_CROUCH) if kind == nb.LINK_WALK_CROUCH else (nb.CHEST,)):   # a crouch link: the chest ray and the head ray at the crouched heights, as the baker tests it
                a, b = (nodes[i][0], nodes[i][1], nodes[i][2] + ch), (nodes[w][0], nodes[w][1], nodes[w][2] + ch)
                n = max(int(nb.math.dist(a, b) / 0.25), 1)
                if any(coll.solid(tuple(a[k] + (b[k] - a[k]) * t / n for k in range(3))) for t in range(1, n)):
                    through += 1
                    break
    return len(inside), through


def main(argv):
    root = Path(__file__).resolve().parents[2] / "assets_build"
    args = list(argv)
    if "--assets" in args:
        i = args.index("--assets")
        root = Path(args[i + 1])
        del args[i:i + 2]
    arena = None
    if "--arena" in args:
        i = args.index("--arena")
        arena = args[i + 1]
        del args[i:i + 2]
    if "--map" in args:
        i = args.index("--map")
        args = [args[i + 1]]
    maps = args or list(MP_MAPS)
    total = 0
    for m in maps:
        bad, lines = verify(root, m, arena)
        total += bad
        print("\n".join(lines), flush=True)
    print(f"mp_nav_verify: {total} violation(s)")
    return 1 if total else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
