#!/usr/bin/env python3
"""Flatten the collision BSP of every sbsp in tags.pak into a compact runtime file.

  python tools/assets/convert_collision.py [--map a30] [--no-features | --features-only]

Reads assets_build/a10/tags.pak + tagindex.bin (already relocated blobs) and writes assets_build/a10/bsp/<name>.dcc, the
.dcv potentially visible sets and (unless --no-features) <name>.dcm, the OpenCE collision_move_pill feature file (DCMF,
tools/assets/collision_features.py, docs/archive/reference/ASSETS.md "Collision features").

The solid-leaf tree handles solid volumes. Empty leaves can also contain thin,
two-sided surfaces: preserve those as bounded triangles alongside the hull.

DCCB file (little endian):  'DCCB' | version u32 (4 for a level BSP, 3 for a coll tag model) | node_count u32 | plane_count u32 | then
  node  (12)  plane u32, back u32, front u32       back/front: node index | 0x80000000 | leaf | 0xFFFFFFFF solid
  (nodes padded to a 16 byte boundary so the planes are 16 byte aligned for FIPR)
  plane (16)  a b c d (f32)                         a*x + b*y + c*z = d, front is a*x + b*y + c*z >= d
  sheet_count u32 + 12 padding bytes, then sheet_count * 80-byte triangles (two_sided_triangles)
  version 4 only: plane_material u8[plane_count] padded to 4 bytes, the surface material of each plane (below); a sheet's last
  float (`pad`) holds its material as a u32 bit pattern instead of 0.0.
Runtime also reads legacy v2 hull-only files and v3 files (no material: every footstep probe reads NONE).

Surface material (footsteps, docs/archive/audio/AUDIO.md "Footsteps"): OpenCE collisions.c collision_structure_material_type reads
structure_bsp->collision_materials[surface.material_index].runtime_physics_material_type (physics/physics.c:475 the same);
material_effects.c material_effect_new_from_point indexes the foot tag with it. plane_material is one byte per BSP plane, the
type of the surface material that covers most of the plane's area, counting only upward facing surfaces (normal z > 0.5 after
the surface's flip bit) when the plane has any: a footstep lands on a floor. 255 = NONE (no material, or a plane without a
surface), which OpenCE plays nothing for. bsp/<name>.materials.json (PC only, never staged) reports the walkable area per
material type for tools/assets/export_footsteps.py.
"""
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SBSP_COLL_BSP = 176   # sbsp root: reflexive 'collision bsp'
SBSP_COLL_MATERIALS = 164   # sbsp root: reflexive 'collision materials' (20 B: shader dependency 16, pad 2, s16 runtime physics material type)
MATERIAL_NONE = 255   # plane_material / sheet material: no material (OpenCE material type NONE: a footstep plays nothing)
WALKABLE_NZ = 0.5     # a surface whose normal z is above this is a floor for the footstep census
SBSP_CLUSTERS = 308    # reflexive 'clusters'
SBSP_CLUSTER_DATA = 320   # tag data: the potentially visible sets, one row of bits (cluster_count wide) per eye cluster


def read_index(d):
    ti = (d / "tagindex.bin").read_bytes()
    n = struct.unpack_from("<I", ti, 4)[0]
    out = []
    for i in range(n):
        cls, noff, fl = struct.unpack_from("<4sII", ti, 8 + 12 * i)
        name = ti[noff:ti.index(b"\0", noff)].decode("latin-1")
        out.append((cls[::-1].decode("latin-1"), name, fl))
    return out


def read_pak(d):
    pk = (d / "tags.pak").read_bytes()
    n = struct.unpack_from("<I", pk, 4)[0]
    ent = {}
    for i in range(n):
        idx, cls, off, size = struct.unpack_from("<I4sII", pk, 8 + 16 * i)
        ent[idx] = (cls[::-1].decode("latin-1"), pk[off:off + size])
    return ent


def collision_material_types(blob):
    """sbsp 'collision materials' -> [runtime_physics_material_type per material index]; a type outside 0..31 is MATERIAL_NONE."""
    count, off, _ = struct.unpack_from("<III", blob, SBSP_COLL_MATERIALS)
    types = [struct.unpack_from("<h", blob, off + k * 20 + 18)[0] for k in range(count)]
    return [t if 0 <= t < 32 else MATERIAL_NONE for t in types]


def convert(blob, stats=None):
    """DCCB v4 of an sbsp's collision bsp; `stats` (a dict, optional) receives the material census (plane_materials)."""
    cnt, off, _ = struct.unpack_from("<III", blob, SBSP_COLL_BSP)
    if cnt < 1:
        return None
    return convert_bsp(blob, off, collision_material_types(blob), stats)


def convert_bsp(blob, off, types=None, stats=None):
    """DCCB for the collision bsp struct at `off` (an sbsp's, or a coll tag's nodes[0].bsps[0]: same layout).

    types: the owning sbsp's collision_material_types. Given, the file is version 4 with the plane material table and the sheet
    materials; without (coll tag models: doors, scenery) it stays version 3, which the model loader reads unchanged."""
    nn, no, _ = struct.unpack_from("<III", blob, off)       # bsp3d nodes
    pn, po, _ = struct.unpack_from("<III", blob, off + 12)  # planes
    nodes, planes = bytes(blob[no:no + nn * 12]), bytes(blob[po:po + pn * 16])
    for i in range(nn):
        p, b, f = struct.unpack_from("<III", nodes, i * 12)
        assert p < pn and all(c == 0xFFFFFFFF or c & 0x80000000 or c < nn for c in (b, f)), f"bad node {i}"
    sheets = two_sided_triangles(blob, off, types)
    out = (b"DCCB" + struct.pack("<III", 3 if types is None else 4, nn, pn) + nodes + b"\0" * (-len(nodes) % 16) + planes
           + struct.pack("<4I", len(sheets), 0, 0, 0) + b"".join(sheets))
    if types is not None:
        table = plane_materials(blob, off, types, stats)
        out += bytes(table) + b"\0" * (-len(table) % 4)
    return out, nn, pn


def edge_tables(blob, bsp):
    """(edge count, edge offset, vertex count, vertex offset) of a collision bsp."""
    en, eo, _ = struct.unpack_from("<III", blob, bsp + 72)
    vn, vo, _ = struct.unpack_from("<III", blob, bsp + 84)
    return en, eo, vn, vo


def surface_ring(blob, tables, surface, first):
    """The vertices of a collision surface in ring order (its edge loop)."""
    en, eo, vn, vo = tables
    vertices, edge = [], first
    for _ in range(en):
        assert edge < en
        a, b, forward, backward, left, right = struct.unpack_from("<6I", blob, eo + edge * 24)
        assert surface in (left, right)
        vertex, edge = (a, forward) if left == surface else (b, backward)
        assert vertex < vn
        vertices.append(struct.unpack_from("<3f", blob, vo + vertex * 16))
        if edge == first:
            return vertices
    raise ValueError("collision surface edge ring does not close")


def ring_area(vertices):
    """Area of a (planar, convex) polygon: a fan from its first vertex."""
    total = 0.0
    a = vertices[0]
    for i in range(1, len(vertices) - 1):
        u = [vertices[i][k] - a[k] for k in range(3)]
        v = [vertices[i + 1][k] - a[k] for k in range(3)]
        cx, cy, cz = u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]
        total += 0.5 * (cx * cx + cy * cy + cz * cz) ** 0.5
    return total


def plane_materials(blob, bsp, types, stats=None):
    """One material byte per plane of the collision bsp (see the module docstring); MATERIAL_NONE for a plane no surface uses.

    stats (optional dict) gets: planes, walkable_planes (a floor facing surface uses them), mixed_walkable_planes (more than one
    material among those surfaces) and walkable_area {material type: area in world units^2, "255" = NONE} over upward facing
    surfaces (normal z > WALKABLE_NZ): the footstep exporter's census."""
    pn, po, _ = struct.unpack_from("<III", blob, bsp + 12)
    sn, so, _ = struct.unpack_from("<III", blob, bsp + 60)
    tables = edge_tables(blob, bsp)
    floor = [dict() for _ in range(pn)]   # per plane: material -> area of its upward facing surfaces
    other = [dict() for _ in range(pn)]   # ... of the others (used only by a plane with no floor surface)
    walkable = {}
    for s in range(sn):
        plane, first, _, _, mat = struct.unpack_from("<IIBBh", blob, so + s * 12)
        index = plane & 0x7fffffff
        assert index < pn
        nz = struct.unpack_from("<f", blob, po + index * 16 + 8)[0]
        if plane & 0x80000000:
            nz = -nz
        kind = types[mat] if 0 <= mat < len(types) else MATERIAL_NONE
        area = ring_area(surface_ring(blob, tables, s, first))
        bucket = floor if nz > WALKABLE_NZ else other
        bucket[index][kind] = bucket[index].get(kind, 0.0) + area
        if bucket is floor:
            walkable[kind] = walkable.get(kind, 0.0) + area
    table = bytearray([MATERIAL_NONE]) * pn
    for p in range(pn):
        pick = floor[p] or other[p]
        if pick:
            table[p] = max(pick, key=lambda k: (pick[k], -k))   # most area; a tie goes to the lower material type
    if stats is not None:
        stats.update(planes=pn, walkable_planes=sum(1 for f in floor if f), mixed_walkable_planes=sum(1 for f in floor if len(f) > 1),
                     walkable_area={str(k): round(v, 3) for k, v in sorted(walkable.items())})
    return table


def two_sided_triangles(blob, bsp, types=None):
    """Keep authored thin collision sheets, lost by the solid-leaf hull alone.

    OpenCE collision_leaf_test_vector tests leaf surface references as well as
    solid boundaries. Only two-sided surfaces need this supplemental DC path.
    80 bytes: origin, two edges, plane, low/high bounds, material (20 words). The last word is 0.0 in a version 3 file; with
    `types` (version 4) it is the surface's material type as a u32.
    """
    pn, po, _ = struct.unpack_from("<III", blob, bsp + 12)
    sn, so, _ = struct.unpack_from("<III", blob, bsp + 60)
    tables = edge_tables(blob, bsp)
    result = []
    for surface in range(sn):
        plane, first, flags, _, mat = struct.unpack_from("<IIBBh", blob, so + surface * 12)
        if not flags & 1:
            continue
        assert (plane & 0x7fffffff) < pn
        normal = struct.unpack_from("<4f", blob, po + (plane & 0x7fffffff) * 16)
        vertices = surface_ring(blob, tables, surface, first)
        kind = MATERIAL_NONE if types is None else types[mat] if 0 <= mat < len(types) else MATERIAL_NONE
        for i in range(1, len(vertices) - 1):
            a, b, c = vertices[0], vertices[i], vertices[i + 1]
            u = [b[k] - a[k] for k in range(3)]
            v = [c[k] - a[k] for k in range(3)]
            lo = [min(a[k], b[k], c[k]) for k in range(3)]
            hi = [max(a[k], b[k], c[k]) for k in range(3)]
            result.append(struct.pack("<19fI", *a, *u, *v, *normal, *lo, *hi, kind) if types is not None
                          else struct.pack("<20f", *a, *u, *v, *normal, *lo, *hi, 0))
    return result


def convert_pvs(blob):
    """The BSP's own potentially visible sets (Bungie's, computed from the real geometry): row e, bit c = cluster c can be seen from e.
    'DCPV' | cluster_count u32 | words u32 (32 clusters each) | rows. This is what halo-64 culls the level and the objects with."""
    count = struct.unpack_from("<I", blob, SBSP_CLUSTERS)[0]
    size, _, _, off = struct.unpack_from("<IIII", blob, SBSP_CLUSTER_DATA)
    words = (count + 31) // 32
    if count < 1 or size < count * words * 4 or not off:
        return None
    leaves, leaf_off, _ = struct.unpack_from("<III", blob, 224)
    if leaves > 65536 or leaf_off + leaves * 16 > len(blob):
        raise ValueError("invalid structure leaves")
    clusters = [struct.unpack_from("<h", blob, leaf_off + i * 16 + 8)[0] for i in range(leaves)]
    if any(c < -1 or c >= count for c in clusters):
        raise ValueError("invalid leaf cluster")
    # Optional trailing table: legacy readers still consume only the PVS rows.
    return (b"DCPV" + struct.pack("<II", count, words) + bytes(blob[off:off + count * words * 4])
            + b"DCLF" + struct.pack("<I", leaves) + struct.pack(f"<{leaves}h", *clusters))


def convert_features(blob, phys=b""):
    """The DCMF file (bsp/<name>.dcm, tools/assets/collision_features.py) of an sbsp: the OpenCE collision_move_pill data. Returns
    (bytes, info) or None without a collision bsp."""
    import collision_features as cf
    cnt, off, _ = struct.unpack_from("<III", blob, SBSP_COLL_BSP)
    if cnt < 1:
        return None
    bsp = cf.Bsp(blob, off)
    return cf.encode(cf.build_model(bsp), len(bsp.n3), len(bsp.pl), phys)


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    d = ROOT / "assets_build" / (argv[argv.index("--map") + 1] if "--map" in argv else "a10")
    index, pak = read_index(d), read_pak(d)
    phys, phys_names = b"", []
    if "--no-features" not in argv:
        import collision_features as cf
        try:
            phys, phys_names = cf.build_phys(d)
        except Exception as exc:   # fatal: a .dcm without the biped rows looks valid and breaks the actors later; only --no-features skips them
            raise SystemExit(f"biped physics rows of {d.name} failed ({type(exc).__name__}: {exc}); fix the tags.pak / halotags import or pass --no-features")
        if not phys or struct.unpack_from("<I", phys)[0] == 0:
            raise SystemExit(f"biped physics rows of {d.name}: no bipd tag in tags.pak; pass --no-features to skip the collision features")
    for idx, (cls, blob) in sorted(pak.items()):
        if cls != "sbsp":
            continue
        name = index[idx][1].replace("\\", "/").split("/")[-1]
        stats = {}
        r = convert(blob, stats)
        if not r:
            print(f"  {name}: no collision bsp")
            continue
        if "--features-only" not in argv:   # --features-only leaves the .dcc / .dcv / materials files untouched
            pvs = convert_pvs(blob)
            if pvs:
                (d / "bsp" / f"{name}.dcv").write_bytes(pvs)
            data, nn, pn = r
            (d / "bsp" / f"{name}.dcc").write_bytes(data)
            (d / "bsp" / f"{name}.materials.json").write_text(json.dumps(stats, indent=1), encoding="utf-8")   # PC only: staging skips .json
            print(f"  {name}.dcc {len(data) / 1024:.0f} KB  nodes={nn} planes={pn}  walkable planes={stats['walkable_planes']} "
                  f"mixed={stats['mixed_walkable_planes']}")
        if "--no-features" not in argv:
            features, info = convert_features(blob, phys)
            (d / "bsp" / f"{name}.dcm").write_bytes(features)
            report = dict(bytes=len(features), sizes=info["sizes"], vmode=info["vmode"], stream_bits=info["bits"], biped_rows=phys_names)
            (d / "bsp" / f"{name}.features.json").write_text(json.dumps(report, indent=1), encoding="utf-8")   # PC only: staging skips .json
            print(f"  {name}.dcm {len(features) / 1024:.0f} KB  (vertices {info['sizes']['axis'] + info['sizes']['vertices'] + info['sizes']['vertex_surface']}, "
                  f"surfaces {info['sizes']['surfaces'] + info['sizes']['surface_dir']}, leaves {info['sizes']['leaf_lists'] + info['sizes']['leaf_dir']} bytes)")


if __name__ == "__main__":
    main()
