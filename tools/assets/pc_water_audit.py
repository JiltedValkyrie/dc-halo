#!/usr/bin/env python3
"""Audit Halo CE Retail PC water, waterfall, stream, fog-plane, shield, and ice shaders.

Extracts exact tag metadata across all 6 PC-exclusive multiplayer maps
(dangercanyon, deathisland, gephyrophobia, icefields, infinity, timberland)
and checks current export coverage in convert_bsp.py, texanim.py,
env_reflect.py, and export_water.py.

Usage:
  python tools/assets/pc_water_audit.py [--pc-dir DIR] [--out PATH]
"""
from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path

import numpy as np

ASSETS_DIR = Path(__file__).resolve().parent
ROOT = ASSETS_DIR.parents[1]
if str(ASSETS_DIR) not in sys.path:
    sys.path.insert(0, str(ASSETS_DIR))

import convert_bitmaps as cbm  # noqa: E402
import convert_bsp as cb  # noqa: E402
import convert_models as cm  # noqa: E402
import env_reflect as er  # noqa: E402
import export_planar_fog as epf  # noqa: E402
import export_water as ew  # noqa: E402
import pc_map  # noqa: E402
import texanim as ta  # noqa: E402
from halotags import Dep  # noqa: E402

DEFAULT_OUT = ROOT / "assets_build" / "pc_specs" / "water_audit.json"

TARGET_SHADERS = {
    "deathisland": (
        "levels\\b30\\shaders\\water",
        "levels\\test\\deathisland\\shaders\\distant water",
        "levels\\b30\\shaders\\waves",
        "levels\\b30\\shaders\\underwater",
        "sky\\clear afternoon\\shaders\\sky clear blue",
        "sky\\clear afternoon\\shaders\\water simple",
        "scenery\\teleporter_shield\\shaders\\teleporter_shield",
        "scenery\\teleporter_base\\shaders\\teleporter_cone",
    ),
    "gephyrophobia": (
        "sky\\dusk\\shaders\\water dusk",
        "levels\\test\\gephyrophobia\\shaders\\geph_cliff_wall_underfog",
        "levels\\test\\gephyrophobia\\shaders\\geph_ground_snow",
        "levels\\test\\gephyrophobia\\shaders\\geph_energy_rope",
        "scenery\\teleporter_shield\\shaders\\teleporter_shield",
    ),
    "timberland": (
        "levels\\test\\timberland\\shaders\\timberland_waterfall",
        "levels\\test\\timberland\\shaders\\timberland_stream",
        "levels\\test\\timberland\\shaders\\timberland_stream_bed",
    ),
    "dangercanyon": (
        "sky\\clear afternoon\\shaders\\sky clear blue",
        "sky\\clear afternoon\\shaders\\water simple",
        "scenery\\teleporter_shield\\shaders\\teleporter_shield",
        "scenery\\c_field_generator\\shaders\\generator shield",
        "scenery\\teleporter_base\\shaders\\teleporter_cone",
    ),
    "icefields": (
        "levels\\test\\icefields\\shaders\\icefields_ground_ice",
        "levels\\test\\icefields\\shaders\\icefields_ground_ice_patches",
        "levels\\test\\icefields\\shaders\\icefields_ice_caves",
        "levels\\test\\icefields\\shaders\\icefields_ground",
        "scenery\\teleporter_shield\\shaders\\teleporter_shield",
        "scenery\\teleporter_base\\shaders\\teleporter_cone",
    ),
    "infinity": (
        "sky\\clear afternoon\\shaders\\sky clear blue",
        "scenery\\teleporter_shield\\shaders\\teleporter_shield",
    ),
}


def _r(val, ndigits=6):
    return round(float(val), ndigits)


def _rvec(seq, ndigits=6):
    return [_r(x, ndigits) for x in seq]


def _get(node, key, default=None):
    return node[key] if key in node.f else default


def _sun_unit_xyz(yaw_rad, pitch_rad):
    cy = math.cos(yaw_rad)
    sy = math.sin(yaw_rad)
    cp = math.cos(pitch_rad)
    sp = math.sin(pitch_rad)
    return [_r(cp * cy, 8), _r(cp * sy, 8), _r(sp, 8)]


def _cube_summary(m, dep):
    if not dep or not dep.tag:
        return None
    bds = dep.tag.node["bitmap data"]
    if not bds:
        return {"path": dep.path, "tag_index": dep.tag.index}
    bd = bds[0]
    info = {
        "path": dep.path,
        "tag_index": dep.tag.index,
        "type": str(bd["type"]),
        "format": str(bd["format"]),
        "width": int(bd["width"]),
        "height": int(bd["height"]),
        "mipmap_count": int(bd["mipmap count"]),
        "pixel_data_size": int(bd["pixel data size"]),
        "flags": int(bd["flags"]),
    }
    try:
        faces = er.read_cube(m, bd)
        info["mean_rgb"] = _rvec(faces.reshape(-1, 3).mean(0), 4)
        mean_seam, max_seam = er.seam_error(faces)
        info["seam_error"] = {"mean": _r(mean_seam, 4), "max": _r(max_seam, 4)}
    except Exception as exc:  # noqa: BLE001
        info["decode_error"] = str(exc)
    return info


def _bitmap_summary(m, dep):
    if not dep or not dep.tag:
        return None
    bds = dep.tag.node["bitmap data"]
    if not bds:
        return {"path": dep.path, "tag_index": dep.tag.index}
    bd = bds[0]
    info = {
        "path": dep.path,
        "tag_index": dep.tag.index,
        "format": str(bd["format"]),
        "width": int(bd["width"]),
        "height": int(bd["height"]),
        "mipmap_count": int(bd["mipmap count"]),
    }
    img = cbm.decode(m, bd)
    if img is not None:
        arr = np.asarray(img.convert("RGBA"), np.float32) / 255.0
        info["mean_rgb"] = _rvec(arr[..., :3].mean((0, 1)), 4)
        info["alpha_min"] = _r(arr[..., 3].min(), 4)
        info["alpha_mean"] = _r(arr[..., 3].mean(), 4)
        info["alpha_max"] = _r(arr[..., 3].max(), 4)
    return info


def _sample_sky_dome_bands(m, sky_model_node):
    """Measure zenith, mid, and low-sky RGB bands from the polar sky dome texture."""
    bands = {}
    for geom in sky_model_node["geometries"]:
        for part in geom["parts"]:
            shi = int(part["shader index"])
            if not (0 <= shi < len(sky_model_node["shaders"])):
                continue
            sdep = sky_model_node["shaders"][shi]["shader"]
            if not sdep or not sdep.tag or sdep.cls not in ("scex", "schi"):
                continue
            if "sky " not in sdep.path.lower() and not sdep.path.lower().endswith("_sky_dusk"):
                continue
            sn = sdep.tag.node
            maps = list(sn["maps 4 stage"] or sn["maps 2 stage"]) if sdep.cls == "scex" else list(sn["maps"])
            if not maps or not maps[-1]["map"] or not maps[-1]["map"].tag:
                continue
            btag = maps[-1]["map"].tag
            bds = btag.node["bitmap data"]
            if not bds:
                continue
            img = cbm.decode(m, bds[0])
            if img is None:
                continue
            im = np.asarray(img.convert("RGB"), np.float32) / 255.0
            h, w = im.shape[:2]
            yy, xx = np.mgrid[0:h, 0:w]
            rad = np.hypot((xx + 0.5) / w - 0.5, (yy + 0.5) / h - 0.5) * 2.0
            zen = im[rad < 0.2].mean(0)
            mid = im[(rad >= 0.2) & (rad < 0.6)].mean(0)
            low = im[(rad >= 0.6) & (rad < 0.95)].mean(0)
            bands = {
                "shader": sdep.path,
                "bitmap": btag.path,
                "size": [int(w), int(h)],
                "zenith_rgb": _rvec(zen, 4),
                "mid_rgb": _rvec(mid, 4),
                "low_sky_rgb": _rvec(low, 4),
            }
            return bands
    return bands


def _extract_sky(m, sky_index, dep):
    sn = dep.tag.node
    lights = []
    for li, lt in enumerate(sn["lights"]):
        yaw, pitch = float(lt["direction"][0]), float(lt["direction"][1])
        col = [float(x) for x in lt["color"]]
        pwr = float(lt["power"])
        lights.append({
            "index": li,
            "yaw_rad": _r(yaw, 6),
            "pitch_rad": _r(pitch, 6),
            "yaw_deg": _r(math.degrees(yaw), 3),
            "pitch_deg": _r(math.degrees(pitch), 3),
            "direction_xyz": _sun_unit_xyz(yaw, pitch),
            "color_rgb": _rvec(col, 4),
            "power": _r(pwr, 4),
            "scaled_rgb": _rvec([min(1.0, c * pwr) for c in col], 4),
            "lens_flare": lt["lens flare"].path if lt["lens flare"] else None,
        })
    entry = {
        "sky_index": sky_index,
        "path": dep.path,
        "tag_index": dep.tag.index,
        "model": sn["model"].path if sn["model"] else None,
        "outdoor_fog": {
            "color_rgb": _rvec(sn["outdoor fog color"], 4),
            "max_density": _r(sn["outdoor fog maximum density"], 4),
            "start_distance": _r(sn["outdoor fog start distance"], 4),
            "opaque_distance": _r(sn["outdoor fog opaque distance"], 4),
        },
        "indoor_fog": {
            "color_rgb": _rvec(sn["indoor fog color"], 4),
            "max_density": _r(sn["indoor fog maximum density"], 4),
            "start_distance": _r(sn["indoor fog start distance"], 4),
            "opaque_distance": _r(sn["indoor fog opaque distance"], 4),
        },
        "lights": lights,
        "water_parts": [],
        "dome_bands": {},
    }
    if sn["model"] and sn["model"].tag:
        mn = sn["model"].tag.node
        entry["dome_bands"] = _sample_sky_dome_bands(m, mn)
        for gi, geom in enumerate(mn["geometries"]):
            for pi, part in enumerate(geom["parts"]):
                shi = int(part["shader index"])
                if not (0 <= shi < len(mn["shaders"])):
                    continue
                sdep = mn["shaders"][shi]["shader"]
                if not sdep or ("water" not in sdep.path.lower() and sdep.cls != "swat"):
                    continue
                vbytes, _, _ = m.model_part_raw(part)
                nv = int(part["vertex count"])
                pos = np.frombuffer(vbytes, dtype=np.dtype([("p", "<f4", 3), ("rest", "V56")]), count=nv)["p"]
                r_xy = np.hypot(pos[:, 0], pos[:, 1])
                rings = []
                for rz in sorted({round(float(z), 2) for z in pos[:, 2]}):
                    sel = np.abs(pos[:, 2] - rz) < 0.05
                    rings.append({
                        "z": _r(pos[sel, 2].mean(), 4),
                        "vertex_count": int(sel.sum()),
                        "r_xy_min": _r(r_xy[sel].min(), 2),
                        "r_xy_max": _r(r_xy[sel].max(), 2),
                    })
                entry["water_parts"].append({
                    "geometry_index": gi,
                    "part_index": pi,
                    "shader_cls": sdep.cls,
                    "shader_path": sdep.path,
                    "vertex_count": nv,
                    "triangle_count": int(part["triangle count"]),
                    "bounds_min": _rvec(pos.min(0), 4),
                    "bounds_max": _rvec(pos.max(0), 4),
                    "mean_z": _r(pos[:, 2].mean(), 4),
                    "median_z": _r(np.median(pos[:, 2]), 4),
                    "rings": rings,
                })
    return entry


def _chicago_stage_record(m, mp):
    rec = {
        "bitmap": mp["map"].path if mp["map"] else None,
        "bitmap_tag_index": mp["map"].tag.index if mp["map"] and mp["map"].tag else None,
        "flags": int(_get(mp, "flags", 0)),
        "alpha_replicate": bool(int(_get(mp, "flags", 0)) & cb.CHICAGO_MAP_ALPHA_REPLICATE),
        "color_function": str(_get(mp, "color function", "")),
        "alpha_function": str(_get(mp, "alpha function", "")),
        "map_scale": [_r(_get(mp, "map u scale", 1.0), 4), _r(_get(mp, "map v scale", 1.0), 4)],
        "map_offset": [_r(_get(mp, "map u offset", 0.0), 4), _r(_get(mp, "map v offset", 0.0), 4)],
        "map_rotation": _r(_get(mp, "map rotation", 0.0), 4),
        "animations": {},
    }
    for axis, pfx in (("u", "u animation"), ("v", "v animation"), ("r", "rotation animation")):
        fn = str(_get(mp, f"{pfx} function", "one"))
        src = str(_get(mp, f"{pfx} source", "none"))
        period = float(_get(mp, f"{pfx} period", 1.0) or 0.0)
        phase = float(_get(mp, f"{pfx} phase", 0.0) or 0.0)
        scale = float(_get(mp, f"{pfx} scale", 1.0) or 0.0)
        speed = (scale / period) if fn == "slide" and period != 0.0 else 0.0
        rec["animations"][axis] = {
            "function": fn,
            "source": src,
            "period": _r(period, 4),
            "phase": _r(phase, 4),
            "scale": _r(scale, 4),
            "repeats_per_sec": _r(speed, 6),
        }
    return rec


def _extract_shader(m, tag, bsp_geom_info=None):
    n = tag.node
    dep = Dep(tag.cls, tag.path, tag.id, tag)
    bm, kind = cb.base_map(dep)
    ta_rec, ta_note = ta.shader_record(dep, 0, model=False)
    surf = cb.surf_scroll(dep)
    flow = cb.river_flow(dep)
    wenv = cb.world_env(dep, kind, 0)

    out = {
        "class": tag.cls,
        "tag_index": tag.index,
        "path": tag.path,
        "pipeline_status": {
            "convert_bsp_base_map": [bm, kind],
            "convert_bsp_colour_stage_index": cb.colour_stage_index(dep),
            "convert_bsp_sky_dome_opaque": bool(cb.sky_dome_opaque(dep)),
            "convert_bsp_surf_scroll": bool(surf),
            "convert_bsp_river_flow": bool(flow),
            "convert_bsp_flow_base": bool(cb.flow_base(dep)),
            "convert_bsp_world_env_flags": int(wenv[9]),
            "convert_bsp_water_rows": bool(cb.water_rows_of(dep) is not None),
            "convert_models_sky_water": bool(cm.sky_water(type("_T", (), {"path": "sky\\test", "m": m})(), dep)),
            "env_reflect_world_env_source": bool(er.world_env_source(dep)),
            "texanim_drawn_map": list(ta.drawn_map(dep)) if ta.drawn_map(dep) is not None else None,
            "texanim_exports_record": bool(ta_rec is not None and (ta_rec["flags"] & ta.UV)),
            "texanim_note": ta_note,
        },
    }
    if bsp_geom_info is not None:
        out["bsp_geometry"] = bsp_geom_info

    if tag.cls == "swat":
        out["water"] = {
            "flags": int(_get(n, "water flags", 0)),
            "base_map": _bitmap_summary(m, n["base map"]),
            "reflection_map": _cube_summary(m, n["reflection map"]),
            "ripple_maps": n["ripple maps"].path if n["ripple maps"] else None,
            "view_perpendicular_tint": _rvec(n["view perpendicular tint color"], 4),
            "view_perpendicular_brightness": _r(n["view perpendicular brightness"], 4),
            "view_parallel_tint": _rvec(n["view parallel tint color"], 4),
            "view_parallel_brightness": _r(n["view parallel brightness"], 4),
            "ripple_animation_angle_rad": _r(n["ripple animation angle"], 6),
            "ripple_animation_velocity": _r(n["ripple animation velocity"], 4),
            "ripple_scale": _r(n["ripple scale"], 4),
            "ripple_mipmap_levels": int(n["ripple mipmap levels"]),
            "ripple_mipmap_fade_factor": _r(n["ripple mipmap fade factor"], 4),
            "ripples": [
                {
                    "contribution_factor": _r(r["contribution factor"], 4),
                    "animation_angle_rad": _r(r["animation angle"], 6),
                    "animation_velocity": _r(r["animation velocity"], 4),
                    "map_offset": _rvec(r["map offset"], 4),
                    "map_repeats": int(r["map repeats"]),
                }
                for r in n["ripples"]
            ],
        }
    elif tag.cls == "scex":
        out["chicago_extended"] = {
            "flags": int(_get(n, "shader transparent chicago extended flags", 0)),
            "two_sided": bool(int(_get(n, "shader transparent chicago extended flags", 0)) & 4),
            "first_map_type": str(n["first map type"]),
            "framebuffer_blend_function": str(n["framebuffer blend function"]),
            "framebuffer_fade_mode": str(n["framebuffer fade mode"]),
            "framebuffer_fade_source": str(n["framebuffer fade source"]),
            "maps_4_stage": [_chicago_stage_record(m, mp) for mp in n["maps 4 stage"]],
            "maps_2_stage": [_chicago_stage_record(m, mp) for mp in n["maps 2 stage"]],
        }
    elif tag.cls == "schi":
        out["chicago"] = {
            "flags": int(_get(n, "shader transparent chicago flags", 0)),
            "two_sided": bool(int(_get(n, "shader transparent chicago flags", 0)) & 4),
            "first_map_type": str(n["first map type"]),
            "framebuffer_blend_function": str(n["framebuffer blend function"]),
            "framebuffer_fade_mode": str(n["framebuffer fade mode"]),
            "framebuffer_fade_source": str(n["framebuffer fade source"]),
            "maps": [_chicago_stage_record(m, mp) for mp in n["maps"]],
        }
    elif tag.cls == "senv":
        out["environment"] = {
            "type": str(n["shader environment type"]),
            "flags": int(n["shader environment flags"]),
            "diffuse_flags": int(n["diffuse flags"]),
            "base_map": n["base map"].path if n["base map"] else None,
            "primary_detail_map": n["primary detail map"].path if n["primary detail map"] else None,
            "primary_detail_scale": _r(n["primary detail map scale"], 4),
            "detail_map_function": str(n["detail map function"]),
            "secondary_detail_map": n["secondary detail map"].path if n["secondary detail map"] else None,
            "secondary_detail_scale": _r(n["secondary detail map scale"], 4),
            "micro_detail_map": n["micro detail map"].path if n["micro detail map"] else None,
            "micro_detail_scale": _r(n["micro detail map scale"], 4),
            "micro_detail_function": str(n["micro detail map function"]),
            "bump_map": n["bump map"].path if n["bump map"] else None,
            "bump_map_scale": _r(n["bump map scale"], 4),
            "u_animation": {
                "function": str(n["u animation function"]),
                "period": _r(n["u animation period"], 4),
                "scale": _r(n["u animation scale"], 4),
            },
            "v_animation": {
                "function": str(n["v animation function"]),
                "period": _r(n["v animation period"], 4),
                "scale": _r(n["v animation scale"], 4),
            },
            "specular": {
                "flags": int(n["specular flags"]),
                "brightness": _r(n["brightness"], 4),
                "perpendicular_color": _rvec(n["perpendicular color"], 4),
                "parallel_color": _rvec(n["parallel color"], 4),
            },
            "reflection": {
                "flags": int(n["reflection flags"]),
                "type": str(n["reflection type"]),
                "perpendicular_brightness": _r(n["perpendicular brightness"], 4),
                "parallel_brightness": _r(n["parallel brightness"], 4),
                "cube_map": _cube_summary(m, n["reflection cube map"]),
            },
        }
    return out


def _bsp_material_stats(m, bsp_node):
    """Aggregate triangle/vertex counts, world AABBs, and UV ranges per shader path."""
    by_path = {}
    for lm in bsp_node["lightmaps"]:
        for mat in lm["materials"]:
            sdep = mat["shader"]
            if not sdep:
                continue
            key = sdep.path.lower()
            cnt = int(mat["rendered vertices count"])
            tris = int(mat["surface count"])
            raw_u = mat["uncompressed vertices"].bytes()
            rec = by_path.setdefault(key, {
                "triangles": 0,
                "vertices": 0,
                "material_slots": 0,
                "lo": None,
                "hi": None,
                "uv_min": None,
                "uv_max": None,
            })
            rec["triangles"] += tris
            rec["vertices"] += cnt
            rec["material_slots"] += 1
            if cnt and len(raw_u) >= cnt * 56:
                dt = np.dtype([("p", "<f4", 3), ("n", "<f4", 3), ("b", "<f4", 3), ("t", "<f4", 3), ("uv", "<f4", 2)])
                rv = np.frombuffer(raw_u, dtype=dt, count=cnt)
                lo, hi = rv["p"].min(0), rv["p"].max(0)
                ulo, uhi = rv["uv"].min(0), rv["uv"].max(0)
                rec["lo"] = lo if rec["lo"] is None else np.minimum(rec["lo"], lo)
                rec["hi"] = hi if rec["hi"] is None else np.maximum(rec["hi"], hi)
                rec["uv_min"] = ulo if rec["uv_min"] is None else np.minimum(rec["uv_min"], ulo)
                rec["uv_max"] = uhi if rec["uv_max"] is None else np.maximum(rec["uv_max"], uhi)
    out = {}
    for k, r in by_path.items():
        out[k] = {
            "triangles": r["triangles"],
            "vertices": r["vertices"],
            "material_slots": r["material_slots"],
            "bounds_min": _rvec(r["lo"], 4) if r["lo"] is not None else None,
            "bounds_max": _rvec(r["hi"], 4) if r["hi"] is not None else None,
            "uv_min": _rvec(r["uv_min"], 4) if r["uv_min"] is not None else None,
            "uv_max": _rvec(r["uv_max"], 4) if r["uv_max"] is not None else None,
        }
    return out


def _extract_bsp_fog(m, bsp_entry, bsp_node):
    palette = []
    for fi, fp in enumerate(bsp_node["fog palette"]):
        fdep = fp["fog"]
        if fdep and fdep.tag:
            fn = fdep.tag.node
            flags = int(fn["flags"])
            palette.append({
                "index": fi,
                "name": str(fp["name"]),
                "tag_path": fdep.path,
                "flags": flags,
                "is_water": bool(flags & ew.WATER_FLAG),
                "color_rgb": _rvec(fn["color"], 4),
                "max_density": _r(fn["maximum density"], 4),
                "opaque_distance": _r(fn["opaque distance"], 4),
                "opaque_depth": _r(_get(fn, "opaque depth", 0.0), 4),
                "distance_to_water_plane": _r(fn["distance to water plane"], 4),
            })
        else:
            palette.append({"index": fi, "name": str(fp["name"]), "tag_path": None})

    regions = [{"index": ri, "fog_palette_index": int(fr["fog"])} for ri, fr in enumerate(bsp_node["fog regions"])]

    planes = []
    for pi, pl in enumerate(bsp_node["fog planes"]):
        verts = [[float(c) for c in v["point"]] for v in pl["vertices"]]
        xs = [v[0] for v in verts]
        ys = [v[1] for v in verts]
        zs = [v[2] for v in verts]
        plane_abcd = [float(x) for x in pl["plane"]]
        mat_raw = pl["material type"]
        planes.append({
            "index": pi,
            "front_region": int(pl["front region"]),
            "material_type": str(mat_raw),
            "runtime_material": ew.plane_material(mat_raw),
            "plane_normal": _rvec(plane_abcd[:3], 6),
            "plane_d": _r(plane_abcd[3], 6),
            "vertex_count": len(verts),
            "x_bounds": [_r(min(xs), 4), _r(max(xs), 4)] if xs else None,
            "y_bounds": [_r(min(ys), 4), _r(max(ys), 4)] if ys else None,
            "z_bounds": [_r(min(zs), 4), _r(max(zs), 4)] if zs else None,
        })

    cluster_skies = {}
    cluster_fogs = {}
    for cl in bsp_node["clusters"]:
        sk = int(cl["sky"])
        fg = int(cl["fog"])
        cluster_skies[str(sk)] = cluster_skies.get(str(sk), 0) + 1
        cluster_fogs[str(fg)] = cluster_fogs.get(str(fg), 0) + 1

    dcw = ew.bsp_water(m, bsp_entry)
    return {
        "fog_palette": palette,
        "fog_regions": regions,
        "fog_planes": planes,
        "cluster_count": len(bsp_node["clusters"]),
        "cluster_sky_counts": cluster_skies,
        "cluster_fog_designator_counts": cluster_fogs,
        "export_water_dcw": dcw[2] if dcw is not None else None,
    }


def _extract_deathisland_shore(bsp_node, mat_stats):
    """Extract Death Island waterline and shore-zone bounds around sea_z = 1.666 wu."""
    beach_pts = []
    for lm in bsp_node["lightmaps"]:
        for mat in lm["materials"]:
            sdep = mat["shader"]
            if not sdep or sdep.path.lower() != "levels\\test\\deathisland\\shaders\\deathbeach":
                continue
            cnt = int(mat["rendered vertices count"])
            raw_u = mat["uncompressed vertices"].bytes()
            if cnt and len(raw_u) >= cnt * 56:
                dt = np.dtype([("p", "<f4", 3), ("n", "<f4", 3), ("b", "<f4", 3), ("t", "<f4", 3), ("uv", "<f4", 2)])
                pos = np.frombuffer(raw_u, dtype=dt, count=cnt)["p"]
                near = pos[(pos[:, 2] >= 1.0) & (pos[:, 2] <= 2.5)]
                if len(near):
                    beach_pts.append(near)
    near_arr = np.concatenate(beach_pts) if beach_pts else np.zeros((0, 3), np.float32)
    return {
        "sea_z": 1.66604,
        "waves_surf_bounds": {
            "min": mat_stats["levels\\b30\\shaders\\waves"]["bounds_min"],
            "max": mat_stats["levels\\b30\\shaders\\waves"]["bounds_max"],
            "triangles": mat_stats["levels\\b30\\shaders\\waves"]["triangles"],
        },
        "deathbeach_waterline_bounds_z_1_to_2_5": {
            "vertex_count": int(len(near_arr)),
            "min": _rvec(near_arr.min(0), 4) if len(near_arr) else None,
            "max": _rvec(near_arr.max(0), 4) if len(near_arr) else None,
        },
        "near_water_ring_bounds": {
            "min": mat_stats["levels\\b30\\shaders\\water"]["bounds_min"],
            "max": mat_stats["levels\\b30\\shaders\\water"]["bounds_max"],
        },
        "distant_water_bounds": {
            "min": mat_stats["levels\\test\\deathisland\\shaders\\distant water"]["bounds_min"],
            "max": mat_stats["levels\\test\\deathisland\\shaders\\distant water"]["bounds_max"],
        },
        "underwater_bed_bounds": {
            "min": mat_stats["levels\\b30\\shaders\\underwater"]["bounds_min"],
            "max": mat_stats["levels\\b30\\shaders\\underwater"]["bounds_max"],
        },
    }


def _extract_sound_scenery(m, scn, filter_keywords=None):
    palette = []
    for pi, pal in enumerate(scn["sound scenery palette"]):
        dep = pal["name"]
        if not dep or not dep.tag:
            palette.append({"index": pi, "path": None})
            continue
        sn = dep.tag.node
        entry = {"index": pi, "path": dep.path, "tag_index": dep.tag.index, "looping_sounds": []}
        if "attachments" in sn.f:
            for att in sn["attachments"]:
                tdep = att["type"]
                if not tdep or not tdep.tag or tdep.cls != "lsnd":
                    continue
                ln = tdep.tag.node
                tracks = []
                for tr in ln["tracks"]:
                    lp = _get(tr, "loop")
                    st = _get(tr, "start")
                    trec = {
                        "start": st.path if st else None,
                        "loop": lp.path if lp else None,
                        "gain": _r(_get(tr, "gain", 1.0), 4),
                    }
                    if lp and lp.tag:
                        sndn = lp.tag.node
                        trec["loop_sound"] = {
                            "tag_index": lp.tag.index,
                            "sample_rate": str(_get(sndn, "sample rate", "")),
                            "format": str(_get(sndn, "format", "")),
                            "channel_count": str(_get(sndn, "channel count", "")),
                            "minimum_distance": _r(_get(sndn, "minimum distance", 0.0), 4),
                            "maximum_distance": _r(_get(sndn, "maximum distance", 0.0), 4),
                            "random_gain_modifier": _r(_get(sndn, "random gain modifier", 0.0), 4),
                        }
                    tracks.append(trec)
                entry["looping_sounds"].append({
                    "lsnd_path": tdep.path,
                    "lsnd_tag_index": tdep.tag.index,
                    "flags": int(ln["flags"]),
                    "tracks": tracks,
                })
        palette.append(entry)

    placements = []
    for idx, ss in enumerate(scn["sound scenery"]):
        ti = int(ss["type"])
        pinfo = palette[ti] if 0 <= ti < len(palette) else None
        path = pinfo["path"] if pinfo else None
        if filter_keywords and not any(k in (path or "").lower() for k in filter_keywords):
            continue
        placements.append({
            "placement_index": idx,
            "palette_index": ti,
            "path": path,
            "position": _rvec(ss["position"], 4),
            "rotation": _rvec(ss["rotation"], 4),
        })
    return {"palette": palette, "placements": placements}


def _extract_water_scenery(scn):
    spal = [p["name"].path if p["name"] else None for p in scn["scenery palette"]]
    out = []
    for idx, sc in enumerate(scn["scenery"]):
        ti = int(sc["type"])
        path = spal[ti] if 0 <= ti < len(spal) else None
        if path and any(k in path.lower() for k in ("water", "spray", "mist", "fall", "teleporter")):
            out.append({
                "placement_index": idx,
                "path": path,
                "position": _rvec(sc["position"], 4),
                "rotation": _rvec(sc["rotation"], 4),
            })
    return out


def audit_map(name: str, maps_dir: Path) -> dict:
    m = pc_map.load_pc_map(name, maps_dir)
    try:
        scn = m.find("scnr")[0].node
        bsp_entry = scn["structure bsps"][0]
        bn = cb.bsp_node(m, bsp_entry)

        skies = []
        for si, sk in enumerate(scn["skies"]):
            dep = sk["sky"]
            if dep and dep.tag:
                skies.append(_extract_sky(m, si, dep))

        mat_stats = _bsp_material_stats(m, bn)
        by_path = {t.path.lower(): t for t in m.tags if t.cls in ("swat", "scex", "schi", "sotr", "senv", "sgla")}
        shaders = []
        for p in TARGET_SHADERS.get(name, ()):
            tag = by_path.get(p.lower())
            if tag is not None:
                shaders.append(_extract_shader(m, tag, mat_stats.get(p.lower())))

        bg_sounds = [b["background sound"].path if b["background sound"] else None for b in bn["background sound palette"]]
        result = {
            "map": name,
            "build": m.build,
            "bsp_path": bsp_entry["structure bsp"].path,
            "skies": skies,
            "bsp_fog": _extract_bsp_fog(m, bsp_entry, bn),
            "background_sounds": bg_sounds,
            "shaders": shaders,
        }
        if name == "deathisland":
            result["shore_zone"] = _extract_deathisland_shore(bn, mat_stats)
        if name == "timberland":
            result["water_sound_scenery"] = _extract_sound_scenery(m, scn, ("waterfall", "stream"))
            result["water_scenery"] = _extract_water_scenery(scn)
        elif name in ("dangercanyon", "icefields", "infinity"):
            result["teleporter_sound_scenery"] = _extract_sound_scenery(m, scn, ("teleporter",))
        return result
    finally:
        m.close()


def build_audit(maps_dir: Path) -> dict:
    maps = {}
    gaps = []
    for name in pc_map.PC_MP_MAPS:
        entry = audit_map(name, maps_dir)
        maps[name] = entry
        for sh in entry["shaders"]:
            ps = sh["pipeline_status"]
            path_l = sh["path"].lower()
            if sh["class"] == "scex" and path_l in (
                "levels\\test\\timberland\\shaders\\timberland_waterfall",
                "levels\\b30\\shaders\\waves",
            ):
                if not ps["convert_bsp_river_flow"] and not ps["convert_bsp_surf_scroll"] and not ps["texanim_exports_record"]:
                    gaps.append({
                        "map": name,
                        "shader": sh["path"],
                        "class": sh["class"],
                        "issue": "Static mask drawn (base_map picks map 0); scrolling stages 1 & 2 ignored by convert_bsp.py and texanim.py",
                    })
            if name == "icefields" and "ice" in path_l and sh["class"] == "senv":
                if not ps["env_reflect_world_env_source"]:
                    gaps.append({
                        "map": name,
                        "shader": sh["path"],
                        "class": sh["class"],
                        "issue": "r5g6b5 reflection cube (cube map forerunner interiors) skipped unless DCE_SENV_R565=1",
                    })
            if path_l in (
                "scenery\\teleporter_shield\\shaders\\teleporter_shield",
                "scenery\\teleporter_base\\shaders\\teleporter_cone",
            ) and ps["convert_bsp_colour_stage_index"] != 2:
                gaps.append({
                    "map": name,
                    "shader": sh["path"],
                    "class": sh["class"],
                    "issue": "Draws greyscale stage 0 dust instead of emerald-green stage 2 mask/dust",
                })
            if path_l == "sky\\clear afternoon\\shaders\\sky clear blue" and not ps["convert_bsp_sky_dome_opaque"]:
                gaps.append({
                    "map": name,
                    "shader": sh["path"],
                    "class": sh["class"],
                    "issue": "PC scex sky clear blue not marked opaque (alpha mean 0.21 bleeds grey fog)",
                })
            if name == "deathisland" and path_l == "sky\\clear afternoon\\shaders\\water simple":
                if not ps["convert_models_sky_water"]:
                    gaps.append({
                        "map": name,
                        "shader": sh["path"],
                        "class": sh["class"],
                        "issue": "PC scex sky water simple lacks SHADER_SKY_WATER (horizon barcode streak in ocean RTT)",
                    })
        if name == "gephyrophobia" and "gephyrophobia" not in epf.ENABLED_MAPS:
            gaps.append({
                "map": name,
                "shader": "levels\\test\\gephyrophobia\\gephyrophobia",
                "class": "fog ",
                "issue": "Chasm planar fog (z=-20.4493, icy-blue RGB 0.549/0.753/0.910) not in export_planar_fog.ENABLED_MAPS",
            })
    return {
        "schema_version": 2,
        "pc_maps": list(pc_map.PC_MP_MAPS),
        "pipeline_gaps": gaps,
        "maps": maps,
    }


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--pc-dir", type=Path, default=None, help="PC retail maps directory (default: HALO_PC_DIR)")
    ap.add_argument("--out", type=Path, default=DEFAULT_OUT, help="output JSON path")
    args = ap.parse_args(argv)

    maps_dir = pc_map.resolve_pc_maps_dir(args.pc_dir)
    if maps_dir is None:
        print("pc_water_audit: PC maps directory not found (set HALO_PC_DIR or pass --pc-dir)", file=sys.stderr)
        return 1

    audit = build_audit(maps_dir)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(audit, indent=2) + "\n", encoding="utf-8")

    print(f"pc_water_audit: wrote {args.out.relative_to(ROOT) if args.out.is_relative_to(ROOT) else args.out}")
    for name in pc_map.PC_MP_MAPS:
        me = audit["maps"][name]
        fplanes = me["bsp_fog"]["fog_planes"]
        fz = fplanes[0]["plane_d"] if fplanes else None
        print(f"  {name:14} skies={len(me['skies'])} shaders={len(me['shaders'])} fog_planes={len(fplanes)}"
              + (f" fog_z={fz:.4f}" if fz is not None else "")
              + (f" dcw={me['bsp_fog']['export_water_dcw'] is not None}" if fplanes else ""))
    print(f"  pipeline_gaps: {len(audit['pipeline_gaps'])}")
    for g in audit["pipeline_gaps"]:
        print(f"    - [{g['map']}] {g['shader']}: {g['issue']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
