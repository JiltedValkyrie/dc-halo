#!/usr/bin/env python3
"""Convert every a10 `mode` (model) tag into a compact skinned model 'DCMD' and pack them in models.pak.

  python tools/assets/convert_models.py [--map a10] [--obj] [--lod-only-low] [--no-import] [--vehicle-lod]
                                          [--decimate RATIO [--max-deviation D]] [--only-model TAG[,TAG...]] [--no-reflection-file]
  --vehicle-lod: the scenario's vehicle palette models get the gameplay policy (600 triangles near from the low slot, far >= 250, never a card;
  vehicles spec D9).  Only maps whose campaign module declares VEHICLES pass it (build_map.py); a10 and every other map convert as before.
  --decimate: quadric edge-collapse every part (>= 48 tris, not hand-imported) down to RATIO of its triangles.

Output: assets_build/<map>/models.pak ('DCMP' | count | count x {tag u32, offset u32, size u32} | blobs, 32B aligned)
        assets_build/<map>/models.json (per-model stats)
LODs: each region permutation keeps two geometries, [0] best detail, [1] lowest detail (identical geometry shared).
Model blob (little endian):
  header 80B (data from 96): 'DCMD', nodes u16, markers u16, regions u16, perms u16, shaders u16, geoms u16, parts u16, version u16
              (1: triangles wound front = (b-a)x(c-a) along the vertex normals, see orient(); 2: plus the detail table),
              vertex_count u32, index_count u32, uscale f32, vscale f32, 9 x u32 section offsets
              (nodes, regions, perms, markers, shaders, geoms, parts, vertices, indices -> stored after header; see SECTIONS),
              v2: @72 detail_off u32, @76 detail_count u32 (= shaders; v1 blobs, e.g. custom_models.py, leave both 0)
  node   44B : parent s16, child s16, sibling s16, pad s16, translation 3f, rotation quat xyzw 4f, dist f32, pad 4
  region 40B : name[32], first_perm u16, perm_count u16, pad 4
  perm   48B : name[32], lod0 s16, lod1 s16, first_marker u16, marker_count u16, flags u32 (bit 0 cannot be chosen randomly),
              variant s16 (OpenCE model_region_permutation.variant_number, tag "permutation number"), pad 2
  marker 68B : name[32], node s16, region u8, permutation u8, rotation 4f, translation 3f, pad 4
               permutation markers first (region/permutation 0xFF: always present), then every instance of the model-level
               markers (gbxmodel `markers`, sorted by name as in the tag) with the region and the permutation index local to it:
               OpenCE models.c:837 model_get_marker_by_name keeps an instance when the region's chosen permutation is that one
  shader 16B : shader_tag u32, permutation u16, kind u16 (0 opaque, 1 alpha, 2 additive, 3 alpha tested, 4 glass, 5 multiply), base_bitmap_tag u32 (0xFFFFFFFF none),
               flags u32 (bit 0: two sided, drawn without back-face culling; bit 1: numeric digits, a weapon's ammo / compass display,
               picks the base bitmap tag's bitmap by value, counter limit in bits 8..15, digit position = permutation; bit 3 SHADER_CC: the
               vertex pad carries the change colour mask, the change colour index in bits 16..17; bit 4 SHADER_CC_MAP: the base map has
               tinted copies per change colour palette row, convert_bitmaps.py cc_copies, same bits 16..17; bit 5 SHADER_METER; bit 6 SHADER_SH4DER:
               a SH4DER-DC material group (SH4DER_SHADERS, the energy sword's blades), its effect id in bits 20..23, its colour in the detail entry)
  geom    8B : first_part u16, part_count u16, pad 4
  part   40B : shader s16, flags u16 (Halo's, bit 15 PART_CINEMATIC_ONLY, bit 14 PART_PAD_PACKED: pad = RED high nibble | change colour mask low), first_vertex u32, vertex_count u32, first_index u32, index_count u32,
               centroid 3f, pad 8
  vertex 24B : x y z f32, nx ny nz s8, pad u8, u v s16 (value/32767 * uscale), node0 u8, node1 u8, weight0 u16 (/32767)
  index  u16 triangle list relative to part.first_vertex
  detail 20B (v2, after the indices, 32 B aligned, one per shader in shader order): detail bitmap tag u32 (0xFFFFFFFF none),
              su f32, sv f32, far_sq f32, func u8 (0 2ab, 1 ab, 2 a+2b-1), mask u8 (ShaderModelDetailMask, 0 none),
              flags u16 (bit 0: eligible, the runtime draws a detail layer); see detail_entry(). An eligible mask 1 / 2 (MASKED_DETAIL_MODELS, the
              Chief's armor) reads the multipurpose RED from the vertex pad byte of that shader's parts, near and far meshes.
              A SHADER_SH4DER shader is never eligible: its su, sv, far_sq hold the effect colour r, g, b (sh4der_colour, brightest channel 1)
  env    56B (optional, after the detail table, 32 B aligned, one per shader): the Chief visor and armor reflection, see env_reflect.py ENV_ENTRY.
              Header @80 env_off u32, @84 env_count u32 (= shaders); both 0 (the old header padding) when no shader of the model is eligible, and then
              the blob ends at the detail table as before.  The version stays 2.  Eligible vertices carry their reflection mask in the vertex pad
              byte (byte 15, 255 = 1.0).  The visor part also has two TESSELLATED ALTERNATIVES (4x and 16x triangles, env_reflect.subdivide, masks fitted again)
              stored as parts at the end of the part table that no geometry lists, their vertices and indices after the geometry's; the base part's record
              bytes 32..35 (the old pad) hold their part index + 1 (u16 each, 0 none), see src/env_levels.h env_mesh_for_level.  The stats "triangles" and
              "vertices" count the geometry only (the seated Chief gate of test_vehicle_draw reads them); "env_tess" lists the alternatives.
  tier    (optional, HERO_TIERS and HALO_LODS models only, last section, 32 B aligned). Header @88 tier_off u32, @92 tier_count u32: low 16 bits the
              row count (= perms), high 16 bits the geometries per row; both 0 when the model has no tiers.
              HERO_TIERS (the hands): high bits 0 = two per row; 4 B per perm: balanced geometry s16, fidelity geometry s16 (-1: lod0).
              HALO_LODS (the Chief, the vehicles): high bits 3 | TIER_LADDER; far_pixels f32 (OpenCE detail_cutoff_pixels of the near slot: lod1 below that
              projected diameter), radius f32 (the biped's bounding radius), ladder 3 x f32 (detail_cutoff_pixels of the balanced, fidelity, xtreme
              geometries' slots: model_tier.h model_tier_cinematic), then 6 B per perm: balanced, fidelity, xtreme geometry s16.
              CHARACTER_FLOOR (non-hero characters): high bits 1 (the Jackal and the Flood forms too: CHARACTER_FAR_HEAD); far_pixels f32, radius f32,
              then 2 B per perm: -1.
              The tier geometries follow the tessellated alternatives (a hero tier adds none; a Halo LOD tier's visor has its own). Not in "triangles" /
              "vertices"; "tiers" lists them. src/model_tier.h picks one by OBJECT DETAIL.
  texanim (VERSION 3 only: a model with an animated or fading shader, texanim.py extend_dcmd; every other blob stays version 2 byte for byte):
              the header grows to 128 B (data from 128, every v2 offset + 32), @96 texanim_off u32, @100 texanim_count u32 (records), @104 layers_off u32, @108 layers_count u32 (a device-driven
              model only, texanim.extend_layers, the CE layers: 96 B rows, the bitmap tag u32 + 12 pad + a texanim record; 0 / 0 elsewhere), @112..127 zero.
              The section (last, 32 B aligned): 32 B head (texanim.MODEL_HEADER: object function count, vehicle flag, record count, incoming kinds
              and rest values a..d), the object's function records (64 B each, object_functions.py / src/objfunc.h), then 80 B records
              (texanim.RECORD = src/texanim.h texanim_rec_t), one per animated shader, its shader index in the first u16.
              This is NOT PERF_PLAN Phase 10's strip format (that one becomes version 4)."""
import json
import math
import struct
import sys
from collections import Counter
import zlib
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_bsp as cb  # noqa: E402  (base_map: shader -> base bitmap + blend kind)
import halotags as ht  # noqa: E402
import import_3d as i3  # noqa: E402  (hand-decimated models from import/3d)
import env_reflect as er  # noqa: E402  (the Chief visor reflection record)
import reflection_materials as rm  # noqa: E402  (per material reflection opt-out chosen in the map editor)
import ring_sheen as rs  # noqa: E402  (the Halo ring water sheen: x10 masked pass, invented sky ring sheen)
import decimate as decimate_mod  # noqa: E402  (quadric edge collapse, from halo-64)
import shadow_proxy as sproxy  # noqa: E402  (the WORLD SERIES / CALIBUR shadow proxy rows, shadow_proxy.pak)
import texanim as ta  # noqa: E402  (shader texture animation records, DCMD v3: CE fidelity Phase C)
import model_strips as ms  # noqa: E402  (strip-friendly triangle order of an opaque part: F-MODEL-STRIP-ORDER)
import body_weights as bw  # noqa: E402  (the Flood soft groups: sparse channel at part +36, body_weights.SOFT_MODELS)
import lily_quads as lq  # noqa: E402  (the c10 lily pad clusters as one quad over a baked top-down bitmap)
import sky_clouds as sc  # noqa: E402  (#453: the sky cloud cover mask)
import sky_cloud_mesh as scm  # noqa: E402  (#453: the cloud meshes with the mask in the vertex alpha)
import sxfar_chars as sxc  # noqa: E402  (#265 SUPER XFAR: the retail characters' far-far body, models_x.pak)

VDT = np.dtype([("p", "<f4", 3), ("n", "<u4"), ("b", "<u4"), ("t", "<u4"), ("u", "<i2"), ("v", "<i2"),
                ("n0", "u1"), ("n1", "u1"), ("w", "<u2")])


def unpack_normal(packed):
    """Halo compressed vector: x 11 bits, y 11 bits, z 10 bits, all signed fixed point."""
    def sx(v, bits):
        v = v.astype(np.int32)
        m = 1 << (bits - 1)
        v = (v ^ m) - m
        return v / float(m - 1)
    x = sx(packed & 0x7FF, 11)
    y = sx((packed >> 11) & 0x7FF, 11)
    z = sx((packed >> 22) & 0x3FF, 10)
    return np.stack([x, y, z], -1)


def strip_to_list(idx):
    out = []
    for i in range(2, len(idx)):
        a, b, c = (idx[i - 2], idx[i - 1], idx[i]) if i % 2 == 0 else (idx[i - 1], idx[i - 2], idx[i])
        if a != b and b != c and a != c and 0xFFFF not in (a, b, c):
            out += [a, b, c]
    return out


VOUT = np.dtype([("p", "<f4", 3), ("n", "i1", 3), ("pad", "u1"), ("uv", "<i2", 2), ("n0", "u1"), ("n1", "u1"), ("w", "<u2")])
OVERRIDE = {}  # (geometry index, part index) -> callable(v, tris) -> (v, tris): hand-decimated replacement (see import_3d.py)
# The same for the far version only (import/3d/<KEY>/<name>_far.obj, import_3d.model_overrides far=True): a model Halo ships with ONE geometry in
# every LOD slot gets a hand cut far mesh of its own (VEHICLE_FAR_CUTS); the near slot and the tiers keep OVERRIDE / the source.
FAR_OVERRIDE = {}


VDT_PC = np.dtype([("p", "<f4", 3), ("n", "<f4", 3), ("b", "<f4", 3), ("t", "<f4", 3), ("uv", "<f4", 2),
                   ("n0", "<i2"), ("n1", "<i2"), ("w0", "<f4"), ("w1", "<f4")])


def read_part(m, p, uscale=1.0, vscale=1.0):
    """One geometry part -> (vertices as VOUT, triangle list [a,b,c,...])."""
    nv, tc = p["vertex count"], p["triangle count"]
    if getattr(m, "is_pc", False):
        vbytes, strip, local_nodes = m.model_part_raw(p)
        raw = np.frombuffer(vbytes, dtype=VDT_PC, count=nv)
        tris = strip_to_list(strip)
        if max(tris, default=0) >= nv:
            raise ValueError("triangle index out of range")
        v = np.zeros(nv, dtype=VOUT)
        v["p"] = raw["p"]
        v["n"] = np.clip(np.rint(raw["n"] * 127), -127, 127).astype(np.int8)
        us = uscale if uscale else 1.0
        vs = vscale if vscale else 1.0
        # Halo CE PC stores float32 vertex UVs already pre-divided by base_map u/v scale
        # (verified across all 6 PC maps: max |raw_uv| <= 1.0 even when scale is 2..3).
        v["uv"] = np.clip(np.rint(raw["uv"] * 32767.0), -32768, 32767).astype(np.int16)
        n0 = raw["n0"].astype(np.int32)
        n1 = raw["n1"].astype(np.int32)
        if local_nodes:
            lut = np.array(local_nodes, dtype=np.int32)
            n0 = np.where((n0 >= 0) & (n0 < len(lut)), lut[np.clip(n0, 0, len(lut) - 1)], n0)
            n1 = np.where((n1 >= 0) & (n1 < len(lut)), lut[np.clip(n1, 0, len(lut) - 1)], n1)
        v["n0"] = np.where(n0 < 0, 0, np.clip(n0, 0, 254)).astype(np.uint8)
        v["n1"] = np.where(n1 < 0, 255, np.clip(n1, 0, 254)).astype(np.uint8)
        v["w"] = np.clip(np.rint(raw["w0"] * 32767.0), 0, 32767).astype(np.uint16)
        return v, tris
    vp = struct.unpack_from("<I", m.data, m.a2o(p["vertex offset"]) + 4)[0]
    raw = np.frombuffer(m.data, dtype=VDT, count=nv, offset=m.a2o(vp))
    strip = struct.unpack_from("<%dH" % (tc + 2), m.data, m.a2o(p["triangle offset"]))
    tris = strip_to_list(strip)
    if max(tris, default=0) >= nv:
        raise ValueError("triangle index out of range")
    v = np.zeros(nv, dtype=VOUT)
    v["p"] = raw["p"]
    v["n"] = np.clip(np.rint(unpack_normal(raw["n"]) * 127), -127, 127).astype(np.int8)
    v["uv"] = np.stack([raw["u"], raw["v"]], -1)
    v["n0"] = raw["n0"] // 3  # Xbox stores node index * 3
    v["n1"] = np.where(raw["n1"] == 255, 255, raw["n1"] // 3)
    v["w"] = raw["w"]
    return v, tris


DECIMATE = None  # (ratio, max_deviation) for the part being converted: --decimate, or MODEL_DECIMATE for single models
MODEL_DECIMATE = {   # decimated even without --decimate: the first-person hands (their fingers are 37 nodes, so no cross-node collapse); the tag has ONE geometry, no Halo LODs
    "characters\\cyborg\\fp\\fp": (0.5, None),   # the armour part; the rubber part (fingers) is HAND_PART_CUTS below
}
# The hands' Performance lod0 (2026-11-01, tracker F158; DCE DEPARTURE from OpenCE, which draws the whole source: first_person_weapons.c:601-614). One budget over
# the whole part left fingertips of 4 vertices, stakes and flat slabs. Here each finger is cut alone from the source to an equal share. Balanced and Fidelity read the raw source, untouched.
# path -> (part index, triangles per finger, triangles of the rest of the part)
HAND_PART_CUTS = {"characters\\cyborg\\fp\\fp": (0, 38, 313)}
HAND_FINGERS = ("index", "middle", "pinky", "ring", "thumb")
DECIMATE_MIN_TRIS = 48
# First-person weapons (halo-64's FIRST_PERSON_BUDGET / _DEVIATION): drawn first in every frame, the pistol alone was 1558 triangles
# of the 10000 a list holds. Down to this many, each collapse kept within FP_DEVIATION of the part's size (with the budget alone
# halo-64's pistol lost its muzzle).
FP_WEAPON_BUDGET = 600
FP_DEVIATION = 0.015


def decimate_part(v, tris, spec=None):
    """Quadric edge-collapse (halo-64, CC0) a part to ratio x its triangles; unused vertices dropped. spec (ratio, max_deviation), default DECIMATE."""
    ratio, max_dev = spec or DECIMATE
    n = len(tris) // 3
    target = int(n * ratio)
    if n < DECIMATE_MIN_TRIS or target >= n:
        return v, tris
    if max_dev is not None and max_dev < 0:   # relative: a share of the part's bounding box diagonal
        used = v["p"][sorted(set(tris))]
        max_dev = -max_dev * float(np.linalg.norm(used.max(0) - used.min(0)))
    verts = [(int(v["n0"][i]), tuple(float(c) for c in v["p"][i]), tuple(int(c) for c in v["uv"][i])) for i in range(len(v))]
    tri_in = [tuple(tris[i:i + 3]) for i in range(0, len(tris), 3)]
    out = decimate_mod.decimate(verts, tri_in, target, False, max_dev)
    used = sorted({i for t in out for i in t})
    remap = {old: new for new, old in enumerate(used)}
    return v[used], [remap[i] for t in out for i in t]


def hand_part_cut(v, tris, node_names, spec):
    """HAND_PART_CUTS: the part's fingers one by one, then the rest; each piece's open edges stay put, so the pieces still meet without moving a vertex. -> (v, tris)"""
    per_finger, rest = spec
    finger = {}
    for i, name in enumerate(node_names):
        hit = next((f for f in HAND_FINGERS if f in name), None)
        if hit:
            finger[i] = (name.split()[1], hit)   # 'frame l index low' -> ('l', 'index')
    pieces = {}
    for i in range(0, len(tris), 3):
        corner = tris[i:i + 3]
        key = next((finger[int(v["n0"][c])] for c in corner if int(v["n0"][c]) in finger), None)
        pieces.setdefault(key, []).append(tuple(corner))
    verts = [(int(v["n0"][i]), tuple(float(c) for c in v["p"][i]), tuple(int(c) for c in v["uv"][i])) for i in range(len(v))]
    out = []
    for key in sorted(pieces, key=lambda k: k or ()):
        out += [i for t in decimate_mod.decimate(verts, pieces[key], rest if key is None else per_finger, False, None, True) for i in t]
    used = sorted(set(out))
    remap = {old: new for new, old in enumerate(used)}
    return v[used], [remap[i] for i in out]


# ---- polygon budgets, after halo-64 (tools/n64/models.py) ----
# An object has a near version of at most its group's budget and a far version at FAR_SHARE of that (at least FAR_MIN): most of the
# game's models had no low detail version at all, so a door or a marine cost the same at 100 m as at arm's length. The runtime picks the
# far one when the object is small on screen (Halo's own detail_cutoff_pixels).  Not for first-person models (always at arm's length).
GROUP_BUDGETS = {"bipd": 1200, "vehi": 1500, "weap": 600, "eqip": 300, "garb": 300, "proj": 150}
DEFAULT_BUDGET = 800
FAR_SHARE = 0.25
FAR_MIN = 24
BUDGETS = {}   # model tag index -> near budget, filled in by main()
STRIP_ORDER = True   # F-MODEL-STRIP-ORDER: the triangles of an opaque / alpha-tested part in an order the runtime strip join (level.c mstrip_put) follows (model_strips.py); False: the source order
GALLERY = False   # DREAMCAST MAGIC (build_gallery.py): Halo's own SUPER HIGH geometry whole, from the tag: no Halo LOD slots, no hand cuts (OVERRIDE), no vehicle policy, no budget, no far mesh
# Models whose near version is their far one: too heavy close up and even decimation with its edges locked barely touches them
# (the lifepod: 4370 triangles near, a whole list's object share for one model).
FAR_ONLY = {"vehicles\\lifepod\\lifepod"}
# Gameplay vehicles (--vehicle-lod, vehicles spec D9; only the maps whose campaign module declares VEHICLES, a30 first): decided that a
# vehicle in gameplay is never a card, and Halo-64 (tools/n64/models.py LOD_PREFERENCE, GROUP_BUDGETS["vehi"]) draws every model from ONE low
# geometry decimated to 600 triangles.  Slots are OpenCE geometry_indices[k] (models/model_definitions.h: k = 0 super low .. 4 super high; the
# tag's detail_cutoff_pixels[k] pairs with the same k, halotags names those fields in the opposite order).  Near = the first slot of the
# preference that has a geometry (low, super low, medium, high, super high); far = the next lower-detail slot with a DIFFERENT geometry, else
# the near geometry decimated again (Warthog: super low and low are one geometry).  Far target = max(250, 40% of the near triangles): a
# Halo-64 deviation (Halo-64 gives units no far version); the far geometry keeps its textures.
VEHICLE_BUDGET = 600
VEHICLE_MAX_TRIANGLES = 900          # the build fails above this per drawn near version (the decimator overshoots articulated models)
VEHICLE_FAR_MIN = 250
VEHICLE_FAR_SHARE = 0.6    # was 0.4: the far Warthog lost wheels and gun rack, the far dropship got holes (2026-10-19)
VEHICLE_DEVIATION = 0.01   # a vehicle whose seams are free (VEHICLE_UNLOCK) refuses a collapse moving the surface more than this share of the part's size (holes)
VEHICLE_FAR_IS_NEAR = {r"vehicles\pelican\pelican"}   # its seams-locked far came out larger than its near (708 / 778): the near mesh is the far one
VEHICLE_FAR_KEEP = 40      # a far vehicle bone with at most this many triangles (a wheel, a rack side) is kept whole
VEHICLE_SLOT_PREFERENCE = (1, 0, 2, 3, 4)   # Halo-64 low, super low, medium, high, super high as OpenCE slot indices
SLOT_NAMES = ("super low", "low", "medium", "high", "super high")
# Characters: near retains its existing budget. Far is now the lowest valid authored
# Halo geometry, whole (2026-10-21 covenant feedback/visibility request). Never alias
# that far slot to a decimated near copy. Heroes keep their dedicated tier policies.
HERO_MODELS = {"characters\\cortana\\cortana", "characters\\cortana\\halo_enhanced\\halo_enhanced", "characters\\captain\\captain", "characters\\cyborg\\cyborg"}
# The Chief is Halo's own levels of detail, never decimated (2026-10-21: the decimated 1200 / 1600 / 153 versions were "nightmare
# fuel"; the far one lost its shins and floated its arms). Slot names as region permutations store them: near (lod0, OBJECT DETAIL Performance),
# far (lod1), then the OBJECT DETAIL Balanced / Fidelity / Xtreme near geometries (the tier table, src/model_tier.h). Every geometry keeps its own
# visor (OpenCE models.c render_model draws the parts of the chosen geometry) with its own 4x / 16x tessellations. The far switch is OpenCE's:
# models.c:1059-1064 drops below the near slot's detail_cutoff_pixels (the Chief's low: 50 px of projected diameter, render_cameras.c:340-354,
# radius = the biped's bounding radius); level.c draws_models applies it. Dreamcast departure: OpenCE walks every slot by pixels (and a cinematic
# movie star gets REAL_MAX, super high); here OBJECT DETAIL fixes the near slot, for the SH4's vertex cost. Super high is OpenCE Xtreme.
# Dreamcast exception (2026-10-22: the cutscene super high is too many vertices; "Don't need super high anymore. This will be the new
# benchmark."): the super high armour is a hand cut from import/3d (tools/assets/blender_cut_chief.py, OVERRIDE; the 3D back vents kept, mirror
# symmetric), docs/PROP_REDUCTIONS.md "The Chief's super high". The other slots stay Halo's.
# Vehicles too (2026-10-21: "replace all vehicle decimation LODs with Halo CE's LOD versions"; the decimated a30 dropship had holes
# through its hull, the far Warthog flat wheel shards). The same slots; OpenCE's near / far switch for a gameplay vehicle is vehicle.c vehicle_lod
# (VEHICLE_NEAR_SLOT 1 = low). Several vehicles have ONE geometry in every slot (dropship, its gun, turret, wraith, longsword): Halo never drew
# them lower, so near = far = tiers. Dreamcast exception, HALO_LODS_EXCLUDED: the lifepod's only geometry is 7486 triangles / 10613 vertices
# (about 30 ms of SH4 vertex work per frame); it keeps FAR_ONLY.
HALO_LODS = {"characters\\cyborg\\cyborg": ("low", "super low", ("medium", "high", "super high"))}
HALO_VEHICLE_LODS = ("low", "super low", ("medium", "high", "super high"))
HALO_LODS_EXCLUDED = {"vehicles\\lifepod\\lifepod"}
# The Chief's far geometry (Halo's super low) has no visor part: its face triangles sit in the
# armour part over the visor's texels, which are near black because the visor's colour is its
# reflection pass. Those triangles move to a visor-shader part of their own, with the reflection
# mask in the pad byte, so the far mesh can draw the plain visor reflection. No new triangles.
FAR_VISOR_MODELS = {"characters\\cyborg\\cyborg"}
FAR_VISOR_KEY = "far visor"
FAR_VISOR_UV_MARGIN = 64   # uv units (1/32767 of the map's scale) around the near visors' uv box


def far_visor_box(tag, shaders, need, alias, parts_of):
    """(visor shader index, uv min, uv max) of the near visor parts of a FAR_VISOR_MODELS model, else None."""
    if tag.path not in FAR_VISOR_MODELS:
        return None
    visor = [i for i, s in enumerate(shaders) if s["shader"] and s["shader"].path == er.VISOR]
    if len(visor) != 1:
        raise ValueError(f"{tag.path}: {len(visor)} visor shaders (one expected)")
    uvs = [v["uv"][np.unique(np.asarray(t, np.int64))]
           for gi, role in sorted(need) if role == "near" and (gi, role) not in alias
           for p, v, t in parts_of(gi) if p["shader index"] == visor[0]]
    if not uvs:
        raise ValueError(f"{tag.path}: no near visor part to take the far visor's uv box from")
    uv = np.concatenate(uvs).astype(np.int64)
    return visor[0], uv.min(0) - FAR_VISOR_UV_MARGIN, uv.max(0) + FAR_VISOR_UV_MARGIN


def compact_part(v, tris):
    """The vertices a triangle list uses, and the list re-indexed to them."""
    t = np.asarray(tris, np.int64)
    used = np.unique(t)
    remap = np.full(len(v), -1, np.int64)
    remap[used] = np.arange(len(used))
    return v[used], remap[t].astype(np.uint16)


def split_far_visor(p, v, tris, box):
    """[(part, vertices, triangles)]: a far part with its visor triangles (all three corners'
    uv inside the near visors' uv box) moved to a visor-shader part; other parts unchanged."""
    visor_sh, lo, hi = box
    t = np.asarray(tris, np.int64).reshape(-1, 3)
    uv = v["uv"].astype(np.int64)[t]
    inside = ((uv >= lo) & (uv <= hi)).all(axis=(1, 2))
    if p["shader index"] == visor_sh or not inside.any():
        return [(p, v, tris)]
    rest = compact_part(v, t[~inside].ravel())
    face = compact_part(v, t[inside].ravel())
    visor_p = dict(p, **{"shader index": visor_sh, FAR_VISOR_KEY: True})
    return [(p, *rest), (visor_p, *face)]
# Warthog glass on the low LODs (issue #176, Lead's GO step 1): the Warthog's low geometry (G10 = the super low slot too, vehicle_slots -> 10, 10)
# has its windshield (shader 4, node 0, 6 vertices / 4 triangles) at u 1.745..1.879 only, so the column u 1.678..1.745 is missing there. Its pane is
# the Balanced geometry's (G7 P3: 18 vertices / 22 triangles, same shader, node 0 and bounds), stored in its place on both low slots. Tier geometries
# (medium 7, high 4, super high 1) stay Halo's. parts_of checks the shader and the node set; the cost is in tests/test_warthog_glass_lod.py.
PANE_SWAPS = {"vehicles\\warthog\\warthog": {(10, 3): (7, 3)}}   # (geometry, part) of the model -> the (geometry, part) whose part it takes
# Dreamcast exception to "Halo's own LODs, never decimated" (2026-10-21: the dropship "tank framerate when in screen"): hand cuts made
# and signed off in Blender (tools/assets/blender_cut_vehicle.py; docs/PROP_REDUCTIONS.md "Vehicle hand cuts"), never the machine QEM that holed the
# a30 dropship. The dropship's near cut (import/3d c_dropship.obj, 2956 -> 1498 triangles) is the most the port ever draws (every slot and tier);
# both get a far cut (<name>_far.obj: dropship 510, Wraith 412 of 1086) that export_vehicles.INVENTED_FAR_PIXELS switches to.
# The Scorpion and the Pelican (2026-10-21: "Tank needs a far LOD", "need Far model for Pelican"): Halo's super low slot is their low
# geometry again (575 / 972 triangles), so they get a far cut of that geometry (Scorpion 331, Pelican 660). The Scorpion's low / medium geometry
# (G4: Performance, Balanced and the gameplay near) is its near cut, 575 -> 423 with the treads; its high and super high stay Halo's.
VEHICLE_FAR_CUTS = {"vehicles\\c_dropship\\c_dropship", "vehicles\\wraith\\wraith", "vehicles\\scorpion\\scorpion", "vehicles\\pelican\\pelican"}
# Props with a hand cut far mesh of their own (<name>_far.obj, the same FAR_OVERRIDE as the vehicles): Halo ships the Covenant storage crates with
# ONE geometry in every slot, so OpenCE draws the whole mesh at any distance (source/models/models.c render_model). Dreamcast performance departure
# (a50 hangar, her HUD: 27 crates drawn, models 45-56 ms of a 70-85 ms frame): Blender cuts with the near's UVs (small: a tapered box), drawn past
# the DRAW DISTANCE scenery line (level.c far_scenery), never inside PROP_FAR_MIN_WU 6 (level.c, Gouache: the fins read at 4 wu). Far geometry:
# c_storage 12 triangles / 24 game vertices (near 112 / 222), c_storage_large 24 / 48 (near 122 / 230). docs/archive/graphics/PROP_REDUCTIONS.md
# "Far cuts of 2026-11-08".
PROP_FAR_CUTS = {"scenery\\c_storage\\c_storage", "scenery\\c_storage_large\\c_storage_large", "powerups\\rocket launcher ammo\\rocket launcher ammo"}   # the ammo crate (#389): a plain box, the machine cut (FAR_SHARE) left holes


# The Elite special (2026-10-26: "Halo's own medium and low for the special elite are great. Use those for all modes for LODs near
# and far"): every OBJECT DETAIL draws Halo's own MEDIUM geometry near and its LOW geometry far, whole (no budget cut, no tier paks). Its Halo
# detail cutoffs are all 0, so the budget rule drew a machine cut of super high near and Halo's super low far, which has no jaw and no teeth.
CHARACTER_SLOT_LODS = {"characters\\elite\\elite_special\\elite_special": ("medium", "low"),
                       "characters\\jackal\\jackal": ("super low", "super low")}
# The Jackal (2026-11-10, "these guys tank the framerate everywhere"; Halo: DCE DEPARTURE, SH4 vertex cost): two tiers and the card.
# Near is Halo's super low, whole, at every OBJECT DETAIL (CHARACTER_SLOT_LODS above: 525 triangles drawn; the Balanced near was Halo's medium,
# 1,351); far is Cortana's cut of that super low (hand cut A 2026-11-15: the body a welded decimation, the armored helmet's front Halo's own, the base head whole) (import/3d/<map>/characters/jackal/jackal_far.obj,
# FAR_OVERRIDE: 349 drawn). 2026-11-13 reverses the 2026-11-10 world-distance switch (MODEL_TIER_NEAR_WU, gone): the Jackal, the carrier and both combat forms follow
# the grunts and elites, OBJECT DETAIL BALANCED's near set (level.c balanced_note: the aimed hostile and the 2 nearest, the rest far) and OpenCE's pixel switch at the other settings.
# The Flood forms of d20 / c10 (#304 / #287, b2 boot: the Flood tank the Keyes frame; Lead GO 2026-11-13, DEPARTURE, performance): the far geometry stays Halo's own lowest
# authored slot, whole, but a sealed cut of it (import/3d/<map>/characters/<form>/<form>_far.obj, tools/assets/blender_cut_character.py): human 504 -> 288 triangles, combat elite
# 509 -> 389, carrier 1022 -> 356. The far slot is stored in models.pak already (FAR_OVERRIDE replaces it), so the cut shrinks the blob: no new tier, no new runtime. The
# switch to it is the grunts' and elites' (BALANCED near set; the far head's 50 px elsewhere: CHARACTER_FAR_HEAD).
CHARACTER_TIERS_OFF = {"characters\\flood_captain\\flood_captain"}   # #328 (the 1,294 triangle cut of G0 and G1): never the three tier blobs, which would copy the cut into every slot and drop Halo's punched head (G2, super high only, the variant 100 permutation); one blob, the cut near and far, G2 as before
FLOOD_FAR_CUTS = {"characters\\floodcombat_human\\floodcombat_human", "characters\\floodcombat elite\\floodcombat elite", "characters\\floodcarrier\\floodcarrier"}
CHARACTER_FAR_CUTS = {"characters\\jackal\\jackal", "characters\\grunt\\grunt", "characters\\sentinel\\sentinel", "characters\\hunter\\hunter", "characters\\crewman\\crewman", "characters\\pilot\\pilot", "characters\\elite\\elite_special\\elite_special"} | FLOOD_FAR_CUTS   # #376: the grunt too (import/3d/<map>/characters/grunt/grunt_far.obj, a cut of Halo's own super low)
CHARACTER_FAR_HEAD = {"characters\\jackal\\jackal"} | FLOOD_FAR_CUTS   # no Halo detail cutoff of their own: the far head exists at 50 px (floor_head)


def halo_lods_of(path):
    """The HALO_LODS slots of a model tag path, None when it is converted by the budget rules."""
    if path in HALO_LODS_EXCLUDED:
        return None
    return HALO_LODS.get(path) or (HALO_VEHICLE_LODS if path.startswith("vehicles\\") else None)
# Hero detail tiers (2026-10-20, the first person hands): extra near geometries the runtime draws instead of lod0 at OBJECT DETAIL
# Balanced / Fidelity (level.c hero_tier, src/model_tier.h). Per tier the hands' decimate_part ratio (no cross-node collapse, as MODEL_DECIMATE);
# None = the undecimated source. Fidelity is OpenCE: the hands draw with 0 pixels (first_person_weapons.c:601-614) over all-zero cutoffs and one
# geometry, so the whole source. Performance keeps lod0 (HAND_PART_CUTS), a Dreamcast departure for the SH4's vertex cost (PERF_NOTES character
# LOD). Xtreme falls back to the last tier (model_tier.h).
HERO_TIERS = {"characters\\cyborg\\fp\\fp": (0.8, None)}
TIER_NAMES = ("balanced", "fidelity", "xtreme")
TIER_LADDER = 0x100   # @92 high half (model_tier.h MODEL_TIER_LADDER): a Halo LOD head with the three tier slots' detail_cutoff_pixels
# Props (scenery, machines / doors, controls, light fixtures, placeholders, sound scenery; 2026-10-21): Halo's own meshes, never
# machine decimated. halo-64's rule (near at DEFAULT_BUDGET 800, far at FAR_SHARE of it) cut the single geometry that 137 of 162 props in the
# five built maps have to 25% of its triangles (the a10 oxy tank, 335 -> 90 triangles, came out as floating shards); OpenCE draws such a model whole at
# every size until its detail_cutoff_pixels cull (models/models.c:999, :1046-1051). Near = the best geometry, far = Halo's lowest slot, both whole
# (the same geometry is stored once). Dreamcast exception, PROP_MAX_TRIANGLES: a prop whose near mesh passes it must carry a hand cut from
# import/3d (tools/assets/blender_decimate_prop.py, each signed off against the real mesh in Blender) or the build stops. The cut ones (the maintainer's
# list 2026-10-21, measured fps destroyers): scenery lifepod_crashed (a30, 6954 -> 3974, sealed), holo control room display (b30, 2720 -> 852, a 5628
# vertex hologram shell), scenery pelican_crashed (b30, c10, 4277 -> 2744); and the a10 / a30 / b30 vehicles\lifepod (FAR_ONLY, 7486 -> 4590, sealed), whose hand cut
# replaces its far-only machine pass (hand_cut in convert). Props between 1500 and 3000 triangles (c_dropship_crashed, halo_destroyed, the fighterbomber
# scenery, index platform, holo halo ring) stay whole until a boot shows a cost.
PROP_MODELS = set()    # model tag indices used by prop tags and no other object class (main fills it)
PROP_CLASSES = {"scen", "mach", "ctrl", "lifi", "plac", "ssce"}
NON_PROP_CLASSES = {"bipd", "vehi", "weap", "eqip", "garb", "proj"}
PROP_MAX_TRIANGLES = 3000
BIPED_MODELS = set()   # non-hero model tag indices of the map's biped tags (main fills it)
# Character tiers (2026-10-22: "Never use super high on Dreamcast. High with your performance adjustments will be the cap for
# Fidelity+ ... Balanced gets Medium"): a non-hero character whose Halo low, medium and high geometries are all hand cut in import/3d
# (tools/assets/blender_cut_character.py, each cut signed off on hardware in Blender) is stored as three whole blobs, one per OBJECT DETAIL
# tier: models.pak the Performance one (near = the low cut), models_b.pak Balanced (the medium cut), models_f.pak Fidelity and Xtreme (the high
# cut; never super high). The far mesh is the same in all three: Halo's lowest geometry, with its own hand cut when import/3d has one (OVERRIDE).
# No tier table: the runtime (level.c model_row) loads the one blob of the level's tier, so only one is in RAM. A character without the cuts
# keeps today's bytes. Dreamcast departure from OpenCE models.c:1059-1063 (every slot by detail_cutoff_pixels, every frame): docs/PROP_REDUCTIONS.md
# "Character cuts".
CHARACTER_TIERS = (("performance", "low"), ("balanced", "medium"), ("fidelity", "high"))
CHARACTER_TIER_PAKS = {"balanced": "models_b.pak", "fidelity": "models_f.pak"}
# OUTPOST / FIREFIGHT arena far tier (2026-10-26: no prop pop-in, a ~100 triangle LOD; Halo: DCE DEPARTURE, docs/PROP_REDUCTIONS.md "Arena far tier"):
# an ORGANIC prop (shrub, rock, bush, ground cover; trees are the maintainer's hand cuts; never a hard-surface machine or a hero) whose geometry passes ARENA_FAR_TRIS gets a SECOND blob (one geometry, near == far),
# written to models_a.pak (a DCMT side pak like the character tiers'): Halo's mesh cut (quadric) to at most ARENA_FAR_TRIS triangles per geometry. Only an OUTPOST / FIREFIGHT run opens models_a.pak (level.c arena_pak_open); models.pak, so the campaign, is byte
# for byte what it was. Collision is the coll tag (objcoll): the cut only changes what is drawn.
ARENA_FAR_TRIS = 100
ARENA_PAK = "models_a.pak"
# Trees are NOT here (2026-10-26: she hand cuts the trees in Blender; QEM ate the canopy): they stay whole until her cut OBJs are wired as the tier.
ARENA_ORGANIC = ("scenery\\shrubs\\", "scenery\\rocks\\", "scenery\\bushes\\", "scenery\\flowers\\", "scenery\\grass\\",
                 "levels\\c40\\scenery\\c40_snowbush", "levels\\c40\\scenery\\c40_snow")   # plants are NOT here: their far tier is the 4 triangle cross-quad (xfar.py), never a 40 triangle mesh (2026-10-29)
# PLANT_CUT (2026-10-29, "c10 plants far too many polygons"; Halo: DCE DEPARTURE on looks only, SH4 vertex cost; docs/PERF_NOTES.md "Plant cut"): Halo gives these plants ONE LOD
# (near == far, 280-616 triangles x 135-421 placements), so models.pak stores a machine cut (UV-preserving quadric, the better of uv_cut / decimate_to by uv_stretch) as the near version and
# FAR_SHARE of it as the far one. OpenCE draws the whole mesh (models.c:1059-1064). False: Halo's mesh whole as before. The cut keeps the shader and UVs; alpha leaf cards can still thin, so
# the preview in models.json "plant_cut" (uv_stretch_max) is the check before a boot.
# 343 Guilty Spark "512 VQ and FULL FIDELITY like in the ONI DATABASE" (2026-10-29): the viewer's cube-map reflection on his monitor shader in
# the game too (the pass the viewer and the vehicles get: env_reflect.vehicle_env_source, VEHICLE_ENV_SPEC). In gameplay and cutscenes it follows
# ARMOUR REFLECTIONS (level.c: a non-vehicle env record), OFF draws none. His mesh is already Halo's one geometry (1126 triangles in every slot, the
# viewer's 2252 counts both permutations); his base map is convert_bitmaps.py HIRES512_BITMAPS.
FULL_FIDELITY_MODELS = {"characters\\monitor\\monitor"}
PC_REFLECT_MODELS = ("weapons\\plasma_cannon\\fp\\fp", "weapons\\plasma_cannon\\plasma_cannon")
PLANT_CUT_ON = False   # HELD until maintainers have seen the cuts in Blender (2026-10-29: a30 trees are Blender hand cuts); True ships the machine cut
PLANT_CUT_TRIS = {"levels\\c10\\scenery\\c10_plantclump": 160, "levels\\c10\\scenery\\c10_smallplant": 110, "levels\\c10\\scenery\\c10_bigplant": 140,
                  "scenery\\plants\\plant_yellowbig": 150, "scenery\\plants\\plant_yellowsmall": 150}   # near triangles per model (path prefix); far = FAR_SHARE of it
ARENA_BLOB = False   # convert(): True while the models_a.pak blob of a prop is made (main sets and clears it)
# XFAR, the far-far prop tier (2026-10-27; Halo: DCE DEPARTURE on looks only, SH4 vertex cost; docs/PERF_NOTES.md "Far-far props"): a far_scenery prop past OBJECT DISTANCE is drawn out to 50 wu
# as ONE cheap geometry, written to models_x.pak (a DCMT side pak like models_a.pak; models.pak stays byte for byte). An organic prop (arena_organic) of more than XFAR_MIN_TRIS triangles gets Halo's
# mesh cut (quadric) to XFAR_FAR_TRIS; her hand-made low-poly rock (import/3d/<map>/<key>/<name>_xfar.obj, import_3d.model_xfar_file) replaces that for its model. Props of XFAR_MIN_TRIS or fewer without a
# hand cut get no row (their own mesh is drawn out to 50 wu), hard-surface props and doors none. Trees are cards (xfar.py), not meshes.
XFAR_FAR_TRIS = 40
XFAR_MIN_TRIS = 150
XFAR_MESH_MIN_TRIS = 150   # = XFAR_MIN_TRIS: no 40 triangle meshes for Halo's 124 triangle boulders (2026-10-29: far tier is the hand cut or the 4 triangle cross-quad)
XFAR_PAK = "models_x.pak"
XFAR_BLOB = False   # convert(): True while the models_x.pak blob of a prop is made (main sets and clears it)
XFAR_MAX_TRIS = 60        # the QEM cut may grow from XFAR_FAR_TRIS to this when its UVs stretch (uv_cut_to); a prop that still stretches gets no row
XFAR_UV_STRETCH = 1.05    # 95th percentile of uv area / surface area, cut over whole (arena_far_report's uv_stretch_p95)
XFAR_UV_TOL = 0.02        # blender_sealed_qem.decimate uv_tol: a collapse must land on a removed face's own UV at the kept vertex, to within this (texture repeats)


class XfarSkip(Exception):
    """The XFAR cut of this prop cannot keep its texture within XFAR_UV_STRETCH at XFAR_MAX_TRIS: no models_x.pak row (its own mesh is drawn out to 50 wu)."""
# OUTPOST / FIREFIGHT enemies at Halo's SUPER LOW (2026-10-27: "The models are not all SUPER LOW like they are supposed to be for enemies"; Halo: DCE DEPARTURE,
# SH4 vertex cost): level.c draws a roster enemy on its far geometry (model_t.ff_low_far), which for every biped is Halo's lowest authored slot, whole. A CHARACTER_SLOT_LODS
# model stores another far slot in models.pak (elite_special: low, 2026-10-26 ruling for the campaign), so it gets a models_a.pak row (only an OUTPOST / FIREFIGHT run opens
# that pak) with these near / far slots: super low as the far geometry. Same tag, so the same nodes and markers; models.pak, so the campaign, is unchanged.
OUTPOST_SLOT_LODS = {"characters\\elite\\elite_special\\elite_special": ("low", "super low")}


def arena_organic(path):
    return path.startswith(ARENA_ORGANIC)


# MULTIPLAYER far tier (2026-11-04 order "remove the cross-quads from those maps": a far tree / plant is its own low LOD, else the existing xfar cut, "shitty" accepted;
# Lead ruling same day). mp_models.py sets XFAR_MP_TREES for the MP maps' models step only: the campaign never does, so models.pak / models_x.pak are byte for byte what they were.
# A model that carries its own super low geometry (a second geometry of 70 triangles or fewer, Halo's lod1) keeps it and gets no row.
XFAR_MP_TREES = False
XFAR_MP_OWN_LOD = ("scenery\\trees\\tree_leafy\\tree_leafy", "scenery\\trees\\tree_leafy_medium\\tree_leafy_medium", "scenery\\trees\\tree_leafy_sapling\\tree_leafy_sapling")


def xfar_mp_tree(path):
    """A tree or plant the MULTIPLAYER bake gives the XFAR cut (XFAR_MP_TREES), minus the models with their own super low geometry."""
    if not XFAR_MP_TREES or path in XFAR_MP_OWN_LOD:
        return False
    tail = path.rsplit("\\", 1)[-1]
    return ("\\trees\\" in path or tail.startswith("tree") or "\\plants\\" in path or "\\shrubs\\" in path)


XFAR_MP_PC = False
XFAR_PC_TREE_TRIS = 110
XFAR_PC_TREE_MAX_TRIS = 150
XFAR_PC_TREE_STRETCH = 1.25
XFAR_PC_PROP_TRIS = 80
XFAR_PC_PROP_MAX_TRIS = 120
XFAR_PC_PROP_STRETCH = 1.25
XFAR_PC_EXCLUDES = ("light fixture", "swamp_light_ground", "holo control", "holo command",
                    "beam emitter", "waterfall_spray_emitter")


def xfar_mp_pc_kind(path):
    """Halo PC exclusive map XFAR scenery category ('tree', 'prop', or None). Active only when XFAR_MP_PC is True."""
    if not XFAR_MP_PC:
        return None
    p = path.lower()
    if any(ex in p for ex in XFAR_PC_EXCLUDES):
        return None
    tail = p.rsplit("\\", 1)[-1]
    if "\\trees\\" in p or tail.startswith("tree") or "mp_tree_" in tail:
        return "tree"
    if ("\\rocks\\" in p or "boulder" in tail or "beacon" in tail or "flag_base" in tail
            or "c_field_generator" in tail or "c_storage" in tail
            or "h_barricade" in tail or "c_uplink" in tail):
        return "prop"
    return None


CHARACTER_TIERS_ON = True   # main: False with --no-character-tiers (models.pak as before, empty side paks)
# Johnson uses this model with placement variant 100 in campaign cinematics.  Each
# character tier blob carries this slot's geometry as an extra near row, so cutscenes
# need not pin models_f.pak or change the gameplay character tier loaded for a map.
# The slot is MEDIUM (2026-10-23, "cap him at medium": the high row was too heavy for a30's heap); level.c draws it only from
# OBJECT DETAIL Balanced up, Performance keeps its low.  The names keep "high" for the pak rows and the tests that pin them.
CINEMATIC_HIGH_MODELS = {"characters\\marine_armored\\marine_armored": "medium"}
# Uncut characters at OBJECT DETAIL Performance (the lead's go 2026-10-22 on: "Far is way too scary for LOD low", never far up
# close; docs/PERF_NOTES.md "Character near floor"): a non-hero character without the hand cuts stores Halo's own low (opence_low_slot) WHOLE as its
# models.pak blob, the Performance near mesh, in place of the budget's machine cut of the best geometry (about 1200 triangles), which moves to the
# side paks for Balanced and Fidelity / Xtreme unchanged. The near floor then draws it up close at Performance at Halo's own cost. False: as before.
LOW_TIER_UNCUT = True
CHAR_TIER_SLOT = None   # convert(): the Halo slot of the character tier being stored (convert_tiers), None: the budget rules
# Character near floor (2026-10-22: "Far is way too scary for LOD low... never show that up close"; docs/PERF_NOTES.md "Character near
# floor"): every non-hero biped model (BIPED_MODELS, not HALO_LODS) whose OpenCE super-low cutoff is above 0 carries a far head in its tier table
# (model_tier.h: one geometry word per permutation, all -1, so no tier geometry): far_pixels = detail_cutoff_pixels[1] (OpenCE models.c:1059-1063
# draws super low, index 0, only below it; halotags names that field "high detail cutoff", the opposite order) and the biped's bounding radius
# (render_frustum_sphere_diameter_in_pixels measures the bounding sphere). level.c draw_models then draws the near mesh above that projected
# diameter whatever the port's card, budget and character LOD rules say (character_floor). A model whose cutoff is 0 (one geometry in every
# slot, or flood bodies that never reach super low) gets none and keeps the port's rules.
CHARACTER_FLOOR = True
FLOOR_SLOT = 1   # OpenCE index of the slot above super low: its detail_cutoff_pixels is the far switch
# Hand cuts in import/3d that are NOT used (the build falls back to Halo's own geometry): (model, region, permutation, slot). The armoured marine's
# far cut of the two cap heads folded the cap into a point ("a pointy white hat", user report 2026-10-22); Halo's super low cap is whole (30 cap
# triangles, the face 8 / 58). Rendered side by side in session 66's check (bake_impostors.render_view of geometries 31-35, 58, 60).
CUT_REJECTS = {
    "characters\\marine_armored\\marine_armored": {("head", "head_marcus_cap-101", "super low"), ("head", "sgt_johnson-100", "super low")},
}


def rejected_geometries(tag):
    """The geometry indices of `tag` whose hand cut CUT_REJECTS leaves out."""
    rejects = CUT_REJECTS.get(tag.path, set())
    return {p[slot] for r in tag.node["regions"] for p in r["permutations"] for region, perm, slot in rejects
            if r["name"] == region and p["name"] == perm and p[slot] >= 0}


# Far hole seal: a far geometry of these models gets each hole loop closed with a fan over the
# loop's own vertices. A loop is left open when it is a seam to another region (a far geometry of
# another region has a boundary vertex there) or when the near geometry has the same opening.
FAR_SEAL_MODELS = {"characters\\marine\\marine", "characters\\marine_armored\\marine_armored"}
FAR_SEAL_DIGITS = 3        # vertices closer than 1e-3 wu are one corner when the loops are traced
FAR_SEAL_MIN_EDGES = 3     # a 2 edge loop is a sliver between two copies of one edge, no hole


def weld_keys(points):
    """One rounded position tuple per vertex: vertices at one place share a key."""
    return [tuple(np.round(p, FAR_SEAL_DIGITS)) for p in points]


def boundary_loops(keys, tris):
    """Closed loops of the edges only one triangle uses. tris: [(a, b, c)] of indices into keys.
    -> [[vertex index, ...]], each loop in the order the triangles wind its edges."""
    count = Counter()
    directed = {}
    for t in tris:
        for a, b in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])):
            u, v = keys[a], keys[b]
            if u == v:
                continue
            count[frozenset((u, v))] += 1
            directed[(u, v)] = a
    out_edges = {}   # corner -> [(next corner, vertex index)]; two loops may share a corner
    for (u, v), a in directed.items():
        if count[frozenset((u, v))] == 1:
            out_edges.setdefault(u, []).append((v, a))
    loops = []
    for start in list(out_edges):
        while out_edges.get(start):
            loop, u = [], start
            while out_edges.get(u):
                v, a = out_edges[u].pop()
                loop.append(a)
                u = v
                if u == start:
                    break
            if len(loop) >= FAR_SEAL_MIN_EDGES and u == start:
                loops.append(loop)
    return loops


def pieces_flat(pieces):
    """[(part, v, tris)] -> (positions (N, 3), nodes (N,), [(piece, local index)], triangles).
    The triangles index the flat vertex list."""
    points, nodes, where, tris = [], [], [], []
    for k, (_, v, t) in enumerate(pieces):
        base = len(where)
        points.extend(v["p"].astype(np.float64))
        nodes.extend(int(n) for n in v["n0"])
        where.extend((k, i) for i in range(len(v)))
        for j in range(0, len(t) - 2, 3):
            tris.append((base + t[j], base + t[j + 1], base + t[j + 2]))
    return points, nodes, where, tris


def loop_nodes(pieces):
    """The node set of every boundary loop of a geometry's pieces."""
    points, nodes, _, tris = pieces_flat(pieces)
    return {frozenset(nodes[i] for i in loop) for loop in boundary_loops(weld_keys(points), tris)}


def boundary_keys(pieces):
    """The welded positions of every boundary loop vertex of a geometry's pieces."""
    points, _, _, tris = pieces_flat(pieces)
    keys = weld_keys(points)
    return {keys[i] for loop in boundary_loops(keys, tris) for i in loop}


def seal_far_holes(pieces, near_nodes, seam_keys):
    """Close the hole loops of one far geometry.
    pieces: [(part, v, tris)]; near_nodes: loop_nodes of the near geometry; seam_keys:
    boundary_keys of the other regions' far geometries. A loop over several pieces is filled in
    the piece holding most of it, the other vertices copied in.
    -> (pieces, triangles added, vertices added)."""
    points, nodes, where, tris = pieces_flat(pieces)
    keys = weld_keys(points)
    out = [(p, v, list(t)) for p, v, t in pieces]
    added_tris = added_verts = 0
    for loop in boundary_loops(keys, tris):
        if frozenset(nodes[i] for i in loop) in near_nodes:
            continue
        if any(keys[i] in seam_keys for i in loop):
            continue
        host = Counter(where[i][0] for i in loop).most_common(1)[0][0]
        p, v, t = out[host]
        local = []
        for i in loop:
            k, j = where[i]
            if k != host:
                v = np.concatenate([v, pieces[k][1][j:j + 1]])
                j = len(v) - 1
                added_verts += 1
            local.append(j)
        for m in range(1, len(local) - 1):   # wound against the rim edges, so the fill faces out
            t.extend((local[0], local[m + 1], local[m]))
            added_tris += 1
        out[host] = (p, v, t)
    return out, added_tris, added_verts


def floor_head(m, tag):
    """(far_pixels, radius) of a character's near floor (CHARACTER_FLOOR), None when it gets none."""
    if not CHARACTER_FLOOR or GALLERY or tag.index not in BIPED_MODELS or tag.path in HERO_MODELS or halo_lods_of(tag.path):
        return None
    far_pixels = float(tag.node[f"{SLOT_NAMES[len(SLOT_NAMES) - 1 - FLOOR_SLOT]} detail cutoff"] or 0.0)
    if tag.path in CHARACTER_FAR_HEAD and far_pixels <= 0.0:
        far_pixels = 50.0   # Halo gives these no cutoff, and the head must exist for the near set's far mesh and the pixel switch: 50 px, the floor far_pixels the grunts, elites and Jackal carry (models.c:1059-1063)
    radius = next((float(t.node["bounding radius"]) for t in m.tags
                   if t.cls == "bipd" and t.node["model"] and t.node["model"].tag.index == tag.index), 0.0)
    return (far_pixels, radius) if far_pixels > 0.0 and radius > 0.0 else None
REFLECT = None   # reflection_materials.Session of the run (main), None: no opt-out and no catalog
VEHICLE_MODELS = set()   # model tag indices converted with the vehicle policy (main fills it from the scenario's vehicle palette)
VEHICLE_UNLOCK = set()   # vehicle models whose first pass left more than VEHICLE_MAX_TRIANGLES near: converted again with the seam edges free


def vehicle_slots(permutation, geoms):
    """One region permutation -> (near slot, near geometry, far slot, far geometry); (-1, -1, -1, -1) when it has none (vehicle policy above)."""
    by_slot = [permutation[name] for name in SLOT_NAMES]
    for near_slot in VEHICLE_SLOT_PREFERENCE:
        near = by_slot[near_slot]
        if 0 <= near < len(geoms):
            for far_slot in range(near_slot - 1, -1, -1):
                far = by_slot[far_slot]
                if 0 <= far < len(geoms) and far != near:
                    return near_slot, near, far_slot, far
            return near_slot, near, max(near_slot - 1, 0), near   # no distinct lower slot: the far mesh is the near geometry decimated again
    return -1, -1, -1, -1
# Parts drawn only in cutscenes (part flag PART_CINEMATIC_ONLY, level.c draw_regions): model path -> shader paths. OpenCE
# (models.c render_model) draws every part of the chosen detail level, so every a10 cryotube shows the Chief baked into its near
# geometry (1833 of its 2960 vertices). Port departure: the player never sees him in a tube in gameplay, and eight tubes in one room
# spent the object vertex budget on him.
PART_CINEMATIC_ONLY = 0x8000   # Halo's part flags use the low bits
PART_PAD_GLOW = 0x2000         # #102: the pad's low nibble is the self-illumination mask (convert_bitmaps.glow_mask), not the change colour (level.c glow_part_vertices)
GLOW_VERTEX_MODELS = ("characters\\monitor\\monitor", "scenery\\baton\\baton")   # #259: the glow stick too (level.c baton_part_vertices; its mask plain, GLOW_VERTEX_PLAIN)
GLOW_VERTEX_PLAIN = ("scenery\\baton\\baton",)   # #259: the multipurpose GREEN as it is (convert_bitmaps.GLOW_PLAIN), not the Spark's shaped mask
CLOUD_GRID = {"d40": 12}   # #453: d40's two cloud layers at 1 / 12 of the mask (194 -> about 110 vertices each: the heap offset, RAM table in F-SKY-CLOUD-453); every other map 1 / 16 (sky_cloud_mesh.GRID)
PART_SKY_CLOUD = 0x0800        # #453: a sky cloud part whose pad byte is the cover mask's alpha (sky_cloud_mesh.py); level.c gsky_load draws the plain picture tile x vertex alpha, only its uv slides
PART_PAD_PACKED = 0x4000       # change colours, step 1: the pad byte holds RED in its high nibble and the change colour mask in its low one
SHADER_CC = 8                  # shader flags bit 3 (src/level.c MODEL_SHADER_CC): the vertex pad carries the change colour mask; source in bits 16..17
# Change colours, step 1 (docs/ENEMY_BEHAVIOUR.md "Change colours, step 1"): the character models whose soso change colour (OpenCE
# rasterizer_xbox_models.c:1994-2016 diffuse_change_color = the object's change colour [source - 1], masked by the multipurpose map) is drawn
# from a per vertex mask (the BLUE channel fitted to the vertices, env_reflect.fit_vertex_mask) times the lit vertex colour. The Elite / Grunt
# armour is step 2 (tinted bitmaps); the Chief keeps its baked tint (convert_bitmaps.py TINT_BIPED).
CC_VERTEX_MODELS = ("characters\\jackal\\jackal", "characters\\floodcombat_human\\floodcombat_human",
                    "characters\\floodcombat elite\\floodcombat elite", "characters\\floodcarrier\\floodcarrier",
                    "characters\\marine\\marine", "characters\\marine_armored\\marine_armored", "characters\\crewman\\crewman")
# Change colours, step 2: the Elite / Grunt armour takes a tinted copy of its base map per palette row (convert_bitmaps.py cc_copies, data index
# CC_COPY_DATA_INDEX + row); shader flags bit 4 SHADER_CC_MAP marks such a shader for the runtime, the change colour index in bits 16..17.
SHADER_CC_MAP = 16
# DREAMCAST MAGIC (GALLERY only; the game draws none): a shader_transparent_meter (the plasma rifle's and pistol's heat gauge, the flamethrower's meters, the
# Warthog's gauges) is a masked meter driven by a weapon value that OpenCE draws EMPTY at rest. The viewer shows it charging: the gauge's bitmap as an additive part
# (kind 2) flagged SHADER_METER, whose brightness the runtime breathes between 0.25 and 1.0 (level.c meter_tint).
SHADER_METER = 32
# SH4DER-CORE's blade effect (third_party/SH4DER-PVR sh4der_blade.h, docs/plans/SH4DER_DC.md): material groups that the runtime draws with the library's tube / blocker glow
# (untextured additive, coloured by their base map's average) instead of their texture. Matched by shader tag name: tag indices differ per map.
# Dreamcast stand-in for the energy sword's two glw! widgets (OpenCE objects/widgets/glow.c), which the port does not render.
SHADER_SH4DER = 64
SH4DER_SHADERS = {"weapons\\energy sword\\shaders\\es blade top": 1, "weapons\\energy sword\\shaders\\es blade bottom": 1}
SH4DER_FALLBACK = (0.0, 1.0, 1.0)   # the sword light's tag colour (ligh 'energy sword dynamic'), when the base map cannot be read
# #178 (a10 bridge alert lens, 'levels\a10\shaders\light siren'): a map-less soso (no base, multipurpose or detail map) whose colour is only its animation colour
# constant. OpenCE lights it with that constant (rasterizer_xbox_models.c:1931-1953 self_illumination_color; :1840 binds base_map NONE, and
# rasterizer_xbox.c:1346 binds no texture for NONE). The port had no texture for it and skipped the part (level.c draw_part_missing), so the lens drew hollow.
# Such a shader is drawn flat in its colour, opaque and unlit (level.c MODEL_SHADER_FLAT). The colour rides in the shader's base field as 0xBBGGRR (glass_rgb_set order).
# Scoped to this one shader and to the builds that place the alert_light model (Lead 2026-11-08: d40 and the wizard test map too, the same hollow lens).
# Every other build keeps the old output (no flag). a10's obj-light lock is map-less white and stays as it was.
SHADER_FLAT = 1 << 24
SHADER_SKY_WATER = 1 << 28   # #296: a swat shader of a SKY model (a30's `water dusk`, the ocean below the horizon): src/level.c gsky_load draws it opaque (the translucent dark blend read as no ocean)
FLAT_SOSO_SHADERS = ("levels\\a10\\shaders\\light siren",)
FLAT_SOSO_MAPS = ("a10", "d40", "wizard")
CC_BITMAP_MODELS = ("characters\\elite\\elite", "characters\\grunt\\grunt", "characters\\elite\\elite_special\\elite_special",
                    "characters\\cyborg\\cyborg")   # the Chief: FIREFIGHT's Chief bots draw his armour map in their own colour (convert_bitmaps.py CHIEF_BOT_COLOURS); an actor-less Chief draws the base map as before
_CC_MASKS = {}


def cc_vertex_source(shader, model_path, models=CC_VERTEX_MODELS):
    """The change colour index (0-3) a step 1 (models: step 2's CC_BITMAP_MODELS) model's opaque soso takes, else None."""
    if model_path not in models or not shader or getattr(shader, "cls", None) != "soso" or not shader.tag:
        return None
    n = shader.tag.node
    src = n["change color source"]
    if src not in ("a", "b", "c", "d") or not n["multipurpose map"] or cb.base_map(shader)[1] not in (0, 3):
        return None
    return "abcd".index(src)


def glow_vertex_mask(m, soso, v, tris, uscale, vscale, plain=False):
    """#102: the shaped self-illumination GREEN (convert_bitmaps.glow_mask) at one part's vertices, fitted as cc_vertex_mask fits BLUE."""
    mp = soso["multipurpose map"]
    key = (id(m), mp.tag.index, "glow plain" if plain else "glow")
    if key not in _CC_MASKS:
        import convert_bitmaps as cbm
        img = cbm.decode(m, mp.tag.node["bitmap data"][0])
        green = None if img is None else np.asarray(img.convert("RGBA"))[..., 1].copy()
        _CC_MASKS[key] = None if green is None else green if plain else cbm.glow_mask(green)
    green = _CC_MASKS[key]
    if green is None:
        return np.zeros(len(v), np.uint8)
    uv = v["uv"].astype(np.float64) / 32767.0 * np.array([uscale * soso["map u scale"], vscale * soso["map v scale"]])
    return er.fit_vertex_mask(green, uv, tris)


def cc_vertex_mask(m, soso, v, tris, uscale, vscale):
    """The change colour mask at one part's vertices: the multipurpose map's BLUE (the channel convert_bitmaps.py bakes the Chief's tint with),
    fitted like the reflection mask (env_reflect.part_vertex_mask, the same uv transform)."""
    mp = soso["multipurpose map"]
    key = (id(m), mp.tag.index)
    if key not in _CC_MASKS:
        import convert_bitmaps as cbm
        img = cbm.decode(m, mp.tag.node["bitmap data"][0])
        _CC_MASKS[key] = None if img is None else np.asarray(img.convert("RGBA"))[..., 2].copy()
    blue = _CC_MASKS[key]
    if blue is None:
        return np.full(len(v), 255, np.uint8)
    uv = v["uv"].astype(np.float64) / 32767.0 * np.array([uscale * soso["map u scale"], vscale * soso["map v scale"]])
    return er.fit_vertex_mask(blue, uv, tris)
CINEMATIC_ONLY = {"levels\\a10\\devices\\cryotube\\cryotube": {"characters\\cyborg\\shaders\\armor"}}


def bone_sorted(v, tris):
    """Vertices by bone (PERF_NOTES 2026-10-19): level.c draw_part reloads XMTRX whenever a vertex's first node differs from the last one's, so a part
    stored in source order reloaded it on most vertices. Stable sort by (node 0, node 1), indices remapped."""
    order = np.lexsort((v["n1"], v["n0"]))
    if np.array_equal(order, np.arange(len(v))):
        return v, tris
    inv = np.empty_like(order)
    inv[order] = np.arange(len(order))
    return v[order], [int(inv[i]) for i in tris]


def blend_key(p, far):
    """Key of a part's skin-blend mark. The same part dict is read for the near and the far version (parts_of), so the key names the version
    whose own hand cut carried the rows: far True for a FAR_OVERRIDE callable, far False for an OVERRIDE callable."""
    return (id(p), bool(far))


def mark_blended(blended, p, cut, far):
    """Record part `p` when its hand cut callable `cut` carries skin sidecar rows (import_3d.py marks it skin_blended). far: the FAR_OVERRIDE table.
    A near OVERRIDE callable marks the near version only: a far version drawn from that part is still decimated (the far LOD)."""
    if getattr(cut, "skin_blended", False):
        blended.add(blend_key(p, far))


def blended_exempt(blended, p, label, n, want, far=False):
    """True when part `p` of the version `far` is a hand cut whose skin sidecar rows (import_3d.py skin_blends, the callable's skin_blended mark) put
    blended vertices in it: decimate_to keeps one node per vertex, so a second machine pass would collapse them away (a 150 triangle part kept 11 of
    20 blended vertices in tests/test_convert_models_blend.py). The part stays whole; the build says what the budget would have cut it to."""
    if blend_key(p, far) not in blended:
        return False
    print(f"  WARNING: {label}: hand cut with skin blend rows kept whole ({n} triangles; the budget would have taken it to {want})")
    return True


def check_part_indices(nverts, label):
    """A part's triangle list is stored as uint16 indices local to the part (np.array(..., np.uint16)): above 65536 vertices they wrap silently, so the
    build stops instead."""
    if nverts > 65536:
        raise ValueError(f"{label}: {nverts} vertices; a part's uint16 triangle indices stop at 65536")


def decimate_to(v, tris, target, lock_open=True, deviation=None):
    """Quadric edge collapse (halo-64) of a part down to `target` triangles, cross-node collapses allowed (not for the hands).
    lock_open False (far versions): open edges move too, or hard-surface models (lifepod, cryotube) barely simplify."""
    if len(tris) // 3 <= target:
        return v, tris
    verts = [(int(v["n0"][i]), tuple(float(c) for c in v["p"][i]), tuple(int(c) for c in v["uv"][i])) for i in range(len(v))]
    tri_in = [tuple(tris[i:i + 3]) for i in range(0, len(tris), 3)]
    max_dev = None
    if deviation is not None:   # halo-64 FIRST_PERSON_DEVIATION style: a share of the part's bounding box diagonal; the target is a most
        used_p = v["p"][sorted(set(tris))]
        max_dev = deviation * float(np.linalg.norm(used_p.max(0) - used_p.min(0)))
    out = decimate_mod.decimate(verts, tri_in, target, True, max_dev, lock_open)
    used = sorted({i for t in out for i in t})
    remap = {old: new for new, old in enumerate(used)}
    return v[used], [remap[i] for t in out for i in t]


def uv_cut(v, tris, target, uscale, vscale):
    """The UV-preserving quadric cut (her sealed-cut rule, blender_sealed_qem.decimate, pure numpy): every collapse keeps the kept vertex's position and must land on a removed face's own UV
    there (uv_tol XFAR_UV_TOL), no sliver bypass (sliver_area 0), the cut's corners snapped back onto the source's own (snap_corners). The part's vertices are welded by position so a UV seam
    is one edge with two corner UVs, as the sealed cut does. -> (vertices, triangles) in decimate_to's form; the rows keep the nearest source vertex's node and weight bytes."""
    import blender_sealed_qem as sq
    t = np.asarray(tris, np.int64).reshape(-1, 3)
    pos = v["p"].astype(np.float64)
    key, P, first, remap = {}, [], [], {}
    for i in sorted(set(t.reshape(-1).tolist())):
        k = tuple(np.round(pos[i] / 1e-5).astype(np.int64))
        if k not in key:
            key[k] = len(P)
            P.append(pos[i])
            first.append(i)
        remap[i] = key[k]
    scale = np.array([uscale, vscale]) / 32767.0
    faces, fuv, fnrm = [], [], []
    for a, b, c in t:
        f = [remap[a], remap[b], remap[c]]
        if len(set(f)) < 3:
            continue
        faces.append(f)
        fuv.append([tuple(v["uv"][i].astype(np.float64) * scale) for i in (a, b, c)])
        fnrm.append([tuple(v["n"][i].astype(np.float64) / 127.0) for i in (a, b, c)])
    P = np.array(P, np.float64)
    fch = [0] * len(faces)
    diag = float(np.linalg.norm(P.max(0) - P.min(0)))
    src = sq.source_corners(faces, fuv, fch, fnrm)
    f2, u2, n2 = [list(f) for f in faces], [list(u) for u in fuv], [list(n) for n in fnrm]
    alive, _, _ = sq.decimate(P, f2, u2, fch, n2, [True], target / max(1, len(faces)), 0.5 * diag, 0.0, XFAR_UV_TOL)
    sq.snap_corners(f2, u2, fch, n2, alive, src)
    rows, out_t, corner = [], [], {}
    for fi, f in enumerate(f2):
        if not alive[fi]:
            continue
        for j, p in enumerate(f):
            ck = (p, tuple(np.round(u2[fi][j], 5)), tuple(np.round(n2[fi][j], 3)))
            if ck not in corner:
                corner[ck] = len(rows)
                rows.append((p, u2[fi][j], n2[fi][j]))
            out_t.append(corner[ck])
    nv = np.zeros(len(rows), v.dtype)
    for r, (p, uv, nr) in enumerate(rows):
        nv[r] = v[first[p]]
        nv[r]["p"] = P[p]
        nv[r]["uv"] = np.clip(np.rint(np.array(uv) / scale), -32768, 32767)
        nrm = np.array(nr)
        nv[r]["n"] = np.clip(np.rint(nrm / max(np.linalg.norm(nrm), 1e-9) * 127), -127, 127)
    return nv, out_t


def uv_stretch(va, ta_, vb, tb, uscale, vscale):
    """p95 of uv area / surface area, cut over whole (the arena_far_report number) for one part."""
    a, b = _tri_stats(va, np.asarray(ta_).reshape(-1)), _tri_stats(vb, np.asarray(tb).reshape(-1))
    if a is None or b is None:
        return 1.0
    return float(np.percentile(b[2], 95) / max(np.percentile(a[2], 95), 1e-9))


def decimate_by_bone(v, tris, target, lock_open=True, deviation=None):
    """Vehicle far version: decimate each bone's triangles on its own (seams locked), a bone of VEHICLE_FAR_KEEP or fewer stays whole.
    One pass over the whole part took triangles from small bones (wheels, rack sides) and opened holes."""
    groups = {}
    for i in range(0, len(tris), 3):
        groups.setdefault(int(v["n0"][tris[i]]), []).extend(tris[i:i + 3])
    big = sum(len(g) // 3 for g in groups.values() if len(g) // 3 > VEHICLE_FAR_KEEP)
    small = len(tris) // 3 - big
    ratio = max(0.0, target - small) / max(1, big)
    vs, ts, base = [], [], 0
    for node in sorted(groups):
        g = groups[node]
        gv, gt = v, g
        if len(g) // 3 > VEHICLE_FAR_KEEP and ratio < 1.0:
            gv, gt = decimate_to(v, g, max(24, int(len(g) // 3 * ratio)), lock_open, deviation)
        else:
            used = sorted(set(g))
            remap = {old: new for new, old in enumerate(used)}
            gv, gt = v[used], [remap[i] for i in g]
        vs.append(gv)
        ts += [i + base for i in gt]
        base += len(gv)
    return np.concatenate(vs), ts


def shader_two_sided(shader):
    """Halo draws a model shader without back-face culling when its flags say two sided (soso bit 1, transparent kinds bit 2)."""
    return cb.two_sided(shader)


COUNTDOWN_LIMIT = 255   # numeric limit byte of a countdown display shader (src/level.c NUM_LIMIT_COUNTDOWN): no weapon counter has a limit that high


def flat_colour(sh):
    """#178: the 0xBBGGRR colour of a FLAT_SOSO_SHADERS soso with no base, multipurpose or detail map and one constant animation colour (lower = upper,
    not black) in a FLAT_SOSO_MAPS build, else None. Every other shader and build: None."""
    if cb.BUILD_MAP not in FLAT_SOSO_MAPS or not sh or not getattr(sh, "tag", None) or getattr(sh, "cls", None) != "soso" \
            or getattr(sh, "path", None) not in FLAT_SOSO_SHADERS:
        return None
    n = sh.tag.node
    if n["base map"] or n["multipurpose map"] or n["detail map"]:
        return None
    lo = tuple(float(c) for c in n["animation color lower bound"])
    hi = tuple(float(c) for c in n["animation color upper bound"])
    if lo != hi or not any(lo):
        return None
    r, g, b = (max(0, min(255, round(c * 255))) for c in lo)
    return r | g << 8 | b << 16


def sky_water(tag, sh):
    """#296: a swat (water) shader on a sky model (tag path under sky\\): the sky's ocean (and PC scex reflection sky water such as clear afternoon water simple)."""
    if not sh or not getattr(sh, "tag", None) or not (tag.path or "").startswith("sky\\"):
        return False
    cls = getattr(sh, "cls", None)
    if cls == "swat":
        return True
    return bool(cls == "scex" and getattr(getattr(tag, "m", None), "is_pc", False) and sh.tag.node["first map type"] != "2d map")


def numeric_flags(sh):
    """Chicago shader with the numeric bit (rasterizer_xbox_transparent_geometry.c:2459, a weapon's ammo and compass digits):
    flags bit 1 and the numeric counter limit in bits 8..15; the digit position is the shader permutation. 0 for any other shader."""
    if not sh or not getattr(sh, "tag", None) or getattr(sh, "cls", None) != "schi":
        return 0
    n = sh.tag.node
    if not (n["shader transparent chicago flags"] & 128) or not n["maps"]:
        return 0
    if n["extra flags"] & 2:   # the numeric countdown timer bit (rasterizer_xbox_transparent_geometry.c:2473): the digit comes from the timer, not an animation value (src/level.c numeric_entry)
        return 2 | (COUNTDOWN_LIMIT << 8)
    return 2 | ((int(n["numeric counter limit"]) & 255) << 8)


def orient(v, tris, double_weak=True):
    """Wind each triangle front = (b-a)x(c-a) along its corners' normals (see convert_bsp.orient) -> (tris, weak count)."""
    if not len(tris):
        return tris, 0
    idx, _, _, weak = cb.orient(v["p"].astype(np.float64), np.array(tris, np.int64).reshape(-1, 3), v["n"].astype(np.float64), double_weak)
    return idx.reshape(-1).tolist(), weak


# RT audit (2026-11-18, Junior's census of 23 maps' models*.pak): a triangle with no area draws as a LINE on a real PVR (an emulator draws nothing), and the first person parts are the ones on screen every
# frame (cyborg fp parts 1 and 3, the pistol, the sniper, the assault rifle part 1: 74-94 px long at 0.3 wu). A triangle covers no pixel when 2 x its area is under NO_AREA_RATIO x its longest edge squared
# (that ratio is the sine of its smallest angle, h / L of the sliver): 5e-5 is 0.003 degrees, an aspect of 1 : 20,000, which no modelled surface has; with an exact-zero test (cross <= 1e-12) it also
# covers the repeated-vertex triangles. A zero-width triangle can not be the only cover of a crack (no pixel), so dropping it opens none; the neighbours keep their vertices. 12 B off the index list per
# triangle, 0 runtime.
# DEPARTURE (2026-11-18: "maintainers have never seen an enemy hold one", the model has an exact-zero triangle that a real PVR draws as a line): the flamethrower, its first person model and its ammo
# powerup are not baked. 1,173 + 1,069 + 162 triangles, 46,648 + 39,640 + 4,596 B in each of 15 models.pak (the 12 multiplayer maps list every weapon tag, c20 and d20 the flood "flame thrower"
# variants no squad uses). export_weapons.held_model_of gives the variants no held model; the runtime asks a model by tag and draws nothing for one that is absent.
DROPPED_MODELS = {"weapons\\flamethrower\\flamethrower", "weapons\\flamethrower\\fp\\fp", "powerups\\flamethrower ammo\\flamethrower ammo"}
NO_AREA_RATIO = 5e-5
NO_AREA_DROPPED = [0]   # triangles dropped by this run (printed by main)
NO_AREA_CROSS = 1e-12


def drop_no_area(v, tris):
    """(tris without the triangles that have no area, how many were dropped); the part is left whole when every triangle would go (it is not an empty part)."""
    if not len(tris):
        return tris, 0
    p = v["p"].astype(np.float64)
    t = np.array(tris, np.int64).reshape(-1, 3)
    a, b, c = p[t[:, 0]], p[t[:, 1]], p[t[:, 2]]
    cn = np.linalg.norm(np.cross(b - a, c - a), axis=1)
    longest2 = np.maximum.reduce([((b - a) ** 2).sum(axis=1), ((c - a) ** 2).sum(axis=1), ((c - b) ** 2).sum(axis=1)])
    drop = (cn <= NO_AREA_CROSS) | (cn <= NO_AREA_RATIO * longest2)
    if not drop.any() or drop.all():
        return tris, 0
    return t[~drop].reshape(-1).tolist(), int(drop.sum())


def name32(s):
    return s.encode("latin-1")[:31].ljust(32, b"\0")


# ---- detail maps on objects (DCMD v2) ----
# OpenCE rasterizer_xbox_models.c model pass (:2107-2109): c[-84] = (detail_map_scale, detail_map_scale*detail_map_v_scale, 1, 1),
# c[-83] / c[-82] = shader_texture_animation_evaluate(base_map_scale * map_u_scale, base_map_scale.j * map_v_scale) rows.
# The model vertex programs (rasterizer_xbox_vertex_shaders_data.inc 9, 10, 17, 27; disassembled with the nv2a_vsh.c field
# layout) do  t = (dph(texcoord, c[-83]), dph(texcoord, c[-82]));  oT0.xy = t;  oT1.xy = t * c[-84].xy.  So c[-84] (the block's c0) multiplies the
# base map's MAP-SCALED (and animated) texcoord, not the raw one: detail uv = raw uv * model base map scale * shader map scale *
# detail scale. The runtime's base uv is raw * the model's base map scale (header uscale / vscale) and leaves out the shader's
# map u / v scale, so su / sv fold that in: su = detail scale * map u scale, sv = detail scale * detail v scale * map v scale.
# The base map's texture animation (texanim.py, DCMD v3) is carried into the detail uv by the runtime (level.c draw_part): uv x texanim
# transform x (su, sv), as OpenCE's oT1 = t x c[-84] (no eligible detail shader of a10 / a30 / a50 / b30 animates).
DETAIL_ENTRY = struct.Struct("<I3fBBH")   # 20 B
DETAIL_ELIGIBLE = 1
DETAIL_FUNCS = ("double biased multiply", "multiply", "double biased add")   # ShaderDetailFunction, OpenCE :214-252
DETAIL_MASKS = ("none", "reflection mask inverse", "reflection mask", "self illumination mask inverse", "self illumination mask",
                "change color mask inverse", "change color mask", "auxiliary mask inverse", "auxiliary mask")   # ShaderModelDetailMask
DETAIL_EMPTY = (0xFFFFFFFF, 0.0, 0.0, 0.0, 0, 0, 0)
# Masked detail (the Chief's armor: 2ab, mask "reflection mask", detail map scale 10). OpenCE set_environment_shader_pixel_shader
# (rasterizer_xbox_models.c:729-780): stage 0 puts the multipurpose map's RED in R1 (dot with c0 0x00FF0000), stage 3 then mixes
# T1 = (1 - mask) * k + mask * detail, k the function's neutral (1/2 for 2ab, 1 for ab); mask 1 is R1 inverted, mask 2 R1. Dreamcast
# departure: the PVR has no second texture, so the mask is the per vertex fit of RED in the vertex pad byte (env_reflect.part_vertex_mask,
# as the reflection pass) and the runtime scales the layer's fade colour by it. Only these models: the a10 cryotubes carry the armor
# shader on a baked Chief (8 x 1105 vertices behind glass, the same Dreamcast vertex budget reason as env_reflect.ENV_SPECS).
MASKED_DETAIL_MODELS = ("characters\\cyborg\\cyborg",)
VERTEX_MASKS = (1, 2)   # reflection mask inverse, reflection mask: multipurpose RED


def enum_index(value, names):
    """halotags decodes an enum to its name (or the raw number past the table) -> the number."""
    return names.index(value) if value in names else int(value) if isinstance(value, int) else 255


def detail_mask_of(shader):
    """The soso shader's ShaderModelDetailMask index, or 0."""
    if not shader or not getattr(shader, "tag", None) or getattr(shader, "cls", None) != "soso":
        return 0
    return enum_index(shader.tag.node["detail mask"], DETAIL_MASKS)


def detail_entry(shader, kind, ratio, vertex_mask=False):
    """-> (DETAIL_ENTRY tuple, reason). reason None when eligible; else why the runtime draws no detail layer.
    Eligible only for a soso shader with a detail bitmap, drawn opaque (kind 0), func 2ab or ab, mask none, or a VERTEX_MASKS mask when
    vertex_mask (the model's vertices carry it, MASKED_DETAIL_MODELS). Dreamcast departures (see docs/DETAIL_MAPS.md): other masks need
    the multipurpose map per pixel, which the port does not load (vehicles, grunts); kinds 1-4
    draw in the TR list without z write, where a detail layer would multiply the background; a+2b-1 has no PVR blend.
    far_sq: convert_bsp.detail_far (the Xbox tool's grey mip fade) at ratio = world units per runtime base uv unit."""
    if not shader or not getattr(shader, "tag", None) or getattr(shader, "cls", None) != "soso":
        return DETAIL_EMPTY, "not soso"
    n = shader.tag.node
    dep = n["detail map"]
    if not dep or not dep.tag or cb.bitmap_size(dep.tag) is None:
        return DETAIL_EMPTY, "no detail map"
    func = enum_index(n["detail function"], DETAIL_FUNCS)
    mask = enum_index(n["detail mask"], DETAIL_MASKS)
    scale = float(n["detail map scale"])
    su = scale * float(n["map u scale"])
    sv = scale * float(n["detail map v scale"]) * float(n["map v scale"])
    row = [dep.tag.index, su, sv, 0.0, min(func, 255), min(mask, 255), 0]
    if kind != 0:
        return tuple(row), f"kind {kind}"
    if func not in (cb.DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY, cb.DETAIL_FUNC_MULTIPLY):
        return tuple(row), "func a+2b-1"
    if mask != 0 and not (vertex_mask and mask in VERTEX_MASKS):
        return tuple(row), "mask"
    far = cb.detail_far(dep.tag, max(abs(su), abs(sv)), ratio, func)   # the denser axis reaches the grey mip first
    if far <= 0:
        return tuple(row), "grey"
    row[3], row[6] = min(far * far, cb.DETAIL_FAR_UNLIMITED), DETAIL_ELIGIBLE
    return tuple(row), None


def detail_far_text(entry):
    """An eligible entry's fade-out distance for models.json / the census: world units, or '-' when never grey."""
    return "-" if entry[3] >= cb.DETAIL_FAR_UNLIMITED else round(math.sqrt(entry[3]), 2)


def detail_census(infos):
    """Print per map which object shaders carry a detail map and whether the runtime draws it (one line per shader)."""
    seen = {}
    for info in infos:
        for d in info.get("detail", ()):
            row = seen.setdefault(d["shader"], dict(d, models=0))
            row["models"] += 1
            if d["reason"] is None and row["reason"] is not None:   # grey depends on the model's uv density
                row.update(reason=None, far=d["far"])
            elif d["reason"] is None and d["far"] != "-" and (row["far"] == "-" or d["far"] < row["far"]):
                row["far"] = d["far"]   # the nearest fade over the models sharing the shader
    eligible = [r for r in seen.values() if r["reason"] is None]
    reasons = {}
    for r in seen.values():
        if r["reason"] is not None:
            key = r["reason"].split()[0]
            reasons[key] = reasons.get(key, 0) + 1
    print(f"detail census: {len(seen)} object shaders with a detail map, {len(eligible)} eligible"
          + "".join(f", {k} {v}" for k, v in sorted(reasons.items())))
    for r in sorted(seen.values(), key=lambda r: (r["reason"] is not None, r["shader"])):
        state = f"far {r['far']}" if r["reason"] is None else f"no ({r['reason']})"
        print(f"  detail {state:24} models {r['models']:<3} {r['shader']}")


def vehicle_census(infos):
    """--vehicle-lod: the triangle count of every gameplay vehicle model; fails above VEHICLE_MAX_TRIANGLES near (vehicles spec D9) unless the
    model is Halo's own levels of detail (HALO_LODS: never decimated, 2026-10-21)."""
    rows = [i for i in infos if "vehicle_lod" in i]
    if not rows:
        return
    print(f"vehicle models (budget {VEHICLE_BUDGET} near, far >= {VEHICLE_FAR_MIN}, limit {VEHICLE_MAX_TRIANGLES}):")
    for i in rows:
        v = i["vehicle_lod"]
        print(f"  {i['name']:42} near {v['near_tris']:4} far {v['far_tris']:4}  slot {v['near_slot_name']} -> {v['far_slot']}"
              + ("  far decimated" if v["far_decimated"] else "") + ("  SEAMS UNLOCKED" if v["seams_unlocked"] else "")
              + ("  Halo's own LODs" if v.get("halo_lods") else ""))
    over = [i["name"] for i in rows if i["vehicle_lod"]["near_tris"] > VEHICLE_MAX_TRIANGLES and not i["vehicle_lod"].get("halo_lods")]
    if over:
        raise SystemExit(f"vehicle models over {VEHICLE_MAX_TRIANGLES} near triangles: {over}")


def prop_census(infos):
    """Props are Halo's own meshes (PROP_MODELS): lists the ones passing PROP_MAX_TRIANGLES and fails when one has no hand cut."""
    rows = [i for i in infos if "prop_lod" in i]
    if not rows:
        return
    for i in sorted((i for i in rows if isinstance(i.get("arena_far"), dict)), key=lambda i: -i["arena_far"].get("whole_tris", 0)):
        c = i["arena_far"]
        print(f"  arena far tier {i['name']:56} {c.get('whole_tris')} -> {c.get('tris')} tris  bbox {c.get('bbox_change')}  uv x{c.get('uv_stretch_p95')}  blob {c.get('models_pak_bytes')} -> {c.get('blob_bytes')} bytes")
    big = [i for i in rows if i["prop_lod"]["near_tris"] > PROP_MAX_TRIANGLES or i["prop_lod"]["hand_cut"]]
    print(f"prop models: {len(rows)} whole from Halo (far = near unless Halo has a lower slot), {len(big)} over {PROP_MAX_TRIANGLES} or hand cut:")
    for i in sorted(big, key=lambda i: -i["prop_lod"]["near_tris"]):
        p = i["prop_lod"]
        print(f"  {i['name']:60} near {p['near_tris']:5} far {p['far_tris']:5}" + ("  hand cut" if p["hand_cut"] else "  NO HAND CUT"))
    over = [i["name"] for i in big if i["prop_lod"]["near_tris"] > PROP_MAX_TRIANGLES and not i["prop_lod"]["hand_cut"]]
    if over:
        raise SystemExit(f"prop models over {PROP_MAX_TRIANGLES} triangles without a hand cut in import/3d (blender_decimate_prop.py): {over}")


def sh4der_effect(shader):
    """The SH4DER-DC effect id (1..15) of a shader by its tag name, 0 none."""
    tag = getattr(shader, "tag", None) if shader is not None else None
    return SH4DER_SHADERS.get(getattr(tag, "path", None), 0) if tag is not None else 0   # a tag without a path (a test stand-in) is no group


def sh4der_colour(m, shader, Va, Ia, parts, i, uscale, vscale):
    """The average colour of shader i's base map over the texels its stored triangles cover (uv wrapped), brightest channel 1:
    the SH4DER-DC colour. SH4DER_FALLBACK when the map cannot be decoded or nothing is covered."""
    from PIL import Image, ImageDraw
    base = cb.base_map(shader)[0]
    tags = getattr(m, "tags", None)
    if base is None or not tags or base >= len(tags):
        return SH4DER_FALLBACK
    data = tags[base].node["bitmap data"]
    img = cb.cbm.decode(m, data[0]) if data else None
    if img is None:
        return SH4DER_FALLBACK
    px = np.asarray(img.convert("RGB"), dtype=np.float64)
    h, w = px.shape[:2]
    uv = Va["uv"].astype(np.float64) * (np.array([uscale, vscale]) / 32767.0) * (w, h)
    mask = Image.new("L", (w, h), 0)
    draw = ImageDraw.Draw(mask)
    for sh, _, fv, _, fi, ni, _ in parts:
        if sh != i:
            continue
        for tri in Ia[fi:fi + ni].reshape(-1, 3).astype(np.int64) + fv:
            p = uv[tri]
            p = p - np.floor(p.min(axis=0) / (w, h)) * (w, h)   # into the first tile; a triangle crossing the edge is drawn wrapped too
            for ox in (0, -w):
                for oy in (0, -h):
                    draw.polygon([(float(x + ox), float(y + oy)) for x, y in p], fill=255)
    cover = np.asarray(mask) > 0
    if not cover.any():
        return SH4DER_FALLBACK
    rgb = px[cover].mean(axis=0) / 255.0
    top = float(rgb.max())
    return SH4DER_FALLBACK if top <= 0.0 else tuple(round(float(c) / top, 6) for c in rgb)


def shader_uv_ratio(Va, Ia, parts, shader, uscale, vscale):
    """convert_bsp.uv_ratio over every stored part of one shader, in runtime base uv (raw / 32767 * u/vscale)."""
    tris = [Ia[fi:fi + ni].reshape(-1, 3).astype(np.int64) + fv for sh, _, fv, _, fi, ni, _ in parts if sh == shader and ni >= 3]
    if not tris or not len(Va):
        return 0.0
    uv = Va["uv"].astype(np.float64) * (np.array([uscale, vscale]) / 32767.0)
    return cb.uv_ratio(Va["p"].astype(np.float64), uv, np.concatenate(tris))


def convert(m, tag, only_low=False):
    n = tag.node
    uscale, vscale = n["base map u scale"] or 1.0, n["base map v scale"] or 1.0
    nodes = n["nodes"]
    geoms = n["geometries"]
    shaders = n["shaders"]
    # d40's space shader (convert_bsp.sky_space_split) is two additive layers: the nebula as the shader itself, the stars as a shader entry of their own at the end; every part of the
    # space shader is stored a second time under it (emit_part).  Empty for every other model and map, whose shader table is untouched.
    star_of = {}
    for i, s in enumerate(list(shaders)):
        for pick in cb.sky_extra_picks(s["shader"]):
            if not star_of:
                shaders = list(shaders)
            star_of[i] = len(shaders)
            shaders.append(dict(s, shader=cb.SkyPick(s["shader"], pick)))
    # A multi-map sky shader draws its last stage (convert_bsp.sky_stage), at that map's own scale: folded into the stored uv, the header scales
    # carry the largest so a part with a smaller scale stores uv / (largest / its own). 1 everywhere for every other model.
    sky_scale = {i: st for i, s in enumerate(shaders) for st in [cb.sky_uv_scale(s["shader"])] if st}
    # #453: a SLIDING cloud shader (convert_bsp.sky_composite_period) keeps its cover mask FIXED as OpenCE does: the mask goes to the vertex alpha of a mesh cut on the mask's grid
    # (sky_cloud_mesh.py), the picture slides alone (level.c gsky_load). A cloud shader that does not slide keeps the baked composite.
    cloud_mask = {}
    for i, s in enumerate(shaders):
        comp = None if only_low else cb.sky_composite(s["shader"]) if s["shader"] is not None else None
        if comp and cb.sky_composite_period(s["shader"]):
            rows = sc.mask_rows(m, comp[1])
            if rows:
                cloud_mask[i] = rows
    sky_u = max([su for su, _ in sky_scale.values()] + [1.0])
    sky_v = max([sv for _, sv in sky_scale.values()] + [1.0])

    # Reflection pass (env_reflect.py): hero shaders, plus an opaque cube shader on a scenario vehicle. Vehicle reflection stays FULL
    # and is independently gated by VIDEO MORE; this avoids spending a second pass on every arbitrary scenery model.
    vehicle = tag.index in VEHICLE_MODELS and not only_low and not GALLERY
    env_src = {}
    for i, s in enumerate(shaders):
        ring = None if only_low else rs.env_source(m, tag, s["shader"])   # (soso, cube, spec, mask tag): its own pass, not the opt-out catalog
        if ring:
            env_src[i] = ring
            continue
        src = er.shader_env_source(s["shader"])
        spec = er.spec_for(s["shader"])
        if not src and (vehicle or tag.path in FULL_FIDELITY_MODELS or (GALLERY and tag.path not in er.SHEEN_MODELS)):   # the viewer: every cube shader of every model (OpenCE reflects every soso; the game only the Chief, vehicles and enemy sheen), the enemies keep their sheen record
            src, spec = er.vehicle_env_source(s["shader"]), er.VEHICLE_ENV_SPEC
        if not src and getattr(m, "is_pc", False) and tag.path in PC_REFLECT_MODELS:
            # Halo CE PC Fuel Rod Gun iridescent Covenant reflection (cubemap banshee) at ENV_LEVEL_VISOR (1)
            src, spec = er.vehicle_env_source(s["shader"]), er.EnvSpec(1, False, False, None)
        if not src and not only_low:   # an enemy's cube shader: the base pass sheen only (env_reflect.py SHEEN_ENV_SPEC, level 4)
            src, spec = er.sheen_env_source(s["shader"], tag.path), er.SHEEN_ENV_SPEC
        if src and cb.base_map(s["shader"])[1] == 0 and cb.base_map(s["shader"])[0] is not None and (spec.models is None or tag.path in spec.models):
            if REFLECT is not None and not only_low:
                REFLECT.note_model(tag.path, s["shader"].path)
            if REFLECT is None or only_low or REFLECT.model_on(tag.path, s["shader"].path):   # opt-out: no record, no mask, no tessellated alternatives
                mp = src[0]["multipurpose map"] if spec is er.ENV_SPECS[er.ARMOR] and src[0] else None
                env_src[i] = (*src, spec, mp.tag.index) if mp and mp.tag else (*src, spec)   # the Chief armour record names its multipurpose RED as a grey mask entry (convert_bitmaps CHIEF_MASK_SIDE): the cutscene mask pass
    # Masked detail (MASKED_DETAIL_MODELS): the shaders whose vertices carry the multipurpose RED in the pad byte for the detail layer, near and far
    # meshes alike (the detail distance reaches past the far switch), whatever the reflection opt-out says. RED is the reflection pass's mask too.
    mask_src = {i for i, s in enumerate(shaders)
                if not only_low and tag.path in MASKED_DETAIL_MODELS and detail_mask_of(s["shader"]) in VERTEX_MASKS}
    # Change colours, step 1: the shaders whose vertices carry the change colour mask (with RED in the high nibble where the pad byte has it)
    cc_src = {i: c for i, s in enumerate(shaders) for c in [None if only_low else cc_vertex_source(s["shader"], tag.path)] if c is not None}
    cc_map = {i: c for i, s in enumerate(shaders) for c in [cc_vertex_source(s["shader"], tag.path, CC_BITMAP_MODELS)] if c is not None}   # step 2
    flat_of = {i: c for i, s in enumerate(shaders) for c in [flat_colour(s["shader"])] if c is not None}   # #178: the flat soso colours (0xBBGGRR)

    def cc_pad(v, tris, sh, red_too):
        """v with the change colour mask in the pad byte (RED kept in the high nibble when red_too) -> (v, part flag)."""
        blue = cc_vertex_mask(m, shaders[sh]["shader"].tag.node, v, tris, uscale, vscale)
        v = v.copy()
        if red_too:
            v["pad"] = (v["pad"] & 0xF0) | (blue >> 4)
            return v, PART_PAD_PACKED
        v["pad"] = blue
        return v, 0

    # perm LOD pick: best / worst available geometry index
    regions, perms, markers, perm_lods = [], [], [], []
    need = set()
    biped = tag.index in BIPED_MODELS and not only_low and not vehicle
    halo_lods = halo_lods_of(tag.path) if not only_low and not DECIMATE and not GALLERY else None
    char_slot = CHAR_TIER_SLOT if biped and not halo_lods else None   # a character tier: its hand-cut slot is the near mesh, never decimated
    slots = {}   # vehicle policy: id(permutation row) -> (near slot, far slot)
    lod_rows = []   # HALO_LODS: per permutation its tier geometries (balanced, fidelity, xtreme), -1 none
    cinematic_high = CINEMATIC_HIGH_MODELS.get(tag.path) if char_slot else None
    for r in n["regions"]:
        first = len(perms)
        for p in r["permutations"]:
            order = [p["super high"], p["high"], p["medium"], p["low"], p["super low"]]
            order = [g for g in order if 0 <= g < len(geoms)]
            best = order[0] if order else -1
            low = order[-1] if order else -1
            if only_low:
                best = low
            if GALLERY:
                low = best   # the viewer draws the one geometry: the far slot is the same mesh, stored once
            if halo_lods:
                near_slot, far_slot, tier_slots = halo_lods
                best = p[near_slot] if 0 <= p[near_slot] < len(geoms) else best
                low = p[far_slot] if 0 <= p[far_slot] < len(geoms) else low
                lod_rows.append([p[s] if 0 <= p[s] < len(geoms) else -1 for s in tier_slots])
                if vehicle:
                    slots[len(perms)] = (SLOT_NAMES.index(near_slot), SLOT_NAMES.index(far_slot))
            elif vehicle:
                near_slot, best, far_slot, low = vehicle_slots(p, geoms)
                slots[len(perms)] = (near_slot, far_slot)
            elif biped:
                low = order[-1] if order else -1   # OpenCE's lowest authored geometry; preserve complete limbs.
                if char_slot:
                    best = slot_geometry(p, geoms, char_slot)
                if tag.path in CHARACTER_SLOT_LODS:   # Halo's own near / far slots, whole
                    best, low = (slot_geometry(p, geoms, s) for s in CHARACTER_SLOT_LODS[tag.path])
            first_marker = len(markers)
            for mk in p["markers"]:
                markers.append(mk)
            perms.append((p, best, low, first_marker, len(markers) - first_marker))
            if best >= 0: need.add((best, "near"))
            if low >= 0: need.add((low, "far"))
        regions.append((r["name"], first, len(perms) - first))
    for mk in (n.get("markers") or []):   # model-level markers (where "right hand", "primary trigger" live)
        for inst in mk["instances"]:
            region, perm, node = inst["region index"], inst["permutation index"], inst["node index"]
            if not (0 <= region < 255 and 0 <= perm < 255 and 0 <= node < len(nodes)):
                raise ValueError(f"{tag.path}: marker {mk['name']} instance region {region} permutation {perm} node {node}")
            markers.append({"name": mk["name"], "node index": node, "region": region, "permutation": perm,
                            "rotation": inst["rotation"], "translation": inst["translation"]})

    prop = tag.index in PROP_MODELS and not vehicle and not only_low
    hand_cut = bool(OVERRIDE) and (tag.path in FAR_ONLY or tag.path in CHARACTER_TIERS_OFF)   # the lifepod's hand cut (import/3d, blender_decimate_prop.py) is the model: no second machine pass over it; the d20 Flood captain's too (#328)
    plant_cut = PLANT_CUT_ON and prop and not OVERRIDE and next((n for k, n in PLANT_CUT_TRIS.items() if tag.path.startswith(k)), 0)   # near triangles, 0: none
    # A sky model (path under sky\\) is never cut: level.c gsky_load draws its lod0 only (a10's sky_mesh too); the machine far copy of every sky (dome 60 -> 14 triangles, ring 86 -> 20, clouds
    # 288 -> 45, d40 land 36 -> 9) was 3.3 KB (bloodgulch) to 6.1 KB (d40) of dead weight on the disc and in the load malloc (Cortana's find, #452): lod1 = lod0, stored once.
    budget = None if (halo_lods or DECIMATE or only_low or (prop and not plant_cut) or hand_cut or ("\\fp\\") in tag.path or tag.path.startswith("sky\\") or not BUDGETS) else BUDGETS.get(tag.index, DEFAULT_BUDGET)
    if plant_cut and budget is not None:
        budget = plant_cut
    if biped and tag.path in CHARACTER_SLOT_LODS:
        budget = None   # Halo's own slots are the model: no machine pass
    if char_slot:
        budget = None   # a character tier: the hand cut is the model, no machine pass over it
    if vehicle and budget is not None:
        budget = VEHICLE_BUDGET   # the group table's "vehi" 1500 undershoots on articulated models (Warthog shipped 1648 near): vehicles spec D9
    read = {}   # (geometry index, raw, far) -> [(part, vertices, triangles)] as stored; raw: before DECIMATE (the hero tiers' source); far: FAR_OVERRIDE
    blended = set()   # blend_key(part dict, version) of the hand cuts that carry skin sidecar rows: never decimated again (blended_exempt)
    cut_two_sided = set()   # shader indices a hand cut draws two sided (import_3d cut.json); filled by parts_of before any part is emitted
    cut_base = {}   # shader index -> base bitmap tag of a baked lily quad (lily_quads.py)

    def has_far_cut(gi):
        return not only_low and any(g == gi for g, _ in FAR_OVERRIDE)

    def parts_of(gi, raw=False, far=False):
        far = far and has_far_cut(gi)   # the far version's own hand cut (FAR_OVERRIDE), part by part; parts it leaves out stay as the near ones
        if (gi, raw, far) not in read:
            read[(gi, raw, far)] = []
            for pi, p in enumerate(geoms[gi]["parts"]):
                if p["vertex count"] and p["triangle count"]:
                    v, tris = read_part(m, p, uscale, vscale)
                    swap = PANE_SWAPS.get(tag.path, {}).get((gi, pi)) if not GALLERY else None
                    if swap is not None:   # PANE_SWAPS: another geometry's pane, the same shader and node frame (or the build stops)
                        sp = geoms[swap[0]]["parts"][swap[1]]
                        sv, tris = read_part(m, sp, uscale, vscale)
                        if sp["shader index"] != p["shader index"] or set(sv["n0"].tolist()) != set(v["n0"].tolist()):
                            raise ValueError(f"{tag.path}: G{gi}_P{pi} takes G{swap[0]}_P{swap[1]}, which is another shader or node frame")
                        v = sv
                    if GALLERY:
                        pass   # Halo's mesh as authored
                    elif far and (gi, pi) in FAR_OVERRIDE:
                        v, tris = FAR_OVERRIDE[(gi, pi)](v, tris)
                        mark_blended(blended, p, FAR_OVERRIDE[(gi, pi)], True)
                    elif (gi, pi) in OVERRIDE:
                        cut = OVERRIDE[(gi, pi)]
                        if getattr(cut, "dropped", False):   # import_3d cut.json "drop": the hand cut leaves Halo's part out
                            continue
                        v, tris = cut(v, tris)
                        mark_blended(blended, p, OVERRIDE[(gi, pi)], False)
                        if getattr(cut, "two_sided", False):   # import_3d cut.json "two_sided": this model draws the part's shader without culling
                            cut_two_sided.add(p["shader index"])
                        if getattr(cut, "base_bitmap", None) is not None:   # lily_quads.py: the quad's own baked bitmap (a bitmaps.pak entry of its own)
                            cut_base[p["shader index"]] = cut.base_bitmap
                    elif not raw and DECIMATE == MODEL_DECIMATE.get(tag.path) and HAND_PART_CUTS.get(tag.path, (None,))[0] == pi:
                        v, tris = hand_part_cut(v, tris, [x["name"] for x in n["nodes"]], HAND_PART_CUTS[tag.path][1:])
                    elif DECIMATE and not raw:
                        v, tris = decimate_part(v, tris)
                    read[(gi, raw, far)].append((p, v, tris))
        return read[(gi, raw, far)]

    def gtris(gi, far=False):
        return sum(len(t) // 3 for _, _, t in parts_of(gi, far=far))

    # A geometry is one region's permutation, so the budget is for the model as drawn: its regions' largest best geometries together.
    model_total = sum(max((gtris(b) for _, b, _, _, _ in perms[f:f + c] if b >= 0), default=0) for _, f, c in regions)
    ratio = 1.0 if budget is None or model_total <= budget else budget / model_total
    far_ratio = 1.0 if budget is None else max(min(1.0, FAR_MIN / max(1, model_total)), ratio * FAR_SHARE)
    if vehicle and budget is not None:
        far_total = sum(max((gtris(l) for _, _, l, _, _ in perms[f:f + c] if l >= 0), default=0) for _, f, c in regions)
        far_target = max(VEHICLE_FAR_MIN, VEHICLE_FAR_SHARE * min(model_total, budget))
        far_ratio = min(1.0, far_target / max(1, far_total))
    if biped:
        far_ratio = 1.0   # Source super-low (fallback lowest available), never decimated.
    # Weapons (2026-10-26: "just use the in-game's own super-low"): a third person weapon model whose lowest slot is a geometry of its
    # own draws Halo's authored super low whole as its far version; FAR_SHARE cut it again from 36-64 triangles to 8-32 (the plasma rifle: a box
    # and a triangle). One geometry models (first person, energy sword, rocket) keep the rule as before. The near version keeps the "weap" budget.
    weapon_own_far = tag.path.startswith("weapons\\") and "\\fp\\" not in tag.path and any(0 <= l != b for _, b, l, _, _ in perms)
    if weapon_own_far:
        far_ratio = 1.0
    far_only = tag.path in FAR_ONLY and budget is not None and not vehicle
    if far_only:
        ratio = far_ratio

    pc_xfar_kind = xfar_mp_pc_kind(tag.path) if XFAR_BLOB else None
    if XFAR_BLOB and pc_xfar_kind == "tree":
        tier_tris = XFAR_PC_TREE_TRIS
    elif XFAR_BLOB and pc_xfar_kind == "prop":
        tier_tris = XFAR_PC_PROP_TRIS
    else:
        tier_tris = XFAR_FAR_TRIS if XFAR_BLOB else ARENA_FAR_TRIS
    arena_cut = (ARENA_BLOB or XFAR_BLOB) and prop and (arena_organic(tag.path) or (XFAR_BLOB and (xfar_mp_tree(tag.path) or pc_xfar_kind is not None))) and model_total > (XFAR_MESH_MIN_TRIS if XFAR_BLOB else ARENA_FAR_TRIS)   # the models_a.pak / models_x.pak blob: one geometry cut to ARENA_FAR_TRIS / XFAR_FAR_TRIS, near == far

    def target_for(gi, role):
        total = gtris(gi)
        if arena_cut:   # OUTPOST / FIREFIGHT draws a prop's lowest tier only (level.c ff_lowest_tier): the blob holds that one geometry, near == far, so it is smaller than models.pak's
            return min(total, tier_tris)
        r = ratio if role == "near" else far_ratio
        return total if r >= 1.0 else max(4, int(total * r))

    plant_stretch = []
    alias = {}   # a far version no smaller than its near one is the near one
    for gi, role in sorted(need):
        if role == "far" and not biped and (gi, "near") in need and not has_far_cut(gi) and (target_for(gi, "far") >= 0.9 * target_for(gi, "near") or (vehicle and (tag.index in VEHICLE_UNLOCK or tag.path in VEHICLE_FAR_IS_NEAR))):
            alias[(gi, role)] = (gi, "near")
    far_seal_report = []   # FAR_SEAL_MODELS: per far geometry the fill it got

    def far_sealed(gi, pieces):
        """seal_far_holes over far geometry gi. Its near twin: the near geometry of the
        permutations that draw gi far. Its seams: the other regions' far geometries."""
        near_nodes, own_regions = set(), set()
        for r, (_, first, count) in enumerate(regions):
            for _, b, low, _, _ in perms[first:first + count]:
                if low == gi:
                    own_regions.add(r)
                    if b >= 0:
                        near_nodes |= loop_nodes(parts_of(b))
        seam_keys = set()
        for r, (_, first, count) in enumerate(regions):
            if r in own_regions:
                continue
            for other in {low for _, _, low, _, _ in perms[first:first + count] if low >= 0}:
                seam_keys |= boundary_keys(parts_of(other, far=True))
        sealed, added_tris, added_verts = seal_far_holes(pieces, near_nodes, seam_keys)
        if added_tris:
            row = {"geometry": gi, "triangles": added_tris, "vertices": added_verts}
            far_seal_report.append(row)
        return sealed

    geom_map, out_geoms, parts, V, I = {}, [], [], [], []
    tess_jobs = []   # (part index, shader, vertices, triangles) of the parts that get tessellated alternatives (env_reflect.EnvSpec.tess)
    wind = {}   # shader -> [weakly wound triangles, triangles]: a shader whose normals do not tell front from back stays two sided
    vcount = icount = 0

    # Flood soft groups (body_weights.SOFT_MODELS, lead spec F1): a sparse weight channel per part of the sac shaders, every geometry
    # (near, far, tiers); the vertices, the pad byte and the indices are unchanged. Not in the viewer's pak (GALLERY) or a low-only build.
    node_names = [nd["name"] for nd in nodes]
    soft_groups = bw.soft_groups(tag.path, node_names) if not only_low and not GALLERY else []
    soft_on = bool(soft_groups)
    soft_channels = {}   # part index -> channel packet (b'' none)
    soft_textures = {}   # shader index -> its base map, H x W x 3 uint8 (F2: the growth colour of the combat forms), None when it has none

    def soft_texture(sh):
        if not soft_on or not bw.SOFT_MODELS[tag.path].get("growth"):
            return None
        if sh not in soft_textures:
            soft_textures[sh] = None
            bm = cb.base_map(shaders[sh]["shader"])[0]
            bt = next((t for t in m.tags if t.index == bm), None) if bm is not None else None
            if bt is not None and bt.cls == "bitm" and bt.node["bitmap data"]:
                import convert_bitmaps as cbm   # noqa: E402 (as elsewhere in this file: imported where used)
                img = cbm.decode(m, bt.node["bitmap data"][0])
                soft_textures[sh] = np.asarray(img.convert("RGB")) if img is not None else None
        return soft_textures[sh]

    def cloud_vertex_alpha(v, tris, rows, us, vs):
        """v, tris of a sliding cloud part -> the same cut along the mask grid, pad = the mask alpha 0..255 at each vertex (sky_cloud_mesh.tessellate)."""
        fields = [(float(v["p"][i][0]), float(v["p"][i][1]), float(v["p"][i][2]),
                   float(v["uv"][i][0]) / 32767.0 * us, float(v["uv"][i][1]) / 32767.0 * vs,
                   float(v["n"][i][0]), float(v["n"][i][1]), float(v["n"][i][2]), float(v["n0"][i]), float(v["n1"][i]), float(v["w"][i])) for i in range(len(v))]
        tri_list = [(int(tris[k]), int(tris[k + 1]), int(tris[k + 2])) for k in range(0, len(tris) - 2, 3)]
        f2, t2 = scm.tessellate(fields, tri_list, CLOUD_GRID.get(cb.BUILD_MAP, scm.GRID))
        out = np.zeros(len(f2), v.dtype)
        for i, f in enumerate(f2):
            out["p"][i] = f[:3]
            out["uv"][i] = (int(np.clip(round(f[3] / us * 32767.0), -32768, 32767)), int(np.clip(round(f[4] / vs * 32767.0), -32768, 32767)))
            out["n"][i] = [int(np.clip(round(c), -128, 127)) for c in f[5:8]]
            out["n0"][i], out["n1"][i], out["w"][i] = int(round(f[8])), int(round(f[9])), int(round(f[10]))
            out["pad"][i] = int(round(255.0 * scm.mask_alpha(rows, f[3], f[4])))
        return out, np.array([c for t in t2 for c in t], np.uint16)

    def emit_part(p, v, tris, role, tier=False):
        """One stored part: winding, bone order, reflection mask, cinematic flag; appended to parts / V / I. tier: a hero tier (HERO_TIERS),
        no two sided vote and no tessellated alternatives."""
        nonlocal vcount, icount
        sh = p["shader index"]
        v_in, tris_in = v, tris
        tris, weak = orient(v, tris, not (0 <= sh < len(shaders) and (shader_two_sided(shaders[sh]["shader"]) or sh in cut_two_sided)))
        tris, no_area = drop_no_area(v, tris)   # the RT audit: no triangle with no area reaches the PVR (the first person parts above all)
        NO_AREA_DROPPED[0] += no_area
        if 0 <= sh < len(shaders) and not tier:   # a hero tier leaves the two sided vote to the base geometries (Performance stays byte-identical)
            w = wind.setdefault(sh, [0, 0])
            w[0] += weak
            w[1] += len(tris) // 3
        # Vertices by bone (PERF_NOTES 2026-10-19): level.c draw_part reloads XMTRX whenever a vertex's first node differs from the last
        # one's, so a part stored in source order reloaded it on most vertices. Stable sort by (node 0, node 1), indices remapped.
        cloud_part = sh in cloud_mask and len(v) and len(tris)
        if cloud_part:   # #453: cut on the mask grid, the mask alpha in the pad byte (uv floats are the shader's own: raw / 32767 x the model scale)
            v, tris = cloud_vertex_alpha(v, tris, cloud_mask[sh], uscale, vscale)
        v, tris = bone_sorted(v, tris)
        nv = len(v)
        far_visor = p.get(FAR_VISOR_KEY, False)
        if sh in env_src and (role == "near" or far_visor):   # the reflection mask at each vertex (PVR: no second texture; the runtime interpolates it), in the pad byte
            v = v.copy()
            v["pad"] = er.part_vertex_mask(m, env_src[sh][0], v, tris, uscale, vscale)
        elif sh in mask_src:   # the masked detail layer's RED (MASKED_DETAIL_MODELS), the far mesh too
            v = v.copy()
            v["pad"] = er.part_vertex_mask(m, shaders[sh]["shader"].tag.node, v, tris, uscale, vscale)
        flags = p["flags"] if isinstance(p["flags"], int) else 0
        if cloud_part:
            flags |= PART_SKY_CLOUD
        if sh in cc_src:
            v, packed = cc_pad(v, tris, sh, (sh in env_src and (role == "near" or far_visor)) or sh in mask_src)
            flags |= packed
        elif tag.path in GLOW_VERTEX_MODELS and not only_low and 0 <= sh < len(shaders) and shaders[sh]["shader"] and shaders[sh]["shader"].cls == "soso" \
                and shaders[sh]["shader"].tag.node["multipurpose map"]:   # #102: RED (the reflection mask) high nibble, the glow low
            green = glow_vertex_mask(m, shaders[sh]["shader"].tag.node, v, tris, uscale, vscale, tag.path in GLOW_VERTEX_PLAIN)
            v = v.copy()
            v["pad"] = (v["pad"] & 0xF0) | (green >> 4)
            flags |= PART_PAD_PACKED | PART_PAD_GLOW
        if 0 <= sh < len(shaders) and shaders[sh]["shader"] and shaders[sh]["shader"].path in CINEMATIC_ONLY.get(tag.path, ()):
            flags |= PART_CINEMATIC_ONLY
        if sh in env_src and role == "near" and env_src[sh][2].tess and not tier:
            tess_jobs.append((len(parts), sh, v, tris))   # the tessellated alternatives are made once the geometry is complete
        soft = b""
        if soft_on and 0 <= sh < len(shaders) and shaders[sh]["shader"]:
            soft = bw.soft_channel(bw.soft_weights(tag.path, node_names, shaders[sh]["shader"].path, v, tris, soft_texture(sh), (uscale, vscale)))
        if soft:
            flags |= bw.PART_BODY_MOTION | bw.PART_BODY_SOFT
        soft_channels[len(parts)] = soft
        if STRIP_ORDER and not GALLERY and 0 <= sh < len(shaders) and cb.base_map(shaders[sh]["shader"])[1] in ms.STRIP_KINDS:
            tris = ms.order_triangles([int(i) for i in tris])   # F-MODEL-STRIP-ORDER: the runtime join (level.c mstrip_put) finds longer strips; the z-buffered list draws the same picture
        parts.append((sh, flags, vcount, nv, icount, len(tris), p["centroid"]))
        V.append(v)
        check_part_indices(nv, f"{tag.path} part {len(parts)}")
        I.append(np.array(tris, np.uint16))
        vcount += nv
        icount += len(tris)
        if sh in star_of and not tier:   # the stars layer of d40's space shader: the same triangles again under the second shader entry (own vertices, own uv scale)
            emit_part(dict(p, **{"shader index": star_of[sh]}), v_in, tris_in, role, tier)

    visor_box = far_visor_box(tag, shaders, need, alias, parts_of)

    for key in sorted(need):
        if key in alias:
            continue
        gi, role = key
        geom_map[key] = len(out_geoms)
        first_part = len(parts)
        total = sum(len(t) // 3 for _, _, t in parts_of(gi, far=role == "far"))
        target = target_for(gi, role)
        pieces = parts_of(gi, far=role == "far")
        if role == "far" and tag.path in FAR_SEAL_MODELS and not GALLERY and not only_low:
            pieces = far_sealed(gi, pieces)
        for k, (p, v, tris) in enumerate(pieces):
            n = len(tris) // 3
            if target < total and n > 8 and not blended_exempt(blended, p, f"{tag.path} G{gi}", n, max(8, target * n // total), far=role == "far"):   # the version read as role's far flag (parts_of)
                share = max(8, target * n // total)
                # Articulated models share neck/shoulder seams between shader
                # parts. Unlocking those edges in far LOD opened visible holes
                # in the captain's uniform and detached his head.
                keep_seams = (len(nodes) > 1 or (role == "near" and not far_only)) and tag.index not in VEHICLE_UNLOCK and not arena_cut
                if arena_cut and XFAR_BLOB:   # her far-far QEM: the budget grows to XFAR_MAX_TRIS while the texture stretches; the UV-preserving cut first, the plain quadric cut when that stalls; a prop that cannot hold XFAR_UV_STRETCH has no row
                    whole_v, whole_t = v, tris
                    xfar_max = XFAR_PC_TREE_MAX_TRIS if pc_xfar_kind == "tree" else XFAR_PC_PROP_MAX_TRIS if pc_xfar_kind == "prop" else XFAR_MAX_TRIS
                    xfar_stretch_lim = XFAR_PC_TREE_STRETCH if pc_xfar_kind == "tree" else XFAR_PC_PROP_STRETCH if pc_xfar_kind == "prop" else XFAR_UV_STRETCH
                    best = None
                    for budget_tris in sorted({share, max(share, int(share * 1.25)), max(share, int(share * 1.5)), max(share, xfar_max * n // total)}):
                        for cut in (lambda: uv_cut(whole_v, whole_t, budget_tris, uscale, vscale), lambda: decimate_to(whole_v, whole_t, budget_tris, False)):
                            cut_v, cut_t = cut()
                            stretch = uv_stretch(whole_v, whole_t, cut_v, cut_t, uscale, vscale)
                            if len(cut_t) // 3 <= budget_tris * 1.15 and (best is None or stretch < best[0]):
                                best = (stretch, cut_v, cut_t)
                            if best is not None and best[0] <= xfar_stretch_lim:
                                break
                        if best is not None and best[0] <= xfar_stretch_lim:
                            break
                    if best is None or best[0] > xfar_stretch_lim:
                        if pc_xfar_kind == "tree" or (pc_xfar_kind == "prop" and model_total > 250):
                            if best is None:
                                cut_v, cut_t = decimate_to(whole_v, whole_t, max(8, xfar_max * n // total), False)
                                best = (uv_stretch(whole_v, whole_t, cut_v, cut_t, uscale, vscale), cut_v, cut_t)
                        else:
                            raise XfarSkip(f"{tag.path}: UV stretch {best[0] if best else float('nan'):.2f} within {xfar_max} triangles")
                    v, tris = best[1], best[2]
                elif plant_cut and not arena_cut:   # the better of the UV-preserving and the plain quadric cut by texture stretch
                    best = None
                    for cut in (lambda: uv_cut(v, tris, share, uscale, vscale), lambda: decimate_to(v, tris, share, False)):
                        cut_v, cut_t = cut()
                        stretch = uv_stretch(v, tris, cut_v, cut_t, uscale, vscale)
                        if len(cut_t) // 3 <= share * 1.15 and (best is None or stretch < best[0]):
                            best = (stretch, cut_v, cut_t)
                    if best is not None:
                        plant_stretch.append(best[0])
                        v, tris = best[1], best[2]
                elif vehicle and role == "far":
                    v, tris = decimate_by_bone(v, tris, share, keep_seams, VEHICLE_DEVIATION if tag.index in VEHICLE_UNLOCK else None)
                else:
                    v, tris = decimate_to(v, tris, share, keep_seams, VEHICLE_DEVIATION if vehicle and tag.index in VEHICLE_UNLOCK else None)
            if role == "far" and visor_box is not None:
                for split_p, split_v, split_tris in split_far_visor(p, v, tris, visor_box):
                    emit_part(split_p, split_v, split_tris, role)
                continue
            emit_part(p, v, tris, role)
        out_geoms.append((first_part, len(parts) - first_part))
    for k, v in alias.items():
        geom_map[k] = geom_map[v]
    geom_parts, geom_vcount, geom_icount = list(parts), vcount, icount
    alt_of = {}   # part index -> (part index + 1 of the 4x alternative, of the 16x alternative, 0 since F-VISOR-4X-CAP): bytes 32..35 of the part record
    tess_report = []

    def tessellate():
        nonlocal vcount, icount
        for part_index, sh, v, tris in tess_jobs:
            base = parts[part_index]
            alts = []
            for level in er.TESS_LEVELS:
                v2, t2 = er.subdivide(v, tris, level)
                v2, t2 = bone_sorted(v2, t2)
                v2 = v2.copy()
                v2["pad"] = er.part_vertex_mask(m, env_src[sh][0], v2, t2, uscale, vscale)
                if sh in cc_src:
                    v2, _ = cc_pad(v2, t2, sh, True)
                parts.append((sh, base[1] & ~(bw.PART_BODY_MOTION | bw.PART_BODY_SOFT), vcount, len(v2), icount, len(t2), base[6]))   # an alternative carries no soft channel
                check_part_indices(len(v2), f"{tag.path} tessellated part {part_index} level {level}")
                V.append(v2)
                I.append(np.array(t2, np.uint16))
                vcount += len(v2)
                icount += len(t2)
                alts.append(len(parts))
                tess_report.append(dict(part=part_index, level=level, vertices=len(v2), triangles=len(t2) // 3))
            alt_of[part_index] = tuple(alts) + (0,) * (2 - len(alts))   # the 16x slot stays 0 (env_reflect.TESS_LEVELS, F-VISOR-4X-CAP)
        tess_jobs.clear()
    tessellate()
    tier_geom, tier_report = {}, []   # (tier, source geometry) -> output geometry
    # Halo LOD tiers (HALO_LODS): Halo's own geometries, whole, each with its own visor and its tessellated alternatives; after the base ones so
    # "triangles" / "vertices" stay lod0 + lod1.
    for ti in range(len(TIER_NAMES) if halo_lods else 0):
        for gi in sorted({row[ti] for row in lod_rows if row[ti] >= 0}):
            if (gi, "near") in geom_map:
                tier_geom[(ti, gi)] = geom_map[(gi, "near")]
                continue
            first_part = len(parts)
            for p, v, tris in parts_of(gi):
                emit_part(p, v, tris, "near")
            geom_map[(gi, "near")] = tier_geom[(ti, gi)] = len(out_geoms)
            out_geoms.append((first_part, len(parts) - first_part))
            tessellate()
        drawn = [rows[0] for rows in ([i for i in range(f, f + c) if not perms[i][0]["name"].startswith("~")] or [f] for _, f, c in regions if c)]
        geoms_drawn = [tier_geom[(ti, lod_rows[i][ti])] for i in drawn if lod_rows[i][ti] >= 0]   # the model as drawn: each region's first non-blur permutation
        if geoms_drawn:
            recs = [r for g in geoms_drawn for r in parts[out_geoms[g][0]:out_geoms[g][0] + out_geoms[g][1]]]
            tier_report.append(dict(tier=TIER_NAMES[ti], triangles=sum(r[5] for r in recs) // 3, vertices=sum(r[3] for r in recs)))
    # Hero detail tiers (HERO_TIERS): after the tessellations, so every other model and the base geometries are stored as before.
    tiers = HERO_TIERS.get(tag.path) if not only_low and DECIMATE == MODEL_DECIMATE.get(tag.path) else None
    if tiers:
        raw_total = sum(max((sum(len(t) // 3 for _, _, t in parts_of(b, True)) for _, b, _, _, _ in perms[f:f + c] if b >= 0), default=0)
                        for _, f, c in regions)
        for ti, spec in enumerate(tiers):
            for gi in sorted({b for _, b, _, _, _ in perms if b >= 0}):
                if spec is None and not DECIMATE and ratio >= 1.0:   # the base near version is already the whole source
                    tier_geom[(ti, gi)] = geom_map[(gi, "near")]
                    continue
                src = parts_of(gi, True)
                total = sum(len(t) // 3 for _, _, t in src)
                target = total if spec is None or isinstance(spec, float) else min(total, int(total * spec / max(1, raw_total)))
                first_part = len(parts)
                for p, v, tris in src:
                    if blend_key(p, False) in blended and (isinstance(spec, float) or (target < total and len(tris) // 3 > 8)):
                        blended_exempt(blended, p, f"{tag.path} G{gi} tier", len(tris) // 3, f"{spec:g} of it" if isinstance(spec, float) else max(8, target * (len(tris) // 3) // total), far=False)
                    elif isinstance(spec, float):
                        v, tris = decimate_part(v, tris, (spec, None))
                    elif target < total and len(tris) // 3 > 8:
                        v, tris = decimate_to(v, tris, max(8, target * (len(tris) // 3) // total), True)
                    emit_part(p, v, tris, "near", tier=True)
                tier_geom[(ti, gi)] = len(out_geoms)
                out_geoms.append((first_part, len(parts) - first_part))
            for _, b, _, _, _ in perms[:1]:
                if b >= 0:
                    first, count = out_geoms[tier_geom[(ti, b)]]
                    tier_report.append(dict(tier=TIER_NAMES[ti], triangles=sum(r[5] for r in parts[first:first + count]) // 3,
                                            vertices=sum(r[3] for r in parts[first:first + count])))
    if cinematic_high:
        # The normal character tier stays the blob's base.  Johnson alone selects
        # these two legacy rows in level.c during a cutscene; both Fidelity/Xtreme
        # entries mean the hand-cut Halo high slot at every object-detail setting.
        cinematic_geom = {}
        source = {slot_geometry(p, geoms, cinematic_high) for p, _, _, _, _ in perms} - {-1}
        for gi in sorted(source):
            first_part = len(parts)
            for p, v, tris in parts_of(gi):
                emit_part(p, v, tris, "near", tier=True)
            cinematic_geom[gi] = len(out_geoms)
            out_geoms.append((first_part, len(parts) - first_part))
        for p, best, _, _, _ in perms:
            gi = slot_geometry(p, geoms, cinematic_high)
            if best >= 0 and gi in cinematic_geom:
                tier_geom[(0, best)] = tier_geom[(1, best)] = cinematic_geom[gi]
    Va = np.concatenate(V) if V else np.zeros(0, np.dtype([("p", "<f4", 3), ("n", "i1", 3), ("pad", "u1"), ("uv", "<i2", 2), ("n0", "u1"), ("n1", "u1"), ("w", "<u2")]))
    Ia = np.concatenate(I) if I else np.zeros(0, np.uint16)
    if len(Va) and Va["n0"].max() >= max(1, len(nodes)):
        raise ValueError(f"node index {Va['n0'].max()} >= node count {len(nodes)}")
    if sky_scale:
        for sh, _, fv, nv_, _, _, _ in parts:
            su, sv = sky_scale.get(sh, (1.0, 1.0))
            Va["uv"][fv:fv + nv_] = np.clip(np.rint(Va["uv"][fv:fv + nv_].astype(np.float64) * (su / sky_u, sv / sky_v)), -32768, 32767).astype(np.int16)

    sec = {}
    b = bytearray()
    soft_random = bw.SOFT_RANDOM if soft_groups and bw.SOFT_MODELS[tag.path].get("growth") else 0   # F2: each actor rolls on / off and a strength
    soft_anchor = {anchor: (g + 1) | soft_random for g, (anchor, _) in enumerate(soft_groups)}   # node pad (+6): its soft group + 1 (| SOFT_RANDOM), 0 elsewhere
    for ni, nd in enumerate(nodes):
        b += struct.pack("<hhhh3f4ff4x", nd["parent node index"], nd["first child node index"], nd["next sibling node index"], soft_anchor.get(ni, 0),
                         *nd["default translation"], *nd["default rotation"], nd["node distance from parent"])
    sec["nodes"] = bytes(b)
    sec["regions"] = b"".join(name32(nm) + struct.pack("<HH4x", f, c) for nm, f, c in regions)
    b = bytearray()
    for p, best, low, fm, mc in perms:
        b += name32(p["name"]) + struct.pack("<hhHHIh2x", geom_map.get((best, "near"), -1), geom_map.get((low, "far"), -1), fm, mc, p["flags"] if isinstance(p["flags"], int) else 0,
                                                 p.get("permutation number", 0) or 0)
    sec["perms"] = bytes(b)
    sec["markers"] = b"".join(name32(mk["name"]) + struct.pack("<hBB4f3f4x", mk["node index"], mk.get("region", 0xFF), mk.get("permutation", 0xFF),
                                                               *mk["rotation"], *mk["translation"]) for mk in markers)
    def sides(i, s):
        weak, total = wind.get(i, (0, 0))
        return int(shader_two_sided(s["shader"]) or i in cut_two_sided or weak > 0.25 * max(1, total))
    def kind_map(sh):   # (bitmap tag index or None, kind): the BSP converter's, except a meter in the viewer
        if GALLERY and sh is not None and sh.tag is not None and sh.cls == "smet" and sh.tag.node["map"]:
            return sh.tag.node["map"].tag.index, 2
        return cb.base_map(sh)
    is_meter = lambda sh: GALLERY and sh is not None and sh.tag is not None and sh.cls == "smet" and bool(sh.tag.node["map"])  # noqa: E731
    sec["shaders"] = b"".join(struct.pack("<IHHII", s["shader"].tag.index if s["shader"] else 0xFFFFFFFF, max(0, s["permutation"]), kind_map(s["shader"])[1],
                     flat_of[i] if i in flat_of else cut_base[i] if i in cut_base else 0xFFFFFFFF if kind_map(s["shader"])[0] is None else kind_map(s["shader"])[0],
                     sides(i, s) | numeric_flags(s["shader"]) | (SHADER_METER if is_meter(s["shader"]) else 0) | (SHADER_FLAT if i in flat_of else 0) | (SHADER_SKY_WATER if sky_water(tag, s["shader"]) else 0) | ((SHADER_CC | cc_src[i] << 16) if i in cc_src else 0) |
                     ((SHADER_CC_MAP | cc_map[i] << 16) if i in cc_map else 0) | ((SHADER_SH4DER | sh4der_effect(s["shader"]) << 20) if sh4der_effect(s["shader"]) else 0))
                     for i, s in enumerate(shaders))
    sec["geoms"] = b"".join(struct.pack("<HH4x", f, c) for f, c in out_geoms)
    sec["parts"] = b"".join(struct.pack("<hHIIII3fHH4x", sh, fl if isinstance(fl, int) else 0, fv, nv_, fi, ni, *c, *alt_of.get(k, (0, 0)))
                            for k, (sh, fl, fv, nv_, fi, ni, c) in enumerate(parts))
    sec["vertices"] = Va.tobytes()
    sec["indices"] = Ia.astype("<u2").tobytes()
    details = []
    for i, s in enumerate(shaders):
        entry, reason = detail_entry(s["shader"], cb.base_map(s["shader"])[1], shader_uv_ratio(Va, Ia, geom_parts, i, uscale, vscale), i in mask_src)
        if sh4der_effect(s["shader"]):   # SHADER_SH4DER: the detail floats carry the effect colour; such a shader never draws a detail layer
            assert reason is not None, f"{tag.path}: SH4DER shader {i} is detail-eligible"
            entry = (entry[0], *sh4der_colour(m, s["shader"], Va, Ia, geom_parts, i, uscale, vscale), entry[4], entry[5], entry[6])
        details.append((entry, reason))
    sec["detail"] = b"".join(DETAIL_ENTRY.pack(*e) for e, _ in details)
    order = ["nodes", "regions", "perms", "markers", "shaders", "geoms", "parts", "vertices", "indices", "detail"]
    # Glass (CE fidelity Phase D1, env_reflect.glass_env_source, ENV_LEVEL_GLASS): a record of its own, added once the geometry is stored, so no
    # vertex mask (the runtime takes the pad byte as 255 for glass), tessellation or opt-out catalog applies.
    for i, s in enumerate(shaders):
        g = None if only_low or i in env_src else er.glass_env_source(s["shader"])
        if g:
            env_src[i] = (g, g.cube, er.GLASS_ENV_SPEC)
    if env_src:
        sec["env"] = b"".join(er.ENV_ENTRY.pack(*(er.env_entry(*env_src[i]) if i in env_src else er.ENV_EMPTY)) for i in range(len(shaders)))
        order.append("env")
    tier_words = 0   # @92 high bits: geometries per tier row (0: the two of a HERO_TIERS row)
    if halo_lods and tier_geom:
        k = SLOT_NAMES.index(halo_lods[0])   # OpenCE detail_cutoff_pixels[k] of the near slot; halotags names the cutoffs in the opposite order
        far_pixels = float(tag.node[f"{SLOT_NAMES[len(SLOT_NAMES) - 1 - k]} detail cutoff"] or 0.0)
        radius = next((float(t.node["bounding radius"]) for t in m.tags   # the object (biped, vehicle) drawn with this model
                       if t.cls in ("bipd", "vehi") and t.node["model"] and t.node["model"].tag.index == tag.index), 0.0)
        # OpenCE models.c:1059-1063 walks every slot by its own cutoff; the runtime takes that ladder for the cinematic Chief (model_tier_cinematic)
        ladder = [float(tag.node[f"{SLOT_NAMES[len(SLOT_NAMES) - 1 - SLOT_NAMES.index(slot)]} detail cutoff"] or 0.0) for slot in halo_lods[2]]
        tier_words = len(TIER_NAMES)
        sec["tier"] = struct.pack("<5f", far_pixels, radius, *ladder) + b"".join(
            struct.pack(f"<{tier_words}h", *(tier_geom.get((ti, row[ti]), -1) for ti in range(tier_words))) for row in lod_rows)
        tier_words |= TIER_LADDER
        order.append("tier")
    elif tier_geom:
        # A cinematic high character keeps its normal character-floor head, so its
        # high row does not disable OpenCE's far switch outside the close cutscene.
        cinematic_floor = floor_head(m, tag) if cinematic_high else None
        prefix = struct.pack("<2f", *cinematic_floor) if cinematic_floor else b""
        tier_words = 2 if cinematic_floor else 0
        sec["tier"] = prefix + b"".join(struct.pack("<hh", *(tier_geom.get((ti, best), -1) for ti in range(2))) for _, best, _, _, _ in perms)
        order.append("tier")
    floor = None if tier_geom or only_low else floor_head(m, tag)
    if floor:   # CHARACTER_FLOOR: the far head, one word per permutation (-1: no tier geometry, model_tier_geom keeps lod0)
        tier_words = 1
        sec["tier"] = struct.pack("<2f", *floor) + struct.pack(f"<{len(perms)}h", *([-1] * len(perms)))
        order.append("tier")
    if any(soft_channels.values()):   # last, so the header's fixed section indices (detail 9, env 10) keep their places
        sec["soft"] = b"".join(soft_channels.get(k, b"") for k in range(len(parts)))
        order.append("soft")
    pos, offs = 96, []
    for k in order:
        pos = (pos + 31) & ~31
        offs.append(pos)
        pos += len(sec[k])
    hdr = b"DCMD" + struct.pack("<8H2I2f9I2I", len(nodes), len(markers), len(regions), len(perms), len(shaders), len(out_geoms), len(parts), 2,
                                len(Va), len(Ia), uscale * sky_u, vscale * sky_v, *offs[:9], offs[9], len(shaders))
    out = bytearray(hdr)
    for k, o in zip(order, offs):
        out += b"\0" * (o - len(out))
        out += sec[k]
    if env_src:
        out[80:88] = struct.pack("<II", offs[10], len(shaders))   # bytes 80..95 are zero header padding in a blob without the table
    if tier_geom or floor:
        out[88:96] = struct.pack("<II", offs[order.index("tier")], len(perms) | tier_words << 16)
    texanim_notes = []   # CE fidelity Phase C: an animated shader makes the blob DCMD v3 (texanim.py extend_dcmd), else it stays v2 byte for byte
    texanim_sec = ta.model_section(m, tag, shaders, texanim_notes)
    if texanim_sec:
        out = bytearray(ta.extend_dcmd(bytes(out), texanim_sec))
        if ta.IN_DEVICE in ta.MODEL_HEADER.unpack_from(texanim_sec, 0)[3:7] or any(ta.holo_display(s["shader"]) for s in shaders):   # the CE layers (2026-10-27, every build): a device-driven model, and every holo display (hardware report 2026-10-30: the band and readout never played)
            out = bytearray(ta.extend_layers(bytes(out), ta.layer_rows(shaders)))   # (the a30 / c10 bridge decks: census-device); every other blob is unchanged
        elif any(s["shader"] and s["shader"].path in ta.EXTRA_LAYER_SHADERS for s in shaders):   # #171: the a30 beam emitter's V scroll (texanim.EXTRA_LAYER_SHADERS, pad[1] LAYER_ALWAYS)
            out = bytearray(ta.extend_layers(bytes(out), ta.layer_rows(shaders)))
    if "soft" in order:   # each soft part's +36: the model-relative offset of its channel packet (after extend_dcmd, which moves every section)
        moved = struct.unpack_from("<I", out, 36 + 6 * 4)[0] - offs[order.index("parts")]
        cursor = offs[order.index("soft")] + moved
        for k in range(len(parts)):
            if soft_channels.get(k):
                struct.pack_into("<I", out, offs[order.index("parts")] + moved + k * 40 + 36, cursor)
                cursor += len(soft_channels[k])
    stats = dict(tag=tag.index, name=tag.path, nodes=len(nodes), regions=len(regions), perms=len(perms), markers=len(markers),
                 parts=len(parts), vertices=geom_vcount, triangles=geom_icount // 3, bytes=len(out),
                 shaders=[s["shader"].path for s in shaders if s["shader"]],
                 detail=[dict(shader=s["shader"].path, bitmap=e[0], far=detail_far_text(e) if e[6] else None, reason=r)
                         for s, (e, r) in zip(shaders, details) if s["shader"] and e[0] != 0xFFFFFFFF],
                 env=[dict(shader=shaders[i]["shader"].path, cube=env_src[i][1].index if env_src[i][1] else None) for i in sorted(env_src)],
                 env_tess=tess_report, env_extra_vertices=sum(r["vertices"] for r in tess_report),
                 env_extra_triangles=sum(r["triangles"] for r in tess_report))
    if tier_report:
        stats["tiers"] = tier_report
    if floor:
        stats["floor"] = {"far_pixels": floor[0], "radius": floor[1]}
    if texanim_notes:
        stats["texanim"] = texanim_notes
    if "soft" in order:
        stats["soft_groups"] = dict(version=bw.SOFT_VERSION, groups=len(soft_groups), bytes=len(sec["soft"]),
                                    vertices=sum(struct.unpack_from("<H", c)[0] for c in soft_channels.values() if c))
    if arena_cut or ((ARENA_BLOB or XFAR_BLOB) and prop and OVERRIDE):   # the QEM cut, or hand cut (import/3d <name>_arena.obj, main)
        stats["arena_far"] = True
    if plant_cut and plant_stretch:
        stats["plant_cut"] = dict(whole_tris=model_total, near_tris=int(plant_cut), uv_stretch_max=round(max(plant_stretch), 3), cuts=len(plant_stretch))
    if prop:
        far_total = sum(max((gtris(l, True) for _, _, l, _, _ in perms[f:f + c] if l >= 0), default=0) for _, f, c in regions)
        stats["prop_lod"] = {"near_tris": model_total, "far_tris": far_total, "hand_cut": bool(OVERRIDE)}
    if cut_two_sided:   # import_3d cut.json two_sided: the shaders this model draws without culling although Halo's shader is one sided
        stats["cut_two_sided"] = sorted(shaders[i]["shader"].path for i in cut_two_sided if shaders[i]["shader"])
    if cut_base:   # lily_quads.py: the baked top-down bitmap the quad draws instead of the shader's own base map
        stats["baked_base"] = {shaders[i]["shader"].path if shaders[i]["shader"] else str(i): b for i, b in sorted(cut_base.items())}
    if far_seal_report:
        stats["far_seal"] = far_seal_report
    if biped and tag.path in CHARACTER_SLOT_LODS:
        near_slot, far_slot = CHARACTER_SLOT_LODS[tag.path]
        stats["slot_lods"] = {"near_slot": near_slot, "far_slot": far_slot, "near_tris": model_total,
                              "far_tris": sum(max((gtris(l) for _, _, l, _, _ in perms[f:f + c] if l >= 0), default=0) for _, f, c in regions)}
    if weapon_own_far:
        stats["weapon_lod"] = {"far_tris": sum(max((gtris(l) for _, _, l, _, _ in perms[f:f + c] if l >= 0), default=0) for _, f, c in regions)}
    if vehicle and (budget is not None or halo_lods):
        stats["vehicle_lod"] = vehicle_report(regions, perms, geom_map, out_geoms, parts, slots, tag.index in VEHICLE_UNLOCK, bool(halo_lods))
    return bytes(out), stats, (Va, Ia, geom_parts)


def _tri_stats(v, tris):
    """(bounding box lo, hi, uv area / surface area of the triangles, one per triangle) of a geometry's triangles."""
    p = v["p"].astype(np.float64)
    uv = v["uv"].astype(np.float64) / 32767.0
    t = np.asarray(tris, np.int64).reshape(-1, 3)
    if not len(t):
        return None
    area = 0.5 * np.linalg.norm(np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]]), axis=1)
    e1, e2 = uv[t[:, 1]] - uv[t[:, 0]], uv[t[:, 2]] - uv[t[:, 0]]
    uva = 0.5 * np.abs(e1[:, 0] * e2[:, 1] - e1[:, 1] * e2[:, 0])
    used = p[np.unique(t)]
    return used.min(0), used.max(0), uva[area > 1e-9] / area[area > 1e-9]


def arena_far_report(plain, arena):
    """The silhouette and UV check of an arena cut (the cut keeps the prop's bounding box and its UVs). plain / arena: convert's
    (vertices, indices, parts) of models.pak's blob and of the models_a.pak blob. bbox_change: the largest bounding-box face movement over the plain
    extent; uv_stretch_p95: the 95th percentile of uv area / surface area, cut over whole (a cut that stretches its UVs reads far above 1); tris: the
    triangles stored, whole and cut."""
    def tris_of(data):
        V, Ia, parts = data
        out = []
        for _, _, vstart, nv, istart, ni, _ in parts:
            out.append(np.asarray(Ia[istart:istart + ni], np.int64).reshape(-1, 3) + vstart)
        return V, np.concatenate(out) if out else np.zeros((0, 3), np.int64)
    (va, ta), (vb, tb) = tris_of(plain), tris_of(arena)
    a, b = _tri_stats(va, ta.reshape(-1)), _tri_stats(vb, tb.reshape(-1))
    if a is None or b is None:
        return {}
    extent = np.maximum(a[1] - a[0], 1e-6)
    shrink = float(np.max(np.abs(np.concatenate([b[0] - a[0], b[1] - a[1]])) / np.tile(extent, 2)))
    stretch = float(np.percentile(b[2], 95) / max(np.percentile(a[2], 95), 1e-9))
    return dict(whole_tris=len(ta), tris=len(tb), bbox_change=round(shrink, 3), uv_stretch_p95=round(stretch, 3))


def vehicle_report(regions, perms, geom_map, out_geoms, parts, slots, unlocked, halo=False):
    """What a vehicle model draws: per region the largest non-blur permutation (a '~' name is the speed blur), summed.  near_slot / far_slot
    are the OpenCE slots (SLOT_NAMES) of the region with the most near triangles; far_slot is the slot BELOW the near one even when the far
    mesh is the near geometry decimated again (far_decimated). halo: Halo's own geometries (HALO_LODS), never decimated; far_decimated is then
    False even when the far slot holds the near geometry (the Warthog's low and super low are one)."""
    def tris(key):
        first, count = out_geoms[geom_map[key]]
        return sum(p[5] for p in parts[first:first + count]) // 3
    near = far = best_region = 0
    near_slot = far_slot = -1
    decimated = False
    for _, first, count in regions:
        rows = [i for i in range(first, first + count) if not perms[i][0]["name"].startswith("~") and perms[i][1] >= 0]
        if not rows:
            continue
        i = max(rows, key=lambda r: tris((perms[r][1], "near")))
        _, b, l, _, _ = perms[i]
        n, f = tris((b, "near")), tris((l, "far"))
        near, far = near + n, far + f
        if n > best_region:
            best_region, (near_slot, far_slot), decimated = n, slots[i], (b == l and not halo)
    return {"near_tris": near, "far_tris": far, "near_slot": near_slot, "far_slot": far_slot,
            "near_slot_name": SLOT_NAMES[near_slot] if near_slot >= 0 else None, "far_decimated": decimated,
            "seams_unlocked": unlocked, "budget": None if halo else VEHICLE_BUDGET, "halo_lods": halo}


def write_obj(path, data):
    Va, Ia, parts = data
    lines, base = [], 1
    for sh, fl, fv, nv, fi, ni, c in parts:
        lines.append(f"o part{sh}")
        lines += [f"v {x:.4f} {y:.4f} {z:.4f}" for x, y, z in Va["p"][fv:fv + nv]]
        ii = Ia[fi:fi + ni].reshape(-1, 3).astype(np.int64)
        lines += [f"f {a + base} {b + base} {c_ + base}" for a, b, c_ in ii]
        base += nv
    Path(path).write_text("\n".join(lines))


def slot_geometry(p, geoms, slot):
    """A permutation's geometry of `slot`, with Halo's fallback to the next lower slot when it is empty; -1 none."""
    for j in range(SLOT_NAMES.index(slot), -1, -1):
        if 0 <= p[SLOT_NAMES[j]] < len(geoms):
            return p[SLOT_NAMES[j]]
    return -1


def character_tiered(tag):
    """True when `tag` (a non-hero biped model) has every part of its low, medium and high geometries hand cut (OVERRIDE, import/3d)."""
    if not CHARACTER_TIERS_ON or tag.index not in BIPED_MODELS or tag.path in HERO_MODELS or tag.path in CHARACTER_TIERS_OFF or halo_lods_of(tag.path):
        return False
    geoms = tag.node["geometries"]
    gs = {slot_geometry(p, geoms, slot) for _, slot in CHARACTER_TIERS for r in tag.node["regions"] for p in r["permutations"]} - {-1}
    need = {(gi, pi) for gi in gs for pi, part in enumerate(geoms[gi]["parts"]) if part["vertex count"] and part["triangle count"]}
    return bool(need) and need <= set(OVERRIDE)


def opence_low_slot(tag):
    """The lowest slot above super low that OpenCE ever draws for `tag` (models.c:1059-1063 stops at the highest index whose
    detail_cutoff_pixels is 0, at the smallest sizes): Halo's low for the marines, Elites, Grunts, Jackals; the Flood combat forms' medium (their
    low cutoff is 0, so OpenCE never goes below medium). halotags names the cutoffs in the opposite order (index k = field SLOT_NAMES[4 - k])."""
    zero = [k for k in range(1, len(SLOT_NAMES)) if not float(tag.node[f"{SLOT_NAMES[len(SLOT_NAMES) - 1 - k]} detail cutoff"] or 0.0)]
    return SLOT_NAMES[max(zero)] if zero else "low"


def low_tier_candidate(tag):
    """An uncut non-hero character (not character_tiered): its Performance blob may be Halo's own lowest drawn slot (LOW_TIER_UNCUT)."""
    return (LOW_TIER_UNCUT and CHARACTER_TIERS_ON and tag.index in BIPED_MODELS and tag.path not in HERO_MODELS and not halo_lods_of(tag.path)
            and tag.path not in CHARACTER_SLOT_LODS and not character_tiered(tag))


def convert_low_tier(m, tag):
    """{tier: (blob, stats, data)} of an uncut character: Performance Halo's own slot whole (opence_low_slot, no machine pass), Balanced and
    Fidelity the model as before (the budget's cut of the best geometry). None when that slot is not lighter than the model as before (one
    geometry in every slot: the crewman, pilot, hunter): then the caller stores that conversion alone."""
    global CHAR_TIER_SLOT
    plain = convert(m, tag)
    try:
        CHAR_TIER_SLOT = opence_low_slot(tag)
        low = convert(m, tag)
    finally:
        CHAR_TIER_SLOT = None
    if low[1]["triangles"] >= plain[1]["triangles"]:
        return None, plain
    low[1]["performance_slot"] = opence_low_slot(tag)
    return {"performance": low, "balanced": plain, "fidelity": plain}, plain


def convert_tiers(m, tag):
    """The character tier blobs of a character_tiered tag: {tier name: (blob, stats, data)}."""
    global CHAR_TIER_SLOT
    out = {}
    try:
        for tier, slot in CHARACTER_TIERS:
            CHAR_TIER_SLOT = slot
            out[tier] = convert(m, tag)
    finally:
        CHAR_TIER_SLOT = None
    return out


TIER_PAK_MAGIC = b"DCMT"   # a side pak: 'DCMT' | count | count x {tag, offset, size, crc32 of the tag's models.pak blob} | blobs


def write_tier_pak(rows):
    """[(tag, blob, base crc)] -> a DCMT side pak. base crc: the models.pak (Performance) blob's; the impostor and scripted cards are baked
    from models.pak and level.c checks a motion card against it (a tier blob is the same model at another detail)."""
    rows = sorted(rows, key=lambda r: r[0])
    head = (8 + 16 * len(rows) + 31) & ~31
    table, blobs = bytearray(TIER_PAK_MAGIC + struct.pack("<I", len(rows))), bytearray()
    for tag, blob, crc in rows:
        blobs += b"\0" * (-len(blobs) % 32)
        table += struct.pack("<IIII", tag, head + len(blobs), len(blob), crc)
        blobs += blob
    return bytes(table) + b"\0" * (head - len(table)) + bytes(blobs)


def read_tier_pak(data):
    """A DCMT side pak -> [(tag, blob, base crc)]."""
    if len(data) < 8 or data[:4] != TIER_PAK_MAGIC:
        raise ValueError("not a DCMT tier pak")
    count, = struct.unpack_from("<I", data, 4)
    if count > 65535 or 8 + 16 * count > len(data):
        raise ValueError("truncated tier pak table")
    rows = []
    for i in range(count):
        tag, off, size, crc = struct.unpack_from("<IIII", data, 8 + 16 * i)
        if off < 8 + 16 * count or off + size > len(data) or (size and (size < 96 or data[off:off + 4] != b"DCMD")):   # size 0: the XFAR self row (MULTIPLAYER, xfar_mp_tree)
            raise ValueError("invalid tier pak entry")
        rows.append((tag, data[off:off + size], crc))
    return rows


def replace_model_blobs(archive, replacements):
    """Repack selected model blobs; every other model remains byte-identical."""
    if len(archive) < 8 or archive[:4] != b"DCMP":
        raise ValueError("not a DCMP model archive")
    count, = struct.unpack_from("<I", archive, 4)
    end = 8 + count * 12
    if end > len(archive):
        raise ValueError("truncated model table")
    rows, seen, blobs = [], set(), bytearray()
    head = (end + 31) & ~31
    for i in range(count):
        tag, offset, size = struct.unpack_from("<III", archive, 8 + i * 12)
        if tag in seen or offset < end or offset + size > len(archive):
            raise ValueError("invalid model table entry")
        seen.add(tag)
        blob = replacements.get(tag, archive[offset:offset + size])
        if len(blob) < 96 or blob[:4] != b"DCMD":
            raise ValueError("invalid model blob")
        blobs += b"\0" * (-len(blobs) % 32)
        rows.append((tag, head + len(blobs), len(blob)))
        blobs += blob
    if set(replacements) - seen:
        raise ValueError("replacement model absent from archive")
    table = b"DCMP" + struct.pack("<I", count) + b"".join(struct.pack("<III", *r) for r in rows)
    return table + b"\0" * (head - len(table)) + blobs


def main(argv):
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    cb.BUILD_MAP = name   # convert_bsp.sky_space_split: d40's space shader draws its stars and nebula as two layers; a10 and every other map keep SKY_A10 out of the stage rule
    ta.FADE_PARALLEL_ON = name != "a10"   # the volume lights' fade-when-parallel bit: every map but the frozen a10 (2026-10-30)
    global DECIMATE, ARENA_BLOB, XFAR_BLOB
    everything = None
    if "--decimate" in argv:
        ratio = float(argv[argv.index("--decimate") + 1])
        dev = float(argv[argv.index("--max-deviation") + 1]) if "--max-deviation" in argv else None
        everything = (ratio, dev)
    out = ht.ROOT / "assets_build" / name
    out.mkdir(parents=True, exist_ok=True)
    m = ht.load_map(name)
    cb.cbm.enable_edits(m, name, "--no-import" not in argv)   # soft / SH4DER colours, reflection masks: the edited textures
    tags = [t for t in m.find("mode") if getattr(m, "is_pc", False) or t.path not in DROPPED_MODELS]   # keep flamethrower models on PC maps (drop_no_area strips degenerate tris)
    names = i3.model_names(tags)
    only = {int(x) for x in argv[argv.index("--only-model") + 1].split(",")} if "--only-model" in argv else None   # one tag or a comma list
    if only is not None:
        tags = [t for t in tags if t.index in only]
        if len(tags) != len(only):
            raise ValueError(f"model tags {sorted(only - {t.index for t in tags})} absent from map")
    if "--no-budget" not in argv:   # per-model budgets by the object groups that use each model (the largest wins)
        for t in m.tags:
            if t.cls in GROUP_BUDGETS and t.node["model"]:
                BUDGETS[t.node["model"].tag.index] = max(BUDGETS.get(t.node["model"].tag.index, 0), GROUP_BUDGETS[t.cls])
        used = {}   # model tag index -> object classes that use it
        for t in m.tags:
            if t.cls in PROP_CLASSES | NON_PROP_CLASSES and t.node["model"]:
                used.setdefault(t.node["model"].tag.index, set()).add(t.cls)
        PROP_MODELS.update(i for i, cls in used.items() if cls & PROP_CLASSES and not cls & NON_PROP_CLASSES)
        for t in m.tags:   # characters: authored far geometry, heroes excepted
            if t.cls == "bipd" and t.node["model"] and t.node["model"].tag.path not in HERO_MODELS:
                BIPED_MODELS.add(t.node["model"].tag.index)
        if "--vehicle-lod" in argv:   # gameplay vehicles of the scenario's vehicle palette: ONE low geometry, 600 triangles, never a card
            scn = m.find("scnr")[0].node
            placed = {int(v["type"]) for v in scn["vehicles"]}   # a palette entry no placement uses is never created: it keeps the old rule
            for k, entry in enumerate(scn["vehicle palette"]):
                if k in placed and entry["name"] and entry["name"].tag.node["model"]:
                    VEHICLE_MODELS.add(entry["name"].tag.node["model"].tag.index)
            for index in VEHICLE_MODELS:
                BUDGETS[index] = VEHICLE_BUDGET
        BUDGETS[-1] = 0   # marks "budgets on"
    global REFLECT
    REFLECT = rm.Session(name, use_file="--no-reflection-file" not in argv)
    global CHARACTER_TIERS_ON
    CHARACTER_TIERS_ON = "--no-character-tiers" not in argv and "--lod-only-low" not in argv and everything is None
    infos, blobs, rows = [], bytearray(), []
    arena_rows = []   # [(tag, blob, crc32 of its models.pak blob)]: the models_a.pak props (arena_organic, ARENA_FAR_TRIS)
    xfar_rows = []    # the same for models_x.pak (XFAR_FAR_TRIS, her _xfar.obj hand cuts)
    side = {tier: [] for tier in CHARACTER_TIER_PAKS}   # tier -> [(tag, blob, crc32 of its models.pak blob)]
    proxy_rows = []   # [(tag, row)]: the characters whose shadow proxy beat the clustered far mesh (shadow_proxy.py gate)
    for t in tags:
        OVERRIDE.clear()
        FAR_OVERRIDE.clear()
        DECIMATE = everything or MODEL_DECIMATE.get(t.path)
        if "--no-import" not in argv:
            OVERRIDE.update(i3.model_overrides(m, t, names, name))
            if lq.wanted(name, t, names):   # a lily pad cluster with her wired quad cut: the quad made from the tag's own frame + its baked bitmap (lily_quads.py)
                OVERRIDE.clear()
                OVERRIDE.update(lq.overrides(m, t))
            for key in [k for k in OVERRIDE if k[0] in rejected_geometries(t)]:
                del OVERRIDE[key]   # CUT_REJECTS: Halo's own geometry
            if t.path in VEHICLE_FAR_CUTS or t.path in PROP_FAR_CUTS or t.path in CHARACTER_FAR_CUTS:
                FAR_OVERRIDE.update(i3.model_overrides(m, t, names, name, far=True))
        # A first person weapon with a hand cut in import/3d (every part replaced: the assault rifle's 920 triangle cut, 2026-10-26: one
        # model for every OBJECT DETAIL, Halo's own map and UVs) is drawn as cut: no budget pass over it, no second tier.
        if DECIMATE is None and t.path.startswith("weapons\\") and "\\fp\\" in t.path and not OVERRIDE:
            _, plain, _ = convert(m, t)
            if plain["triangles"] > FP_WEAPON_BUDGET:
                DECIMATE = (FP_WEAPON_BUDGET / plain["triangles"], -FP_DEVIATION)
        try:
            tiers = convert_tiers(m, t) if character_tiered(t) else None
            plain = None
            if tiers is None and low_tier_candidate(t):
                tiers, plain = convert_low_tier(m, t)
            if tiers:
                blob, stats, data = tiers["performance"]
                stats["character_tiers"] = {k: dict(bytes=len(b), triangles=st["triangles"], vertices=st["vertices"]) for k, (b, st, _) in tiers.items()}
                for tier in CHARACTER_TIER_PAKS:
                    side[tier].append((t.index, tiers[tier][0], zlib.crc32(blob)))
            else:
                blob, stats, data = plain or convert(m, t, "--lod-only-low" in argv)
            if not tiers and t.index in VEHICLE_MODELS and stats.get("vehicle_lod", {}).get("near_tris", 0) > VEHICLE_MAX_TRIANGLES and                     not stats["vehicle_lod"].get("halo_lods"):
                VEHICLE_UNLOCK.add(t.index)   # the decimator overshoots a model whose seam edges are locked: once more with them free
                blob, stats, data = convert(m, t, "--lod-only-low" in argv)
        except Exception as e:  # noqa: BLE001
            print(f"  FAILED {t}: {e!r}")
            infos.append({"tag": t.index, "name": t.path, "error": repr(e)})
            continue
        arena_ov = i3.model_overrides(m, t, names, name, arena=True) if "--no-import" not in argv and t.index in PROP_MODELS else {}   # the hand cut of this prop's arena tier
        if "--no-arena-far" not in argv and not tiers and t.index in PROP_MODELS and (arena_organic(t.path) or arena_ov) and "error" not in stats and "--lod-only-low" not in argv:
            ARENA_BLOB = True
            saved_override = dict(OVERRIDE)
            saved_far = dict(FAR_OVERRIDE)
            OVERRIDE.clear()
            FAR_OVERRIDE.clear()   # the vehicles' far hand cuts never reach a prop's arena blob
            OVERRIDE.update(arena_ov)   # only the arena cut: models.pak's own overrides do not carry over
            try:
                a_blob, a_stats, a_data = convert(m, t)
            finally:
                ARENA_BLOB = False
                OVERRIDE.clear()
                OVERRIDE.update(saved_override)
                FAR_OVERRIDE.clear()
                FAR_OVERRIDE.update(saved_far)
            if "arena_far" in a_stats:
                arena_rows.append((t.index, a_blob, zlib.crc32(blob)))
                if "--obj" in argv:   # the arena cut next to the whole mesh, for a look in Blender
                    (out / "obj").mkdir(exist_ok=True)
                    write_obj(out / "obj" / f"{t.index:04d}_{t.path.replace(chr(92), '_')[-40:]}_arena.obj", a_data)
                stats["arena_far"] = dict(arena_far_report(data, a_data), blob_bytes=len(a_blob), models_pak_bytes=len(blob))
        sxfar_name = sxc.wanted(t.path) if ("--no-sxfar" not in argv and "--no-import" not in argv and "error" not in stats and "--lod-only-low" not in argv) else None
        if sxfar_name:   # #265 SUPER XFAR: the retail character far out, one hand made body skinned to its own bones (sxfar_chars.py): a models_x.pak row, models.pak untouched
            sx_blob, sx_stats = sxc.build(sys.modules[__name__], t, blob, sxfar_name)
            xfar_rows.append((t.index, sx_blob, zlib.crc32(blob)))
            stats["sxfar"] = sx_stats
        xfar_ov = i3.model_overrides(m, t, names, name, xfar=True) if "--no-import" not in argv and t.index in PROP_MODELS else {}   # her hand-made low-poly rock
        pc_kind = xfar_mp_pc_kind(t.path)
        near_t = stats.get("prop_lod", {}).get("near_tris", 0)
        if ("--no-xfar" not in argv and not tiers and t.index in PROP_MODELS and "error" not in stats and "--lod-only-low" not in argv
                and (((arena_organic(t.path) or xfar_mp_tree(t.path) or pc_kind is not None) and near_t > XFAR_MESH_MIN_TRIS) or xfar_ov)):
            XFAR_BLOB = True
            saved_override = dict(OVERRIDE)
            saved_far = dict(FAR_OVERRIDE)
            OVERRIDE.clear()
            FAR_OVERRIDE.clear()
            OVERRIDE.update(xfar_ov)   # only the XFAR cut: models.pak's own overrides do not carry over
            try:
                x_blob, x_stats, x_data = convert(m, t)
            except XfarSkip as skip:
                print(f"  XFAR: no row, {skip}")
                x_blob, x_stats, x_data = None, {}, None
                stats["xfar_skipped"] = str(skip)
                if pc_kind == "prop" and near_t <= 250:
                    xfar_rows.append((t.index, b"", zlib.crc32(blob)))
                    stats["xfar_self"] = True
            finally:
                XFAR_BLOB = False
                OVERRIDE.clear()
                OVERRIDE.update(saved_override)
                FAR_OVERRIDE.clear()
                FAR_OVERRIDE.update(saved_far)
            if "arena_far" in x_stats:
                xfar_rows.append((t.index, x_blob, zlib.crc32(blob)))
                if "--obj" in argv:
                    (out / "obj").mkdir(exist_ok=True)
                    write_obj(out / "obj" / f"{t.index:04d}_{t.path.replace(chr(92), '_')[-40:]}_xfar.obj", x_data)
                stats["xfar"] = dict(arena_far_report(data, x_data), blob_bytes=len(x_blob), models_pak_bytes=len(blob), hand_cut=bool(xfar_ov))
        elif ("--no-xfar" not in argv and not tiers and t.index in PROP_MODELS and "error" not in stats and "--lod-only-low" not in argv and (xfar_mp_tree(t.path) or pc_kind is not None)):
            xfar_rows.append((t.index, b"", zlib.crc32(blob)))   # MULTIPLAYER, a tree / plant / PC scenery of XFAR_MESH_MIN_TRIS triangles or fewer: a size 0 row = level.c xfar_self, its own mesh reaches XFAR_WU (no card, no cut)
            stats["xfar_self"] = True
        if "--no-arena-far" not in argv and t.path in OUTPOST_SLOT_LODS and t.path in CHARACTER_SLOT_LODS and "error" not in stats and "--lod-only-low" not in argv:
            kept_slots = CHARACTER_SLOT_LODS[t.path]
            CHARACTER_SLOT_LODS[t.path] = OUTPOST_SLOT_LODS[t.path]
            try:
                o_blob, o_stats, _ = convert(m, t)
            finally:
                CHARACTER_SLOT_LODS[t.path] = kept_slots
            arena_rows.append((t.index, o_blob, zlib.crc32(blob)))
            stats["outpost_slot_lods"] = dict(o_stats.get("slot_lods", {}), blob_bytes=len(o_blob))
        if t.path.startswith(("characters\\", "cinematics\\")):   # the shadow proxy, retargeted by node name onto this skeleton and gated against the clustered far mesh (docs/PERF_NOTES.md)
            try:
                nodes_t = t.node["nodes"]
                proxy_row, proxy_report = sproxy.build_row(t.path, [n["name"] for n in nodes_t], [n["parent node index"] for n in nodes_t], blob)
            except Exception as e:  # noqa: BLE001  (a proxy that cannot be made leaves the model on its far mesh; the build goes on)
                proxy_row, proxy_report = None, {"error": repr(e)}
            stats["shadow_proxy"] = proxy_report
            if proxy_row:
                proxy_rows.append((t.index, proxy_row))
        if "--obj" in argv:
            (out / "obj").mkdir(exist_ok=True)
            write_obj(out / "obj" / f"{t.index:04d}_{t.path.replace(chr(92), '_')[-40:]}.obj", data)
        while len(blobs) % 32:
            blobs.append(0)
        rows.append((t.index, len(blobs), len(blob)))
        blobs += blob
        import_rows = {k: i3.REPORTS[(name, t.index, k)] for k in ("model", "far", "arena", "xfar") if (name, t.index, k) in i3.REPORTS}
        if import_rows:   # import/3d: part -> shader (bitmap) -> triangles / UV range of every imported mesh of this model (import_3d.check_part)
            stats["import_3d"] = import_rows
        infos.append(stats)
    hdr = (8 + 12 * len(rows) + 31) & ~31
    pak = bytearray(b"DCMP" + struct.pack("<I", len(rows)))
    for idx, off, size in rows:
        pak += struct.pack("<III", idx, hdr + off, size)
    pak += b"\0" * (hdr - len(pak)) + blobs
    if only is not None:
        if len(rows) != len(only):
            raise ValueError("selected model conversion failed; archive unchanged")
        replacements = {tag: bytes(blobs[off:off + size]) for tag, off, size in rows}
        pak = replace_model_blobs((out / "models.pak").read_bytes(), replacements)
        previous = json.loads((out / "models.json").read_text())
        fresh = {i["tag"]: i for i in infos}
        infos = [fresh.get(row["tag"], row) for row in previous]
    REFLECT.write_catalog([t.path for t in tags if t.index in {r[0] for r in rows}])
    for tier, fname in CHARACTER_TIER_PAKS.items():   # always written (empty without tiered characters): a stale side pak never outlives a build
        tier_rows = side[tier]
        if only is not None and (out / fname).exists():
            tier_rows = [r for r in read_tier_pak((out / fname).read_bytes()) if r[0] not in only] + tier_rows
        (out / fname).write_bytes(write_tier_pak(tier_rows))
    if only is not None and (out / ARENA_PAK).exists():
        arena_rows = [r for r in read_tier_pak((out / ARENA_PAK).read_bytes()) if r[0] not in only] + arena_rows
    (out / ARENA_PAK).write_bytes(write_tier_pak(arena_rows))   # always written (empty without organic props): a stale pak never outlives a build
    print(f"arena far tier: {len(arena_rows)} props, {sum(len(r[1]) for r in arena_rows)} bytes ({ARENA_PAK})")
    if only is not None and (out / XFAR_PAK).exists():
        xfar_rows = [r for r in read_tier_pak((out / XFAR_PAK).read_bytes()) if r[0] not in only] + xfar_rows
    (out / XFAR_PAK).write_bytes(write_tier_pak(xfar_rows))   # always written (empty without XFAR props): a stale pak never outlives a build
    print(f"far-far tier: {len(xfar_rows)} rows (props, SUPER XFAR characters), {sum(len(r[1]) for r in xfar_rows)} bytes ({XFAR_PAK})")
    proxy_pak = out / sproxy.PAK_NAME   # always written (empty without proxies): a stale pak never outlives a build
    if only is not None and proxy_pak.exists():
        proxy_rows = [r for r in sproxy.read_pak(proxy_pak.read_bytes()) if r[0] not in only] + proxy_rows
    proxy_pak.write_bytes(sproxy.write_pak(proxy_rows))
    print(f"shadow proxies: {len(proxy_rows)} characters ({sproxy.PAK_NAME})")
    (out / "models.pak").write_bytes(pak)
    (out / "models.json").write_text(json.dumps(infos, indent=1))
    ok = [i for i in infos if "error" not in i]
    label = f"{len(ok)} packed models (rebuilt {len(tags)})" if only is not None else f"{len(ok)}/{len(tags)} models"
    print(f"{label}, {sum(i['vertices'] for i in ok)} verts, {sum(i['triangles'] for i in ok)} tris, pak {len(pak) / 1048576:.2f} MB")
    print(f"no-area triangles dropped (RT audit): {NO_AREA_DROPPED[0]}")
    for i in sorted(ok, key=lambda i: -i["triangles"])[:8]:
        print(f"  {i['name']:50} tris {i['triangles']:6} nodes {i['nodes']}")
    detail_census(ok)
    vehicle_census(ok)
    prop_census(ok)


if __name__ == "__main__":
    main(sys.argv[1:])
