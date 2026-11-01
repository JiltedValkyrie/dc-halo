#!/usr/bin/env python3
"""Bake the OpenCE collision model (coll tag) of every placeable scenery, control and light fixture, so placed rocks, trees
and devices block the player, AI, line of sight and projectiles.

  python tools/assets/convert_object_collision.py [assets_build/a10 | --map X]

Output: <dir>/campaign/objcoll.pak (little endian, offsets from the file start)
  header (16 B)        'DCOC' | version u32 (2) | model_count u32 | script_count u32
  model_count x (36 B) model_tag u32, first_part u32, part_count u32, lo f32[3], hi f32[3]
                       sorted by model_tag; model_tag = the object's `model` (the .pl model_tag_index, models.pak key);
                       lo/hi = model-space box of every part's collision vertices (bind pose), for the broad-phase reject
  script_count x (16 B) model_tag u32, pos f32[3]: 'not automatic' placements of a model above (script-created, see below)
  part_total x (56 B)  to_node f32[12] (3x4 row major: node = M * (x y z 1), model space -> coll node space),
                       blob_offset u32, blob_size u32
  DCCB v3 blobs        convert_collision.py format, unchanged; each starts 16 byte aligned (FIPR plane reads)

Companion <dir>/campaign/objfeat.pak ('DCOF', build_feature_pak): the OpenCE collision FEATURES of the same parts, so a placed object is a feature source of
collision_move_pill exactly as physics/collisions.c collision_get_features_in_sphere / object_get_features_in_sphere makes it (one list with the structure's).
  header (16 B)        'DCOF' | version u32 (1) | part_count u32 (= the parts of objcoll.pak, same order) | 0
  part_count x (8 B)   offset u32, size u32 (from the file start; blobs 4 byte aligned)
  DCMF v2 blobs        collision_features.py encode(build_model(bsp, objects=True)): the part's surfaces / rings / leaf lists over the DCCB blob's own bsp3d nodes and
                       planes (a DCMF has no copy of them), no biped rows, no climb or neighbour rows. docs/ASSETS.md "Object collision features".

Which objects (OpenCE): palette kinds 0 scenery, 6 control, 7 light fixture (convert_placements.py kind ids) whose object
definition has a `collision model`. Bipeds collide with structure, scenery, vehicles and machines
(physics/collisions.h flags 0x20C3A0); line of sight and projectiles include scenery. Machines (doors) stay in doorcoll.pak.
Parts follow collision_models.c collision_model_test_vector: one bsp per coll node with a valid region, in that node's space,
the first min(coll nodes, model nodes) nodes (collision_parts.py).
Dreamcast departure (named per model in tools/assets/simple_collision.json, box_collision.py): a few models get a handful of boxes instead of their full hull BSP, where the
hull costs milliseconds per move on the SH-4 (the a30 crashed lifepod, 865 nodes).
Dreamcast departure: the bsp is always permutation 0 (bsps[0]), as rendered; OpenCE picks a random one per region.
No collision is invented: an object without a coll tag (shrubs, saplings, tree_leafy_medium) stays walk-through as in Halo.
Placements are at rest (bind pose, no animation), as the renderer draws them.

Script-created placements: OpenCE objects.c object_new_from_scenario skips a placement with
_scenario_object_placement_not_automatic_bit at level load (placement flags bit 0, tag field 'not placed'); only a script's
object_create makes it. a10's .pl still holds those rows (convert_placements.py without --skip-not-automatic), e.g. the
door_blast_collision seals on containment_1_door_1 / tunnel_door_3 / first_contact_door_3. The runtime has no object_create
yet, so these rows are listed by (model tag, position) and src/level.c add_object_collision gives them no collision.
Dreamcast gap: they stay drawn but never become solid; OpenCE creates (and later destroys) them from the mission script.

The census prints, per palette object: kind, placement count, coll tag or none, parts, nodes with more than one bsp.
"""
import struct
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import collision_parts as cparts  # noqa: E402

MAGIC, VERSION = b"DCOC", 2
HEADER = struct.Struct("<4s3I")
FEAT_MAGIC, FEAT_VERSION = b"DCOF", 1
FEAT_HEADER = struct.Struct("<4s3I")
MODEL = struct.Struct("<3I6f")
SCRIPT = struct.Struct("<I3f")
NOT_AUTOMATIC = 1   # OpenCE scenario_definitions.h _scenario_object_placement_not_automatic_bit (convert_placements.py)
# (kind id, name, palette block, placement block): cutscene_profiles.PLACEMENT_KINDS rows 0, 6, 7
KINDS = ((0, "scenery", "scenery palette", "scenery"), (6, "control", "control palette", "controls"),
         (7, "light fixture", "light fixture palette", "light fixtures"))


def build_pak(models, scripted=()):
    """objcoll.pak bytes for [(model_tag, [(to_node, blob)], lo, hi)] (models with no part are left out) and the
    script-created placements [(model_tag, pos)] (only those of a model written here)."""
    models = sorted((m for m in models if m[1]), key=lambda m: m[0])
    written = {m[0] for m in models}
    scripted = sorted((tag, tuple(pos)) for tag, pos in scripted if tag in written)
    head, parts = b"", []
    for tag, mparts, lo, hi in models:
        head += MODEL.pack(tag, len(parts), len(mparts), *lo, *hi)
        parts += [p[:2] for p in mparts]   # (to_node, blob); a third item is the part's DCMF (build_feature_pak)
    head += b"".join(SCRIPT.pack(tag, *pos) for tag, pos in scripted)
    table, pad, body = cparts.pack_parts(parts, HEADER.size + len(head) + len(parts) * cparts.PART.size)
    return HEADER.pack(MAGIC, VERSION, len(models), len(scripted)) + head + table + pad + body


def object_features(raw, off):
    """The DCMF bytes of the coll bsp struct at `off` of a coll tag (collision_parts.node_parts features=)."""
    import collision_features as cf
    bsp = cf.Bsp(raw, off)
    return cf.encode(cf.build_model(bsp, objects=True), len(bsp.n3), len(bsp.pl), b"")[0]


def build_feature_pak(models):
    """objfeat.pak bytes for the same [(model_tag, [(to_node, blob, dcm)], lo, hi)] build_pak takes: one DCMF per part, in objcoll.pak's part order."""
    models = sorted((m for m in models if m[1]), key=lambda m: m[0])
    blobs = [p[2] for m in models for p in m[1]]
    at = FEAT_HEADER.size + 8 * len(blobs)
    table, body = b"", b""
    for blob in blobs:
        table += struct.pack("<II", at + len(body), len(blob))
        body += blob + b"\0" * (-len(blob) % 4)
    return FEAT_HEADER.pack(FEAT_MAGIC, FEAT_VERSION, len(blobs), 0) + table + body


def read_feature_pak(data):
    """Parse objfeat.pak back: [DCMF bytes per part] (tests, tools)."""
    magic, version, count, _ = FEAT_HEADER.unpack_from(data, 0)
    if magic != FEAT_MAGIC or version != FEAT_VERSION:
        raise ValueError("objfeat.pak: bad magic or version")
    out = []
    for i in range(count):
        offset, size = struct.unpack_from("<II", data, FEAT_HEADER.size + 8 * i)
        if offset % 4 or offset + size > len(data):
            raise ValueError(f"objfeat.pak: part {i} blob out of range or unaligned")
        out.append(data[offset:offset + size])
    return out


def read_pak(data):
    """Parse objcoll.pak back: [(model_tag, lo, hi, [(to_node 12f, blob)])] (tests, tools)."""
    magic, version, count, scripted = HEADER.unpack_from(data, 0)
    if magic != MAGIC or version != VERSION:
        raise ValueError("objcoll.pak: bad magic or version")
    rows = [MODEL.unpack_from(data, HEADER.size + i * MODEL.size) for i in range(count)]
    base = HEADER.size + count * MODEL.size + scripted * SCRIPT.size
    out = []
    for tag, first, n, *box in rows:
        parts = []
        for i in range(first, first + n):
            *matrix, offset, size = cparts.PART.unpack_from(data, base + i * cparts.PART.size)
            if offset % 16 or offset + size > len(data):
                raise ValueError(f"objcoll.pak: part {i} blob out of range or unaligned")
            parts.append((matrix, data[offset:offset + size]))
        out.append((tag, box[:3], box[3:], parts))
    return out


def read_scripted(data):
    """objcoll.pak's script-created placements: [(model_tag, (x, y, z))]."""
    _, _, count, scripted = HEADER.unpack_from(data, 0)
    base = HEADER.size + count * MODEL.size
    return [(row[0], tuple(row[1:])) for row in (SCRIPT.unpack_from(data, base + i * SCRIPT.size) for i in range(scripted))]


def scripted_placements(pack, scenario, none):
    """[(model_tag, pos)] of the scenery / control / light fixture placements flagged 'not automatic' (OpenCE objects.c
    object_new_from_scenario skips them at level load; a script creates them)."""
    out = []
    for _, _, palette, table in KINDS:
        entries = scenario[palette]
        for p in scenario[table]:
            try:
                flags = int(p["not placed"] or 0)
            except (KeyError, TypeError):
                flags = 0
            if not flags & NOT_AUTOMATIC or not 0 <= p["type"] < len(entries):
                continue
            obj = pack.dep(entries[p["type"]], "name")
            model = pack.dep(pack.node(obj), "model") if obj != none else none
            if model != none:
                out.append((model, tuple(float(v) for v in p["position"])))
    return out


def collect(pack, scenario, blobs, none, features=False):
    """[(model_tag, [(to_node, blob)], lo, hi)] and census rows for the scenario's scenery / control / light fixture palettes.
    features=True: each part is (to_node, blob, dcm) for build_feature_pak."""
    models, census, owner = {}, [], {}
    for _, kind, palette, table in KINDS:
        placed = Counter(p["type"] for p in scenario[table])
        for index, entry in enumerate(scenario[palette]):
            obj = pack.dep(entry, "name")
            if obj == none:
                continue
            node = pack.node(obj)
            model, tag = pack.dep(node, "model"), pack.dep(node, "collision model")
            row = {"kind": kind, "object": pack.tags[obj].path, "placed": placed[index], "model": model,
                   "coll": pack.tags[tag].path if tag != none else None, "parts": 0, "multi_bsp_nodes": 0, "note": ""}
            census.append(row)
            if tag == none:
                continue
            if model == none or model not in blobs:
                row["note"] = "model not in models.pak"
                continue
            if model in owner:
                if owner[model] != tag:   # the runtime keys collision by model tag: the first coll tag wins
                    row["note"] = f"model shared with {pack.tags[owner[model]].path}, its collision used"
                else:
                    row["parts"] = len(models[model][1])
                continue
            world = cparts.node_world(blobs[model])
            coll_nodes = pack.node(tag)["nodes"]
            offset, size = pack.entries[tag]
            pack.stream.seek(offset)
            found = cparts.node_parts(pack.stream.read(size), coll_nodes, world, features=object_features if features else None)
            row["multi_bsp_nodes"] = sum(1 for c in coll_nodes if len(c["bsps"]) > 1)
            if len(coll_nodes) > len(world):
                row["note"] = f"{len(coll_nodes)} coll nodes, {len(world)} model nodes: first {len(world)} tested"
            row["parts"] = len(found)
            owner[model] = tag
            if not found:
                row["note"] = row["note"] or "no valid collision bsp"
                models[model] = (model, [], None, None)
                continue
            points = [p for f in found for p in f[3]]
            lo, hi = cparts.points_bounds(points) if points else cparts.model_bounds(blobs[model])
            models[model] = (model, [(f[1], f[2]) + f[4:] for f in found], lo, hi)
    return list(models.values()), census


def print_census(census):
    for r in census:
        coll = r["coll"] or "none (walk-through)"
        extra = f", {r['multi_bsp_nodes']} nodes with >1 bsp (perm 0 used)" if r["multi_bsp_nodes"] else ""
        note = f"  [{r['note']}]" if r["note"] else ""
        print(f"  {r['kind']:<13} x{r['placed']:<4} {r['object']}: coll {coll}, {r['parts']} parts{extra}{note}")


def bake(directory, quiet=False):
    import convert_campaign as cc   # tags.pak reader (halotags); imported here so build_pak / read_pak need no map
    pack = cc.Pack(directory)
    scenario = next(pack.node(i) for i, t in pack.tags.items() if t.cls == "scnr")
    models, census = collect(pack, scenario, cparts.model_blobs(directory), cc.NONE, features=True)
    import box_collision   # Dreamcast departure: the models tools/assets/simple_collision.json names for this map get a few boxes instead of the full hull
    models, simplified = box_collision.apply_overrides(models, directory.name)
    scripted = scripted_placements(pack, scenario, cc.NONE)
    pack.stream.close()
    if not quiet:
        print_census(census)
    data = build_pak(models, scripted)
    if not quiet:
        for note in simplified:
            print(f"  simplified collision (boxes): {note}")
        print(f"  {len(read_scripted(data))} 'not automatic' placements with collision: script-created, left non-solid")
    target = directory / "campaign" / "objcoll.pak"
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(data)
    feat = build_feature_pak(models)
    (target.parent / "objfeat.pak").write_bytes(feat)
    if not quiet:
        print(f"  objfeat.pak {len(feat)} bytes: {sum(len(m[1]) for m in models if m[1])} part feature files (objcoll.pak {len(data)} bytes)")
    written = [m for m in models if m[1]]
    return target, len(written), sum(len(m[1]) for m in written)


if __name__ == "__main__":
    args = sys.argv[1:]
    root = Path(__file__).resolve().parents[2] / "assets_build"
    target = root / args[args.index("--map") + 1] if "--map" in args else Path(args[0]) if args else root / "a10"
    out, count, total = bake(target)
    print(f"{out}: {count} object collision models, {total} node bsps, {out.stat().st_size} bytes")
