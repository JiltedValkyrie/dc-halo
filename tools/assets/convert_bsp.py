#!/usr/bin/env python3
"""Convert scenario_structure_bsp tags to Dreamcast-ready render chunks ('DCBS').

  python tools/assets/convert_bsp.py [--map a10] [--obj] [--ratio 1] [--lm-gain 1.0] [--split-depth 2] [--no-import]

Output: assets_build/<map>/bsp/<bsp name>.dcb  (+ .obj preview with --obj) and bsp/bsp_index.json; LIGHTMAP_LAYER BSPs also
bsp/<bsp name>.dlu (pack_lmuv: the per-vertex lightmap uv of the per-pixel lightmap layer, src/lmlayer.h)

Layout (little endian, every section 32-byte aligned):
  header 128B: 'DCBS', version u32=6 (3: triangles wound front = (b-a)x(c-a) along the surface normal, see orient();
              4: indices are strips; 5: detail_layers side blob; 6: world_env side blob), counts: materials, clusters, chunks, vertices, indices,
              portals, portal_verts (7 x u32), bounds min xyz max xyz (6 x f32), lightmap_bitmap_tag_index u32, 7 section offsets u32
              (materials, clusters, chunks, vertices, indices, portals, portal_verts),
              start position xyz f32 + yaw f32 (player start inside this BSP, else centre of cluster 0),
              @108 detail_layers offset u32, @112 detail_layers count u32 (= materials; both 0 in v2-4 files),
              @116 world_env offset u32, @120 world_env count u32 (= materials; v6), reserved
  v7 (only when a material's texture animates, texanim.bsp_table; every other BSP stays v6 byte for byte): the header is 160 B, @0..@127 as v6,
              @128 texanim offset u32, @132 texanim count u32 (records), @136..159 zero; the table is the last section, 32 B aligned:
              80 B records (texanim.RECORD = src/texanim.h texanim_rec_t), the material index in each record's first u16.
  material 16B : shader_tag_index u32, lightmap_index s16 (index into the lightmap bitmap's data list, -1 none), flags u16,
                 base_bitmap_tag_index u32 (0xFFFFFFFF none), kind u16 (0 opaque, 1 alpha, 2 additive, 3 punch-through, 4 glass, 5 multiply),
                 two_sided u16 (1: drawn without back-face culling)
  (tag indices = indices into tagindex.bin, the same ids used by bitmaps.pak / tags.pak / models.pak)
  cluster  32B : first_chunk u32, chunk_count u32, first_portal u32, portal_count u32, sky s16, fog s16, sound_env s16, bg_sound s16, reserved 8
  chunk    48B : cluster u16, material u16, first_index u32, index_count u32, first_vertex u32, vertex_count u32, aabb min/max 6 x f32
  vertex   32B : x y z (f32), u v (f32), oct_normal_x oct_normal_y (f32; v6; old lightmap_u/v), argb u32 (the lightmap
                 sampled per vertex = baked lighting, ready for the PVR vertex colour)  -- the PVR 32-byte vertex slot
  Chunks keep Halo's own triangles (as halo-64 does: --ratio < 1 decimates with quadric edge collapse, but MeshLab's collapses
  leave stretched texture slivers) and are lit per vertex, so no lightmap texture or second pass is needed at runtime.
  Level triangles are split where the lightmap changes across them (halo-64 split_by_lightmap, --split-depth, 0 = off), so
  vertex colour can follow shadow edges.
  index    u16 strips, relative to the chunk's first_vertex: per strip its length n then n vertex indices; triangle k of a strip is
           (s[k], s[k+1], s[k+2]), every other one turned round (s[k+1], s[k], s[k+2]) (halo-64 triangle_strips); index_count
           counts every u16 including the lengths
  portal   28B : front s16, back s16, first_vert u32, vert_count u32, centroid 3 x f32, reserved 4
  portal vertex 12B: x y z
  detail_layers 40B per material (same order as the material table; a side blob so material stays 16 B for the runtime alias,
                 refresh_materials.py and mapeditor/formats.py): 2 layers x 20 B
                 {bitmap_tag u32 (0xFFFFFFFF none), scale_u f32, scale_v f32, far_sq f32, func u32}
                 layer 0 = primary or secondary detail map, layer 1 = micro detail map (OpenCE rasterizer_xbox_environment.c
                 _rasterizer_environment_diffuse_texture_draw: t1 primary, t2 secondary, t3 micro over t0 base). Only senv kind 0.
                 detail uv = base uv * (scale_u, scale_v); scale already holds the tag scale times the 'rescale detail maps' factor
                 base_size / detail_size per axis (original Xbox sizes).
                 func = OpenCE detail map function enum value, kept 1:1:
                   DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY 0  C = 2*C*D   (PVR blend DESTCOLOR/SRCCOLOR)
                   DETAIL_FUNC_MULTIPLY               1  C = C*D     (PVR blend DESTCOLOR/ZERO)
                   (2 double biased add has no PVR blend: such a layer is stored as none.)
                 far_sq = squared world-unit distance past which the layer samples only its fully grey (faded) mip, i.e. draws
                 nothing visible for func 0; DETAIL_FAR_UNLIMITED (3.4e38) when no grey mip is reached or func 1 (grey is not
                 neutral under multiply). Compare against the eye-to-chunk squared distance (world units).
  world_env 40B per material: cube bitmap tag u32 (0xFFFFFFFF none), perpendicular tint rgb, parallel tint rgb,
                 perpendicular / parallel brightness, flags u32. OpenCE senv bumped-cube shader inputs; the runtime uses its
                 stored vertex normal for the PVR sphere-map reflection pass.
                 A row with flags bit 2 (SURF_ROW) is a scrolling surf material (surf_scroll): the cube field is none, perpendicular
                 rgb = layer A u/v speed and layer B u speed, parallel r = layer B v speed (texture repeats per second, OpenCE `slide`
                 = scale / period); its vertices carry the mask in the argb alpha byte and the mask luma in rgb.
                 A row with flags bit 3 (GLASS_ROW) is a glass material (glass_env_row, any kind): cube = the reflection cube (bit 0 set when it
                 can be baked), perpendicular / parallel tints and brightness = OpenCE's view tints and their alphas, bit 4 (GLASS_TINT_ROW) = the
                 tint pass, its colour rgb888 in bits 8..31.
World units are Halo world units (1 wu = 10 feet); the engine scales."""
import json
import math
import re
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_bitmaps as cbm  # noqa: E402
import env_reflect as er  # noqa: E402
import reflection_materials as rm  # noqa: E402  (per material reflection opt-out chosen in the map editor)
import halotags as ht  # noqa: E402
import torch_bump  # noqa: E402  (F-TORCH-BUMP-B40: the maps and bump maps of the live normal map; always on since 2026-12-02)
import import_3d as i3  # noqa: E402  (hand-decimated chunks from import/3d)
import decimate as decimate_mod  # noqa: E402  (quadric edge collapse, from halo-64)
import texanim as ta  # noqa: E402  (shader texture animation records, DCBS v7: CE fidelity Phase C)

RATIO = 1.0       # fraction of triangles kept per chunk (1: Halo's own triangles, as halo-64; < 1 decimates)
# Keep source room topology. Independent free-boundary collapses open the room
# shell and stretch UVs; submission limits must not change authored geometry.
# Explicit --ratio remains available for asset experiments with locked borders.
# The Pillar of Autumn exterior (a10_space, the opening cutscene's first scene): seen from far off, and its 7812 triangles were 11300 after
# the lightmap split. 2026-10-18: no split there, and halo-64's quadric decimator (tools/assets/decimate.py, the one
# convert_models uses; not MeshLab, whose collapses left texture slivers) down to 60% per chunk. Chunk outlines are locked (no cracks).
BSP_RATIO = {"a10_space": 0.4}
# #200 (F-POA-REGISTRY): the collapse above took the PILLAR OF AUTUMN lettering away (its two plates are isolated 4 triangle quads, a flat
# quad costs the quadric nothing, so they collapsed to 0 triangles and the BSP had no surface drawing poa-registry). A shader named here keeps
# its source triangles through the collapse (the collapse still runs over them, so every other chunk's triangles stay byte for byte).
DECIMATE_KEEP = {"scenery\\vehicles\\poa\\shaders\\poa-registry"}
# b22 boot: the kept plates sit coplanar on the hull and z-fought. Their vertices lift off the hull along their own normal (0.01 wu, 3 cm; finer
# than the depth steps out to the far end of the scene): no extra triangles, no extra memory.
DECIMATE_KEEP_LIFT = 0.01
HALO64_DECIMATE = {"a10_space"}   # BSPs decimated with halo-64's collapse instead of MeshLab, one collapse per cluster over all its materials
# (decimate_cluster_halo64). History (2026-10-18): per material with unlocked edges 12390 -> 5543 was a "triangle disaster" on the maintainer's
# boot; per material locked only 8147; per cluster locked 7394 (the BSP's open edges, texture seams and fold checks are the floor: a lower
# ratio gives the same 7394). No cracks: only the cluster outline is locked and material borders weld.
USE_HALO64 = False                # main sets it per BSP
# With the open edges locked (decimate.py's default: a material boundary or chunk outline never moves) a10_space only went 8871 -> 8147;
# unlocked it is 5543 (12390 before this change). Unlocked edges can open hairline gaps where two materials meet: the user judges the
# exterior shot, and removing the name here relocks it.
HALO64_UNLOCK = set()
LOCK_OPEN = True                  # main sets it per BSP
FREE_BOUNDARY = set()
PRESERVE_BOUNDARY = True
QUALITY = 0.6     # MeshLab qualitythr: higher rejects collapses that create thin triangles
CELL_MIN_TRIS = 48  # subcluster cells with fewer triangles merge into their nearest neighbour (cell_partition)
WATER_MAX_EDGE = 64.0   # wu: longest edge of a swat water triangle after subdivide_long_edges (0 = Halo's own triangles); see PERF_NOTES
CELL_MAX_EXTENT = 32.0 # wu: a cell whose box is longer cuts in two at the median centroid on its longest axis (split_large_cells)
LM_GAIN = 1.6     # lightmap -> vertex colour gain (--lm-gain)
CAPTURE = None    # optional callable(ci, mi, mat, v, idx) seeing every undecimated chunk (tools/assets/export_3d.py)
REFLECT_SHORT = ""   # the BSP short being converted (main)
REFLECT = None    # reflection_materials.Session of the run (main), None: no opt-out and no catalog
OVERRIDE = {}     # (cluster, material) -> callable(v, idx) -> (v, idx): hand-decimated replacement (import/3d, see import_3d.py)


_ALPHA_CUTS = {}


def alpha_cuts(tag):
    """Whether a bitmap's base level has texels the Xbox alpha test drops (alpha <= 0x7F)."""
    key = (id(tag.m), tag.index)
    if key not in _ALPHA_CUTS:
        bds = tag.node["bitmap data"]
        img = cbm.decode(tag.m, bds[0]) if bds else None
        _ALPHA_CUTS[key] = img is not None and bool((np.asarray(img)[..., 3] <= 0x7F).any())
    return _ALPHA_CUTS[key]


SKY_A10 = ("sky\\space\\", "sky\\sky_x10\\")   # a10's space backdrop is drawn by level.c from its own bitmaps and layer scales (a10_space), not from the shader stages
# d40 x70 (X5, Lead ruling 2026-11-05, option A): the space shader's star mask (map 0, multiply) cannot be baked into a composite (4096 x 2560), so the mask is left out as on a10 and the
# shader draws two additive layers: the stars (map 1, 16 x 10) and the nebula (map 2, 1 x 1).  Only the maps of SKY_SPLIT_MAPS; every other map (a10, carousel, boardingaction) keeps SKY_A10 out
# of the stage rule, so their bytes do not move.  BUILD_MAP is set by the converter's main (convert_models.py); unset, nothing is split.
SKY_SPLIT_MAPS = frozenset({"d40"})
SKY_SPACE_SHADER = "sky\\sky_x10\\shaders\\space"
BUILD_MAP = ""


class SkyPick:
    """A shader seen through one of its stages: sky_stage answers with that stage (the stars layer of the split space shader)."""
    def __init__(self, shader, stage):
        self._shader = shader
        self.sky_pick = stage

    def __getattr__(self, name):
        return getattr(self._shader, name)


def sky_space_split(shader):
    """True for the space shader of a map in SKY_SPLIT_MAPS with its three maps (star mask, stars, nebula)."""
    path = getattr(shader, "path", None) or ""
    tag = getattr(shader, "tag", None)
    if BUILD_MAP not in SKY_SPLIT_MAPS or path != SKY_SPACE_SHADER or getattr(shader, "cls", None) != "schi" or not tag:
        return False
    return len(tag.node["maps"]) == 3 and all(m["map"] for m in tag.node["maps"])


def sky_extra_picks(shader):
    """The stage indices a shader draws as parts of its own besides the one sky_stage names: the stars layer of the split space shader, else none."""
    return (1,) if sky_space_split(shader) and getattr(shader, "sky_pick", None) is None else ()


def sky_stage(shader):
    """(stage index, map u scale, map v scale) of the stage that carries the picture of a multi-map sky shader, else None.
    OpenCE shader_transparent_chicago_preprocessor.c :162-198: map N's colour and alpha function feed stage N + 1, and the last map is the stage the
    result is read from. A sky's first maps are masks and noise that only modulate it: b30's `clouds puffy light` is `cloud mask` (multiply) then the
    cloud picture, `sky clear blue` is `detail star twinkle` (multiply), `stars` (add), then the blue sky. A single pass draws the last map, with
    its map scale; the earlier maps (the mask's soft edge, the stars, the scroll) are not reproduced (docs/MAPS.md departure 5)."""
    path = getattr(shader, "path", None) or ""
    if not shader or not getattr(shader, "tag", None) or getattr(shader, "cls", None) not in ("schi", "scex") or \
            not path.startswith("sky\\") or (path.startswith(SKY_A10) and not sky_space_split(shader)):   # not a sotr: its second map is a detail (a50 `desert_night` + `detail ground`), not a stage
        return None
    n = shader.tag.node
    maps = (n["maps 4 stage"] or n["maps 2 stage"]) if shader.cls == "scex" else n["maps"]
    if len(maps) < 2 or not maps[-1]["map"] or n["first map type"] != "2d map":   # a reflection (the water) keeps its own rule in base_map
        return None
    pick = getattr(shader, "sky_pick", None)
    last = maps[-1] if pick is None else maps[pick]
    return (len(maps) - 1 if pick is None else pick), float(last["map u scale"] or 1.0), float(last["map v scale"] or 1.0)


SKY_COMPOSITE_BASE = 0x80   # bitmaps.pak data index of a sky cloud composite = this + the picture's map scale; the DCMD shader's base tag carries it in bits 16..23 (and the slide period in 24..31)


def sky_composite(shader):
    """(picture tag, mask tag, scale, data index) of a sky cloud shader, else None: two maps, the first a `multiply` / `multiply` mask at scale 1 (b30
    `clouds puffy light` = `cloud mask` x `clouds puffy light`, d40's `clouds doom tiled`), the second the picture tiled `scale` times. The mask is the
    cloud COVER (a white map whose alpha is the swirl), the picture a tile of cloud: the product is a vortex of cloud with clear sky between, and the
    one-texture PVR cannot multiply two maps, so tools/assets/sky_clouds.py bakes the product once (mask alpha x the tiled picture) and the sky draws that."""
    stage = sky_stage(shader)
    if not stage or shader.cls != "schi":
        return None
    maps = shader.tag.node["maps"]
    first, last = maps[0], maps[-1]
    scale = stage[1]
    if len(maps) != 2 or not first["map"] or first["color function"] != "multiply" or first["alpha function"] != "multiply":
        return None
    if float(first["map u scale"] or 1.0) != 1.0 or float(first["map v scale"] or 1.0) != 1.0 or scale != stage[2] or scale != int(scale) or not 1 <= scale <= 64:
        return None
    return last["map"].tag, first["map"].tag, int(scale), SKY_COMPOSITE_BASE + int(scale)


def sky_dome_opaque(shader):
    """A sky dome drawn opaque: OpenCE takes its alpha from map 0, not from the picture map the port draws. shader_transparent_chicago_preprocessor.c: stage 0 alpha = map 0 (0x18200000),
    alpha function `current` keeps r0 (combiner table entry 0, 0x1c200000), so `sky clear blue` (Blood Gulch and every clear afternoon map) has the star map's alpha, 255. Its blue map carries
    the cloud cover in alpha, and drawn blended that let the fog colour clear (rasterizer_xbox.c, render_sky.c) through as a bright patch. True only when the picture's alpha is not solid,
    so skies that already look right keep their kind."""
    stage = sky_stage(shader)
    is_pc = bool(getattr(getattr(getattr(shader, "tag", None), "m", None), "is_pc", False))
    if not stage or sky_composite(shader) or not (shader.cls == "schi" or (is_pc and shader.cls == "scex")):
        return False
    n = shader.tag.node
    maps = (n["maps 4 stage"] or n["maps 2 stage"]) if shader.cls == "scex" else n["maps"]
    flags_key = "shader transparent chicago extended flags" if shader.cls == "scex" else "shader transparent chicago flags"
    if not maps or n["framebuffer blend function"] != "alpha blend" or n[flags_key] & 1 or any(str(mp["alpha function"]) != "current" for mp in maps):
        return False
    first, last = maps[0]["map"], maps[-1]["map"]
    if not first or not hasattr(first.tag, "m") or not hasattr(last.tag, "m"):
        return False
    return _alpha_min(first.tag) == 255 and _alpha_min(last.tag) < 255


def _alpha_min(tag):
    bds = tag.node["bitmap data"]
    img = cbm.decode(tag.m, bds[0]) if bds else None
    return 255 if img is None else int(np.asarray(img.convert("RGBA"))[..., 3].min())


def sky_composite_period(shader):
    """Seconds one repeat of a cloud picture's u slide takes (OpenCE `slide`: the picture moves 1 / period of its tile per second), 1..255 whole
    seconds, else 0 (none, v slide, a rotation, or not whole seconds). b30's `clouds puffy light`: 30. The DCMD shader's base tag carries it in
    bits 24..31 (level.c gsky_load); the baked composite (tools/assets/sky_clouds.py) holds the picture `scale` times over its uv, so level.c
    slides the whole composite 1 / (period x scale) of its width per second. Dreamcast departure: OpenCE slides the picture under a fixed cover
    mask, here the mask drifts with it (the composite's edge alpha is 0 on all four sides, so its wrap shows no seam)."""
    if not sky_composite(shader):
        return 0
    speed = _slide_speed(shader.tag.node["maps"][-1])
    if not speed or speed[1] != 0.0 or speed[0] <= 0.0:
        return 0
    period = 1.0 / speed[0]
    whole = int(round(period))
    return whole if 1 <= whole <= 255 and abs(period - whole) < 1e-3 else 0


def sky_uv_scale(shader):
    """The (u, v) scale to fold into a sky shader's uv: its stage's map scale, 1 when sky_composite pre-tiled it. None: not a sky stage."""
    stage = sky_stage(shader)
    if not stage:
        return None
    return (1.0, 1.0) if sky_composite(shader) else stage[1:]


def _slide_speed(mp):
    """(u, v) repeats per second of a map's `slide` animation (OpenCE shader_texture_animation_evaluate: frac((phase + t) / period) x scale),
    None when an axis uses another function or is driven by an object function. A rotation is not a slide."""
    def get(key, default):
        return mp[key] if key in mp else default
    out = []
    for axis in ("u", "v"):
        fn = str(get(f"{axis} animation function", "one"))
        source = str(get(f"{axis} animation source", "none"))
        if fn == "one" and source == "none":
            out.append(0.0)
        elif fn == "slide" and source == "none":
            period = float(get(f"{axis} animation period", 1.0)) or 1.0
            out.append(float(get(f"{axis} animation scale", 1.0)) / period)
        else:
            return None
    if str(get("rotation animation function", "one")) != "one" or float(get("map rotation", 0.0) or 0.0) != 0.0:
        return None
    return tuple(out)


def _chicago_maps(shader):
    n = shader.tag.node
    if shader.cls == "scex":
        return list(n["maps 4 stage"] or n["maps 2 stage"])
    return list(n["maps"])


def surf_scroll(shader):
    """(picture tag, mask tag, layer A (du, dv), layer B (du, dv)) of a level surf shader, else None. b30's `waves` is a `shader transparent
    generic` (Xbox) or `shader transparent chicago extended` (PC Death Island) of four maps: a static soft mask (map 0), the wave picture
    twice with different slides (maps 1 and 2) and a fine detail."""
    if not shader or not getattr(shader, "tag", None) or getattr(shader, "cls", None) not in ("sotr", "scex"):
        return None
    if not (getattr(shader, "path", None) or "").startswith("levels\\"):
        return None
    n = shader.tag.node
    maps = _chicago_maps(shader) if shader.cls == "scex" else list(n["maps"])
    if n["first map type"] != "2d map" or len(maps) < 3:
        return None
    if shader.cls == "scex" and str(maps[1].get("color function", "")) == "double multiply":
        return None  # waterfall/stream goes through river_flow instead
    mask, a, b = maps[0], maps[1], maps[2]
    if not mask["map"] or not a["map"] or not b["map"] or a["map"].tag.index != b["map"].tag.index:
        return None
    if _slide_speed(mask) != (0.0, 0.0):
        return None
    sa, sb = _slide_speed(a), _slide_speed(b)
    if sa is None or sb is None or sa == (0.0, 0.0):
        return None
    return a["map"].tag, mask["map"].tag, sa, sb


def surf_vertices(m, V, chunks, mats):
    """Per vertex alpha (uint8) for the surf materials, and their rgb scaled to the mask luma: V[:, 7:10] is edited in place."""
    alpha = np.full(len(V), 255, np.uint8)
    cache = {}
    for c in chunks:
        sc = mats[c["material"]].get("surf")
        if not sc:
            continue
        mask = sc[1]
        if mask.index not in cache:
            bds = mask.node["bitmap data"]
            cache[mask.index] = np.asarray(cbm.decode(m, bds[0])).astype(np.float32) / 255.0 if bds else None
        img = cache[mask.index]
        if img is None:
            continue
        s = slice(c["first_vertex"], c["first_vertex"] + c["vertex_count"])
        h, w = img.shape[:2]
        x = (V[s, 3] % 1.0) * w - 0.5   # the mask tiles (OpenCE map scale 1, wrap): bilinear with wrap
        y = (V[s, 4] % 1.0) * h - 0.5
        x0, y0 = np.floor(x).astype(int), np.floor(y).astype(int)
        fx, fy = (x - x0)[:, None], (y - y0)[:, None]
        x0, y0, x1, y1 = x0 % w, y0 % h, (x0 + 1) % w, (y0 + 1) % h
        t = (img[y0, x0] * (1 - fx) * (1 - fy) + img[y0, x1] * fx * (1 - fy) + img[y1, x0] * (1 - fx) * fy + img[y1, x1] * fx * fy)
        alpha[s] = np.clip(np.rint(t[:, 3] * 255.0), 0, 255).astype(np.uint8)
        V[s, 7:10] *= t[:, :3].mean(1)[:, None]
    return alpha


CHICAGO_MAP_ALPHA_REPLICATE = 2   # shader transparent chicago map flags: 1 unfiltered, 2 alpha replicate (a30 waterfalla_mask / waterfallc_mask), ...
FLOW_MAX_EDGE = 8.0   # wu: longest edge of a flowing triangle after subdivide_long_edges (0 = Halo's own triangles). The shape's alpha is sampled per vertex: 8 wu adds ~2% tris on a30 (4 wu: ~9%, a finer silhouette)
COINCIDENT_NUDGE = 0.05   # wu: how far a coincident water / flow sheet is lifted along its normal (nudge_coincident_sheets)
# #449 (2026-11-19, all images; DEPARTURE: OpenCE draws the shape's alpha as it is, its own tint, and both sheets). Maps not listed keep their bytes.
FLOW_ALPHA_SCALE = {"a30": 0.5}        # x the shape's alpha of a flowing sheet (flow_vertices): the rivers and waterfalls read "practically opaque"
FLOW_TINT_LIFT = {"a30": 0.5}          # the shape's tint toward white (0 = the shape's own, 1 = the picture's texel colour alone): a30_b's river tint is mean 29, 54, 76
FLOW_DROP_WATER_UNDER = frozenset({"a30"})   # the swat water sheet coincident with a flowing sheet is not drawn ("pick one": a30_a's start river, 0.019 wu under its flow sheet)
FLOW_MAP = ""   # the map being converted (main sets it; BUILD_MAP is convert_models' and stays unset here, so d40's sky split does not move)


def flow_base(shader):
    """(shape bitmap tag, picture u scale, picture v scale, alpha replicate) of a flowing river / waterfall / coolant material (river_flow), else None.
    The shape is map 0 (OpenCE chicago: the shape's alpha is the framebuffer alpha); the picture is map 1, the material's texture. alpha replicate: the shape map's
    chicago map flag bit 1 (a30's waterfall masks): OpenCE then reads the map's ALPHA into every colour channel (shader_transparent_chicago_preprocessor.c)."""
    flow = river_flow(shader)
    if not flow:
        return None
    (_, su, sv, _, _), _ = flow
    first = _chicago_maps(shader)[0]
    return first["map"].tag, su, sv, bool(int(first.get("flags") or 0) & CHICAGO_MAP_ALPHA_REPLICATE)


def is_flow(mat):
    """A flowing river / waterfall / coolant material (its flow entry, flow_base)."""
    return mat.get("flow") is not None


def flow_vertices(m, V, chunks, mats, alpha):
    """Flowing materials as ONE pass. OpenCE draws a chicago shader in one pass: map 0 the shape, map 1 the picture, the double multiply
    of the two into the framebuffer with the shape's alpha. The PVR draws one texture a pass, so the material's texture is the PICTURE
    (base map = map 1) and the shape is carried per vertex (surf_vertices' way):
      alpha byte (into `alpha`): the shape's alpha at the vertex uv, bilinear with wrap (the base pass's own uv): the framebuffer alpha;
      rgb: 2 x the shape at the vertex uv, clamped (the double multiply's base colour), per vertex: a river's shape RGB, or, for a shape map with
        the alpha replicate flag (a waterfall mask), its ALPHA in all three channels (OpenCE reads the mask's alpha as its colour);
      uv: multiplied by the picture's map scale (OpenCE map_scale), the slide is added at run time (level.c surf_slide).
    level.c draws it through the surf path (XF_SURF: colour = rgb, alpha = the vertex alpha), with the picture's own alpha ignored."""
    cache = {}
    for c in chunks:
        fl = mats[c["material"]].get("flow")
        if not fl:
            continue
        base, su, sv = fl[:3]
        replicate = len(fl) > 3 and fl[3]
        if base.index not in cache:
            bds = base.node["bitmap data"]
            dec = cbm.decode(m, bds[0]) if bds else None
            if dec is None:
                cache[base.index] = None
            else:
                cache[base.index] = np.asarray(dec).astype(np.float32) / 255.0
        img = cache[base.index]
        if img is None:
            continue
        s = slice(c["first_vertex"], c["first_vertex"] + c["vertex_count"])
        h, w = img.shape[:2]
        x = (V[s, 3] % 1.0) * w - 0.5
        y = (V[s, 4] % 1.0) * h - 0.5
        x0, y0 = np.floor(x).astype(int), np.floor(y).astype(int)
        fx, fy = (x - x0), (y - y0)
        x0, y0, x1, y1 = x0 % w, y0 % h, (x0 + 1) % w, (y0 + 1) % h
        fx, fy = fx[:, None], fy[:, None]
        t = img[y0, x0] * (1 - fx) * (1 - fy) + img[y0, x1] * fx * (1 - fy) + img[y1, x0] * (1 - fx) * fy + img[y1, x1] * fx * fy
        alpha[s] = np.clip(np.rint(t[:, 3] * 255.0 * FLOW_ALPHA_SCALE.get(FLOW_MAP, 1.0)), 0, 255).astype(np.uint8)
        V[s, 7:10] = np.clip(2.0 * (t[:, 3:4] if replicate else t[:, :3]), 0.0, 1.0)
        lift = FLOW_TINT_LIFT.get(FLOW_MAP, 0.0)
        if lift:
            V[s, 7:10] += (1.0 - V[s, 7:10]) * lift
        V[s, 3] *= su
        V[s, 4] *= sv
    return alpha


def chunk_strip_triangles(idx, first, count):
    """The triangles (chunk-relative vertex indices) of one chunk's strip indices (strip_indices: a length, then that many indices; every
    other triangle turned round). Degenerate ones dropped."""
    out, s, i = [], idx[first:first + count], 0
    while i < len(s):
        n = int(s[i])
        strip = [int(q) for q in s[i + 1:i + 1 + n]]
        i += 1 + n
        for k in range(len(strip) - 2):
            t = (strip[k], strip[k + 1], strip[k + 2]) if k % 2 == 0 else (strip[k + 1], strip[k], strip[k + 2])
            if len(set(t)) == 3:
                out.append(t)
    return out


def sheet_normal(V, first_vertex, tris):
    """Area-weighted unit normal of a chunk's triangles. Two-sided sheets wind both ways, so each triangle's normal is taken on one side:
    upward (z >= 0) unless the sheet is vertical, then the side of its first clear component. None for a chunk with no area."""
    acc = np.zeros(3)
    for a, b, c in tris:
        p, q, r = (V[first_vertex + k, :3].astype(np.float64) for k in (a, b, c))
        n = np.cross(q - p, r - p)
        length = np.linalg.norm(n)
        if length <= 1e-12:
            continue
        if abs(n[2]) > 0.2 * length:
            flip = n[2] < 0.0
        else:
            flip = n[int(np.argmax(np.abs(n) > 1e-9))] < 0.0
        acc += -n if flip else n
    length = np.linalg.norm(acc)
    return acc / length if length > 1e-12 else None


def drop_water_under_flow(V, idx, chunks, mats):
    """#449: on the maps of FLOW_DROP_WATER_UNDER, a swat water chunk coincident with a flowing chunk (nudge_coincident_sheets' own test) keeps its
    vertices and loses its indices (index_count 0: nothing is drawn; the chunk row, its bounds and the cluster's chunk range stay). Before the chunk
    rows are packed. -> the number of chunks emptied."""
    if FLOW_MAP not in FLOW_DROP_WATER_UNDER:
        return 0
    by_cluster = {}
    for ci, c in enumerate(chunks):
        mat = mats[c["material"]]
        if is_flow(mat) or is_water(mat):
            by_cluster.setdefault(c["cluster"], []).append(ci)
    emptied = set()
    for members in by_cluster.values():
        pts = {ci: V[chunks[ci]["first_vertex"]:chunks[ci]["first_vertex"] + chunks[ci]["vertex_count"], :3].astype(np.float64) for ci in members}
        nrm = {ci: sheet_normal(V, chunks[ci]["first_vertex"], chunk_strip_triangles(idx, chunks[ci]["first_index"], chunks[ci]["index_count"])) for ci in members}
        for i, ai in enumerate(members):
            for bi in members[i + 1:]:
                ma, mb = mats[chunks[ai]["material"]], mats[chunks[bi]["material"]]
                if is_flow(ma) == is_flow(mb):
                    continue
                small, big = (ai, bi) if len(pts[ai]) <= len(pts[bi]) else (bi, ai)
                on = {}
                for p in pts[big]:
                    on.setdefault(tuple(np.round(p[:2], 1)), []).append(p[2])
                corners = {tuple(np.round(p[:2], 1)): p[2] for p in pts[small]}
                hits = sum(1 for k, z in corners.items() if k in on and min(abs(z - zb) for zb in on[k]) <= 0.5)
                if hits < 3 or hits < 0.9 * len(corners):
                    continue
                if nrm[ai] is None or nrm[bi] is None or abs(float(nrm[ai] @ nrm[bi])) < 0.98:
                    continue
                emptied.add(bi if is_flow(ma) else ai)
    for ci in emptied:
        chunks[ci]["index_count"] = 0
    return len(emptied)


def nudge_coincident_sheets(V, idx, chunks, mats):
    """Water and flowing sheets on the same triangles (a30_a: the swat lake under its river sheets, 0.019 wu apart; a30_b: flowing sheets at
    identical height) are drawn in the translucent list, where the PVR sorts each triangle on its own: two coincident triangles can swap order
    from one triangle to the next. OpenCE draws both and no sheet is dropped. The fixed order here: the upper sheet is lifted COINCIDENT_NUDGE
    along its normal. The upper one is the flowing sheet of a water / flow pair; between two flows, the one of the higher material index (a
    fixed, not an OpenCE, order). Coincident means: at least 3 corners of the smaller sheet (xy to 0.1 wu) sit on the larger one within 0.5 wu
    in z, 90% of its corners, and the two sheets are parallel (|n a . n b| >= 0.98). A sheet that only shares an edge, or a wall whose foot
    lies on a floor, is left alone. A sheet is lifted once; a pair with a lifted sheet is not checked again. Bounds grow by the nudge.
    -> the number of chunks lifted."""
    by_cluster = {}
    for ci, c in enumerate(chunks):
        mat = mats[c["material"]]
        if is_flow(mat) or is_water(mat):
            by_cluster.setdefault(c["cluster"], []).append(ci)
    tris_of, pts_of, normal_of, lifted = {}, {}, {}, set()
    for members in by_cluster.values():
        for ci in members:
            c = chunks[ci]
            tris_of[ci] = chunk_strip_triangles(idx, c["first_index"], c["index_count"])
            pts_of[ci] = V[c["first_vertex"]:c["first_vertex"] + c["vertex_count"], :3].astype(np.float64)
            normal_of[ci] = sheet_normal(V, c["first_vertex"], tris_of[ci])
    for members in by_cluster.values():
        for i, ai in enumerate(members):
            for bi in members[i + 1:]:
                # the smaller sheet's corners (xy to 0.1 wu) must sit on the larger one within 0.5 wu in z: a 4-corner sheet over a finer
                # triangulation of the same ground is coincident; a sheet that only shares an edge (two corners) is not
                small, big = (ai, bi) if len(pts_of[ai]) <= len(pts_of[bi]) else (bi, ai)
                on = {}
                for p in pts_of[big]:
                    on.setdefault(tuple(np.round(p[:2], 1)), []).append(p[2])
                corners = {tuple(np.round(p[:2], 1)): p[2] for p in pts_of[small]}
                hits = sum(1 for k, z in corners.items() if k in on and min(abs(z - zb) for zb in on[k]) <= 0.5)
                if hits < 3 or hits < 0.9 * len(corners):
                    continue
                # the same ground: parallel sheets (a flow wall whose foot lies on a floor sheet has its corners there too, and is not coincident)
                na, nb = normal_of.get(ai), normal_of.get(bi)
                if na is None or nb is None or abs(float(na @ nb)) < 0.98:
                    continue
                ma, mb = mats[chunks[ai]["material"]], mats[chunks[bi]["material"]]
                if is_flow(ma) != is_flow(mb):
                    upper = ai if is_flow(ma) else bi
                else:
                    upper = ai if chunks[ai]["material"] > chunks[bi]["material"] else bi
                if ai in lifted or bi in lifted:   # a lifted sheet already sits off this one; a second lift would bring them back together
                    continue
                n = normal_of[upper]
                if n is None:
                    continue
                c = chunks[upper]
                sl = slice(c["first_vertex"], c["first_vertex"] + c["vertex_count"])
                V[sl, :3] += (COINCIDENT_NUDGE * n).astype(np.float32)
                c["lo"] = c["lo"] - COINCIDENT_NUDGE
                c["hi"] = c["hi"] + COINCIDENT_NUDGE
                lifted.add(upper)
    return len(lifted)


# OpenCE shader_transparent_chicago_preprocessor.c :162-198: map N's colour / alpha function combines map N+1 into the running result, the last map's function is unused.
# These shaders' only COLOUR source is one map; the others are a moving greyscale modulator (the foglamps and light cones: `volumetric dust` x the picture) or feed only a
# scratch alpha (the shuttle bay doors: stages 0-4 build alpha from the plasma maps, stages 5-6 multiply `shuttle bay doors` by the constants). path (lower case) -> map index
# the stage picks. DEPARTURE: the dust shimmer / plasma alpha shimmer is lost (the PVR draws one texture). Scholar's audit 2026-10-31, lead approved; a10 and every panel /
# bridge shader stay out (F78 / F82 frozen).
COLOUR_STAGE_PICKS = {
    "levels\\b40\\shaders\\b40_foglamp": 1,
    "levels\\b40\\shaders\\b40_foglamp_fake": 1,
    "levels\\a50\\devices\\light_ceiling\\shaders\\volumetric light cone small": 1,
    "levels\\a50\\devices\\light_ground\\shaders\\volumetric light cone ground": 1,
    "levels\\a50\\devices\\shuttle bay doors\\shaders\\shuttle bay doors": 3,
    # #141 (Cortana's pick, Lead ruling 2026-11-08, option A): the Covenant dropship's tractor beam. Its tag has no colour on the header (tint 0,0,0); the blue
    # and the beam's shape are in map 3 `shield mask` (mean RGB 2/32/46, max 30/163/187), and map 0 `shield noise` (white) is the one the port drew, a white slab.
    # DEPARTURE: the noise's slide and the stage combiner (noise x mask x constants) are lost; the mask draws static, additive, with no layers.
    "vehicles\\c_dropship\\shaders\\dropshield tractor beam": 3,
    # #141 (2026-11-10: "the covenant energy shields ... you can stand behind ... still grey"; Lead GO 2026-11-10): the Covenant field generator's shield. The
    # port drew map 0, the Jackal's grey `shield noise`: a grey cloud sheet. Its shape and rim are in map 3 `shield mask`; the drawn texture is baked from the stage
    # formula (convert_bitmaps SHIELD_BAKES). DEPARTURE: one still texture (no noise crawl; the red of a hit is not drawn yet).
    "scenery\\c_field_generator\\shaders\\generator shield": 3,
    # #141 (Lead 2026-11-10: the prison doors after the generator, the same method): the a50 prison cell's energy door. The port drew map 0, `energy plasma`: pure
    # white RGB, so a white-grey sliding sheet. Parity's trace: rgb = P x map 3 x (noise term + the stage 6 constant, teal): the colour and the door's bars are in
    # map 3 `prison energy door`; the drawn texture is baked from that formula (convert_bitmaps SHIELD_BAKES). DEPARTURE: one still texture, no plasma crawl.
    "levels\\a50\\devices\\prison door\\shaders\\prison energy door": 3,
}


# PC-only scex additive shaders whose maps 0..1 are greyscale dust modulators and map 2 carries the coloured mask/shield.
PC_COLOUR_STAGE_PICKS = {
    "scenery\\teleporter_shield\\shaders\\teleporter_shield": 2,
    "scenery\\teleporter_base\\shaders\\teleporter_cone": 2,
    "scenery\\c_field_generator\\shaders\\generator shield": 2,
    "powerups\\over shield\\shaders\\over shield": 2,
    "characters\\jackal\\shaders\\jackal shield": 2,
}

# PC-only schi additive shaders whose map 0 is monochrome noise and a later map carries the tendril mask.
PC_SCHI_COLOUR_STAGE_PICKS = {
    "vehicles\\c gun turret\\shaders\\beam tendril": 1,
}


def colour_stage_index(shader):
    """The map index of an approved colour-stage pick (COLOUR_STAGE_PICKS), else None (also when the tag no longer has that map or is not an additive 2d chicago / generic)."""
    if not shader or not getattr(shader, "tag", None):
        return None
    cls = getattr(shader, "cls", None)
    path = (getattr(shader, "path", None) or "").lower()
    if cls == "scex" and getattr(getattr(shader.tag, "m", None), "is_pc", False):
        index = PC_COLOUR_STAGE_PICKS.get(path)
        n = shader.tag.node
        maps = (n["maps 4 stage"] or n["maps 2 stage"]) if index is not None else ()
        if index is None or n["first map type"] != "2d map" or str(n["framebuffer blend function"]) != "add" or index >= len(maps) or not maps[index]["map"]:
            return None
        return index
    if cls == "schi" and getattr(getattr(shader.tag, "m", None), "is_pc", False) and path in PC_SCHI_COLOUR_STAGE_PICKS:
        index = PC_SCHI_COLOUR_STAGE_PICKS[path]
        n = shader.tag.node
        maps = n["maps"]
        if n["first map type"] != "2d map" or str(n["framebuffer blend function"]) != "add" or index >= len(maps) or not maps[index]["map"]:
            return None
        return index
    if cls not in ("schi", "sotr"):
        return None
    index = COLOUR_STAGE_PICKS.get(path)
    n = shader.tag.node
    maps = n["maps"] if index is not None else ()
    if index is None or n["first map type"] != "2d map" or str(n["framebuffer blend function"]) != "add" or index >= len(maps) or not maps[index]["map"]:
        return None
    return index


def holo_face_index(shader):
    """Map index of a holo display's static face, else None. An additive (or component max, drawn additive: base_map) sotr (shader_transparent_generic: OpenCE
    rasterizer_xbox_transparent_geometry.c:1975-1995 binds every map) whose map 0 moves (the scrolling band) and map 1 is a still picture
    (the face) draws the face as its base; the band and the readout come back as additive layers (texanim.layer_rows). DREAMCAST
    ADAPTATION: OpenCE combines the maps in the stage combiners, the port ADDS them. texanim.drawn_map uses this same rule."""
    if not shader or not shader.tag or shader.cls != "sotr":
        return None
    n = shader.tag.node
    maps = n["maps"]
    if n["first map type"] != "2d map" or str(n["framebuffer blend function"]) not in ("add", "component max") or len(maps) < 2:
        return None
    if not maps[0]["map"] or not maps[1]["map"]:
        return None
    import texanim as ta
    if ta.map_animates(maps[0]) and not ta.map_animates(maps[1]):
        return 1
    return None


# #110 (c20 x20 side-by-side 2026-11-07): OpenCE shader_transparent_generic_preprocessor.c builds the generic shader's pixel shader from its stages only (no
# vertex colour input): a lone stage `map color 0 x constant color 1` draws the map times the stage's constant_1. The port drew the map alone (vertex colour white, these
# surfaces have no lightmap), so c20's `light dim blue` (0.53 0.51 0.88) and every coloured light strip read full white. The constant is baked into the vertex colour
# (XF_ADD keeps the baked colour). Census 2026-11-07: b30 654 vertices, b40 2144, c10 904, c20 5488, c40 2144; a10 none (and never: F78 / F82 frozen, the BSP is skipped).
STAGE_CONSTANT_INPUTS = ("map color 0", "clamp x", "constant color 1", "clamp x", "zero", "zero", "multiply")


def stage_constant(shader):
    """(r, g, b) an additive one-map sotr's lone stage multiplies its map by (STAGE_CONSTANT_INPUTS), else None."""
    if not shader or not getattr(shader, "tag", None) or getattr(shader, "cls", None) != "sotr":
        return None
    n = shader.tag.node
    stages, maps = n["stages"] or [], n["maps"] or []
    if str(n["framebuffer blend function"]) != "add" or n["first map type"] != "2d map" or len(stages) != 1 or len(maps) != 1 or not maps[0]["map"]:
        return None
    st = stages[0]
    if tuple(str(st[k]) for k in ("input a", "input a mapping", "input b", "input b mapping", "input c", "input d", "output ab function")) != STAGE_CONSTANT_INPUTS:
        return None
    return tuple(float(v) for v in st["color1"][1:4])   # argb


def base_map(shader):
    """Single-pass DC approximation: 0 opaque, 1 alpha, 2 additive, 3 tested, 4 glass, 5 multiply."""
    if not shader or not shader.tag:
        return None, 0
    n = shader.tag.node
    cls = shader.cls
    def first(*names):
        for nm in names:
            if nm in n and n[nm]:
                return n[nm].tag.index
        return None
    if cls == "senv":
        tested = n["shader environment flags"] & 1
        return first("base map", "primary detail map", "secondary detail map"), (3 if tested else 0)
    if cls in ("soso",):
        # Uniform patches are decals over the body, not opaque rectangles.
        flags = n["shader model flags"]
        if flags & 8:
            return first("base map"), 1
        # OpenCE rasterizer_xbox_models.c model pass: alpha test on the base map's alpha (ALPHAREF 0x7F, GREATER) unless
        # "not alpha tested" (bit 2) or a decal. Tested only where the base map cuts, so solid bodies stay in the opaque list.
        bm = n["base map"].tag if n["base map"] else None
        return first("base map"), (3 if bm is not None and not flags & 4 and alpha_cuts(bm) else 0)
    if cls in ("schi", "scex", "sotr"):
        flow = river_flow(shader)
        if flow:   # one pass: the material's texture is the picture (map 1); the shape is per vertex (flow_vertices)
            return flow[0][0], 1
        maps = (n["maps 4 stage"] or n["maps 2 stage"]) if cls == "scex" else n["maps"]
        flags = n[{"schi": "shader transparent chicago flags", "scex": "shader transparent chicago extended flags",
                   "sotr": "shader transparent generic flags"}[cls]]
        index = 0
        # Cortana's first stage is a scrolling monochrome noise mask. The
        # second stage contains her actual face/body/hair image. Keep that
        # image and the additive framebuffer blend in our one-pass shader.
        if shader.path.startswith("characters\\cortana\\shaders\\") and len(maps) > 1:
            index = 1
        reflection = n["first map type"] != "2d map"
        if reflection:
            index = 1
        if holo_face_index(shader) is not None:
            index = holo_face_index(shader)
        if colour_stage_index(shader) is not None:
            index = colour_stage_index(shader)   # the stage that holds the colour (COLOUR_STAGE_PICKS)
        stage = sky_stage(shader)
        if stage and not reflection:
            index = stage[0]
        bm = maps[index]["map"].tag.index if index < len(maps) and maps[index]["map"] else None
        composite = sky_composite(shader)
        if composite and not reflection:
            bm = composite[0].index | composite[3] << 16 | sky_composite_period(shader) << 24
        surf = surf_scroll(shader)
        if surf:
            bm = surf[0].index   # the wave picture; the mask is in the vertices (surf_vertices)
        blend = n["framebuffer blend function"]
        # OpenCE rasterizer_xbox.c rasterizer_set_framebuffer_blend_function: multiply is DESTCOLOR / ZERO, frame * texel. Drawn
        # as alpha blend it painted the shadow / pad map itself (the x10 Halo ring's night side, Cortana's holo pedestal).
        # OpenCE rasterizer_xbox.c rasterizer_set_framebuffer_blend_function: component max is ONE / ONE with D3DBLENDOP_MAX (black leaves the frame alone).
        # The PVR has no max op: drawn additive, which also lets black through (a10's command display `poa peremeter grid` was an opaque black disc).
        kind = 3 if flags & 1 else 4 if reflection else 2 if blend in ("add", "alpha multiply add", "component max") else 5 if blend == "multiply" else 1
        return bm, kind
    if cls == "sgla":
        # A reflection cube cannot be pasted on glass using its surface UVs:
        # its opaque face hides the entire view. Reflection-only glass uses
        # the runtime's low-opacity tint; textured monitor faces keep theirs.
        bm = first("diffuse map", "background tint map")
        return bm, (1 if bm is not None else 4)
    if cls == "swat":
        return first("base map", "reflection map"), 1
    return None, 1


# Detail layers (DCBS v5). func values are OpenCE's detail map function enum (rasterizer_xbox_environment.c :251-257).
DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY = 0   # rgb_inputs 0x080C080C: C = 2*C*D
DETAIL_FUNC_MULTIPLY = 1                 # rgb_inputs 0x080C0000: C = C*D
DETAIL_LAYER_BUMP = 0x80000000           # native PVR bump layer; low bits stay the OpenCE detail function
DETAIL_FUNCS = {"double biased multiply": DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY, "multiply": DETAIL_FUNC_MULTIPLY}
DETAIL_NONE = (0xFFFFFFFF, 0.0, 0.0, 0.0, 0)
DETAIL_FAR_UNLIMITED = 3.4e38            # far_sq when the layer never turns neutral: the runtime's DETAIL_FAR governs
DETAIL_LAYER = struct.Struct("<I3fI")    # 20 B, two per material
FOCAL = 320.0 / 0.70020753821            # src/level.c focal: 320 / tan(35 degrees), BASE_HALF_FOV horizontal half fov

_MEAN_ALPHA = {}


def mean_alpha(tag):
    """Mean alpha (0..1) of a bitmap's first image; 1 when it cannot be decoded."""
    key = (id(tag.m), tag.index)
    if key not in _MEAN_ALPHA:
        bds = tag.node["bitmap data"]
        img = cbm.decode(tag.m, bds[0]) if bds else None
        _MEAN_ALPHA[key] = 1.0 if img is None else float(np.asarray(img)[..., 3].mean()) / 255.0
    return _MEAN_ALPHA[key]


def bitmap_size(tag):
    """(width, height) of a bitmap's first image as stored on the Xbox (what rasterizer_set_texture returns), or None."""
    bds = tag.node["bitmap data"] if tag is not None else None
    return (bds[0]["width"], bds[0]["height"]) if bds else None


def detail_far(tag, scale, ratio, func):
    """World distance past which a detail layer samples only fully grey texels.
    Xbox tool fade (OpenCE bitmaps/bitmap_extract.c:1669-1678): mip i is faded by PIN(i / (count*(1-fade) + fade), 0, 1),
    count = the bitmap data's mipmap count, so the first fully grey Xbox mip is ceil(count*(1-fade) + fade). convert_bitmaps
    shrinks detail maps to `side` (its mip 0 = Xbox mip `shift`). Texels per pixel at distance d is side*scale/ratio * d/focal,
    so mip L is sampled from d = 2^L * ratio * focal / (side*scale).  -> 0: already grey at mip 0 (drop the layer);
    DETAIL_FAR_UNLIMITED: never grey, unknown, or func multiply (grey 0x7F halves under C*D, so it is not neutral)."""
    bds = tag.node["bitmap data"]
    count = bds[0]["mipmap count"] if bds else 0
    if func != DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY or not count or not ratio > 0 or not scale > 0:
        return DETAIL_FAR_UNLIMITED
    w, h = bds[0]["width"], bds[0]["height"]
    side = cbm.side_for(w, h, cbm.LIMIT["detail"])
    shift = max(0, int(round(math.log2(w / side))))
    fade = float(tag.node["detail fade factor"])
    grey = math.ceil(count * (1.0 - fade) + fade) - shift
    if grey <= 0:
        return 0.0
    if grey > math.log2(side):   # past our last mip: never fully grey
        return DETAIL_FAR_UNLIMITED
    return (2.0 ** grey) * ratio * FOCAL / (side * scale)


RIPPLE_DATA_INDEX = 0x90   # bitmaps.pak data index of the derived water ripple of a `waves bump` tag (convert_bitmaps.py ripple_entry); bits 16..23 of a detail layer's tag
WATER_FLAG = 2             # world_env row flags: bit 0 is a reflection cube pass (never set for water), bit 1 a swat water row, bits 8..31 the reflected sky's average rgb888


def water_ripple_layers(shader):
    """[ripple, none] for a swat water material. OpenCE shader_transparent_water.c: the ripple maps (a bump map) scroll at `ripple animation velocity`
    along `ripple animation angle`, tiled `ripple scale` times over the surface uv. The PVR cannot take a bump map into the water's colour in one
    pass, so the ripple is a detail layer (draw_detail, within DETAIL DISTANCE): the bump map's slopes as a grey 128 shading, double biased multiply
    (2ab) over the water; level.c scrolls it. Dreamcast departure: one ripple map of the block, no per-pixel reflection distortion."""
    n = shader.tag.node
    ripple, scale = n["ripple maps"], float(n["ripple scale"])
    if not ripple or not ripple.tag or not scale > 0:
        return [DETAIL_NONE, DETAIL_NONE]
    return [(ripple.tag.index | RIPPLE_DATA_INDEX << 16, scale, scale, DETAIL_FAR_UNLIMITED, DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY), DETAIL_NONE]


WATER_ROWS_FLAG = 0x20000000   # src/water_rows.h: func bit 29 of a water material's second, empty layer: it holds two ripple rows


def water_row_pick(rows):
    """The two rows of a swat shader's four the port draws (DEPARTURE, PVR fill; OpenCE rasterizer_xbox_water.c :77 blends all four): one of each OpenCE pair (rows 0-1, rows 2-3),
    so neither pair is lost; largest contribution, then the angle between them nearest 90 degrees, then fastest. rows: (contribution, angle, velocity, ...)."""
    return max(((a, b) for a in (0, 1) for b in (2, 3)),
               key=lambda p: (round(rows[p[0]][0] + rows[p[1]][0], 4), round(abs(math.sin(rows[p[0]][1] - rows[p[1]][1])), 3), rows[p[0]][2] + rows[p[1]][2]))


def water_rows_pack(rows):
    """The second layer's 20 bytes (src/water_rows.h, words not floats: a float round trip could change them), or None. rows: (contribution, angle, velocity, repeats, (offset u, v)) of the tag's block."""
    if len(rows) != 4:
        return None
    a, b = water_row_pick(rows)
    total = rows[a][0] + rows[b][0]
    if not total > 0:
        return None
    words = []
    for r in (rows[a], rows[b]):
        if r[2] < 0:
            raise ValueError(f"negative ripple velocity {r[2]}: the row needs angle + pi, not handled")
        if not 1 <= r[3] <= 15:
            raise ValueError(f"ripple repeats {r[3]} past the 4 bits of the row")
        words.append((int(round(r[1] % (2.0 * math.pi) / (2.0 * math.pi) * 65535)) & 0xFFFF) << 16 | min(0xFFFF, int(round(r[2] * 10000))))
    off = 0
    for i, r in enumerate((rows[a], rows[b])):
        off |= (int(round((r[4][0] % 1.0) * 255)) | int(round((r[4][1] % 1.0) * 255)) << 8) << (i * 16)
    func = WATER_ROWS_FLAG | int(round(rows[a][0] / total * 255)) << 8 | rows[b][3] << 4 | rows[a][3]
    return struct.pack("<5I", 0xFFFFFFFF, words[0], words[1], off, func)


def water_rows_of(shader):
    """water_rows_pack of a swat material, None for every other shader (their bytes do not change)."""
    if not shader or not getattr(shader, "tag", None) or getattr(shader, "cls", None) != "swat":
        return None
    return water_rows_pack([(float(r["contribution factor"]), float(r["animation angle"]), float(r["animation velocity"]), int(r["map repeats"]) or 1, tuple(r["map offset"])) for r in shader.tag.node["ripples"]])


def water_sky_average(cube):
    """The mean colour of a reflection cube map (its baked sphere map), 0..255 per channel, or white when it cannot be read."""
    try:
        sphere = np.asarray(er.sphere_for_tag(cube.m, cube)).astype(np.float64)[..., :3]
        return tuple(int(round(v)) for v in sphere.reshape(-1, 3).mean(0))
    except Exception:  # noqa: BLE001  (a cube the sphere baker cannot read)
        return (255, 255, 255)


def water_env(shader):
    """The world_env row of a swat water material: the view tints and brightnesses of OpenCE shader_transparent_water (perpendicular = looking
    straight down at it, parallel = grazing) and the reflected sky's mean colour, which level.c blends by a per vertex Fresnel (XF_WATER)."""
    n = shader.tag.node
    cube = n["reflection map"]
    sky = water_sky_average(cube.tag) if cube and cube.tag else (255, 255, 255)
    perp, para = n["view perpendicular tint color"], n["view parallel tint color"]
    # the cube field is unused by a water row (no reflection pass): the ripple scroll, angle in the high 16 bits (65535 = 2 pi), speed in 1/10000 per second in the low 16
    scroll = (int(round(float(n["ripple animation angle"]) % (2.0 * math.pi) / (2.0 * math.pi) * 65535)) & 0xFFFF) << 16 | \
        min(0xFFFF, int(round(abs(float(n["ripple animation velocity"])) * 10000)))
    return (scroll, float(perp[0]), float(perp[1]), float(perp[2]), float(para[0]), float(para[1]), float(para[2]),
            float(n["view perpendicular brightness"]), float(n["view parallel brightness"]), WATER_FLAG | sky[0] << 8 | sky[1] << 16 | sky[2] << 24)


FLOW_ROW = 32   # world_env flags bit 5: a flowing river, waterfall or coolant (river_flow); its slide is the row's perp speeds, as a surf row (the cube field is WORLD_ENV_NONE)


def flow_scroll_field(du, dv):
    """The world_env cube field of a slide of (du, dv) repeats a second: angle in the high 16 bits (65535 = 2 pi), speed in 1/10000 repeats a second in the low 16 (level.c draw_detail)."""
    angle = math.atan2(dv, du) % (2.0 * math.pi)
    return (int(round(angle / (2.0 * math.pi) * 65535)) & 0xFFFF) << 16 | min(0xFFFF, int(round(math.hypot(du, dv) * 10000)))


def river_flow(shader):
    """(detail layer, cube field) of a level `shader transparent chicago` whose later map slides a picture over a static first map, else None. a30's rivers
    and waterfalls and d20's coolant drain: map 0 is the shape (the river's colour and alpha, drawn as the material's base), map 1 the `waterfall_color` /
    `d20_coolant_flow` picture (double multiply, the v slide `scale / period`, a negative period running the other way), which OpenCE
    (rasterizer_xbox_transparent_geometry.c chicago maps, shaders.c:563 shader_texture_animation_evaluate) slides under the shape. The PVR draws one texture a
    pass, so the base stays the shape and the picture is a detail layer (2ab over the frame, neutral at 127 as the picture's grey is) that level.c scrolls
    (FLOW_ROW), out to FLOW_REACH whatever DETAIL DISTANCE says. Dreamcast departures: the shade of the picture rather than its colour product, one slide for
    the layer (a waterfall's second map is not drawn), the picture's alpha not applied."""
    if not shader or not getattr(shader, "tag", None) or getattr(shader, "cls", None) not in ("schi", "scex"):
        return None
    if not (getattr(shader, "path", None) or "").startswith("levels\\"):
        return None
    # the one pass (flow_vertices) draws the shape's alpha as the framebuffer alpha: OpenCE alpha blend only. An additive chicago that
    # slides a second map (a30 / c10 torpedo bridge energy field, a device model, OpenCE rasterizer_set_framebuffer_blend_function add)
    # keeps its own first map and blend.
    if shader.tag.node["framebuffer blend function"] != "alpha blend":
        return None
    maps = _chicago_maps(shader)
    if len(maps) < 2 or not maps[0]["map"] or not maps[1]["map"] or maps[0]["map"].tag.index == maps[1]["map"].tag.index:
        return None
    if shader.cls == "scex" and str(maps[1].get("color function", "")) != "double multiply":
        return None  # e.g. PC Death Island waves -> surf_scroll
    if shader.tag.node["first map type"] != "2d map" or _slide_speed(maps[0]) != (0.0, 0.0):
        return None
    speed = _slide_speed(maps[1])
    if speed is None or speed == (0.0, 0.0):
        return None
    su, sv = float(maps[1]["map u scale"] or 1.0), float(maps[1]["map v scale"] or 1.0)
    return ((maps[1]["map"].tag.index, su, sv, DETAIL_FAR_UNLIMITED, DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY), flow_scroll_field(*speed))


TORCH_MAP = None   # the map being converted (main): torch_bump.py's key


def torch_bump_layer(n, base_size, layers):
    """F-TORCH-BUMP-B40 (#455; tools/assets/torch_bump.py, always on since 2026-12-02): on a listed map a senv material whose bump map is listed takes it as a
    native PVR bump layer in its free slot, beside its detail maps (the PVR draws it as one more pass, lit by the flashlight). Both slots taken: unchanged."""
    bump = n["bump map"] if "bump map" in n else None
    if not bump or not bump.tag or not torch_bump.side(TORCH_MAP, bump.tag.path):
        return layers
    slot = 0 if layers[0][0] == DETAIL_NONE[0] else 1 if layers[1][0] == DETAIL_NONE[0] else None
    bsize = bitmap_size(bump.tag)
    bds = bump.tag.node["bitmap data"]
    scale = float(n["bump map scale"])
    if slot is None or not bsize or not bds or bds[0]["format"] != "p8 bump" or scale <= 0.0:
        return layers
    if n["diffuse flags"] & 2:  # OpenCE _shader_environment_diffuse_rescale_bump_map_bit
        scale_u = scale * base_size[0] / bsize[0] if base_size else scale
        scale_v = scale * base_size[1] / bsize[1] if base_size else scale
    else:
        scale_u = scale_v = scale
    layers[slot] = (bump.tag.index, scale_u, scale_v, DETAIL_FAR_UNLIMITED, DETAIL_LAYER_BUMP | DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY)
    return layers


# Terrain words start a word (so "street" is not "tree"); a few compounds are named out.
TERRAIN_NAME = re.compile(
    r"(?<![a-z])(?:ground|cliff|rock|boulder|riverbed|beach|swamp|water|tree|fungal|terrain"
    r"|debris|ice|highland|cave floor|coolant|river|snow)"
    r"|underwater|(?:beast|crash|fallen)tree")
GRAIN_KEEP_NAMES = ("decal",)           # decal sheets are never touched
GRAIN_WALL_NAMES = ("b40_cliffmetal",)  # named like terrain, built like a wall
# Every structure grain layer of these maps is left out of the bake.
GRAIN_PERMAKILL_MAPS = ("a30",)
# Func flag: a structure grain layer the game skips below the Fidelity preset.
DETAIL_LAYER_STRUCTURE = 0x20000000
GRAIN_KEEP, GRAIN_PRESET, GRAIN_PERMAKILL = range(3)


def grain_class(shader, map_name):
    """What the grain (detail) layers of a material become.
    GRAIN_PERMAKILL: left out of the bake (structure of the permakill maps, and wall-like
    cliff metal).
    GRAIN_PRESET: other structure (metal, panels, plating, pipes, ramps ...): baked, marked with
    DETAIL_LAYER_STRUCTURE; the game drops it below the Fidelity preset.
    GRAIN_KEEP: terrain (ground, cliffs, rock, water, trees, ice) and decals.
    Decided by the shader's own name."""
    path = str(shader.path).replace("/", "\\") if shader and shader.path else ""
    name = path.rsplit("\\", 1)[-1].lower()
    if any(k in name for k in GRAIN_KEEP_NAMES):
        return GRAIN_KEEP
    if any(k in name for k in GRAIN_WALL_NAMES):
        return GRAIN_PERMAKILL
    if TERRAIN_NAME.search(name):
        return GRAIN_KEEP
    return GRAIN_PERMAKILL if map_name in GRAIN_PERMAKILL_MAPS else GRAIN_PRESET


def is_grain(layer):
    """True for a real detail texture: not empty, not a normal map, not a lightmap page."""
    return layer[0] != DETAIL_NONE[0] and not layer[4] & (DETAIL_LAYER_BUMP | DETAIL_LAYER_LIGHTMAP)


def without_grain(layers):
    """The layers with every grain layer removed; a native normal-map layer is kept as it is."""
    return [DETAIL_NONE if is_grain(ly) else ly for ly in layers]


def mark_structure(layers):
    """The layers with every grain layer flagged DETAIL_LAYER_STRUCTURE."""
    return [ly[:4] + (ly[4] | DETAIL_LAYER_STRUCTURE,) if is_grain(ly) else ly for ly in layers]


def grain_by_class(layers, shader):
    """The material's layers after the grain rule of its class."""
    kind = grain_class(shader, TORCH_MAP)
    if kind == GRAIN_PERMAKILL:
        return without_grain(layers)
    return mark_structure(layers) if kind == GRAIN_PRESET else layers


def detail_layers(shader, kind, ratio):
    """[layer 0, layer 1] (DETAIL_LAYER tuples) for one BSP material. OpenCE _rasterizer_environment_diffuse_texture_draw
    (rasterizer_xbox_environment.c:1469-1754): D = mix(secondary, primary) by the secondary map's alpha (type normal,
    rgb_inputs[0] 0x3A0A1A09) or by the base map's alpha (blended types, 0x380A1809); C = f(base, D); C = g(C, micro).
    Dreamcast adaptation (PVR: no multitexture, one blend pass per layer): layer 0 is ONE of primary / secondary -- primary
    when the mix weight's mean alpha >= 0.5 else secondary, none when the picked map is missing; layer 1 = micro.
    Double biased add (a + 2b - 1) has no PVR blend: that layer is none. Only senv in the opaque list (kind 0); alpha-tested
    kind 3 (drawn blended, no punch-through list) gets none. ratio = world units per base UV unit (uv_ratio)."""
    none = [DETAIL_NONE, DETAIL_NONE]
    if shader and getattr(shader, "tag", None) and getattr(shader, "cls", None) == "swat":
        return water_ripple_layers(shader)
    if river_flow(shader):
        return none   # a flowing picture is the material's texture (base_map), not a detail layer: one pass
    if not shader or not shader.tag or shader.cls != "senv" or kind != 0:
        return none
    n = shader.tag.node
    base = n["base map"].tag if n["base map"] else None
    base_size = bitmap_size(base)
    rescale = n["diffuse flags"] & 1   # 'rescale detail maps'

    def layer(dep, tag_scale, func_name):
        func = DETAIL_FUNCS.get(func_name)
        size = bitmap_size(dep.tag) if dep else None
        if func is None or size is None:
            return DETAIL_NONE
        ku = kv = 1.0
        if rescale and base_size:   # OpenCE :1567-1611: base_map_size / detail_map_size per axis
            ku, kv = base_size[0] / size[0], base_size[1] / size[1]
        su, sv = float(tag_scale) * ku, float(tag_scale) * kv
        far = detail_far(dep.tag, max(abs(su), abs(sv)), ratio, func)   # the denser axis reaches the grey mip first
        if far <= 0:
            return DETAIL_NONE
        return (dep.tag.index, su, sv, min(far * far, DETAIL_FAR_UNLIMITED), func)

    # Mix weight toward primary: secondary alpha (normal) or base alpha (blended). A missing map binds the default 2d
    # detail texture (OpenCE rasterizer_xbox.c rasterizer_set_texture: default_textures[type], bitmap = usage 2), grey 128
    # alpha 255: neutral under 2ab, so a missing secondary weighs 1 and picking a missing map means no detail at all.
    prim, sec = n["primary detail map"], n["secondary detail map"]
    if n["shader environment type"] == "normal":
        w = mean_alpha(sec.tag) if sec and sec.tag else 1.0
    else:
        w = mean_alpha(base) if base is not None else 1.0
    pick = (prim, n["primary detail map scale"]) if w >= 0.5 else (sec, n["secondary detail map scale"])
    first = layer(pick[0], pick[1], n["detail map function"]) if pick[0] else DETAIL_NONE
    micro = layer(n["micro detail map"], n["micro detail map scale"], n["micro detail map function"])
    if first[0] != DETAIL_NONE[0] or micro[0] != DETAIL_NONE[0]:
        layers = torch_bump_layer(n, base_size, [first, micro])
        return grain_by_class(layers, shader)

    # Pillar of Autumn has no OpenCE primary, secondary, or micro detail maps,
    # but does have P8 bump maps for its bumped-cube environment reflections.
    # The PVR cannot reproduce that per-pixel dot/cube program; convert_bitmaps
    # makes native PVR S/R normal texels from OpenCE's vector palette. Runtime
    # selects a native bump header for the marked layer (low function bits retained).
    # A real detail layer always wins, so this affects only otherwise-empty
    # senv materials.
    bump = n["bump map"] if "bump map" in n else None
    if not bump or not bump.tag:
        return [first, micro]
    if torch_bump.listed(TORCH_MAP) and not torch_bump.side(TORCH_MAP, bump.tag.path) and not torch_bump.frozen(TORCH_MAP, bump.tag.path):
        return [first, micro]   # F-TORCH-BUMP-B40: on a listed map only the listed bump maps are drawn (a10's monitors screen is frozen: kept)
    bsize = bitmap_size(bump.tag)
    bds = bump.tag.node["bitmap data"]
    if not bsize or not bds or bds[0]["format"] != "p8 bump":
        return [first, micro]
    scale = float(n["bump map scale"])
    if scale <= 0.0:
        return [first, micro]
    if n["diffuse flags"] & 2:  # OpenCE _shader_environment_diffuse_rescale_bump_map_bit
        scale_u = scale * base_size[0] / bsize[0] if base_size else scale
        scale_v = scale * base_size[1] / bsize[1] if base_size else scale
    else:
        scale_u = scale_v = scale
    return [(bump.tag.index, scale_u, scale_v, DETAIL_FAR_UNLIMITED,
             DETAIL_LAYER_BUMP | DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY), DETAIL_NONE]


WORLD_ENV_NONE = 0xFFFFFFFF
SURF_ROW = 4   # world_env flags bit 2: a scrolling surf material (surf_scroll); bit 0 is the cube pass, bit 1 water
GLASS_ROW = 8         # world_env flags bit 3: a glass material (env_reflect.glass_env_source; level.c glass_row), any kind
GLASS_TINT_ROW = 16   # bit 4: its OpenCE tint pass is on, the background tint colour rgb888 in bits 8..31
WORLD_ENV = struct.Struct("<I8fI")


def glass_env_row(g):
    """The world_env row of a glass material: the reflection cube (flags bit 0 when the baker can read it: level.c material_env_texture), the
    perpendicular / parallel tints and their alphas (OpenCE's "brightness"), GLASS_ROW, and the tint pass (GLASS_TINT_ROW + rgb888)."""
    rgb = [max(0, min(255, int(round(c * 255.0)))) for c in (g.tint or (0.0, 0.0, 0.0))]
    flags = GLASS_ROW | (1 if g.cube is not None else 0) | (GLASS_TINT_ROW | rgb[0] << 8 | rgb[1] << 16 | rgb[2] << 24 if g.tint else 0)
    return (WORLD_ENV_NONE if g.cube is None else g.cube.index, g.perp[0], g.perp[1], g.perp[2], g.para[0], g.para[1], g.para[2],
            g.perp[3], g.para[3], flags)


def world_env(shader, kind, index=0):
    """OpenCE senv bumped-cube inputs for one opaque material (index: its material number in the BSP), or an empty v6 row."""
    empty = (WORLD_ENV_NONE, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0)
    if shader and getattr(shader, "tag", None) and getattr(shader, "cls", None) == "swat":
        return water_env(shader)   # its own row: no cube pass (flags bit 0 clear), level.c reads the tints for the water colour
    if river_flow(shader):   # the picture's slide, as a surf row (level.c surf_slide: perp = layer A's u / v speed; optional 2nd layer in perp[2], para[0])
        maps = _chicago_maps(shader)
        du, dv = _slide_speed(maps[1])
        du2, dv2 = 0.0, 0.0
        if len(maps) >= 3 and maps[2]["map"] and maps[2]["map"].tag.index == maps[1]["map"].tag.index:
            s2 = _slide_speed(maps[2])
            if s2 is not None and s2 != (0.0, 0.0):
                du2, dv2 = s2
        return (WORLD_ENV_NONE, du, dv, du2, dv2, 0.0, 0.0, 0.0, 0.0, SURF_ROW | FLOW_ROW)
    surf = surf_scroll(shader)
    if surf:   # the speeds of the two layers; no cube pass (flags bit 0 clear)
        return (WORLD_ENV_NONE, surf[2][0], surf[2][1], surf[3][0], surf[3][1], 0.0, 0.0, 0.0, 0.0, SURF_ROW)
    glass = er.glass_env_source(shader) if shader and getattr(shader, "tag", None) else None
    if glass:
        return glass_env_row(glass)
    if kind != 0:
        return empty
    src = er.world_env_source(shader)
    if not src:
        return empty
    n, cube = src
    if REFLECT is not None:
        key = f"{index}:{shader.path}"
        REFLECT.note_bsp(REFLECT_SHORT, key, f"{shader.path.split(chr(92))[-1]} (material {index})")
        if not REFLECT.bsp_on(REFLECT_SHORT, key):   # opt-out: a non-reflective row
            return empty
    perp, para = n["perpendicular color"], n["parallel color"]
    return (cube.index, float(perp[0]), float(perp[1]), float(perp[2]), float(para[0]), float(para[1]), float(para[2]),
            float(n["perpendicular brightness"]), float(n["parallel brightness"]), 1)


def uv_ratio(pos, uv, tris):
    """Median world units per base UV unit over a material's triangles (sqrt(world area / uv area)); 0 when unknown."""
    if not len(tris):
        return 0.0
    p, t = pos[tris], uv[tris]
    world = np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1)
    e1, e2 = t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]
    tex = np.abs(e1[:, 0] * e2[:, 1] - e1[:, 1] * e2[:, 0])
    ok = (tex > 1e-12) & (world > 1e-12)
    return float(np.median(np.sqrt(world[ok] / tex[ok]))) if ok.any() else 0.0


def two_sided(shader):
    """Whether Halo draws the shader without back-face culling (its flags; water and unknown kinds are kept two-sided)."""
    if not shader or not shader.tag:
        return True
    n, cls = shader.tag.node, shader.cls
    if cls == "senv":
        return False
    if cls == "soso":
        return bool(n["shader model flags"] & 2)
    field = {"schi": "shader transparent chicago flags", "scex": "shader transparent chicago extended flags",
             "sotr": "shader transparent generic flags", "sgla": "shader transparent glass flags"}.get(cls)
    return True if field is None else bool(n[field] & 4)


def unpack_normal(packed):
    """Halo compressed vector: x 11 bits, y 11 bits, z 10 bits, signed fixed point."""
    def sx(v, bits):
        v = v.astype(np.int32)
        m = 1 << (bits - 1)
        return ((v ^ m) - m) / float(m - 1)
    return np.stack([sx(packed & 0x7FF, 11), sx((packed >> 11) & 0x7FF, 11), sx((packed >> 22) & 0x3FF, 10)], -1)


def subcluster_bounds(cluster):
    """(S,6) lo xyz, hi xyz of a cluster's subclusters (sbsp cluster -> subclusters -> world bounds x/y/z, the
    structure_visibility_subcluster world_bounds OpenCE culls by)."""
    rows = []
    for sc in cluster["subclusters"]:
        bx, by, bz = sc["world bounds x"], sc["world bounds y"], sc["world bounds z"]
        rows.append((min(bx), min(by), min(bz), max(bx), max(by), max(bz)))
    return np.array(rows, np.float32).reshape(-1, 6)


def cell_partition(bounds, pos, idx):
    """Triangle index arrays, one per cell: each triangle goes to the subcluster whose world bounds hold its centroid (the
    nearest bounds when none does), then cells under CELL_MIN_TRIS triangles merge into the nearest cell so the runtime's
    per-chunk tests stay cheap. The runtime culls chunks against the frustum and the cluster's portal rectangle, so a room
    cut into cells drops the parts off screen or outside the portal; one chunk per material drew the whole room."""
    n = len(idx)
    if n == 0 or len(bounds) <= 1:
        return [np.arange(n)]
    cen = pos[idx].mean(1)                                              # (T,3)
    lo, hi = bounds[:, :3], bounds[:, 3:]
    eps = 1e-3
    inside = np.all((cen[:, None, :] >= lo[None] - eps) & (cen[:, None, :] <= hi[None] + eps), 2)   # (T,S)
    cell = np.argmax(inside, 1)
    miss = ~inside.any(1)
    if miss.any():
        mid = (lo + hi) * 0.5
        d = ((cen[miss][:, None, :] - mid[None]) ** 2).sum(2)
        cell[miss] = d.argmin(1)
    while True:
        ids, counts = np.unique(cell, return_counts=True)
        if len(ids) <= 1:
            break
        small = ids[counts < CELL_MIN_TRIS]
        if not len(small):
            break
        s = small[counts[np.searchsorted(ids, small)].argmin()]        # the smallest cell first
        mine = cell == s
        others = ids[ids != s]
        c_mine = cen[mine].mean(0)
        c_other = np.array([cen[cell == o].mean(0) for o in others])
        cell[mine] = others[((c_other - c_mine) ** 2).sum(1).argmin()]
    return [np.nonzero(cell == c)[0] for c in np.unique(cell)]


def split_large_cells(pos, idx, cells):
    """Cells whose triangle box is longer than CELL_MAX_EXTENT on some axis are cut in two at the median triangle centroid along
    that axis, again until each piece fits or holds under 2 x CELL_MIN_TRIS triangles. Outdoor subclusters run 100+ wu, so one
    chunk crossing the VIDEO draw distance far clip or a side of the view sent every vertex of the cell (PERF_NOTES 2026-10-20).
    Dreamcast culling granularity only: every triangle stays, in its own chunk."""
    out = []

    def cut(sel):
        if len(sel) < 2 * CELL_MIN_TRIS:
            out.append(sel)
            return
        tri = pos[idx[sel]]                                             # (T,3,3)
        ext = tri.reshape(-1, 3).max(0) - tri.reshape(-1, 3).min(0)
        ax = int(ext.argmax())
        if ext[ax] <= CELL_MAX_EXTENT:
            out.append(sel)
            return
        cen = tri[:, :, ax].mean(1)
        left = cen < np.median(cen)
        if left.all() or not left.any():
            out.append(sel)
            return
        cut(sel[left])
        cut(sel[~left])

    for sel in cells:
        cut(np.asarray(sel))
    return out


def is_water(mat):
    """A swat water material (water_env row: low flag byte exactly WATER_FLAG, the sky rgb sits in bits 8..31)."""
    return (mat["env"][9] & 0xFF) == WATER_FLAG


def subdivide_long_edges(v, idx, vn, limit):
    """Water triangles are huge (b30's ocean: 66 triangles, edges to 918 wu), so a chunk's box covers the whole sea and the frustum /
    far clip / near clip treat the plane as one piece (hard pop at the screen edge). Edges longer than `limit` split at their midpoint,
    again until none is longer; v rows (x y z u v lu lv r g b) and normals interpolate. The decision depends only on an edge's length
    and its midpoint on its two ends, so every triangle (and every chunk) sharing an edge splits it the same way: no T-junction cracks.
    -> v, idx, vn."""
    verts, norms = list(v), list(vn)
    mids = {}
    lim2 = limit * limit

    def long_edge(i, j):
        d = verts[i][:3] - verts[j][:3]
        return float(d @ d) > lim2

    def midpoint(i, j):
        k = (i, j) if i < j else (j, i)
        if k not in mids:
            m = ((verts[k[0]] + verts[k[1]]) / 2).astype(np.float32)
            nn = norms[k[0]] + norms[k[1]]
            verts.append(m)
            norms.append((nn / (np.linalg.norm(nn) or 1.0)).astype(np.float32))
            mids[k] = len(verts) - 1
        return mids[k]

    tris = [tuple(t) for t in idx.tolist()]
    while True:
        out, again = [], False
        for a, b, c in tris:
            s = [long_edge(a, b), long_edge(b, c), long_edge(c, a)]
            if not any(s):
                out.append((a, b, c))
                continue
            again = True
            mab = midpoint(a, b) if s[0] else None
            mbc = midpoint(b, c) if s[1] else None
            mca = midpoint(c, a) if s[2] else None
            if sum(s) == 3:
                kids = [(a, mab, mca), (mab, b, mbc), (mca, mbc, c), (mab, mbc, mca)]
            elif sum(s) == 1:
                if mab is not None:
                    kids = [(a, mab, c), (mab, b, c)]
                elif mbc is not None:
                    kids = [(a, b, mbc), (a, mbc, c)]
                else:
                    kids = [(a, b, mca), (mca, b, c)]
            elif mab is None:
                kids = [(c, mca, mbc), (a, b, mbc), (a, mbc, mca)]
            elif mbc is None:
                kids = [(a, mab, mca), (b, c, mca), (b, mca, mab)]
            else:
                kids = [(b, mbc, mab), (c, a, mab), (c, mab, mbc)]
            out += kids
        tris = out
        if not again:
            break
    return np.array(verts, np.float32), np.array(tris, np.int64).reshape(-1, 3), np.array(norms, np.float32)


def nearest_index(src, dst):
    """For every row of src (N,3) the index of the nearest row of dst (M,3)."""
    near = np.empty(len(src), np.int64)
    for i in range(0, len(src), 1024):
        near[i:i + 1024] = ((src[i:i + 1024, None, :] - dst[None, :, :]) ** 2).sum(-1).argmin(1)
    return near


def orient(pos, idx, nrm, double_weak=False):
    """Wind every triangle so (b-a)x(c-a) points along its corners' summed vertex normals (Halo culls back faces; the runtime does
    the same on the CPU so they never reach the PVR's vertex buffer).  -> (idx, agreeing, flipped, weak): weak = triangles whose
    normals barely say which side is front; with double_weak those are also added wound the other way, so whichever side is
    seen one copy is drawn (a wrong guess would be a hole)."""
    p = pos[idx]
    f = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
    ref = nrm[idx].sum(1)
    d = (f * ref).sum(1)
    scale = np.linalg.norm(f, axis=1) * np.linalg.norm(ref, axis=1) + 1e-20
    weak = int((np.abs(d) < 0.3 * scale).sum())
    flip = d < 0
    idx = idx.copy()
    idx[flip] = idx[flip][:, [0, 2, 1]]
    if double_weak and weak:
        idx = np.concatenate([idx, idx[np.abs(d) < 0.3 * scale][:, [0, 2, 1]]])
    return idx, int((~flip).sum()), int(flip.sum()), weak


def orient_groups(groups):
    """orient() for a whole BSP at once: groups = [(pos (n,3), idx (T,3), nrm (n,3), double_weak)], one per chunk -> [(idx, agreeing,
    flipped, weak)] in the same order.

    orient() decides each triangle alone from its corners' normals. A sliver left by a decimation collapse (or a triangle whose corners
    carry the normal of the surface beside it) can point against the surface it belongs to: its shared edges then run the wrong way
    and the runtime's back-face cull drops it from the side the rest of the surface is seen (b30b: 327 inconsistent shared edges in
    the compiled data, 0 in the source BSP, measured 2026-10-28). Here the one-sided chunks are wound by their shared edges across
    the whole BSP: neighbours keep the source's relative windings, and each connected surface takes one flip, the one that makes its
    area-weighted normal vote positive. The walk does not cross an edge the source itself winds as a fold (same direction on both
    faces): such a surface part keeps its own vote, so a large sheet beyond a fold cannot flip a confident floor beside it. Weak triangles keep the double-copy rule of orient(). Two-sided chunks keep orient() (they are
    drawn from both sides, so their winding never culls)."""
    res = [None] * len(groups)
    one = []   # (group, pos (T,3,3) float, idx (T,3), cos (T,), area (T,), weak (T,)) per one-sided chunk
    for gi, (pos, idx, nrm, dw) in enumerate(groups):
        if not dw:
            res[gi] = orient(pos, idx, nrm, dw)
            continue
        p = pos[idx].astype(np.float64)
        f = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
        ref = nrm[idx].sum(1).astype(np.float64)
        ln = np.linalg.norm(f, axis=1) * np.linalg.norm(ref, axis=1) + 1e-20
        cos = (f * ref).sum(1) / ln
        one.append((gi, p, idx, cos, 0.5 * np.linalg.norm(f, axis=1)))
    if one:
        P_all = np.concatenate([o[1] for o in one])                      # (N,3,3)
        cos_all = np.concatenate([o[3] for o in one])
        area_all = np.concatenate([o[4] for o in one])
        N = len(P_all)
        uniq, inv = np.unique(P_all.reshape(-1, 3), axis=0, return_inverse=True)   # welded by exact position
        W = inv.reshape(-1, 3)
        # directed edge e = 3 t + s runs W[t, s] -> W[t, s + 1]
        du = W.reshape(-1)
        dv = W[:, [1, 2, 0]].reshape(-1)
        lo, hi = np.minimum(du, dv), np.maximum(du, dv)
        key = lo * len(uniq) + hi
        order = np.argsort(key, kind="stable")
        ks = key[order]
        start = np.r_[True, ks[1:] != ks[:-1]]
        run = np.cumsum(start) - 1
        size = np.bincount(run)
        first = np.nonzero(start & (size[run] == 2))[0]
        ea, eb = order[first], order[first + 1]                           # the two directed edges of each 2-face edge
        consistent = (du[ea] == dv[eb]) & (dv[ea] == du[eb])               # opposite directions: the neighbour agrees
        # only the edges the source winds coherently are crossed: a same-direction edge is a fold in the source (or back-to-back faces),
        # and crossing it flips one side against its own normals. Measured 2026-10-29 with the collision oracle (front side air = right):
        # d20 hangar crossing flipped 17k triangles, most of them onto the solid side; b30a 234 triangles, same. Each side keeps its vote.
        ta, tb = ea[consistent] // 3, eb[consistent] // 3
        src = np.concatenate([ta, tb])
        dst = np.concatenate([tb, ta])
        by = np.argsort(src, kind="stable")
        nbr = dst[by].tolist()
        ptr = np.r_[0, np.cumsum(np.bincount(src, minlength=N))].tolist()
        g = [0] * N
        comp = [-1] * N
        nc = 0
        for s in range(N):
            if comp[s] >= 0:
                continue
            comp[s] = nc
            g[s] = 1
            stack = [s]
            while stack:
                t = stack.pop()
                for k in range(ptr[t], ptr[t + 1]):
                    u = nbr[k]
                    if comp[u] < 0:
                        comp[u] = nc
                        g[u] = g[t]
                        stack.append(u)
            nc += 1
        g = np.array(g, np.int64)
        comp = np.array(comp, np.int64)
        vote = np.bincount(comp, weights=area_all * np.sign(cos_all) * g, minlength=nc)
        g = g * np.where(vote < 0, -1, 1)[comp]
        at = 0
        for gi, _p, idx, cos, _a in one:
            n = len(idx)
            flip = g[at:at + n] < 0
            at += n
            out = idx.copy()
            out[flip] = out[flip][:, [0, 2, 1]]
            weak = np.abs(cos) < 0.3   # normals barely say which side is front (orient's rule)
            if weak.any():   # both windings drawn: a wrong guess is a hole
                out = np.concatenate([out, out[weak][:, [0, 2, 1]]])
            res[gi] = (out, int((~flip).sum()), int(flip.sum()), int(weak.sum()))
    return res


def wind_bsp(prep_all, mats):
    """{ci: {mi: (ss, v, idx, vn_out)}} for the decimated chunks prep_all = [(ci, {mi: (ss, v, idx, v_in, vn_in)})] (the cluster loop
    of convert()). Each chunk keeps only the vertices its triangles use; all chunks of the BSP are wound together (orient_groups) and
    each material's wind counts (agreeing, flipped, weak) accumulate as before."""
    keys, groups, out = [], [], {}
    for ci, prepared in prep_all:
        out[ci] = {}
        for mi, (ss, v, idx, v_in, vn_in) in sorted(prepared.items()):
            if not len(idx):
                continue   # a joint collapse can take a small material's last triangles
            used_v = np.unique(idx)               # drop vertices orphaned by the collapse
            remap = np.zeros(len(v), np.int64)
            remap[used_v] = np.arange(len(used_v))
            v, idx = v[used_v], remap[idx]
            # winding from the source normals (decimated / imported vertices take their nearest source vertex's)
            vn_out = vn_in[nearest_index(v[:, :3], v_in[:, :3])]
            keys.append((ci, mi))
            groups.append((v[:, :3], idx, vn_out, not mats[mi]["two_sided"]))
            out[ci][mi] = [ss, v, idx, vn_out]
    for (ci, mi), (idx, *w) in zip(keys, orient_groups(groups)):
        mats[mi]["wind"] = [a + b for a, b in zip(mats[mi]["wind"], w)]
        out[ci][mi][2] = idx
    return {ci: {mi: tuple(row) for mi, row in rows.items()} for ci, rows in out.items()}


def triangle_strips(triangles):
    """Strips (lists of vertex numbers) drawing these triangles with their winding: triangle k is (s[k], s[k+1], s[k+2]), every
    other one turned round (s[k+1], s[k], s[k+2]).  From halo-64 tools/n64/level.py (CC0): greedy, longest of the three starts."""
    by_edge = {}
    for i, (a, b, c) in enumerate(triangles):
        for edge, third in (((a, b), c), ((b, c), a), ((c, a), b)):
            by_edge.setdefault(edge, []).append((i, third))
    used = [False] * len(triangles)

    def extend(strip, taken):
        while True:
            n = len(strip)
            edge = (strip[n - 2], strip[n - 1]) if (n - 2) % 2 == 0 else (strip[n - 1], strip[n - 2])
            for i, third in by_edge.get(edge, ()):
                if not used[i] and i not in taken:
                    taken.add(i)
                    strip.append(third)
                    break
            else:
                return strip

    out = []
    for i, triangle in enumerate(triangles):
        if used[i]:
            continue
        best = None
        for r in range(3):
            taken = {i}
            strip = extend(list(triangle[r:] + triangle[:r]), taken)
            if best is None or len(strip) > len(best[0]):
                best = (strip, taken)
        for t in best[1]:
            used[t] = True
        out.append(best[0])
    return out


def strip_indices(idx):
    """(T,3) triangles -> flat u16 strip stream [n, s0 .. sn-1, n, ...] and the strip count."""
    strips = triangle_strips([tuple(int(x) for x in t) for t in idx])
    flat = []
    for st in strips:
        flat.append(len(st))
        flat += st
    return np.array(flat, np.uint16), len(strips)


def lightmap_images(m, lmdep):
    """Decoded RGB float arrays of the BSP's lightmap bitmap, one per bitmap data element."""
    out = []
    if not lmdep or not lmdep.tag:
        return out
    for bd in lmdep.tag.node["bitmap data"]:
        img = cbm.decode(m, bd)
        out.append(None if img is None else np.asarray(img.convert("RGB"), np.float32) / 255.0)
    return out


def sample(img, u, v):
    """Bilinear lookup, u/v in [0,1] (clamped)."""
    h, w = img.shape[:2]
    x = np.clip(u, 0, 1) * (w - 1)
    y = np.clip(v, 0, 1) * (h - 1)
    x0, y0 = np.floor(x).astype(int), np.floor(y).astype(int)
    x1, y1 = np.minimum(x0 + 1, w - 1), np.minimum(y0 + 1, h - 1)
    fx, fy = (x - x0)[:, None], (y - y0)[:, None]
    return (img[y0, x0] * (1 - fx) * (1 - fy) + img[y0, x1] * fx * (1 - fy) +
            img[y1, x0] * (1 - fx) * fy + img[y1, x1] * fx * fy)


# Lightmap-driven triangle split (halo-64 tools/n64/level.py split_by_lightmap / lightmap_wants_split / midpoint, CC0): a triangle is
# split where its lightmap changes across it (shadow edges, pools of light), because one colour per vertex cannot show that.
# An edge splits at its midpoint when it spans more than SPLIT_TEXELS lightmap texels and the lightmap there differs from its ends'
# average by more than SPLIT_DIFFERENCE; decisions are per edge (shared by both neighbours, across chunks) so no crack opens.
# Each split costs triangles: --split-depth 0 turns it off (Halo's own triangles).
DEFAULT_SPLIT_DEPTH = 2
SPLIT_DEPTH = DEFAULT_SPLIT_DEPTH
# Per BSP split depth (PERF_PLAN phase 4): a map from BSP name to its depth, the default otherwise. Measured on a10a (2026-10-18): depth 2
# 50671 triangles (95885 strip vertices), depth 1 48834 (-3.6%, 92944), depth 0 44710 (-11.8%, 85292). The plan expected -25-40%; the split
# adds only 15% over Halo's own 40934 triangles, so the table is empty: a few percent of vertices is not worth a visible lightmap change.
# a10_space (the PoA exterior): depth 2 again (CE fidelity plan Phase E, project ruling 4 of 2026-10-21 reverses the 2026-10-18 "no split").
# A halo-64 BSP (HALO64_DECIMATE) is split AFTER its collapse (convert): split first, the lighting-blind collapse ate the split again
# (measured 7394 -> 7670 triangles, near-black vertices 44.3% -> 43.7%). Order now: Halo's triangles -> collapse -> split.
BSP_SPLIT_DEPTH = {"a10_space": 2,   # the PoA exterior, see BSP_RATIO and LIGHTMAP_LAYER
                   # a10 interiors at depth 1 (2026-10-19, item 5 of the perf list): a10a measured -3.6% triangles
                   "a10a": 1, "a10b": 1, "a10c": 1, "a10d": 1, "a10e": 1, "a10f": 1, "a10g": 1}
# Per-pixel lightmap layer (CE fidelity plan Phase E, project ruling 4): for these BSPs every opaque material with a lightmap and a free detail
# slot 1 gets a DETAIL_LAYER_LIGHTMAP layer (its lightmap page, bitmaps.pak (lightmap tag, page)), and bsp/<name>.dlu carries each vertex's
# lightmap uv (the DCBS v6 vertex reuses those two words for the octahedral normal). OpenCE draws the lightmap per pixel
# (rasterizer_xbox_environment.c _rasterizer_environment_lightmap_draw: the lightmap texture is a stage of the environment pass); the port's
# baked vertex colour cannot show the hull's lit panels and shadow edges. level.c draws the layer at OBJECT DETAIL Fidelity / Xtreme only.
LIGHTMAP_LAYER = {"a10_space"}
DETAIL_LAYER_LIGHTMAP = 0x40000000       # detail layer func flag: tag = lightmap bitmap tag | page << 16, uv = the .dlu lightmap uv
LM_LAYER = False                         # main sets it per BSP
# An entry such as {"a10a": 1} applies it to that BSP (rebuild with --bsp a10a and restage).
SPLIT_TEXELS = 4.0
SPLIT_DIFFERENCE = 0.1
LIGHTMAP_FILL = ((255, 255, 0), (255, 0, 0))   # what Halo fills a lightmap page's unused texels with


class LightPage:
    """One lightmap page for the split test: its texels (0..1) and which are padding (LIGHTMAP_FILL)."""

    def __init__(self, img):
        self.img = img
        self.height, self.width = img.shape[:2]
        px = np.rint(img * 255).astype(np.int32)
        self.fill = np.zeros(img.shape[:2], bool)
        for f in LIGHTMAP_FILL:
            self.fill |= (px == np.array(f)).all(-1)

    def colour(self, u, v):
        """halo-64 sample_lightmap: the texels within 1.5 (else 3) texels weighted by distance, padding left out (a vertex is often
        on the edge of its chart); None if there are none."""
        x, y = u * self.width - 0.5, v * self.height - 0.5
        for radius in (1.5, 3.0):
            x0, x1 = max(int(np.floor(x - radius)), 0), min(int(np.ceil(x + radius)), self.width - 1)
            y0, y1 = max(int(np.floor(y - radius)), 0), min(int(np.ceil(y + radius)), self.height - 1)
            if x0 > x1 or y0 > y1:
                continue
            gy, gx = np.mgrid[y0:y1 + 1, x0:x1 + 1]
            d = np.hypot(gx - x, gy - y)
            w = np.where((d <= radius) & ~self.fill[y0:y1 + 1, x0:x1 + 1], radius - d + 0.25, 0.0)
            total = w.sum()
            if total > 0:
                return (self.img[y0:y1 + 1, x0:x1 + 1] * w[..., None]).sum((0, 1)) / total
        return None


class LightSplitter:
    """Splits the triangles of one material's chunks.  Edge decisions are kept per BSP material so the chunks sharing an edge agree."""

    def __init__(self, page, depth):
        self.page, self.depth = page, depth
        self.edges = {}
        self.stats = [0, 0]   # triangles in, triangles out

    def wants(self, p, q):
        """Whether edge p-q (vertex rows x y z u v lu lv r g b) crosses a lightmap change."""
        key = tuple(sorted((tuple(np.round(p[:3], 4)), tuple(np.round(q[:3], 4)))))
        if key not in self.edges:
            pg = self.page
            texels = np.hypot((p[5] - q[5]) * pg.width, (p[6] - q[6]) * pg.height)
            mid = pg.colour((p[5] + q[5]) / 2, (p[6] + q[6]) / 2) if texels > SPLIT_TEXELS else None
            a, b = (pg.colour(p[5], p[6]), pg.colour(q[5], q[6])) if mid is not None else (None, None)
            # an end on padding has no colour of its own: its baked one stands in
            a = p[7:10] / LM_GAIN if mid is not None and a is None else a
            b = q[7:10] / LM_GAIN if mid is not None and b is None else b
            self.edges[key] = mid is not None and bool(np.abs(mid - (a + b) / 2).max() > SPLIT_DIFFERENCE)
        return self.edges[key]

    def split(self, v, idx, vn):
        """v (N,10), idx (T,3), vn (N,3) -> the same with split triangles and their new midpoint vertices."""
        verts, norms = list(v), list(vn)
        mids = {}
        img = self.page.img

        def midpoint(i, j):
            k = (i, j) if i < j else (j, i)
            if k not in mids:
                p, q = verts[i], verts[j]
                m = (p + q) / 2
                c = self.page.colour(m[5], m[6])
                if c is not None:   # lit from the lightmap there (the same bake as the vertices')
                    m[7:10] = np.clip(sample(img, np.array([m[5]]), np.array([m[6]]))[0] * LM_GAIN, 0, 1)
                n = norms[i] + norms[j]
                verts.append(m.astype(np.float32))
                norms.append(n / (np.linalg.norm(n) or 1.0))
                mids[k] = len(verts) - 1
            return mids[k]

        def recurse(a, b, c, depth):
            if depth >= self.depth:
                return [(a, b, c)]
            s = [self.wants(verts[a], verts[b]), self.wants(verts[b], verts[c]), self.wants(verts[c], verts[a])]
            if not any(s):
                return [(a, b, c)]
            mab = midpoint(a, b) if s[0] else None
            mbc = midpoint(b, c) if s[1] else None
            mca = midpoint(c, a) if s[2] else None
            if sum(s) == 3:
                kids = [(a, mab, mca), (mab, b, mbc), (mca, mbc, c), (mab, mbc, mca)]
            elif sum(s) == 1:
                if mab is not None:
                    kids = [(a, mab, c), (mab, b, c)]
                elif mbc is not None:
                    kids = [(a, b, mbc), (a, mbc, c)]
                else:
                    kids = [(a, b, mca), (mca, b, c)]
            elif mab is None:    # two edges: the corner between them, and the rest in two
                kids = [(c, mca, mbc), (a, b, mbc), (a, mbc, mca)]
            elif mbc is None:
                kids = [(a, mab, mca), (b, c, mca), (b, mca, mab)]
            else:
                kids = [(b, mbc, mab), (c, a, mab), (c, mab, mbc)]
            return [t for k in kids for t in recurse(*k, depth + 1)]

        out = [t for a, b, c in idx.tolist() for t in recurse(a, b, c, 0)]
        self.stats[0] += len(idx)
        self.stats[1] += len(out)
        return np.array(verts, np.float32), np.array(out, np.int64).reshape(-1, 3), np.array(norms, np.float32)


# LIGHTMAP REFIT (docs/plans/LIGHTMAP_REDO.md, 2026-10-30: option A on every map, gain stays LM_GAIN, no per pixel layer).
# A vertex colour sampled once from the page (the halo-64 way) interpolates badly across a triangle. The refit solves for the vertex colours that minimise the Gouraud
# interpolation error against the page (x LM_GAIN, clipped) at LM_FIT_POINTS random points of every triangle (matrix free conjugate gradient, three channels at once,
# padding texels excluded, a small pull toward the point sample keeps unseen vertices sane). Measured (phase 0): RMS error -18 .. -35 % at the same triangles, and the split
# depth can then drop. The depth is chosen per BSP from the measured error: the smallest of 0 .. today's depth whose RMS is within LM_FIT_TOLERANCE of the best, so the
# triangle and vertex counts are never higher than today's. The fit runs once per material over the WHOLE material mesh (split like the cluster loop splits it: the edge
# decisions and the midpoints are the same) and is looked up per vertex by position + lightmap uv, so neighbouring clusters share one colour (no seams).
# --no-fit builds the old point sampled bake. LIGHTMAP_LAYER and halo-64 BSPs keep the old path.
LM_FIT = True
LM_FIT_POINTS = 6
LM_FIT_ITERS = 60
LM_FIT_LAMBDA = 0.02
LM_FIT_TOLERANCE = 0.05
LM_FIT_EVAL_POINTS = 3
LM_FIT_SEED = 20261030
LM_FIT_FIXED_DEPTH = None   # main: --split-depth N forces the fit depth


def lm_key_rows(rows):
    """Lookup keys of vertex rows (x y z u v lu lv r g b): the position to 1e-4 and the lightmap uv as the stored int16 (exact)."""
    pos = np.round(rows[:, :3].astype(np.float64), 4)
    lu = np.rint(rows[:, 5].astype(np.float64) * 32767.0).astype(np.int64)
    lv = np.rint(rows[:, 6].astype(np.float64) * 32767.0).astype(np.int64)
    return [(float(a), float(b), float(c), int(d), int(e)) for (a, b, c), d, e in zip(pos, lu, lv)]


def fit_vertex_colours(a, tris, page, gain, rng):
    """(N,3) least squares vertex colours of the mesh (a: vertex rows, tris: (T,3)) against `page`."""
    img = page.img
    nv = len(a)
    if not len(tris):
        return np.clip(sample(img, a[:, 5], a[:, 6]) * gain, 0, 1)
    b = rng.dirichlet([1, 1, 1], size=(len(tris), LM_FIT_POINTS)).reshape(-1, 3)
    T = np.repeat(tris, LM_FIT_POINTS, axis=0)
    uu = a[T[:, 0], 5] * b[:, 0] + a[T[:, 1], 5] * b[:, 1] + a[T[:, 2], 5] * b[:, 2]
    vv = a[T[:, 0], 6] * b[:, 0] + a[T[:, 1], 6] * b[:, 1] + a[T[:, 2], 6] * b[:, 2]
    px = np.minimum((uu * page.width).astype(int), page.width - 1)
    py = np.minimum((vv * page.height).astype(int), page.height - 1)
    ok = (~page.fill[py, px]).astype(np.float64)
    y = np.clip(sample(img, uu, vv) * gain, 0, 1)
    x0 = np.clip(sample(img, a[:, 5], a[:, 6]) * gain, 0, 1)

    def apply(c):   # (nv,3) -> (points,3): the interpolated colour at every sample point
        return (c[T[:, 0]] * b[:, :1] + c[T[:, 1]] * b[:, 1:2] + c[T[:, 2]] * b[:, 2:3]) * ok[:, None]

    def apply_t(r):   # (points,3) -> (nv,3)
        out = np.zeros((nv, 3))
        for k in range(3):
            for ch in range(3):
                out[:, ch] += np.bincount(T[:, k], weights=r[:, ch] * b[:, k] * ok, minlength=nv)
        return out

    def hess(c):
        return apply_t(apply(c)) + LM_FIT_LAMBDA * c
    rhs = apply_t(y * ok[:, None]) + LM_FIT_LAMBDA * x0
    c = x0.copy()
    r = rhs - hess(c)
    d = r.copy()
    rs = float((r * r).sum())
    for _ in range(LM_FIT_ITERS):
        hd = hess(d)
        alpha = rs / max(float((d * hd).sum()), 1e-12)
        c += alpha * d
        r -= alpha * hd
        rs2 = float((r * r).sum())
        if rs2 < 1e-10:
            break
        d = r + (rs2 / rs) * d
        rs = rs2
    return np.clip(c, 0, 1)


def lm_interp_error(a, tris, page, gain, rng):
    """RMS of (Gouraud colour - page x gain clipped) at LM_FIT_EVAL_POINTS random points of every triangle (padding skipped), 0..1 scale."""
    if not len(tris):
        return 0.0, 0
    b = rng.dirichlet([1, 1, 1], size=(len(tris), LM_FIT_EVAL_POINTS)).reshape(-1, 3)
    T = np.repeat(tris, LM_FIT_EVAL_POINTS, axis=0)
    uu = a[T[:, 0], 5] * b[:, 0] + a[T[:, 1], 5] * b[:, 1] + a[T[:, 2], 5] * b[:, 2]
    vv = a[T[:, 0], 6] * b[:, 0] + a[T[:, 1], 6] * b[:, 1] + a[T[:, 2], 6] * b[:, 2]
    px = np.minimum((uu * page.width).astype(int), page.width - 1)
    py = np.minimum((vv * page.height).astype(int), page.height - 1)
    ok = ~page.fill[py, px]
    cur = a[T[:, 0], 7:10] * b[:, :1] + a[T[:, 1], 7:10] * b[:, 1:2] + a[T[:, 2], 7:10] * b[:, 2:3]
    d = (cur - np.clip(sample(page.img, uu, vv) * gain, 0, 1))[ok]
    return float((d * d).sum()), int(d.size)


def lm_fit_plan(inputs, pages, today_depth, gain, fixed_depth=None):
    """inputs: [(material index, lightmap page index, vertex rows, triangles, normals)] of the lit materials, pages: {page index: LightPage}.
    -> dict(depth, rms_today, rms_fit, rms_by_depth, tris_today, tris_fit, verts_today, verts_fit, lookup {material index: {key: (r, g, b)}}).
    Deterministic: every random draw comes from rngs seeded with LM_FIT_SEED and the material index."""
    depths = [fixed_depth] if fixed_depth is not None else list(range(today_depth + 1))
    by_depth = {}
    for d in sorted(set(depths) | {today_depth}):
        sq = cnt = 0.0
        tris = verts = 0
        fits = {}
        sq_pt = cnt_pt = 0.0
        for mi, lm_i, arr, mtri, nrm in inputs:
            page = pages[lm_i]
            a = arr.copy()
            a[:, 7:10] = np.clip(sample(page.img, a[:, 5], a[:, 6]) * gain, 0, 1)
            t = mtri
            if d > 0:
                a, t, _ = LightSplitter(page, d).split(a, mtri, nrm)
            tris += len(t)
            verts += len(a)
            if d == today_depth:   # today's bake (point sampled) at today's depth: the reference error
                e, c = lm_interp_error(a, t, page, gain, np.random.default_rng([LM_FIT_SEED, mi, 1]))
                sq_pt += e
                cnt_pt += c
            if d in depths:
                a = a.copy()
                a[:, 7:10] = fit_vertex_colours(a, t, page, gain, np.random.default_rng([LM_FIT_SEED, mi, 2]))
                e, c = lm_interp_error(a, t, page, gain, np.random.default_rng([LM_FIT_SEED, mi, 1]))
                sq += e
                cnt += c
                fits[mi] = a
        by_depth[d] = dict(rms=float(np.sqrt(sq / max(cnt, 1))), tris=tris, verts=verts, fits=fits, rms_point=float(np.sqrt(sq_pt / max(cnt_pt, 1))))
    best = min(by_depth[d]["rms"] for d in depths)
    chosen = min(d for d in depths if by_depth[d]["rms"] <= best * (1.0 + LM_FIT_TOLERANCE))
    pick, today = by_depth[chosen], by_depth[today_depth]
    lookup = {}
    for mi, a in pick["fits"].items():
        keys = lm_key_rows(a)
        acc = {}
        for k, rgb in zip(keys, a[:, 7:10]):
            acc.setdefault(k, []).append(rgb)
        lookup[mi] = {k: np.mean(v, axis=0).astype(np.float32) for k, v in acc.items()}
    return dict(depth=chosen, rms_today=today["rms_point"], rms_fit=pick["rms"], rms_by_depth={d: round(by_depth[d]["rms"], 4) for d in depths},
                tris_today=today["tris"], tris_fit=pick["tris"], verts_today=today["verts"], verts_fit=pick["verts"], lookup=lookup)


def lit_material_inputs(n, tri, lm_imgs):
    """The refit's inputs read from a BSP node the way convert() reads them: [(material number, lightmap page index, vertex rows, triangles, normals)] of every lit material
    (the numbering of the materials that have a lightmap and triangles; convert() numbers ALL materials, this list is for tests and tools)."""
    out = []
    for lm_i, lm in enumerate(n["lightmaps"]):
        if lm_i >= len(lm_imgs) or lm_imgs[lm_i] is None:
            continue
        for mat in lm["materials"]:
            cnt = mat["rendered vertices count"]
            raw = mat["compressed vertices"].bytes()
            raw_u = mat["uncompressed vertices"].bytes() if not raw else b""
            if raw:
                if not cnt or len(raw) < cnt * 40:
                    continue
                rv = np.frombuffer(raw, dtype=np.dtype([("p", "<f4", 3), ("n", "<u4"), ("b", "<u4"), ("t", "<u4"), ("uv", "<f4", 2)]), count=cnt)
                lv = np.frombuffer(raw, dtype=np.dtype([("n", "<u4"), ("u", "<i2"), ("v", "<i2")]), count=cnt, offset=cnt * 32)
                arr = np.ones((cnt, 10), np.float32)
                arr[:, 0:3] = rv["p"]
                arr[:, 3:5] = rv["uv"]
                arr[:, 5] = lv["u"] / 32767.0
                arr[:, 6] = lv["v"] / 32767.0
                nrm = unpack_normal(rv["n"]).astype(np.float32)
            elif raw_u:
                if not cnt or len(raw_u) < cnt * 76:
                    continue
                rv = np.frombuffer(raw_u, dtype=np.dtype([("p", "<f4", 3), ("n", "<f4", 3), ("b", "<f4", 3), ("t", "<f4", 3), ("uv", "<f4", 2)]), count=cnt)
                lv = np.frombuffer(raw_u, dtype=np.dtype([("n", "<f4", 3), ("u", "<f4"), ("v", "<f4")]), count=cnt, offset=cnt * 56)
                arr = np.ones((cnt, 10), np.float32)
                arr[:, 0:3] = rv["p"]
                arr[:, 3:5] = rv["uv"]
                arr[:, 5] = lv["u"]
                arr[:, 6] = lv["v"]
                nrm = rv["n"].astype(np.float32)
            else:
                continue
            first, count = mat["surfaces"], mat["surface count"]
            mt = tri[first:first + count].astype(np.int64)
            mt = mt[(mt < cnt).all(1)]
            if len(mt):
                out.append((len(out), lm_i, arr, mt, nrm))
    return out


def apply_lm_fit(v, lookup):
    """v: the vertex rows of one chunk mesh -> a copy whose lit colour is the refit one where the lookup knows the vertex (position + lightmap uv). -> (rows, hits)."""
    out = v.copy()
    hits = 0
    for i, k in enumerate(lm_key_rows(v)):
        rgb = lookup.get(k)
        if rgb is not None:
            out[i, 7:10] = rgb
            hits += 1
    return out, hits


_SCRATCH = []


def _scratch():
    if not _SCRATCH:
        import tempfile
        from PIL import Image
        d = Path(tempfile.mkdtemp(prefix="dcbsp_"))
        Image.new("RGB", (2, 2)).save(d / "t.png")
        (d / "m.mtl").write_text("newmtl m\nmap_Kd t.png\n")
        _SCRATCH.append(d)
    return _SCRATCH[0]


def decimate_halo64(v, idx, ratio):
    """halo-64 quadric edge collapse (decimate.py) of one chunk: half-edge collapses onto existing vertices, so positions, UVs and baked
    colours are the source's; open edges (the chunk outline) never move, so neighbouring chunks keep meeting."""
    n = len(idx)
    target = int(n * ratio)
    if ratio >= 1 or n < 24 or target >= n:
        return v, idx
    verts = [(0, (float(p[0]), float(p[1]), float(p[2])), (float(p[3]), float(p[4]))) for p in v[:, :5]]
    out = decimate_mod.decimate(verts, [tuple(int(i) for i in t) for t in idx], target, False, None, LOCK_OPEN)
    if not out:
        return v, idx
    return v, np.asarray(out, np.int64).reshape(-1, 3)


# Back-face chunks (PERF_NOTES 2026-10-19): a cell's triangles are split by the axis their normal mostly points along (6 buckets), so a
# chunk is roughly one facing. Its normal cone goes to bsp/<name>.dcn and the runtime skips, before any vertex transform, a chunk whose every
# triangle faces away from the eye (it would cull them one by one after transforming them anyway). Measured on a10a: with the old chunks 1%
# of the vertices were in a wholly back-facing chunk, with the buckets about 18% by the conservative cone test. Buckets under
# NORMAL_BUCKET_MIN triangles stay together in one mixed chunk (wide cone, never skipped).
NORMAL_BUCKET_MIN = 24
CONE_MIN_COS = 0.17      # a cone wider than about 80 degrees is not worth testing: tan written as -1, never skipped


def normal_buckets(p, idx):
    """[triangle index arrays]: by the dominant axis and sign of each triangle's normal, small buckets merged."""
    n = np.cross(p[idx[:, 1]] - p[idx[:, 0]], p[idx[:, 2]] - p[idx[:, 0]])
    axis = np.argmax(np.abs(n), 1)
    key = axis * 2 + (n[np.arange(len(n)), axis] < 0)
    groups, rest = [], []
    for k in np.unique(key):
        sel = np.nonzero(key == k)[0]
        (groups if len(sel) >= NORMAL_BUCKET_MIN else rest).append(sel)
    if rest:
        groups.append(np.concatenate(rest))
    return groups or [np.arange(len(idx))]


def chunk_cone(p, idx, two_sided):
    """(axis xyz, tan of the half angle or -1, min over vertices of p . axis, centre xyz, radius) of one chunk."""
    if two_sided or not len(idx):
        return (0.0, 0.0, 1.0, -1.0, 0.0, 0.0, 0.0, 0.0, 0.0)
    n = np.cross(p[idx[:, 1]] - p[idx[:, 0]], p[idx[:, 2]] - p[idx[:, 0]]).astype(np.float64)
    ln = np.linalg.norm(n, axis=1)
    n = n[ln > 1e-12] / ln[ln > 1e-12, None]
    lo, hi = p.min(0).astype(np.float64), p.max(0).astype(np.float64)
    c = (lo + hi) / 2
    r = float(np.max(np.linalg.norm(p - c, axis=1))) if len(p) else 0.0
    if not len(n):
        return (0.0, 0.0, 1.0, -1.0, 0.0, *c, r)
    ax = n.sum(0)
    la = np.linalg.norm(ax)
    if la < 1e-9:
        return (0.0, 0.0, 1.0, -1.0, 0.0, *c, r)
    ax /= la
    cmin = float(np.min(n @ ax))
    if cmin <= CONE_MIN_COS:
        return (*ax, -1.0, 0.0, *c, r)
    tan = float(np.sqrt(max(0.0, 1.0 - cmin * cmin)) / cmin)
    return (*ax, tan, float(np.min(p.astype(np.float64) @ ax)), *c, r)


def pack_cones(cones):
    """bsp/<name>.dcn: 'DCNC' | count u32 | count x 10 f32 (chunk_cone, then the chunk's cell group as a float), one per chunk in chunk
    order. The chunks of one cell group are consecutive: the runtime tests the group's box once (the box the cell had before the facing
    split), so the split adds no box tests."""
    return b"DCNC" + struct.pack("<I", len(cones)) + b"".join(struct.pack("<10f", *c) for c in cones)


def lightmap_layers(n, mats, chunks, lm_imgs):
    """LIGHTMAP_LAYER: put the per-pixel lightmap layer in detail slot 1 of every opaque (kind 0) material that has lightmap vertices and a
    decodable page, no hand-imported chunk (its vertices carry no lightmap uv) and a free slot 1 (a real micro detail map wins: one extra
    pass per material at most). Layer = (lightmap tag | page << 16, 1, 1, unlimited, DETAIL_LAYER_LIGHTMAP | double biased multiply): the
    runtime draws 2 x frame x (page texel x LM_GAIN / 2) over a white base, i.e. base x page x LM_GAIN, the same gain the baked vertex colour
    uses. -> the number of materials given the layer."""
    lmdep = n["lightmaps bitmap"]
    if not lmdep or not lmdep.tag:
        return 0
    imported = {mi for (_, mi) in OVERRIDE}
    pages = [lm["bitmap"] for lm in n["lightmaps"]]
    done = 0
    for mi, mt in enumerate(mats):
        lm_i = mt["lightmap"]
        if mt["kind"] != 0 or lm_i < 0 or mi in imported or mt["detail"][1][0] != DETAIL_NONE[0]:
            continue
        page = pages[lm_i] if lm_i < len(pages) else -1
        if not 0 <= page < len(lm_imgs) or lm_imgs[page] is None or page > 0xFF:
            continue
        mt["detail"] = [mt["detail"][0], ((lmdep.tag.index & 0xFFFF) | page << 16, 1.0, 1.0, DETAIL_FAR_UNLIMITED,
                                          DETAIL_LAYER_LIGHTMAP | DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY)]
        done += 1
    return done


def pack_lmuv(uv, gain):
    """bsp/<name>.dlu: 'DCLU' | version u32 (1) | vertex count u32 | gain f32 (LM_GAIN / 2: the layer's vertex colour) | count x (u16 u, u16 v),
    the lightmap uv of every DCBS vertex in vertex order, 0..1 as 0..65535."""
    q = np.clip(np.rint(np.clip(uv, 0.0, 1.0) * 65535.0), 0, 65535).astype("<u2")
    return b"DCLU" + struct.pack("<IIf", 1, len(uv), gain) + q.tobytes()


def decimate_cluster_halo64(vs, idxs, ratio):
    """decimate_halo64 over one cluster's materials at once: every material's vertices in one list, a vertex's texture island key carries
    its material, so a collapse never moves a corner into another material, and the vertices where two materials meet weld by position
    (decimate.py groups by node and position) and move together, which keeps those borders closed. Only the cluster's own outline stays
    locked (lock_open). -> {list position: idx} for the materials whose triangles changed."""
    n = sum(len(i) for i in idxs)
    target = int(n * ratio)
    if ratio >= 1 or n < 24 or target >= n:
        return {}
    verts, tris, base, owner = [], [], [], []
    for k, (v, idx) in enumerate(zip(vs, idxs)):
        base.append(len(verts))
        verts += [(0, (float(p[0]), float(p[1]), float(p[2])), (k, float(p[3]), float(p[4]))) for p in v[:, :5]]
        tris += [tuple(int(i) + base[k] for i in t) for t in idx]
        owner += [k] * len(v)
    out = decimate_mod.decimate(verts, tris, target, False, None, LOCK_OPEN)
    if not out:
        return {}
    result = {k: [] for k in range(len(vs))}
    for t in out:
        k = owner[t[0]]
        result[k].append([i - base[k] for i in t])
    return {k: np.asarray(r, np.int64).reshape(-1, 3) for k, r in result.items()}


def decimate(v, idx, ratio):
    """Quadric edge collapse of one chunk with texture seams preserved (MeshLab, wedge UVs).
    v: (N,10) x y z u v lu lv r g b; idx: (T,3).  Vertices are welded by position, UVs travel per face corner, so
    planar faces with continuous UVs collapse while UV seams and the chunk outline (no cracks between chunks) stay.
    Baked colours are re-sampled from the nearest original vertex."""
    import pymeshlab
    n = len(idx)
    if ratio >= 1 or n < 24:
        return v, idx
    pos, inv = np.unique(np.round(v[:, :3] * 1000).astype(np.int64), axis=0, return_inverse=True)
    inv = inv.reshape(-1)
    wf = inv[idx]
    keep = (wf[:, 0] != wf[:, 1]) & (wf[:, 1] != wf[:, 2]) & (wf[:, 0] != wf[:, 2])
    wf, corner_uv = wf[keep], v[idx[keep]][:, :, 3:5].reshape(-1, 2).astype(np.float64)
    if len(wf) < 24:
        return v, idx
    wpos = pos / 1000.0
    cnt = np.bincount(inv, minlength=len(pos)).astype(np.float64)
    wcol = np.stack([np.bincount(inv, weights=v[:, 7 + c], minlength=len(pos)) / cnt for c in range(3)], 1)
    # MeshLab only accepts wedge UVs from a file that names a texture, so go through a tiny OBJ + dummy material
    tmp = _scratch()
    lines = ["mtllib m.mtl", "usemtl m"]
    lines += ["v %.5f %.5f %.5f" % tuple(p_) for p_ in wpos]
    lines += ["vt %.6f %.6f" % tuple(t_) for t_ in corner_uv]
    lines += ["f %d/%d %d/%d %d/%d" % (a + 1, 3 * i + 1, b + 1, 3 * i + 2, c + 1, 3 * i + 3) for i, (a, b, c) in enumerate(wf)]
    (tmp / "c.obj").write_text("\n".join(lines))
    ms = pymeshlab.MeshSet()
    ms.load_new_mesh(str(tmp / "c.obj"))
    ms.meshing_decimation_quadric_edge_collapse_with_texture(
        targetfacenum=max(8, int(len(wf) * ratio)), qualitythr=QUALITY, extratcoordw=1.0, preserveboundary=PRESERVE_BOUNDARY,
        boundaryweight=1.0, optimalplacement=False, preservenormal=True, planarquadric=True)
    m2 = ms.current_mesh()
    nv, nf, wuv = m2.vertex_matrix(), m2.face_matrix(), m2.wedge_tex_coord_matrix()
    if len(nf) == 0:
        return v, idx
    # one output vertex per (position, uv) pair
    key = np.concatenate([nf.reshape(-1, 1).astype(np.float64), np.round(wuv * 4096)], 1)
    uniq, first, out_idx = np.unique(key, axis=0, return_index=True, return_inverse=True)
    out_idx = out_idx.reshape(-1)
    vi = nf.reshape(-1)[first]
    out = np.zeros((len(uniq), 10), np.float32)
    out[:, :3] = nv[vi]
    out[:, 3:5] = wuv[first]
    near = np.empty(len(vi), np.int64)
    for i in range(0, len(vi), 1024):
        d = ((nv[vi[i:i + 1024], None, :] - wpos[None, :, :]) ** 2).sum(-1)
        near[i:i + 1024] = d.argmin(1)
    out[:, 7:10] = wcol[near]
    return out, out_idx.reshape(-1, 3)


def strip_triangles(stream):
    """The triangles of a chunk's strip stream (strip_indices), with their winding."""
    out, i = [], 0
    while i < len(stream):
        n = int(stream[i])
        st = [int(x) for x in stream[i + 1:i + 1 + n]]
        i += 1 + n
        for k in range(n - 2):
            out.append((st[k], st[k + 1], st[k + 2]) if k % 2 == 0 else (st[k + 1], st[k], st[k + 2]))
    return out


def align(buf, n=32):
    while len(buf) % n:
        buf.append(0)


def bsp_node(m, entry):
    start, size, addr = entry["bsp start"], entry["bsp size"], entry["bsp address"]
    m.regions[:] = [(addr, addr + size, start)]  # BSP address windows overlap between BSPs: one at a time
    ptr = struct.unpack_from("<I", m.data, start)[0]
    return ht.Node(m, "ScenarioStructureBSP", m.a2o(ptr))


def player_start(m, lo, hi, chunks):
    """(x, y, z, yaw): first scenario player start inside this BSP's bounds, else the middle of cluster 0."""
    for p in m.find("scnr")[0].node["player starting locations"]:
        x, y, z = p["position"]
        if all(lo[i] - 0.5 <= v <= hi[i] + 0.5 for i, v in enumerate((x, y, z))):
            return (x, y, z + 0.6, p["facing"])
    first = [c for c in chunks if c["cluster"] == chunks[0]["cluster"]]
    a = np.min([c["lo"] for c in first], 0)
    b = np.max([c["hi"] for c in first], 0)
    c = (a + b) / 2
    return (float(c[0]), float(c[1]), float(c[2]), 0.0)


DCBS_ORDER = ["materials", "clusters", "chunks", "vertices", "indices", "portals", "portal_verts", "detail_layers", "world_env"]


def pack_dcbs(blobs, counts, lo, hi, lightmap_tag, start, texanim=b""):
    """Header + 32-byte aligned sections (layout in the module docstring). The 7 section offsets name the v4 sections;
    v5 detail and v6 world reflection side blobs use the remaining header words. texanim (texanim.bsp_table, CE fidelity Phase C): records
    of the animated materials; with any, the file is version 7 with a 160 B header (@128 offset, @132 count), else version 6 byte for byte."""
    hdr_size = 160 if texanim else 128
    offs, pos = [], hdr_size
    for k in DCBS_ORDER:
        pos = (pos + 31) & ~31
        offs.append(pos)
        pos += len(blobs[k])
    header = b"DCBS" + struct.pack("<I7I6fI7I4fIIII", 7 if texanim else 6, *counts, *lo, *hi, lightmap_tag, *offs[:7], *start,
                                    offs[7], counts[0], offs[8], counts[0])
    out = bytearray(header)
    out += bytes(hdr_size - len(out))
    for k, off in zip(DCBS_ORDER, offs):
        out += bytes(off - len(out))
        out += blobs[k]
    if texanim:   # v7: the texanim table last, 32 B aligned
        align(out)
        struct.pack_into("<II", out, 128, len(out), len(texanim) // ta.RECORD.size)
        out += texanim
    return out

def convert_set(m, entry):
    """A structure BSP without surfaces (d40_space: the set x70's space shots fly through, OpenCE draws only its sky and the objects): a DCBS
    with its clusters (the sky index of each) and nothing to draw, walk or trace. level.c load_assets lets a cluster with no chunk span the world,
    so cluster_at finds it and the sky of the cluster is drawn."""
    n = bsp_node(m, entry)
    blobs = {k: b"" for k in DCBS_ORDER}
    blobs["clusters"] = b"".join(struct.pack("<IIIIhhhh8x", 0, 0, 0, 0, cl["sky"], cl["fog"], cl["sound environment"], cl["background sound"])
                                 for cl in n["clusters"])
    counts = [0, len(n["clusters"]), 0, 0, 0, 0, 0]
    out = pack_dcbs(blobs, counts, (0.0, 0.0, 0.0), (0.0, 0.0, 0.0), 0xFFFFFFFF, (0.0, 0.0, 0.0, 0.0))
    return bytes(out), dict(clusters=len(n["clusters"]), skies=[cl["sky"] for cl in n["clusters"]], bytes=len(out), set_only=True)


def convert(m, entry, tag_by_id, with_obj=False):
    n = bsp_node(m, entry)
    bsp_short = str(entry["structure bsp"].path).rsplit("\\", 1)[-1]   # #110: a10 BSPs keep their colours
    surf = n["surfaces"]
    tri = np.frombuffer(m.data, dtype="<u2", count=len(surf) * 3, offset=surf[0].off).reshape(-1, 3)
    # materials: flatten lightmap -> material lists
    mats, mat_of_surface = [], np.full(len(surf), -1, np.int32)
    verts = []  # per material: (N,10) float32  x y z u v lu lv r g b (baked lightmap colour)
    norms = []  # per material: (N,3) vertex normals (winding, orient())
    splitters = []  # per material: LightSplitter, or None (no lightmap / splitting off)
    lit_mats = []   # (material index, lightmap page, vertex rows, triangles, normals) of every lit material: the refit's inputs
    pages = {}
    lm_imgs = lightmap_images(m, n["lightmaps bitmap"])
    for lm_i, lm in enumerate(n["lightmaps"]):
        for mat in lm["materials"]:
            cnt = mat["rendered vertices count"]
            data = mat["compressed vertices"]
            raw = data.bytes()
            raw_u = mat["uncompressed vertices"].bytes() if not raw else b""
            if raw:
                has_lm = len(raw) >= cnt * 40
                if cnt and len(raw) < cnt * 32:
                    raise ValueError("vertex data too small")
                if cnt:
                    rv = np.frombuffer(raw, dtype=np.dtype([("p", "<f4", 3), ("n", "<u4"), ("b", "<u4"), ("t", "<u4"), ("uv", "<f4", 2)]), count=cnt)
                    arr = np.ones((cnt, 10), np.float32)
                    arr[:, 0:3] = rv["p"]
                    arr[:, 3:5] = rv["uv"]
                    nrm = unpack_normal(rv["n"]).astype(np.float32)
                    if has_lm:
                        lv = np.frombuffer(raw, dtype=np.dtype([("n", "<u4"), ("u", "<i2"), ("v", "<i2")]), count=cnt, offset=cnt * 32)
                        arr[:, 5] = lv["u"] / 32767.0
                        arr[:, 6] = lv["v"] / 32767.0
                        if lm_i < len(lm_imgs) and lm_imgs[lm_i] is not None:
                            arr[:, 7:10] = np.clip(sample(lm_imgs[lm_i], arr[:, 5], arr[:, 6]) * LM_GAIN, 0, 1)
                    k = stage_constant(mat["shader"]) if not bsp_short.startswith("a10") else None
                    if k:
                        arr[:, 7:10] *= np.array(k, np.float32)   # #110 the stage's constant colour (stage_constant)
                else:
                    arr = np.zeros((0, 10), np.float32)
                    nrm = np.zeros((0, 3), np.float32)
            elif raw_u:
                has_lm = len(raw_u) >= cnt * 76
                if cnt and len(raw_u) < cnt * 56:
                    raise ValueError("uncompressed vertex data too small")
                if cnt:
                    rv = np.frombuffer(raw_u, dtype=np.dtype([("p", "<f4", 3), ("n", "<f4", 3), ("b", "<f4", 3), ("t", "<f4", 3), ("uv", "<f4", 2)]), count=cnt)
                    arr = np.ones((cnt, 10), np.float32)
                    arr[:, 0:3] = rv["p"]
                    arr[:, 3:5] = rv["uv"]
                    nrm = rv["n"].astype(np.float32)
                    if has_lm:
                        lv = np.frombuffer(raw_u, dtype=np.dtype([("n", "<f4", 3), ("u", "<f4"), ("v", "<f4")]), count=cnt, offset=cnt * 56)
                        arr[:, 5] = lv["u"]
                        arr[:, 6] = lv["v"]
                        if lm_i < len(lm_imgs) and lm_imgs[lm_i] is not None:
                            arr[:, 7:10] = np.clip(sample(lm_imgs[lm_i], arr[:, 5], arr[:, 6]) * LM_GAIN, 0, 1)
                    k = stage_constant(mat["shader"]) if not bsp_short.startswith("a10") else None
                    if k:
                        arr[:, 7:10] *= np.array(k, np.float32)
                else:
                    arr = np.zeros((0, 10), np.float32)
                    nrm = np.zeros((0, 3), np.float32)
            else:
                has_lm = False
                arr = np.zeros((0, 10), np.float32)
                nrm = np.zeros((0, 3), np.float32)
            first, count = mat["surfaces"], mat["surface count"]
            mat_of_surface[first:first + count] = len(mats)
            shader = mat["shader"]
            bm, kind = base_map(shader)
            mtri = tri[first:first + count].astype(np.int64)
            mtri = mtri[(mtri < len(arr)).all(1)] if len(mtri) else mtri
            ratio = uv_ratio(arr[:, :3], arr[:, 3:5], mtri)
            mats.append(dict(surf=surf_scroll(shader), flow=flow_base(shader), detail=detail_layers(shader, kind, ratio), water_rows=water_rows_of(shader), env=world_env(shader, kind, len(mats)), uv_ratio=ratio,shader=shader.tag.index if shader else 0xFFFFFFFF, base=0xFFFFFFFF if bm is None else bm, kind=kind, shader_path=shader.path if shader else None,
                             two_sided=two_sided(shader), wind=[0, 0, 0],
                             lightmap=lm_i if has_lm else -1, flags=mat["flags"], first=first, count=count))
            verts.append(arr)
            norms.append(nrm)
            lit = has_lm and cnt and lm_i < len(lm_imgs) and lm_imgs[lm_i] is not None
            splitters.append(None)   # created below, once the refit has chosen the depth
            if lit:
                lit_mats.append((len(mats) - 1, lm_i, arr, mtri, nrm))
    fit_plan = None
    eff_depth = SPLIT_DEPTH
    fit_hits = [0, 0]   # vertices found in the refit lookup / vertices of the lit meshes that went through it
    if LM_FIT and lit_mats and not USE_HALO64 and not LM_LAYER:
        for mi_, lm_i_, *_ in lit_mats:
            pages.setdefault(lm_i_, LightPage(lm_imgs[lm_i_]))
        fit_plan = lm_fit_plan([(mi_, lm_i_, a_, t_, nr_) for mi_, lm_i_, a_, t_, nr_ in lit_mats if len(t_)], pages, SPLIT_DEPTH, LM_GAIN, LM_FIT_FIXED_DEPTH)
        eff_depth = fit_plan["depth"]
    if eff_depth > 0:
        for mi_, lm_i_, *_ in lit_mats:
            splitters[mi_] = LightSplitter(pages.setdefault(lm_i_, LightPage(lm_imgs[lm_i_])), eff_depth)
    # cluster -> surfaces via subclusters
    cluster_surfaces = []
    owner = np.full(len(surf), -1, np.int32)
    listed_by = {}   # surface -> bit mask of EVERY cluster that lists it (a surface where clusters meet is listed by several)
    for ci, cl in enumerate(n["clusters"]):
        for sc_ in cl["subclusters"]:
            for si in sc_["surface indices"]:
                s_ = si["index"]
                if 0 <= s_ < len(surf):
                    listed_by[s_] = listed_by.get(s_, 0) | (1 << ci)
                    if owner[s_] < 0:
                        owner[s_] = ci
        for si in cl["surface indices"]:
            s_ = si["index"]
            if 0 <= s_ < len(surf):
                listed_by[s_] = listed_by.get(s_, 0) | (1 << ci)
                if owner[s_] < 0:
                    owner[s_] = ci
    orphan = int((owner < 0).sum())
    owner[owner < 0] = 0  # unreferenced surfaces fall into cluster 0 (rare; reported)

    cl_count = len(n["clusters"])
    sub_bounds = [subcluster_bounds(cl) for cl in n["clusters"]]
    out_verts, out_idx, chunks = [], [], []
    lm_uv = []   # per chunk (N,2) lightmap uv, in vertex order
    group_next = 0
    vbase = ibase = 0
    tri_count = strip_count = 0
    cluster_first = []
    prep_all = []   # (ci, prepared): the decimated chunks of each cluster, wound together below (wind_bsp)
    for ci in range(cl_count):
        sel = np.nonzero(owner == ci)[0]
        if not len(sel):
            continue
        by_mat = {}
        for s_ in sel:
            by_mat.setdefault(int(mat_of_surface[s_]), []).append(s_)
        prepared = {}
        for mi, ss in sorted(by_mat.items()):
            if mi < 0:
                continue
            mat = mats[mi]
            local = tri[ss]  # indices are relative to the material's vertex array
            used, inv = np.unique(local, return_inverse=True)
            v = verts[mi][used]
            vn = norms[mi][used]
            idx = inv.reshape(-1, 3)
            v_in, vn_in = v, vn
            if CAPTURE:
                CAPTURE(ci, mi, mat, v, idx)
            if (ci, mi) in OVERRIDE:
                if fit_plan is not None and mi in fit_plan["lookup"] and len(v):   # a hand cut takes its colours from the source vertices: the refit ones
                    v, hits = apply_lm_fit(v, fit_plan["lookup"][mi])
                    fit_hits[0] += hits
                    fit_hits[1] += len(v)
                    v_in = v
                v, idx = OVERRIDE[(ci, mi)](v, idx)
            else:
                limit = FLOW_MAX_EDGE if is_flow(mat) else WATER_MAX_EDGE if is_water(mat) else 0.0
                if limit and len(idx):   # flowing shapes: the shape's alpha is sampled per vertex, so their triangles must be fine enough for its silhouette
                    v, idx, vn = subdivide_long_edges(v, idx, vn, limit)
                    v_in, vn_in = v, vn
                if splitters[mi] and not USE_HALO64:   # a halo-64 BSP splits after its collapse (below)
                    v, idx, vn = splitters[mi].split(v, idx, vn)
                    v_in, vn_in = v, vn
                if fit_plan is not None and mi in fit_plan["lookup"] and len(v):   # the refit colours (lightmap redo, option A)
                    v, hits = apply_lm_fit(v, fit_plan["lookup"][mi])
                    fit_hits[0] += hits
                    fit_hits[1] += len(v)
                    v_in = v
                if not USE_HALO64:
                    v, idx = decimate(v, idx, RATIO)
            prepared[mi] = (ss, v, idx, v_in, vn_in)
        if USE_HALO64:   # one collapse per cluster over all its materials: their borders weld by position and move together
            joint = [mi for mi in prepared if (ci, mi) not in OVERRIDE]
            for mi, idx in decimate_cluster_halo64([prepared[mi][1] for mi in joint], [prepared[mi][2] for mi in joint], RATIO).items():
                if mats[joint[mi]]["shader_path"] in DECIMATE_KEEP:
                    ss, v, _, v_in, vn_in = prepared[joint[mi]]
                    v = v.copy()
                    v[:, :3] += DECIMATE_KEEP_LIFT * vn_in[:, :3]   # DECIMATE_KEEP: the source triangles stay, a hair off the hull (no z fight)
                    prepared[joint[mi]] = (ss, v, prepared[joint[mi]][2], v, vn_in)
                    continue
                ss, v, _, v_in, vn_in = prepared[joint[mi]]
                prepared[joint[mi]] = (ss, v, idx, v_in, vn_in)
            for mi in joint:   # then the lightmap split on the collapsed triangles (v is still the material's own vertex list, vn_in its normals)
                if splitters[mi] and len(prepared[mi][2]):
                    ss, v, idx, _, vn_in = prepared[mi]
                    v, idx, vn = splitters[mi].split(v, idx, vn_in)
                    prepared[mi] = (ss, v, idx, v, vn)
        prep_all.append((ci, prepared))
    wound = wind_bsp(prep_all, mats)   # every chunk's triangles wound against their neighbours (orient_groups)
    for ci in range(cl_count):
        cluster_first.append(len(chunks))
        prepared = wound.get(ci)
        if prepared is None:
            continue
        for mi, (ss, v, idx, vn_out) in sorted(prepared.items()):
            mat = mats[mi]
            tri_count += len(idx)
            owners = 0
            for s_ in ss:
                owners |= listed_by.get(int(s_), 1 << ci)
            # one chunk per subcluster cell (OpenCE structure_visibility_traverse_subclusters tests each subcluster's
            # world_bounds against the cluster's frustum), long cells cut further (split_large_cells); imported chunks too
            cells = split_large_cells(v[:, :3], idx, cell_partition(sub_bounds[ci], v[:, :3], idx))
            # each cell split by facing (normal_buckets); its pieces share the cell's group
            split = [(g, cell[b]) for g, cell in enumerate(cells) for b in normal_buckets(v[:, :3], idx[cell])]
            cells = [s for _, s in split]
            cell_group = [group_next + g for g, _ in split]
            group_next += max((g for g, _ in split), default=-1) + 1
            for sel_t, group in zip(cells, cell_group):
                cidx = idx[sel_t]
                used_c = np.unique(cidx)
                remap = np.zeros(len(v), np.int64)
                remap[used_c] = np.arange(len(used_c))
                cv, cidx = v[used_c].copy(), remap[cidx]
                # v6 reuses the two lightmap UV words: vertex colour is already baked, so they have had no runtime reader.
                # Octahedral normals keep the source normal through splitting/decimation without widening the 32-byte PVR vertex.
                cn = vn_out[used_c]
                denom = np.maximum(np.abs(cn).sum(axis=1), 1e-12)
                octn = cn[:, :2] / denom[:, None]
                below = (cn[:, 2] < 0.0)
                if below.any():
                    xy = octn[below].copy()
                    sign = np.where(xy >= 0.0, 1.0, -1.0)
                    octn[below] = (1.0 - np.abs(xy[:, ::-1])) * sign
                lm_uv.append(cv[:, 5:7].copy())   # the lightmap uv the octahedral normal replaces: bsp/<name>.dlu (LIGHTMAP_LAYER)
                cv[:, 5:7] = octn
                cidx, n_strips = strip_indices(cidx)
                strip_count += n_strips
                if len(cv) > 65535:
                    raise ValueError("chunk exceeds 16-bit vertex range")
                cone = chunk_cone(cv[:, :3], remap[idx[sel_t]], mat["two_sided"]) + (float(group),)
                chunks.append(dict(cluster=ci, material=mi, first_index=ibase, index_count=cidx.size, first_vertex=vbase,
                                   vertex_count=len(cv), lo=cv[:, :3].min(0), hi=cv[:, :3].max(0), owners=owners, cone=cone))
                out_verts.append(cv)
                out_idx.append(cidx.reshape(-1))
                vbase += len(cv)
                ibase += cidx.size
    split_in = sum(sp.stats[0] for sp in splitters if sp)
    split_out = sum(sp.stats[1] for sp in splitters if sp)
    lm_layers = lightmap_layers(n, mats, chunks, lm_imgs) if LM_LAYER else 0
    LMUV = np.concatenate(lm_uv) if lm_uv else np.zeros((0, 2), np.float32)
    V = np.concatenate(out_verts) if out_verts else np.zeros((0, 10), np.float32)
    I = np.concatenate(out_idx) if out_idx else np.zeros(0, np.uint16)

    portals, pverts = [], []
    for p in n["cluster portals"]:
        pv = [v["point"] for v in p["vertices"]]
        portals.append((p["front cluster"], p["back cluster"], len(pverts), len(pv), p["centroid"]))
        pverts.extend(pv)
    cl_portals = {}
    for ci, cl in enumerate(n["clusters"]):
        cl_portals[ci] = [struct.unpack_from("<i", m.data, p.off)[0] for p in cl["portals"]]

    lo = V[:, :3].min(0) if len(V) else np.zeros(3, np.float32)
    hi = V[:, :3].max(0) if len(V) else np.zeros(3, np.float32)
    lmdep = n["lightmaps bitmap"]

    blobs = {}
    b = bytearray()
    for mt in mats:
        good, flipped, weak = mt["wind"]
        if weak > 0.25 * max(1, good + flipped):   # the normals do not say which side is front: leave it unculled
            mt["two_sided"] = True
        b += struct.pack("<IhHIHH", mt["shader"], mt["lightmap"], mt["flags"], mt["base"], mt["kind"], int(mt["two_sided"]))
    blobs["materials"] = bytes(b)
    b = bytearray()
    for ci, cl in enumerate(n["clusters"]):
        nxt = cluster_first[ci + 1] if ci + 1 < cl_count else len(chunks)
        ps = cl_portals[ci]
        b += struct.pack("<IIIIhhhh8x", cluster_first[ci], nxt - cluster_first[ci], 0, len(ps), cl["sky"], cl["fog"], cl["sound environment"], cl["background sound"])
    blobs["clusters"] = bytes(b)
    b = bytearray()
    drop_water_under_flow(V, I, chunks, mats)   # #449: a30 only (FLOW_DROP_WATER_UNDER), before the chunk rows are packed
    for c in chunks:
        b += struct.pack("<HHIIII6f", c["cluster"], c["material"], c["first_index"], c["index_count"], c["first_vertex"], c["vertex_count"], *c["lo"], *c["hi"])
        b += b"\0" * 4
    blobs["chunks"] = bytes(b)
    vb = np.zeros((len(V), 8), np.float32)
    vb[:, :7] = V[:, :7]
    nudge_coincident_sheets(V, I, chunks, mats)   # coincident water / flow sheets: the upper one lifted (COINCIDENT_NUDGE)
    surf_alpha = flow_vertices(m, V, chunks, mats, surf_vertices(m, V, chunks, mats)).astype(np.uint32)   # 255 for every other material (flowing: the base shape's alpha)
    rgb = np.clip(np.rint(V[:, 7:10] * 255), 0, 255).astype(np.uint32)
    argb = (surf_alpha << 24) | (rgb[:, 0] << 16) | (rgb[:, 1] << 8) | rgb[:, 2]
    vb[:, 7] = argb.view(np.float32)
    blobs["vertices"] = vb.tobytes()
    blobs["indices"] = I.astype("<u2").tobytes()
    b = bytearray()
    for fr, bk, first, cnt, cen in portals:
        b += struct.pack("<hhII3f4x", fr, bk, first, cnt, *cen)
    blobs["portals"] = bytes(b)
    blobs["portal_verts"] = b"".join(struct.pack("<3f", *p) for p in pverts)
    blobs["detail_layers"] = b"".join(DETAIL_LAYER.pack(*mt["detail"][0]) + (mt.get("water_rows") or DETAIL_LAYER.pack(*mt["detail"][1])) for mt in mats)
    blobs["world_env"] = b"".join(WORLD_ENV.pack(*mt["env"]) for mt in mats)

    counts = [len(mats), cl_count, len(chunks), len(V), len(I), len(portals), len(pverts)]
    start = player_start(m, lo, hi, chunks)
    texanim_notes = []
    out = pack_dcbs(blobs, counts, lo, hi, lmdep.tag.index if lmdep and lmdep.tag else 0xFFFFFFFF, start, ta.bsp_table(m, mats, texanim_notes))
    chunk_owners = [c["owners"] & OWNER_MASK for c in chunks]   # clusters 0..255 (DCO2)
    chunk_cones = [c["cone"] for c in chunks]
    wind = np.sum([mt["wind"] for mt in mats], 0) if mats else np.zeros(3, int)
    stats = dict(chunk_owners=chunk_owners, chunk_cones=chunk_cones, lightmap_uv=LMUV if lm_layers else None, lightmap_layer_materials=lm_layers,
                 split_from=split_in, split_to=split_out, wound_as_stored=int(wind[0]), wound_flipped=int(wind[1]), wound_weak=int(wind[2]),
                 two_sided_materials=sum(1 for mt in mats if mt["two_sided"]), materials=len(mats), clusters=cl_count, chunks=len(chunks), vertices=len(V), triangles=tri_count, strips=strip_count,
                 strip_vertices=len(I) - strip_count,
                 portals=len(portals), orphan_surfaces=orphan, bytes=len(out), lo=[float(x) for x in lo], hi=[float(x) for x in hi],
                 lightmap_bitmap=lmdep.path if lmdep else None,
                 detail=[dict(material=i, shader=mt["shader_path"], uv_ratio=round(mt["uv_ratio"], 4),
                              layers=[dict(bitmap=ly[0], scale=[round(ly[1], 3), round(ly[2], 3)], func=ly[4],
                                           far=None if ly[3] >= DETAIL_FAR_UNLIMITED else round(math.sqrt(ly[3]), 2))
                                      if ly[0] != 0xFFFFFFFF else None for ly in mt["detail"]])
                         for i, mt in enumerate(mats) if any(ly[0] != 0xFFFFFFFF for ly in mt["detail"])],
                 start=[float(x) for x in start], shaders=sorted({mt["shader_path"] for mt in mats if mt["shader_path"]}))
    if texanim_notes:
        stats["texanim"] = texanim_notes
    if fit_plan is not None:
        stats["lightmap_fit"] = dict(depth=fit_plan["depth"], today_depth=SPLIT_DEPTH, gain=LM_GAIN, rms_today=round(fit_plan["rms_today"], 4), rms_fit=round(fit_plan["rms_fit"], 4),
                                     rms_by_depth=fit_plan["rms_by_depth"], tris_today=fit_plan["tris_today"], tris_fit=fit_plan["tris_fit"], verts_today=fit_plan["verts_today"],
                                     verts_fit=fit_plan["verts_fit"], lookup_hits=fit_hits[0], lookup_vertices=fit_hits[1])
    obj = None
    if with_obj:
        # indices are chunk-local, emit with per-chunk offsets
        base = 1
        lines2 = []
        for c in chunks:
            lines2.append(f"o c{c['cluster']}_m{c['material']}")
            vs = V[c["first_vertex"]:c["first_vertex"] + c["vertex_count"]]
            lines2 += [f"v {x:.3f} {y:.3f} {z:.3f}" for x, y, z in vs[:, :3]]
            for a, b_, c_ in strip_triangles(I[c["first_index"]:c["first_index"] + c["index_count"]]):
                lines2.append(f"f {a + base} {b_ + base} {c_ + base}")
            base += c["vertex_count"]
        obj = "\n".join(lines2)
    return bytes(out), stats, obj


OWNER_WORDS = 4
OWNER_MASK = (1 << (64 * OWNER_WORDS)) - 1   # the runtime holds 256 clusters (level.c visible[256])


def pack_owners(owners):
    """DCO2: 'DCO2' | count u32 | per chunk 4 x u64 little endian, bit c of the 256 bit mask = cluster c lists a surface of the chunk.
    The first format (DCOW, one u64) cut the mask at cluster 63, which left the 11 BSPs with more than 64 clusters on the home cluster rule."""
    out = [b"DCO2", struct.pack("<I", len(owners))]
    for o in owners:
        o &= OWNER_MASK
        out.append(struct.pack("<4Q", *[(o >> (64 * k)) & 0xFFFFFFFFFFFFFFFF for k in range(OWNER_WORDS)]))
    return b"".join(out)


def main(argv):
    global RATIO, LM_GAIN, PRESERVE_BOUNDARY, SPLIT_DEPTH, USE_HALO64, LOCK_OPEN, REFLECT, REFLECT_SHORT, LM_LAYER, LM_FIT, LM_FIT_FIXED_DEPTH, FLOW_MAP
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    global TORCH_MAP
    TORCH_MAP = name
    FLOW_MAP = name
    RATIO = float(argv[argv.index("--ratio") + 1]) if "--ratio" in argv else RATIO
    LM_GAIN = float(argv[argv.index("--lm-gain") + 1]) if "--lm-gain" in argv else LM_GAIN
    cli_depth = int(argv[argv.index("--split-depth") + 1]) if "--split-depth" in argv else None
    LM_FIT = "--no-fit" not in argv   # --no-fit: the old point sampled bake (one sample per vertex)
    LM_FIT_FIXED_DEPTH = cli_depth   # --split-depth N: the fit runs at N too
    want_obj = "--obj" in argv
    out = ht.ROOT / "assets_build" / name / "bsp"
    out.mkdir(parents=True, exist_ok=True)
    m = ht.load_map(name)
    cbm.enable_edits(m, name, "--no-import" not in argv)   # alpha cuts, masks: the edited textures
    scn = m.find("scnr")[0].node
    index_path = out / "bsp_index.json"
    index = json.loads(index_path.read_text()) if "--bsp" in argv and index_path.exists() else {}   # one BSP rebuilt: keep the rest
    total = 0
    REFLECT = rm.Session(name, use_file="--no-reflection-file" not in argv)
    done = []
    cli_ratio = "--ratio" in argv
    for entry in scn["structure bsps"]:
        dep = entry["structure bsp"]
        short = dep.path.split("\\")[-1]
        if "--bsp" in argv and short != argv[argv.index("--bsp") + 1]:
            continue
        if not cli_ratio:
            RATIO = BSP_RATIO.get(short, 1.0)
        SPLIT_DEPTH = cli_depth if cli_depth is not None else BSP_SPLIT_DEPTH.get(short, DEFAULT_SPLIT_DEPTH)
        USE_HALO64 = short in HALO64_DECIMATE
        LM_LAYER = short in LIGHTMAP_LAYER
        LOCK_OPEN = short not in HALO64_UNLOCK
        PRESERVE_BOUNDARY = short not in FREE_BOUNDARY
        REFLECT_SHORT = short
        OVERRIDE.clear()
        if "--no-import" not in argv:
            OVERRIDE.update(i3.bsp_overrides(short, name))
        if not bsp_node(m, entry)["surfaces"]:   # d40_space: an empty set the final cutscene flies through; nothing to draw or walk, only its sky
            blob, stats = convert_set(m, entry)
            (out / f"{short}.dcb").write_bytes(blob)
            (out / f"{short}.dco").write_bytes(pack_owners([]))
            for suffix in (".dcn", ".dlu", ".obj"):
                (out / f"{short}{suffix}").unlink(missing_ok=True)
            done.append(short)
            index[short] = dict(tag=dep.id, path=dep.path, **stats)
            total += len(blob)
            print(f"{short:10} no surfaces: the set only, clusters {stats['clusters']} skies {stats['skies']}")
            continue
        blob, stats, obj = convert(m, entry, m.by_id, want_obj)
        (out / f"{short}.dcb").write_bytes(blob)
        done.append(short)
        # chunk owners (OpenCE-less, after halo-64 tools/n64/level.py surface_homes): a surface where clusters meet is listed by several of
        # them but a chunk only has one home cluster; with the BSP's visibility sets a chunk must be drawn when ANY cluster listing its
        # surfaces is visible, or ground and walls at cluster borders vanish.  DCO2: 'DCO2' | count u32 | count x 4 x u64 (see pack_owners)
        owners = stats.pop("chunk_owners")
        (out / f"{short}.dco").write_bytes(pack_owners(owners))
        (out / f"{short}.dcn").write_bytes(pack_cones(stats.pop("chunk_cones")))
        lmuv = stats.pop("lightmap_uv")
        if lmuv is not None:
            (out / f"{short}.dlu").write_bytes(pack_lmuv(lmuv, LM_GAIN / 2.0))
        else:
            (out / f"{short}.dlu").unlink(missing_ok=True)   # no stale uv table for a BSP that no longer has the layer
        if obj:
            (out / f"{short}.obj").write_text(obj)
        index[short] = dict(tag=dep.id, path=dep.path, **stats)
        total += len(blob)
        print(f"{short:10} tris {stats['triangles']:6} strip verts {stats['strip_vertices']:6} verts {stats['vertices']:6} chunks {stats['chunks']:4} "
              f"clusters {stats['clusters']:3} orphans {stats['orphan_surfaces']:4} {len(blob) / 1048576:.2f} MB  "
              f"split {stats['split_from']}->{stats['split_to']} lightmap layer mats {stats['lightmap_layer_materials']} wind kept {stats['wound_as_stored']} flipped {stats['wound_flipped']} weak {stats['wound_weak']} two-sided mats {stats['two_sided_materials']}")
        for d in stats["detail"]:   # per material detail layers: bitmap tag, scale, func, far (world units; '-' = unlimited)
            desc = ["none" if ly is None else f"bm {ly['bitmap']} x{ly['scale'][0]:g}/{ly['scale'][1]:g} f{ly['func']} far "
                    f"{'-' if ly['far'] is None else ly['far']}" for ly in d["layers"]]
            print(f"  detail m{d['material']:<3} wu/uv {d['uv_ratio']:<8g} L0 {desc[0]:40} L1 {desc[1]:40} {d['shader']}")
    REFLECT.write_catalog(bsp_seen=done)
    (out / "bsp_index.json").write_text(json.dumps(index, indent=1))
    print(f"total {total / 1048576:.2f} MB")


if __name__ == "__main__":
    import bake_limits
    bake_limits.apply()   # the desktop stays usable during a bake
    main(sys.argv[1:])
