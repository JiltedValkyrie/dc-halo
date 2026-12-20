#!/usr/bin/env python3
"""Halo 2 multiplayer structure BSP -> Dreamcast render chunks ('DCBS'), OUTPOST WAR GAMES (docs/plans/OUTPOST_MISSIONS.md section 5, H2b P2).

  python tools/assets/convert_h2bsp.py lockout.map --out <dir> [--bsp 0] [--obj]

Halo: DCE DEPARTURE, no OpenCE counterpart (OpenCE has no Halo 2): the reader is tools/assets/h2bsp.py (layouts and confidence in the Halo 2 decomp
clone, branch dce-notes, docs/dce_notes/h2_mp_bsp.md). The output is the SAME file set convert_bsp.py writes for a Halo CE BSP, through that
module's own back end (strips, cells, cones, owners, pack_dcbs), so the runtime reads it as it reads any level:
  <dir>/<short>.dcb  DCBS v6 geometry; <short>.dco chunk owners; <short>.dcn chunk cones; <short>.h2b.json the per-material H2 shader names
P2: geometry. P3a: each H2 shader's base map by template role (h2_shader_roles.py), encoded as <short>.h2bm (DCBM, synthetic tag ids), kind and two_sided from the role; shader tag still none. P3b: vertex colour = the lightmap page sampled at the 0x1F uv x LM_GAIN (per-vertex lit instances: their geometry bucket's vertex colours). P4 .dcc collision is later.

What this decides (and how sure):
  * Each cluster's own geometry stays in its cluster (CONFIRMED layout). Each placed instance goes to the cluster that most of its sampled vertices
    (pushed 0.1 wu along the stored normal) fall in, by the collision leaf -> surface range -> cluster map (CONFIRMED chain, decomp 0x1e1500/0x14a280);
    solid samples vote nothing; an instance with no vote goes to the cluster whose box is nearest. The home cluster is the only owner bit (H2's PVS,
    sbsp +0x54, is not decoded, so no .dcv: the runtime then draws by portals/frustum).
  * World = position + scale * (x forward + y left + up) (CONFIRMED, retail 0x10cf80).
  * Part type 4 (transparent) is material kind 1 (alpha); everything else kind 0 (LIKELY: Assembly part types).
  * Winding: H2 triangles are counter-clockwise about the stored normal on 99.94 to 100 % (CONFIRMED); orient() still runs on the stored normals.
  * Cells: H2 clusters have no subclusters, so split_large_cells cuts each (cluster, material) at the median on its longest axis (32 wu) and
    normal_buckets splits by facing, as the CE back end does: Dreamcast culling granularity only, every triangle stays.
"""
import argparse
import json
import math
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h2bsp  # noqa: E402
import h2_shader_roles as roles  # noqa: E402
import convert_bitmaps as cbm  # noqa: E402
import convert_bsp as cb  # noqa: E402
import convert_collision as cc  # noqa: E402
import collision_features as cf  # noqa: E402
import h2_collision as h2c  # noqa: E402
import h2_objects as h2o  # noqa: E402
import h2_level_cut as h2lc  # noqa: E402
import h2_props  # noqa: E402

NONE = 0xFFFFFFFF
BS = chr(92)
TAG_BASE = 50000     # synthetic bitmaps.pak tag ids of the Halo 2 textures (find_entry matches the u32; detail layers keep 16 bits, so under 65536); P5 checks the host's tag count
# One block of 1000 ids per arena: all of them live in the same host's tag space (level.c find_entry; stage_h2_arena.check_pak_clash), the objects variant uses at most 56
TAG_BASES = {"lockout": 50000, "zanzibar": 51000, "midship": 52000, "cyclotron": 53000, "ascension": 54000, "burial_mounds": 55000, "colossus": 56000, "foundation": 57000,
             # the Map Pack maps (#589): 500 ids each (the largest, Turf's objects variant, uses under 100), up to 62499
             "dune": 58000, "warlock": 58500, "deltatap": 59000, "gemini": 59500, "elongation": 60000, "containment": 60500, "triplicate": 61000, "turf": 61500, "backwash": 62000,
             "coagulation": 62500, "headlong": 63000, "waterworks": 63500, "h2_beavercreek": 64000}   # #594: 500 ids each, up to 64499
SHORT_NAMES = {"turf_bsp0": "turf", "beavercreek": "h2_beavercreek"}   # a BSP whose name is not its map's: its files are named after the map, as every build step names the arena
CONVERT_VERSION = 8   # in <short>.h2b.json; h2_maps.convert redoes an arena on a change
LM_GAIN = 1.6   # lightmap -> vertex colour gain, convert_bsp.py's (a Halo 2 value waits for a boot; --lm-gain)
TEXTURE_LIMIT = cbm.LIMIT["default"]   # the campaign's texture side cap
# #101 (Halo: DCE DEPARTURE, look only; Gouache yes, Lead cost call 2026-11-07): the base maps with the most world area get 256 px, within each arena's VRAM
# (end-of-load free minus the 448 KB reserve and 100 KB margin: Ivory Tower 290 KB, Midship 348 KB, Lockout none; Zanzibar 458 KB, used below). +16,384 B each, VQ 565 kept.
HIRES_LIMIT = 256
H2_HIRES = {
    # Zanzibar (#101, 2026-11-08, VRAM LEDGER in the b8 log: end of load 1,006 KB free, 548 KB floor): the 16 base maps with the most world area (78 % of it); the beach_deep base is
    # only 64 x 128 at the source so it stays 128 (0 KB). 15 grow by +16,384 B each = +240 KB.
    "zanzibar": {"zanzibar_ground_beach_deep", "zanzibar_cliff", "concrete_stained_a_dif", "waves_shorline", "massive_concrete", "zanzibar_ground_beach", "zanzibar_seawall", "zanzibar_ground_dirt", "metal_roof",
                 "painted_interior_concrete", "basic_concrete_painted", "palm_frond_a_dif", "floor_base", "ring_metal", "zanzibar_ground_concrete", "treefol"},
    "cyclotron": {"dark_metal", "nm_building_slopedface", "park_glass_opaque_dif", "concrete_block_dif", "interior_plaster", "nm_metal_grey_panels", "park_concrete", "window_high_rise", "palm_frond_a_dif", "blue_concrete_painted", "concrete_finished", "matte_grey", "coffered_ceiling", "cyclotron_column_color", "window_roof", "park_concrete_edge", "wood_floor", "cyclotron_ground"},
    "midship": {"midship_glass", "midship_cov_dark_blue", "cov_rib", "midship_cov_dark_purple", "midship_cov_grey", "midship_strip_a_grey_lit_dif", "midship_panel_f_purple_dif", "midship_panel_f_blue_dif", "midship_strip_a_purple", "midship_strip_a_grey_dif", "midship_panel_f_grey_dif", "grav_bridge_mask", "midship_panel_f_darkpurple_dif", "midship_rubber_trim_a_dif", "cov_machine_a_dif", "scallop_dif", "midship_cov_gold", "midship_cov_purple", "rounded_caripace", "midship_strip_a_gold", "midship_strip_a_blue_dif"},
}
# Terrain bases that get their Halo 2 detail map back, drawn near only (C = 2*C*D; the runtime's
# DETAIL DISTANCE sets how far). The detail map and its scale come from the shader (detail_of).
H2_DETAIL = {
    "zanzibar": {
        "zanzibar_ground_beach_deep",
        "zanzibar_cliff",
        "concrete_stained_a_dif",
        "massive_concrete",
        "zanzibar_ground_beach",
        "zanzibar_ground_dirt",
        "floor_base",
        "zanzibar_ground_concrete",
    },
    "lockout": {
        "cliff_rock_snow",
        "center_pad_exterior",
        "right_tower_exterior",
        "catwalks",
        "main_cell_exterior",
    },
}
# Arenas whose world draws in one pass: no detail layer and no bump shade layer on any surface
# (a second pass over the same triangles z-fights). The base keeps its baked relief and the
# vertex colours keep the baked light; near surfaces lose the detail map's fine grain.
ONE_PASS_ARENAS = {"zanzibar", "lockout"}
INSTANCE_SAMPLES = 24
LIT_STATS = {"page": 0, "bucket": 0, "fallback": 0}   # instances lit from a lightmap page / from their geometry bucket's vertex colours / from their home cluster's mean
FALLBACK = []   # instances no sampled vertex of which fell in a leaf (nearest box used)
INSTANCE_PUSH = 0.1   # wu along the normal before the leaf lookup (a vertex on a surface is in solid or on either side)


def vertex_normals(pos, tris, normals):
    """The stored normals, or area-weighted face normals when the section has no 0x1B buffer."""
    if normals is not None:
        return np.asarray(normals, np.float64)
    n = np.zeros_like(pos)
    f = np.cross(pos[tris[:, 1]] - pos[tris[:, 0]], pos[tris[:, 2]] - pos[tris[:, 0]])
    for k in range(3):
        np.add.at(n, tris[:, k], f)
    ln = np.linalg.norm(n, axis=1, keepdims=True)
    return n / np.maximum(ln, 1e-12)


def nearest_cluster(b, pts):
    """The cluster whose vertex box is nearest the points' centre (an instance wholly in solid)."""
    c = pts.mean(0)
    best, bd = 0, 1e30
    for ci, cl in enumerate(b.clusters):
        if cl["positions"] is None:
            continue
        lo, hi = cl["positions"].min(0), cl["positions"].max(0)
        d = float(np.linalg.norm(np.maximum(0.0, np.maximum(lo - c, c - hi))))
        if d < bd:
            best, bd = ci, d
    return best


def home_cluster(b, pos, nrm):
    """(cluster, voted): the majority cluster of INSTANCE_SAMPLES vertices pushed along their normals (solid votes nothing), else the nearest box."""
    sel = np.linspace(0, len(pos) - 1, min(INSTANCE_SAMPLES, len(pos))).astype(int)
    votes = {}
    for i in sel:
        k = h2bsp.point_cluster(b, pos[i] + INSTANCE_PUSH * nrm[i])
        if k >= 0:
            votes[k] = votes.get(k, 0) + 1
    return (max(votes, key=votes.get), True) if votes else (nearest_cluster(b, pos[sel]), False)


EPS_DIV = 1e-12     # keeps a division or normalisation finite
EPS_AREA = 1e-9     # least triangle area and light length
EPS_TEXEL = 1e-6    # least length of a filtered normal or mean shade
SRC_HOME = 0        # sources() row slot: home cluster
SRC_POS = 2         # sources() row slot: positions
SRC_LIGHT = 8       # sources() row slot: light rgb 0..1 per vertex
SRC_POINT = 9       # sources() row slot: the lightmap texel under each vertex

# Barycentric points of the part of a triangle nearest its first corner.
CORNER_SAMPLES = np.array([
    [1.0, 0.0, 0.0],
    [0.8, 0.1, 0.1],
    [0.6, 0.3, 0.1],
    [0.6, 0.1, 0.3],
    [0.45, 0.275, 0.275],
])


def unit_rows(v):
    """Each row scaled to length 1 (a zero row stays zero)."""
    return v / np.maximum(np.linalg.norm(v, axis=1, keepdims=True), EPS_DIV)


def triangle_areas(pos, tris):
    """Area of each triangle."""
    e1 = pos[tris[:, 1]] - pos[tris[:, 0]]
    e2 = pos[tris[:, 2]] - pos[tris[:, 0]]
    return 0.5 * np.linalg.norm(np.cross(e1, e2), axis=1)


def lightmap_light(lm, page, palette, lmuv, tris, pos):
    """(area light, point light) per vertex. Area light: the lightmap averaged over the corner
    of each of the vertex's triangles, weighted by triangle area, so a vertex on a seam or a
    shadow edge no longer takes one texel's light. Point light: the texel under the vertex."""
    point = lm.sample(page, palette, lmuv)
    if not len(tris):
        return point, point
    area = triangle_areas(pos, tris) + EPS_AREA
    total = np.zeros((len(lmuv), 3))
    weight = np.zeros(len(lmuv))
    for k in range(3):
        corner = [(k + j) % 3 for j in range(3)]
        uvs = np.einsum("sj,tjc->tsc", CORNER_SAMPLES, lmuv[tris[:, corner]])
        rgb = lm.sample(page, palette, uvs.reshape(-1, 2))
        rgb = rgb.reshape(len(tris), len(CORNER_SAMPLES), 3).mean(1)
        np.add.at(total, tris[:, k], rgb * area[:, None])
        np.add.at(weight, tris[:, k], area)
    lit = total / np.maximum(weight, EPS_DIV)[:, None]
    return np.where(weight[:, None] > 0, lit, point), point


def sources(b, objects=()):
    """[(home cluster, label, pos, uv, normals, tris, material per tri, part type per tri,
    light rgb 0..1 per vertex, point light)] for every cluster and placed instance.
    Point light: the texel under each vertex (the weld's test); the light where there is no page.
    Light: the lightmap page around the vertex's 0x1F uv (clusters and per-pixel instances,
    lightmap_light); a per-vertex lit instance (policy 1, page -1) takes its
    geometry bucket's 3 byte vertex colours (h2bsp.Lightmap.instance_rgb: sizes CONFIRMED, order and meaning LIKELY); with no bucket the mean light of its
    home cluster; no lightmap at all: mid grey. `objects` (object_sources): placed scenery, machines and crates, lit as their home cluster is."""
    out = []
    lm = b.light
    means = {}
    for ci, c in enumerate(b.clusters):
        if c["positions"] is None or not len(c["tris"]):
            continue
        pt = np.array([p["type"] for p in c["parts"]], np.int64)[c["tri_part"]]
        mt = np.array([p["material"] for p in c["parts"]], np.int64)[c["tri_part"]]
        lit = point = None
        if lm is not None and ci < len(lm.cluster) and lm.cluster[ci][0] >= 0 and c["lmuv"] is not None:
            page, palette = int(lm.cluster[ci][0]), int(lm.cluster[ci][1])
            lit, point = lightmap_light(lm, page, palette, c["lmuv"], c["tris"], c["positions"])
            means[ci] = lit.mean(0)
        nrm = vertex_normals(c["positions"], c["tris"], c["normals"])
        out.append([ci, c["label"], c["positions"], c["uv"], nrm, c["tris"], mt, pt, lit, point])
    for k, inst in enumerate(b.instances):
        d = b.defs[inst["definition"]]
        if d["positions"] is None or not len(d["tris"]):
            continue
        R, s, P = inst["R"], inst["scale"], inst["position"]
        wp = P + s * (d["positions"] @ R)
        wn = vertex_normals(d["positions"], d["tris"], d["normals"]) @ R
        wn /= np.maximum(np.linalg.norm(wn, axis=1, keepdims=True), 1e-12)
        pt = np.array([p["type"] for p in d["parts"]], np.int64)[d["tri_part"]]
        mt = np.array([p["material"] for p in d["parts"]], np.int64)[d["tri_part"]]
        home, voted = home_cluster(b, wp, wn)
        lit = point = None
        if lm is not None and k < len(lm.instance) and lm.instance[k][0] >= 0 and d["lmuv"] is not None:
            page, palette = int(lm.instance[k][0]), int(lm.instance[k][1])
            lit, point = lightmap_light(lm, page, palette, d["lmuv"], d["tris"], d["positions"])
            LIT_STATS["page"] += 1
        elif lm is not None and (lit := lm.instance_rgb(k)) is not None:   # per-vertex lit: the geometry bucket's RGB buffer
            LIT_STATS["bucket"] += 1
        else:
            LIT_STATS["fallback"] += 1
        label = f"instance {k} of {d['label']}"
        out.append([home, label, wp, d["uv"], wn, d["tris"], mt, pt, lit, point])
        if not voted:
            FALLBACK.append(k)
    for ob in objects:
        mesh = [ob["pos"], ob["uv"], ob["nrm"], ob["tris"], ob["mt"], ob["pt"]]
        lights = [None, None]   # SRC_LIGHT, SRC_POINT: filled below
        out.append([ob["home"], ob["label"]] + mesh + lights)
    flat = np.mean(list(means.values()), 0) if means else np.full(3, 0.5)
    for src in out:   # no page: the home cluster's mean light
        if src[SRC_LIGHT] is None:
            home_light = means.get(src[SRC_HOME], flat)
            src[SRC_LIGHT] = np.tile(home_light, (len(src[SRC_POS]), 1))
        if src[SRC_POINT] is None:
            src[SRC_POINT] = src[SRC_LIGHT]
    return out


def object_sources(b, mp, shaders):
    """The scenario's placed scenery, machines and crates (h2_objects.py) as dicts for sources(): each model's static mesh posed at its placement, its triangles' materials
    as indices into `shaders` (b.shaders, then the model shaders this appends), the home cluster the way an instance finds it. Objects whose model fails to read are skipped and
    named in REPORT_OBJECTS."""
    out, cache, index = [], {}, {s: i for i, s in reversed(list(enumerate(shaders)))}
    for pl in h2o.placements(mp):
        name = h2o.model_name(mp, pl["tag"])
        if not name:
            REPORT_OBJECTS["no_model"].append(pl["tag"])
            continue
        if name.startswith("objects" + chr(92) + "weapons" + chr(92)):   # a weapon lying or displayed as scenery: the port's weapons are Halo CE's, a Halo 2 gun model is no prop here
            REPORT_OBJECTS["skipped_weapons"] += 1
            continue
        if name not in cache:
            try:
                cache[name] = h2o.model_mesh(mp, name)
                if PROP_CUT and len(cache[name]["tris"]):   # h2_level_cut.cut_prop: each prop model cut once, before it is placed
                    cache[name], rep = h2lc.cut_prop(cache[name])
                    REPORT_OBJECTS["prop_cut"][name.split(chr(92))[-1]] = rep
            except h2o.h2map.H2Error as exc:
                cache[name] = None
                REPORT_OBJECTS["unreadable"].append(f"{name.split(chr(92))[-1]}: {exc}")
        m = cache[name]
        if m is None or not len(m["tris"]):
            continue
        wp = pl["position"] + pl["scale"] * (m["positions"] @ pl["R"])
        nrm = vertex_normals(m["positions"], m["tris"], m["normals"]) @ pl["R"]
        nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-12)
        mt = []
        for s in m["shaders"]:
            if s not in index:
                index[s] = len(shaders)
                shaders.append(s)
            mt.append(index[s])
        home, _voted = home_cluster(b, wp, nrm)
        out.append(dict(home=home, label=f"{pl['kind']} {pl['index']} {name.split(chr(92))[-1]}", pos=wp, uv=m["uv"], nrm=nrm, tris=m["tris"], mt=np.array(mt, np.int64),
                        pt=np.zeros(len(mt), np.int64)))
        REPORT_OBJECTS["placed"][pl["kind"]] = REPORT_OBJECTS["placed"].get(pl["kind"], 0) + 1
        REPORT_OBJECTS["triangles"] += len(m["tris"])
    return out


REPORT_OBJECTS = dict(placed={}, triangles=0, no_model=[], unreadable=[], skipped_weapons=0, prop_cut={})
PROP_CUT = True   # h2_level_cut.cut_prop on the objects variant's props (decided 2026-12-10)
PROPS_SEPARATE = True   # the objects variant's props as placed objects (h2_props.py, decided 2026-12-10); False: merged into the level mesh (object_sources) as before
PROPS_BUILT = {}        # convert(): archive ('DCMP' of the prop models), pl ('DCPL' rows), report


def octahedral(cn):
    denom = np.maximum(np.abs(cn).sum(axis=1), 1e-12)
    octn = cn[:, :2] / denom[:, None]
    below = cn[:, 2] < 0.0
    if below.any():
        xy = octn[below].copy()
        sign = np.where(xy >= 0.0, 1.0, -1.0)
        octn[below] = (1.0 - np.abs(xy[:, ::-1])) * sign
    return octn


def kind_of(part_type):
    return 1 if part_type == 4 else 0   # 1 alpha, 0 opaque (convert_bsp.py material kinds)


def player_starts(mp):
    """[(x, y, z, yaw)] of the scenario's player starts (scnr +0x100, 0x34 each)."""
    so = mp.off(next(t for t in mp.tags if t[0] == "scnr")[2])
    n, o = mp.block(so, 0x100)
    return [struct.unpack_from("<4f", mp.m, o + 0x34 * i) for i in range(n)]


def start_of(mp, lo, hi):
    """(x, y, z, yaw): the scenario's first player start (scnr +0x100, 0x34: point3 +0, facing +0x0C radians: LIKELY) raised 0.6 wu, as convert_bsp."""
    so = mp.off(next(t for t in mp.tags if t[0] == "scnr")[2])
    n, o = mp.block(so, 0x100)
    for i in range(n):
        x, y, z, yaw = struct.unpack_from("<4f", mp.m, o + 0x34 * i)
        if all(lo[a] - 0.5 <= v <= hi[a] + 0.5 for a, v in enumerate((x, y, z))):
            return (x, y, z + 0.6, yaw)
    c = (lo + hi) / 2
    return (float(c[0]), float(c[1]), float(c[2]), 0.0)


def bump_cutout(mp, name, size):
    """#163: the alpha of an alpha-test base whose own alpha is solid: 0 where the shader's P8 bump is index 255 (outside the leaf), else 255;
    an 'L' image of `size`, or None when the bump is not a readable P8 bump."""
    try:
        idx = mp.p8_bump_indices(name)
    except h2o.h2map.H2Error:
        return None
    from PIL import Image
    m = Image.fromarray(np.where(idx == h2o.h2map.P8_CUT, 0, 255).astype(np.uint8), "L")
    return m if m.size == size else m.resize(size, Image.NEAREST)


LIT_MIN = 0.3              # shorter mean corner light direction: the triangle is unlit
RELIEF_MIN_HEIGHT = 0.35   # the relief light stays at least this high above the surface
RELIEF_MAX = 2.0           # relief shade is clipped to 0..RELIEF_MAX, then scaled to mean 1
RELIEF_MIN_TILE = 16       # texels per bump repeat at the encoded side; finer bumps stay out
REPEAT_TOL = 1e-3          # a repeat or shift this close to a whole number is whole
RELIEF_BAKED = set()       # bases that took their relief, for the report
RELIEF_SHARED = set()      # bases left plain because their shaders draw different bumps


def texture_frames(pos, uv, tris):
    """Per triangle: unit texture u and v directions, unit normal, area."""
    e1 = pos[tris[:, 1]] - pos[tris[:, 0]]
    e2 = pos[tris[:, 2]] - pos[tris[:, 0]]
    d1 = uv[tris[:, 1]] - uv[tris[:, 0]]
    d2 = uv[tris[:, 2]] - uv[tris[:, 0]]
    det = d1[:, 0] * d2[:, 1] - d2[:, 0] * d1[:, 1]
    det = np.where(np.abs(det) < EPS_DIV, EPS_DIV, det)[:, None]
    tu = unit_rows((e1 * d2[:, 1:2] - e2 * d1[:, 1:2]) / det)
    tv = unit_rows((e2 * d1[:, 0:1] - e1 * d2[:, 0:1]) / det)
    n = np.cross(e1, e2)
    area = 0.5 * np.linalg.norm(n, axis=1)
    return tu, tv, unit_rows(n), area


def add_light_dirs(out, g):
    """Adds one section's lit triangles to light_dirs' sums."""
    tris = g["tris"]
    tu, tv, n, area = texture_frames(g["positions"], g["uv"], tris)
    light = g["incident"][tris].mean(1)
    lit = (np.linalg.norm(light, axis=1) > LIT_MIN) & (area > 0)
    local = np.stack([(light * axis).sum(1) for axis in (tu, tv, n)], -1)
    local *= area[:, None]
    mats = np.array([p["material"] for p in g["parts"]], np.int64)[g["tri_part"]]
    for m in np.unique(mats[lit]):
        sel = lit & (mats == m)
        v, a = out.get(int(m), (np.zeros(3), 0.0))
        out[int(m)] = (v + local[sel].sum(0), a + float(area[sel].sum()))


def light_dirs(b):
    """h2 material -> (area-weighted sum of its Halo 2 light direction in texture space
    (u, v, normal), lit area), from the 0x30 buffers of the clusters and instance definitions."""
    out = {}
    for g in list(b.clusters) + list(b.defs):
        if g["positions"] is None or g["uv"] is None or g.get("incident") is None:
            continue
        if len(g["tris"]):
            add_light_dirs(out, g)
    return out


def whole_repeat(x):
    """True when x is a whole number of repeats, 1 or more."""
    return x >= 1.0 - REPEAT_TOL and abs(x - round(x)) <= REPEAT_TOL


def relief_key(mp, shader):
    """(base, (bump, repeats)) of a shader; (base, None) when it draws its base without a
    usable bump; None when it has no base."""
    r = roles.role(mp, shader)
    if not r["base"]:
        return None
    bm = None
    if r["kind"] in (cbm_opaque(), roles.TEST):
        bm = roles.bump_map(mp, shader)
    if bm is None or bm[0] >= len(r["bitmaps"]):
        return r["base"], None
    if 0.0 in r["base_uv"][:2]:
        return r["base"], None
    reps = [bm[1][k] / r["base_uv"][k] for k in (0, 1)]
    if not all(whole_repeat(x) for x in reps):
        return r["base"], None
    shift = [bm[1][2 + k] - reps[k] * r["base_uv"][2 + k] for k in (0, 1)]
    if not all(abs(x - round(x)) <= REPEAT_TOL for x in shift):   # bump off the base's grid
        return r["base"], None
    return r["base"], (r["bitmaps"][bm[0]], tuple(int(round(x)) for x in reps))


def reliefs(mp, shaders, light):
    """base bitmap -> (bump, light direction, repeats) for texture_entry. The relief goes into
    the base texture every shader of that base draws, so a base takes it only when all its
    shaders draw the same bump at the same repeats. A shader with no lit triangle adds the
    arena's mean light direction."""
    total = sum((v for v, _a in light.values()), np.zeros(3))
    if not np.linalg.norm(total):
        return {}
    mean = total / np.linalg.norm(total)
    keys, sums = {}, {}
    for i, sh in enumerate(shaders):
        found = relief_key(mp, sh) if sh else None
        if found is None:
            continue
        base, key = found
        keys.setdefault(base, set()).add(key)
        v = light[i][0] if i in light else mean
        sums[base] = sums.get(base, np.zeros(3)) + v
    out = {}
    for base, ks in keys.items():
        if len(ks) > 1:
            RELIEF_SHARED.add(base.split(BS)[-1])
            continue
        key = next(iter(ks))
        if key is not None and np.linalg.norm(sums[base]) > 0:
            out[base] = (key[0], sums[base], key[1])
    return out


def box_resize(plane, size):
    """A float plane box-filtered to size."""
    from PIL import Image
    img = Image.fromarray(plane.astype(np.float32), "F")
    return np.asarray(img.resize(size, Image.BOX))


def bump_normals(mp, bump, tiles, size):
    """(unit normals, visible share) of the bump map repeated tiles (u, v) times and
    box-filtered to size, or None. A cut-out texel counts as flat and not visible."""
    try:
        idx = mp.p8_bump_indices(bump, 0)
    except h2o.h2map.H2Error:
        return None
    cut = idx == h2o.h2map.P8_CUT
    nb = h2o.h2map.p8_bump_normals(idx).astype(np.float32)
    nb[cut] = (0.0, 0.0, 1.0)
    one = (max(1, size[0] // tiles[0]), max(1, size[1] // tiles[1]))   # one repeat, filtered first
    planes = [box_resize(nb[..., k], one) for k in range(3)] + [box_resize(~cut, one)]
    planes = [np.tile(pl, (tiles[1], tiles[0])) for pl in planes]
    planes = [box_resize(pl, size) if pl.shape[::-1] != tuple(size) else pl for pl in planes]
    normals = np.stack(planes[:3], -1)
    normals /= np.maximum(np.linalg.norm(normals, axis=-1, keepdims=True), EPS_TEXEL)
    return normals, planes[3]


def relief_light(light):
    """The unit light direction, raised to at least RELIEF_MIN_HEIGHT above the surface."""
    d = np.asarray(light, np.float64)
    d = d / max(float(np.linalg.norm(d)), EPS_AREA)
    if d[2] < RELIEF_MIN_HEIGHT:
        d = np.array([d[0], d[1], RELIEF_MIN_HEIGHT])
        d /= np.linalg.norm(d)
    return d


def relief_shade(normals, seen, light):
    """Per-texel shade of the bump under the light: a flat texel is 1, the mean over the
    visible texels (seen: visible share) is 1."""
    d = relief_light(light)
    shade = np.clip((normals @ d) / d[2], 0.0, RELIEF_MAX)
    mean = float((shade * seen).sum()) / max(float(seen.sum()), EPS_TEXEL)
    return shade / max(mean, EPS_TEXEL)


def apply_relief(img, mp, relief, side):
    """img with its colour times the relief shade; img itself when the bump is too fine for
    side or does not decode."""
    bump, light, tiles = relief
    if side // max(tiles) < RELIEF_MIN_TILE:
        return img
    bumped = bump_normals(mp, bump, tiles, img.size)
    if bumped is None:
        return img
    from PIL import Image
    px = np.asarray(img).astype(np.float32)
    shade = relief_shade(bumped[0], bumped[1], light)
    px[..., :3] = np.clip(px[..., :3] * shade[..., None] + 0.5, 0, 255)
    return Image.fromarray(px.astype(np.uint8), "RGBA")


# The bump shade layer: a detail base's Halo 2 bump map, lit once by its light direction and
# drawn as the material's second detail layer (C = 2*C*D) at the bump's own repeat.
SHADE_SIDE = {"zanzibar": 128, "lockout": 128}   # largest shade side per arena; 0 builds none
# The bases that get a shade, per arena: ground and pier only; walls keep the detail map
SHADE_BASES = {
    "zanzibar": ("zanzibar_ground_beach", "zanzibar_ground_beach_deep",
                 "zanzibar_ground_dirt", "concrete_stained_a_dif"),
}
SHADE_NEUTRAL = 127.5   # texel value of shade 1: 2 x 127.5 / 255 leaves the colour as it is
SHADE_LOBES = 3         # Lanczos lobes of the wrap-around resize
SHADE_BUILT = {}        # base tag name -> (side, "full" or "residual"), for the report


def wrap_axis(a, n_out, axis):
    """a resized to n_out samples along axis by a Lanczos filter that wraps past the edge, so a
    repeating texture has no seam. A whole downsample ratio is a plain box (also wrap-safe)."""
    a = np.moveaxis(np.asarray(a, np.float64), axis, 0)
    n = a.shape[0]
    if n == n_out:
        return np.moveaxis(a, 0, axis)
    if n % n_out == 0:
        out = a.reshape((n_out, n // n_out) + a.shape[1:]).mean(1)
        return np.moveaxis(out, 0, axis)
    scale = n / n_out
    width = max(scale, 1.0)
    reach = int(np.ceil(SHADE_LOBES * width))
    centre = (np.arange(n_out) + 0.5) * scale - 0.5
    taps = np.floor(centre).astype(np.int64)[:, None] + np.arange(-reach, reach + 1)[None, :]
    x = (taps - centre[:, None]) / width
    w = np.sinc(x) * np.sinc(x / SHADE_LOBES) * (np.abs(x) < SHADE_LOBES)
    w /= w.sum(1, keepdims=True)
    out = np.einsum("ot,ot...->o...", w, a[taps % n])
    return np.moveaxis(out, 0, axis)


def wrap_resize(plane, size):
    """A float plane (h x w [x c]) resized to size (w, h) with wrap_axis on both axes."""
    return wrap_axis(wrap_axis(plane, size[1], 0), size[0], 1)


def box_mips(plane):
    """A square float plane and its 2:1 box mips down to 1 x 1, largest first."""
    levels = [plane]
    while levels[-1].shape[0] > 1:
        p = levels[-1]
        levels.append((p[0::2, 0::2] + p[1::2, 0::2] + p[0::2, 1::2] + p[1::2, 1::2]) / 4.0)
    return levels


SEAM_LINE = 2.0     # a wrap step over this many median steps is a drawn joint line: kept
SEAM_SMOOTH = 4     # texels each side the wrap step is averaged over along the edge
SEAM_REACH = 16     # the step is taken out over 1 / SEAM_REACH of the side each side of the edge
SEAM_BAND = 4       # a crease is looked for within 1 / SEAM_BAND of the side of the edge
SEAM_CREASE = 1.5   # band line means this many times the inside's spread are a crease
SEAM_BROAD = 2      # texels each side a line mean is averaged over: narrow grooves stay


def heal_axis(plane, axis):
    """plane with no border across axis: the smooth part of the wrap step is faded out over a
    few texels each side of the edge, then a broad crease beside the edge is evened out. An axis
    with drawn joint lines is kept."""
    a = np.moveaxis(np.asarray(plane, np.float64), axis, 1).copy()
    n = a.shape[1]
    jump = a[:, 0] - a[:, -1]
    median_step = float(np.median(np.abs(np.diff(a, axis=1)).mean(0)))
    if np.abs(jump).mean() > SEAM_LINE * median_step:
        return plane
    near = range(-SEAM_SMOOTH, SEAM_SMOOTH + 1)
    smooth = sum(np.roll(jump, k) for k in near) / len(near)
    reach = max(1, n // SEAM_REACH)
    x = np.arange(n) + 0.5
    fade = np.maximum(0.0, 1.0 - x / reach) - np.maximum(0.0, 1.0 - (n - x) / reach)
    a -= 0.5 * smooth[:, None] * fade[None, :]
    return np.moveaxis(even_crease(a), 1, axis)


def edge_band(n):
    """Per line across the edge: 1 at the wrap, falling to 0 at 1 / SEAM_BAND of the side."""
    band = max(1, n // SEAM_BAND)
    x = np.arange(n) + 0.5
    return np.clip(1.0 - np.minimum(x, n - x) / band, 0.0, 1.0)


def even_crease(a):
    """a (lines along axis 1) with a broad dark or light band beside the wrap evened out. Left
    as it is when the band's line means spread no more than the inside's."""
    weight = edge_band(a.shape[1])
    dev = a.mean(0) - a.mean()
    band_rms = np.sqrt((dev[weight > 0] ** 2).mean())
    inside_rms = np.sqrt((dev[weight == 0] ** 2).mean())
    if band_rms <= SEAM_CREASE * inside_rms:
        return a
    near = range(-SEAM_BROAD, SEAM_BROAD + 1)
    broad = sum(np.roll(dev, k) for k in near) / len(near)
    out = a - (broad * weight)[None, :]
    return out + (a.mean() - out.mean())


def heal_seams(plane):
    """heal_axis across both axes."""
    return heal_axis(heal_axis(plane, 1), 0)


def pow2_floor(n):
    """The largest power of two not above n (n >= 1)."""
    return 1 << (int(n).bit_length() - 1)


def shade_specs(mp, shaders, light, bases):
    """base bitmap -> (bump, (su, sv) of the bump over the base, shift (u, v) in repeats, light
    in the bump's texture space) for the bases named in bases. A base whose shaders draw
    different bumps, or none, is left out. A shader with no lit triangle adds the mean light."""
    total = sum((v for v, _a in light.values()), np.zeros(3))
    if not np.linalg.norm(total):
        return {}
    mean = total / np.linalg.norm(total)
    keys, sums = {}, {}
    for i, sh in enumerate(shaders):
        if not sh:
            continue
        r = roles.role(mp, sh)
        if not r["base"] or r["base"].split(BS)[-1] not in bases or r["kind"] != cbm_opaque():
            continue
        bm = roles.bump_map(mp, sh)
        su, sv, ou, ov = r["base_uv"][:4]
        if bm is None or bm[0] >= len(r["bitmaps"]) or not su or not sv:
            keys.setdefault(r["base"], set()).add(None)
            continue
        ratio = (bm[1][0] / su, bm[1][1] / sv)
        shift = (bm[1][2] - ratio[0] * ou, bm[1][3] - ratio[1] * ov)
        key = (r["bitmaps"][bm[0]], tuple(round(x, 6) for x in ratio + shift))
        keys.setdefault(r["base"], set()).add(key)
        sums[r["base"]] = sums.get(r["base"], np.zeros(3)) + (light[i][0] if i in light else mean)
    out = {}
    for base, ks in keys.items():
        if len(ks) != 1 or None in ks or not np.linalg.norm(sums[base]):
            continue
        bump, nums = next(iter(ks))
        ratio, shift = nums[:2], nums[2:]
        lit = sums[base] * np.array([np.sign(ratio[0]), np.sign(ratio[1]), 1.0])
        out[base] = (bump, ratio, shift, lit)
    return out


def bump_plane(mp, bump, side):
    """The bump's unit normals at side x side (one repeat, wrap-aware), or None."""
    try:
        idx = mp.p8_bump_indices(bump, 0)
    except h2o.h2map.H2Error:
        return None
    nb = h2o.h2map.p8_bump_normals(idx).astype(np.float64)
    nb[idx == h2o.h2map.P8_CUT] = (0.0, 0.0, 1.0)
    nb = wrap_resize(nb, (side, side))
    return nb / np.maximum(np.linalg.norm(nb, axis=-1, keepdims=True), EPS_TEXEL)


def shade_of(normals, light):
    """relief_shade of a whole plane (every texel seen)."""
    return relief_shade(normals, np.ones(normals.shape[:2]), light)


def residual_shade(normals, light, per_repeat):
    """The shade the base's baked relief cannot hold: the full shade over the shade the base
    shows at per_repeat (w, h) texels a repeat, scaled to mean 1."""
    side = normals.shape[0]
    coarse = wrap_resize(normals, per_repeat)
    coarse /= np.maximum(np.linalg.norm(coarse, axis=-1, keepdims=True), EPS_TEXEL)
    low = wrap_resize(shade_of(coarse, light), (side, side))
    shade = np.clip(shade_of(normals, light) / np.maximum(low, EPS_TEXEL), 0.0, RELIEF_MAX)
    return shade / max(float(shade.mean()), EPS_TEXEL)


def shade_texture(levels):
    """Float shade mips (largest first) -> (w, h, side, fmt, flags, mips, blob): grey RGB565, VQ,
    twiddled. The blob stores the smallest mip first, so its first bytes are the same texture
    one size down."""
    px = []
    for plane in levels:
        grey = np.clip(np.rint(plane * SHADE_NEUTRAL), 0, 255).astype(np.uint8)
        rgba = np.dstack([grey, grey, grey, np.full_like(grey, 255)])
        px.append(cbm.pack_pixels_rounded(rgba, cbm.FMT_565))
    side = levels[0].shape[0]
    blob = cbm.vq_encode(px, cbm.FMT_565, None, cbm.VQ_KMEANS_ITERS)
    flags = cbm.F_TWIDDLE | cbm.F_MIPS | cbm.F_VQ
    return side, side, side, cbm.FMT_565, flags, len(levels), blob


def shade_entry(mp, spec, cap, base_relief=None, base_side=0):
    """(shade_texture entry, "full" or "residual") of one base, or None. base_relief: the base's
    own relief from reliefs() when it was baked at base_side; the layer then adds only what is
    finer."""
    bump, _ratio, shift, light = spec
    try:
        h, w = mp.p8_bump_indices(bump, 0).shape
    except h2o.h2map.H2Error:
        return None
    side = min(cap, pow2_floor(min(w, h)))
    if side < 32:
        return None
    normals = bump_plane(mp, bump, side)
    roll = [-int(round((s % 1.0) * side)) for s in shift]
    normals = np.roll(normals, (roll[1], roll[0]), (0, 1))
    if base_relief is None:
        shade = shade_of(normals, light)
        kind = "full"
    else:
        tiles = base_relief[2]
        per_repeat = tuple(max(1, int(round(base_side / t))) for t in tiles)
        shade = residual_shade(normals, light, per_repeat)
        kind = "residual"
    shade = heal_seams(shade)
    return shade_texture(box_mips(shade)), kind


def stored_chain(mp, name, side):
    """Halo 2's own mip levels of bitmap name from side px down, alpha solid; below the
    smallest stored level, 2:1 box levels of it. None when no stored level is side px square.
    Halo 2's detail maps fade toward grey in their smaller levels, so a far repeat washes out
    as in Halo 2 instead of keeping the top level's blotches."""
    from PIL import Image
    levels = [lv for lv in mp.bitmap_levels(name) if lv.width <= side]
    if not levels or levels[0].size != (side, side):
        return None
    for lv in levels:
        lv.putalpha(255)
    while levels[-1].width > 1:
        half = levels[-1].width // 2
        levels.append(levels[-1].resize((half, half), Image.BOX))
    return levels


def glow_image(img, tint):
    """A sunlight shaft's added colour: the base times itself (its detail is the same map at
    the same scale) times the shader's tint."""
    from PIL import Image
    rgb = np.asarray(img.convert("RGB")).astype(np.float64) / 255.0
    out = rgb * rgb * np.asarray(tint, np.float64)
    return Image.fromarray(np.rint(out * 255.0).astype(np.uint8), "RGB").convert("RGBA")


def texture_entry(mp, name, kind, limit, alpha=None, premultiply=False, relief=None,
                  stored=False, glow=None):
    """One Halo 2 bitmap as a bitmaps.pak entry (convert_bitmaps.py's own encoder: square side <= limit, mips, VQ from 32 x 32 up, colour format by alpha).
    alpha: an alpha-test base's cut-out bump (h2_shader_roles alpha), used only when the base's own alpha is solid (#163).
    premultiply: an additive base whose picture is its alpha (h2_shader_roles premultiply: plasma_alpha masks): colour x alpha before the alpha is dropped (#528).
    relief: (bump, light direction, repeats) from reliefs(): colour x bump shade, before the mips.
    stored: the mips are Halo 2's own levels where it stores them (stored_chain).
    -> (orig w, orig h, side, fmt, flags, mips, blob), or None when the bitmap cannot be decoded."""
    try:
        img = mp.bitmap(name).convert("RGBA")
    except Exception:
        return None
    a = np.asarray(img)[..., 3]
    if kind == roles.TEST and alpha and a.min() >= 250:
        cut = bump_cutout(mp, alpha, img.size)
        if cut is not None:
            img.putalpha(cut)
            a = np.asarray(cut)
    if kind in (cbm_opaque(), 2):
        if premultiply and kind == 2:
            from PIL import Image
            px = np.asarray(img).astype(np.uint16)
            img = Image.fromarray(np.dstack([(px[..., :3] * px[..., 3:] + 127) // 255, px[..., 3]]).astype(np.uint8), "RGBA")
        if glow is not None and kind == roles.ADD:
            img = glow_image(img, glow)
        img.putalpha(255)   # an opaque or additive material ignores the alpha (H2 keeps a specular / mask there)
        fmt = cbm.FMT_565
    elif a.min() >= 250:
        fmt = cbm.FMT_565
    elif ((a < 8) | (a > 247)).mean() > 0.98:
        fmt = cbm.FMT_1555
    else:
        fmt = cbm.FMT_4444
    side = cbm.side_for(img.width, img.height, limit)
    if relief is not None:
        relieved = apply_relief(img, mp, relief, side)
        if relieved is not img:
            RELIEF_BAKED.add(name.split(BS)[-1])
        img = relieved
    levels = stored_chain(mp, name, side) if stored else None
    if levels is None:
        levels = cbm.mip_chain(img, side)
    px = [cbm.pack_pixels(np.asarray(l), fmt) for l in levels]
    flags = cbm.F_TWIDDLE | cbm.F_MIPS
    if side * side >= 32 * 32:
        blob, flags = cbm.vq_encode(px, fmt, None, cbm.VQ_KMEANS_ITERS), flags | cbm.F_VQ
    else:
        blob = cbm.raw_encode(px)
    return img.width, img.height, side, fmt, flags, len(levels), blob


def detail_rows(details, key):
    """The two detail layers of one material key (base tag or -1, kind, two_sided): its
    H2_DETAIL map on an opaque base and its bump shade layer, else none."""
    d = details.get(key[0]) if key[1] == 0 else None
    if not d:
        return (cb.DETAIL_NONE, cb.DETAIL_NONE)
    tag, su, sv, shade = d
    layer = (tag, su, sv, cb.DETAIL_FAR_UNLIMITED, cb.DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY)
    if shade is None:
        return (layer, cb.DETAIL_NONE)
    stag, ssu, ssv = shade
    second = (stag, ssu, ssv, cb.DETAIL_FAR_UNLIMITED, cb.DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY)
    return (layer, second)


BLEND_SUFFIX = "_blend"   # a detail template whose base alpha mixes two detail maps
BLEND_ALPHA = 0.5         # base alpha above this shows the second detail map
BLEND_SHARE = 0.5         # the second map is drawn when it covers more than this share


def blend_detail(mp, r, maps, first):
    """Index of the detail map that covers most of the base in a blend template: alpha 0 shows
    the first detail map, alpha 1 the next mapped bitmap."""
    second = [k for k in sorted(maps) if first < k < len(r["bitmaps"])]
    if not second:
        return first
    alpha = np.asarray(mp.bitmap(r["base"]).convert("RGBA"))[..., 3] / 255.0
    share = float((alpha > BLEND_ALPHA).mean())
    if share > BLEND_SHARE:
        return second[0]
    return first


def detail_of(mp, shader, r):
    """(detail bitmap, scale u, scale v) of the shader's detail map, or None. The scale is the
    detail's over the base's, as the vertex coordinates already carry the base's."""
    names = r["bitmaps"]
    maps = roles.map_transforms(mp, shader)
    found = [k for k, (kind, _row) in sorted(maps.items()) if kind == roles.MAP_DETAIL]
    found = [k for k in found if k < len(names)]
    base_su, base_sv = r["base_uv"][:2]
    if not found or not base_su or not base_sv:
        return None
    k = found[0]
    if r["template"].endswith(BLEND_SUFFIX):
        k = blend_detail(mp, r, maps, k)
    detail_su, detail_sv = maps[k][1][:2]
    return names[k], detail_su / base_su, detail_sv / base_sv


def cbm_opaque():
    return 0


DOUBLED_SHARE = 0.5   # a two-sided material with this share of back-to-back faces draws one-sided
TWIN_DIGITS = 4       # corner positions rounded to this many places to find a face's twin
DOUBLED = set()       # materials drawn one-sided because their faces are stored twice


def back_to_back(pos, tris):
    """Per triangle: True when another triangle on the same three corners faces the other way."""
    corners = np.round(pos[tris], TWIN_DIGITS)
    normals = np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0])
    groups = {}
    for k, c in enumerate(corners):
        groups.setdefault(tuple(sorted(map(tuple, c))), []).append(k)
    twin = np.zeros(len(tris), bool)
    for members in groups.values():
        for a in members:
            twin[a] = any(normals[a] @ normals[o] < 0 for o in members if o != a)
    return twin


def weld_ids(pos):
    """-> per vertex: one id for every vertex at the same position (TWIN_DIGITS places)."""
    _, ids = np.unique(np.round(pos, TWIN_DIGITS), axis=0, return_inverse=True)
    return ids.reshape(-1)


def cut_out_pairs(mp, shaders) -> set:
    """The materials whose back-to-back copies are dropped: alpha-test shaders drawn two-sided."""
    out = set()
    for i, sh in enumerate(shaders):
        r = roles.role(mp, sh) if sh else None
        if r and r["kind"] == roles.TEST and r["two_sided"]:
            out.add(i)
    return out


def find_back_copies(weld, pos, tris, mt, mats):
    """-> partner per triangle: the first copy's index for a second, back-to-back copy (same
    material, same corners, facing the other way), else -1."""
    partner = np.full(len(tris), -1)
    if not mats:
        return partner
    corners = np.sort(weld[tris], 1)
    p = np.asarray(pos, np.float64)
    facing = np.cross(p[tris[:, 1]] - p[tris[:, 0]], p[tris[:, 2]] - p[tris[:, 0]])
    first = {}
    for t in np.nonzero(np.isin(mt, list(mats)))[0]:
        key = (int(mt[t]),) + tuple(int(c) for c in corners[t])
        f = first.setdefault(key, t)
        if f != t and np.dot(facing[f], facing[t]) < 0:
            partner[t] = f
    return partner


def shared_light(light, weld, tris, partner):
    """Each kept copy's vertex takes the average of its own light and the dropped copy's light at
    the same corner, so both sides of the surface show the same brightness. -> new light array."""
    if light is None:
        return None
    second = np.nonzero(partner >= 0)[0]
    kept_v = tris[partner[second]]
    gone_v = tris[second]
    same = weld[kept_v][:, :, None] == weld[gone_v][:, None, :]
    match = np.take_along_axis(gone_v, same.argmax(2), 1)
    links = np.unique(np.stack([kept_v.reshape(-1), match.reshape(-1)], 1), axis=0)
    total = np.zeros_like(light, dtype=np.float64)
    count = np.zeros(len(light))
    np.add.at(total, links[:, 0], light[links[:, 1]])
    np.add.at(count, links[:, 0], 1)
    out = np.array(light, np.float64)
    has = count > 0
    out[has] = (out[has] + total[has] / count[has, None]) * 0.5
    return out


def drop_back_copies(pos, tris, mt, pt, lit, point, mats):
    """Halo 2 stores a two-sided surface as two copies of each triangle, back to back. On a cut-out
    (alpha-test) material the port draws the kept copy from both sides, so the second copy only
    costs vertices and drawing. The kept copy takes the average light of both.
    -> (tris, mt, pt, lit, point, dropped)"""
    if not mats or not np.isin(mt, list(mats)).any():
        return tris, mt, pt, lit, point, 0
    weld = weld_ids(pos)
    partner = find_back_copies(weld, pos, tris, mt, mats)
    lit = shared_light(lit, weld, tris, partner)
    point = shared_light(point, weld, tris, partner)
    keep = partner < 0
    return tris[keep], mt[keep], pt[keep], lit, point, int((~keep).sum())


def solid_two_sided(mp, shaders):
    """Two-sided materials that are opaque or alpha-tested; blended ones stay as they are."""
    out = set()
    for i, sh in enumerate(shaders):
        r = roles.role(mp, sh) if sh else None
        if r and r["two_sided"] and r["kind"] in (cbm_opaque(), roles.TEST):
            out.add(i)
    return out


def doubled_materials(b, candidates):
    """The candidate materials whose triangles are mostly stored twice, back to back. The mesh
    already holds both faces, so they draw one-sided: drawn two-sided, each face and its twin
    meet at one depth and the dark side flickers through."""
    count = {}
    twins = {}
    for g in list(b.clusters) + list(b.defs):
        if g["positions"] is None or not len(g["tris"]):
            continue
        mats = np.array([p["material"] for p in g["parts"]], np.int64)[g["tri_part"]]
        keep = np.isin(mats, list(candidates))
        if not keep.any():
            continue
        twin = back_to_back(g["positions"], g["tris"][keep])
        for m in np.unique(mats[keep]):
            sel = mats[keep] == m
            count[int(m)] = count.get(int(m), 0) + int(sel.sum())
            twins[int(m)] = twins.get(int(m), 0) + int(twin[sel].sum())
    return {m for m, n in count.items() if twins[m] >= DOUBLED_SHARE * n}


def shade_layer(mp, base, shade, relief, base_side, tags, entries, tag_base):
    """(tag, scale u, scale v) of a detail base's bump shade layer, its texture entry added
    once; None when the base has none. shade: (shade_specs(), largest side) or None."""
    specs, cap = shade if shade else ({}, 0)
    spec = specs.get(base)
    if spec is None or not cap:
        return None
    key = ("shade", base)
    if key not in tags:
        baked = base.split(BS)[-1] in RELIEF_BAKED
        own = (relief or {}).get(base) if baked else None
        made = shade_entry(mp, spec, cap, own, base_side)
        e = made[0] if made else None
        if e:
            SHADE_BUILT[base] = (e[2], made[1])
        tags[key] = None if e is None else tag_base + len(entries)
        if e:
            entries.append((tags[key],) + e)
    if tags[key] is None:
        return None
    return tags[key], spec[1][0], spec[1][1]


def material_table(b, mp, limit, tag_base, shaders=None, details=None, uvx=None, relief=None,
                   shade=None):
    """details (when given) gets base tag id -> (detail tag id, scale u, scale v, shade layer)
    of H2_DETAIL (detail_of; shade layer from shade_layer, or None). uvx (when given) gets
    h2 material -> its base map's uv transform (scale u, scale v, offset u, offset v;
    h2_shader_roles.uv_transforms) where it is not the identity.
    relief (when given): reliefs(), base bitmap -> its relief for texture_entry.
    shade (when given): (shade_specs(), largest side) for the bump shade layer.
    A two-sided material whose faces are stored back to back (doubled_materials) draws one-sided."""
    details = {} if details is None else details
    uvx = {} if uvx is None else uvx
    """h2 material index -> (base tag id or NONE, kind, two_sided role), the texture entries and the per-material report. A bitmap shared by shaders is encoded once."""
    tags, entries, rows, table = {}, [], {}, {}
    base_sides = {}
    shaded = []   # (base tag, base, base side) of each detail base, for its shade layer
    short = b.name.split(BS)[-1]
    hires = H2_HIRES.get(short, set())
    detail = {} if short in ONE_PASS_ARENAS else H2_DETAIL.get(short, {})
    for i, sh in enumerate(b.shaders if shaders is None else shaders):
        r = roles.role(mp, sh) if sh else dict(template="", bitmaps=[], base=None, kind=0, two_sided=False, guessed=True)
        tag = NONE
        if r["base"]:
            leaf = r["base"].split(BS)[-1]
            if r["base"] not in tags:
                side_limit = HIRES_LIMIT if leaf in hires else limit
                base_relief = (relief or {}).get(r["base"])
                # One entry per base bitmap: the first shader met decides its glow for all.
                e = texture_entry(mp, r["base"], r["kind"], side_limit, r.get("alpha"),
                                  r.get("premultiply", False), base_relief,
                                  glow=r.get("glow"))
                tags[r["base"]] = None if e is None else tag_base + len(entries)
                if e:
                    entries.append((tags[r["base"]],) + e)
                    base_sides[r["base"]] = e[2]
            tag = tags[r["base"]] if tags[r["base"]] is not None else NONE
            want = leaf in detail and r["kind"] == 0 and tag != NONE and tag not in details
            found = detail_of(mp, sh, r) if want else None
            if found:
                n = found[0]
                if n not in tags:
                    e = texture_entry(mp, n, 0, cbm.LIMIT["detail"], stored=True)
                    tags[n] = None if e is None else tag_base + len(entries)
                    if e:
                        entries.append((tags[n],) + e)
                if tags[n] is not None:
                    details[tag] = (tags[n], found[1], found[2], None)
                    shaded.append((tag, r["base"], base_sides.get(r["base"], 0)))
        two_sided = r["two_sided"] and i not in DOUBLED
        table[i] = (tag, r["kind"], two_sided)
        if tag != NONE and tuple(r.get("base_uv", roles.IDENTITY_UV)) != roles.IDENTITY_UV:
            uvx[i] = tuple(r["base_uv"])
        rows[i] = dict(h2_material=i, shader=sh, template=r["template"], base=r["base"], tag=None if tag == NONE else tag, kind=r["kind"], guessed=r["guessed"],
                       base_uv=uvx.get(i))
    for tag, base, side in shaded:   # after every other texture: their tag ids do not move
        layer = shade_layer(mp, base, shade, relief, side, tags, entries, tag_base)
        details[tag] = details[tag][:3] + (layer,)
    return table, entries, rows


def pack_textures(entries):
    """The Halo 2 textures as a DCBM pak (convert_bitmaps.pack_pak): tag id, data index 0."""
    rows, blobs = [], bytearray()
    for tag, ow, oh, side, fmt, flags, mips, blob in entries:
        while len(blobs) % 32:
            blobs.append(0)
        rows.append((tag, 0, len(blobs), len(blob), ow, oh, side, 0, fmt, flags, mips))
        blobs += blob
    return bytes(cbm.pack_pak(rows, bytes(blobs)))


def _key(mtable, m, part_type):
    """(base tag id or -1, kind, two_sided) of one triangle: its shader's role; a transparent part of an opaque shader is alpha (LIKELY, Assembly part types)."""
    tag, kind, ts = mtable.get(m, (NONE, 0, False))
    if kind == 0 and part_type == 4:
        kind = 1
    return (tag if tag != NONE else -1, kind, int(ts))


def cut_level(acc, mat_index, short=None, gain=LM_GAIN, match=None):
    """h2_level_cut.py on the whole level: every part of acc ((cluster, base tag, kind, two sided) -> [(pos, uv, nrm, tris, lit)]) in one mesh, node = the
    part's material, and the kept triangles handed back to their parts (a collapse keeps each corner in its own part). A rebuilt back face whose corners lie
    in two parts (a sheet cut by a cluster border) is dropped and counted. A part left with no triangle goes. An arena in h2_level_cut.WELD has each part
    welded first. match: acc's shape, the light the weld tests (default each part's).
    -> the cut's report."""
    weld = h2lc.weld_record(short)
    if weld:
        welded = [0, 0]
        for k in acc:
            for j, (p, u, nrm, t, lit) in enumerate(acc[k]):
                test = match[k][j] if match else None
                angle, tol = weld["angle"], weld["light"]
                rep, lit2, nrm2 = h2lc.weld_part(p, u, nrm, lit, angle, tol, gain, test)
                welded[0] += len(np.unique(t))
                welded[1] += len(np.unique(rep[t]))
                acc[k][j] = (p, u, nrm2, rep[t], lit2)
    order = [(k, j) for k in sorted(acc) for j in range(len(acc[k]))]
    base, P, U, T, N, n = [], [], [], [], [], 0
    for k, j in order:
        p, u, _nrm, t, _lit = acc[k][j]
        base.append(n)
        P.append(p), U.append(u), T.append(t + n), N.append(np.full(len(p), mat_index[k[1:]], np.int64))
        n += len(p)
    kept, rep = h2lc.cut(np.concatenate(P), np.concatenate(U), np.concatenate(T), np.concatenate(N))
    part = np.searchsorted(np.array(base), kept, side="right") - 1
    one = (part[:, 0] == part[:, 1]) & (part[:, 1] == part[:, 2])
    rep["split_backs_dropped"] = int((~one).sum())
    kept, part = kept[one], part[one, 0]
    for i, (k, j) in enumerate(order):
        p, u, nrm, _t, lit = acc[k][j]
        acc[k][j] = (p, u, nrm, kept[part == i] - base[i], lit)
    for k in list(acc):
        acc[k] = [x for x in acc[k] if len(x[3])]
        if not acc[k]:
            del acc[k]
    if weld:
        rep["weld"] = dict(weld, vertices=welded)
    return rep


def require_shared_maps(mp):
    """Stops the conversion when a shared map is not extracted: a tag whose data lives there (a
    prop model, a texture) would otherwise be left out without a word."""
    for name in h2o.h2map.SHARED.values():
        here = Path(mp.path).parent / name
        if not here.is_file() and h2o.h2map.find_map(name) is None:
            raise SystemExit(f"Halo 2 {name} is missing (next to {Path(mp.path).name}, "
                             f"export/h2/maps or DCE_H2_MAPS): "
                             f"{h2o.h2map.extract_command(name)}")


def convert(b, mp, with_obj=False, textures=True, limit=TEXTURE_LIMIT, tag_base=TAG_BASE, gain=LM_GAIN, objects=False, level_cut=False):
    FALLBACK.clear()
    require_shared_maps(mp)
    RELIEF_BAKED.clear()
    RELIEF_SHARED.clear()
    SHADE_BUILT.clear()
    DOUBLED.clear()
    LIT_STATS.update(page=0, bucket=0, fallback=0)
    REPORT_OBJECTS.update(placed={}, triangles=0, no_model=[], unreadable=[], skipped_weapons=0, prop_cut={})
    shaders = list(b.shaders)
    PROPS_BUILT.clear()
    protos = places = gates = None
    if objects and PROPS_SEPARATE:   # h2_props.py: the props as placed objects (models + .pl rows), not in the level mesh
        protos, places, gates = h2_props.collect(b, mp, shaders)
        REPORT_OBJECTS["unreadable"].extend(h2_props.UNREADABLE)
    srcs = sources(b, object_sources(b, mp, shaders) if objects and not PROPS_SEPARATE else ())
    cl_count = len(b.clusters)
    uvx = {}   # #602: h2 material -> its base map's uv transform (material_table)
    pairs = set()
    copies_dropped = 0
    if textures:
        details = {}
        pairs = cut_out_pairs(mp, shaders)
        DOUBLED.update(doubled_materials(b, solid_two_sided(mp, shaders)))
        DOUBLED.difference_update(pairs)   # one copy left: drawn from both sides
        light = light_dirs(b)
        relief = reliefs(mp, shaders, light)
        short = b.name.split(BS)[-1]
        specs = shade_specs(mp, shaders, light, SHADE_BASES.get(short, ()))
        shade = (specs, SHADE_SIDE.get(short, 0))
        mtable, tex_entries, mrows = material_table(b, mp, limit, tag_base, shaders, details,
                                                    uvx, relief, shade)
    else:
        mtable, tex_entries, mrows = {i: (NONE, 0, False) for i in range(len(shaders))}, [], {}
        details = {}
    if protos is not None:
        (PROPS_BUILT["archive"], PROPS_BUILT["pl"], PROPS_BUILT["spin"], PROPS_BUILT["report"],
         PROPS_BUILT["gate"]) = h2_props.build(SHORT_NAMES.get(b.name.split(BS)[-1], b.name.split(BS)[-1]), protos, places, mtable, NONE, gates, uvx)   # the arena's name (Turf's level is turf_bsp0)
    # (cluster, base tag, kind, two sided) -> accumulated arrays
    acc = {}
    acc_point = {}   # the same parts' point light: the weld's test
    uv_split = 0   # #602: vertices copied because two materials of one key scale their base map differently
    for ci, _label, pos, uv, nrm, tris, mt, pt, lit, point in srcs:
        tris, mt, pt, lit, point, dropped = drop_back_copies(
            pos, np.asarray(tris), np.asarray(mt), np.asarray(pt), lit, point, pairs)
        copies_dropped += dropped
        keys = np.array([_key(mtable, int(m_), int(p_)) for m_, p_ in zip(mt, pt)], np.int64).reshape(-1, 3)
        xf = np.array([uvx.get(int(m_), roles.IDENTITY_UV) for m_ in mt], np.float64).reshape(-1, 4)
        for key in sorted({tuple(int(x) for x in k_) for k_ in keys}):
            in_key = (keys == np.array(key)).all(1)
            groups = sorted({tuple(float(x) for x in r_) for r_ in xf[in_key]})
            if len(groups) > 1:
                uv_split += sum(len(np.unique(tris[in_key & (xf == np.array(g)).all(1)])) for g in groups) - len(np.unique(tris[in_key]))
            for g in groups:
                sel = in_key & (xf == np.array(g)).all(1)
                t = tris[sel]
                used, inv = np.unique(t, return_inverse=True)
                u = uv[used] if uv is not None else np.zeros((len(used), 2))
                if g != roles.IDENTITY_UV:   # the base map's own scale and offset (h2_shader_roles.uv_transforms), dropped before #602
                    u = u * np.array(g[:2]) + np.array(g[2:])
                acc.setdefault((ci,) + key, []).append((pos[used], u, nrm[used], inv.reshape(-1, 3), lit[used]))
                acc_point.setdefault((ci,) + key, []).append(point[used])
    mat_keys = sorted({k[1:] for k in acc})
    mat_index = {k: i for i, k in enumerate(mat_keys)}
    short = b.name.split(BS)[-1]
    cut_report = None
    if level_cut:   # h2_level_cut.py: the arena's level made lighter (Midship: h2_level_cut.SKIP)
        cut_report = cut_level(acc, mat_index, SHORT_NAMES.get(short, short), gain, acc_point)
    wind = {k: [0, 0, 0] for k in mat_keys}
    out_verts, out_idx, chunks, cones, owners = [], [], [], [], []
    cluster_first, group_next, vbase, ibase, tri_count, strip_count = [], 0, 0, 0, 0, 0
    for ci in range(cl_count):
        cluster_first.append(len(chunks))
        for key in mat_keys:
            parts = acc.get((ci,) + key)
            if not parts:
                continue
            base, P, U, N, T, L = 0, [], [], [], [], []
            for p, u, n, t, l_ in parts:
                P.append(p), U.append(u), N.append(n), T.append(t + base), L.append(l_)
                base += len(p)
            pos, uv, nrm, idx, lit = np.concatenate(P), np.concatenate(U), np.concatenate(N), np.concatenate(T), np.concatenate(L)
            idx, *w = cb.orient(pos, idx, nrm, False)
            wind[key] = [a + b_ for a, b_ in zip(wind[key], w)]
            tri_count += len(idx)
            cells = cb.split_large_cells(pos, idx, [np.arange(len(idx))])
            split = [(g, cell[bk]) for g, cell in enumerate(cells) for bk in cb.normal_buckets(pos, idx[cell])]
            cell_group = [group_next + g for g, _ in split]
            group_next += max((g for g, _ in split), default=-1) + 1
            for (g0, sel_t), group in zip(split, cell_group):
                cidx = idx[sel_t]
                used = np.unique(cidx)
                remap = np.zeros(len(pos), np.int64)
                remap[used] = np.arange(len(used))
                cidx = remap[cidx]
                cn = nrm[used]
                cv = np.zeros((len(used), 10), np.float32)   # x y z u v octx octy r g b
                cv[:, :3] = pos[used]
                cv[:, 3:5] = uv[used]
                cv[:, 5:7] = octahedral(cn)
                cv[:, 7:10] = np.clip(lit[used] * gain, 0.0, 1.0)   # the baked light (convert_bsp.py: base map x vertex colour)
                stripped, n_strips = cb.strip_indices(cidx)
                strip_count += n_strips
                if len(cv) > 65535:
                    raise ValueError("chunk exceeds 16-bit vertex range")
                cone = cb.chunk_cone(cv[:, :3], cidx, False) + (float(group),)
                chunks.append(dict(cluster=ci, material=mat_index[key], first_index=ibase, index_count=stripped.size, first_vertex=vbase,
                                   vertex_count=len(cv), lo=cv[:, :3].min(0), hi=cv[:, :3].max(0)))
                cones.append(cone)
                owners.append(1 << ci)
                out_verts.append(cv)
                out_idx.append(stripped.reshape(-1))
                vbase += len(cv)
                ibase += stripped.size
    V = np.concatenate(out_verts) if out_verts else np.zeros((0, 10), np.float32)
    I = np.concatenate(out_idx) if out_idx else np.zeros(0, np.uint16)
    lo, hi = V[:, :3].min(0), V[:, :3].max(0)
    mats = bytearray()
    for key in mat_keys:
        good, flipped, weak = wind[key]
        two_sided = bool(key[2]) or weak > 0.25 * max(1, good + flipped)
        mats += struct.pack("<IhHIHH", NONE, -1, 0, NONE if key[0] < 0 else key[0], key[1], int(two_sided))
    ports = {ci: sum(1 for p in b.portals if ci in (p["front"], p["back"])) for ci in range(cl_count)}
    cl = bytearray()
    for ci in range(cl_count):
        nxt = cluster_first[ci + 1] if ci + 1 < cl_count else len(chunks)
        cl += struct.pack("<IIIIhhhh8x", cluster_first[ci], nxt - cluster_first[ci], 0, ports[ci], 0, -1, -1, -1)   # sky 0: the host map's first sky (P5 decides)
    ch = bytearray()
    for c in chunks:
        ch += struct.pack("<HHIIII6f", c["cluster"], c["material"], c["first_index"], c["index_count"], c["first_vertex"], c["vertex_count"], *c["lo"], *c["hi"])
        ch += b"\0" * 4
    vb = np.zeros((len(V), 8), np.float32)
    vb[:, :7] = V[:, :7]
    rgb = np.clip(np.rint(V[:, 7:10] * 255), 0, 255).astype(np.uint32)
    vb[:, 7] = ((0xFF << 24) | (rgb[:, 0] << 16) | (rgb[:, 1] << 8) | rgb[:, 2]).astype(np.uint32).view(np.float32)
    pv, pb = [], bytearray()
    for p in b.portals:
        pb += struct.pack("<hhII3f4x", p["front"], p["back"], len(pv), len(p["vertices"]), *p["centre"])
        pv.extend(tuple(float(x) for x in v) for v in p["vertices"])
    blobs = dict(materials=bytes(mats), clusters=bytes(cl), chunks=bytes(ch), vertices=vb.tobytes(), indices=I.astype("<u2").tobytes(),
                 portals=bytes(pb), portal_verts=b"".join(struct.pack("<3f", *p) for p in pv),
                 detail_layers=b"".join(cb.DETAIL_LAYER.pack(*l) for k in mat_keys for l in detail_rows(details, k)),
                 world_env=b"".join(cb.WORLD_ENV.pack(cb.WORLD_ENV_NONE, 0, 0, 0, 0, 0, 0, 0, 0, 0) for _ in mat_keys))
    counts = [len(mat_keys), cl_count, len(chunks), len(V), len(I), len(b.portals), len(pv)]
    start = start_of(mp, lo, hi)
    blob = bytes(cb.pack_dcbs(blobs, counts, lo, hi, NONE, start))
    meta = dict(bsp=b.name, materials=[dict(index=i, tag=None if k[0] < 0 else k[0], kind=k[1], role_two_sided=bool(k[2]), wind=wind[k])
                                       for i, k in enumerate(mat_keys)],
                h2_materials=list(mrows.values()), textures=len(tex_entries), texture_bytes=sum(len(e[-1]) for e in tex_entries),
                clusters=cl_count, chunks=len(chunks), vertices=len(V), triangles=tri_count, strips=strip_count, bytes=len(blob),
                lo=[float(x) for x in lo], hi=[float(x) for x in hi], start=[float(x) for x in start],
                player_starts=len(player_starts(mp)), start_z=float(np.median([p[2] for p in player_starts(mp)])) if player_starts(mp) else 0.0,
                centre=[float(np.mean([p[0] for p in player_starts(mp)])), float(np.mean([p[1] for p in player_starts(mp)]))] if player_starts(mp) else [0.0, 0.0],
                objects=dict(REPORT_OBJECTS) if objects else None, instance_nearest_box_fallback=len(FALLBACK), instances_lit=dict(LIT_STATS),
                instance_homes={s[1]: s[0] for s in srcs if s[1].startswith("instance")},
                uv_transforms=dict(materials=len(uvx), split_vertices=int(uv_split)),
                cut_out_copies_dropped=copies_dropped,
                relief=dict(baked=sorted(RELIEF_BAKED), shared_plain=sorted(RELIEF_SHARED)),
                shade={k: list(v) for k, v in sorted(SHADE_BUILT.items())},
                one_sided_doubled=sorted({shaders[m].split(BS)[-1] for m in DOUBLED}),
                convert_version=CONVERT_VERSION)
    if cut_report is not None:
        meta["level_cut"] = cut_report   # h2_maps.py converts again when this record is missing or of another h2_level_cut.VERSION
    obj = None
    if with_obj:
        lines, base = [], 1
        for c in chunks:
            lines.append(f"o c{c['cluster']}_m{c['material']}")
            vs = V[c["first_vertex"]:c["first_vertex"] + c["vertex_count"]]
            lines += [f"v {x:.3f} {y:.3f} {z:.3f}" for x, y, z in vs[:, :3]]
            for a, b_, c_ in cb.strip_triangles(I[c["first_index"]:c["first_index"] + c["index_count"]]):
                lines.append(f"f {a + base} {b_ + base} {c_ + base}")
            base += c["vertex_count"]
        obj = "\n".join(lines)
    return blob, owners, cones, meta, obj, pack_textures(tex_entries) if tex_entries else b""


def host_phys(path):
    """The biped physics section of a host map's .dcm (collision_features.build_phys output): the mover reads the bipeds' radius, height, slopes and the
    player's speeds from it, and a Halo 2 level has no such tags, so the host's rows ride along (P5 passes the host's own file)."""
    d = cf.Dcm(Path(path).read_bytes())
    return d.data[d.h["off_phys"]:d.h["off_phys"] + d.h["phys_bytes"]]


def object_collision(mp, kinds=("scenery", "crate"), skip=()):
    """[(tables, scale, R, position)] of the placed scenery and crates that have a collision model, for collision_files(extra=). A single-node model's bsps go in as they are. A
    multi-node model (nodes > 1: Midship's platform crate, root + center_platform) is posed in the bind pose for drawing, and each of its collision bsps is in its own node's local
    space (h2_objects.collision_bsps), so the bsp is moved by that node's bind translation (h2_objects.node_offsets: world = position + scale * R * (v + node translation), folded into
    the placement's position); a bsp whose node chain turns or scales stays out (None), as a machine's moving parts do (machines are not in `kinds`)."""
    out, names, tabs = [], {}, {}
    for pl in h2o.placements(mp):
        if pl["kind"] not in kinds:
            continue
        name = names.setdefault(pl["tag"], h2o.model_name(mp, pl["tag"]))
        if not name or name.startswith("objects" + chr(92) + "weapons" + chr(92)):
            continue
        if pl["tag"].split(BS)[-1] in skip:
            continue   # a destructible prop: its solid is an object collision entry (destructible_files)
        if name not in tabs:
            try:
                nodes = h2o.model_mesh(mp, name)["nodes"]
            except h2o.h2map.H2Error:
                nodes = None   # no render model to read: no collision (as before)
            if nodes is None:
                tabs[name] = []
            elif nodes <= 1:
                tabs[name] = [(t, np.zeros(3)) for t in h2o.collision_tables(mp, pl["tag"])]
            else:
                offsets = h2o.node_offsets(mp, name)
                tabs[name] = [(t, offsets[node]) for node, t in h2o.collision_bsps(mp, pl["tag"]) if node < len(offsets) and offsets[node] is not None]
        out += [(t, pl["scale"], pl["R"], pl["position"] + pl["scale"] * (off @ pl["R"])) for t, off in tabs[name]]
    return out


# Footstep material of a Halo 2 collision shader, read from its NAME. There is no OpenCE
# counterpart: the cache drops the shader's material name, so this matches keywords.
# The result is a CE material type (globals list: 0 dirt, 1 sand, 2 stone, 4 wood, 5 metal
# hollow, 6 metal thin, 7 metal thick, 9 glass, 28 water). The first match wins. A rule that
# gives None (invisible walls, campfire ash) is NONE: silent, as in OpenCE. A name that no
# rule matches takes H2_FOOT_DEFAULT.
# The keywords were checked against the 36 collision shader names of zanzibar.map. Most names
# of the other arenas match no rule. Halo 2's own material tags are not in the cache, so the
# types are not checked against them.
H2_FOOT_RULES = (
    ("invisible", None), ("campfromansign", None),
    ("puddle", 28), ("shallow", 28),
    ("glass", 9), ("grat", 5), ("roof", 6),
    ("treebark", 4), ("palmtree", 4), ("pier", 4),
    ("beach", 1), ("sand", 1), ("dirt", 0),
    ("steel", 7), ("metal", 7), ("matte", 7), ("rebar", 7), ("pipe", 7), ("nosecone", 7), ("hazard", 7), ("panel", 7), ("crane", 7), ("spindle", 7),
    ("concrete", 2), ("cliff", 2), ("seawall", 2), ("massive", 2), ("floor", 2), ("block", 2), ("chunks", 2),
)
# Stone: the default floor type. FIREFIGHT loads only the stone and water sounds of its host
# (level.c footstep_preload_surfaces).
H2_FOOT_DEFAULT = 2


def h2_foot_material(shader):
    """CE material type of a Halo 2 collision shader name: the type of the first rule key
    found in its leaf name (H2_FOOT_RULES), else H2_FOOT_DEFAULT."""
    leaf = (shader or "").split(chr(92))[-1].lower()
    for key, mat in H2_FOOT_RULES:
        if key in leaf:
            return cc.MATERIAL_NONE if mat is None else mat
    return H2_FOOT_DEFAULT


def h2_foot_types(shaders):
    """Footstep type of each collision shader of an arena, then one more entry for a level
    surface with no shader (raw index -1). h2_collision.py gives such a surface the index one
    past the shader list, so that last entry is its type."""
    return [h2_foot_material(s) for s in shaders] + [H2_FOOT_DEFAULT]


def compact_foot_types(types, surf):
    """(types, surf) with equal footstep types sharing one entry. The .dcm keeps a surface's
    material in 6 bits (0..62), and an arena can name more shaders than that (Headlong has 64).
    Every surface keeps its footstep type; only the index into the list changes."""
    table = []
    for kind in types:
        if kind not in table:
            table.append(kind)
    index = [table.index(kind) for kind in types]
    rows = [row if row[4] < 0 else (*row[:4], index[row[4]]) for row in surf]
    return table, rows


DESTRUCTIBLE_PROPS = {"waterworks": ("fusion_coil",)}   # arena -> the crates a match can destroy: left out of the level collision, an object collision entry each


PROP_MAGIC = b"DCPR"
PROP_VERSION = 1
PROP_ROW = "<I f I 5f I"   # model tag, maximum body, hull material, blast falloff cutoff lower lo hi, blast flags
HLMT_DEATH_DAMAGE = 0x3B4   # hlmt: the damage effect (jpt!) a destroyed object plays, read from the fusion coil's tag
JPT_GROUP = b"!tpj"
BLOC_MODEL = 0x38


def prop_row(mp, tag_path, model_tag):
    """One DCPR row: the prop's body vitality and hull material (its hlmt damage info) and the damage effect
    it plays when destroyed. The hull material is the turret column of the damage rows, so the prop's armor
    type must be the turret's."""
    import h2_vehicle as h2v
    import h2_weapon as h2w
    import mp_h2_weapons as mph
    hlmt_name = mp.ref_name(mp.u32(mp.tag_offset("bloc", tag_path) + BLOC_MODEL))
    hlmt = mp.tag_offset("hlmt", hlmt_name)
    count, info = mp.block(hlmt, h2w.HLMT_DAMAGE_INFO)
    if count < 1:
        raise ValueError(f"{hlmt_name}: no damage info")
    body = struct.unpack_from("<f", mp.m, info + h2w.DAMAGE_BODY)[0]
    armor = next((a for n, a, _b in h2w.global_materials(mp) if n == mp.sid(mp.u32(info + h2v.DAMAGE_MATERIAL))), None)
    turret = h2v.hull_armor(mp, h2v.TURRET)[1]
    if armor != turret:
        raise ValueError(f"{hlmt_name}: armor {armor} is not the turret's {turret}")
    if mp.m[hlmt + HLMT_DEATH_DAMAGE - 4:hlmt + HLMT_DEATH_DAMAGE] != JPT_GROUP:
        raise ValueError(f"{hlmt_name}: no death damage effect at +{HLMT_DEATH_DAMAGE:#x}")
    blast = h2w.read_damage_effect(mp, mp.ref_name(mp.u32(hlmt + HLMT_DEATH_DAMAGE)), h2w.damage_table(mp))
    return struct.pack(PROP_ROW, model_tag, body, mph.MAT_TURRET_HULL, blast["radius_lower"], blast["radius"],
                       blast["damage_min"], blast["damage_lower"], blast["damage_upper"], blast["flags"])


def destructible_files(mp, short, report):
    """(objcoll pak, objfeat pak, DCPR rows, info) for the destructible props of arena `short`, or None: one model row per prop model,
    its solid as the object collision of the placed scenery (convert_object_collision.py's formats), so a match can hide a destroyed
    prop's solid. report: h2_props.build's report, whose per_model rows give each model's tag."""
    names = DESTRUCTIBLE_PROPS.get(short)
    if not names or not report:
        return None
    import convert_object_collision as cobj
    models, rows, prop_rows = [], {}, []
    for label, row in report["per_model"].items():
        base = label.split(BS)[-1].split(" ")[0]
        if base not in names:
            continue
        tag = int(row["tag"], 16)
        tags = next((p["tag"] for p in h2o.placements(mp) if p["tag"].split(BS)[-1] == base), None)
        tables = h2o.collision_tables(mp, tags)
        if len(tables) != 1:
            raise ValueError(f"{short}: {base} has {len(tables)} collision bsps, the object entry holds one")
        blob = h2c.pack(tables[0])
        dcc, nodes, _planes = cc.convert_bsp(blob, 0)
        points = [v[:3] for v in tables[0]["vert"]]
        lo = [min(p[k] for p in points) for k in range(3)]
        hi = [max(p[k] for p in points) for k in range(3)]
        dcm = cobj.object_features(blob, 0)
        identity = [[1.0, 0.0, 0.0, 0.0], [0.0, 1.0, 0.0, 0.0], [0.0, 0.0, 1.0, 0.0]]
        models.append((tag, [(identity, dcc, dcm)], lo, hi))
        prop_rows.append(prop_row(mp, tags, tag))
        rows[base] = dict(tag=hex(tag), nodes=nodes, dcc_bytes=len(dcc), dcm_bytes=len(dcm), lo=lo, hi=hi)
    if not models:
        return None
    props = PROP_MAGIC + struct.pack("<II", PROP_VERSION, len(prop_rows)) + b"".join(prop_rows)
    return cobj.build_pak(models), cobj.build_feature_pak(models), props, rows


def collision_files(b, instances=True, phys=b"", extra=(), foot_map=None):
    """(.dcc bytes, .dcm bytes, report): the level collision with the placed instances merged
    in (h2_collision.py), through convert_collision.py's DCCB v4 writer (two-sided sheets) and
    collision_features.py's DCMF writer. With foot_map (the arena's short name) each floor gets
    its footstep type from its shader name (h2_foot_types). Without it every surface is NONE:
    the .dcm always, and the tests."""
    named = foot_map is not None
    # The level's surface material indices, for h2_foot_types below. The .dcm sees -1.
    h2c.SURFACE_MATERIALS = named
    try:
        t, stats = h2c.merged_tables(b, instances, extra)
    finally:
        h2c.SURFACE_MATERIALS = False
    types = h2_foot_types(b.coll_shaders) if named else [cc.MATERIAL_NONE]
    if len(types) > cf.MAT_NONE:
        types, t["surf"] = compact_foot_types(types, t["surf"])
    blob = h2c.pack(t)
    dcc, nodes, planes = cc.convert_bsp(blob, 0, types, {})
    bsp = cf.Bsp(blob, 0)
    dcm, info = cf.encode(cf.build_model(bsp), len(bsp.n3), len(bsp.pl), phys)
    return dcc, dcm, dict(merge=stats, nodes=nodes, planes=planes, surfaces=len(t["surf"]), leaves=len(t["leaf"]), dcc_bytes=len(dcc), dcm_bytes=len(dcm),
                          dcm_sizes=info["sizes"], instances_merged=instances, objects_merged=len(extra))


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("map")
    ap.add_argument("--bsp", type=int, default=0)
    ap.add_argument("--out", required=True)
    ap.add_argument("--obj", action="store_true")
    ap.add_argument("--no-textures", action="store_true", help="geometry only: every material without a bitmap")
    ap.add_argument("--limit", type=int, default=TEXTURE_LIMIT, help="texture side cap in pixels (the campaign's 128)")
    ap.add_argument("--lm-gain", type=float, default=LM_GAIN, help="lightmap to vertex colour gain")
    ap.add_argument("--objects", action="store_true", help="ALSO write the variant with the scenario's scenery, machines and crates (h2_objects.py): <short>.objects.{dcb,dco,dcn,h2bm}; the plain files stay")
    ap.add_argument("--no-collision", action="store_true", help="skip <short>.dcc / <short>.dcm")
    ap.add_argument("--no-instances", action="store_true", help="level collision only, the placed instances left out")
    ap.add_argument("--phys-from", help="a host map's .dcm whose biped physics section the new .dcm carries")
    ap.add_argument("--tag-base", type=int, default=None, help="first synthetic bitmaps.pak tag id (default: the map's own TAG_BASES block, else TAG_BASE)")
    a = ap.parse_args(argv)
    mp = h2bsp.open_map(a.map)
    b = h2bsp.Bsp(mp, a.bsp)
    short = b.name.split("\\")[-1]
    short = SHORT_NAMES.get(short, short)
    if a.tag_base is None:
        a.tag_base = TAG_BASES.get(short, TAG_BASE)
    blob, owners, cones, meta, obj, tex = convert(b, mp, a.obj, not a.no_textures, a.limit, a.tag_base, a.lm_gain, False, h2lc.applies(short))
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    (out / f"{short}.dcb").write_bytes(blob)
    (out / f"{short}.dco").write_bytes(cb.pack_owners(owners))
    (out / f"{short}.dcn").write_bytes(cb.pack_cones(cones))
    if tex:
        (out / f"{short}.h2bm").write_bytes(tex)   # DCBM pak of the Halo 2 textures only (tag ids from --tag-base); P5 merges it into the host's bitmaps.pak
    if a.objects:   # the variant a build stages with H2_OBJECTS=1 (build_map.py stage_h2_arenas): the same level plus its placed objects, its own texture pak
        blob2, owners2, cones2, meta2, _o2, tex2 = convert(b, mp, False, not a.no_textures, a.limit, a.tag_base, a.lm_gain, True, h2lc.applies(short))
        (out / f"{short}.objects.dcb").write_bytes(blob2)
        (out / f"{short}.objects.dco").write_bytes(cb.pack_owners(owners2))
        (out / f"{short}.objects.dcn").write_bytes(cb.pack_cones(cones2))
        if tex2:
            (out / f"{short}.objects.h2bm").write_bytes(tex2)
        props = PROPS_BUILT.get("report")
        if props is not None:   # h2_props.py: the prop models (merged into the host's models.pak at staging) and the .pl rows
            (out / f"{short}.objects.props.pak").write_bytes(PROPS_BUILT["archive"])
            (out / f"{short}.objects.pl").write_bytes(PROPS_BUILT["pl"])
            (out / f"{short}.objects.spin").write_bytes(PROPS_BUILT["spin"])
            gate_file = out / f"{short}.objects.gate"   # h2_gate.py (#569): the gate's 'DCGT' table, only for an arena with a gate
            if PROPS_BUILT["gate"]:
                gate_file.write_bytes(PROPS_BUILT["gate"])
            else:
                gate_file.unlink(missing_ok=True)
        meta["with_objects"] = dict(triangles=meta2["triangles"], vertices=meta2["vertices"], chunks=meta2["chunks"], bytes=len(blob2), textures=meta2["textures"],
                                    texture_bytes=meta2["texture_bytes"], objects=meta2["objects"], props=props,
                                    prop_cut=dict(version=h2lc.PROP_VERSION, share_aimed=h2lc.PROP_SHARE,
                                                  models=props["per_model"] if props else meta2["objects"].get("prop_cut", {})) if PROP_CUT else None)
        meta["with_objects"]["cut_out_copies_dropped"] = meta2["cut_out_copies_dropped"]
        if not a.no_collision:   # the variant's collision: the same level plus the solids of its scenery and crates
            dcc2, dcm2, rep2 = collision_files(b, not a.no_instances, host_phys(a.phys_from) if a.phys_from else b"",
                                              object_collision(mp, skip=DESTRUCTIBLE_PROPS.get(short, ())), foot_map=short)
            (out / f"{short}.objects.dcc").write_bytes(dcc2)
            (out / f"{short}.objects.dcm").write_bytes(dcm2)
            meta["with_objects"]["collision"] = rep2
            solids = destructible_files(mp, short, PROPS_BUILT.get("report"))
            for ext, data in (("objcoll", solids[0] if solids else None), ("objfeat", solids[1] if solids else None),
                              ("props", solids[2] if solids else None)):
                target = out / f"{short}.objects.{ext}"
                if data:
                    target.write_bytes(data)
                else:
                    target.unlink(missing_ok=True)
            if solids:
                meta["with_objects"]["destructible_solids"] = solids[3]
                print(f"  destructible solids: {len(solids[0])} B objcoll, {len(solids[1])} B objfeat, {len(solids[2])} B props, "
                      f"{', '.join(solids[3])}")
            print(f"  objects collision: .dcc {len(dcc2) / 1024:.0f} KB, .dcm {len(dcm2) / 1024:.0f} KB, {rep2['objects_merged']} object solids merged")
        print(f"  objects variant: {meta2['triangles']} tris, {len(blob2) / 1048576:.2f} MB dcb, {meta2['textures']} textures {meta2['texture_bytes'] / 1048576:.2f} MB, "
              + (f"props as objects: {props['models']} models {props['model_bytes'] / 1024:.0f} KB, {props['placements']} placements" if props else f"placed {meta2['objects']['placed']}"))
    if not a.no_collision:
        dcc, dcm, rep_ = collision_files(b, not a.no_instances, host_phys(a.phys_from) if a.phys_from else b"", foot_map=short)
        (out / f"{short}.dcc").write_bytes(dcc)
        (out / f"{short}.dcm").write_bytes(dcm)
        meta["collision"] = rep_
        print(f"  collision: .dcc {len(dcc) / 1024:.0f} KB, .dcm {len(dcm) / 1024:.0f} KB, {rep_['nodes']} nodes, {rep_['surfaces']} surfaces, instances merged {rep_['merge']['instances']}")
    (out / f"{short}.h2b.json").write_text(json.dumps(meta, indent=1))
    if obj:
        (out / f"{short}.obj").write_text(obj)
    print(f"{short}: {meta['triangles']} tris, {meta['vertices']} verts, {meta['chunks']} chunks, {meta['clusters']} clusters, "
          f"{len(meta['materials'])} materials, {meta['textures']} textures {meta['texture_bytes'] / 1048576:.2f} MB, {len(blob) / 1048576:.2f} MB dcb")


if __name__ == "__main__":
    main()
