#!/usr/bin/env python3
r"""A Halo 2 weapon's world model as a Dreamcast model row (DCMD) and its textures, for the first person view and the pickup of a multiplayer map (#530).

  python tools/assets/h2_weapon_model.py <halo 2 map> battle_rifle [--into <folder with models.pak and bitmaps.pak>] [--max-side 256] [--limit 36]

What it makes, for one weapon (WEAPONS below names the weapons; every other number is read from the map):
  the model row   one DCMD (convert_models.py layout, version 2): the weapon's own nodes (the world model's: gun, magazine, ophandle, safety ...), one part per
                  distinct texture and kind, two levels of detail. Level 0 is the first person and held model (a cut of the world model's top level), level 1 the pickup
                  and distant model (the disc's own low level). Positions, texture coordinates, normals, nodes and weights are the disc's, untouched: the cuts are lists of
                  corners ([section, vertex] of the shipped model, tools/assets/data/h2_weapons/<weapon>_cut.json and _low.json), so a cut never makes a vertex.
  the textures    one base map per distinct shader, with the shader's bump map baked in as relief (bake(): a fixed light, the same for every weapon), VQ coded at its own
                  size capped to --max-side.
  the counter     when the weapon has an ammo counter: the digit shaders ("tens", "ones") are numeric shaders (convert_models flags bit 1, limit in bits 8..15, digit
                  position in the permutation field), their base bitmap tag is the plate of ten digit bitmaps (data index = digit, 16 bit twiddled, 2 KB each) that the
                  game already swaps per draw (src/level.c numeric_entry). The digit of the tens is position 1, the ones position 0, the limit is the magazine size.

Markers: the first person row carries the barrel point (the disc's primary_trigger, named
"primary trigger" for the game); the hand points are not made.
Not made here: the first person parts a world model lacks, normal maps. Tags are synthetic
(MODEL_TAG_BASE + 2 x weapon number, BITMAP_TAG_BASE + 64 x weapon number, ANIM_TAG_BASE + weapon number), far above any Halo CE tag index of a map. Nothing writes into a map's folder unless --into names it."""
import json
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import h2map  # noqa: E402
import h2_chief as hc  # noqa: E402
import h2_blade_glow  # noqa: E402
import h2_shader_roles as roles  # noqa: E402

BS = chr(92)
MODEL_TAG_BASE = 0x00F80000   # below 0x20000000: the pak keys of devices (0x20000000 |), first person hands (0x40000000 |) and graphs (0x80000000 |) are a tag with a bit set
BITMAP_TAG_BASE = 0x00F90000
ANIM_TAG_BASE = 0x00FA0000
WEAPON_TAG_BASE = 0x00FB0000   # the weapon's own tag (weapons.bin record tag; a pickup names the weapon by it)
DATA = HERE / "data" / "h2_weapons"
DIGIT_SIDE = 32
METER_W, METER_H = 64, 16   # a meter frame (meter_entries): 2 KB at 16 bit
LIGHT = np.array([0.55, -0.45, 0.70])   # the relief light, fixed for every weapon
LIGHT = LIGHT / np.linalg.norm(LIGHT)
STOCK = ("default_", "color_", "linear_corner_fade", "flat_generic", "smooth", "noise", "alpha_")
KIND_OPAQUE, KIND_ALPHA, KIND_ADDITIVE = 0, 1, 2
FLAG_NUMERIC = 2   # convert_models.py shader flags bit 1

WEAPONS = {   # number: the weapon's place in the synthetic tags
    "battle_rifle": dict(number=0, model=BS.join(("objects", "weapons", "rifle", "battle_rifle", "battle_rifle")), whole=True,   # the disc's levels whole (decision 2026-12-11, #565: the cut looked bad)
                         counter=dict(plate=BS.join(("objects", "weapons", "rifle", "battle_rifle", "bitmaps", "numbers_plate")), digits={"tens": 1, "ones": 0})),
    "magnum": dict(number=1, model=BS.join(("objects", "weapons", "pistol", "magnum", "magnum"))),   # no ammo counter: its model has no digit shaders
    "smg": dict(number=2, model=BS.join(("objects", "weapons", "rifle", "smg", "smg"))),             # no ammo counter either
    "shotgun": dict(number=3, model=BS.join(("objects", "weapons", "rifle", "shotgun", "shotgun"))),
    "sniper_rifle": dict(number=4, model=BS.join(("objects", "weapons", "rifle", "sniper_rifle", "sniper_rifle"))),
    "plasma_rifle": dict(number=5, model=BS.join(("objects", "weapons", "rifle", "plasma_rifle", "plasma_rifle"))),
    "needler": dict(number=6, model=BS.join(("objects", "weapons", "pistol", "needler", "needler"))),
    "plasma_pistol": dict(number=7, model=BS.join(("objects", "weapons", "pistol", "plasma_pistol", "plasma_pistol"))),
    "covenant_carbine": dict(number=8, model=BS.join(("objects", "weapons", "rifle", "covenant_carbine", "covenant_carbine"))),
    "rocket_launcher": dict(number=9, model=BS.join(("objects", "weapons", "support_high", "rocket_launcher", "rocket_launcher"))),
    "beam_rifle": dict(number=10, model=BS.join(("objects", "weapons", "rifle", "beam_rifle", "beam_rifle"))),
    "energy_sword": dict(number=11,
                         model=BS.join(("objects", "weapons", "melee", "energy_blade",
                                        "energy_blade")),
                         glow=True),   # the blade_on glow (h2_blade_glow.py)
}


class WeaponModelError(ValueError):
    pass


def leaf(name: str) -> str:
    return name.split(BS)[-1]


MUZZLE_MARKER = "primary_trigger"        # the disc's name of the barrel point
MUZZLE_RUNTIME = "primary trigger"       # the name the game looks the muzzle up by
MARKER_ROW = struct.Struct("<32shBB4f3f4x")   # convert_models.py marker row, 68 B
MARKER_ALWAYS = 0xFF                     # marker region and permutation: always present


def muzzle_marker(mp, model_path: str) -> tuple:
    """-> (marker section bytes, count): the world model's barrel point under the name the game
    looks the muzzle up by, or nothing when the model has none."""
    found = h2_blade_glow.markers(mp, model_path, MUZZLE_MARKER)
    if not found:
        return b"", 0
    node, position, rotation = found[0]
    row = MARKER_ROW.pack(MUZZLE_RUNTIME.encode("latin-1"), node, MARKER_ALWAYS, MARKER_ALWAYS,
                          *hc.stored(rotation), *[float(x) for x in position])
    return row, 1


# ---------------------------------------------------------------------------------------------------- textures
def pick(mp, shader: str) -> tuple:
    """-> (base bitmap name, bump bitmap name or None). The shader role's base, or, when the role took a bump map for the base, the first bitmap that is none of
    the stock, bump, mask, illumination or alpha maps and carries the same name."""
    info = roles.role(mp, shader)
    names = [n for n in info["bitmaps"] if n]
    base = info["base"]
    if not base or "bump" in leaf(base).lower():
        want = leaf(base).lower().replace("_bump_active_camo", "").replace("_bump", "") if base else None
        cands = [n for n in names if "bump" not in leaf(n).lower() and not leaf(n).lower().startswith(STOCK)
                 and not leaf(n).lower().endswith(("_illum", "_mask", "_alpha"))]
        exact = [n for n in cands if leaf(n).lower() == want]
        base = (exact or cands or [None])[0]
    stem = leaf(base).lower() if base else ""
    bumps = [n for n in names if leaf(n).lower().endswith("_bump")]
    bump = next((n for n in bumps if leaf(n).lower() == stem + "_bump"), bumps[0] if bumps else None)
    return base, bump


def bake(base_img, bump_img):
    """the bump map's relief in the base map's colour: lit from LIGHT, shadowed 1.25 deeper than it is brightened"""
    b = np.asarray(base_img.convert("RGBA")).astype(np.float64) / 255.0
    n = np.asarray(bump_img.convert("RGB").resize(base_img.size, Image.BILINEAR)).astype(np.float64) / 127.5 - 1.0
    n /= np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-6)
    d = n @ LIGHT - LIGHT[2]
    g = 1.0 + 1.25 * np.minimum(d, 0.0) + 0.5 * np.maximum(d, 0.0)
    b[..., :3] = np.clip(b[..., :3] * g[..., None], 0.0, 1.0)
    return Image.fromarray(np.rint(b * 255).astype(np.uint8), "RGBA")


PLASMA = "plasma_mask_offset"   # the energy sword's blade: bitmaps noise, noise, offset, mask (h2map.shader_bitmaps order)


def plasma_tint(mp, shader: str) -> tuple:
    """the brightest colour constant of a plasma or meter shader's postprocess row (block +0x0C, a 4 B word each, B G R A in memory; HYPOTHESIS by the sword's: cyan 91 255 255,
    with a dark violet 21 6 26 and black; the carbine meter's: green 15 255 99) -> (r, g, b) in 0..1"""
    n, po = mp.block(mp.tag_offset("shad", shader), 0x20)
    cn, co = mp.block(po, 0x0C) if n else (0, 0)
    words = [mp.m[co + 4 * i:co + 4 * i + 3] for i in range(cn)]
    if not words:
        raise WeaponModelError(f"{shader}: no colour constant")
    b, g, r = max(words, key=sum)
    return r / 255.0, g / 255.0, b / 255.0


def plasma_picture(mp, shader: str, max_side: int) -> dict:
    """a plasma shader as one additive map: its mask (the glow's shape, alpha its strength)
    times the shader's tint: the still look, drawn when the
    game cannot make the moving one from the plasma record (plasma_record)."""
    base = next(n for n in mp.shader_bitmaps(shader) if leaf(n).lower().endswith("_mask"))
    m = np.asarray(mp.bitmap(base).convert("RGBA")).astype(np.float64) / 255.0
    rgb = m[..., :3] * m[..., 3:4] * np.array(plasma_tint(mp, shader))
    img = Image.fromarray(np.rint(np.dstack([rgb, np.ones(rgb.shape[:2])]) * 255).astype(np.uint8), "RGBA")
    if max(img.size) > max_side:
        k = max_side / max(img.size)
        img = img.resize((max(1, round(img.width * k)), max(1, round(img.height * k))), Image.LANCZOS)
    return dict(image=img, kind=KIND_ADDITIVE, base=base, bump=None)


# Shader flags bit 25 (src/level.c MODEL_SHADER_PLASMA): a Halo 2 plasma blade. On a row with a
# base map, a blade part: the game draws it with the texture it makes each frame from the
# plasma record (the base map is the look when it cannot). On a part-less row (base
# 0xFFFFFFFF), the plasma record itself, at permutation x 32 bytes into the model row.
FLAG_PLASMA = 1 << 25
FLAG_GLOW = 1 << 26   # a part-less row: the glow record (h2_blade_glow.py), permutation x 32
NO_BITMAP = 0xFFFFFFFF
# Halo 2 periodic function types, in OpenCE math/periodic_functions.c order
PERIODIC_COSINE = 2
PERIODIC_SLIDE = 6    # the wrapping slide
PERIODIC_JITTER = 9
# The texture the game makes: u along the blade, the mask's own aspect, both powers of two
PLASMA_W, PLASMA_H = 128, 32
PLASMA_MAGIC = b"BLDP"
PLASMA_VERSION = 2
PLASMA_HEAD = 64                  # header bytes; the tables and planes follow, 32 B aligned
PLASMA_LEVEL_AT = 44              # the header's u8 first noise level
PLASMA_RIDGE = 256                # line strength by |A - B| x 255, 0..PLASMA_STEPS
PLASMA_STEPS = 32                 # a 5 bit multiply of the 565 colour (src/blade_plasma_kernel.h)
PLASMA_VIOLET_STEPS = 32          # the edge colour by (255 - mask alpha) / 8
PLASMA_COLOURS = 4                # colour constants read: jackal weight, noise weight, glow, edge


def plasma_colours(mp, shader: str) -> list:
    """the plasma shader's first four colour constants (postprocess block +0x0C, B G R A in
    memory) as (r, g, b, a) in 0..255. Template remaps (stem +172, HYPOTHESIS): colour 0 blue
    weighs the jackal noise against 0.5, colour 1 alpha the first noise against the offset map
    (animated by parameter 2), colour 2 is the glow, colour 3 the edge outside the mask."""
    n, po = mp.block(mp.tag_offset("shad", shader), 0x20)
    cn, co = mp.block(po, 0x0C) if n else (0, 0)
    if cn < PLASMA_COLOURS:
        raise WeaponModelError(f"{shader}: {cn} colour constants, the plasma reads "
                               f"{PLASMA_COLOURS}")
    out = []
    for i in range(PLASMA_COLOURS):
        b, g, r, a = mp.m[co + 4 * i:co + 4 * i + 4]
        out.append((r, g, b, a))
    return out


def plasma_overlay(mp, shader: str, param: int) -> list:
    """[(slot, period s, function blob, overlay)] of animated parameter `param`.

    Postprocess (shad +0x20, 0x7C) blocks: +0x3C overlays, 20 B: input name, range name, f32
    period s, function data (u32 size, u32 address); +0x44 overlay refs, u16 overlay, u16
    transform slot; +0x4C animated parameters, u8 first ref, u8 count x 2."""
    m = mp.m
    n, po = mp.block(mp.tag_offset("shad", shader), 0x20)
    if not n:
        raise WeaponModelError(f"{shader}: no postprocess block")
    on, oo = mp.block(po, 0x3C)
    rn, ro = mp.block(po, 0x44)
    an, ao = mp.block(po, 0x4C)
    if param >= an:
        raise WeaponModelError(f"{shader}: no animated parameter {param}")
    first, count = m[ao + 2 * param], m[ao + 2 * param + 1] >> 1
    out = []
    for r in range(first, min(first + count, rn)):
        ov, slot = struct.unpack_from("<HH", m, ro + 4 * r)
        if ov >= on:
            continue
        period, size, addr = struct.unpack_from("<fII", m, oo + 0x14 * ov + 8)
        out.append((slot, period, m[mp.off(addr):mp.off(addr) + size], ov))
    return out


def plasma_scroll(mp, shader: str, param: int = 0) -> tuple:
    """the motion of the plasma shader's noise map `param` (0 energy_blade_noise1, 1
    jackal_shield_noise on the sword), read from the shader tag -> (u rate, v rate, u function,
    v function): a slide moves rate tiles a second (the sign is the direction), a jitter
    wobbles over one tile at rate cycles a second (src/blade_plasma.c plasma_offset).

    Slot 4 moves u, slot 5 v (HYPOTHESIS, the slot names are Assembly's shad enum; the stem's
    remapping bytes tie parameter p to bitmap p).

    Function blob (Halo 2 decomp src/unknown_13b390.cpp:35-45, 182-193): u8 type (1 constant,
    3 periodic), u8 flags, u8 function[2], f32 lo, hi, 8 B unused, then f32 frequency, phase,
    min, max; the value is lo + (hi - lo) x (min + (max - min) x f(frequency x t / period +
    phase)), with t / period the input (HYPOTHESIS: the overlay caller is not in the decomp).
    Anything else is refused: no motion is guessed."""
    motion = {}
    for slot, period, f, ov in plasma_overlay(mp, shader, param):
        if slot not in (4, 5):
            continue
        if len(f) < 28:
            raise WeaponModelError(f"{shader}: overlay {ov} function of {len(f)} B")
        kind, flags, fn = f[0], f[1], f[2]
        lo, hi = struct.unpack_from("<2f", f, 4)
        if kind == 1 and lo == 0.0 and hi == 0.0:   # a constant 0: no motion on this axis
            motion[slot] = (0.0, PERIODIC_SLIDE)
            continue
        if kind != 3 or flags or len(f) < 36 or period <= 0.0:
            raise WeaponModelError(f"{shader}: overlay {ov} (slot {slot}) is function type "
                                   f"{kind} flags {flags}: only a periodic slide or jitter is read")
        freq, phase, fmin, fmax = struct.unpack_from("<4f", f, 20)
        if lo != 0.0 or abs(hi) != 1.0 or phase != 0.0 or fmin != 0.0 or fmax != 1.0:
            raise WeaponModelError(f"{shader}: overlay {ov} bounds {lo}..{hi}, phase {phase}, "
                                   f"range {fmin}..{fmax}: only 0..+-1 over one whole cycle "
                                   "is read")
        if fn == PERIODIC_SLIDE:
            motion[slot] = (hi * freq / period, fn)
        elif fn == PERIODIC_JITTER and hi == 1.0:
            motion[slot] = (freq / period, fn)
        else:
            raise WeaponModelError(f"{shader}: overlay {ov} periodic function {fn}: only slide (6) "
                                   "and jitter (9, rising) are read")
    if set(motion) != {4, 5}:
        raise WeaponModelError(f"{shader}: animated parameter {param} moves slots "
                               f"{sorted(motion)}, not u and v (4, 5)")
    return motion[4][0], motion[5][0], motion[4][1], motion[5][1]


def plasma_cosine(mp, shader: str) -> tuple:
    """animated parameter 2, the first noise's weight against the offset map: a cosine from lo
    to hi -> (lo, hi, cycles a second). OpenCE math/periodic_functions.c:438-440, 494-503: the
    cosine table is cos(2 pi x) scaled to 0..1, so the weight is lo + (hi - lo) x
    (1 + cos(2 pi x rate x t)) / 2. Anything but a whole-range cosine is refused."""
    rows = plasma_overlay(mp, shader, 2)
    if len(rows) != 1:
        raise WeaponModelError(f"{shader}: parameter 2 has {len(rows)} overlays, "
                               "the plasma reads one")
    _slot, period, f, ov = rows[0]
    if len(f) < 36 or f[0] != 3 or f[1] or f[2] != PERIODIC_COSINE or period <= 0.0:
        raise WeaponModelError(f"{shader}: overlay {ov} is not a periodic cosine")
    lo, hi = struct.unpack_from("<2f", f, 4)
    freq, phase, fmin, fmax = struct.unpack_from("<4f", f, 20)
    if phase != 0.0 or fmin != 0.0 or fmax != 1.0 or not 0.0 <= lo <= 1.0 or not 0.0 <= hi <= 1.0:
        raise WeaponModelError(f"{shader}: overlay {ov} cosine {lo}..{hi}, phase {phase}, "
                               f"range {fmin}..{fmax}: only 0..1 bounds over a whole cycle "
                               "are read")
    return lo, hi, freq / period


def plasma_plane(img, channel: int) -> np.ndarray:
    """one channel of a map resampled to the made texture's grid, 0..255"""
    grid = img.convert("RGBA").resize((PLASMA_W, PLASMA_H), Image.BOX)
    return np.asarray(grid)[..., channel].astype(np.uint8)


def rgb565(r, g, b) -> np.ndarray:
    r, g, b = (np.asarray(c, np.uint16) for c in (r, g, b))
    return (r << 11) | (g << 5) | b


def plasma_ridge() -> np.ndarray:
    """the line strength by |d| x 255 (d = A - B, already times 1 - mask alpha), 0..PLASMA_STEPS.
    Pixel program stages 3-5 (decoded from transparent\\plasma_mask_offset, LIKELY; Halo 1's
    plasma, OpenCE rasterizer/xbox/rasterizer_xbox_plasma_energy.c:340-346, has the same
    ridge): r = (1 - 2|d|)^2, r = (2r - 1)^2 where r >= 0.5 else 0, g = r (2 - r)."""
    d = np.arange(PLASMA_RIDGE) / 255.0
    r = np.clip(1.0 - 2.0 * d, 0.0, 1.0) ** 2
    r = np.where(r >= 0.5, (2.0 * r - 1.0) ** 2, 0.0)
    return np.rint(r * (2.0 - r) * PLASMA_STEPS).astype(np.uint8)


def plasma_edge(edge) -> tuple:
    """the edge colour (565) by (255 - mask alpha) / 8, and its largest value per channel"""
    keep = (np.arange(PLASMA_VIOLET_STEPS) * 8 + 4) / 255.0
    chans = [np.rint(keep * edge[k] / 255.0 * top).astype(np.int64)
             for k, top in enumerate((31, 63, 31))]
    return rgb565(*chans), tuple(int(c.max()) for c in chans)


def plasma_glow(mask: np.ndarray, glow, room) -> np.ndarray:
    """the mask's colour x the glow colour (565), each channel kept under 565 white less the
    edge colour's largest, so glow + edge never carries into the next channel"""
    chans = [np.minimum(np.rint(mask[..., k] / 255.0 * glow[k] / 255.0 * top), top - room[k])
             for k, top in enumerate((31, 63, 31))]
    return rgb565(*(c.astype(np.int64) for c in chans))


def plasma_record(mp, shader: str) -> dict:
    """everything the game needs to make the blade texture each frame (src/blade_plasma.h):

      header   'BLDP', u16 version, width, height, jackal weight (0..256), f32 rates (noise 1
               u, v, noise 2 u, v), u8 functions (same order), f32 cosine lo, hi, cycles a
               second, u8 the first noise's alpha (one level: the program reads only its
               alpha, and a DXT1 map has none, so it is 255)
      ridge    256 B, the line strength (plasma_ridge)
      edge     32 x u16, the edge colour (plasma_edge)
      planes   width x height each: the alpha of noise 2 and of the offset map, 255 - the
               mask's alpha (u8), then the glow (u16, plasma_glow)

    The four maps are the shader's bitmaps 0..3 (template remaps 0..3 at stem +156, CONFIRMED),
    each resampled to the width x height grid over one tile."""
    names = mp.shader_bitmaps(shader)
    if len(names) < 4 or not all(names[:4]):
        raise WeaponModelError(f"{shader}: the plasma reads four bitmaps, the shader has {names}")
    noise1, noise2, offset, mask = (mp.bitmap(n) for n in names[:4])
    jackal, weight, glow, edge = plasma_colours(mp, shader)
    lo, hi, cycles = plasma_cosine(mp, shader)
    rates, fns = [], []
    for param in (0, 1):
        su, sv, fu, fv = plasma_scroll(mp, shader, param)
        rates += [su, sv]
        fns += [fu, fv]
    m = np.asarray(mask.convert("RGBA").resize((PLASMA_W, PLASMA_H), Image.BOX)).astype(np.float64)
    keep = (255 - m[..., 3]).astype(np.uint8)
    edges, room = plasma_edge(edge)
    head = bytearray(PLASMA_HEAD)
    level = plasma_plane(noise1, 3)
    if level.min() != level.max():
        raise WeaponModelError(f"{shader}: the first noise's alpha is not one level")
    struct.pack_into("<4s4H4f4B3fB", head, 0, PLASMA_MAGIC, PLASMA_VERSION, PLASMA_W, PLASMA_H,
                     round(jackal[2] / 255.0 * 256), *rates, *fns, lo, hi, cycles,
                     int(level[0, 0]))
    planes = [plasma_plane(noise2, 3), plasma_plane(offset, 3), keep]
    blob = (bytes(head) + plasma_ridge().tobytes() + edges.astype("<u2").tobytes()
            + b"".join(p.tobytes() for p in planes)
            + plasma_glow(m, glow, room).astype("<u2").tobytes())
    return dict(blob=blob, weight=weight[3], cosine=(lo, hi, cycles), rates=rates, functions=fns)


def plasma_offset(t: float, rate: float, fn: int) -> float:
    """one axis of a noise's offset at time t (s), in tiles: a slide wraps, a jitter (OpenCE
    math/periodic_functions.c:467-476, scaled to 0..1 by the table's range) lies over one tile"""
    x = t * rate
    if fn != PERIODIC_JITTER:
        return x % 1.0
    x %= 28.0
    a = np.cos(x * 0.89759791) * np.cos(x * 25.132742)
    b = np.cos(x * 43.9823) * np.sin(x * 1.5707964)
    r = (a + b) * 0.5 + np.sin(x * 3.1415927) * np.cos(x * 6.2831855)
    return float(np.clip((r + 1.8535528) / 3.6323037, 0.0, 1.0))


def plasma_frame(blob: bytes, t: float) -> tuple:
    """the frame inputs at time t (s): the noise weight (0..256) and the second noise's texel
    shifts (u, v)"""
    _magic, _ver, w, h, _wb = struct.unpack_from("<4s4H", blob, 0)
    rates = struct.unpack_from("<4f", blob, 12)
    lo, hi, cycles = struct.unpack_from("<3f", blob, 32)
    weight = lo + (hi - lo) * 0.5 * (1.0 + np.cos(2.0 * np.pi * cycles * t))
    shifts = [int(plasma_offset(t, rates[i], blob[28 + i]) * (w, h)[i % 2]) for i in (2, 3)]
    return int(weight * 256.0 + 0.5), shifts


def plasma_make(blob: bytes, k: int, shifts) -> np.ndarray:
    """the texture the game makes from a plasma record for one frame's inputs (plasma_frame),
    565 -> (h, w) uint16: the reference src/blade_plasma_kernel.h matches
    (tests/test_blade_plasma.py)"""
    _magic, _ver, w, h, wb = struct.unpack_from("<4s4H", blob, 0)
    n1 = blob[PLASMA_LEVEL_AT]
    at = PLASMA_HEAD
    ridge = np.frombuffer(blob, np.uint8, PLASMA_RIDGE, at)
    edges = np.frombuffer(blob, "<u2", PLASMA_VIOLET_STEPS, at + PLASMA_RIDGE)
    at += PLASMA_RIDGE + 2 * PLASMA_VIOLET_STEPS
    n2, off, keep = (np.frombuffer(blob, np.uint8, w * h, at + k * w * h)
                     .reshape(h, w).astype(np.int64) for k in range(3))
    glow = np.frombuffer(blob, "<u2", w * h, at + 3 * w * h).reshape(h, w).astype(np.int64)
    n2 = np.roll(n2, (-shifts[1], -shifts[0]), (0, 1))   # texel (x, y) reads (x + su, y + sv)
    a = (k * n1 + (256 - k) * off) >> 8
    b = (wb * n2 + (256 - wb) * 128) >> 8
    d = (np.abs(a - b) * keep) >> 8
    g = ridge[d].astype(np.int64)
    out = (((glow & 0xF81F) * g >> 5) & 0xF81F) | (((glow & 0x07E0) * g >> 5) & 0x07E0)
    return (out + edges[keep >> 3]).astype(np.uint16)


def shader_picture(mp, shader: str, max_side: int) -> dict:
    """-> dict(image RGBA, kind, base name, bump name): one shader's baked base map and the model shader kind of it"""
    if roles.template_name(mp, shader) == PLASMA:
        return plasma_picture(mp, shader, max_side)
    base, bump = pick(mp, shader)
    if not base:
        raise WeaponModelError(f"{shader}: no base bitmap")
    info = roles.role(mp, shader)
    img = mp.bitmap(base).convert("RGBA")
    alpha = info["kind"] != roles.OPAQUE or "alpha" in info["template"]   # a decal's alpha is its cut-out; an opaque base's alpha is its specular
    if bump:
        img = bake(img, mp.bitmap(bump))
    if max(img.size) > max_side:
        k = max_side / max(img.size)
        img = img.resize((max(1, round(img.width * k)), max(1, round(img.height * k))), Image.LANCZOS)
    return dict(image=img if alpha else img.convert("RGB").convert("RGBA"), kind=KIND_ALPHA if alpha else KIND_OPAQUE, base=base, bump=bump)


def digit_entries(cbm, mp, plate: str) -> list:
    """the plate's ten digit bitmaps -> bitmap pak rows (data index, ow, oh, side, height, fmt, flags, mips, blob): 16 bit 565 twiddled, no mips"""
    rows = []
    for i in range(10):
        img = mp.bitmap(plate, i).convert("RGB").resize((DIGIT_SIDE, DIGIT_SIDE), Image.LANCZOS).convert("RGBA")
        blob = cbm.raw_encode([cbm.pack_pixels(np.asarray(img), cbm.FMT_565)])
        rows.append((i, DIGIT_SIDE, DIGIT_SIDE, DIGIT_SIDE, 0, cbm.FMT_565, cbm.F_TWIDDLE, 1, blob))
    return rows


def meter_entries(cbm, mp, shader: str, limit: int) -> list:
    """a meter shader (the carbine's ammo bar) as limit + 1 additive frames, frame k = k rounds of limit: the numeric counter path picks it (src/level.c numeric_entry, digit 0,
    counter = rounds loaded). HYPOTHESIS, the Halo 2 meter read off its two maps: the glow map's alpha is a stepped gradient along the bar (255 at one end, 0 at the other), a texel is
    lit where that gradient is below the fill (k / limit), its shape the plain map's alpha, its colour the shader's brightest colour constant (the carbine's: green 15 255 99); an
    unlit texel draws nothing."""
    if limit + 1 == 8 or limit >= 255:
        raise WeaponModelError(f"{shader}: a meter of {limit} rounds reads as the compass (8 frames) or the countdown (limit 255) in numeric_entry")
    illum, plain = mp.shader_bitmaps(shader)[:2]
    def small(name):
        return np.asarray(mp.bitmap(name).convert("RGBA").resize((METER_W, METER_H), Image.LANCZOS)).astype(np.float64) / 255.0
    grad, shape = small(illum)[..., 3], small(plain)[..., 3] * small(illum)[..., 0]
    tint = np.array(plasma_tint(mp, shader))
    rows = []
    for k in range(limit + 1):
        lit = (grad < k / limit).astype(np.float64)
        rgb = (shape * lit)[..., None] * tint
        img = np.rint(np.dstack([rgb, np.ones(grad.shape)]) * 255).astype(np.uint8)
        rows.append((k, METER_W, METER_H, METER_W, METER_H, cbm.FMT_565, cbm.F_TWIDDLE, 1, cbm.twiddled_bytes(cbm.pack_pixels(img, cbm.FMT_565))))
    return rows


GAUGE_LEVEL = 0.5   # a battery gun's gauge (heat, charge) has no counter the engine reads: drawn at this constant share of its glow


def gauge_picture(mp, shader: str) -> dict:
    """a battery gun's meter (the plasma guns' heat gauge, no magazine) as one additive 64 x 16 picture: the meter's shape (meter_entries' plain alpha x glow red) in its
    shader colour at GAUGE_LEVEL; it does not follow the heat. Plain, the gauge's bitmap is white in every colour channel and drew a solid white patch."""
    illum, plain = mp.shader_bitmaps(shader)[:2]
    def small(name):
        return np.asarray(mp.bitmap(name).convert("RGBA").resize((METER_W, METER_H), Image.LANCZOS)).astype(np.float64) / 255.0
    shape = small(plain)[..., 3] * small(illum)[..., 0]
    rgb = shape[..., None] * np.array(plasma_tint(mp, shader)) * GAUGE_LEVEL
    img = Image.fromarray(np.rint(np.dstack([rgb, np.ones(shape.shape)]) * 255).astype(np.uint8), "RGBA")
    return dict(image=img, kind=KIND_ADDITIVE, base=illum, bump=None)


# ---------------------------------------------------------------------------------------------------- geometry
def load_cut(path: Path) -> dict:
    cut = json.loads(Path(path).read_text(encoding="utf-8"))
    if not {"nodes", "materials", "triangles"} <= set(cut):
        raise WeaponModelError(f"{path}: not a corner cut")
    return cut


def level_cut(rm: dict, sections: list) -> dict:
    """a corner cut that keeps every triangle of the given sections of the disc model (one level of detail): the cut of a weapon that has no authored cut file"""
    tris = [[[s, int(a)], [s, int(b)], [s, int(c)], int(m)] for s in sections
            for (a, b, c), m in zip(rm["sections"][s]["triangles"], rm["sections"][s]["materials"])]
    return dict(nodes=[nd["name"] for nd in rm["nodes"]], materials=[leaf(x) for x in rm["materials"]], triangles=tris)


def default_cuts(rm: dict) -> tuple:
    """(first person cut, pickup cut) for a weapon with no authored files: the disc's most detailed level and its least detailed one, each the section that level
    names in every region's first permutation (the sword's blade and handle, the needler's needles and body are regions of their own; the sword's second blade
    permutation, noblade, is the spent sword)"""
    def level(lod):
        return sorted({r["permutations"][0]["sections"][lod] for r in rm["regions"] if r["permutations"]} - {-1})
    return level_cut(rm, level(5)), level_cut(rm, level(0))


def level_parts(rm: dict, cut: dict, shader_of: dict) -> list:
    """The cut's triangles grouped by shader id -> [(shader id, vertex dict, triangles (n, 3) of part-local indices)]. A vertex is one (section, index) corner."""
    groups = {}
    for corners_a, corners_b, corners_c, material in cut["triangles"]:
        groups.setdefault(shader_of[material], []).append((tuple(corners_a), tuple(corners_b), tuple(corners_c)))
    parts = []
    for sh in sorted(groups):
        order, index = [], {}
        tris = []
        for tri in groups[sh]:
            for c in tri:
                if c not in index:
                    index[c] = len(order)
                    order.append(c)
            tris.append([index[c] for c in tri])
        sec = rm["sections"]
        pos = np.array([sec[s]["positions"][i] for s, i in order], np.float64)
        uv = np.array([sec[s]["uvs"][i] for s, i in order], np.float64)
        nrm = np.array([sec[s]["normals"][i] for s, i in order], np.float64)
        bones = np.array([sec[s]["bones"][i] for s, i in order])
        weights = np.array([sec[s]["weights"][i] for s, i in order], np.float64)
        parts.append((sh, dict(positions=pos, uvs=uv, normals=nrm, bones=bones, weights=weights), np.array(tris, np.int64)))
    return parts


# ---------------------------------------------------------------------------------------------------- the build
def tags_of(key: str) -> dict:
    """the synthetic tags of one weapon: its first person model, its pickup model, and the first person animation graph"""
    n = WEAPONS[key]["number"]
    return dict(weapon=WEAPON_TAG_BASE + n, fp_model=MODEL_TAG_BASE + 2 * n, world_model=MODEL_TAG_BASE + 2 * n + 1, anims=ANIM_TAG_BASE + n)


def plasma_of(mp, shader: str, have) -> dict:
    """the plasma record of a blade shader; refused when another blade shader of the weapon made a
    different one (the game keeps one record a map)"""
    record = plasma_record(mp, shader)
    if have and have["blob"] != record["blob"]:
        raise WeaponModelError(f"{shader}: its plasma record differs from the weapon's other blade")
    return record


def add_plasma_record(blob: bytearray, row_at: int, record: bytes) -> bytearray:
    """a record (plasma or glow) appended to a model row, 32 B aligned, its offset / 32 in the
    record row's permutation field"""
    blob += b"\0" * (-len(blob) % 32)
    if len(blob) // 32 > 0xFFFF:
        raise WeaponModelError("the model row is too long for the record's offset")
    struct.pack_into("<H", blob, row_at + 4, len(blob) // 32)
    return blob + record


def build(mp: h2map.H2Map, key: str, max_side: int = 256, limit: int | None = None, cut=None, low=None, encode: bool = True) -> dict:
    """-> dict(fp, world, tags, textures {bitmap tag: [pak rows]}, report). fp / world: the model rows (the cut for first person and held, the disc's low level for
    pickups). cut / low: the corner cut dicts (default: tools/assets/data/h2_weapons/<key>_cut.json / _low.json, or the disc's most and least detailed levels whole when the weapon has no such file). encode False skips the texture coding (the tags and rows
    do not depend on it): the models step needs only those."""
    import convert_models as cm
    import convert_bitmaps as cbm
    spec = WEAPONS[key]
    rm = mp.render_model(spec["model"])
    if not (cut or low) and (spec.get("whole") or not (DATA / f"{key}_cut.json").exists()):   # whole, or no authored files (tools/assets/data/h2_weapons): the disc's own levels
        cut, low = default_cuts(rm)
    cut = cut or load_cut(DATA / f"{key}_cut.json")
    low = low or load_cut(DATA / f"{key}_low.json")
    import h2_pickup_prims   # #562: a pickup built from simple shapes where the disc's low level is a card stand-in that draws badly
    prim = h2_pickup_prims.pickup(rm, key)
    if prim:
        rm, low = prim
    names = [nd["name"] for nd in rm["nodes"]]
    for c in (cut, low):
        if c["nodes"] != names:
            raise WeaponModelError(f"{key}: the cut's nodes {c['nodes']} are not the model's {names}")
    used = sorted({t[3] for c in (cut, low) for t in c["triangles"]})
    counter = spec.get("counter")
    digits = counter["digits"] if counter else {}
    number = spec["number"]
    tags = tags_of(key)
    next_bitmap = BITMAP_TAG_BASE + number * 64
    textures, shader_rows, shader_of, picture_of = {}, [], {}, {}
    plasma = None        # the blade's plasma record (plasma_record), one a weapon
    plate_tag = None
    if counter:
        plate_tag = next_bitmap
        next_bitmap += 1
        if encode:
            textures[plate_tag] = digit_entries(cbm, mp, counter["plate"])
    for mi in used:
        shader = rm["materials"][mi]
        name = leaf(shader)
        if name in digits:   # a numeric shader: additive digits from the plate, the digit position in the permutation field
            if not limit:
                raise WeaponModelError(f"{key}: the counter needs the magazine size (--limit)")
            row = (plate_tag, KIND_ADDITIVE, digits[name], FLAG_NUMERIC | ((int(limit) & 255) << 8))
        elif limit and roles.template_name(mp, shader).startswith("meter"):   # an ammo bar: its fill frames on the numeric path, digit 0. A battery gun's meter (heat, charge) has no
            if shader not in picture_of:                                       # magazine to read: it is gauge_picture below
                picture_of[shader] = dict(tag=next_bitmap, base=shader, bump=None, kind=KIND_ADDITIVE)
                next_bitmap += 1
                if encode:
                    textures[picture_of[shader]["tag"]] = meter_entries(cbm, mp, shader, int(limit))
            row = (picture_of[shader]["tag"], KIND_ADDITIVE, 0, FLAG_NUMERIC | ((int(limit) & 255) << 8))
        else:
            if shader not in picture_of:
                picture_of[shader] = gauge_picture(mp, shader) if roles.template_name(mp, shader).startswith("meter") else shader_picture(mp, shader, max_side)
            pic = picture_of[shader]
            same = (pic["base"], pic["bump"], pic["kind"])   # shaders that bake the same maps share one texture
            twin = next((p for p in picture_of.values() if "tag" in p and (p["base"], p["bump"], p["kind"]) == same), None)
            if twin is not None:
                pic["tag"] = twin["tag"]
            else:
                pic["tag"], next_bitmap = next_bitmap, next_bitmap + 1
                if encode:
                    textures[pic["tag"]] = [(0,) + hc.encode_vq_small(cbm, pic["image"])]
            blade = roles.template_name(mp, shader) == PLASMA
            row = (pic["tag"], pic["kind"], 0, FLAG_PLASMA if blade else 0)
            if blade:
                plasma = plasma_of(mp, shader, plasma)
        if row not in shader_rows:
            shader_rows.append(row)
        shader_of[mi] = shader_rows.index(row)
    # the plasma record's part-less row (first person model only: one record a map)
    record_row = len(shader_rows)
    if plasma:
        shader_rows.append((NO_BITMAP, KIND_ADDITIVE, 0, FLAG_PLASMA))
    glow = h2_blade_glow.glow_record(mp, spec["model"]) if spec.get("glow") else None
    glow_row = len(shader_rows)
    if glow:
        shader_rows.append((NO_BITMAP, KIND_ADDITIVE, 0, FLAG_GLOW))
    nodes_bytes = hc.node_rows(rm["nodes"])
    levels = [level_parts(rm, cut, shader_of), level_parts(rm, low, shader_of)]
    all_uv = np.concatenate([p[1]["uvs"] for lv in levels for p in lv])
    us = max(1.0, float(np.ceil(np.abs(all_uv[:, 0]).max())))
    vs = max(1.0, float(np.ceil(np.abs(all_uv[:, 1]).max())))
    rows, vcount, tcount = [], [], []
    for lv in levels:   # a row each: the first person model holds the cut, the pickup model the low level; each carries only the shaders its parts use
        drawn = {p[0] for p in lv}
        first_person = not rows
        record = plasma and first_person
        glow_here = glow and first_person
        shaders = sorted(drawn | ({record_row} if record else set())
                         | ({glow_row} if glow_here else set()))
        local = {sh: i for i, sh in enumerate(shaders)}
        model = hc.Model(cm, None, nodes_bytes, len(names), us, vs)
        model.shaders = [(shader_rows[sh][0], shader_rows[sh][0], shader_rows[sh][1]) for sh in shaders]
        model.details = [cm.DETAIL_EMPTY for _ in shaders]
        model.envs = [None for _ in shaders]
        total = 0
        for sh, v, tris in lv:
            n0, n1, w16, _ = hc.two_bones(v["bones"], v["weights"])
            vtx = hc.vout(cm, v["positions"], v["normals"], v["uvs"], n0, n1, w16, us, vs)
            model.part(local[sh], vtx, tris)
            total += len(vtx)
        muzzle = muzzle_marker(mp, spec["model"]) if first_person else (b"", 0)
        blob = bytearray(model.blob(len(model.parts), markers=muzzle))
        shaders_off = struct.unpack_from("<I", blob, 52)[0]   # header: 9 section offsets from @36, the shader table is the fifth
        for i, sh in enumerate(shaders):
            struct.pack_into("<H", blob, shaders_off + 16 * i + 4, shader_rows[sh][2])
            struct.pack_into("<I", blob, shaders_off + 16 * i + 12, shader_rows[sh][3])
        if record:
            blob = add_plasma_record(blob, shaders_off + 16 * local[record_row], plasma["blob"])
        if glow_here:
            blob = add_plasma_record(blob, shaders_off + 16 * local[glow_row], glow["blob"])
        rows.append(bytes(blob))
        vcount.append(total)
        tcount.append(sum(len(p[2]) for p in lv))
    bitmap_bytes = {t: sum(len(r[-1]) for r in rs) for t, rs in textures.items()}
    report = dict(weapon=key, tags={k: hex(v) for k, v in tags.items()}, nodes=names, shaders=len(shader_rows),
                  fp_model=dict(vertices=vcount[0], triangles=tcount[0], bytes=len(rows[0])),
                  world_model=dict(vertices=vcount[1], triangles=tcount[1], bytes=len(rows[1])),
                  textures={hex(t): dict(bytes=b, entries=len(textures[t])) for t, b in bitmap_bytes.items()},
                  texture_bytes=sum(bitmap_bytes.values()), uv_scale=[us, vs],
                  counter=dict(plate=hex(plate_tag), limit=limit, digits=digits) if counter else None,
                  plasma=dict(bytes=len(plasma["blob"]), cosine=list(plasma["cosine"]),
                              rates=plasma["rates"],
                              functions=plasma["functions"]) if plasma else None,
                  glow=glow["report"] if glow else None,
                  sources={shader: dict(base=p["base"], bump=p["bump"], size=list(p["image"].size) if "image" in p else [METER_W, METER_H], kind=p["kind"]) for shader, p in picture_of.items()})
    return dict(fp=rows[0], world=rows[1], tags=tags, textures=textures, report=report)


def check(blob: bytes) -> dict:
    """read a model row back (convert_models.py layout) and refuse a table that points outside it: counts, every part's vertices and indices, node bytes, shader rows.
    -> the counts of both geometries."""
    if blob[:4] != b"DCMD" or len(blob) < 96:
        raise WeaponModelError("not a DCMD model row")
    nodes, markers, regions, perms, shaders, geoms, parts, version = struct.unpack_from("<8H", blob, 4)
    vcount, icount = struct.unpack_from("<2I", blob, 20)
    offs = struct.unpack_from("<9I", blob, 36)   # nodes, regions, perms, markers, shaders, geoms, parts, vertices, indices
    if version != 2:
        raise WeaponModelError(f"model row version {version}")
    vt = np.dtype([("p", "<f4", 3), ("n", "i1", 3), ("pad", "u1"), ("uv", "<i2", 2), ("n0", "u1"), ("n1", "u1"), ("w", "<u2")])
    verts = np.frombuffer(blob, vt, vcount, offs[7])
    idx = np.frombuffer(blob, "<u2", icount, offs[8])
    got = []
    for g in range(geoms):
        first, count = struct.unpack_from("<HH", blob, offs[5] + 8 * g)
        v = t = 0
        for k in range(first, first + count):
            sh, _fl, fv, nv, fi, ni = struct.unpack_from("<hHIIII", blob, offs[6] + 40 * k)
            if not 0 <= sh < shaders or fv + nv > vcount or fi + ni > icount or ni % 3 or (ni and int(idx[fi:fi + ni].max()) >= nv):
                raise WeaponModelError(f"part {k} points outside the row")
            v, t = v + nv, t + ni // 3
        got.append(dict(vertices=v, triangles=t))
    if verts["n0"].max() >= nodes or verts["n1"].max() >= nodes:
        raise WeaponModelError("a vertex names a node the model lacks")
    if not np.isfinite(verts["p"]).all():
        raise WeaponModelError("a vertex position is not finite")
    return dict(nodes=nodes, shaders=shaders, geometries=got, bounds=[verts["p"].min(axis=0).round(4).tolist(), verts["p"].max(axis=0).round(4).tolist()])


def add_model_blob(archive: bytes, tag: int, blob: bytes) -> bytes:
    """a models.pak ('DCMP' | count | {tag, offset, size} rows | blobs, 32 B aligned) with the model of `tag` added, or replaced when it is there"""
    if archive[:4] != b"DCMP":
        raise WeaponModelError("not a DCMP model archive")
    count, = struct.unpack_from("<I", archive, 4)
    rows = [struct.unpack_from("<III", archive, 8 + 12 * i) for i in range(count)]
    blobs = [(t, archive[o:o + s]) for t, o, s in rows if t != tag] + [(tag, blob)]
    head = (8 + 12 * len(blobs) + 31) & ~31
    out, table = bytearray(), []
    for t, b in blobs:
        out += b"\0" * (-(head + len(out)) % 32)
        table.append((t, head + len(out), len(b)))
        out += b
    pak = bytearray(b"DCMP" + struct.pack("<I", len(table)) + b"".join(struct.pack("<III", *r) for r in table))
    return bytes(pak + b"\0" * (head - len(pak)) + out)


def apply(folder: Path, result: dict) -> dict:
    """add the model rows to <folder>/models.pak and the textures to <folder>/bitmaps.pak (both rewritten in place); -> the sizes before and after"""
    import convert_bitmaps as cbm
    folder = Path(folder)
    mp_path, bp_path = folder / "models.pak", folder / "bitmaps.pak"
    models, bitmaps = mp_path.read_bytes(), bp_path.read_bytes()
    new_models = add_model_blob(add_model_blob(models, result["tags"]["fp_model"], result["fp"]), result["tags"]["world_model"], result["world"])
    new_bitmaps = bitmaps
    for tag, rows in result["textures"].items():
        new_bitmaps = bytes(cbm.replace_tag_entries(new_bitmaps, tag, rows))
    mp_path.write_bytes(new_models)
    bp_path.write_bytes(new_bitmaps)
    return dict(models_before=len(models), models_after=len(new_models), bitmaps_before=len(bitmaps), bitmaps_after=len(new_bitmaps))


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    mp = h2map.H2Map(argv[0])
    key = argv[1]
    max_side = int(argv[argv.index("--max-side") + 1]) if "--max-side" in argv else 256
    limit = int(argv[argv.index("--limit") + 1]) if "--limit" in argv else None
    result = build(mp, key, max_side, limit)
    result["report"]["check"] = dict(fp=check(result["fp"]), world=check(result["world"]))
    print(json.dumps(result["report"], indent=1))
    if "--into" in argv:
        print(apply(Path(argv[argv.index("--into") + 1]), result))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
