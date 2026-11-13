#!/usr/bin/env python3
"""Export the DYNAMIC LIGHTS of a map's placed objects: bsp/<name>.dyl per BSP (src/dynlight.h) and lights.json.

  python tools/assets/export_dynamic_lights.py [--map a10] [--assets DIR]

What OpenCE does (docs/CAMPAIGN_PRESENTATION.md "Dynamic lights", the full trace in src/dynlight.h):
  objects.c attachments_new :3300-3340 makes a light for every ligh attachment of an object (light_new, object_lights.c:853-920); only a ligh with the
  dynamic flag (bit 0) lights anything (the others exist for their lens flare). The light sits at its attachment marker as the object was made
  (light_reconnect_to_map :1927; scenery and devices never reconnect), its colour and radius follow the attachment's primary scale function
  (object functions, objects.c:5456-5508, fed by the device function modes, devices.c:273-350), its change colour the object's change colours.

This tool walks every .pl row of the kinds the campaign loads that can hold such a light (scenery, machine, control, light fixture; placements.json
from convert_placements.py) and writes per BSP:
  objects  the owning placements (model tag + the .pl position: the runtime finds the placement by both), their object functions (64 B records,
           tools/assets/object_functions.py), the incoming sources (device modes, else a constant) and their change colours
  lights   per dynamic ligh attachment: the ligh fields (radius, radius modifiers, cone, colour bounds, interpolation flags, gel + yaw / pitch / roll
           functions), the function and change colour it follows, the marker name. A name the model does not have is NOT an error for a light:
           OpenCE's object_get_marker_by_name (objects.c:2096-2134) then gives node 0's matrix and light_reconnect_to_map uses it, so the row is
           written with no marker (node 0) and listed in lights.json "marker_missing" (d20: b30's hologram light on the small end door)
  gels     the ligh's primary cube map, 16 x 16 per face (box filtered from the base mip)
  lit shaders  every sotr / schi / scex tag of the map with the transparent-lit bit (shaders.c :298, :332): the runtime draws the others unlit
Weapons and equipment lights (muzzle flashes, flashlights: functions the weapon drives) and bipeds / vehicles (not .pl rows in the campaign) are not
exported; effect lights (effects.c:1770 light_new_unattached) and the vehicle headlights (export_vehicles.py) are listed as not done.
HYPOTHESIS: the object-level incoming values of a placed object at rest (body vitality 1, shield vitality 0, alive 1, regions 1, random constant a
hash of the placement, recent damage / stun 0)."""
import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import cutscene_profiles as cp  # noqa: E402
import object_functions as of  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
VERSION = 1
GEL_SIDE = 16
LIGHT_KINDS = ("scenery", "machine", "control", "light_fixture")
DEVICE_KINDS = ("machine", "control", "light_fixture")
DEVICE_IN = ["none", "power", "change in power", "position", "change in position", "locked", "delay"]
FN_OUT = {"none": -1, "a out": 0, "b out": 1, "c out": 2, "d out": 3, "a": 0, "b": 1, "c": 2, "d": 3}
CC_INDEX = {"none": -1, "a": 0, "b": 1, "c": 2, "d": 3}
# ObjectFunctionIn of an object at rest (HYPOTHESIS, see the docstring); 'random constant' is filled per placement
OBJECT_IN_AT_REST = {"none": 0.0, "body vitality": 1.0, "shield vitality": 0.0, "recent body damage": 0.0, "recent shield damage": 0.0,
                     "umbrella shield vitality": 0.0, "shield stun": 0.0, "recent umbrella shield vitality": 0.0, "umbrella shield stun": 0.0,
                     "alive": 1.0, "compass": 0.0}
TRANSPARENT_LIT = 4   # shader flags bit 2 (shaders.c :103 _shader_transparent_lit_bit)
DYNAMIC = 1           # ligh flags bit 0 (object_lights.c :195)
# Halo: DCE (#171, F-A30-BEAM-FLARE): a DYNAMIC ligh at this marker also exports its lens flare (the a30 beam emitter, 3 placements; no other baked map has one,
# census of every lights.json 2026-11-08). The flare row is a second, non-dynamic light row: the dynamic light keeps lighting exactly as before.
BEAM_FLARE_MARKER = "beam flare"

HEADER = struct.Struct("<4sI7HH8x")   # the last H: the lens flare count (0 in a file baked before flares)
FLARE = struct.Struct("<HBBB1x10f3fB5x")   # the byte at 58: beam flag (1 = the a30 beam emitter flare: rise-gated, half size; 0 = every other flare)
# lens tag enums (rasterizer_lights.c :135-139 corona rotation, :158-162 reflection scale function; the tag names of the same order)
LENS_ROTATION = ["none", "rotation a", "rotation b", "rotation-translation", "translation"]
NO_FLARE_BSPS = {"x10hangar", "a10_space"}
LENS_SCALE = ["none", "rotation", "rotation and strafing", "distance from center"]
SELF_ILLUM = struct.Struct("<IIfI3f3fb3xff12x")
SELF_ILLUM_DATA_INDEX = 0xA0   # convert_bitmaps.py SELF_ILLUM_DATA_INDEX: the derived grey RED mask of a senv self-illumination map
OBJECT = struct.Struct("<I3fBBH4B4fHB5x")
CC = struct.Struct("<6fbbB5x")
LIGHT = struct.Struct("<HbbII5f4f4fh3b3x3f32s12x")
assert HEADER.size == 32 and OBJECT.size == 48 and CC.size == 32 and LIGHT.size == 128 and FLARE.size == 64


class LightError(ValueError):
    pass


def object_in_constant(name, key):
    name = (name or "none").lower()
    if name == "random constant":
        return int.from_bytes(hashlib.sha1(key.encode()).digest()[:4], "little") / 2 ** 32
    if name.startswith("region"):
        return 1.0
    return OBJECT_IN_AT_REST.get(name, 0.0)


def incoming(obj, kind, key):
    """-> (modes[4], constants[4]): a device's non-none function mode wins (device_export_function_values), else the object's own value."""
    modes, consts = [0] * 4, [0.0] * 4
    for k, slot in enumerate(("a in", "b in", "c in", "d in")):
        consts[k] = object_in_constant(obj.get(slot), f"{key}:{slot}")
        if kind in DEVICE_KINDS:
            d = obj.get("device " + slot)
            if d and d != "none":
                modes[k] = DEVICE_IN.index(d) if d in DEVICE_IN else 0
    return modes, consts


def model_markers(mode_node):
    """Every marker name of a gbxmodel (model level + permutation markers), lower case."""
    names = {mk["name"].lower() for mk in (mode_node.get("markers") or [])}
    for region in mode_node.get("regions") or []:
        for perm in region["permutations"]:
            names.update(mk["name"].lower() for mk in perm["markers"])
    return names


def gel_faces(m, bitm_tag, side=GEL_SIDE):
    """A cube map bitmap -> uint8 (6, side, side, 3), the base mip box filtered (D3D face order, rows top down)."""
    import env_reflect as er
    bd = bitm_tag.node["bitmap data"][0]
    faces = er.read_cube(m, bd)
    n = faces.shape[1]
    if n % side == 0:
        k = n // side
        small = faces.reshape(6, side, k, side, k, 3).mean((2, 4))
    else:   # sample the cube at the small faces' texel centres
        u = (np.arange(side) + 0.5) / side * 2.0 - 1.0
        sc, tc = np.meshgrid(u, u)
        small = np.zeros((6, side, side, 3))
        one = np.ones_like(sc)
        dirs = [(one, -tc, -sc), (-one, -tc, sc), (sc, one, tc), (sc, -one, -tc), (sc, -tc, one), (-sc, -tc, -one)]
        for f, (x, y, z) in enumerate(dirs):
            small[f] = er.cube_sample(faces, np.stack([x.ravel(), y.ravel(), z.ravel()], 1)).reshape(side, side, 3)
    return np.clip(np.rint(small * 255.0), 0, 255).astype(np.uint8)


def light_row(att, ligh, obj_index, gel_index, marker):
    L = ligh.node
    lo, hi = L["radius modifer"]
    wave = lambda name: of.WAVES.index(name) if name in of.WAVES else 0  # noqa: E731
    return {"object": obj_index, "function": FN_OUT.get(att["primary scale"], -1), "change_color": CC_INDEX.get(att["change color"], -1),
            "flags": int(L["flags"]), "interp": int(L["interpolation flags"]), "radius": float(L["radius"]), "rmod": (float(lo), float(hi)),
            "cos_falloff": float(L["cos falloff angle"]), "cos_cutoff": float(L["cos cutoff angle"]),
            "col_lo": tuple(float(c) for c in L["color lower bound"]), "col_hi": tuple(float(c) for c in L["color upper bound"]),
            "gel": gel_index, "gel_fn": (wave(L["yaw function"]), wave(L["pitch function"]), wave(L["roll function"])),
            "gel_period": (float(L["yaw period"]), float(L["pitch period"]), float(L["roll period"])), "marker": marker,
            "tag": ligh.path}


def lens_flare_def(att, ligh):
    """The lens flare of a non dynamic ligh -> a flare record dict (light index filled by the caller), or None. Only reflection 0 (the corona) is kept: the port draws
    one round glow a flare (level.c draw_lens_flares), so a flare tag's other reflections (the sun's ghosts) are not exported. OpenCE rasterizer_lights.c :923-1190."""
    ref = ligh.node.get("lens flare")
    if not ref or not getattr(ref, "tag", None):
        return None
    ln = ref.tag.node
    refl = list(ln["reflections"])
    if not refl:
        return None
    r0 = refl[0]
    tint = tuple(float(c) for c in r0["tint color"])   # argb
    scale_name = r0["brightness scaled by"]
    rot_name = ln["rotation function"]
    return {"scale_fn": LENS_SCALE.index(scale_name) if scale_name in LENS_SCALE else 0, "rot_fn": LENS_ROTATION.index(rot_name) if rot_name in LENS_ROTATION else 0,
            "refl_flags": int(r0["flags"]) & 255, "near": float(ln["near fade distance"]), "far": float(ln["far fade distance"]),
            "radius": (float(r0["radius"][0]), float(r0["radius"][1])), "bright": (float(r0["brightness"][0]), float(r0["brightness"][1])),
            "rot_scale": float(ln["rotation function scale"]), "rot_offset": float(r0["rotation offset"]),
            "cos_falloff": float(ln["cos falloff angle"]), "cos_cutoff": float(ln["cos cutoff angle"]),
            "tint": (tint[1], tint[2], tint[3]) if tint[0] != 0.0 or tint[1:] != (0.0, 0.0, 0.0) else (0.0, 0.0, 0.0), "lens": ref.path}


def pack_dyl(objects, functions, ccs, lights, gels, lit_shaders, self_illum=(), flares=()):
    """Pure packer (the tests build files with it). objects: dicts model_tag, pos, kind, fn_first, fn_count, in_mode, in_const, cc_first, cc_count;
    functions: 64 B records; ccs: dicts lower, upper, scaled_by, darken_by, flags; lights: light_row dicts; gels: uint8 (6, 16, 16, 3) arrays."""
    out = [HEADER.pack(b"DCDL", VERSION, len(objects), len(lights), len(functions), len(gels), len(lit_shaders), len(ccs), len(self_illum), len(flares))]
    for o in objects:
        out.append(OBJECT.pack(o["model_tag"], *o["pos"], o["kind"], o["fn_count"], o["fn_first"], *o["in_mode"], *o["in_const"], o["cc_first"],
                               o["cc_count"]))
    out.extend(functions)
    for c in ccs:
        out.append(CC.pack(*c["lower"], *c["upper"], c["scaled_by"], c["darken_by"], c["flags"]))
    for L in lights:
        marker = L["marker"].encode("latin-1")[:31]
        out.append(LIGHT.pack(L["object"], L["function"], L["change_color"], L["flags"], L["interp"], L["radius"], *L["rmod"], L["cos_falloff"],
                              L["cos_cutoff"], *L["col_lo"], *L["col_hi"], L["gel"], *L["gel_fn"], *L["gel_period"], marker))
    for g in gels:
        g = np.asarray(g, np.uint8)
        if g.shape != (6, GEL_SIDE, GEL_SIDE, 3):
            raise LightError(f"gel shape {g.shape}")
        out.append(g.tobytes())
    out.append(b"".join(struct.pack("<I", t) for t in lit_shaders))
    for r in self_illum:
        out.append(SELF_ILLUM.pack(r["shader"], r["bitmap"], r["scale"], r["flags"], *r["on"], *r["off"], r["function"], r["period"], r["phase"]))
    for f in flares:
        out.append(FLARE.pack(f["light"], f["scale_fn"], f["rot_fn"], f["refl_flags"], f["near"], f["far"], *f["radius"], *f["bright"], f["rot_scale"], f["rot_offset"],
                              f["cos_falloff"], f["cos_cutoff"], *f["tint"], f.get("beam", 0)))
    return b"".join(out)


def self_illum_rows(m):
    """Every senv with a self-illumination map (rasterizer_xbox_environment.c :725-900): the map, its scale and the primary on / off colours
    with their animation (primary = off x (1 - v) + on x v, v = periodic(function, (time + phase) / period)). The runtime matches them to the
    BSP materials by shader tag and draws the RED mask (convert_bitmaps.py self_illum_entry) tinted by the primary colour."""
    rows = []
    for t in m.find("senv"):
        n = t.node
        if not n["map"] or not n["map"].tag:
            continue
        fn = n["primary animation function"]
        rows.append({"shader": t.index, "bitmap": n["map"].tag.index, "scale": float(n["map scale"]) if "map scale" in n else 1.0,
                     "flags": int(n["self illumination flags"]), "on": tuple(float(c) for c in n["primary on color"]),
                     "off": tuple(float(c) for c in n["primary off color"]), "function": of.WAVES.index(fn) if fn in of.WAVES else 0,
                     "period": float(n["primary animation period"]), "phase": float(n["primary animation phase"]), "path": t.path})
    return sorted(rows, key=lambda r: r["shader"])


def lit_transparent_shaders(m):
    """Tag indexes of the sotr / schi / scex shaders with the transparent-lit bit (the runtime draws every other one of them unlit)."""
    out = []
    for t in m.tags:
        if t.cls in ("sotr", "schi", "scex") and int(t.node["shader flags"]) & TRANSPARENT_LIT:
            out.append(t.index)
    return sorted(out)


def export(m, records, shorts):
    """-> {short: (blob, report)}. records: placements.json rows; shorts: the BSPs that have a .pl."""
    scn = m.find("scnr")[0].node
    lit = lit_transparent_shaders(m)
    si = self_illum_rows(m) if hasattr(m, "data") else []
    palettes = {kind: scn[cp.PLACEMENT_KINDS[kind][2]] for kind in LIGHT_KINDS}
    result = {}
    for short in shorts:
        objects, functions, ccs, lights, gels, flares = [], [], [], [], [], []
        gel_of, fn_of = {}, {}
        report = {"lights": [], "flares": [], "skipped": [], "marker_missing": []}
        for r in records:
            if r["kind"] not in LIGHT_KINDS or short not in (r.get("bsps") or []) or r.get("pl_disabled"):
                continue
            palette = palettes[r["kind"]]
            if not (0 <= r["palette_index"] < len(palette)) or not palette[r["palette_index"]]["name"]:
                continue
            obj_tag = palette[r["palette_index"]]["name"].tag
            obj = obj_tag.node
            atts = [a for a in obj["attachments"] if a["type"] and a["type"].cls == "ligh"]
            dyn = [a for a in atts if int(a["type"].tag.node["flags"]) & DYNAMIC]
            lens_atts = []
            for a in atts:
                if a not in dyn:
                    if lens_flare_def(a, a["type"].tag):
                        lens_atts.append(a)
                    else:
                        report["skipped"].append({"placement": r["id"], "ligh": a["type"].path, "why": "not dynamic and no lens flare"})
            if short in NO_FLARE_BSPS:
                lens_atts = []   # a baked cutscene BSP (a10's x10 scenes): never drawn there, so no rows (her order 2026-10-30: x10 unchanged)
            if not dyn and not lens_atts:
                continue
            mode = obj["model"].tag if obj["model"] else None
            markers = model_markers(mode.node) if mode else set()
            if obj_tag.index not in fn_of:
                count, blob = of.pack_object_functions(obj)
                fn_of[obj_tag.index] = (len(functions), count)
                functions.extend(blob[i * 64:(i + 1) * 64] for i in range(count))
            fn_first, fn_count = fn_of[obj_tag.index]
            modes, consts = incoming(obj, r["kind"], r["id"])
            cc_first = len(ccs)
            for c in list(obj["change colors"])[:4]:
                ccs.append({"lower": tuple(c["color lower bound"]), "upper": tuple(c["color upper bound"]), "scaled_by": of._ref(c["scale by"]),
                            "darken_by": of._ref(c["darken by"]), "flags": int(c["flags"]) & 255})
            pos = [float(p) + float(d) for p, d in zip(r["pos"], r.get("pl_offset") or (0, 0, 0))]
            pos = [float(np.float32(p)) for p in pos]
            obj_index = len(objects)
            objects.append({"model_tag": r["model_tag"], "pos": pos, "kind": r["kind_id"], "fn_first": fn_first, "fn_count": fn_count,
                            "in_mode": modes, "in_const": consts, "cc_first": cc_first, "cc_count": len(ccs) - cc_first})
            for a in dyn:
                marker = a["marker"] or ""
                if marker and marker.lower() not in markers:
                    # CONFIRMED objects.c object_get_marker_by_name :1952-1990: no such marker fills markers[0] with node 0's matrix, and
                    # light_reconnect_to_map (object_lights.c:1955) uses markers[0] whatever the count: the light sits at the object's node 0.
                    # d20's small end door carries b30's hologram light this way. Written as '' (node 0, identity) and reported.
                    report["marker_missing"].append({"placement": r["id"], "object": obj_tag.path, "ligh": a["type"].path, "marker": marker})
                    marker = ""
                ligh = a["type"].tag
                gel = -1
                cube = ligh.node["primary cube map"]
                if cube:
                    if cube.tag.index not in gel_of:
                        gel_of[cube.tag.index] = len(gels)
                        gels.append(gel_faces(m, cube.tag))
                    gel = gel_of[cube.tag.index]
                row = light_row(a, ligh, obj_index, gel, marker)
                mask = int(r.get("pl_light_mask") or 0)   # #299: the editor's object mask, bits 8..15 of the flags (src/dynlight.h DYNLIGHT_MASK_SHIFT); 0 = every class
                if mask:
                    assert int(row["flags"]) >> 8 == 0, "the ligh tag's own flags never reach bit 8"
                    row["flags"] = int(row["flags"]) | (mask << 8)
                lights.append(row)
                report["lights"].append({"placement": r["id"], "object": obj_tag.path, "ligh": ligh.path, "marker": marker, "radius": row["radius"],
                                         "function": a["primary scale"], "change_color": a["change color"], "gel": cube.path if cube else None})
            beam_atts = [a for a in dyn if (a["marker"] or "").lower() == BEAM_FLARE_MARKER and lens_flare_def(a, a["type"].tag)]
            if short in NO_FLARE_BSPS:
                beam_atts = []
            for a in lens_atts + beam_atts:
                marker = a["marker"] or ""
                if marker and marker.lower() not in markers:
                    report["marker_missing"].append({"placement": r["id"], "object": obj_tag.path, "ligh": a["type"].path, "marker": marker})
                    marker = ""
                ligh = a["type"].tag
                row = light_row(a, ligh, obj_index, -1, marker)
                row["flags"] = int(row["flags"]) & ~DYNAMIC   # a flare row is never a lighting candidate (dynlight_frame / dynlight_full need the dynamic bit)
                row["radius"], row["rmod"] = 1.0, (1.0, 1.0)   # dynlight_colour needs a radius; the flare's own are in the flare record
                fl = lens_flare_def(a, ligh)
                fl["light"] = len(lights)
                fl["beam"] = 1 if a in beam_atts else 0
                lights.append(row)
                flares.append(fl)
                report["flares"].append({"placement": r["id"], "object": obj_tag.path, "ligh": ligh.path, "lens": fl["lens"], "marker": marker, "near": fl["near"],
                                         "far": fl["far"], "radius": fl["radius"], "brightness": fl["bright"]})
        if len(objects) > 512 or len(lights) > 512 or len(flares) > 512:
            raise LightError(f"{short}: {len(objects)} objects / {len(lights)} lights, the runtime holds 512 each")
        blob = pack_dyl(objects, functions, ccs, lights, gels, lit, si, flares)
        report.update(objects=len(objects), functions=len(functions), gels=len(gels), lit_shaders=len(lit), self_illum=len(si), bytes=len(blob))
        result[short] = (blob, report)
    return result


NOT_DONE = ["effect lights (effects.c:1770 light_new_unattached: muzzle flashes, explosions, plasma): need the effect system's light parts",
            "vehicle headlights (export_vehicles.py records the markers; the vehicle functions are not evaluated for lights)",
            "lens flares: reflection 0 only, one round glow (the bitmap and the other reflections are not drawn), no occlusion query"]


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--map", default="a10")
    ap.add_argument("--assets", type=Path, help="asset root (default assets_build/<map>)")
    args = ap.parse_args(argv)
    import halotags as ht
    root = args.assets or ROOT / "assets_build" / args.map
    records = json.loads((root / "placements.json").read_text())
    shorts = sorted(p.stem for p in (root / "bsp").glob("*.pl"))
    m = ht.load_map(args.map)
    result = export(m, records, shorts)
    summary = {"map": args.map, "not_done": NOT_DONE, "bsps": {}}
    for short, (blob, report) in result.items():
        (root / "bsp" / f"{short}.dyl").write_bytes(blob)
        summary["bsps"][short] = report
        print(f"{short:12} objects {report['objects']:4}  lights {len(report['lights']):4}  gels {report['gels']}  lit shaders {report['lit_shaders']}  "
              f"{report['bytes'] / 1024:.1f} KB")
    (root / "lights.json").write_text(json.dumps(summary, indent=1))


if __name__ == "__main__":
    main()
