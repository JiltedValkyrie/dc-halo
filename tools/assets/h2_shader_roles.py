#!/usr/bin/env python3
"""Which bitmap of a Halo 2 shader is its base (diffuse) map, and how it blends: the per-template role table H2b P3 needs.

Halo: DCE DEPARTURE, no OpenCE counterpart. A cache-built Halo 2 `shad` keeps its template (`stem` tag: tex_bump, one_alpha_env, ...) and the bitmaps
of its postprocess definition in the template's parameter order, but not the parameter NAMES (h2map.H2Map.shader_bitmaps). So the base map is found
by the template and a position. Every row below was read off the four of her multiplayer maps (Lockout, Midship, Ivory Tower, Zanzibar): in each,
the bitmap at `base` is the one named like the shader or its `_dif` / `_diffuse` (or, for the lights, the illumination map). CONFIRMED by name
agreement on 26 templates over 4 maps; the DIRECTION of the bitmaps (position = role) of a template not listed here is a guess and `role()` says so.
Template -> (base index, kind, two_sided, note). kind: convert_bsp.py material kinds (0 opaque, 1 alpha blend, 2 additive, 3 alpha test)."""
import struct

BS = chr(92)
OPAQUE, ALPHA, ADD, TEST = 0, 1, 2, 3
# base: index into shader_bitmaps(); illum: index of the illumination map used as the base when the base is a flat colour (color_black)
# alpha: index of the P8 bump whose cut-out (index 255) an alpha-test base without alpha takes (#163: zanzibar / cyclotron palm_frond_a and treefol are DXT1
# with no punch-through; the leaf shape is only in the bump; CONFIRMED by the mask matching the leaf on both)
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
    "plasma_alpha": dict(base=2, kind=ADD, two_sided=True, premultiply=True),   # #528: the mask's picture is its alpha (its colour is near white): colour x alpha
    "sky_one_add_two_plus_two": dict(base=1, kind=ALPHA, two_sided=True),
    "two_alpha_clouds": dict(base=0, kind=ALPHA, two_sided=True),
    "overlay": dict(base=0, kind=ADD, two_sided=True),
    "water_pool": dict(base=None, kind=ALPHA, two_sided=True),            # no texture yet: water needs the CE swat path (not P3)
    "water_edge_blend": dict(base=None, kind=ALPHA, two_sided=True),
    "sky_two_alpha_clouds": dict(base=None, kind=ALPHA, two_sided=True),  # a sky dome: the host's CE sky draws instead
}
SKIP_PREFIX = ("default_", "color_", "flat_generic", "linear_corner_fade", "smooth", "noise", "alpha_")
SKIP_SUFFIX = ("_bump", "_bmp", "_mask", "_specular", "_illum", "_ill")


def template_name(mp, shader: str) -> str:
    """The stem (template) name of a shad tag: the datum at +4 after the 'stem' group word (CONFIRMED on 4 maps)."""
    o = mp.tag_offset("shad", shader)
    return mp.ref_name(struct.unpack_from("<I", mp.m, o + 4)[0]).split(BS)[-1]


def guess_base(names):
    """The first bitmap that is not a stock texture, a bump, a mask or an illumination map; None when there is none."""
    for i, n in enumerate(names):
        s = n.split(BS)[-1].lower()
        if s and not s.startswith(SKIP_PREFIX) and not s.endswith(SKIP_SUFFIX):
            return i
    return None


def role(mp, shader: str) -> dict:
    """{template, bitmaps, base (bitmap tag name or None), kind, two_sided, guessed, alpha (cut-out bump tag name or None)}."""
    tpl = template_name(mp, shader)
    names = mp.shader_bitmaps(shader)
    row = ROLES.get(tpl)
    guessed = row is None
    if guessed:
        row = dict(base=guess_base(names))
    i = row.get("base")
    base = names[i] if i is not None and i < len(names) else None
    if base and base.split(BS)[-1].startswith("color_") and row.get("illum") is not None and row["illum"] < len(names):
        base = names[row["illum"]]   # a light panel: the base is black, the picture is the illumination map
    j = row.get("alpha")
    alpha = names[j] if j is not None and j < len(names) else None
    return dict(template=tpl, bitmaps=names, base=base or None, kind=row.get("kind", OPAQUE), two_sided=bool(row.get("two_sided", False)), guessed=guessed,
                alpha=alpha, premultiply=bool(row.get("premultiply", False)))
