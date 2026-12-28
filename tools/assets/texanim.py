#!/usr/bin/env python3
"""Shader texture animation records (CE fidelity plan Phase C, item 4) for the converters: DCMD v3 (convert_models.py) and DCBS v7
(convert_bsp.py). Runtime: src/texanim.h (the record, the OpenCE evaluator); docs/CAMPAIGN_PRESENTATION.md "Texture animation".

  python tools/assets/texanim.py census [--map a10 ...]     every animated shader of the maps and what the port draws of it
  python tools/assets/texanim.py census-device a30 ...      the models whose animation reads a live device input (machines, controls)

CONFIRMED (OpenCE, <OpenCE checkout>/source):
  shaders/shaders.c:563-697 shader_texture_animation_evaluate (u / v / r function, period, phase, scale, source; r_center; map scale, offset,
    rotation), :699-731 shader_environment_texture_animation_evaluate (senv: u / v function, period, scale, no phase, no source).
  rasterizer_xbox_models.c:2129-2141: a soso's u_scale = base map scale x map u scale (the port's uv already holds the base map scale).
  rasterizer_xbox_transparent_geometry.c:2081-2104 / :2606-2629: each generic / chicago map: its map scale (x the model's base map scale unless map 0
    is in screen space), map offset, map rotation; :2733-2741 the chicago framebuffer fade source scales the output (generic: :2207-2217).
  objects.c:5456-5508 object_compute_function_values (the A..D out a source reads, src/objfunc.c), :2323-2393 object_export_function_values,
    units.c:1132-1217 / devices.c:280-345 / vehicles.c:608-790 the type exports (the incoming values).
DREAMCAST ADAPTATION (one texture per shader): the record animates the map convert_bsp.base_map draws (drawn_map). When that map is static and a
later map of the SAME bitmap animates (the Pelican and Banshee-style thruster stacks: a static multiply mask and its scrolling copy), the record
takes that map (its scale, offset, rotation and animation): the port then draws the scrolling copy. A sliding map of another bitmap (Cortana's
noise mask, the command display's static bands) is not drawn and gets no record. Skipped: b30's surf (convert_bsp.surf_scroll has its own two
layer path), the cloud composites (sky_composite: gsky_load drifts them), a screen space first map (no surface uv), reflections (kind 4).
HYPOTHESIS (rest_incoming): the incoming function values the port has no state for: device power 1 (a device placed on), unit can blink 1,
body / shield vitality and alive 1, random constant and compass 0.5, everything else 0. A vehicle's incoming values are its vehicle sound state's
(level.c, vehsound) or, while a recording / cutscene clip poses it, 1 for its vehicle inputs (recorded_animations.c:747 unit_set_actively_controlled
powers the seat: the jets glow); else 0."""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import object_functions as of  # noqa: E402  (B2: the 64 byte OpenCE object function records, src/objfunc.h)

RECORD = struct.Struct("<HBB3Bx3Bx3f3f3f2f2f2fff")   # src/texanim.h texanim_rec_t
assert RECORD.size == 80
MODEL_HEADER = struct.Struct("<BBH4B4f8x")              # src/texanim.h texanim_model_hdr_t; bytes 24..27 of the pad hold in_mode[4] (the device input modes, set by model_section)
assert MODEL_HEADER.size == 32
UV, GAIN, FADE_PARALLEL = 1, 2, 4                         # record flags (TEXANIM_UV, TEXANIM_GAIN, TEXANIM_FADE_PARALLEL)
# FADE WHEN PARALLEL (her Pelican jets report 2026-10-30, F57): the chicago / generic `framebuffer fade mode` (rasterizer_xbox_transparent_geometry.c:2769-2782) fades an additive
# surface by |N.V|. A shader with the mode and NO fade source (the volume lights: light cone, foglamp, spotlight, holo control vol, teleport ring, ...) gets a record carrying
# FADE_PARALLEL (the runtime rule for a shader that has a fade source, the Pelican / fighterbomber jets, needs no bit). convert_models.py turns it off for a10 (frozen data).
FADE_PARALLEL_ON = True
IN_REST, IN_VEHICLE, IN_MOUTH = 0, 1, 2                 # TEXANIM_IN_*
IN_DEVICE = 5                                           # a machine / control input (device a..d in): the live device, src/objfunc.h OBJFUNC_DEVICE_* mode in the header
IN_TREAD_LEFT, IN_TREAD_RIGHT = 3, 4                    # 9c TREADS: a vehicle's `left / right tread position` (units/vehicles.c:716-722), read from the runtime's tank state
TREAD_MODES = {"left tread position": IN_TREAD_LEFT, "right tread position": IN_TREAD_RIGHT}
WAVES = of.WAVES
SOURCES = ["none", "a out", "b out", "c out", "d out"]  # Invader FunctionOut = OpenCE shader animation source
AXES = (("u", "u animation"), ("v", "v animation"), ("r", "rotation animation"))
OBJECT_CLASSES = ("vehi", "bipd", "weap", "eqip", "garb", "proj", "scen", "mach", "ctrl", "lifi", "plac", "ssce")   # vehicle first
DCMD_HEADER = 96            # v2 data start; v3 grows the header to DCMD_V3_HEADER (texanim @96 / @100, extra layers @104 / @108, the rest reserved)
DCMD_V3_HEADER = 128
LAYER = struct.Struct("<I12x")   # src/texanim.h texanim_layer_t: the layer's bitmap tag id, then its RECORD (the map's own scale, offset and animation)
LAYER_SIZE = LAYER.size + RECORD.size
assert LAYER_SIZE == 96
LAYERS_PER_SHADER = 3


def _enum(value, names):
    if isinstance(value, int):
        return value if 0 <= value < len(names) else 0
    v = str(value or names[0]).lower()
    return names.index(v) if v in names else 0


def _f(node, key, default=0.0):
    v = node.get(key, default) if hasattr(node, "get") else default
    return float(v if v is not None else default)


def axis_animates(mp, prefix):
    """An axis moves when its function is not a constant or an object function drives it (OpenCE evaluates every axis; a constant is a fixed
    offset, which a static map has too)."""
    fn = _enum(mp.get(f"{prefix} function"), WAVES)
    src = _enum(mp.get(f"{prefix} source"), SOURCES)
    return src != 0 or fn not in (0, 1)


def map_animates(mp):
    return any(axis_animates(mp, prefix) for _, prefix in AXES)


def _maps(shader):
    n = shader.tag.node
    if shader.cls == "scex":
        return list(n["maps 4 stage"] or n["maps 2 stage"])
    return list(n["maps"])


def drawn_map(shader):
    """(map index, sky folded) of the map convert_bsp.base_map draws for a chicago / generic shader, else None (mirrors base_map's index rule:
    Cortana's second map, a reflection's second map, a sky's last stage; tests/test_texanim.py keeps them equal)."""
    import convert_bsp as cb
    if not shader or not getattr(shader, "tag", None) or shader.cls not in ("schi", "scex", "sotr"):
        return None
    n = shader.tag.node
    maps = _maps(shader)
    index = 0
    if shader.path.startswith("characters\\cortana\\shaders\\") and len(maps) > 1:
        index = 1
    if n["first map type"] != "2d map":
        return None   # a reflection: kind 4, drawn by the glass path
    if cb.holo_face_index(shader) is not None:
        index = cb.holo_face_index(shader)   # the holo display's still face (convert_bsp.holo_face_index)
    if cb.colour_stage_index(shader) is not None:
        index = cb.colour_stage_index(shader)   # the colour stage (convert_bsp.COLOUR_STAGE_PICKS)
    stage = cb.sky_stage(shader)
    if stage:
        index = stage[0]
    return (index, bool(stage)) if index < len(maps) and maps[index]["map"] else None


def _record(index, mp, fade_src, map_scale, prefix_of=None):
    funcs, srcs, period, phase, scale = [], [], [], [], []
    for _, prefix in AXES:
        funcs.append(_enum(mp.get(f"{prefix} function"), WAVES))
        srcs.append(_enum(mp.get(f"{prefix} source"), SOURCES))
        period.append(_f(mp, f"{prefix} period", 1.0))
        phase.append(_f(mp, f"{prefix} phase"))
        scale.append(_f(mp, f"{prefix} scale", 1.0))
    center = mp.get("rotation animation center") or (0.0, 0.0)
    flags = (UV if map_animates(mp) else 0) | (GAIN if fade_src else 0)
    return dict(index=index, flags=flags, fade_src=fade_src, func=funcs, src=srcs, period=period, phase=phase, scale=scale,
                center=(float(center[0]), float(center[1])), map_scale=map_scale,
                map_offset=(_f(mp, "map u offset"), _f(mp, "map v offset")), map_rotation=_f(mp, "map rotation"))


def pack_record(r):
    return RECORD.pack(r["index"], r["flags"], r["fade_src"], *r["func"], *r["src"], *r["period"], *r["phase"], *r["scale"], *r["center"],
                       *r["map_scale"], *r["map_offset"], r["map_rotation"], 0.0)


def holo_display(shader):
    """A holo display shader (hardware report 2026-10-30): the still face rule (convert_bsp.holo_face_index), or an additive sotr whose path names a holo control / panel / state
    control and that has band / readout layers (layer_rows): its static drawn map still gets a no-op record so the model is DCMD v3 and the layers can ride (a50 / d20 families)."""
    import convert_bsp as cb
    if cb.holo_face_index(shader) is not None:
        return True
    p = getattr(shader, "path", "") or ""
    if shader.cls == "sotr" and p in MULTIPLIED_BAND_SHADERS:   # #107: the Library holograms' multiplied band (a no-op record makes the model v3 for it)
        return bool(layer_rows([{"shader": shader}]))
    return shader.cls == "sotr" and any(k in p for k in ("holo control", "holo panel", "holo state")) and not any(k in p for k in ("ring", "halo")) and bool(layer_rows([{"shader": shader}]))


def shader_record(shader, index, model=False):
    """-> (record dict or None, note). index: the DCMD shader / DCBS material. model: a DCMD shader (a sky's stage scale is folded into its uv,
    convert_bsp.sky_uv_scale; the framebuffer fade source reads the object's functions)."""
    import convert_bsp as cb
    if not shader or not getattr(shader, "tag", None) or not hasattr(shader.tag, "node"):
        return None, "no shader"   # a test double without tag data (tests/test_assets.py) animates nothing
    n = shader.tag.node
    if shader.cls == "soso":
        if not map_animates(n):
            return None, "static"
        return _record(index, n, 0, (_f(n, "map u scale", 1.0) or 1.0, _f(n, "map v scale", 1.0) or 1.0)), "soso"
    if shader.cls == "senv":
        mp = {"u animation function": n["u animation function"], "u animation period": n["u animation period"],
              "u animation scale": n["u animation scale"], "v animation function": n["v animation function"],
              "v animation period": n["v animation period"], "v animation scale": n["v animation scale"]}
        if not map_animates(mp):
            return None, "static"
        return _record(index, mp, 0, (1.0, 1.0)), "senv"
    if shader.cls not in ("schi", "scex", "sotr"):
        return None, shader.cls
    if cb.surf_scroll(shader):
        return None, "surf (convert_bsp.surf_scroll)"
    if cb.river_flow(shader):
        return None, "flow (convert_bsp.river_flow)"
    if cb.sky_composite(shader):
        return None, "cloud composite (gsky drift)"
    drawn = drawn_map(shader)
    if not drawn:
        return None, "no drawn map"
    i, sky = drawn
    maps = _maps(shader)
    flags = n[{"schi": "shader transparent chicago flags", "scex": "shader transparent chicago extended flags",
               "sotr": "shader transparent generic flags"}[shader.cls]]
    fade_src = _enum(n.get("framebuffer fade source"), SOURCES) if model else 0
    fade_par = bool(FADE_PARALLEL_ON and model and not fade_src and str(n.get("framebuffer fade mode") or "none") == "fade when parallel")
    if model and _is_pc_scex(shader):
        spath = (shader.path or "").lower()
        if spath == PC_TP_SHIELD_SHADER:
            mp = maps[i]
            rec = _record(index, mp, fade_src, (_f(mp, "map u scale", 1.0) or 1.0, _f(mp, "map v scale", 1.0) or 1.0))
            rec["flags"] |= FADE_PARALLEL
            return rec, "pc teleporter_shield base"
        if spath == PC_TP_CONE_SHADER:
            mp = {"u animation function": "slide", "u animation period": 6.0, "u animation scale": 1.0, "u animation source": "none",
                  "v animation function": "one", "v animation source": "none",
                  "rotation animation function": "one", "rotation animation source": "none",
                  "map u offset": _f(maps[i], "map u offset"), "map v offset": _f(maps[i], "map v offset"),
                  "map rotation": _f(maps[i], "map rotation")}
            rec = _record(index, mp, fade_src, (_f(maps[i], "map u scale", 1.0) or 1.0, _f(maps[i], "map v scale", 1.0) or 1.0))
            rec["flags"] |= FADE_PARALLEL
            return rec, "pc teleporter_cone swirl"
    use, note = i, "drawn map"
    if not map_animates(maps[i]):
        same = [j for j in range(len(maps)) if j != i and maps[j]["map"] and maps[j]["map"].tag.index == maps[i]["map"].tag.index
                and map_animates(maps[j])]
        if same:
            use, note = same[0], f"map {same[0]} (same bitmap as drawn map {i})"
        elif not fade_src and not fade_par and not (model and holo_display(shader)):   # a holo display's still face still gets a (no-op) record: it is what makes the model DCMD v3, so its band and readout layers can ride (hardware report 2026-10-30)
            return None, "drawn map static"
    if use == 0 and (int(flags) & (8 | 64)):   # first map in screen space / scaled with distance (ShaderTransparentGenericFlags bits 3, 6): not the surface uv
        return None, "screen space first map"
    mp = maps[use]
    map_scale = (1.0, 1.0) if sky else (_f(mp, "map u scale", 1.0) or 1.0, _f(mp, "map v scale", 1.0) or 1.0)
    rec = _record(index, mp, fade_src, map_scale)
    if fade_par:
        rec["flags"] |= FADE_PARALLEL
    return rec, note


# ---- object functions of a model (the sources A..D out of a DCMD record) ----
OBJECT_REST = {"body vitality": 1.0, "shield vitality": 1.0, "alive": 1.0, "random constant": 0.5, "compass": 0.5}
DEVICE_REST = {"power": 1.0}
DEVICE_MODES = ("none", "power", "change in power", "position", "change in position", "locked", "delay")   # = OBJFUNC_DEVICE_* (src/objfunc.h)
UNIT_REST = {"can blink": 1.0}


def model_object(m, model_tag):
    """The first object tag drawing this model, vehicles first (OBJECT_CLASSES order), else None."""
    for cls in OBJECT_CLASSES:
        for t in m.tags:
            if t.cls == cls and "model" in t.node and t.node["model"] and t.node["model"].tag and t.node["model"].tag.index == model_tag.index:
                return t
    return None


def rest_incoming(obj):
    """-> (kinds[4], values[4], modes[4]): per incoming a..d where the port takes it, its value at rest (module docstring HYPOTHESIS) and, for a device
    input (IN_DEVICE), the OBJFUNC_DEVICE_* mode the runtime reads from the live device (devices.c:297-298 device_export_function_values): the rest
    value stays the fallback where no device is live. Before this a machine's position / locked / delay inputs read 0 for ever: the a30 bridge deck
    (fade source = a out = position) drew at gain 0."""
    kinds, values, modes = [IN_REST] * 4, [0.0] * 4, [0] * 4
    if obj is None:
        return kinds, values, modes
    n = obj.node
    for i, k in enumerate("abcd"):
        mode = str(n.get(f"{k} in") or "none")
        values[i] = OBJECT_REST.get(mode, 0.0)
        for field, table in ((f"device {k} in", DEVICE_REST), (f"unit {k} in", UNIT_REST)):
            if field in n and str(n[field] or "none") != "none":
                mode = str(n[field])
                values[i] = table.get(mode, 0.0)
                if mode == "mouth aperture":
                    kinds[i] = IN_MOUTH
                if field.startswith("device") and mode in DEVICE_MODES and mode != "power":   # power stays the rest value 1 (a device placed on): those blobs stay byte identical
                    kinds[i], modes[i] = IN_DEVICE, DEVICE_MODES.index(mode)
        if f"vehicle {k} in" in n and str(n[f"vehicle {k} in"] or "none") != "none":
            kinds[i], values[i] = TREAD_MODES.get(str(n[f"vehicle {k} in"]), IN_VEHICLE), 0.0   # 9c TREADS: the tread inputs have their own kind
    return kinds, values, modes


def model_section(m, tag, shaders, extra_notes=None):
    """The DCMD v3 texanim section of one model (MODEL_HEADER, its object's function records, the records), or b"" when no shader animates or
    fades (the blob then stays version 2, byte identical). shaders: the model tag's shader rows (s["shader"] Deps), in DCMD order."""
    recs = []
    for i, s in enumerate(shaders):
        r, note = shader_record(s["shader"], i, model=True)
        if r:
            recs.append(r)
            if extra_notes is not None:
                extra_notes.append(dict(shader=s["shader"].path, note=note, flags=r["flags"]))
    if not recs:
        return b""
    if len(recs) > 254:
        raise ValueError(f"{tag.path}: {len(recs)} animated shaders (the runtime lookup holds 254)")
    obj = model_object(m, tag)
    count, fns = of.pack_object_functions(obj.node) if obj is not None and "functions" in obj.node else (0, b"")
    kinds, values, modes = rest_incoming(obj)
    head = bytearray(MODEL_HEADER.pack(count, int(obj is not None and obj.cls == "vehi"), len(recs), *kinds, *values))
    head[24:28] = bytes(modes)   # zero unless a device input is read live: such blobs stay byte identical
    return bytes(head) + fns + b"".join(pack_record(r) for r in recs)


def extend_dcmd(blob, section):
    """A finished v2 DCMD blob + its texanim section -> the v3 blob: the header grows from 96 to 128 bytes (every section moves 32 bytes, so
    their 32 B alignment holds; the section offsets @36..71, detail @72, env @80 and tier @88 move with them), the section is appended 32 B
    aligned, @96 its offset, @100 its record count, version 3."""
    if not section:
        return blob
    if blob[:4] != b"DCMD" or struct.unpack_from("<H", blob, 18)[0] != 2:
        raise ValueError("extend_dcmd: not a version 2 DCMD blob")
    grow = DCMD_V3_HEADER - DCMD_HEADER
    out = bytearray(blob[:DCMD_HEADER]) + bytes(grow) + bytearray(blob[DCMD_HEADER:])
    offs = list(struct.unpack_from("<9I", out, 36))
    struct.pack_into("<9I", out, 36, *[o + grow for o in offs])
    for at in (72, 80, 88):   # detail, env, tier: 0 = absent
        o = struct.unpack_from("<I", out, at)[0]
        if o:
            struct.pack_into("<I", out, at, o + grow)
    while len(out) % 32:
        out.append(0)
    off = len(out)
    out += section
    struct.pack_into("<H", out, 18, 3)
    struct.pack_into("<II", out, 96, off, MODEL_HEADER.unpack_from(section, 0)[2])
    return bytes(out)


MULTIPLIED_ONLY_PATHS = ("levels\\a10\\devices\\command display\\shaders\\",)   # the family her shots show (F78). The same combiner is on a30 `beam emitter beam` and c20 `platform beam` (a scrolling map x the picture): c20 left alone until she sees it; a30's is EXTRA_LAYER_SHADERS (#171)

# #171 (2026-11-08: MATCH THE XBOX): the a30 beam emitter's 'beam' (sotr, additive) slides map 1 'static blue-v' up its stub (v slide, period 6 s, scale 4,
# 10 x 10 tiling, source a out = the machine's constant 'one' function). Its model is neither device driven nor a holo display, so the CE layers were never baked
# for it (convert_models.py) nor drawn (level.c TA_LAYER_ALWAYS). DREAMCAST ADAPTATION, as every other layer: OpenCE multiplies map 0 x map 1 in one stage
# (rasterizer_xbox_transparent_geometry.c:2164-2275); here the scrolling map is its own ADDED pass over the stub. pad[1] LAYER_ALWAYS: drawn on any model.
EXTRA_LAYER_SHADERS = ("levels\\a30\\devices\\beam emitter\\shaders\\beam",)
LAYER_ALWAYS = 2   # texanim_layer_t pad[1] (level.c TA_LAYER_ALWAYS): an added layer drawn whatever drives the model
PC_TP_SHIELD_SHADER = "scenery\\teleporter_shield\\shaders\\teleporter_shield"
PC_TP_CONE_SHADER = "scenery\\teleporter_base\\shaders\\teleporter_cone"


def _is_pc_scex(shader):
    return bool(shader and getattr(shader, "cls", None) == "scex" and getattr(shader, "tag", None)
                and getattr(getattr(shader.tag, "m", None), "is_pc", False))


# #107 (hardware report 2026-11-07, Gouache yes; Lead ruling): the b40 / c40 Library holograms. Their c40 tags MULTIPLY the scrolling band into the face (OpenCE
# rasterizer_xbox_transparent_geometry.c :2164-2275 programs the stages from the tag: inner / outer ring and solar system map 0 x band (x band) x constant, the control
# band x face + readout x face alpha); the port drew the face flat. DREAMCAST ADAPTATION: each band is a layer drawn over the part as screen x band (level.c
# ta_mul_layers, DESTCOLOR x ZERO), so the room right behind the holo darkens with it; the control's readout (an added term masked by the face alpha) stays out.
MULTIPLIED_BAND_SHADERS = (
    "levels\\b40\\devices\\holo halo ring\\shaders\\holo halo inner ring",
    "levels\\b40\\devices\\holo halo ring\\shaders\\holo halo outer ring",
    "levels\\b40\\devices\\holo halo solar system\\shaders\\holo halo solar system",
    "levels\\b40\\devices\\holo halo control\\shaders\\holo halo control",
)
MULTIPLIED_BAND_MAP = "levels\\b30\\devices\\interior tech objects\\bitmaps\\static blue band vert"
LAYER_MUL = 1   # texanim_layer_t pad[1] (level.c TA_LAYER_MUL): drawn screen x layer, not added
# #108 (her CE side-by-side 2026-11-07; Gouache yes; Lead GO): the stage's constant colour the face is multiplied by (c40 tags: solar system 0.24-0.28, inner ring
# 0.52, outer ring 0.48-0.51), as the base pass's tint (level.c ta_mul_gain). The planet: Gouache's B, the constant x ~2 with a cool cyan cast (front and back
# shells add in CE; one pass here). The control has none (its face is the full map). Packed in pad[2]: one byte a channel, value x LAYER_GAIN_SCALE.
MULTIPLIED_BAND_GAIN = {
    "levels\\b40\\devices\\holo halo ring\\shaders\\holo halo inner ring": (0.52, 0.52, 0.52),
    "levels\\b40\\devices\\holo halo ring\\shaders\\holo halo outer ring": (0.50, 0.50, 0.50),
    "levels\\b40\\devices\\holo halo solar system\\shaders\\holo halo solar system": (0.50, 0.80, 0.85),
}
LAYER_GAIN_SCALE = 200
# #145 (b8 c40 x10: the console draws in bands; Gouache FIX+): the control's screen x band darkened the whole room behind its large, mostly black card in stripes; in
# OpenCE the band multiplies only the face (band x face + readout x face alpha). The control keeps its row for the gain alone: no bitmap (NO_LAYER_TAG, level.c find_entry
# gives -1, ta_mul_layers skips it), the face at the band's mean, 0.8. The rings and the planet keep their band.
MULTIPLIED_BAND_GAIN_ONLY = {
    "levels\\b40\\devices\\holo halo control\\shaders\\holo halo control": (0.8, 0.8, 0.8),
}
NO_LAYER_TAG = 0xFFFFFFFF


def pack_gain(rgb):
    """#108: pad[2] of a LAYER_MUL row: r | g << 8 | b << 16, each round(v x LAYER_GAIN_SCALE); 0 none."""
    if not rgb:
        return 0
    r, g, b = (min(255, max(1, round(v * LAYER_GAIN_SCALE))) for v in rgb)
    return r | g << 8 | b << 16


def multiplied_band_rows(i, sh, drawn, maps, fade_src):
    """#107: the band maps of a MULTIPLIED_BAND_SHADERS shader, each a LAYER_MUL row."""
    rows = []
    for j, mp in enumerate(maps):
        if j != drawn and mp["map"] and mp["map"].path == MULTIPLIED_BAND_MAP and map_animates(mp) and len(rows) < LAYERS_PER_SHADER:
            rec = _record(i, mp, fade_src, (_f(mp, "map u scale", 1.0) or 1.0, _f(mp, "map v scale", 1.0) or 1.0))
            rec["mul"] = LAYER_MUL
            rec["gain"] = pack_gain(MULTIPLIED_BAND_GAIN.get(sh.path))   # #108
            if sh.path in MULTIPLIED_BAND_GAIN_ONLY:   # #145: the gain, no band
                rec["gain"] = pack_gain(MULTIPLIED_BAND_GAIN_ONLY[sh.path])
                rows.append((NO_LAYER_TAG, rec))
                break
            rows.append((mp["map"].tag.index, rec))
    return rows


def multiplied_only(shader, drawn, j):
    """True when the shader's whole combiner is the product of the drawn map and map j: ONE stage whose inputs a and b are those two `map color` slots, output ab a multiply, c and
    d zero (OpenCE rasterizer_xbox_transparent_geometry.c:1976-1996 binds the maps, :2164-2275 programs the stages from the tag's own inputs). The a10 command display's seven
    indicator / trajectory / grid shaders are exactly this: face x `static blue-v` (a near white static band that slides with the device's `b out`). A map that is only multiplied
    in has no additive term; the layer pass ADDS it to the framebuffer, a white wash (her a10b bridge shots). Anything the tag does not state this plainly keeps today's rule."""
    try:
        stages = list(shader.tag.node["stages"])
        if len(stages) != 1:
            return False
        s = stages[0]
        return ({str(s["input a"]), str(s["input b"])} == {f"map color {drawn}", f"map color {j}"} and str(s["output ab function"]) == "multiply"
                and str(s["input c"]) == "zero" and str(s["input d"]) == "zero")
    except (KeyError, TypeError, ValueError, AttributeError):
        return False


def layer_rows(shaders):
    """The extra layers of a model's chicago shaders (the viewer's CE layers; DREAMCAST ADAPTATION: the game draws one texture per shader):
    for an additive framebuffer (framebuffer blend function 'add'), each later map with colour function 'add', its own bitmap (not the drawn
    map's) and a moving uv, at most LAYERS_PER_SHADER a shader. The a30 / c10 torpedo bridge deck: maps 1..3, 'bridge energy pulse', v slide
    10 / 6 / -16 s at v scale 5 / 3 / 1 (schi 'levels\\a30\\devices\\torpedo_bridge\\shaders\\torpedo bridge'). Each row: (bitmap tag index,
    record dict) with the shader's fade source.
    sotr (shader_transparent_generic, the holo readouts: a30 bridge control tag 1948, map 2 'holo readout' v slide): its maps carry no colour
    function (OpenCE shader_transparent_generic_map, rasterizer_xbox_transparent_geometry.c:406-423), so every later animated map of an additive
    sotr is a layer. DREAMCAST ADAPTATION: OpenCE combines the maps in the stage combiners (the tag's per stage inputs, a multiply or mask
    where the tag says so); the layer is ADDED to the framebuffer. The base map is map 0, except for holo_face_index shaders (convert_bsp), where the still face (map 1) is the base and the band + readout are the layers."""
    rows = []
    for i, s in enumerate(shaders):
        sh = s["shader"]
        if not sh or not getattr(sh, "tag", None) or not hasattr(sh.tag, "node") or sh.cls not in ("schi", "scex", "sotr"):
            continue
        n = sh.tag.node
        blend = str(n.get("framebuffer blend function") or "")
        if blend != "add" and not (blend == "component max" and sh.cls == "sotr"):   # component max: the b30 room display / ring, drawn additive (convert_bsp.base_map)
            continue
        drawn = drawn_map(sh)
        if not drawn:
            continue
        if sh.cls == "sotr" and sh.path in MULTIPLIED_BAND_SHADERS:   # #107
            rows += multiplied_band_rows(i, sh, drawn[0], _maps(sh), _enum(n.get("framebuffer fade source"), SOURCES))
            continue
        if _is_pc_scex(sh):
            spath = (sh.path or "").lower()
            maps = _maps(sh)
            fade_src = _enum(n.get("framebuffer fade source"), SOURCES)
            if spath == PC_TP_SHIELD_SHADER and len(maps) >= 1 and maps[0]["map"]:
                dust_tag = maps[0]["map"].tag.index
                for u_per, u_sc, v_per, v_sc in ((4.0, -1.0, 8.0, 0.5), (11.0, 1.0, 3.0, -1.0)):
                    mp = {"u animation function": "slide", "u animation period": u_per, "u animation scale": u_sc, "u animation source": "none",
                          "v animation function": "slide", "v animation period": v_per, "v animation scale": v_sc, "v animation source": "none",
                          "rotation animation function": "one", "rotation animation source": "none",
                          "map u offset": 0.0, "map v offset": 0.0, "map rotation": 0.0}
                    rec = _record(i, mp, fade_src, (1.0, 1.0))
                    rec["flags"] |= FADE_PARALLEL
                    rec["mul"] = LAYER_ALWAYS
                    rows.append((dust_tag, rec))
                continue
            if spath == PC_TP_CONE_SHADER and len(maps) >= 3 and maps[2]["map"]:
                cone_tag = maps[2]["map"].tag.index
                mp = {"u animation function": "slide", "u animation period": -4.5, "u animation scale": 1.0, "u animation source": "none",
                      "v animation function": "one", "v animation source": "none",
                      "rotation animation function": "one", "rotation animation source": "none",
                      "map u offset": 0.37, "map v offset": 0.0, "map rotation": 0.0}
                rec = _record(i, mp, fade_src, (_f(maps[2], "map u scale", 1.0) or 1.0, _f(maps[2], "map v scale", 1.0) or 1.0))
                rec["flags"] |= FADE_PARALLEL
                rec["mul"] = LAYER_ALWAYS
                rows.append((cone_tag, rec))
                continue
        import convert_bsp as cb
        if cb.colour_stage_index(sh) is not None:
            continue   # a colour-stage pick: the other maps are a modulator / scratch alpha in OpenCE, never an added layer
        maps = _maps(sh)
        base = maps[drawn[0]]["map"]
        fade_src = _enum(n.get("framebuffer fade source"), SOURCES)
        added = 0
        for j, mp in enumerate(maps):
            if j == drawn[0] or not mp["map"] or added >= LAYERS_PER_SHADER:
                continue
            if sh.cls != "sotr" and str(mp.get("color function") or "") != "add":
                continue
            if not map_animates(mp):
                continue
            if base is not None and mp["map"].tag.index == base.tag.index:
                continue   # the same bitmap as the drawn map: shader_record already animates that copy
            if sh.cls == "sotr" and sh.path.lower().startswith(MULTIPLIED_ONLY_PATHS) and multiplied_only(sh, drawn[0], j):
                continue   # OpenCE multiplies it into the drawn map (one stage, A x B): it has no additive term of its own, adding it washed the a10 command display white (F78)
            rec = _record(i, mp, fade_src, (_f(mp, "map u scale", 1.0) or 1.0, _f(mp, "map v scale", 1.0) or 1.0))
            if sh.path in EXTRA_LAYER_SHADERS:
                rec["mul"] = LAYER_ALWAYS   # #171: packed in pad[1] (extend_layers), an added layer, not a multiply
            rows.append((mp["map"].tag.index, rec))
            added += 1
    return rows


def extend_layers(blob, rows):
    """A v3 DCMD blob + its extra layer rows -> the blob with the table appended 32 B aligned, @104 its offset, @108 its count (0 / 0 in every
    blob without one: those stay byte identical). Needs the texanim section (the layers read the object's functions for their fade)."""
    if not rows:
        return blob
    if blob[:4] != b"DCMD" or struct.unpack_from("<H", blob, 18)[0] != 3:
        raise ValueError("extend_layers: not a version 3 DCMD blob")
    out = bytearray(blob)
    while len(out) % 32:
        out.append(0)
    off = len(out)
    for tag, r in rows:
        if r.get("mul"):   # #107: pad[1] (level.c TA_LAYER_MUL)
            out += struct.pack("<I4xii", tag, r["mul"], r.get("gain", 0)) + pack_record(r)   # #108 pad[2] the gain
        else:
            out += LAYER.pack(tag) + pack_record(r)
    struct.pack_into("<II", out, 104, off, len(rows))
    return bytes(out)


def bsp_table(m, mats, notes=None):
    """The DCBS v7 texanim table (records only: a BSP has no render animation, rasterizer_xbox_environment.c:3184) for the materials, b"" when
    none animates. mats: convert_bsp's material dicts (shader = tag index)."""
    from halotags import Dep
    by_index = {t.index: t for t in m.tags}
    recs = []
    for i, mt in enumerate(mats):
        t = by_index.get(mt["shader"])
        if t is None:
            continue
        r, note = shader_record(Dep(t.cls, t.path, t.id, t), i)
        if r and r["flags"] & UV:
            recs.append(r)
            if notes is not None:
                notes.append(dict(material=i, shader=t.path, note=note))
    return b"".join(pack_record(r) for r in recs)


def census(names):
    import halotags as ht
    from halotags import Dep
    for name in names:
        m = ht.load_map(name)
        print(f"== {name}")
        for cls in ("soso", "senv", "schi", "scex", "sotr"):
            for t in m.find(cls):
                r, note = shader_record(Dep(t.cls, t.path, t.id, t), 0, model=cls != "senv")
                if r:
                    print(f"  {cls} {t.index:5} {t.path:70} {note}  flags {r['flags']} fade {r['fade_src']}")


def census_device(names):
    """Every model whose texture animation reads a device input (IN_DEVICE): the models whose blob changes with the live device input."""
    import halotags as ht
    for name in names:
        m = ht.load_map(name)
        print(f"== {name}")
        for t in m.find("mode"):
            shaders = [s for s in t.node["shaders"] if s["shader"]]
            if not any(shader_record(s["shader"], i, model=True)[0] for i, s in enumerate(shaders)):
                continue
            obj = model_object(m, t)
            if obj is None:
                continue
            kinds, values, modes = rest_incoming(obj)
            if IN_DEVICE in kinds:
                print(f"  model {t.index:5} {t.path:60} object {obj.cls} {obj.path}  " + " ".join(f"{'abcd'[i]}={DEVICE_MODES[modes[i]]}" for i in range(4) if kinds[i] == IN_DEVICE)
                      + f"  extra layers {len(layer_rows(shaders))}")


if __name__ == "__main__":
    args = sys.argv[1:]
    if args[:1] == ["census-device"]:
        census_device([a for a in args[1:] if not a.startswith("--")] or ["a10"])
    elif args[:1] == ["census"]:
        census([a for a in args[1:] if not a.startswith("--")] or ["a10"])
    else:
        print(__doc__)
