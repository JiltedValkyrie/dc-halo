#!/usr/bin/env python3
"""Collision meshes of the units' bodies, for the per-shot material test (docs/archive/feature/ENEMY_BEHAVIOUR.md "J0 / J1 / H1").

OpenCE resolves which collision material a shot strikes by testing the ray against the posed collision model
(physics/collision_models.c collision_model_test_vector: per node, the bsp of the region's current permutation, :106), then
objects/damage.c applies that material (shield leak, body multiplier, head flag :1229-1249). The port picks the actor with its capsule
(gameplay.c body_hit) and used to read the material from height bands (weapons.bin bodies, export_weapons.height_bands): a Jackal's head
was a 2.8% strip, a Hunter's skin (its head-flagged weak spot) in no band, a broken Jackal shield still blocking. This file gives the
runtime the real surfaces: src/body_mesh.c tests the posed nodes (level.c body_test_slot), at most GP_BODY_TESTS_PER_TICK a tick.

  python tools/assets/body_mesh.py --map b30            write assets_build/b30/bodymesh.bin (+ bodymesh.json) from weapons.json's bodies
  python tools/assets/body_mesh.py --map b30 --fit      drop the largest non-hero bodies until every area floor fits (campaign_floor.py)

bodymesh.bin, little endian (src/body_mesh.h):
  header 8 B : 'DCBK', u16 version (1), u16 body_count; then u32 offset per body (weapons.bin body order; 0 = no mesh, the bands stay)
  body       : u32 coll tag, u32 model tag (the unit's render model: the runtime refuses another), f32 vertex scale (world units per int16 step),
               u16 piece_count, u8 region_count, u8 pad, then
               region_count x 12 B : u8 render region (0xFF none), u8 permutation count, u8 flags (1: missing when shield is zero,
                                     damage.c:2666), u8 pad, u8 render permutation per collision permutation [8] (local index, 0xFF none)
               piece_count x 20 B  : u8 render node, u8 region, u8 permutation, u8 pad, u16 first vertex, u16 vertex count,
                                     u16 first triangle, u16 triangle count, int16 bounding sphere centre x y z, u16 radius (node local,
                                     x scale: a ray that misses it skips the piece's triangles)
               vertices            : int16 x, y, z (node local, x scale)
               triangles           : u8 a, b, c (piece local vertex), u8 collision material
  4 B aligned bodies. One piece per (collision node, region permutation): node-local vertices, so the runtime transforms the ray, not the mesh.
"""
import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
MAGIC, VERSION = b"DCBK", 1
REGION_PERMS = 8               # damage regions keep <= 8 permutations (the jackal head and shield: 2)
MAX_REGIONS = 8                # OpenCE MAXIMUM_REGIONS_PER_OBJECT (collision_parts.py)
FLAG_SHIELD_SWAP = 1           # damage.c:170 _object_region_missing_when_shield_is_zero_bit (bit 4 of the region flags)
REGION_MISSING_WHEN_SHIELD_ZERO = 1 << 4
STEP = 1.0 / 8192.0            # int16 vertex step: +-4 world units, 0.12 mm
FLOOR_CEILING = int(11.0 * 1048576)   # == tests/test_anims_alpha_maps.py FLOOR_CEILING (tests/test_body_mesh.py checks): the tripwire, never raised by --fit
HERO_UNITS = ("characters\\cyborg\\cyborg", "characters\\cortana\\cortana", "characters\\captain\\captain")   # never dropped by --fit


def surface_ring(edges, vertices, index, first):
    """Vertex indices of collision surface `index` in ring order (export_weapons.surface_ring on indices)."""
    ring, edge = [], first
    for _ in range(len(edges)):
        e = edges[edge]
        vertex, edge = (e["start vertex"], e["forward edge"]) if e["left surface"] == index else (e["end vertex"], e["reverse edge"])
        ring.append(vertex)
        if edge == first:
            return ring
    raise ValueError("collision surface edge ring does not close")


def body_block(unit, coll_dep):
    """(bytes, info) of one unit's collision mesh, or (None, reason)."""
    model_dep = unit["model"]
    if not model_dep or not coll_dep:
        return None, "no model or collision model"
    model, coll = model_dep.tag.node, coll_dep.tag.node
    node_names = [n["name"] for n in model["nodes"]]
    render_regions = [(r["name"], [p["name"] for p in r["permutations"]]) for r in model["regions"]]
    regions = []
    for r in coll["regions"]:
        perms = [p["name"] for p in r["permutations"]][:REGION_PERMS]
        rr = next((i for i, (name, _) in enumerate(render_regions) if name == r["name"]), 0xFF)
        rperms = render_regions[rr][1] if rr != 0xFF else []
        mapping = [rperms.index(p) if p in rperms else 0xFF for p in perms] + [0xFF] * (REGION_PERMS - len(perms))
        flags = FLAG_SHIELD_SWAP if int(r["flags"]) & REGION_MISSING_WHEN_SHIELD_ZERO and len(perms) > 1 else 0
        regions.append((rr, len(perms), flags, mapping))
    if len(regions) > MAX_REGIONS:
        raise ValueError(f"{coll_dep.tag.path}: {len(regions)} damage regions (max {MAX_REGIONS})")
    materials = len(coll["materials"])
    pieces, verts, tris, unmatched = [], [], [], []
    for ci, cn in enumerate(coll["nodes"]):
        region = cn["region"]
        if region < 0 or region >= len(regions) or not len(cn["bsps"]):
            continue
        node = node_names.index(cn["name"]) if cn["name"] in node_names else -1
        if node < 0 or node > 254:
            unmatched.append(cn["name"])
            continue
        for perm, bsp in enumerate(list(cn["bsps"])[:REGION_PERMS]):
            points = [v["point"] for v in bsp["vertices"]]
            edges = list(bsp["edges"])
            local_tris = []
            for s, surface in enumerate(bsp["surfaces"]):
                if not 0 <= surface["material"] < materials:   # no collision material: no damage material either (export_weapons.bind_triangles)
                    continue
                ring = surface_ring(edges, points, s, surface["first edge"])
                for i in range(1, len(ring) - 1):
                    local_tris.append((ring[0], ring[i], ring[i + 1], surface["material"]))
            if not local_tris:
                continue
            if len(points) > 256:
                raise ValueError(f"{coll_dep.tag.path} node {cn['name']}: {len(points)} vertices in one piece (max 256)")
            lo = [min(p[k] for p in points) for k in range(3)]
            hi = [max(p[k] for p in points) for k in range(3)]
            centre = [(lo[k] + hi[k]) / 2 for k in range(3)]
            radius = max(sum((p[k] - centre[k]) ** 2 for k in range(3)) ** 0.5 for p in points)
            sphere = [int(round(c / STEP)) for c in centre] + [min(65535, int(radius / STEP) + 2)]   # +2 steps: rounding stays inside
            pieces.append((node, region, perm, len(verts), len(points), len(tris), len(local_tris), sphere))
            for p in points:
                q = [int(round(c / STEP)) for c in p]
                if any(abs(c) > 32767 for c in q):
                    raise ValueError(f"{coll_dep.tag.path}: vertex {p} outside the int16 range")
                verts.append(q)
            tris.extend(local_tris)
    if not pieces:
        return None, "no collision surfaces"
    if len(verts) > 65535 or len(tris) > 65535:
        raise ValueError(f"{coll_dep.tag.path}: {len(verts)} vertices / {len(tris)} triangles")
    out = bytearray(struct.pack("<IIfHBB", coll_dep.tag.index, model_dep.tag.index, STEP, len(pieces), len(regions), 0))
    for rr, count, flags, mapping in regions:
        out += struct.pack("<4B8B", rr, count, flags, 0, *mapping)
    for p in pieces:
        out += struct.pack("<4B4H3hH", p[0], p[1], p[2], 0, *p[3:7], *p[7])
    for v in verts:
        out += struct.pack("<3h", *v)
    for t in tris:
        out += struct.pack("<4B", *t)
    while len(out) % 4:
        out.append(0)
    info = dict(coll=coll_dep.tag.path, model=model_dep.tag.path, pieces=len(pieces), vertices=len(verts), triangles=len(tris),
                regions=[dict(name=coll["regions"][i]["name"], render_region=r[0], permutations=r[1], shield_swap=bool(r[2]))
                         for i, r in enumerate(regions)], unmatched_nodes=unmatched, bytes=len(out))
    return bytes(out), info


def pack(blocks):
    """bytes of bodymesh.bin from [block or None] in weapons.bin body order; an identical block is stored once."""
    head = bytearray(struct.pack("<4sHH", MAGIC, VERSION, len(blocks)))
    offs, body, at = [], bytearray(), {}
    first = len(head) + 4 * len(blocks)
    for b in blocks:
        if b is None:
            offs.append(0)
            continue
        if b not in at:
            at[b] = first + len(body)
            body += b
        offs.append(at[b])
    return bytes(head + struct.pack("<%dI" % len(blocks), *offs) + body)


def build(m, bodies_info, used):
    """(blocks, infos) for weapons.json's `bodies` list (its order is weapons.bin's). used: the body indices an actor variant names (only actors
    take the per-shot test: the player's body keeps the bands). Bodies of one collision and render model share one block (jackal / jackal major)."""
    blocks, infos, shared = [], [], {}
    for i, b in enumerate(bodies_info):
        unit = m.tags[b["unit"]]
        if i not in used:
            infos.append(dict(unit=b["unit_path"], skipped="no actor variant uses this body"))
            blocks.append(None)
            continue
        coll = unit.node["collision model"]
        key = (coll.tag.index if coll else None, unit.node["model"].tag.index if unit.node["model"] else None)
        if key in shared:
            blocks.append(blocks[shared[key]])
            infos.append(dict(unit=b["unit_path"], shares=bodies_info[shared[key]]["unit_path"]))
            continue
        block, info = body_block(unit.node, coll)
        if block is None:
            infos.append(dict(unit=b["unit_path"], skipped=info))
        else:
            infos.append(dict(unit=b["unit_path"], **info))
            shared[key] = i
        blocks.append(block)
    return blocks, infos


def write(name, m=None):
    base = ROOT / "assets_build" / name
    weapons = json.loads((base / "weapons.json").read_text(encoding="utf-8"))
    used = {v["aifire"]["body"] for v in weapons["variants"] if isinstance(v.get("aifire"), dict) and v["aifire"].get("body") is not None}
    blocks, infos = build(m or ht.load_map(name), weapons["bodies"], used)
    data = pack(blocks)
    (base / "bodymesh.bin").write_bytes(data)
    (base / "bodymesh.json").write_text(json.dumps(dict(bodies=infos, dropped=[]), indent=1), encoding="utf-8")
    print(f"bodymesh.bin: {len({b for b in blocks if b})} meshes for {sum(1 for b in blocks if b)} of {len(blocks)} bodies, {len(data)} bytes")
    return data


def drop_body(data, unit_indices):
    """bodymesh.bin without the meshes of bodies `unit_indices` (offset 0: those bodies keep the height bands)."""
    count = struct.unpack_from("<H", data, 6)[0]
    offs = list(struct.unpack_from("<%dI" % count, data, 8))
    blocks = []
    for i in range(count):
        if not offs[i] or i in unit_indices:
            blocks.append(None)
            continue
        ends = sorted(o for o in set(offs) if o > offs[i]) + [len(data)]
        blocks.append(data[offs[i]:ends[0]])
    return pack(blocks)


def fit(name, ceiling=None):
    """Lead's rule (2026-10-22): a map whose worst area floor with bodymesh.bin passes the tripwire drops its largest non-hero body
    mesh (logged in bodymesh.json `dropped`) until it fits; never raise the tripwire. Raises when even no mesh does not fit.
    -> (worst floor bytes, [dropped unit paths])."""
    import campaign_floor as cf
    base = ROOT / "assets_build" / name
    ceiling = ceiling or FLOOR_CEILING
    path, jpath = base / "bodymesh.bin", base / "bodymesh.json"
    info = json.loads(jpath.read_text(encoding="utf-8"))
    dropped = list(info.get("dropped", []))
    while True:
        worst = max(a["floor"] for a in cf.floors(name).values())
        if worst <= ceiling:
            break
        data = path.read_bytes()
        candidates = [(b.get("bytes", 0), i) for i, b in enumerate(info["bodies"])
                      if b.get("bytes") and b["unit"] not in HERO_UNITS and b["unit"] not in dropped]
        if not candidates:
            raise SystemExit(f"{name}: floor {worst / 1048576:.3f} MiB over the {ceiling / 1048576:.1f} MiB tripwire with no body mesh left to drop")
        size, index = max(candidates)
        sharing = {i for i, b in enumerate(info["bodies"]) if i == index or b.get("shares") == info["bodies"][index]["unit"]}
        path.write_bytes(drop_body(data, sharing))
        dropped.append(info["bodies"][index]["unit"])
        print(f"{name}: dropped the {info['bodies'][index]['unit']} body mesh ({size} B): floor {worst / 1048576:.3f} MiB > tripwire")
    info["dropped"] = dropped
    jpath.write_text(json.dumps(info, indent=1), encoding="utf-8")
    return worst, dropped


def main(argv):
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    if "--fit" in argv:
        worst, dropped = fit(name)
        print(f"{name}: worst area floor {worst / 1048576:.3f} MiB, dropped {dropped or 'none'}")
        return
    write(name)


if __name__ == "__main__":
    main(sys.argv[1:])
