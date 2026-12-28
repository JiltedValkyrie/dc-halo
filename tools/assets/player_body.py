#!/usr/bin/env python3
"""The Chief's third-person body of one built map: what the player corpse needs and what it costs (M4 player death).

  python tools/assets/player_body.py [a10 c40 ...]      print the report of each built map (default: every map with the paks)

OpenCE keeps the dead player's body as a visible biped that plays the cyborg's death clip while the dead camera orbits it
(units/units.c unit_died -> player_died; camera/dead_camera.c).  The port draws that body from the same cyborg model and graph
every map already carries; this module is the build-time proof that every piece is there, and prints the memory it takes like
fp_rigs.py does for the first-person rigs.  Nothing here writes a file: the data is already in the paks (see "Why nothing is added").

Loader contract (src/level.c; every lookup is by tag name, the same way load_viewmodel finds the hands):
  tagindex.bin            'mode' "characters\\cyborg\\cyborg"  -> M, the body model tag index (a10: 1386)
                          'antr' "characters\\cyborg\\cyborg"  -> G, the PLAYER graph tag index (a10: 1393)
                          'bipd' "characters\\cyborg\\cyborg"  -> B, the player biped tag (a10: 3103; its damage thresholds row)
  models.pak              key M: the 'DCMD' body (19 nodes, one region / permutation, two LODs, four shaders over ONE base bitmap)
  anims.pak               key M:               'DCAR' map of the body's nodes (u8[count], graph node index) -> the rig map
                          key 0x80000000 | G:  'DCN2' graph (the 195 cyborg clips, ~760 KB: by far the biggest part of the cost)
                          key 0xA0000000 | G:  'DCDA' unit damage table: s-kill front gut -> the death clip, thresholds row for B
                          key 0xC0000000 | G:  'DCWC' stance table (optional for a corpse)
  bitmaps.pak             the base bitmap of the shaders: the Chief's TINT (convert_bitmaps.py TINT_BIPED, the biped's `change
                          colors` baked into the diffuse map by the multipurpose mask) is IN the texture, so the corpse needs no
                          runtime tint, and the same texture draws the placed Chief everywhere else.
The DCAR of M may name another graph than G.  anims.pak bakes ONE graph per model (convert_anims.py `pairs`, the last biped palette
entry wins): a10's palette also holds the cinematic cyborg (graph 1911, the empty x30 cinematic graph) and so the DCAR of 1386
says 1911 while the death clips live in 1393.  Both graphs have the same 19 nodes (same names and parents, checked here against the
DCN2 parents and in tests/test_chief_body.py against the retail tags), so the rig map of M is the rig map for G: the corpse loads
the rig map from key M, but the GRAPH from key 0x80000000 | G, never from the DCAR's antr field.  Changing the DCAR instead
would change what the cinematic hero path sees (cinematic behaviour stays unchanged).

Why nothing is added to the paks: convert_models.py packs EVERY `mode` tag of the map, so the body is in models.pak of all ten
maps whether or not an actor or a placement refers to it (a10 placements never name the player model); convert_bitmaps.py converts
every bitmap (tint included); convert_anims.py bakes the PLAYER_BIPEDS graph (and its DCDA / DCWC rows) in every map whose scenario
or `bipd` tags have the cyborg.  The `--include-heroes` flag of bake_scripted_impostors.py is about CARDS of scripted cutscene
clips, not about meshes: the corpse is a skinned mesh, never a card.  What the build did NOT do was check or count it: level.c loads
only the placed models, and build_a10.campaign_dependencies (now build_map's) counted a graph only when a DCAR named it (1393 was invisible).

Budget (like fp_rigs.FP_LIMIT): the body's own bytes (mesh + graph + damage / stance rows + rig map) are limited to
PLAYER_BODY_LIMIT per map; the build fails above it.  The rule for the integrator, in order:
  1. within the limit: load the body with the BSP and keep it resident (no disc read at the moment of death), or read the graph
     at PLAYER_DEAD (one read of graph_bytes; the dead camera eases in over 3 s, so a hitch there is hidden);
  2. over the limit, or the loader cannot allocate it (allocation failure, graph slots): the camera-only dead camera (the plan's
     documented fallback; the body is simply not drawn).
`lean_bytes` is what a death-only graph would cost (the clips the cyborg's kill table and stand seat can play, from the DCN2 data
offsets).  The follow-up is built (2026-10-24): convert_anims.py body_keep bakes the body graph lean on every map of BODY_TRIM_MAPS (the death clips, the map's
vehicle-seat clips, the idles, the cryo tube): graph_bytes below is the lean size there and 778,168 B on a10.
"""
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BODY = "characters\\cyborg\\cyborg"   # the model, the antr and the bipd tag of the player all carry this name
GRAPH_KEY, DAMAGE_KEY, STANCE_KEY = 0x80000000, 0xA0000000, 0xC0000000   # convert_anims.py (tests/test_chief_body.py pins them)
DAMAGE_TABLE = 176
S_KILL_FRONT_GUT = (2 * 4 + 0) * 11 + 0   # OpenCE models/model_animations.c: ((type * 4) + direction) * 11 + part
# The body is ~0.83 MB today (graph 760 KB + mesh 55 KB + rows 9 KB).  1 MiB is the ceiling in the sense of fp_rigs.FP_LIMIT: above
# it the build fails and the integrator takes the camera-only dead camera (module docstring).
CC_COPY_DATA_INDEX = 0xC0   # convert_bitmaps.py CC_COPY_DATA_INDEX: data indices 0xC0..0xEF are the armour copies of the change colours (CC_COPY_ROWS 0x30)
HERO512_DATA_INDEX = 0xB0   # convert_bitmaps.py: the cutscene-only 512 px VQ second entry of the Chief's and Cortana's base maps (tests/test_chief_body.py pins the value)
PLAYER_BODY_LIMIT = 1048576
# Halo CE Retail PC cyborg antr carries extra flamethrower + plasma_cannon animations (~968 KB graph + ~197 KB mesh = ~1148 KB);
# keep PLAYER_BODY_LIMIT at 1 MiB for all Xbox campaign/MP maps and raise the ceiling only for PC MP maps.
PC_PLAYER_BODY_LIMIT = 1280 * 1024


def limit_for(name):
    """Per-map player body RAM ceiling: 1 MiB for all Xbox campaign/MP maps, PC_PLAYER_BODY_LIMIT for PC MP maps."""
    here = str(Path(__file__).resolve().parent)
    if here not in sys.path:
        sys.path.insert(0, here)
    import pc_map
    return PC_PLAYER_BODY_LIMIT if name in pc_map.PC_MP_MAPS else PLAYER_BODY_LIMIT


def read_index(path, magic):
    d = Path(path).read_bytes()
    if d[:4] != magic:
        raise ValueError(f"{path}: bad magic")
    n = struct.unpack_from("<I", d, 4)[0]
    return {k: (o, s) for k, o, s in (struct.unpack_from("<III", d, 8 + 12 * i) for i in range(n))}, d


def tag_names(root):
    """tagindex.bin ('DCTI' | count | count x {class[4] reversed, name offset, ?}) -> {(class, name): tag index}"""
    d = (Path(root) / "tagindex.bin").read_bytes()
    n = struct.unpack_from("<I", d, 4)[0]
    out = {}
    for i in range(n):
        off = struct.unpack_from("<I", d, 12 + 12 * i)[0]
        out[(d[8 + 12 * i:12 + 12 * i][::-1].decode("latin1"), d[off:d.index(0, off)].decode("ascii"))] = i
    return out


def dcn2_header(blob):
    """(nodes, anims, parents, data offsets sorted) of a 'DCN2' graph blob, or None"""
    if len(blob) < 64 or blob[:4] != b"DCN2":
        return None
    nodes, anims = struct.unpack_from("<HH", blob, 4)
    parents = struct.unpack_from(f"<{nodes}h", blob, 64)
    table = 64 + ((nodes * 2 + 3) & ~3)
    offsets = [struct.unpack_from("<I", blob, table + 48 * i + 40)[0] for i in range(anims)] if len(blob) >= table + 48 * anims else []
    return nodes, anims, list(parents), offsets


def dcmd_shader_bitmaps(model):
    """base bitmap tag of every shader of a 'DCMD' (16 byte rows at section 4: shader tag u32, permutation u16, kind u16, bitmap u32, flags u32)"""
    shaders, = struct.unpack_from("<H", model, 12)
    start = struct.unpack_from("<9I", model, 36)[4]
    return [struct.unpack_from("<I", model, start + 16 * i + 8)[0] for i in range(shaders)]


def dcmd_env_bitmaps(model, max_level=2):
    """Cube bitmap tags (their bitmaps.pak entry is the baked reflection sphere map, env_reflect.py) of the env records a GAMEPLAY Chief draws: quality level
    at most `max_level` (the visor, 1; a seated driver is capped at 2, src/env_levels.h env_level_for; the armor needs 3, cutscenes and a corpse only).
    Header @80 env_off u32 / @84 env_count u32, 56 byte rows (tag u32 at +0, ext u32 at +52, bits 0..7 the minimum level, 0 = 1); none in an older blob."""
    if len(model) < 96:
        return []
    off, count = struct.unpack_from("<II", model, 80)
    if not count or off < 96 or off + 56 * count > len(model):
        return []
    out = []
    for i in range(count):
        tag, ext = struct.unpack_from("<I", model, off + 56 * i)[0], struct.unpack_from("<I", model, off + 56 * i + 52)[0]
        if tag != 0xFFFFFFFF and (ext & 255 or 1) <= max_level:
            out.append(tag)
    return sorted(set(out))


def lean_bytes(graph, damage):
    """What a graph of only the clips the kill table + stand seat can play would cost: the DCN2 header + the animation records of
    those clips (every record is kept so the DCDA indices stay valid) + their data, from the data offsets.  None without the data."""
    head = dcn2_header(graph)
    if not head or len(damage) < 32 or damage[:4] != b"DCDA":
        return None
    nodes, anims, _, offsets = head
    count, table_off, clips_off = struct.unpack_from("<H", damage, 6)[0], struct.unpack_from("<I", damage, 16)[0], struct.unpack_from("<I", damage, 20)[0]
    air, land = struct.unpack_from("<hh", damage, 8)
    if count != anims or table_off + 2 * DAMAGE_TABLE > len(damage) or clips_off + 16 * count > len(damage):
        return None
    used = {c for c in struct.unpack_from(f"<{DAMAGE_TABLE}h", damage, table_off) if c >= 0} | {air, land}
    used.discard(-1)
    for clip in list(used):   # follow permutation chains (next, at +4 of the 16 byte clip row)
        while 0 <= clip < count:
            nxt, = struct.unpack_from("<h", damage, clips_off + 16 * clip + 4)
            if nxt < 0 or nxt in used:
                break
            used.add(nxt)
            clip = nxt
    ends = sorted(set(offsets) | {len(graph)})
    size = sum(ends[ends.index(offsets[c]) + 1] - offsets[c] for c in used if c < len(offsets))
    return 64 + ((nodes * 2 + 3) & ~3) + 48 * anims + size


def report(name, assets=None):
    """Return the player body report of assets_build/<name>.  `problems` lists everything missing or inconsistent."""
    root = Path(assets) if assets else ROOT / "assets_build" / name
    names = tag_names(root)
    model_tag, graph_tag, bipd_tag = (names.get((cls, BODY)) for cls in ("mode", "antr", "bipd"))
    limit = limit_for(name)
    r = {"map": name, "model_tag": model_tag, "graph_tag": graph_tag, "bipd_tag": bipd_tag, "limit": limit, "problems": []}
    problems = r["problems"]
    if model_tag is None or graph_tag is None:
        problems.append(f"tagindex has no model / antr named {BODY}")
        return r
    models, mdata = read_index(root / "models.pak", b"DCMP")
    anims, adata = read_index(root / "anims.pak", b"DCAP")
    r.update(model_bytes=0, graph_bytes=0, damage_bytes=0, stance_bytes=0, map_bytes=0, texture_bytes=0, texture_tags=[],
             graph_key=GRAPH_KEY | graph_tag, damage_key=DAMAGE_KEY | graph_tag, stance_key=STANCE_KEY | graph_tag,
             map_key=model_tag, kill_clip=-1, landing_dead=-1, airborne_dead=-1, damage_row_for_player=None, dcar_graph_tag=None, unmapped_nodes=None, graph_anims=0, graph_nodes=0, model_nodes=0, lean_bytes=None)
    if model_tag not in models:
        problems.append(f"body model {model_tag} not in models.pak")
        model = None
    else:
        off, size = models[model_tag]
        model = mdata[off:off + size]
        if model[:4] != b"DCMD":
            problems.append("body model is not a DCMD")
            model = None
        else:
            r["model_bytes"], r["model_nodes"] = size, struct.unpack_from("<H", model, 4)[0]

    def row(key, what, required=True):
        if key not in anims:
            if required:
                problems.append(f"{what} key {key:#x} not in anims.pak")
            return None
        off, size = anims[key]
        return adata[off:off + size]

    graph = row(GRAPH_KEY | graph_tag, "player graph")
    head = dcn2_header(graph) if graph else None
    if graph and not head:
        problems.append("player graph is not a DCN2")
    if head:
        r.update(graph_bytes=len(graph), graph_nodes=head[0], graph_anims=head[1])
    damage = row(DAMAGE_KEY | graph_tag, "unit damage (DCDA)")
    if damage is not None:
        r["damage_bytes"] = len(damage)
        if len(damage) < 32 or damage[:4] != b"DCDA":
            problems.append("DCDA row has a bad header")
        else:
            table, clips = struct.unpack_from("<2H", damage, 4)
            air, land = struct.unpack_from("<hh", damage, 8)
            variants, _ = struct.unpack_from("<2H", damage, 12)
            table_off, _, variants_off, _ = struct.unpack_from("<4I", damage, 16)
            if table != DAMAGE_TABLE or (head and clips != head[1]):
                problems.append(f"DCDA was baked for {clips} clips / {table} table entries, the graph has {head[1] if head else '?'}")
            elif table_off + 2 * DAMAGE_TABLE <= len(damage):
                kill = struct.unpack_from("<h", damage, table_off + 2 * S_KILL_FRONT_GUT)[0]
                r["kill_clip"], r["landing_dead"], r["airborne_dead"] = kill, land, air
                if kill < 0 and land < 0:
                    problems.append("DCDA has neither an s-kill front gut clip nor a landing-dead seat clip")
                if bipd_tag is not None and variants_off + 24 * variants <= len(damage):
                    rows = [struct.unpack_from("<I", damage, variants_off + 24 * i)[0] for i in range(variants)]
                    r["damage_row_for_player"] = bipd_tag in rows
    stance = row(STANCE_KEY | graph_tag, "stance (DCWC)", required=False)
    r["stance_bytes"] = len(stance) if stance else 0
    dcar = row(model_tag, "body rig map (DCAR)")
    if dcar is not None:
        r["map_bytes"] = len(dcar)
        if dcar[:4] != b"DCAR" or len(dcar) < 12:
            problems.append("body rig map is not a DCAR")
        else:
            antr, count = struct.unpack_from("<IH", dcar, 4)
            mapping = dcar[12:12 + count]
            r["dcar_graph_tag"] = antr
            r["unmapped_nodes"] = sum(1 for m in mapping if m == 255)
            if model is not None and count != r["model_nodes"]:
                problems.append(f"rig map has {count} nodes, the body model {r['model_nodes']}")
            if head and any(m != 255 and m >= head[0] for m in mapping):
                problems.append("rig map names a node past the player graph")
            if r["unmapped_nodes"]:
                problems.append(f"{r['unmapped_nodes']} body nodes have no graph node")
            if antr != graph_tag:   # the a10 case: the rig map was made over another graph, which must have the same node tree
                other = row(GRAPH_KEY | antr, f"graph {antr} of the rig map")
                oh = dcn2_header(other) if other else None
                if oh and head and (oh[0], oh[2]) != (head[0], head[2]):
                    problems.append(f"rig map is over graph {antr}, whose node tree differs from the player graph {graph_tag}")
    if model is not None:
        bitmap_tags = sorted({t for t in dcmd_shader_bitmaps(model) if t != 0xFFFFFFFF})
        bdata = (root / "bitmaps.pak").read_bytes()
        count, = struct.unpack_from("<I", bdata, 4)
        sizes = {}
        hero512 = {}
        for i in range(count):
            tag, _, size = struct.unpack_from("<III", bdata, 8 + 32 * i)
            if bdata[8 + 32 * i + 21] == HERO512_DATA_INDEX:   # the second pak entry of the hero base map (454c026): cutscene only, not the body's resident texture
                hero512[tag] = hero512.get(tag, 0) + size
                continue
            if CC_COPY_DATA_INDEX <= bdata[8 + 32 * i + 21] < CC_COPY_DATA_INDEX + 0x30:   # a change colour copy row of the base map (src/level.c, convert_bitmaps.py CC_COPY_ROWS): uploaded lazily per bot / recruit colour, not the body's resident texture
                continue
            sizes[tag] = sizes.get(tag, 0) + size
        for t in bitmap_tags:
            if t not in sizes:
                problems.append(f"body base bitmap {t} not in bitmaps.pak")
        r["hero512_bytes"] = sum(hero512.get(t, 0) for t in bitmap_tags)   # the body's cutscene-only 512 px VQ base map (Cortana's is another tag), RAM while a cutscene loads and VRAM while near; not in texture_bytes
        r["texture_tags"] = bitmap_tags
        r["texture_bytes"] = sum(sizes.get(t, 0) for t in bitmap_tags)   # VRAM, shared by all four shaders
        r["env_tags"] = [t for t in dcmd_env_bitmaps(model) if t in sizes]
        r["env_texture_bytes"] = sum(sizes[t] for t in r["env_tags"])     # the visor's reflection sphere map (128 px with mips: 43,696 B after the upgrade; lazily uploaded)
    if graph and damage:
        r["lean_bytes"] = lean_bytes(graph, damage)
    r["ram_bytes"] = r["model_bytes"] + r["graph_bytes"] + r["damage_bytes"] + r["stance_bytes"] + r["map_bytes"]
    return r


def check(name, assets=None):
    """Raise ValueError (clear message) when a piece of the body is missing or the per-map body budget is exceeded."""
    r = report(name, assets)
    if r["problems"]:
        raise ValueError(f"{name}: the player body is incomplete: " + "; ".join(r["problems"]))
    limit = r["limit"]
    if r["ram_bytes"] > limit:
        raise ValueError(f"{name}: the player body takes {r['ram_bytes']} B (mesh {r['model_bytes']}, graph {r['graph_bytes']}, "
                         f"rows {r['damage_bytes'] + r['stance_bytes'] + r['map_bytes']}), over the {limit} B limit: "
                         f"use the camera-only dead camera (tools/assets/player_body.py)")
    return r


def line(r):
    """One budget line, like the fp rigs line of build_map.py"""
    lean = f", lean death graph {r['lean_bytes'] / 1024:.0f} KB" if r.get("lean_bytes") else ""
    env = f" (+{r['env_texture_bytes']} B reflection sphere map)" if r.get("env_texture_bytes") else ""
    return (f"player body: model {r['model_tag']} graph {r['graph_tag']} (rig map over {r['dcar_graph_tag']}), "
            f"{r['ram_bytes'] / 1024:.0f} KB RAM (mesh {r['model_bytes']}, graph {r['graph_bytes']}, damage {r['damage_bytes']}, "
            f"stance {r['stance_bytes']}, map {r['map_bytes']}) of {r['limit'] // 1024} KB, {r['texture_bytes']} B VRAM{env}, +1 graph slot{lean}")


def main(argv):
    names = argv or [p.name for p in sorted((ROOT / "assets_build").iterdir()) if (p / "anims.pak").exists() and (p / "models.pak").exists()]
    for n in names:
        r = report(n)
        print(f"{n}: " + (line(r) if "ram_bytes" in r else "no body") + (f"  PROBLEMS {r['problems']}" if r["problems"] else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
