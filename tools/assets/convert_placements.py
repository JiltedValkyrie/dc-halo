#!/usr/bin/env python3
"""Per-BSP object placement lists for the viewer: which model goes where. Also the map editor's placement database.

  python tools/assets/convert_placements.py [--map a10] [--assets DIR] [--profile frozen.json]

Reads the scenario's scenery / biped / vehicle / equipment / weapon / machine / control / light fixture placements, resolves each
palette entry to the object tag's `model` dependency (-> models.pak) and keeps the placements that lie in a render cluster of the BSP and in a leaf of its
collision tree (bsp/<name>.dcc; OpenCE object_types.c object_types_place_objects: scenario_leaf_index_from_point on the position or the
bounding offset). A BSP without a .dcc, or a row no tree holds, falls back to the BSP's render chunks (bsp/<name>.dcb).  Output: <assets>/bsp/<name>.pl   (default <assets> = assets_build/<map>)
  'DCPL' | count u32 | count x 48 bytes: model_tag_index u32, x y z f32, yaw pitch roll f32 (radians), kind u8, representation u8,
  cull u16, halo (16 bytes, below)
kind: 0 scenery, 1 biped, 2 vehicle, 3 equipment, 4 weapon, 5 machine, 6 control, 7 light fixture
representation (byte 29): bits 0-1 representation: 0 default (the port decides, as before), 1 model, 2 card; bits 2-3 the
character LOD (profile `lod`): 0 auto, 1 high, 2 low (src/level.c placement_t.lod); bit 4 hidden in cutscenes; bit 5 an item created
at rest (scenario weapon `flags` / equipment `misc flags` bit 0 'initially at rest': OpenCE weapons.c weapon_place, equipment.c
equipment_place; src/level.c pickups_settle_placed leaves it where it is); bits 6-7 zero. Written from the pinned
dce-map-editor profile's `placements` rows (tools/assets/cutscene_profiles.py); rows whose position or model tag no longer
match the scenario are rejected, never silently applied. Older runtimes treat the byte as padding.
cull (bytes 30-31, little endian): 0 default (MODEL_FAR / CARD_FAR as before), else the draw distance in tenths of a world unit
(profile `cull_distance`, src/level.c placement_reach). Older runtimes treat it as padding.
halo (bytes 32-47, profile `halo`, see the module doc comment): brightness u8 (0 = no halo, else /255 x HALO_BRIGHT_MAX), size u8
(/255 x HALO_SIZE_MAX wu), feather u8 (/255), depth u8 (/255 x HALO_DEPTH_MAX wu), hue u8 (/255 x 360 degrees), flags u8 (bit 0
DRAW ON TOP), 4 bytes reserved (0), x y z s16 (tenths of a wu, OFFSET_UNIT). The row grew from 32 to 48 bytes for this; every
reader (src/level.c load_models, firefight_bsp_scenery) and writer (here, firefight_ring_rows / the FIREFIGHT terminal row in
src/level.c) changed together, so no 32-byte .pl survives a rebuild. A build always writes 48-byte rows.
A profile row with `disabled: true` is left out of every .pl (the object does not exist on the Dreamcast); placements.json
still lists it with pl_disabled true. `cutscene_hidden: true` sets byte 29 bit 4: a cutscene does not draw the row (gameplay does).
A profile row's `offset` [dx, dy, dz] (wu) and `yaw_offset` (degrees) are added to the row's position and yaw as it is packed (a
user departure: the object moves in gameplay and in cutscenes). BSP membership, placements.json `pos` / `rot` and the profile's
staleness check keep the scenario position; machines, controls and named placements refuse an offset (doors bind to their
position, src/level.c assign_script_names matches the script name by it).
Placements are at rest pose (no animation): nodes are not posed, vertices are used as stored.

Also writes <assets>/placements.json: one row per scenario placement (including ones no .pl lists), the editor's database:
  id '<kind>:<block index>' (block index = index inside the scenario block = inventory.json array order = 'object index' of
  the named object), kind, kind_id, block_index, name, name_index, palette_index, model_tag, pos, rot, placement_flags,
  not_automatic, variant, on_bsp_flags (scenery only), bsps (BSPs whose .pl holds the row), in_campaign (the campaign
  runtime loads it: kind not biped/vehicle and in some .pl), pl_representation (byte 29 bits 0-1 written), pl_lod (byte 29 bits
  2-3 written), pl_cull (bytes 30-31 written, tenths of a wu), pl_disabled (left out of the .pl files; bsps is then empty),
  pl_hidden (byte 29 bit 4 written: not drawn in cutscenes), pl_nodraw (byte 29 bit 6: loaded, solid, not drawn in gameplay), pl_offset ([dx, dy, dz] wu added to the written position),
  pl_yaw_offset (degrees added to the written yaw), pl_halo (the profile's normalized `halo` dict, or None: bytes 32-47 written).

placement_flags bit 0 'not automatic' (OpenCE objects.c object_new_from_scenario skips it at level load; scripts create it
later): with --skip-not-automatic (the Alpha maps, which run no scripts) those rows are left out of the .pl; without it (a10 and a30,
whose campaign packages handle them: objects.bin flags each named row 'not automatic' and src/level.c apply_scripted_objects keeps it absent
until the script's object_create) they are still written. Bipeds and vehicles are written but the campaign runtime never loads their .pl rows
(src/level.c load_models): placed-dead bodies come from campaign/bodies.bin (placed_bodies.py), vehicles from vehicles.bin.
`not_automatic` is exported so the editor can show them as script-created."""
import argparse
import json
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import cutscene_profiles as cp  # noqa: E402

KINDS = [(table, palette) for _, table, palette in sorted(cp.PLACEMENT_KINDS.values())]
KIND_NAMES = [name for name, _ in sorted(cp.PLACEMENT_KINDS.items(), key=lambda kv: kv[1][0])]
ROW = struct.Struct("<I6fBBH")   # the 32-byte base row; a halo (cp.HALO_STRUCT, 16 bytes) follows when present, bytes 32-47
NOT_AUTOMATIC = 1   # OpenCE scenario_definitions.h _scenario_object_placement_not_automatic_bit
AT_REST_FIELD = {"weapon": "flags", "equipment": "misc flags"}   # bit 0: _weapon_created_at_rest_bit / _scenario_equipment_levitate_bit


def get(node, key, default=None):
    """Works for halotags nodes (have .get) and plain dicts."""
    try:
        return node.get(key, default)
    except AttributeError:
        return default


def palette_models(scn, models):
    """kind palette table -> list of model tag or None (object tag's `model` dependency, if it is in models.pak)."""
    palettes = {}
    for _, pk in KINDS:
        row = []
        for entry in scn[pk]:
            dep = entry["name"]
            obj = dep.tag.node if dep else None
            model = obj["model"].tag.index if obj is not None and "model" in obj and obj["model"] else None
            row.append(model if model in models else None)
        palettes[pk] = row
    return palettes


def placement_records(scn, palettes):
    """Every scenario placement, in (kind, block index) order, as plain dicts. Nothing is dropped."""
    try:
        names = [str(n["name"]) for n in scn["object names"]]
    except (KeyError, TypeError):
        names = []
    records = []
    for kind_id, (table, pk) in enumerate(KINDS):
        for block, p in enumerate(scn[table]):
            palette_index = p["type"]
            model = palettes[pk][palette_index] if 0 <= palette_index < len(palettes[pk]) else None
            name_index = get(p, "name", -1)
            flags = int(get(p, "not placed", 0) or 0)
            bsp_flags = get(p, "bsp indices")
            records.append({
                "id": f"{KIND_NAMES[kind_id]}:{block}", "kind": KIND_NAMES[kind_id], "kind_id": kind_id,
                "block_index": block, "name": names[name_index] if 0 <= name_index < len(names) else None,
                "name_index": name_index, "palette_index": palette_index, "model_tag": model,
                "pos": [float(v) for v in p["position"]], "rot": [float(v) for v in p["rotation"]],
                "placement_flags": flags, "not_automatic": bool(flags & NOT_AUTOMATIC),
                "at_rest": KIND_NAMES[kind_id] in AT_REST_FIELD and bool(int(get(p, AT_REST_FIELD[KIND_NAMES[kind_id]], 0) or 0) & 1),
                "variant": int(get(p, "desired permutation", 0) or 0),
                "on_bsp_flags": int(bsp_flags) if bsp_flags is not None else None,
                "bsps": [], "in_campaign": False, "pl_representation": 0, "pl_lod": 0, "pl_cull": 0, "pl_disabled": False,
                "pl_hidden": False, "pl_nodraw": False, "pl_offset": [0.0, 0.0, 0.0], "pl_yaw_offset": 0, "pl_halo": None, "pl_light_mask": 0})
    return records


def apply_profile(records, profile, model_names=None):
    """Per-record .pl fields from the profile's placement rows: representation, LOD, cull u16, disabled. Returns
    (issues, {id: representation byte}) for rows that set a representation; LOD, cull and disabled land in the records
    (`pl_lod`, `pl_cull`, `pl_disabled`).

    A row is rejected (ERROR) when no scenario placement has that (kind, block), when its position differs, or when its
    model tag differs from the palette's model; the .pl writer refuses to build rather than apply a stale choice."""
    issues, applied = [], {}
    for r in records:   # doors, gates and other machines are always written as Model, whatever the profile says
        if r["kind"] in cp.NEVER_CARD_KINDS:
            r["pl_representation"] = cp.REPRESENTATION_BYTE["mesh"]
    if not profile:
        return issues, applied
    by_id = {r["id"]: r for r in records}
    seen = set()
    for row in profile.get("placements", []):
        kind, block = row.get("kind"), row.get("block_index")
        key = cp.placement_key(kind, block) if kind in cp.PLACEMENT_KINDS and isinstance(block, int) else repr(row)
        record = by_id.get(f"{kind}:{block}")
        if record is None:
            issues.append(cp.Issue(cp.ERROR, "placement_stale", f"{key}: the scenario has no such placement", [key]))
            continue
        if f"{kind}:{block}" in seen:
            issues.append(cp.Issue(cp.ERROR, "placement_duplicate", f"duplicate placement override {key}", [key]))
            continue
        seen.add(f"{kind}:{block}")
        pos = row.get("pos")
        if not isinstance(pos, list) or len(pos) != 3 or any(abs(float(a) - b) > 1e-3 for a, b in zip(pos, record["pos"])):
            issues.append(cp.Issue(cp.ERROR, "placement_stale", f"{key}: position no longer matches the scenario placement "
                                   f"{[round(v, 3) for v in record['pos']]}; review this override", [key]))
            continue
        if row.get("model_tag") is None or record["model_tag"] is None or int(row["model_tag"]) != record["model_tag"]:
            issues.append(cp.Issue(cp.ERROR, "placement_stale", f"{key}: model tag {row.get('model_tag')} is now "
                                   f"{record['model_tag']}; review this override", [key]))
            continue
        try:
            rep = cp.normalize_representation(row.get("representation"))
        except ValueError:
            issues.append(cp.Issue(cp.ERROR, "representation_unknown", f"{key}: unknown representation {row.get('representation')!r}", [key]))
            continue
        try:
            cull = cp.cull_distance_u16(row.get("cull_distance"))
        except (TypeError, ValueError) as error:
            issues.append(cp.Issue(cp.ERROR, "cull_distance_invalid", f"{key}: {error}", [key]))
            continue
        try:
            lod = cp.LOD_CODE[cp.normalize_lod(row.get("lod"))]
        except (TypeError, ValueError):
            issues.append(cp.Issue(cp.ERROR, "lod_unknown", f"{key}: unknown lod {row.get('lod')!r}", [key]))
            continue
        disabled = row.get("disabled", False)
        if not isinstance(disabled, bool):
            issues.append(cp.Issue(cp.ERROR, "disabled_invalid", f"{key}: disabled must be true or false", [key]))
            continue
        hidden = row.get("cutscene_hidden", False)
        if not isinstance(hidden, bool):
            issues.append(cp.Issue(cp.ERROR, "cutscene_hidden_invalid", f"{key}: cutscene_hidden must be true or false", [key]))
            continue
        nodraw = row.get("draw_off", False)
        if not isinstance(nodraw, bool):
            issues.append(cp.Issue(cp.ERROR, "draw_off_invalid", f"{key}: draw_off must be true or false", [key]))
            continue
        if nodraw and cp.is_door_machine(kind, (model_names or {}).get(record.get("model_tag"))):
            issues.append(cp.Issue(cp.ERROR, "draw_off_door", f"{key}: a door cannot be drawn off, an undrawn door leaves a see-through gap where it gates a portal "
                                   "(src/level.c door_gates_portal)", [key]))
            continue
        try:
            move = cp.normalize_offset(row.get("offset"))
            turn = cp.normalize_yaw_offset(row.get("yaw_offset"))
        except (TypeError, ValueError) as error:
            issues.append(cp.Issue(cp.ERROR, "offset_invalid", f"{key}: {error}", [key]))
            continue
        try:
            glow = cp.normalize_halo(row.get("halo"))
        except (TypeError, ValueError) as error:
            issues.append(cp.Issue(cp.ERROR, "halo_invalid", f"{key}: {error}", [key]))
            continue
        try:
            light_mask = cp.light_mask_bits(row.get("light_mask"))
        except (TypeError, ValueError) as error:
            issues.append(cp.Issue(cp.ERROR, "light_mask_invalid", f"{key}: {error}", [key]))
            continue
        if disabled and kind in cp.NEVER_DISABLE_KINDS:
            issues.append(cp.Issue(cp.ERROR, "disabled_device", f"{key}: a {kind} cannot be disabled, the mission scripts address devices by name", [key]))
            continue
        if (move or turn) and kind in cp.NEVER_DISABLE_KINDS:
            issues.append(cp.Issue(cp.ERROR, "offset_device", f"{key}: a {kind} cannot be moved, doors bind to their position "
                                   "and the mission scripts address devices by name", [key]))
            continue
        if (move or turn) and record["name_index"] >= 0:
            issues.append(cp.Issue(cp.ERROR, "offset_named", f"{key}: a named placement cannot be moved, the runtime finds its "
                                   "script name by the scenario position (src/level.c assign_script_names)", [key]))
            continue
        if kind in cp.NEVER_CARD_KINDS and rep == "card":
            rep = "mesh"
            issues.append(cp.Issue(cp.WARNING, "machine_not_card", f"{key}: a {kind} is never a card; it stays a model", [key]))
        if rep is not None:
            applied[record["id"]] = cp.REPRESENTATION_BYTE[rep]
            record["pl_representation"] = applied[record["id"]]
        record["pl_lod"] = lod
        record["pl_cull"] = cull
        record["pl_disabled"] = disabled
        record["pl_hidden"] = hidden
        record["pl_nodraw"] = nodraw
        record["pl_offset"] = move or [0.0, 0.0, 0.0]
        record["pl_yaw_offset"] = turn or 0
        record["pl_halo"] = glow
        record["pl_light_mask"] = light_mask   # #299: bits of cp.LIGHT_CLASS_BITS, written into the .dyl light flags by export_dynamic_lights.py (a lights-only rebake)
    return issues, applied


CUTSCENE_BSPS = {"a10_space", "x10hangar"}   # sets only the cinematics use: no gameplay placement is kept there by the AABB fallback
BOUNDING_LIFT = 0.3   # stand-in for the object's bounding offset (the second point OpenCE tests); agrees with the stored on_bsp_flags of 271 of 273 a10 scenery rows


def load_collision_tree(path):
    """(nodes (N,3) u32 plane/back/front, planes (P,4) f32) of a bsp/<name>.dcc (convert_collision.py): the structure bsp's bsp3d."""
    import numpy as np
    data = Path(path).read_bytes()
    if data[:4] != b"DCCB":
        raise ValueError(f"not a DCCB file: {path}")
    nodes_count, planes_count = struct.unpack_from("<II", data, 8)
    nodes = np.frombuffer(data, dtype="<u4", count=nodes_count * 3, offset=16).reshape(nodes_count, 3)
    offset = 16 + nodes_count * 12
    offset += -offset % 16
    planes = np.frombuffer(data, dtype="<f4", count=planes_count * 4, offset=offset).reshape(planes_count, 4)
    return nodes, planes


def point_in_leaf(tree, point):
    """OpenCE physics/bsp3d.c bsp3d_test_point != NONE: the point lies in a non-solid leaf of the structure bsp."""
    nodes, planes = tree
    node = 0
    for _ in range(256):
        plane, back, front = nodes[node]
        a, b, c, d = planes[plane]
        child = int(front) if a * point[0] + b * point[1] + c * point[2] - d >= 0 else int(back)
        if child == 0xFFFFFFFF:
            return False
        if child & 0x80000000:
            return True
        node = child
    return False


def on_bsp(tree, pos):
    """OpenCE objects/object_types.c object_types_place_objects: on_bsp_flags gets the BSP's bit when scenario_leaf_index_from_point finds a leaf
    for the position or for the transformed bounding offset (here: the position lifted by BOUNDING_LIFT)."""
    return point_in_leaf(tree, pos) or point_in_leaf(tree, (pos[0], pos[1], pos[2] + BOUNDING_LIFT))


def elevator_travels(scn, root):
    """{machine palette index: the translation (model space, x y z) of the machine's platform node from position 0 to position 1} for the palette entries whose machine tag has
    _machine_is_elevator_bit (machine flags bit 2, devices/device_definitions.h), read from the position animation of the machine's graph (convert_anims.py bake_devices does the same
    lookup). OpenCE machines are objects: a lift stays where it is when the structure BSP switches (object_types.c :1046 re-places only scenery and light fixtures), so a lift whose travel
    leaves its BSP must be in the .pl of every BSP its platform can be in. {} when the tags are not readable."""
    import numpy as np
    import anim_lib as al
    from convert_collision import read_pak
    try:
        pak = read_pak(root)
    except OSError:
        return {}
    travels = {}
    for index, entry in enumerate(scn["machine palette"]):
        dep = entry["name"]
        obj = dep.tag.node if dep else None
        if obj is None or not (int(obj["machine flags"]) & 4) or not obj["animation graph"] or not obj["model"]:
            continue
        graph, model = obj["animation graph"].tag, obj["model"].tag
        try:
            _, anims = al.load_antr(pak[graph.index][1], model_nodes=model.node["nodes"])
            position, _ = al.device_animations(graph.node)
            a = anims[position]
            delta = a.pos[a.frames - 1] - a.pos[0]
        except (KeyError, IndexError, ValueError, TypeError):
            continue
        node = int(np.argmax(np.abs(delta).max(1)))
        if float(np.abs(delta[node]).max()) > 1.0e-4:
            travels[index] = [float(v) for v in delta[node]]
    return travels


ELEVATOR_STEP = 4.0   # wu between the sample points of a platform's travel (BSP membership of the sweep)


def sweep_points(r):
    """The scenario position, and for an elevator machine the points of its platform's whole travel (position 0 .. 1 either side of the placement, since the placement's own position
    value is not in the record): every one is a place the platform can be in, and so a BSP the lift must exist in."""
    import numpy as np
    pos = np.array(r["pos"], np.float32)
    travel = r.get("elevator_travel")
    if not travel:
        return pos[None, :]
    yaw = r["rot"][0]
    c, s = math.cos(yaw), math.sin(yaw)
    t = np.array([travel[0] * c - travel[1] * s, travel[0] * s + travel[1] * c, travel[2]], np.float32)
    n = max(1, int(math.ceil(float(np.linalg.norm(t)) / ELEVATOR_STEP)))
    return np.array([pos + t * (k / n) for k in range(-n, n + 1)], np.float32)


def build_pl(records, boxes_by_bsp, trees_by_bsp=None):
    """-> {bsp short name: (rows bytes list)} and updates each record's bsps / in_campaign.

    boxes_by_bsp: short name -> (lo, hi) numpy arrays of the BSP's render-chunk AABBs (sfx_areas.chunk_boxes).
    trees_by_bsp: short name -> load_collision_tree(). A row is written to a BSP when a render cluster's box holds it (the old test, which stands for
    OpenCE's render cluster membership) AND a leaf of the BSP's tree holds it (OpenCE on_bsp_flags). A row no tree holds in any BSP keeps the box
    test, except in the cutscene-only sets, where such a row is junk. Without trees the box test alone decides, as before."""
    import numpy as np
    trees_by_bsp = trees_by_bsp or {}
    leaf_members = {}
    for r in records:
        if r["model_tag"] is None or r.get("pl_disabled") or not trees_by_bsp:
            continue
        leaf_members[r["id"]] = {short for short, tree in trees_by_bsp.items() if any(on_bsp(tree, [float(v) for v in pt]) for pt in sweep_points(r))}
    out = {}
    for short, (lo, hi) in boxes_by_bsp.items():
        rows = []
        for r in records:
            if r["model_tag"] is None or r.get("pl_disabled"):
                continue
            pos = np.array(r["pos"], np.float32)
            members = leaf_members.get(r["id"])
            if not ((lo - 0.5 <= sweep_points(r)[:, None, :]) & (sweep_points(r)[:, None, :] <= hi + 0.5)).all(2).any():
                continue   # not in a render cluster of this BSP: OpenCE draws only objects in a rendered cluster
            if members and short in trees_by_bsp and short not in members:
                continue   # in a cluster's box but in solid space or outside the BSP's leaves: the object does not exist here
            if members is not None and not members and short in CUTSCENE_BSPS:
                continue   # held by no BSP's leaves and only by a cutscene set's box: an object of some other room
            yaw, pitch, roll = r["rot"]
            # The editor offset moves the baked row only; `r["pos"]` stays the scenario position (BSP membership above, the
            # profile staleness check, the script-name match in src/level.c)
            pos = pos + np.array(r.get("pl_offset", (0, 0, 0)), np.float32)
            yaw += math.radians(r.get("pl_yaw_offset", 0))
            rows.append(ROW.pack(r["model_tag"], *pos, yaw, pitch, roll, r["kind_id"],
                                cp.pl_flags_byte(r["pl_representation"], r.get("pl_lod", 0), r.get("pl_hidden", False), r.get("at_rest", False), r.get("pl_nodraw", False)),
                                r.get("pl_cull", 0)) + cp.halo_bytes(r.get("pl_halo")))
            r["bsps"].append(short)
        out[short] = rows
    for r in records:
        r["in_campaign"] = bool(r["bsps"]) and r["kind"] in cp.CAMPAIGN_PL_KINDS
    return out


CARD_PIN_MAPS = ("a50", "b30", "c10")   # maps whose per-map editor pin (assets_editable/dce-map-editor/maps/<map>) holds cutscene card rows


def card_rows_of_map_pin(map_name, root):
    """The CARD rows only of a map's own editor pin, as a profile apply_profile takes (her ruling 2026-10-30: a baked scene's card rows draw their cards again, so a
    row saved as Card in the map editor must reach the .pl: byte 29 representation 2). Nothing else of the pin is applied here (its disabled / offset / LOD / cull / halo rows
    change gameplay and stay the map editor's own bake). A map with no such pin, or no card row: None."""
    pdir = cp.PROJECT / "maps" / map_name
    if map_name not in CARD_PIN_MAPS or not ((pdir / "project.json").is_file() or cp.recommended_map_of(pdir)):   # no editor folder: the shipped Recommended Settings
        return None
    pin = cp.load_selected_build_profile(cp.ROOT / "assets_build" / map_name, pdir)   # the store reads the map's own built inventory, not the output folder
    rows = [{k: v for k, v in r.items() if k in ("kind", "block_index", "name", "model_tag", "model_name", "pos", "id", "representation")}
            for r in (pin or {}).get("placements", []) if r.get("representation") == "card"]
    return dict(pin, actors=[], placements=rows) if rows else None


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--map", default="a10")
    parser.add_argument("--assets", type=Path, help="asset root holding bsp/*.dcb; .pl and placements.json go here (default assets_build/<map>)")
    parser.add_argument("--profile", type=Path, help="frozen editor profile snapshot (default: the pinned build version)")
    parser.add_argument("--skip-not-automatic", action="store_true",
                        help="leave out the rows scripts create (OpenCE object_new_from_scenario skips them): Alpha maps")
    args = parser.parse_args(argv)
    import halotags as ht
    import sfx_areas as sa
    root = args.assets or ht.ROOT / "assets_build" / args.map
    profile = None
    if args.profile:
        profile = cp.upgrade_profile(json.loads(args.profile.read_text(encoding="utf-8")))
    elif root.resolve() == (ht.ROOT / "assets_build" / "a10").resolve():
        profile = cp.load_selected_build_profile(root)   # read-only: never writes the editor project
    if profile is None and not args.profile and args.map != "a10":
        pin = cp.map_pin(args.map)   # her chosen editor state of the map (2026-11-05: disabled, LOD, cutscene-hidden, offset, cull, halo and Card rows; stale rows ERROR below)
        profile = dict(pin, actors=[]) if pin else card_rows_of_map_pin(args.map, root)   # no pin: a50 / b30 / c10 keep their Card rows if any
        if pin:
            rows = pin.get("placements", [])
            print(f"  map pin: {len(rows)} placement rows, {sum(1 for r in rows if r.get('disabled'))} disabled, {sum(1 for r in rows if r.get('cutscene_hidden'))} cutscene-hidden, "
                  f"{sum(1 for r in rows if r.get('lod'))} LOD-pinned, {sum(1 for r in rows if r.get('representation') == 'card')} card")
    m = ht.load_map(args.map)
    scn = m.find("scnr")[0].node
    palettes = palette_models(scn, {t.index for t in m.find("mode")})
    records = placement_records(scn, palettes)
    travels = elevator_travels(scn, ht.ROOT / "assets_build" / args.map)
    for rec in records:
        if rec["kind"] == "machine" and rec["palette_index"] in travels:
            rec["elevator_travel"] = travels[rec["palette_index"]]   # the lift's platform travel: its BSP membership covers the whole sweep (elevator_travels)
    names_path = root / "models.json"
    names = {int(r["tag"]): r["name"] for r in json.loads(names_path.read_text())} if names_path.is_file() else {}
    issues, applied = apply_profile(records, profile, names)
    errors = [i for i in issues if i.severity == cp.ERROR]
    if errors:
        raise SystemExit("convert_placements: " + str(cp.ProfileError(errors)))
    boxes = {}
    for entry in scn["structure bsps"]:
        short = entry["structure bsp"].path.split("\\")[-1]
        if not (root / "bsp" / f"{short}.dcb").exists():   # a BSP not converted: no .pl (a set without surfaces, d40_space, has a .dcb and an empty .pl)
            continue
        boxes[short] = sa.chunk_boxes(root / "bsp" / f"{short}.dcb")
    if args.skip_not_automatic:
        for r in records:
            if r.get("not_automatic"):
                r["pl_disabled"] = True   # never created without a script: no .pl row, listed as such
    # a set without surfaces (d40_space, convert_bsp.convert_set) has no render cluster box and its empty collision tree holds every point: no leaf membership
    trees = {short: load_collision_tree(root / "bsp" / f"{short}.dcc") for short in boxes if (root / "bsp" / f"{short}.dcc").is_file() and len(boxes[short][0])}
    pl = build_pl(records, boxes, trees)
    overridden = [r for r in records if r["id"] in applied or r["pl_cull"] or r["pl_disabled"] or r["pl_lod"] or r["pl_hidden"] or r["pl_nodraw"]
                  or any(r["pl_offset"]) or r["pl_yaw_offset"] or r.get("pl_halo") or r.get("pl_light_mask")]
    for record in overridden:
        key = record["id"]
        if record["pl_disabled"]:
            continue
        if not record["bsps"]:
            print(f"  warning: placement override {key} is listed by no BSP's .pl and has no effect")
        elif record["kind"] in ("biped", "vehicle"):
            print(f"  warning: placement override {key}: campaign mode skips .pl {record['kind']} rows; no effect in the campaign")
    culled = sum(1 for r in overridden if r["pl_cull"])
    disabled = sum(1 for r in overridden if r["pl_disabled"])
    total = 0
    for short, rows in pl.items():
        (root / "bsp" / f"{short}.pl").write_bytes(b"DCPL" + struct.pack("<I", len(rows)) + b"".join(rows))
        total += len(rows)
        print(f"{short:10} {len(rows):4} placements, {len({r[:4] for r in rows}):3} models")
    (root / "placements.json").write_text(json.dumps(records, indent=1) + "\n", encoding="utf-8")
    script_created = sum(1 for r in records if r["not_automatic"] and r["bsps"])
    print("total", total, f"({len(records)} scenario placements in placements.json, {len(applied)} representation overrides,"
          f" {culled} draw-distance overrides, {disabled} disabled rows left out,"
          f" {script_created} 'not automatic' rows still written as always-present, see header)")


if __name__ == "__main__":
    main()
