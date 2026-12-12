#!/usr/bin/env python3
"""Which bitmap of a Halo 2 shader is its base (diffuse) map, and how it blends.

DEPARTURE: no OpenCE counterpart. A cache-built Halo 2 `shad` keeps its template (`stem` tag:
tex_bump, one_alpha_env, ...) and the bitmaps of its postprocess definition in the template's
parameter order, but not the parameter names (h2map.H2Map.shader_bitmaps). So the base map is
found by template and position. In every row below, the bitmap at `base` is the one named like
the shader or its `_dif` / `_diffuse` (for the lights, the illumination map). CONFIRMED by name
agreement on 26 templates over 4 multiplayer maps (Lockout, Midship, Ivory Tower, Zanzibar).
For a template not listed here the base position is a guess, and `role()` says so.

Template -> (base index, kind, two_sided, note). kind: convert_bsp.py material kinds
(0 opaque, 1 alpha blend, 2 additive, 3 alpha test).
"""
import struct

BS = chr(92)
OPAQUE = 0
ALPHA = 1
ADD = 2
TEST = 3
# base: index into shader_bitmaps().
# illum: index of the illumination map used as the base when the base is a flat colour
# (color_black).
# alpha: index of the P8 bump whose cut-out (index 255) an alpha-test base without alpha takes.
# Some leaf bases are DXT1 with no punch-through, so the leaf shape is only in the bump
# (CONFIRMED: the mask matches the leaf).
ROLES = {
    "tex_bump": dict(base=2),
    "tex_bump_illum": dict(base=1),
    "tex_bump_illum_bloom": dict(base=1, illum=3),
    "tex_bump_detail_blend": dict(base=1),
    "tex_bump_detail_keep": dict(base=1),
    "tex_bump_detail_keep_blend": dict(base=1),
    "tex_bump_detail_blend_specular_combined": dict(base=1),
    "tex_bump_env": dict(base=2),
    "tex_bump_env_combined": dict(base=2),
    "tex_bump_env_illum": dict(base=2),
    "tex_bump_env_illum_combined": dict(base=2, illum=5),
    "tex_bump_env_two_detail_combined": dict(base=1),
    "tex_bump_shiny": dict(base=2),
    "tex_bump_alpha_test": dict(base=3, kind=TEST, two_sided=True, alpha=0),
    "tex_bump_alpha_test_single_pass": dict(base=2, kind=TEST, two_sided=True, alpha=0),
    "tex_bump_alpha_test_clamped_single_pass": dict(base=2, kind=TEST, two_sided=True, alpha=0),
    "tex_alpha_test": dict(base=0, kind=TEST, two_sided=True),
    "one_alpha_env": dict(base=2, kind=ALPHA, two_sided=True),
    "one_alpha_env_illum": dict(base=2, kind=ALPHA, two_sided=True),
    # The mask's picture is its alpha (its colour is near white): colour x alpha.
    "plasma_alpha": dict(base=2, kind=ADD, two_sided=True, premultiply=True),
    "sky_one_add_two_plus_two": dict(base=1, kind=ALPHA, two_sided=True),
    "two_alpha_clouds": dict(base=0, kind=ALPHA, two_sided=True),
    "overlay": dict(base=0, kind=ADD, two_sided=True),
    # A sunlight shaft: base times its detail (the same map, same scale) times the tint in
    # pixel constant 0, added to the frame.
    "one_add_illum_detail": dict(base=0, kind=ADD, two_sided=True, glow=True),
    # No texture yet: water needs the CE swat path.
    "water_pool": dict(base=None, kind=ALPHA, two_sided=True),
    "water_edge_blend": dict(base=None, kind=ALPHA, two_sided=True),
    # A sky dome: the host's CE sky draws instead.
    "sky_two_alpha_clouds": dict(base=None, kind=ALPHA, two_sided=True),
}
SKIP_PREFIX = (
    "default_",
    "color_",
    "flat_generic",
    "linear_corner_fade",
    "smooth",
    "noise",
    "alpha_",
)
SKIP_SUFFIX = ("_bump", "_bmp", "_mask", "_specular", "_illum", "_ill")


def template_name(mp, shader: str) -> str:
    """The stem (template) name of a shad tag.

    It is the datum at +4 after the 'stem' group word (CONFIRMED on 4 maps).
    """
    o = mp.tag_offset("shad", shader)
    return mp.ref_name(struct.unpack_from("<I", mp.m, o + 4)[0]).split(BS)[-1]


def guess_base(names):
    """Index of the first bitmap that is not a stock texture, bump, mask or illumination map.

    None when there is none.
    """
    for i, n in enumerate(names):
        s = n.split(BS)[-1].lower()
        if s and not s.startswith(SKIP_PREFIX) and not s.endswith(SKIP_SUFFIX):
            return i
    return None


IDENTITY_UV = (1.0, 1.0, 0.0, 0.0)
CHANNEL_MAX = 255
RGB_SHIFTS = (16, 8, 0)   # red, green, blue of an ARGB pixel constant
# Map type: low nibble of a bitmap transform remap.
MAP_BASE = 0
MAP_DETAIL = 1
MAP_BUMP = 2
MAP_TYPE_MASK = 0xF
# Postprocess implementation ranges and vertex remaps.
RANGE_START_MASK = 0x1FF
RANGE_COUNT_SHIFT = 9
REMAP_KIND_MASK = 0xF0
REMAP_TRANSFORM = 0xB0
REGISTERS_PER_STAGE = 4


def map_transforms(mp, shader: str) -> dict:
    """shad -> {bitmap index: (map type, (scale u, scale v, offset u, offset v))}.

    Each bitmap's texture-coordinate transform as the game sets it. A cache-built shader keeps
    no parameter names, but its first postprocess definition keeps the vertex constants
    (+0x14, 16 B rows) and its template (stem) keeps how the passes use them:
    - stem +0x58: postprocess, 0x28 B.
    - postprocess +0x18: implementations, 6 B each: bitmap, pixel and vertex ranges into the
      remappings. A range is start in bits 0..8, count in bits 9..15 (a stem can hold more
      than 255 remappings).
    - postprocess +0x20: remappings, 4 B each.
    A bitmap remap is (stage, -, -, shad bitmap). A vertex remap of type 0xB0..0xBF is a bitmap
    transform: (type, register, -, shad vertex-constant row); its stage is (register - 1) / 4.
    Field order: XboxChaos Assembly Plugins/Halo2/shad.xml and stem.xml.

    CONFIRMED on the 17 hosted arenas: each bitmap gets one transform over every implementation,
    the type's low nibble is the map (0 base, 1 detail, 2 bump, or a second detail map on some
    detail and blend templates), and the nibble 0 bitmap is the role's base wherever the role
    does not pick an illumination map. The row as (scale, scale, offset, offset) is LIKELY: the
    scales read right on the bump / base / detail pairs; the offsets seen are 0 or whole tiles,
    kept modulo 1. Bitmaps with no transform are left out (identity).
    """
    m = mp.m
    o = mp.tag_offset("shad", shader)
    n, e = mp.block(o, 0x20)
    if not n:
        return {}
    stem = mp.by_datum.get(mp.u32(e) & 0xFFFF)
    if stem is None:
        return {}
    vn, vo = mp.block(e, 0x14)
    rows = [struct.unpack_from("<4f", m, vo + 16 * k) for k in range(vn)]
    pn, pp = mp.block(mp.off(stem[2]), 0x58)
    if not pn:
        return {}
    tin, tio = mp.block(pp, 0x18)
    rn, ro = mp.block(pp, 0x20)
    remap = [struct.unpack_from("<4B", m, ro + 4 * k) for k in range(rn)]
    out = {}
    for k in range(tin):
        t_bm, _t_pc, t_vc = struct.unpack_from("<3H", m, tio + 6 * k)
        bs = t_bm & RANGE_START_MASK
        bc = t_bm >> RANGE_COUNT_SHIFT
        vs = t_vc & RANGE_START_MASK
        vc = t_vc >> RANGE_COUNT_SHIFT
        stage = {remap[bs + j][0]: remap[bs + j][3] for j in range(bc) if bs + j < rn}
        for j in range(vc):
            if vs + j >= rn:
                continue
            typ, reg, _z, src = remap[vs + j]
            if (typ & REMAP_KIND_MASK == REMAP_TRANSFORM
                    and reg >= 1
                    and (reg - 1) % REGISTERS_PER_STAGE == 0
                    and src < len(rows)
                    and (reg - 1) // REGISTERS_PER_STAGE in stage):
                su, sv, ou, ov = (float(x) for x in rows[src])
                transform = (su, sv, ou % 1.0, ov % 1.0)   # a whole-tile offset draws as none
                which = stage[(reg - 1) // REGISTERS_PER_STAGE]
                out.setdefault(which, (typ & MAP_TYPE_MASK, transform))
    return out


def uv_transforms(mp, shader: str) -> dict:
    """shad -> {bitmap index: (scale u, scale v, offset u, offset v)}."""
    return {i: row for i, (_kind, row) in map_transforms(mp, shader).items()}


def bump_map(mp, shader: str):
    """(bitmap index, uv transform) of the shader's bump map, or None.

    The lowest-index type 2 map: the true bump only on the bump templates.
    """
    items = map_transforms(mp, shader).items()
    bumps = [(i, row) for i, (kind, row) in items if kind == MAP_BUMP]
    return min(bumps) if bumps else None


def role(mp, shader: str) -> dict:
    """The shader's role as a dict.

    Keys: template, bitmaps, base (bitmap tag name or None), base_uv (its uv_transforms row),
    kind, two_sided, guessed, alpha (cut-out bump tag name or None), premultiply,
    glow (the tint (r, g, b) 0..1 of a shaft that squares its base, or None).
    """
    tpl = template_name(mp, shader)
    names = mp.shader_bitmaps(shader)
    row = ROLES.get(tpl)
    guessed = row is None
    if guessed:
        row = dict(base=guess_base(names))
    i = row.get("base")
    base = names[i] if i is not None and i < len(names) else None
    if (base
            and base.split(BS)[-1].startswith("color_")
            and row.get("illum") is not None
            and row["illum"] < len(names)):
        i = row["illum"]
        base = names[i]   # a light panel: the base is black, the picture is the illumination map
    j = row.get("alpha")
    alpha = names[j] if j is not None and j < len(names) else None
    base_uv = uv_transforms(mp, shader).get(i, IDENTITY_UV) if base else IDENTITY_UV
    return dict(
        template=tpl,
        bitmaps=names,
        base=base or None,
        base_uv=base_uv,
        kind=row.get("kind", OPAQUE),
        two_sided=bool(row.get("two_sided", False)),
        guessed=guessed,
        alpha=alpha,
        premultiply=bool(row.get("premultiply", False)),
        glow=glow_tint(mp, shader) if row.get("glow") else None,
    )


def pixel_constants(mp, shader: str) -> tuple:
    """shad -> its first postprocess definition's pixel constants (u32 ARGB each)."""
    o = mp.tag_offset("shad", shader)
    n, e = mp.block(o, 0x20)
    if not n:
        return ()
    pn, po = mp.block(e, 0x0C)
    return struct.unpack_from(f"<{pn}I", mp.m, po) if pn else ()


def glow_tint(mp, shader: str):
    """(r, g, b) 0..1 of pixel constant 0, or white when the shader has none."""
    consts = pixel_constants(mp, shader)
    if not consts:
        return (1.0, 1.0, 1.0)
    c = consts[0]
    return tuple(((c >> shift) & CHANNEL_MAX) / CHANNEL_MAX for shift in RGB_SHIFTS)
