#!/usr/bin/env python3
"""Per-BSP asset floor and animation graph residency of a built compiled campaign map (a30, a50, b30).

  python tools/assets/campaign_floor.py a30 [a50 ...] [--anims PATH]    one line per BSP: models, graphs, floor

build_map.campaign_dependencies does this for a10 only (its BSP names and a10.dccp are fixed). This is the same sum for any map that has
campaign/runtime_audit.json: what src/level.c holds in RAM for ONE BSP. Gameplay loads one BSP per level_view call and unload_assets()
(unload_bsp + unload_models) frees every model and every graph at its end, so residency is per BSP and nothing accumulates across a BSP switch
(OpenCE scenario_switch_structure_bsp unloads the old structure before the next; level.c load_models builds the graphs of its placements,
of the spawns whose `bsp` is this one (load_slot -> load_anims -> load_graph) and of the first-person weapons and the player's body).

Counted like build_map.py's a10 staging: the BSP (.dcb), its collision (.dcc), the actors' collision meshes (bodymesh.bin, per map, body_mesh.py), the OpenCE biped mover's features (.dcm + decode caches + the shared scratch), the object light grid (.dcl), every model of the BSP (placements + spawns +
first-person weapons), every graph those models name (DCN2 plus its DCDA / DCWC / DCDV rows), the Chief's body (player_body.py) and the
shadow_proxy.pak rows of the BSP's character models (the WORLD SERIES / CALIBUR worst case: any other OBJECT SHADOWS value loads none), and the campaign/*.bin + <map>.dccp files (a map's cutscene bins only on a10, which keeps them loaded: campaign_resident_bytes).  NOT counted: executable, stacks, render and skin scratch, per-model rigs, indexes, allocator overhead, vehicle
models a script creates, cutscene actors.  It is a floor, not a measured peak (VERBOSE PEAK on the console is the measurement).
"""
import argparse
import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_map as ba  # noqa: E402   (a10's helpers: pak_entries, model_entries, mover_bytes ...; until 2026-10-27 build_a10.py)
import fp_rigs  # noqa: E402
import player_body  # noqa: E402
import ram_ladder  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
BUDGET = 11 << 20   # the campaign floor's RAM budget (docs/PERF_NOTES.md: 'c40_b has 1,326 B of headroom (10.999 MiB of 11.0)')


def graph_keys_of(models, anims, stream):
    """{graph key: [model/rig keys that name it]} for the DCAR rows among `models` (tag indices, or 0x40000000 | tag for the hands)"""
    graphs = {}
    for key in set(models) & anims.keys():
        offset, size = anims[key]
        stream.seek(offset)
        row = stream.read(min(12, size))
        if len(row) == 12 and row[:4] == b"DCAR":
            graph, = struct.unpack_from("<I", row, 4)
            if (0x80000000 | graph) not in anims:
                raise ValueError(f"animation graph {graph} absent for model {key}")
            graphs.setdefault(0x80000000 | graph, []).append(key)
    return graphs


def floors(name, anims_path=None, root=None):
    """{bsp name: dict(models, model_bytes, graphs, anim_bytes, body_bytes, per_graph{antr: bytes}, floor, ...)}"""
    src = (root or ROOT) / "assets_build" / name
    models = ba.model_entries(src)   # a character at its heaviest tier (models_b.pak / models_f.pak)
    apath = Path(anims_path) if anims_path else src / "anims.pak"
    anims = ba.pak_entries(apath, b"DCAP")
    weapons = json.loads((src / "weapons.json").read_text(encoding="utf-8"))["weapons"]
    fp_models = [w["fp_model"] for w in weapons if w.get("fp_model") not in (None, 0xFFFFFFFF)]
    index = (src / "tagindex.bin").read_bytes()
    count, = struct.unpack_from("<I", index, 4)
    names = {}
    for i in range(count):
        offset, = struct.unpack_from("<I", index, 8 + i * 12 + 4)
        if index[8 + i * 12:12 + i * 12] == b"edom":
            names[index[offset:index.index(0, offset)].decode("ascii")] = i
    hands = names.get(fp_rigs.HANDS)
    fp = set(fp_models) | ({hands} if fp_models and hands is not None else set())
    body = player_body.check(name, src)
    audit = json.loads((src / "campaign" / "runtime_audit.json").read_text(encoding="utf-8"))
    actors = {}
    for spawn in audit["spawns"]:
        actors.setdefault(spawn["bsp"], set()).add(spawn["model"])
    campaign_bytes = campaign_resident_bytes(src, name)
    bodymesh = (src / "bodymesh.bin").stat().st_size if (src / "bodymesh.bin").exists() else 0   # per map, loaded with weapons.bin (level.c)
    vehcoll = vehicle_collision_bytes(src)   # the ship hulls (VEHICLES B): per map, loaded with vehicles.bin
    vehbin = sum((src / f).stat().st_size for f in ("vehicles.bin", "vehpaths.bin") if (src / f).exists())   # 9c P5: the vehicle table file and the baked ship paths, resident per map (level.c)
    proxies = proxy_rows(src)   # src/level.c shadow_proxy_attach: one resident row (2.4 KB) per character model the BSP loads
    out = {}
    ladder = ram_ladder.load()   # tools/assets/ram_ladder.json: the steps a tight BSP takes by data (docs/archive/campaign/RAM_DEGRADE_LADDER.md)
    with apath.open("rb") as stream:
        for bsp_index, bsp in enumerate(json.loads((src / "bsp" / "bsp_index.json").read_text(encoding="utf-8"))):
            area = src / "bsp" / bsp
            needed, _ = ba.placement_models(area.with_suffix(".pl"))
            needed |= fp | actors.get(bsp_index, set())
            graphs = graph_keys_of(needed | {0x40000000 | t for t in fp_models}, anims, stream)
            body_models, body_graphs = {body["model_tag"]} - needed, {body["graph_key"]} - set(graphs)
            body_share = sum(models[t][1] for t in body_models if t in models) + ba.graph_bytes(anims, body_graphs)
            needed |= body_models
            for g in body_graphs:
                graphs.setdefault(g, [])
            model_bytes = sum(models[t][1] for t in needed if t in models)
            anim_bytes = ba.graph_bytes(anims, set(graphs))
            bsp_bytes = area.with_suffix(".dcb").stat().st_size
            collision = area.with_suffix(".dcc").stat().st_size
            light = area.with_suffix(".dcl").stat().st_size if area.with_suffix(".dcl").exists() and ".dcl" not in ram_ladder.skipped_suffixes(name, bsp, ladder) else 0   # a ladder step keeps it off the disc
            proxy = sum(size for tag, size in proxies.items() if tag in needed)
            objects = ba.object_mover_bytes(src / "campaign")   # the scenery's collision features (objfeat.pak, K2-C2): per map, loaded with it
            mover = ba.mover_bytes(area)   # the OpenCE biped mover of this BSP (the player and the actors walk on it): .dcm + decode caches + the shared scratch (build_map.MOVER_*)
            out[bsp] = dict(models=len(needed), model_bytes=model_bytes, graphs=len(graphs), anim_bytes=anim_bytes, body_bytes=body_share,
                            per_graph={g & 0x7FFFFFFF: ba.graph_bytes(anims, {g}) for g in graphs},
                            bsp_bytes=bsp_bytes, collision_bytes=collision, light_bytes=light, mover_bytes=mover, object_bytes=objects, campaign_bytes=campaign_bytes,
                            bodymesh_bytes=bodymesh, vehcoll_bytes=vehcoll, vehbin_bytes=vehbin, proxy_bytes=proxy, ladder=ram_ladder.steps_of(name, bsp, ladder),
                            floor=bsp_bytes + collision + light + mover + objects + model_bytes + anim_bytes + campaign_bytes + bodymesh + vehcoll + vehbin + proxy)
    return out


# The map's cutscene data, campaign/cinematics.bin (the scenes), cinematic_paths.bin and cinematic_vpaths.bin (loaded with it, cinematic.c cinematic_load).
# src/level.c level_campaign (:17929-17949 at e194d43): only a10 opens on a movie and keeps them loaded (`map_current()==MAP_A10 ? cinematic_load : cinematic_unload`); every other map
# loads them at its CAMP_MOVIE event and `if(map_current()!=MAP_A10) cinematic_unload()` frees them after the scene (d40's x70 "~270 KB the gameplay never needs").
# The gameplay floor therefore does not count them there. (cinematic_anims.pak is scene-scoped, level.c open_scene_animations/close_scene_animations, and is not *.bin.)
def proxy_rows(src):
    """{model tag: row bytes} of the map's shadow_proxy.pak (DCSP, tools/assets/shadow_proxy.py), {} without one."""
    path = src / "shadow_proxy.pak"
    if not path.exists():
        return {}
    data = path.read_bytes()
    if len(data) < 12 or data[:4] != b"DCSP":
        return {}
    count, = struct.unpack_from("<I", data, 8)
    return {tag: size for tag, _, size in (struct.unpack_from("<3I", data, 12 + i * 12) for i in range(count))}


CINEMATIC_BINS = ("cinematics.bin", "cinematic_paths.bin", "cinematic_vpaths.bin")
CINEMATIC_RESIDENT_MAPS = ("a10",)


def campaign_resident_bytes(src, name):
    """campaign/*.bin + <map>.dccp resident in gameplay: the map's cutscene bins only for a map that keeps them loaded (a10)."""
    skip = set() if name in CINEMATIC_RESIDENT_MAPS else set(CINEMATIC_BINS)
    return sum(p.stat().st_size for p in (src / "campaign").glob("*.bin") if p.name not in skip) + (src / "campaign" / f"{name}.dccp").stat().st_size


def vehicle_collision_bytes(src):
    """Main RAM of the ship hulls (src/vehcoll.c vehcoll_load, VEHICLES B): vehcoll.pak + vehfeat.pak read in place, a bipmove part per hull part and ONE decode cache
    (VEHCOLL_SURF_SLOTS / LEAF_SLOTS are half the scenery cache's, counted here at the scenery cache's size: an upper bound). 0 without vehcoll.pak."""
    import struct
    pak, feat = src / "vehcoll.pak", src / "vehfeat.pak"
    if not pak.exists() or not feat.exists():
        return 0
    parts, = struct.unpack_from("<I", feat.read_bytes(), 8)
    return pak.stat().st_size + feat.stat().st_size + (parts * ba.MOVER_PART_BYTES + ba.MOVER_OBJECT_CACHE_BYTES if parts else 0)


# 69 ARENA A4 (Halo: DCE DEPARTURE): OUTPOST FIREFIGHT on a BSP arena (src/firefight_arenas.h) holds the arena's BSP like a campaign BSP, but not the campaign: no
# scenario package, scripts, ai.bin or placements (A1 places no .pl), and its models are the run's, not the BSP's. An UPPER bound of those: every character model the map's
# campaign spawns anywhere (the side's roster is a subset of the host's units), every weapon's world and first person model (the ring, the drops), every vehicle type's model
# (FFVEH's Warthog / Ghost), the player's body (the bots share its model and graph, ff_bodies_load) and the graphs they name; plus the arena's props' collision (objcoll.pak +
# objfeat.pak), ffbody.bin and the vehicle tables; and (A1b) the scenery the arena keeps of its BSP's .pl (kinds 0 and 7 within the barrier + 40 wu of the centre, level.c
# firefight_bsp_scenery; firefight_arenas.h gives the centres). Not counted, as for the campaign rows: the prop models (P70: the host's scenery, a few hundred KB of models.pak).
FIREFIGHT_ARENAS = {"b30": ("b30a",), "c40": ("c40_a",)}


def firefight_floors(name, root=None):
    """{bsp: dict(...)} of the FIREFIGHT rows of a host map's arena BSPs (FIREFIGHT_ARENAS)."""
    src = (root or ROOT) / "assets_build" / name
    models = ba.model_entries(src)
    apath = src / "anims.pak"
    anims = ba.pak_entries(apath, b"DCAP")
    wj = json.loads((src / "weapons.json").read_text(encoding="utf-8"))
    weapons = wj["weapons"]
    fp_models = [w["fp_model"] for w in weapons if w.get("fp_model") not in (None, 0xFFFFFFFF)]
    world_models = {w["model"] for w in weapons if w.get("model") not in (None, 0xFFFFFFFF)}
    audit = json.loads((src / "campaign" / "runtime_audit.json").read_text(encoding="utf-8"))
    units = {spawn["model"] for spawn in audit["spawns"]}
    vj = src / "vehicles.json"
    vehicle_models = {t["model_tag"] for t in json.loads(vj.read_text(encoding="utf-8"))["model"]["types"]} if vj.exists() else set()
    body = player_body.check(name, src)
    index = (src / "tagindex.bin").read_bytes()
    count, = struct.unpack_from("<I", index, 4)
    hands = None
    for i in range(count):
        offset, = struct.unpack_from("<I", index, 8 + i * 12 + 4)
        if index[8 + i * 12:12 + i * 12] == b"edom" and index[offset:index.index(0, offset)].decode("ascii") == fp_rigs.HANDS:
            hands = i
    needed = set(fp_models) | world_models | units | vehicle_models | {body["model_tag"]} | ({hands} if hands is not None else set())
    sizes = lambda *names: sum((src / f).stat().st_size for f in names if (src / f).exists())
    tables = sizes("bodymesh.bin", "ffbody.bin", "vehicles.bin", "campaign/objcoll.pak") + vehicle_collision_bytes(src) + ba.object_mover_bytes(src / "campaign")
    proxies = proxy_rows(src)
    out = {}
    with apath.open("rb") as stream:
        graphs = graph_keys_of(needed | {0x40000000 | t for t in fp_models}, anims, stream)
        graphs.setdefault(body["graph_key"], [])
        model_bytes = sum(models[t][1] for t in needed if t in models)
        anim_bytes = ba.graph_bytes(anims, set(graphs))
        proxy = sum(size for tag, size in proxies.items() if tag in needed)
        for bsp in FIREFIGHT_ARENAS.get(name, ()):
            area = src / "bsp" / bsp
            bsp_bytes = area.with_suffix(".dcb").stat().st_size
            collision = area.with_suffix(".dcc").stat().st_size
            light = area.with_suffix(".dcl").stat().st_size if area.with_suffix(".dcl").exists() else 0
            mover = ba.mover_bytes(area)
            scenery = firefight_scenery_models(area.with_suffix(".pl"), name, bsp) - needed
            scenery_bytes = sum(models[t][1] for t in scenery if t in models)
            scenery_graphs = graph_keys_of(scenery, anims, stream).keys() - graphs.keys()
            scenery_bytes += ba.graph_bytes(anims, set(scenery_graphs))
            out[bsp] = dict(scenery=len(scenery), scenery_bytes=scenery_bytes, models=len(needed), model_bytes=model_bytes, graphs=len(graphs), anim_bytes=anim_bytes, tables=tables, proxy_bytes=proxy,
                            bsp_bytes=bsp_bytes, collision_bytes=collision, light_bytes=light, mover_bytes=mover,
                            floor=bsp_bytes + collision + light + mover + model_bytes + anim_bytes + tables + proxy + scenery_bytes)
    return out


ARENA_ROW = r'"(\w+)", \d+, \d+, \d+, \d+, "(\w+)", \{ (-?[\d.]+)f, (-?[\d.]+)f, -?[\d.]+f \}, ([\d.]+)f,.*?\n        "[A-Z ,]+", (\d+), (?:NULL|&\w+)(?:, \d+, (?:NULL|\w+))?,\n    \},'


def firefight_arena_circles(header=None):
    """The free-play rows of src/firefight_arenas.h as (map, bsp, centre x, y, radius): the ARENA row's pieces a FIREFIGHT host loads (OUTPOST M2's contract-only rows,
    pick 255 = firefight.h FF_PICK_CONTRACT, are not hosted until M3 and are left out). The row layout: map, arena, barrier, near_dm, up_dm, bsp, { centre }, radius, ... name, pick, nogo, then the sealers' count and array (SEALS, arena_bake.py)."""
    import re
    if header is None:
        header = (ROOT / "src" / "firefight_arenas.h").read_text(encoding="utf-8")
    return [(m, b, float(x), float(y), float(r)) for m, b, x, y, r, pick in re.findall(ARENA_ROW, header, re.S) if int(pick) != 255]


def firefight_scenery_models(pl, name, bsp, reach=40.0):
    """Model tags of the .pl rows a BSP arena keeps (level.c firefight_bsp_scenery): kind 0 or 7 within any of the BSP's free-play arenas' radius + reach."""
    circles = [(x, y, r) for m, b, x, y, r in firefight_arena_circles() if m == name and b == bsp]
    data = pl.read_bytes()
    count, = struct.unpack_from("<I", data, 4)
    tags = set()
    for i in range(count):
        tag, x, y = struct.unpack_from("<Iff", data, 8 + i * 32)
        if data[8 + i * 32 + 28] in (0, 7) and any((x - cx) ** 2 + (y - cy) ** 2 <= (r + reach) ** 2 for cx, cy, r in circles):
            tags.add(tag)
    return tags


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("maps", nargs="+")
    parser.add_argument("--anims", help="read this anims.pak instead of the map's (compare a before copy)")
    parser.add_argument("--firefight", action="store_true", help="the OUTPOST FIREFIGHT rows of the host's BSP arenas (FIREFIGHT_ARENAS) instead of the campaign's")
    args = parser.parse_args(argv)
    if args.firefight:
        for name in args.maps:
            for bsp, a in firefight_floors(name).items():
                print(f"{name} {bsp:14} FIREFIGHT  models {a['models']:3} {a['model_bytes'] / 1048576:5.2f} MiB  graphs {a['graphs']:2} {a['anim_bytes'] / 1048576:5.2f} MiB  scenery {a['scenery']:2} {a['scenery_bytes'] / 1048576:4.2f} MiB"
                      f"  tables {a['tables'] / 1024:6.0f} KB  floor {a['floor'] / 1048576:5.2f} MiB  headroom {BUDGET - a['floor']:8d} B")
        return
    for name in args.maps:
        for bsp, a in floors(name, args.anims).items():
            print(f"{name} {bsp:14} models {a['models']:3} {a['model_bytes'] / 1048576:5.2f} MiB  graphs {a['graphs']:2} {a['anim_bytes'] / 1048576:5.2f} MiB"
                  f"  (body {a['body_bytes'] / 1048576:.2f})  floor {a['floor'] / 1048576:5.2f} MiB"
                  f"  (shadow proxies {a['proxy_bytes']:6d} B)  headroom {BUDGET - a['floor']:8d} B" + (f"  ladder {','.join(a['ladder'])}" if a["ladder"] else ""))


if __name__ == "__main__":
    main(sys.argv[1:])
