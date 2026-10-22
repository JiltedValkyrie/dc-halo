#!/usr/bin/env python3
"""The Chief's shield flare (the unit's modifier shader) as shield.bin, next to map.bin (export_map_info.py writes it; src/plasma_shield.h reads it).

OpenCE facts this exports (D:/Workspace-Claude/game-decomps/xbox/OpenCE/source):
  render/render_objects.c:530-545    the unit tag's `modifier shader` (a shader_transparent_plasma, spla) is drawn over the model; its values are the
                                     object's outgoing function values (a function block output per slot: A out = function 0, B out = function 1 ...).
  objects/objects.c:5154-5289        object_compute_function_values: value = periodic(function) * scale_function_by input, then the transition
                                     (`map to`), then the bounds.  The cyborg biped's function 1 is `one` x `a in` with `map to very early`; `a in` is
                                     recent shield damage (objects.c:2345, damage.c:988 sets it to 1.0 on a shield hit, damage.c:2149-2167 takes 1/60 per tick).
  math/periodic_functions.c:375-380  very early = value ^ 0.25 (early 0.5, late 2, very late 4).
  rasterizer/xbox/rasterizer_xbox_plasma_energy.c:200-317
                                     intensity = out ^ intensity_exponent, offset = out ^ offset_exponent * offset_amount, two noise maps scrolled by
                                     game_time / period * direction at `noise map scale`, additive SRCALPHA / ONE, colour lerp parallel .. perpendicular.
  interface/first_person_weapons.c:551-572 ("port:" block, OpenCE's own addition to the matched Xbox code): the hands draw the same shader.
  rasterizer_xbox_models.c:1648-1667 the overlay is skipped while the intensity source's value is exactly 0.

The noise map is a 32x32x32 a8y8 volume (bitmap type 3d texture); the Dreamcast has no 3D textures, so slice z = 0 is written as one ARGB4444 tile.

Layout (little endian): 'DCPS', u16 version 1, u16 reserved,
  f32 intensity_exponent, offset_amount, offset_exponent, damage_exponent (the `map to` power of the driving function),
  f32 perpendicular rgb[3], perpendicular alpha, parallel rgb[3], parallel alpha,
  2 x (f32 period, direction[3], scale)  (primary, secondary),
  32 x 32 x u16 ARGB4444 (the primary noise map's slice 0).
"""
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

MAGIC = b"DCPS"
VERSION = 1
SIDE = 32
HEADER = "<4sHHffff" + "4f" + "4f" + "5f5f"
SIZE = struct.calcsize(HEADER) + SIDE * SIDE * 2
TRANSITION_POWER = {"linear": 1.0, "early": 0.5, "very early": 0.25, "late": 2.0, "very late": 4.0}
SOURCES = ("none", "a out", "b out", "c out", "d out")


class NoShield(Exception):
    pass


def morton_volume(raw, side):
    """The Xbox swizzled 3D layout (x, y, z bits interleaved, x lowest) -> v[x, y, z]."""
    bits = side.bit_length() - 1
    x, y, z = np.meshgrid(*[np.arange(side)] * 3, indexing="ij")
    index = np.zeros_like(x)
    for b in range(bits):
        index |= (((x >> b) & 1) << (3 * b)) | (((y >> b) & 1) << (3 * b + 1)) | (((z >> b) & 1) << (3 * b + 2))
    return raw[index]


def argb4444(alpha, luminance):
    """Alpha = the map's alpha; rgb = the map's luminance. The PVR draws the pass ONE / ONE (rgb only, MODULATE with the vertex colour), and
    shield_vertices already folds OpenCE's SRCALPHA factor (the second map and the intensity) into that vertex colour. The tile used to hold
    luminance x alpha, which counted the primary map's alpha twice (mean rgb 0.2 instead of 0.45): the whole flare came out near 9% of its colour."""
    a = alpha.astype(np.uint16)
    y = luminance.astype(np.uint16) >> 4
    return ((a >> 4) << 12) | (y << 8) | (y << 4) | y


def noise_tile(m, tag):
    bd = tag.node["bitmap data"][0]
    if bd["type"] != "3d texture" or bd["format"] != "a8y8" or (bd["width"], bd["height"], bd["depth"]) != (SIDE, SIDE, SIDE):
        raise NoShield(f"noise map {tag.path}: {bd['type']} {bd['format']} {bd['width']}x{bd['height']}x{bd['depth']}")
    pos = bd["pixel data offset"]
    raw = np.frombuffer(m.data[pos:pos + SIDE ** 3 * 2], np.uint8).reshape(-1, 2)
    vol = morton_volume(raw, SIDE) if bd["flags"] & 8 else raw.reshape(SIDE, SIDE, SIDE, 2)
    tile = vol[:, :, 0]   # [x, y]: the slice z = 0
    return argb4444(tile[..., 1], tile[..., 0]).T   # rows are v (y), columns u (x)


def build(m):
    """shield.bin bytes for the map's cyborg biped, or None when its modifier shader is not the shape the runtime draws."""
    biped = next((t for t in m.tags if t.cls == "bipd" and t.path == "characters\\cyborg\\cyborg"), None)
    if biped is None:
        return None
    n = biped.node
    dep = n["modifier shader"]
    if not dep or dep.tag.cls != "spla":
        return None
    spla = dep.tag.node
    try:
        src = SOURCES.index(spla["intensity source"])
        if src != SOURCES.index(spla["offset source"]) or src < 1 or spla["tint color source"] != "none":
            raise NoShield("intensity / offset source or tint source not the cyborg's")
        funcs = list(n["functions"])
        if src > len(funcs):
            raise NoShield("the intensity source names a function the biped lacks")
        f = funcs[src - 1]
        if (f["function"] != "one" or f["scale function by"] != "a in" or n["a in"] != "recent shield damage" or f["scale period by"] != "none"
                or f["add"] != "none" or f["scale result by"] != "none" or f["wobble magnitude"] or f["square wave threshold"] or f["step count"]
                or f["sawtooth count"] or f["flags"] & 1 or f["bounds mode"] != "clip" or tuple(f["bounds"]) != (0.0, 1.0) or f["scale by"] > 0.0):
            raise NoShield("the driving function is not `one` x recent shield damage")
        power = TRANSITION_POWER[f["map to"]]
        maps = []
        for key in ("primary", "secondary"):
            if spla[f"{key} noise map"].tag.path != spla["primary noise map"].tag.path or not spla[f"{key} animation period"]:
                raise NoShield("the two noise maps differ or a period is 0")
            maps.append((spla[f"{key} animation period"], *spla[f"{key} animation direction"], spla[f"{key} noise map scale"]))
        tile = noise_tile(m, spla["primary noise map"].tag)
    except NoShield as why:
        print(f"shield.bin skipped: {why}")
        return None
    head = struct.pack(HEADER, MAGIC, VERSION, 0, spla["intensity exponent"], spla["offset amount"], spla["offset exponent"], power,
                       *spla["perpendicular tint color"], spla["perpendicular brightness"], *spla["parallel tint color"], spla["parallel brightness"],
                       *maps[0], *maps[1])
    blob = head + np.ascontiguousarray(tile, "<u2").tobytes()
    assert len(blob) == SIZE
    return blob


def parse(blob):
    """The dict build() wrote (tests, tools)."""
    if len(blob) != SIZE or blob[:4] != MAGIC:
        raise ValueError("not a shield.bin")
    v = struct.unpack_from(HEADER, blob)
    return dict(version=v[1], intensity_exponent=v[3], offset_amount=v[4], offset_exponent=v[5], damage_exponent=v[6],
                perpendicular=v[7:11], parallel=v[11:15], primary=v[15:20], secondary=v[20:25],
                tile=np.frombuffer(blob, "<u2", SIDE * SIDE, struct.calcsize(HEADER)).reshape(SIDE, SIDE))


if __name__ == "__main__":
    import halotags as ht
    name = sys.argv[sys.argv.index("--map") + 1] if "--map" in sys.argv else "a10"
    out = build(ht.load_map(name))
    print("none" if out is None else f"{len(out)} bytes: {parse(out)}")
