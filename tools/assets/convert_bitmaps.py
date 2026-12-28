#!/usr/bin/env python3
"""Convert every a10 bitmap tag to PowerVR textures (twiddled, mipmapped, VQ where it pays off).

  python tools/assets/convert_bitmaps.py [--map a10] [--only-bumps] [--preview] [--no-import] [--only-tag TAG]

Output (assets_build/<map>/):
  bitmaps.pak    'DCBM' | count | count x 32-byte entries | 32-byte aligned texture blobs
  bitmaps.json   per-tag info: name, class, orig size, dc size, format, sprite sequences, skipped reason
  preview/*.png  (with --preview) decoded base level as PNG for eyeballing
An edited PNG in import/3d/[<map>/]textures/<name>_<tag>.png (import_3d.texture_override_path) replaces the first bitmap of that tag
(resized to the decoded size, alpha kept) unless --no-import. --only-tag converts one bitmap tag and patches it into the existing
bitmaps.pak / bitmaps.json (every other texture stays byte-identical), like convert_models.py --only-model.

Entry (32 bytes, little endian): tag_index u32, offset u32, size u32, orig_w u16, orig_h u16, side u16,
  fmt u8 (0 ARGB1555, 1 RGB565, 2 ARGB4444, 3 native BUMP), flags u8 (1 twiddled, 2 VQ, 4 mipmapped), mips u8, bitmap-data index u8,
  height u16 (0: square, the texture is side x side; else side x height, a rectangle without mips), reserved 8.
Textures are square (side x side): non-square sources are resampled, the engine keeps UVs normalized.
Layouts follow the PowerVR conventions (twiddle: x on odd bits, y on even; mip chain stored smallest first;
VQ: 2KB codebook of 256 x 2x2 texels, then one index byte per 2x2 block). A rectangle (sky bitmaps keep their aspect:
clouds are 1024x128) is twiddled as a row or column of squares of its shorter side, and carries no mips (the PVR mips only
squares)."""
import json
import math
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht  # noqa: E402
import torch_bump  # noqa: E402  (F-TORCH-BUMP-B40: the maps and bump maps of the live normal map; always on since 2026-12-02)
import env_reflect as er  # noqa: E402  (the Chief visor reflection: cube map -> sphere map)
import import_3d as i3  # noqa: E402  (edited textures from import/3d/textures)
import ring_sheen as rs  # noqa: E402  (the Halo ring water sheen masks)
import sky_clouds as sc  # noqa: E402  (the sky cloud composites)
import pvr_bump
import metal_relief as mrel  # noqa: E402  (F-BUMP-BAKE-METAL: the bump relief of the metal panel family baked into the base map)
import opaque_runtime as orun  # noqa: E402  (bitmap tags whose alpha the game never reads: F-RGB565-STRAGGLERS)

# F-RGB565-STRAGGLERS (2026-11-02, opaque textures RGB565): a `default` base map whose alpha the game never reads (tools/assets/opaque_runtime.py, TIER A table per map; a10: only the metal relief family, never a display)
# is stored RGB565 although its source alpha dips (junk / gloss data on opaque-list materials). Same VQ bytes as 4444, colour only, alpha is gone from the data nobody reads.
SKY_DOMES = frozenset()   # set by main(): sky_dome_pictures
OPAQUE_AT_RUNTIME = frozenset()   # set by main() from tools/assets/opaque_runtime/<map>.json
OPAQUE_TIER_B = True              # second bake step: the table's tier_b_ok, model users verified from the tags (Parity's conditions, OpenCE rasterizer_xbox_models.c:1155-1180 senv, :1824-1834 soso); False = tier A only
OPAQUE_EXCLUDE = {}               # tag index -> why it stays 4444 / 1555 although the table lists it (named exceptions)
MAP_ID = "a10"        # set by main(); the map whose import_3d texture overrides apply
IS_PC = False         # set by main() from getattr(m, "is_pc", False): strictly gates PC-only upgrades
PC_HIRES_BITMAPS = {
    "weapons\\plasma_cannon\\fp\\bitmaps\\fp_plasmacannon",
    "weapons\\flamethrower\\bitmaps\\flamethrower",
}
PC_TERRAIN_HIRES512 = {
    "levels\\test\\timberland\\bitmaps\\timberland_ground",
    "levels\\test\\deathisland\\bitmaps\\new_death_beach",
    "levels\\test\\dangercanyon\\bitmaps\\dangercanyon_ground",
    "levels\\test\\icefields\\bitmaps\\icefields_ground",
    "levels\\test\\infinity\\bitmaps\\infinity ground",
}
PC_TERRAIN_HIRES512_BY_MAP = {
    "gephyrophobia": {"levels\\b40\\bitmaps\\b40_cliff_wall"},
}
PC_TERRAIN_HIRES256 = {
    "levels\\b30\\bitmaps\\cliffs",
    "levels\\test\\dangercanyon\\bitmaps\\dangercanyon_cliff_walls",
    "levels\\test\\icefields\\bitmaps\\icefields_cliff_walls",
    "levels\\test\\infinity\\bitmaps\\infinity cliff",
}


def _pc_terrain_hires512(path):
    p = path.lower()
    return IS_PC and (p in PC_TERRAIN_HIRES512 or p in PC_TERRAIN_HIRES512_BY_MAP.get(MAP_ID, ()))


PC_CLOUD_FIRE = "weapons\\flamethrower\\bitmaps\\cloud fire"
PC_TERRAIN_DETAIL = {}   # base tag index -> senv node for PC terrain detail/bump baking into base maps
BS_LILY = "\\lily top (baked)"   # bitmaps.json name suffix of a lily quad's baked bitmap (lily_quads.py; no tag behind it)
USE_IMPORT = True     # --no-import clears it

FMT_1555, FMT_565, FMT_4444 = 0, 1, 2
FMT_BUMP = 3  # native PVR S/R angles; never interpret as RGB or VQ colour blocks
FMT_PAL8 = 4  # #405: 256 ARGB8888 palette entries (1,024 B, little endian) then one index byte a texel, twiddled, one level (pal8_encode); level.c TEX_FMT_PAL8
BUMP_SIDE = 64  # 8 KiB raw: close to old 128px VQ relief (7510 bytes), no angle mip/filter seams
F_TWIDDLE, F_VQ, F_MIPS = 1, 2, 4

# bitmaps that keep their original size (the first-person hands are on screen all the time)
KEEP_ORIGINAL = {"characters\\cyborg\\fp\\bitmaps\\cyborg hands"}

# Source-resolution picks for constantly visible or frequently seen surfaces. Keep the list exact:
# the 128 px default and the Performance actor / landscape cap stay in force for every other bitmap.
HIRES_TEXTURE_LIMIT = 256
WORLD_TEXTURE_LIMIT = 256   # `levels\` default-category bitmaps; the Performance preset's landscape cap (texcap.h TEXCAP_SIDE 128) and the load's FIT shrink (level.c fit_shrink_one) still apply at run time
HIRES_BITMAPS = {
    "characters\\cyborg\\bitmaps\\cyborg",
    # Keyes and Johnson were 256 px here (2026-10-23) and are back at 128 px for now (2026-10-24).
    "weapons\\assault rifle\\fp\\bitmaps\\assault rifle_fp",
    "weapons\\assault rifle\\fp\\bitmaps\\display_fp",
    "weapons\\pistol\\fp\\bitmaps\\pistol",
    "weapons\\plasma rifle\\fp\\bitmaps\\plasma rifle_fp",
    # High-coverage Pillar of Autumn BSP materials (a10a-a10g; see docs/ASSETS.md).
    "levels\\a10\\bitmaps\\panel scuff",
    "levels\\a10\\bitmaps\\panel strip",
    "levels\\a10\\bitmaps\\panel generic",
    "levels\\a10\\bitmaps\\tech rack plate",
    # a30 landing zone pod (Cortana 2026-11-07, F-A30-POD-TEX): the crashed pod the player starts beside, 12.5 wu from the intro camera; paid for by VEHICLE_SIDE_CAP's lifepod_burn.
    "scenery\\vehicles\\lifepod_crashed\\bitmaps\\lifepod_crashed",
}
# #104 (her CE memory 2026-11-07, Lead: 256 yes, 512 no): the Pillar of Autumn's exterior hull (a10_space, the x10 / x20 / x30 space shots) at 256 px, a10 only (MAP_ID):
# d40 and boardingaction keep poa-tile at 128. Xbox sources 512 px; +16,384 B each, 5 maps +80 KB, x10's least VRAM free 824 KB (b11 a10 log) -> about 744 KB, reserve 448 KB.
# No 512 bake of these ever shipped (the 512 tier is characters' cutscene twins and the a10 command display only).
HIRES_BY_MAP = {
    "a10": {"scenery\\vehicles\\poa\\bitmaps\\poa-a", "scenery\\vehicles\\poa\\bitmaps\\poa-b", "scenery\\vehicles\\poa\\bitmaps\\poa-c",
            "scenery\\vehicles\\poa\\bitmaps\\poa-d", "scenery\\vehicles\\poa\\bitmaps\\poa-tile"},
    # #108 (her CE side-by-side 2026-11-07, Gouache: 256 yes, "128 is mush"; Lead GO): the Library hologram ring's face (holo halo inner ring's map 0, a 2048 x 128 strip
    # squared like every default map) 128 -> 256 on b40 and c40 only: +16,384 B VRAM and disc each (7,510 -> 23,894 B). a10's x10 ring keeps its own rule.
    "b40": {"scenery\\halo\\bitmaps\\halo inner ring"},
    "c40": {"scenery\\halo\\bitmaps\\halo inner ring"},
}

# Her quality picks of 2026-10-29 ("we can afford it": the impostor card reserve is gone, docs/PERF_NOTES.md "Impostors deprecated"; Halo: DCE DEPARTURE
# on texture size only, OpenCE uploads the source size): VQ with mips up to 512 px. The side is hero512_twin_side (never upscaled: a 512x512 source -> 512,
# a 512x256 or 256x256 one -> 256). A side over TEXCAP_MAX_SIDE carries F_KEEP512 so src/texcap.h lets it through; the Performance actor cap (128) and the
# load's FIT shrink under VRAM pressure still apply. Keyes' and Johnson's _multi, eyes, decal and 128 px face maps are not here (no larger source).
HIRES512_BITMAPS = {
    "levels\\a10\\devices\\command display\\bitmaps\\command display",   # the a10 bridge command display, 512x512 source: 512 in cutscenes and gameplay (her final word 2026-10-30)
}
HIRES512_SIDE = 512
F_KEEP512 = 8   # src/texcap.h TEXCAP_F_KEEP512

# Cutscene-only better base maps of every character (2026-10-22 and 2026-10-25, src/hero512.h). The gameplay entries above and in
# custom_models.encode_image stay byte for byte what they were; the better map is a SECOND entry of the same tag at HERO512_DATA_INDEX with its own VQ codebook, which
# only level.c hero512_pick selects, in a cutscene, Balanced and up, for as long as the scene's pool holds it. Full mip chain. Its square side is hero512_twin_side(w, h)
# (src/hero512.h): the largest power of two, at most 512, whose square holds no more pixels than the original, so nothing is upscaled (512x512 -> 512, 89430 B; 512x256 and
# 256x512 -> 256, 23894 B), and it is only made when it is larger than the gameplay map of the same tag.
HERO512_DATA_INDEX = 0xB0   # src/hero512.h HERO512_DATA_INDEX (0x80+ sky composites, 0x90 ripple, 0xA0 self-illum, 0xF0 sheen)
HERO512_SIDE = 512
# the character base (diffuse) maps: every bitmap under characters and cinematics/johnson, but the control, environment and effect maps named here. Cortana's H2 map is baked by
# apply_preferred_models.py (HERO512_PREFERRED) from her package, the first-person hands are 512 already, and the Halo 2 Chief has none (chief2_tex256).
HERO512_PREFIXES = ("characters\\", "cinematics\\johnson\\")
HERO512_SKIP_PREFIXES = ("characters\\cortana\\", "characters\\cyborg\\fp\\")
HERO512_SKIP_WORDS = ("multi", "mutipurpose", "reflection", "cubemap", "cube map", "detail", "spotlight", "noise", "mask", "offset", "tentacles", "contrail", "flare", "hud",
                      "emblem", "shield", "particle", "scanlines", "teeth", "decal", "eyes", "projection", "face_")


def hero512_twin_side(w, h):
    """src/hero512.h hero512_twin_side: the largest power of two (16..512) whose square holds no more pixels than w x h; 0 when under 16."""
    side = 0
    s = 16
    while s <= HERO512_SIDE:
        if s * s <= w * h:
            side = s
        s <<= 1
    return side


def hero512_candidate(path):
    """Whether the bitmap tag is a character base map that may get a cutscene-only better entry (the name rules above)."""
    p = path.lower()
    if not p.startswith(HERO512_PREFIXES) or p.startswith(HERO512_SKIP_PREFIXES):
        return False
    leaf = p.rsplit("\\", 1)[-1]
    return not any(w in leaf for w in HERO512_SKIP_WORDS)


# #151 (b8 d40 x70: "the bomber is 128 px"; Lead GO 2026-11-08): the same cutscene twin for the base maps of the two x70-only objects, the Longsword
# (vehicles\fighterbomber\fighterbomber, created as scenery fighter_hangar) and the destroyed ring (scenery\halo_destroyed\halo_destroyed), on the map that shows them only.
# level.c m->cine_twin lists the models (hero512_plan tier 3 the Longsword, 4 the ring, after every character). Twin sides: 512 for the 512x512 / 1024x512 maps, 256 for
# fb_computers and the 512x256 outer destroyed map; the 512x32 inner ring stays 128 (no larger square). The gameplay entries are unchanged.
CINE_TWIN_BITMAPS = {
    "d40": ("vehicles\\fighterbomber\\bitmaps\\fighterbomber", "vehicles\\fighterbomber\\bitmaps\\fb_cockpit", "vehicles\\fighterbomber\\bitmaps\\fb_bay",
            "vehicles\\fighterbomber\\bitmaps\\fb_computers", "scenery\\halo\\bitmaps\\halo outer ring", "scenery\\halo_destroyed\\bitmaps\\halo outer ring destroyed"),
}


def cine_twin_candidate(path, map_id=None):
    """#151: whether the bitmap tag is one of CINE_TWIN_BITMAPS on this map (MAP_ID when map_id is None)."""
    return path.lower() in CINE_TWIN_BITMAPS.get(MAP_ID if map_id is None else map_id, ())

# `panel strip` is a 4:1 Xbox wall trim (1024 x 256), not a square material.  Square-resampling it to 256 x 256 threw away
# three quarters of the horizontal panel detail and changed its aspect.  The PVR supports a twiddled rectangle as a row of
# 128 x 128 tiles, so preserve all 1024 horizontal texels and halve only the vertical axis for its Dreamcast budget.  Rectangles
# have no PVR mip chain; texcap therefore keeps this authored exception intact at every quality level.
WIDE_BITMAP_SIZES = {
    "levels\\a10\\bitmaps\\panel strip": (1024, 128),
    # #200 (b9: the PILLAR OF AUTUMN name on the hull; Lead GO 2026-11-09): the 1024 x 128 registry strip (one 8-vertex patch, a10_space) was squeezed 8:1 into a 128 square
    # (VQ 7,510 B, the word soft and blocky); a 512 x 64 rectangle keeps its aspect at half the Xbox detail: VQ 10,240 B (+2,730 B VRAM, a10_space only), no mips. DREAMCAST ADAPTATION (VRAM).
    "scenery\\vehicles\\poa\\bitmaps\\poa-registry": (512, 64),
}

# #141 (Lead ruling 2026-11-08, VRAM): the dropship tractor beam's colour map (convert_bsp COLOUR_STAGE_PICKS). At 128 px ARGB4444 VQ with its mips it is 7,510 B
# (a50 bake record); at 64 px 3,414 B. DREAMCAST ADAPTATION: a side cap on that bitmap (the source tag is not changed).
# Lead ruling 2026-11-08 round 2 (Gouache's look gate, yes): the jackal shield's `shield noise` bitmap, shared by the jackal, generator, needler core, over shield,
# active camouflage, beam tendril and shaft shaders, takes the same 64 px cap on every map except a10 (SIDE_CAP_SKIP_MAPS: a10's bake keeps 128 px).
SIDE_CAPS = {
    "vehicles\\c_dropship\\bitmaps\\shield mask": 64,
    "levels\\a50\\devices\\prison door\\bitmaps\\prison energy door": 64,   # #141 the prison door's drawn mask (below, SHIELD_BAKES): 3,414 B. Lead's call 2026-11-10: a50 has about 5.5 KB above its VRAM reserve, so
                                                                             # the worst case (the plasma it replaces stays resident) must fit; 128 px (7,510 B, Gouache's pick) only after the b13 a50 VRAM ledger shows the plasma gone
    "characters\\jackal\\bitmaps\\shield noise": 64,
}
# #405 (b40 report: the volume light shaft draws in hard steps; , Gouache's look verdict 2026-11-15: palette, 64 px). The shaft is one long soft ramp of ALPHA, and
# ARGB4444 holds 16 alpha steps (truncated, so the faint top was cut off too). OpenCE draws the tag alpha blended (shader_transparent_generic, framebuffer blend function
# `alpha blend`), which stays. DREAMCAST ADAPTATION (storage only): an 8 bit palette texture, 256 ARGB8888 entries, so the alpha has its full 8 bits; 64 px, one level:
# 1,024 B palette (not VRAM: the PVR's palette RAM) + 4,096 B of texels, against 7,510 B for the 128 px ARGB4444 VQ chain. ONE such bitmap a map: the game has one free
# 8 bit palette bank in a level (bank 3, src/sun_glow.h's bank map). An ordered alpha dither of the 4444 map was tried first (0 KB): it shows as a weave over the shaft.
PAL8_BITMAPS = {"levels\\b40\\bitmaps\\b40_volumelight": 64}   # path -> side (b40, c40)
PAL8_HEAD = 1024
PAL8_KMEANS_ITERS = 12
# #408 (2026-11-15, OpenCE's look for the b30 searchlight beams): the fixtures' sotr `light fixture vol` is ONE stage, map 1 x map 0, and both maps are this
# bitmap (a ramp along u; the two v slides move nothing a ramp along u shows). The PVR draws one texture a pass, so the product is baked: rgb x rgb. Only on the maps
# where that shader is the bitmap's ONLY user (b30, c10): a10, a50, c20 and d20 draw other shaders with it (three maps, other stages) and keep the plain ramp.
RAMP_SQUARED_BITMAPS = {"levels\\b30\\devices\\light fixtures\\light fixture ceiling1\\bitmaps\\light fixture vol": ("b30", "c10")}   # path -> the maps
SIDE_CAP_SKIP_MAPS = {"characters\\jackal\\bitmaps\\shield noise": ("a10",)}
# Gouache's look gate (round 2): lone bright green / cyan dirt texels in the 64 px dropship mask (4 after VQ, 255 in G or B). Cause: PIL premultiplies RGBA for the
# resize, so a near-transparent texel (alpha 0-6) gets its colour divided by a tiny alpha and lands far above the source's own range (source max RGB 30 / 163 / 187).
# SCRUB_OUTLIERS: a level-0 texel with alpha <= SCRUB_ALPHA whose RGB is above the source's per-channel max takes the median RGB of its 8 neighbours (alpha kept);
# one pass over the unchanged resized image, before the mip chain. Deterministic (numpy median, rounded).
# #196 (2026-11-14: "I want the flesh bits back with their key colour for alpha done"): the Flood pop's flesh bits are cells of the vent sheet, whose source paints the
# space round its dots opaque BLACK (the key colour; d20 cell 0 was 58 % opaque black), so a blended bit drew black squares. The bake reads that black as alpha 0 (KEY_TO_ALPHA_MAX: a
# texel whose brightest channel is at or under it); the vent sheet is also drawn additively (fx.c), where a black or alpha 0 texel adds the same nothing.
KEY_TO_ALPHA = {"effects\\particles\\energy\\bitmaps\\smoke white c generic"}
KEY_TO_ALPHA_MAX = 12
KEY_TO_ALPHA_SPAN = 36   # Gouache: a hard cut at 12 leaves texels 13..40 opaque dark, a thin dirty ring on a blended draw; alpha ramps 0 -> 1 over the next 36 levels of the brightest channel


def ramp_squared(img):
    """RGBA picture -> its colour multiplied by itself (0..1), alpha kept: the baked map 1 x map 0 of a stage whose two maps are this one picture (#408)."""
    a = np.asarray(img.convert("RGBA")).astype(np.float32)
    a[..., :3] = a[..., :3] * a[..., :3] / 255.0
    return Image.fromarray(np.clip(a + 0.5, 0, 255).astype(np.uint8), "RGBA")


def key_black_to_alpha(img):
    """img (RGBA) with alpha = alpha * clamp((brightest channel - KEY_TO_ALPHA_MAX) / KEY_TO_ALPHA_SPAN, 0, 1): the black key is clear, the dots' dark edge fades in (colour kept: the
    mip and resize filters must not pull black into the edges). The mid alphas need a 4444 picture (convert_tag forces it for these tags: 1555 would cut them at one bit)."""
    arr = np.array(img.convert("RGBA"))
    ramp = np.clip((arr[..., :3].max(axis=2).astype(np.float32) - KEY_TO_ALPHA_MAX) / KEY_TO_ALPHA_SPAN, 0.0, 1.0)
    arr[..., 3] = np.rint(arr[..., 3].astype(np.float32) * ramp).astype(np.uint8)
    return Image.fromarray(arr, "RGBA")


SCRUB_OUTLIERS = {"vehicles\\c_dropship\\bitmaps\\shield mask"}
SCRUB_ALPHA = 8

# Xbox tints the Chief's silver diffuse map at runtime: shader_model "change color source" picks an object colour
# (the biped's change colors[a..d]) and the multipurpose map's blue channel masks where it is applied.  The DC has no
# shader, so bake it: base tag index -> (multipurpose tag, rgb).  Only the Chief's shaders (default olive green).
TINT_SHADERS = "characters\\cyborg\\"
TINT_BIPED = "characters\\cyborg\\cyborg"
TINT_GAIN = 1.1   # Xbox lighting brightens the dark olive; no per-pixel lighting here (--tint-gain). 1.2 until 2026-10-21 (a bit bright: neon)
TINT_SAT = 0.9    # the tint colour pulled this far toward its own grey (--tint-sat). The Xbox armour is a duller forest green than the same tag colour
                  # drawn here: measured on the maintainer's side by side of the Chief (2026-10-21), hue the same (green / red 1.16 both), saturation 0.39 here
                  # against 0.31 there, since the Xbox adds specular and the reflection map over the olive (ARMOUR REFLECTIONS shows that only at FULL).
TINT = {}
# #102 (Halo: DCE DEPARTURE, look; Gouache yes 2026-11-07): 343 Guilty Spark (characters\monitor\monitor) drew almost black in c10. OpenCE adds a soso's
# self-illumination (the multipurpose GREEN x the animated colour, rasterizer_xbox_models.c) on top of base x light; the port drew base x light only, and the light
# there is dark. Two halves: the base map gets the glow baked in (GLOW_BAKE: base + shaped GREEN x the colour's midpoint), and the model's vertices carry the shaped
# GREEN (convert_models.py GLOW_VERTEX_MODELS) so level.c glow_part_vertices lifts the light to it. Shaped: the eye (the map's top GLOW_EYE_ROWS) as it is, the
# blue bands below blurred and GLOW_BAND_PEAK lower (Gouache: no flat white slabs).
GLOW_SHADERS = ("characters\\monitor\\shaders\\monitor",)
# #259 (2026-11-10: "I think there is a shader for a bright / hot strobe that we need to implement"): the glow stick, scenery\baton\baton (a10's x10 hangar
# scene 2, c10 16). Its soso adds white x the object's change colour A x the multipurpose GREEN to base x light (OpenCE rasterizer/xbox/rasterizer_xbox_models.c:1908-1976;
# GREEN by the HEK convention, Parity found no combiner cite for the channel), and change colour A runs from deep blue to WHITE with the object's 2 Hz pulse. The same two
# halves as the Spark: the base map gets base + GREEN x this colour (white: the pulse's top; level.c baton_part_vertices then lifts the vertex colour to the change
# colour of the moment, so the masked texels show blue .. white), and the vertices carry the GREEN (convert_models.py GLOW_VERTEX_PLAIN). PLAIN: the mask as it is, not
# the Spark's shaped one (glow_mask is the eye's and bands').
GLOW_PLAIN = {"scenery\\baton\\shaders\\baton_cutscene": (1.0, 1.0, 1.0)}
GLOW_EYE_ROWS, GLOW_BAND_PEAK, GLOW_BAND_BLUR = 0.45, 0.7, 3
GLOW_BAKE = {}   # base map tag index -> (multipurpose map tag, rgb)


def glow_mask(green):
    """The shaped GREEN (0..255 uint8, any size): the eye rows as they are, the bands blurred and lowered."""
    h = green.shape[0]
    soft = np.asarray(Image.fromarray(green).filter(ImageFilter.GaussianBlur(GLOW_BAND_BLUR * h / 256)), np.float32) * GLOW_BAND_PEAK
    out = green.astype(np.float32)
    rows = int(round(h * GLOW_EYE_ROWS))
    out[rows:] = soft[rows:]
    return np.clip(out + 0.5, 0, 255).astype(np.uint8)


def glow_table(m):
    out = {}
    for t in m.find("soso"):
        n = t.node
        if t.path in GLOW_SHADERS and n["base map"] and n["base map"].tag and n["multipurpose map"] and n["multipurpose map"].tag:
            lo, hi = n["animation color lower bound"], n["animation color upper bound"]
            out[n["base map"].tag.index] = (n["multipurpose map"].tag, [(a + b) / 2 for a, b in zip(lo, hi)])
        elif t.path in GLOW_PLAIN and n["base map"] and n["base map"].tag and n["multipurpose map"] and n["multipurpose map"].tag:   # #259: a third element = the plain mask
            out[n["base map"].tag.index] = (n["multipurpose map"].tag, list(GLOW_PLAIN[t.path]), "plain")
    return out


def apply_glow(m, img, row):
    """#102: base + shaped GREEN x the self-illumination colour's midpoint (clipped). #259: a row with a third element takes the GREEN as it is."""
    mp_tag, rgb = row[0], row[1]
    mp = decode(m, mp_tag.node["bitmap data"][0])
    if mp is None:
        return img
    rgba = img.convert("RGBA")
    g = np.asarray(mp.convert("RGBA"))[..., 1].copy()
    if len(row) < 3:
        g = glow_mask(g)
    g = np.asarray(Image.fromarray(g).resize(rgba.size, Image.BILINEAR), np.float32)[..., None] / 255.0
    a = np.asarray(rgba, np.float32) / 255.0
    a[..., :3] = np.clip(a[..., :3] + g * np.array(rgb, np.float32), 0.0, 1.0)
    return Image.fromarray(np.rint(a * 255.0).astype(np.uint8), "RGBA")

# The cube map of a model shader that gets the reflection pass (env_reflect.ENV_SHADERS, the Chief's visor) is baked into ONE sphere map of the
# world direction (the PVR has no cube maps; src/env_reflect.h samples it): cube bitmap tag index -> tag.  Every other cube map keeps converting
# as before (its first face).  RGB565, 128 x 128, twiddled, no VQ, WITH the box filtered mip chain (43 KB): the convex visor minifies the map heavily (measured
# 1.6 texels per pixel at 0.4 world units, 11 at 3: docs/CAMPAIGN_PRESENTATION.md), so without mips it shimmered; a 256 px map measured no better (docs).
ENV_CUBES = {}
RIPPLES = set()   # bitmap tag indices of the `ripple maps` of the map's swat water shaders: a derived grey shading entry at data index RIPPLE_DATA_INDEX
SKY_COMPOSITES = {}   # picture tag index -> {data index: (mask tag, scale)}: sky_clouds.scan, an extra entry per data index (docs/MAPS.md departure 5)
SHEEN_MASKS = {}   # bitmap tag index -> (side, make): ring_sheen.mask_sources, an extra entry at data index rs.MASK_DATA_INDEX
SELF_ILLUM = set()   # bitmap tag indices of the senv self-illumination maps: a derived grey entry (the RED = primary mask) at SELF_ILLUM_DATA_INDEX
DETAIL_SLOT = set()   # bitmap tag indices a shader uses as a primary / secondary / micro DETAIL map even when the tag's usage says `default` (a30 `detail ground`, d20 `detail_crackedmud`): they keep the 128 px default, not the WORLD limit
# #103 (Halo: DCE DEPARTURE, look; Gouache yes 2026-11-07): the Pillar of Autumn's exterior glow (a10_space, the opening cutscene). OpenCE adds the glow into the light
# before the base multiply (frame = base x (light + mask x colour), rasterizer_xbox_environment.c :725-900); in space the light is about 0, so the F82 pass (frame x (1 + mask x
# colour)) leaves the engines black. For these shaders the derived entry is the glow itself, base x mask, and level.c draw_self_illum ADDS it (space_exterior only). Shaped for the
# PVR's one pass: hot centre falling to SI_ADD_RIM at each glow's rim (a blurred mask), the base's rings kept by its contrast inside the glow (cubed), a cool white tint.
SI_ADD_SHADERS = "scenery\\vehicles\\poa\\shaders\\"
SI_ADD_BASE = {}   # glow bitmap tag index -> base map tag index of a SI_ADD_SHADERS senv
SI_ADD_RIM, SI_ADD_GAIN, SI_ADD_BLUR, SI_ADD_TINT = 0.45, 0.85, 22, (0.92, 0.97, 1.0)
SELF_ILLUM_DATA_INDEX = 0xA0   # export_dynamic_lights.py SELF_ILLUM_DATA_INDEX, src/level.c draw_self_illum

# The original Cortana transparent-generic hair/body shaders use additive
# framebuffer blending and their last combiner stage says "color scale by 4".
# PowerVR has no equivalent per-pixel combiner; bake that source scale into
# these two bitmaps so one additive pass retains her intended visibility.
CORTANA_SCALED = {
    "characters\\cortana\\bitmaps\\cortana_hair",
    "characters\\cortana\\bitmaps\\cortana_body",
}


def apply_cortana_scale(img):
    rgba = np.asarray(img).copy()
    rgba[..., :3] = np.minimum(rgba[..., :3].astype(np.uint16) * 4, 255).astype(np.uint8)
    return Image.fromarray(rgba, "RGBA")


# Gameplay vehicles (--vehicle-lod, only the maps whose campaign module declares VEHICLES: a30; docs/VEHICLES.md "Textures").
# OpenCE shades a vehicle's shader_model (rasterizer_xbox_models.c, set_environment_shader_pixel_shader + the model pass) as
#   colour = base(t0) x detail(t1, masked by the multipurpose RED channel) x vertex light(v0)  +  self illumination colour x GREEN
#            +  reflection cube(t3) x (perpendicular / parallel tint x brightness, fresnel v1) x RED
# The multipurpose map (t2) is read by two dot products with the constants 0x00FF0000 (red = reflection / specular mask) and
# 0x0000FF00 (green = self illumination mask).  The Dreamcast draws one texture times the vertex light, so the constant part of
# that sum is baked into the base map: reflection (view averaged: the mean of the two fresnel ends, the cube map's mean colour)
# and self illumination.  The masked detail map is not baked (its mean 0.26 would darken the hull; the detail pass skips masked
# layers, docs/DETAIL_MAPS.md).  The Xbox sources average luma 0.16 (Warthog hull), the Dreamcast lights a model with
# (0.45 + 0.55 n.l) x brightness and cannot overbright, so a base still darker than VEHICLE_LUMA_FLOOR after the bake is
# lifted by at most VEHICLE_GAIN_MAX (same departure and reason as TINT_GAIN above).  HYPOTHESIS: the floor is a tuning value,
# not an OpenCE number; boot decides it.
VEHICLE_TEXTURE_LIMIT = 512           # largest side of a vehicle shader_model base map (Xbox: 512; the per-model budget below halves it where needed)
VEHICLE_TEXTURE_FLOOR = 64            # the budget loop never goes below this
VQ_KMEANS_ITERS = 24                  # offline VQ codebook refinement; no runtime CPU work (was 10)
# Small details one VQ codebook starves (F-AR-DOT-VQ, 2026-12-07): the 2x2 blocks inside each box (fractions of the map: x0, y0, x1, y1;
# one block of margin, every mip level) count VQ_PROTECT_WEIGHT times in the codebook fit only, so they get entries of their own. Same side, same
# bytes, 0 VRAM; the rest of the map loses a little (rifle at 256: dot colour error -32 %, the rest +2 %). The rifle's green dot came out grey-green at 256.
VQ_PROTECT = {
    "weapons\\assault rifle\\fp\\bitmaps\\assault rifle_fp": ((440 / 512, 404 / 512, 464 / 512, 420 / 512),),   # the green dot by the ammo display
}
VQ_PROTECT_WEIGHT = 64
# HUD sheets kept resident in VRAM (level.c hud_keep_upload) whose art is big and soft enough for VQ: ~550 KB of ARGB4444 -> ~90 KB.
# Thin lines, digits and outlines (counters, ammo alphas / outlines / icons) stay raw; the meters and crosshairs are flat pips.
# Dreamcast VRAM adaptation (docs/HUD.md "VRAM"): 2x2 blocks soften the edges of these sheets slightly.
VQ_INTERFACE = ("pistol_scope_mask", "pistol_scope_mask split", "hud_damage_arrows", "hud_unit_backgrounds",
                "hud_weapon_backgrounds", "hud_waypoints")
# Map kinds (--kind): UI art the campaign never draws stays out of its bitmaps.pak (128 KB each, ten maps, 15 of 16 MiB of raw UI art on the disc
# is HUD / shell sheets; docs/HUD.md "Disc"). The converter still exports them for another kind ("mp", a future multiplayer map, which has far
# less to load) and for tools that ask. Names are the leaf of the bitmap tag path, lower case.
#   loading, xdemos_wait, postgame_carnage_report: shell screens; the Dreamcast loading screen is a drawn gradient (loading.c), there is no demo
#       wait and no carnage report in the campaign.
#   alert_bkd: the backdrop of OpenCE's error / quit alert text boxes (port/assets/menus/ce/error.xml, main_menu.quit_select.xml): Xbox profile and
#       save prompts, none exist here (the Dreamcast pause and quit boxes are its own).
#   *_scope_mask*, hud_sweeper*: level.c hud_keep_mark never uploads them (no mask, no sweep pass on the PVR).
# Reflection sphere maps (2026-10-27: "chrome sphere maps to VQ, banding ok"): the 128 px sphere map of a cube bitmap is VQ + mips (about 7.5 KB, was 43,696 B raw RGB565),
# except the Chief's (ENV_RAW_PATHS: his armour and visor, the sphere the first-person needler shares with the pickups and doors), which stay raw.  The matcap / probe colour used to be read from the
# raw sphere's own 32 x 32 mip level (src/env_probe.h); a VQ sphere has none, so each carries a separate 2 KB raw probe entry (ENV_PROBE_DATA_INDEX, same tag, 32 x 32 RGB565 twiddled, no mips,
# no VQ: the blob IS the level).  ENV_VQ is cleared by build_gallery.py (its viewer keeps the spheres as before).
ENV_VQ = True
ENV_PROBE_DATA_INDEX = 0xB2   # src/level.c env_probe_for: find_entry(tag, ENV_PROBE_DATA_INDEX) (0xB0 hero 512, 0xB1 gallery face original; 0xC0.. change colour copies)
ENV_PROBE_SIDE = 32
ENV_RAW_PATHS = ("characters\\cyborg\\bitmaps\\cubemap mirror surface", "characters\\cyborg\\bitmaps\\cyborg reflection armor", "levels\\b30\\bitmaps\\cube map forerunner interiors")
# (cube map monitor: Guilty Spark reflects it since 2026-10-30, convert_models FULL_FIDELITY_MODELS, so ENV_MAP_KEEPS keeps it in c10 / c20 / c40 / d40 or he has no chrome in a cutscene;
# c40 was missing: #108, her CE side-by-side 2026-11-07, c40 x10 frame 171, the insertion's Spark drew without it, dark teal against CE's silver.)
# Sphere maps no model, world surface or glass of any map that has them reflects (census 2026-10-27 over models.json env records, senv and sgla / sotr shaders of the ten maps): the campaign pak leaves them out.
ENV_UNUSED_PATHS = ("characters\\monitor\\bitmaps\\cube map monitor", "weapons\\pistol\\bitmaps\\pistol cubemap", "weapons\\plasma rifle\\bitmaps\\cubemap plasma rifle",
                    "levels\\b30\\bitmaps\\cube map lift", "levels\\c10\\bitmaps\\cubemap swamp")
# A sphere map of ENV_UNUSED_PATHS that one map's model now reflects stays in that map only (the frozen a10 keeps leaving it out): Guilty Spark's monitor cube map in the maps that have him.
ENV_MAP_KEEPS = {"characters\\monitor\\bitmaps\\cube map monitor": ("c10", "c20", "c40", "d40")}
ENV_PROBES = {}   # bitmap tag index -> the raw 32 x 32 probe blob of the VQ sphere map convert_tag just made (main writes it as a derived entry)
KIND_CAMPAIGN, KIND_MP = "campaign", "mp"
KINDS = (KIND_CAMPAIGN, KIND_MP)
CAMPAIGN_UNUSED_SHELL = ("loading", "xdemos_wait", "postgame_carnage_report", "alert_bkd")


def skipped_for_kind(path, kind):
    """True when a bitmap tag path is UI art this map kind never draws (campaign skips unused UI; PC MP skips ui\\shell\\)."""
    low = path.lower()
    if IS_PC and low.startswith("ui" + chr(92) + "shell" + chr(92)):
        return True
    if kind != KIND_CAMPAIGN:
        return False
    leaf = low.split(chr(92))[-1]
    if ENV_VQ and low in ENV_UNUSED_PATHS and not (low in ENV_MAP_KEEPS and MAP_ID in ENV_MAP_KEEPS[low]):
        return True
    if low.startswith("ui" + chr(92) + "shell" + chr(92)) and leaf in CAMPAIGN_UNUSED_SHELL:
        return True
    return "scope_mask" in leaf or leaf.startswith("hud_sweeper")


# Sheets the runtime never uploads, only measures (level_hud_size): the meter sheets are flat pips (hud_game.c draw_pips), the two crosshair
# sheets are traced shapes (SHAPE_TAGS in export_hud_sprites.py), hud_msg_icons is the messaging icon sheet whose prompts are text
# (hud_game_each_texture skips it), hud_msg_icons_sm the menus' Xbox button glyph sheet (OpenCE ui_widget.c draw_string_and_hack_in_icons; globals
# interface bitmaps goo map2; the port's menus and prompts print the button as a letter, hud_game.c draw_runs), listed in the sprite table but never drawn. The campaign pak keeps their entry (pixel size w x h, side, format) with no texel data: size 0, 128 KB less
# per sheet. level.c texture_for_scope refuses a size 0 entry, so an upload could never draw a stub. tests/test_ui_kind.py proves from the real
# sprite tables that every sprite of a stubbed sheet is a meter or traced sprite (or the icon sheet). Kind mp keeps the texels.
STUB_SHEETS = ("hud_unit_meters", "hud_ammo_meters", "hud_reticles", "hud_reticle_warnings", "hud_msg_icons", "hud_msg_icons_sm")


def stubbed_for_kind(path, kind):
    """True when the campaign pak keeps only this UI sheet's pixel size, not its texels."""
    low = path.lower()
    return kind == KIND_CAMPAIGN and low.startswith("ui" + chr(92) + "hud" + chr(92)) and low.split(chr(92))[-1] in STUB_SHEETS


VEHICLE_KMEANS_ITERS = 24             # keep the vehicle bake's existing refinement count
VEHICLE_LUMA_FLOOR = 0.30
VEHICLE_GAIN_MAX = 2.0
# Base texture bytes per vehicle model (sum over the base maps its shaders name, the number export_vehicles.py gates), proposed from
# the measured 2026-10-19 sizes: the lazy model textures share the 768 KB CARD_VRAM_RESERVE of src/level.c with particles and the
# world's object textures, so the Warthog (the one placed vehicle) gets ~1/5 of it and each script-only vehicle ~1/12.
VEHICLE_TEXTURE_BUDGET = {
    "vehicles\\warthog\\warthog": 256 * 1024,
    "vehicles\\rwarthog\\rwarthog": 288 * 1024,
    "vehicles\\banshee\\banshee": 64 * 1024,
    "vehicles\\pelican\\pelican": 72 * 1024,
    "vehicles\\c_dropship\\c_dropship": 48 * 1024,
    "vehicles\\lifepod_entry\\lifepod_entry": 80 * 1024,
}
VEHICLE_DEFAULT_BUDGET = 64 * 1024
# Per-bitmap side cap below the budget loop's pick (F-A30-POD-TEX, Cortana + Lead 2026-11-07): the descending intro pod stays >= 67 wu from every named intro camera, so 128 px (7,510 B)
# instead of 256 px (23,894 B) pays for the crashed pod's 256 px map (the same 16,384 B, net 0 VRAM). The a10 bake already has it at 128.
VEHICLE_SIDE_CAP = {"vehicles\\lifepod_entry\\bitmaps\\lifepod_burn": 128}
GALLERY_RAW = set()   # build_gallery.py: bitmap tag indices stored as uncompressed twiddled 16 bit (full mip chain) instead of VQ
VEHICLE = {}          # base bitmap tag index -> {side, bake (the shader's multipurpose row or None), models}
VEHICLE_BASES = {}    # vehicle model path -> every base bitmap tag index its shaders name (all classes), for the budget gate


def estimate_bytes(side):
    """DC size of a square opaque / 1-bit / 4-bit base map as convert_tag writes it: VQ from 32x32 up, raw below."""
    if side * side >= 32 * 32:
        return 2048 + sum((side >> k) * (side >> k) // 4 if side >> k >= 2 else 1 for k in range(side.bit_length()))
    return 6 + 2 * sum((side >> k) ** 2 for k in range(side.bit_length()))


def vehicle_table(m):
    """Fill VEHICLE / VEHICLE_BASES from the scenario's placed vehicle palette (the set convert_models.py --vehicle-lod converts)."""
    import convert_bsp as cbsp   # lazy: only the vehicle path needs the shader -> base map rule
    VEHICLE.clear()
    VEHICLE_BASES.clear()
    scn = m.find("scnr")[0].node
    placed = {int(v["type"]) for v in scn["vehicles"]}
    wanted = {}   # model path -> [(base tag, bitmap source tag, soso node or None)]
    for k, entry in enumerate(scn["vehicle palette"]):
        if k not in placed or not entry["name"] or not entry["name"].tag.node["model"]:
            continue
        model = entry["name"].tag.node["model"].tag
        rows = wanted.setdefault(model.path, [])
        for sh in model.node["shaders"]:
            shader = sh["shader"]
            base, _kind = cbsp.base_map(shader)
            if base is None:
                continue
            soso = shader.tag.node if shader.cls == "soso" and not shader.tag.node["shader model flags"] & 8 else None
            rows.append((base, soso))
    for path, rows in wanted.items():
        VEHICLE_BASES[path] = sorted({b for b, _ in rows})
        sides = {}
        for base, soso in rows:
            if soso is not None and soso["multipurpose map"]:   # hull-class soso base maps only: glass, meters, lights, decals and gauge faces keep the default policy
                sides[base] = VEHICLE_TEXTURE_LIMIT
                prev = VEHICLE.get(base)
                bake = (prev or {}).get("bake") or soso
                VEHICLE[base] = {"side": VEHICLE_TEXTURE_LIMIT, "bake": bake, "models": (prev or {}).get("models", []) + [path]}
        budget = VEHICLE_TEXTURE_BUDGET.get(path, VEHICLE_DEFAULT_BUDGET)
        sizes = {}
        for base in sides:   # the source size caps the side (side_for would clamp the same way); fixed up in convert_tag
            sizes[base] = VEHICLE[base]["side"]
        other = sum(estimate_bytes(64) for b in VEHICLE_BASES[path] if b not in sides)   # rough: default policy maps are mostly <= 128 px
        while sizes and other + sum(estimate_bytes(s) for s in sizes.values()) > budget:
            big = max(sizes, key=lambda b: (sizes[b], b))
            if sizes[big] <= VEHICLE_TEXTURE_FLOOR:
                break
            sizes[big] //= 2
        for base, s in sizes.items():
            VEHICLE[base]["side"] = min(VEHICLE[base]["side"], s)


def vehicle_bake(m, img, soso):
    """Bake the constant OpenCE terms into a vehicle base map (see the comment above). img: PIL RGBA. -> (img, luma before, luma after)."""
    rgba = np.asarray(img).astype(np.float32) / 255.0
    rgb = rgba[..., :3]
    keep = rgba[..., 3] >= 0.5
    weights = keep if keep.any() else np.ones_like(keep)

    def luma(x):
        return float((x @ np.array([0.299, 0.587, 0.114], np.float32))[weights].mean())

    before = luma(rgb)
    if soso is not None and soso["multipurpose map"]:
        mp = decode(m, soso["multipurpose map"].tag.node["bitmap data"][0])
        if mp is not None:
            mp = np.asarray(mp.resize(img.size, Image.BILINEAR)).astype(np.float32) / 255.0
            red, green = mp[..., 0:1], mp[..., 1:2]
            tint = None
            cube = soso["reflection cube map"]
            if cube and cube.tag:
                c = decode(m, cube.tag.node["bitmap data"][0])
                if c is not None:
                    perp = np.array(soso["perpendicular tint color"], np.float32) * soso["perpendicular brightness"]
                    para = np.array(soso["parallel tint color"], np.float32) * soso["parallel brightness"]
                    tint = np.asarray(c).astype(np.float32)[..., :3].reshape(-1, 3).mean(0) / 255.0 * 0.5 * (perp + para)
            if tint is not None:
                rgb = rgb + red * tint
            rgb = rgb + green * np.array(soso["color of emitted light"], np.float32)
    rgb = np.clip(rgb, 0.0, 1.0)
    mid = luma(rgb)
    if 0.0 < mid < VEHICLE_LUMA_FLOOR:
        rgb = np.clip(rgb * min(VEHICLE_LUMA_FLOOR / mid, VEHICLE_GAIN_MAX), 0.0, 1.0)
    out = rgba.copy()
    out[..., :3] = rgb
    return Image.fromarray(np.rint(out * 255.0).astype(np.uint8), "RGBA"), before, luma(rgb)


def tint_table(m):
    cols = {}
    for t in m.find("bipd"):
        if t.path == TINT_BIPED:
            for i, cc in enumerate(t.node["change colors"]):
                if cc["permutations"]:
                    p = cc["permutations"][0]
                    cols[i] = [(a + b) / 2 for a, b in zip(p["color lower bound"], p["color upper bound"])]
    out = {}
    for t in m.find("soso"):
        n = t.node
        src = n["change color source"]
        if not t.path.startswith(TINT_SHADERS) or src not in "abcd" or src == "none" or not n["base map"] or not n["multipurpose map"]:
            continue
        col = cols.get("abcd".index(src))
        if col:
            out[n["base map"].tag.index] = (n["multipurpose map"].tag, col)
    return out


# Change colours, step 2 (docs/ENEMY_BEHAVIOUR.md "Change colours, step 2"): the Elite / Grunt armour (convert_models.py CC_BITMAP_MODELS). OpenCE
# rasterizer_xbox_models.c:1994-2016 multiplies a soso's base map by the object's change colour where the multipurpose map masks it (BLUE, the
# channel the Chief's bake reads). Per palette row of the map's variants (export_weapons.py Palette: the same rows, the same order, so row r here is
# weapons.bin v9 palette row r) the base map is baked once more, tinted by the row's colour (the HSV midpoint of its bounds), as a SECOND entry of the
# same tag at data index CC_COPY_DATA_INDEX + r. The runtime picks the actor's row and draws that entry while the VRAM guard allows it (level.c).
CC_COPY_DATA_INDEX = 0xC0   # src/level.c CC_COPY_DATA_INDEX (0x80+ sky composites, 0x90 ripple, 0xA0 self-illum, 0xB0 hero 512, 0xF0 sheen)
CC_COPY_ROWS = 0x30          # rows 0..47: data indices 0xC0..0xEF
CC_COPIES = {}               # base bitmap tag index -> [(palette row, rgb 0..1, multipurpose tag[, True])]
# FIREFIGHT's Chief bots (docs/plans/FIREFIGHT.md "Allies"; Halo: DCE DEPARTURE, not OpenCE): the Chief's armour base map, UNTINTED, tinted once more per bot colour with the same
# gain and saturation as the player's own olive bake (apply_tint), as copies at the high rows of the copy range (level.c FF_BOT_CC_ROW0 = 45: REEF Blue, KILN Red, QUILL White; the
# weapons.bin palette rows stay below). Only the maps FIREFIGHT hosts carry them (c40, b30, d40 and ffmaw, which is a copy of d40's files, d20 for the all-weapons build): ~7.5 KB of VRAM each,
# read only when a bot is drawn and the VRAM guard allows copies at all.
CHIEF_BOT_ROW0 = 45
CHIEF_BOT_COLOURS = ((0.30, 0.45, 0.90), (0.75, 0.18, 0.15), (0.90, 0.90, 0.90))   # Blue, Red, White (src/firefight_allies.h ffa_argb)
CHIEF_BOT_MAPS = ("b30", "c40", "d40", "d20")
# OUTPOST recruits (docs/plans/OUTPOST.md 8.1; Halo: DCE DEPARTURE): a seeded Spartan's armour colour, src/outpost_bodies.h ob_recruit_palette (ARGB, the same
# order), copies at rows RECRUIT_ROW0.. (OB_RECRUIT_ROW0 = 30 .. 44) of the same maps. The runtime counts only the rows the match's bots wear (level.c ff_cc_rows).
RECRUIT_ROW0 = 30
RECRUIT_ARGB = (0xff2a2a2a, 0xff8a8a8a, 0xffd8c040, 0xff3c8c3c, 0xffe08cb0, 0xff7a4aa8, 0xff40c8d0, 0xff2848a0, 0xffe08030, 0xff2c8c84, 0xff9aa880,
                0xff6a4a30, 0xffc8b088, 0xff702030, 0xffe8907a)
RECRUIT_COLOURS = tuple(((a >> 16 & 255) / 255.0, (a >> 8 & 255) / 255.0, (a & 255) / 255.0) for a in RECRUIT_ARGB)


def bot_copy_colours():
    """[(copy row, rgb)] of every bot colour: the companions' three, then the recruit palette."""
    return [(CHIEF_BOT_ROW0 + k, c) for k, c in enumerate(CHIEF_BOT_COLOURS)] + [(RECRUIT_ROW0 + k, c) for k, c in enumerate(RECRUIT_COLOURS)]


def hsv_midpoint(lower, upper):
    """rgb_colors_interpolate(.., HSV, 0.5) of two rgb888 bounds (src/actor_tint.h actor_hsv_lerp at f = 0.5) -> rgb 0..1."""
    import colorsys
    a = colorsys.rgb_to_hsv(*(c / 255.0 for c in lower))
    b = colorsys.rgb_to_hsv(*(c / 255.0 for c in upper))
    ha, hb = a[0], b[0]
    if abs(ha - hb) > 0.5:
        if ha < hb:
            ha += 1.0
        else:
            hb += 1.0
    h = (ha + hb) / 2
    if h > 1.0:
        h -= 1.0
    return colorsys.hsv_to_rgb(h, (a[1] + b[1]) / 2, (a[2] + b[2]) / 2)


def cc_copy_table(m):
    """{base tag index: [(row, rgb, mask tag)]} for the step 2 models' change colour shaders and the palette rows the map's variants give them."""
    import export_weapons as ew
    from convert_models import CC_BITMAP_MODELS, cc_vertex_source
    scn = m.by_id[m.scenario_id].node
    tags = []
    for entry in scn["actor palette"]:   # export_weapons.variant_records' order: the palette and its majors, sorted
        dep = entry["reference"]
        if dep and dep.tag.index not in tags:
            tags.append(dep.tag.index)
            major = dep.tag.node["major variant"]
            if major and major.tag.index not in tags:
                tags.append(major.tag.index)
    palette, out, masks = ew.Palette(), {}, {}
    for tag_index in sorted(tags):
        a = m.tags[tag_index].node
        unit = a["unit"].tag.node if a["unit"] else None
        _, pick = palette.pick(a, unit)
        if unit is None or not unit["model"] or unit["model"].tag.path not in CC_BITMAP_MODELS:
            continue
        for sh in unit["model"].tag.node["shaders"]:
            src = cc_vertex_source(sh["shader"], unit["model"].tag.path, CC_BITMAP_MODELS)
            if src is None:
                continue
            n = sh["shader"].tag.node
            base, mask = n["base map"].tag.index, n["multipurpose map"].tag
            first, count = pick[2 * src], pick[2 * src + 1]
            for r in range(first, first + count) if first != 0xFF else ():
                if r >= CC_COPY_ROWS:
                    raise ValueError(f"palette row {r} past the copy data indices (CC_COPY_ROWS {CC_COPY_ROWS})")
                if masks.setdefault((base, r), mask.index) != mask.index:
                    print(f"  change colour copy: tag {base} row {r} has two masks: the first kept")
                    continue
                weight, *bounds = struct.unpack(ew.PALETTE, palette.records[r])
                row = (r, hsv_midpoint(bounds[:3], bounds[3:]), mask)
                if row not in out.setdefault(base, []):
                    out[base].append(row)
    if MAP_ID in CHIEF_BOT_MAPS:   # the Chief bots' colours
        used = max((row[0] for rows in out.values() for row in rows), default=-1)
        if used >= RECRUIT_ROW0:
            raise ValueError(f"the weapons.bin palette reaches row {used}: the bots' copy rows start at {RECRUIT_ROW0}")
        for base, (mask, _) in tint_table(m).items():
            if "\\fp\\" in m.tags[base].path:   # the first person hands are never a bot's
                continue
            for row, colour in bot_copy_colours():
                out.setdefault(base, []).append((row, colour, mask, True))
    return out


def apply_cc_copy(m, img, colour, mask_tag):
    """img x lerp(1, colour, BLUE mask): OpenCE's diffuse change colour (no gain or saturation tweak, unlike the Chief's TINT)."""
    mask = cbm_decode_mask(m, mask_tag, img.size)
    a = np.asarray(img).astype(np.float32)
    k = 1.0 + mask[..., None] * (np.asarray(colour, np.float32) - 1.0)
    a[..., :3] = a[..., :3] * k
    return Image.fromarray(np.rint(a).clip(0, 255).astype(np.uint8), "RGBA")


def apply_tint(m, img, tint):
    mask_tag, col = tint
    mask = cbm_decode_mask(m, mask_tag, img.size)
    a = np.asarray(img).astype(np.float32)
    k = np.asarray(col, np.float32) * TINT_GAIN
    grey = float(k @ np.array([0.299, 0.587, 0.114], np.float32))
    k = np.clip(grey + (k - grey) * TINT_SAT, 0, 1.5)
    a[..., :3] = a[..., :3] * (1 - mask[..., None]) + np.clip(a[..., :3] * k, 0, 255) * mask[..., None]
    return Image.fromarray(a.clip(0, 255).astype(np.uint8), "RGBA")


# CHIEF ARMOUR REFLECTION, BAKED (chosen OPTION 1, 2026-10-30; docs/plans/CHIEF_ARMOUR_GRAPHICS.md and CHIEF_ARMOUR_PARITY.md): OpenCE adds, per pixel, cube(R) x tint x the multipurpose RED
# (rasterizer_xbox_models.c:2020-2330). The port's per VERTEX mask bled across triangles (vertical streaks, reflective black spots). The per-texel version is baked into the Chief's
# colour map AFTER the change-colour tint: colour += REFLECT_K x (the cube bitmap's mean colour) x RED. REFLECT_K 0.5 = the default object lighting reflection tint alpha (object_lights.c:471-484)
# the gameplay lightmap tint gives; the view dependence of the (soft, low contrast) cube is not kept. Maps and shaders: the armour soso under TINT_SHADERS only (not the visor). level.c env_texture
# stops the armour pass in gameplay (ARMOUR_REFLECTION_BAKED); cutscenes keep their pass until the mask pass replaces it. REFLECT: base bitmap tag index -> (multipurpose tag, cube mean rgb 0..255).
REFLECT_K = 0.5
REFLECT = {}
WEAR = {}   # base bitmap tag index -> (detail map tag, detail scale): wear_table (Plan A)


def reflect_table(m):
    out = {}
    for t in m.find("soso"):
        n = t.node
        if not t.path.startswith(TINT_SHADERS) or not t.path.endswith(chr(92) + "armor") or not n["base map"] or not n["multipurpose map"] or not n["reflection cube map"]:
            continue
        cube = n["reflection cube map"].tag
        faces = [decode(m, bd) for bd in cube.node["bitmap data"]]
        faces = [np.asarray(f.convert("RGB")).astype(np.float32) for f in faces if f is not None]
        if not faces:
            continue
        mean = np.mean([f.reshape(-1, 3).mean(axis=0) for f in faces], axis=0)
        out[n["base map"].tag.index] = (n["multipurpose map"].tag, [float(x) for x in mean], visor_polys(m, n["base map"].tag.index))
    return out


# The Chief's VISOR shader shares the armour's base map and multipurpose map (characters\cyborg\shaders\visor: base 'cyborg', multipurpose 'cyborg multipurpose'), so the baked reflection below used to land
# on the visor's texels too: the visor's near black region (mean 10, 12, 8) came out 44, 47, 38 (a pale grey green patch) and the visor, whose colour is its own gold reflection pass over a dark base,
# turned pale lemon yellow (b6 x20 shot against the Xbox amber, 2026-10-30; FEATURE_GAPS F75). The visor parts' uv triangles (every geometry of every model that uses the visor shader on this base
# map) are kept out of the reflection bake, dilated one texel for the filtered edge.
def visor_polys(m, base_index):
    """The uv triangles (3 x 2 floats each, uv in 0..1 of the base map) of every part that draws the visor shader with base map `base_index`."""
    import convert_models as cm
    out = []
    for model in m.find("mode"):
        n = model.node
        uscale, vscale = n["base map u scale"] or 1.0, n["base map v scale"] or 1.0
        for si, sh in enumerate(n["shaders"]):
            shader = sh["shader"]
            if not shader or shader.path != er.VISOR:
                continue
            soso = shader.tag.node
            if not soso["base map"] or soso["base map"].tag.index != base_index:
                continue
            for g in n["geometries"]:
                for part in g["parts"]:
                    if part["shader index"] != si:
                        continue
                    v, tris = cm.read_part(m, part)
                    uv = v["uv"].astype(np.float64) / 32767.0 * np.array([uscale * (soso["map u scale"] or 1.0), vscale * (soso["map v scale"] or 1.0)])
                    out.append(uv[np.asarray(tris, np.int64).reshape(-1, 3)])
    return out


def visor_cover(polys, size):
    """Boolean (h, w): the texels of the visor's uv triangles plus one texel round them."""
    w, h = size
    img = Image.new("L", (w, h), 0)
    dr = ImageDraw.Draw(img)
    for tris in polys or ():
        for tri in tris:
            dr.polygon([(float(u) * w, float(v) * h) for u, v in tri], fill=255)
    return np.asarray(img.filter(ImageFilter.MaxFilter(3))) > 0


def apply_reflection(m, img, refl):
    """The tinted Chief colour map + REFLECT_K x cube mean x the multipurpose RED (per texel), except the visor's texels (refl[2], visor_polys)."""
    mask_tag, mean = refl[0], refl[1]
    img0 = decode(m, mask_tag.node["bitmap data"][0])
    if img0.size != img.size:
        img0 = img0.resize(img.size, Image.BILINEAR)
    red = np.asarray(img0)[..., 0].astype(np.float32) / 255.0
    if len(refl) > 2 and refl[2]:
        red = np.where(visor_cover(refl[2], img.size), 0.0, red).astype(np.float32)   # the visor's texels keep their own colour (its reflection is the runtime pass)
    a = np.asarray(img).astype(np.float32)
    a[..., :3] = np.clip(a[..., :3] + REFLECT_K * np.asarray(mean, np.float32) * red[..., None], 0, 255)
    return Image.fromarray(a.clip(0, 255).astype(np.uint8), "RGBA")


# CHIEF WEAR, PLAN A (2026-10-30; docs/plans/CHIEF_ARMOUR_GRAPHICS.md, renders in the graphics scratch folder): the LOW-FREQUENCY relief of the armour's detail map baked into the Chief colour map
# with her approved bump formula (key light L (0.55, -0.45, 0.70), strength 1.0: I = 1 + 1.25 min(D, 0) + 0.5 max(D, 0), D = n_bump . L - n_geom . L): the detail repeats 10x over the uv (1280 px across a
# 512 map), is area-averaged to the map size and blurred 4 texels; the fine crinkle does not survive at 512 and stays the runtime ARMOUR DETAIL layer's. Applied AFTER the baked reflection. The slope scale has no
# bake source: the 99th percentile slope is set to WEAR_SLOPE_P99 (the sheet's 0.3; relief gain stays within about +-10 %). WEAR_BAKE_ON 0 turns it off (the reflection bake stays).
WEAR_BAKE_ON = True
WEAR_SLOPE_P99 = 0.3
WEAR_BLUR_TEXELS = 4.0
WEAR_KEY_LIGHT = (0.55, -0.45, 0.70)


def wear_table(m):
    """base bitmap tag index -> the armour shader's detail map tag (the Chief's armour only)."""
    out = {}
    for t in m.find("soso"):
        n = t.node
        if t.path.startswith(TINT_SHADERS) and t.path.endswith(chr(92) + "armor") and n["base map"] and n["detail map"]:
            out[n["base map"].tag.index] = (n["detail map"].tag, float(n["detail map scale"] or 1.0))
    return out


def _blur_periodic(a, sigma):
    f = np.fft.fft2(a)
    ky = np.fft.fftfreq(a.shape[0])[:, None]
    kx = np.fft.fftfreq(a.shape[1])[None, :]
    return np.real(np.fft.ifft2(f * np.exp(-2 * np.pi ** 2 * sigma ** 2 * (kx ** 2 + ky ** 2))))


def apply_wear(m, img, wear):
    """img x the low-frequency relief gain of the armour detail map (Plan A)."""
    dtag, scale = wear
    det = decode(m, dtag.node["bitmap data"][0])
    if det is None:
        return img
    h = np.asarray(det.convert("L")).astype(np.float32) / 255.0
    reps = max(1, int(round(scale)))
    canvas = np.tile(h, (reps, reps))
    side = img.size[0]
    lo = np.asarray(Image.fromarray(canvas).resize((side, side), Image.BOX), np.float32)
    lo = _blur_periodic(lo, WEAR_BLUR_TEXELS * side / 512.0)
    gy, gx = np.gradient(lo)
    k = WEAR_SLOPE_P99 / max(float(np.percentile(np.hypot(gx, gy), 99)), 1e-9)
    nrm = np.stack([-k * gx, -k * gy, np.ones_like(gx)], -1)
    nrm /= np.linalg.norm(nrm, axis=-1, keepdims=True)
    L = np.asarray(WEAR_KEY_LIGHT, np.float32)
    d = nrm @ L - L[2]
    gain = 1.0 + 1.25 * np.minimum(d, 0) + 0.5 * np.maximum(d, 0)
    a = np.asarray(img.convert("RGBA")).astype(np.float32)
    a[..., :3] = np.clip(a[..., :3] * gain[..., None], 0, 255)
    return Image.fromarray(a.clip(0, 255).astype(np.uint8), "RGBA")


# THE ARMOUR DETAIL, BAKED (F-CHIEF-DETAIL-BAKE, 2026-12-07, DEPARTURE perf): the Chief's armour detail layer and the first person hands' two detail layers go into
# their base maps, so no detail pass is drawn for them anywhere (src/level.c chief_model_loaded). OpenCE's soso model pass, per pixel (rasterizer_xbox_models.c:729-863,
# set_environment_shader_pixel_shader): colour = base x T x 2 for the double biased multiply (x 1 for multiply), T = the detail map at the
# base uv x the detail scale, under a mask: T = (1 - k) neutral + k detail, k = the multipurpose RED for "reflection mask" (the Chief's armour), 1 - RED for its inverse,
# 1 for none (the hands). Only the texels the shader's own uv triangles cover take it (the Chief's visor shares his map and keeps it plain), dilated a texel for the filter.
# The detail is box filtered down to the texel rate first (one 128 px tile spans 25.6 texels of the Chief's 256 map, 51 / 85 of the hands' 512): the mip the PVR would sample.
# Applied after the tint, in the shader's order against the reflection bake (detail_and_reflection): "detail after reflection" (shader model flags bit 0, models/models.c:162,
# read at rasterizer_xbox_models.c:2319-2332) lays it over the reflection (a30: the Chief's armour, 1), else under it (the hands, 0). DETAIL_BAKE_ON False: the maps as before.
DETAIL_BAKE_ON = True
DETAIL_BAKE_SHADERS = (chr(92).join(("characters", "cyborg", "shaders", "armor")), chr(92).join(("characters", "cyborg", "fp", "shaders", "")))   # exact path, or a folder prefix
DETAIL_BAKE = {}   # base bitmap tag index -> [(uv triangles, detail tag, scale u, scale v, function index, mask index, multipurpose tag or None, detail after reflection), ...]


def detail_bake_shader(path):
    exact, folder = DETAIL_BAKE_SHADERS
    return path == exact or path.startswith(folder)


def shader_polys(m, shader_path, base_index):
    """The uv triangles (3 x 2 floats each, uv in 0..1 of the base map) of every model part that draws `shader_path` over base map `base_index`."""
    import convert_models as cm
    out = []
    for model in m.find("mode"):
        n = model.node
        uscale, vscale = n["base map u scale"] or 1.0, n["base map v scale"] or 1.0
        for si, sh in enumerate(n["shaders"]):
            shader = sh["shader"]
            if not shader or shader.path != shader_path:
                continue
            soso = shader.tag.node
            if not soso["base map"] or soso["base map"].tag.index != base_index:
                continue
            for g in n["geometries"]:
                for part in g["parts"]:
                    if part["shader index"] != si:
                        continue
                    v, tris = cm.read_part(m, part)
                    uv = v["uv"].astype(np.float64) / 32767.0 * np.array([uscale * (soso["map u scale"] or 1.0), vscale * (soso["map v scale"] or 1.0)])
                    out.append(uv[np.asarray(tris, np.int64).reshape(-1, 3)])
    return out


def detail_bake_table(m):
    import convert_models as cm
    out = {}
    for t in m.find("soso"):
        n = t.node
        if not detail_bake_shader(t.path) or not n["base map"] or not n["detail map"]:
            continue
        func = cm.enum_index(n["detail function"], cm.DETAIL_FUNCS)
        mask = cm.enum_index(n["detail mask"], cm.DETAIL_MASKS)
        if func not in (0, 1) or mask not in (0, 1, 2) or (mask and not n["multipurpose map"]):
            continue   # only what the runtime layer drew (convert_models.detail_entry): 2ab or ab, no mask or the reflection mask
        scale = float(n["detail map scale"] or 1.0)
        base = n["base map"].tag.index
        polys = shader_polys(m, t.path, base)
        if polys:
            out.setdefault(base, []).append((polys, n["detail map"].tag, scale, scale * float(n["detail map v scale"] or 1.0), func, mask,
                                             n["multipurpose map"].tag if mask else None, bool(int(n["shader model flags"] or 0) & 1)))
    return out


def detail_and_reflection(m, img, index, reflect):
    """After the tint: the baked detail layers of base map `index` and (reflect) its reflection bake, in each shader's order: a "detail after reflection" layer
    over the reflection, the rest under it. No layer: the reflection alone, as before."""
    layers = DETAIL_BAKE.get(index, ()) if DETAIL_BAKE_ON else ()
    under = [l for l in layers if not l[7]]
    over = [l for l in layers if l[7]]
    if under:
        img = apply_armour_detail(m, img, under)
    if reflect and index in REFLECT:
        img = apply_reflection(m, img, REFLECT[index])
    if over:
        img = apply_armour_detail(m, img, over)
    return img


def apply_armour_detail(m, img, layers):
    """img x each layer's T (x 2 for 2ab) on the texels of that layer's uv triangles."""
    a = np.asarray(img.convert("RGBA")).astype(np.float32)
    h, w = a.shape[:2]
    for polys, dtag, su, sv, func, mask, mp, *_ in layers:
        det = decode(m, dtag.node["bitmap data"][0])
        if det is None:
            continue
        tile = (max(2, int(round(w / su))), max(2, int(round(h / sv))))
        if tile[0] < det.size[0] or tile[1] < det.size[1]:
            det = det.resize(tile, Image.BOX)   # the texel rate: one tile of the detail spans w / su texels
        d = np.asarray(det.convert("RGB")).astype(np.float32) / 255.0
        dh, dw = d.shape[:2]
        x = ((np.arange(w, dtype=np.float32) + 0.5) / w * su) * dw - 0.5
        y = ((np.arange(h, dtype=np.float32) + 0.5) / h * sv) * dh - 0.5
        x0, y0 = np.floor(x).astype(np.int64), np.floor(y).astype(np.int64)
        fx, fy = (x - x0)[None, :, None], (y - y0)[:, None, None]
        x0, x1, y0, y1 = x0 % dw, (x0 + 1) % dw, y0 % dh, (y0 + 1) % dh
        k = (d[y0][:, x0] * (1 - fx) + d[y0][:, x1] * fx) * (1 - fy) + (d[y1][:, x0] * (1 - fx) + d[y1][:, x1] * fx) * fy
        neutral = 0.5 if func == 0 else 1.0
        if mask:
            r = decode(m, mp.node["bitmap data"][0])
            r = np.asarray((r.resize((w, h), Image.BILINEAR) if r.size != (w, h) else r).convert("RGB"))[..., 0].astype(np.float32)[..., None] / 255.0
            r = 1.0 - r if mask == 1 else r
            k = (1.0 - r) * neutral + r * k
        gain = k * (2.0 if func == 0 else 1.0)
        cover = visor_cover(polys, (w, h))[..., None]
        a[..., :3] = np.where(cover, np.clip(a[..., :3] * gain, 0, 255), a[..., :3])
    return Image.fromarray(a.clip(0, 255).astype(np.uint8), "RGBA")


# THE FAR PELICAN'S BAKED DETAIL (#175, her answer 2026-11-08: "bake it into the low and disable the detail from low"). The hull's detail layer (a per-SHADER row of models.pak, drawn only
# inside DETAIL DISTANCE, at most 22.6 wu) never reaches the far Pelican (the port's far cut, below 115 px, about 44.5 wu). So the far geometry draws a TWIN of the hull's base map:
# base x the detail map at the shader's own tiling, a SECOND entry of the same tag at FAR_TWIN_DATA_INDEX (7,510 B at 128 px, VQ), and its detail pass is skipped (src/level.c
# far_twin_entry). The gameplay entries are byte for byte what they were. OpenCE keeps the layer on its low geometry at every distance, with the grey mip fade; Dreamcast departure.
FAR_TWIN_DATA_INDEX = 0xB3   # src/level.c FAR_TWIN_DATA_INDEX (0xB0 hero 512, 0xB1 gallery face original, 0xB2 env probe)
FAR_TWIN_SHADERS = (chr(92).join(("vehicles", "pelican", "shaders", "hull")),)   # the soso whose base map gets the twin (the far Pelican's hull)
FAR_TWIN_SIDE = 128   # the twin is 128 px VQ (7,510 B) in every map: the plan Parity passed; the base map's own vehicle budget is 256 px in a30 a50 b30 b40 c10 d40 (23,894 B), the twin followed it until now
FAR_TWIN_CONTRAST = 1.0   # the detail's deviation from its mean, as the near layer applies it; below 1 softens the far Pelican's mottling (Cortana's look knob)
FAR_TWINS = {}   # base bitmap tag index -> (detail map tag, su, sv, detail function index: 0 double biased multiply C = 2*C*D, 1 multiply)


def far_twin_table(m):
    """{base bitmap tag index: (detail tag, su, sv, func)} for FAR_TWIN_SHADERS present in the map: su / sv = convert_models.detail_entry's (the detail uv = the base uv x su, sv)."""
    from convert_models import DETAIL_FUNCS, enum_index   # lazy, as cc_copy_table
    out = {}
    for t in m.find("soso"):
        n = t.node
        if str(t.path).lower() not in FAR_TWIN_SHADERS or not n["base map"] or not n["detail map"] or not n["detail map"].tag:
            continue
        scale = float(n["detail map scale"])
        su = scale * float(n["map u scale"])
        sv = scale * float(n["detail map v scale"]) * float(n["map v scale"])
        func = enum_index(n["detail function"], DETAIL_FUNCS)
        if func in (0, 1):
            out[n["base map"].tag.index] = (n["detail map"].tag, su, sv, func)
    return out


def apply_detail_bake(m, img, twin):
    """img x the detail map sampled at (u su, v sv), wrapping, bilinear: the detail pass of the near hull as one image, MEAN-PRESERVING. The hull's detail map averages 0.256, so C = 2*C*D
    alone would darken the far Pelican by half (the first bake did, and popped dark past 44 wu); the grey mips fade the real layer to neutral with distance, so the twin keeps its contrast
    (D over its own mean, FAR_TWIN_CONTRAST) and none of its darkening. The 128 px encode averages the detail's high frequencies away: the low-frequency mottling stays."""
    dtag, su, sv, func = twin
    det = decode(m, dtag.node["bitmap data"][0])
    if det is None:
        return img
    d = np.asarray(det.convert("RGB")).astype(np.float32) / 255.0
    dh, dw = d.shape[:2]
    a = np.asarray(img.convert("RGBA")).astype(np.float32)
    h, w = a.shape[:2]
    x = ((np.arange(w, dtype=np.float32) + 0.5) / w * su) * dw - 0.5
    y = ((np.arange(h, dtype=np.float32) + 0.5) / h * sv) * dh - 0.5
    x0, y0 = np.floor(x).astype(np.int64), np.floor(y).astype(np.int64)
    fx, fy = (x - x0)[None, :, None], (y - y0)[:, None, None]
    x0, x1, y0, y1 = x0 % dw, (x0 + 1) % dw, y0 % dh, (y0 + 1) % dh
    top = d[y0][:, x0] * (1 - fx) + d[y0][:, x1] * fx
    bot = d[y1][:, x0] * (1 - fx) + d[y1][:, x1] * fx
    k = top * (1 - fy) + bot * fy
    gain = np.clip(k / np.maximum(d.mean(axis=(0, 1)), 1e-3), 0.0, 2.0) ** FAR_TWIN_CONTRAST   # func 0 (2*C*D) and 1 (C*D) differ only by the neutral level, which the mean removes
    a[..., :3] = np.clip(a[..., :3] * gain, 0, 255)
    return Image.fromarray(a.clip(0, 255).astype(np.uint8), "RGBA")


def cbm_decode_mask(m, tag, size):
    img = decode(m, tag.node["bitmap data"][0])
    if img.size != size:
        img = img.resize(size, Image.BILINEAR)
    return np.asarray(img)[..., 2].astype(np.float32) / 255.0


# Xbox alpha-tests an environment shader on its bump map's alpha, not the base map's (OpenCE rasterizer_xbox_environment.c
# environment pass: D3DRS_ALPHATESTENABLE from _shader_environment_alpha_tested_bit, texture stage 0 = bump map unless
# _shader_environment_bump_map_is_specular_mask_bit).  A p8 bump pixel's alpha is global_vector_palette[i] >> 24
# (OpenCE bitmaps.c: entries 250..255 are alpha 0).  The DC draws the base map alone, so bake the bump alpha into it:
# base tag index -> bump tag.  Kind 3 materials (convert_bsp.base_map) then cut on that alpha.
ALPHA_FROM_BUMP = {}
# F-BUMP-BAKE-METAL (2026-11-05: no live bump pass, the relief is pre-baked): base tag index -> bump tag, the pairs of tools/assets/metal_relief.json this map has. Set by main;
# empty elsewhere (the gallery build never bakes it). Light, depth and the formula: tools/assets/metal_relief.py.
RELIEF_FROM_BUMP = {}
# #466 (b20 boot, 2026-11-22: never ARGB4444 on an opaque picture): the base tags the clean-base rule took OUT of RELIEF_FROM_BUMP (F-TORCH-BUMP-B40: the live normal map is the relief, the picture stays clean).
# They stay opaque-at-runtime bases (opaque_at_runtime below): an a10 base is RGB565 only through RELIEF_FROM_BUMP, and without this the cleaned ones fell through to the alpha test and baked ARGB4444 (4 bit a channel).
CLEAN_BASES = set()
# #109 (her CE c20 shot 2026-11-07: the relief 'waaay too large'): base tag index -> the shader's bump map scale where it is not 1 (metal_relief.relief_scales):
# c20 metal flat generic-copper 10, a50 / d20 covenant cor floor 6. Every other pair bakes as before.
RELIEF_SCALE = {}
# F-BUMP-RELIEF-SET (2026-11-23: Bump OFF keeps the ORIGINAL baked relief, Bump ON takes the soft b21 relief with ONE dot3 pass on top; the C pass is retired): a campaign map with the live bump layers
# also bakes every relief base a SECOND time, the original way (metal_relief map id None: the old key light, LANCZOS resize, round(w / scale) tile, the "pairs" table only; a base only the campaign pairs hold is
# the clean picture, as before F-RELIEF-BAKE-B21), as a second entry of the same tag at RELIEF_LEGACY_DATA_INDEX. level.c takes it for a material base map while the Bump row is OFF. base tag index -> (legacy bump tag or None, scale).
RELIEF_LEGACY = {}
RELIEF_LEGACY_DATA_INDEX = 0xB4   # src/level.c RELIEF_LEGACY_DATA_INDEX (0xB0 hero 512, 0xB1 gallery face original, 0xB2 env probe, 0xB3 far twin; 0xC0.. change colour copies)


def bump_alpha_table(m):
    out = {}
    for t in m.find("senv"):
        n = t.node
        flags = n["shader environment flags"]
        if not flags & 1 or flags & 2 or not n["base map"] or not n["bump map"]:
            continue
        base, bump = n["base map"].tag, n["bump map"].tag
        if n["bump map scale"] not in (0, 1):
            print(f"  WARNING {t.path}: bump map scale {n['bump map scale']} != 1, alpha mask baked at base map scale")
        prev = out.get(base.index)
        if prev is not None and prev.index != bump.index:
            print(f"  WARNING {base.path}: alpha-tested with bumps {prev.path} and {bump.path}, keeping the first")
            continue
        out[base.index] = bump
    return out


def _bitmap_raw(m, bd):
    if hasattr(m, "bitmap_bytes"):
        return m.bitmap_bytes(bd)
    pos, size = bd["pixel data offset"], bd["pixel data size"]
    return m.data[pos:pos + size]


def bump_alpha(m, tag, size):
    """Alpha (H,W uint8) of a bump bitmap's base level as the Xbox alpha test sees it, resized to size, or None."""
    bd = tag.node["bitmap data"][0]
    w, h = bd["width"], bd["height"]
    data = _bitmap_raw(m, bd)
    if bd["format"] == "p8 bump":
        px = morton_unswizzle(data, w, h, 1)[..., 0] if bd["flags"] & 8 else \
            np.frombuffer(data[:w * h], np.uint8).reshape(h, w)
        a = np.where(px >= 250, 0, 255).astype(np.uint8)
    else:
        img = decode(m, bd)
        if img is None:
            return None
        a = np.asarray(img)[..., 3]
    img = Image.fromarray(a, "L")
    if img.size != size:
        img = img.resize(size, Image.NEAREST)
    return np.asarray(img)


def apply_bump_alpha(m, img, bump):
    a = bump_alpha(m, bump, img.size)
    if a is None:
        return img
    rgba = np.asarray(img).copy()
    rgba[..., 3] = np.minimum(rgba[..., 3], a)
    return Image.fromarray(rgba, "RGBA")


# detail 128: our mip 0 stands for Xbox mip shift = log2(orig/side), already part-faded to grey (detail_fade); 128 keeps
# shift at 1 for the 256 px micro detail maps of the outdoor levels.
LIMIT = {"default": 128, "detail": 128, "sprite": 64, "interface": 256, "cube": 64, "env": 128, "sky": 512}




def morton_unswizzle(data, w, h, bpp):
    """Xbox swizzle: interleave only the bits that exist on each axis."""
    xmask, ymask, bit = [], [], 0
    for i in range(max(w, h).bit_length() - 1):
        if 1 << i < w:
            xmask.append((i, bit)); bit += 1
        if 1 << i < h:
            ymask.append((i, bit)); bit += 1
    xs = np.array([sum(((x >> i) & 1) << b for i, b in xmask) for x in range(w)])
    ys = np.array([sum(((y >> i) & 1) << b for i, b in ymask) for y in range(h)])
    idx = (ys[:, None] | xs[None, :])
    raw = np.frombuffer(data[:w * h * bpp], dtype=np.uint8).reshape(-1, bpp)
    return raw[idx.reshape(-1)].reshape(h, w, bpp)


def decode(m, bd):
    """Decode the base mip of a bitmap data element to a PIL RGBA image, or None if unsupported.  After enable_edits() (every tool that reads game textures for a derived product:
    the impostor cards, the BSP alpha cuts, the model soft / SH4DER colours, the reflection masks, the exporter) the first bitmap of a tag with an import/3d texture edit is that edit,
    so a far card or an alpha test sees what the game shows.  convert_bitmaps itself applies the edit in convert_tag and never calls enable_edits."""
    img = decode_raw(m, bd)
    if EDIT_OFFSETS and img is not None:
        tag = EDIT_OFFSETS.get((id(m), bd["pixel data offset"]))
        if tag is not None:
            img = apply_texture_override(tag, img)
    return img


EDIT_OFFSETS = {}   # (id(map), pixel data offset of a tag's first bitmap) -> the bitmap tag, for the tags that have an enabled texture edit (enable_edits)


def edit_stem(tag):
    """The stem of a tag's edit file: <clean(bitmap name)>_<that map's tag index> (per map: tag indices differ between maps)."""
    return f"{i3.clean(tag.path.split(chr(92))[-1])}_{tag.index}"


def check_texture_edits(m, map_id):
    """Warn about every import/3d [<map>/]textures/*.png whose name does not resolve to the bitmap its stem says (a tag index is per map): wrong index, not a bitmap here, another bitmap's name."""
    folder = i3.import_root(map_id) / "textures"
    if not folder.is_dir():
        return
    bitmaps = {t.index: t for t in m.find("bitm")}
    by_name = {}
    for t in bitmaps.values():
        by_name.setdefault(i3.clean(t.path.split(chr(92))[-1]), []).append(t.index)
    for f in sorted(folder.glob("*.png")):
        name, _, idx = f.stem.rpartition("_")
        if not idx.isdigit():
            print(f"  WARNING import/3d: {f.relative_to(folder.parent.parent)} is not named <bitmap name>_<tag index>.png: ignored")
            continue
        tag = bitmaps.get(int(idx))
        if tag is not None and edit_stem(tag) == f.stem:
            continue
        hint = f" (a bitmap called '{name}' is tag {', '.join(str(x) for x in by_name[name])} in {map_id})" if name in by_name else ""
        why = f"tag {idx} is '{tag.path.split(chr(92))[-1]}'" if tag is not None else f"tag {idx} is not a bitmap"
        print(f"  WARNING import/3d: textures/{f.name} replaces nothing in {map_id}: {why}{hint}. Edit names are per map: <bitmap name>_<that map's tag index>.png")


def enable_edits(m, map_id, use_import=True):
    """Make decode() return the import/3d texture edits of this map (see decode); also warns about misnamed edit files."""
    global MAP_ID, USE_IMPORT
    MAP_ID, USE_IMPORT = map_id, use_import
    EDIT_OFFSETS.clear()
    if not use_import:
        return
    check_texture_edits(m, map_id)
    for t in m.find("bitm"):
        bds = t.node["bitmap data"]
        if bds and i3.texture_override_path(map_id, edit_stem(t)) is not None:
            EDIT_OFFSETS[(id(m), bds[0]["pixel data offset"])] = t


def decode_raw(m, bd):
    """Decode the base mip of a bitmap data element to a PIL RGBA image, or None if unsupported (no edits)."""
    w, h, fmt, flags = bd["width"], bd["height"], bd["format"], bd["flags"]
    data = _bitmap_raw(m, bd)
    if fmt in ("dxt1", "dxt3", "dxt5"):
        block = 8 if fmt == "dxt1" else 16
        n = ((w + 3) // 4) * ((h + 3) // 4) * block
        return Image.frombytes("RGBA", (w, h), data[:n], "bcn",
                               ({"dxt1": 1, "dxt3": 2, "dxt5": 3}[fmt], {"dxt1": "DXT1", "dxt3": "DXT3", "dxt5": "DXT5"}[fmt]))
    bpp = {"a8": 1, "y8": 1, "ay8": 1, "a8y8": 2, "r5g6b5": 2, "a1r5g5b5": 2, "a4r4g4b4": 2, "x8r8g8b8": 4, "a8r8g8b8": 4}.get(fmt)
    if bpp is None:
        return None
    if flags & 8:
        px = morton_unswizzle(data, w, h, bpp)
    else:
        px = np.frombuffer(data[:w * h * bpp], dtype=np.uint8).reshape(h, w, bpp)
    out = np.zeros((h, w, 4), dtype=np.uint8)
    out[..., 3] = 255
    if fmt == "a8":
        out[..., :3] = 255; out[..., 3] = px[..., 0]
    elif fmt == "y8":
        out[..., :3] = px[..., :1]
    elif fmt == "ay8":
        out[..., :3] = px[..., :1]; out[..., 3] = px[..., 0]
    elif fmt == "a8y8":
        out[..., :3] = px[..., :1]; out[..., 3] = px[..., 1]
    elif fmt in ("r5g6b5", "a1r5g5b5", "a4r4g4b4"):
        v = px[..., 0].astype(np.uint16) | (px[..., 1].astype(np.uint16) << 8)
        if fmt == "r5g6b5":
            r, g, b = (v >> 11) & 31, (v >> 5) & 63, v & 31
            out[..., 0], out[..., 1], out[..., 2] = (r * 255 // 31), (g * 255 // 63), (b * 255 // 31)
        elif fmt == "a1r5g5b5":
            out[..., 3] = ((v >> 15) & 1) * 255
            out[..., 0], out[..., 1], out[..., 2] = ((v >> 10) & 31) * 255 // 31, ((v >> 5) & 31) * 255 // 31, (v & 31) * 255 // 31
        else:
            out[..., 3] = ((v >> 12) & 15) * 17
            out[..., 0], out[..., 1], out[..., 2] = ((v >> 8) & 15) * 17, ((v >> 4) & 15) * 17, (v & 15) * 17
    else:  # x8r8g8b8 / a8r8g8b8 are BGRA in memory
        out[..., 0], out[..., 1], out[..., 2] = px[..., 2], px[..., 1], px[..., 0]
        if fmt == "a8r8g8b8":
            out[..., 3] = px[..., 3]
    return Image.fromarray(out, "RGBA")


def spread(v):
    """Spread the bits of every element so bit i moves to bit 2i."""
    v = v.astype(np.uint32)
    v = (v | (v << 8)) & 0x00FF00FF
    v = (v | (v << 4)) & 0x0F0F0F0F
    v = (v | (v << 2)) & 0x33333333
    v = (v | (v << 1)) & 0x55555555
    return v


def twiddle_order(w, h=None):
    """Linear index list so that out[twiddle(x,y)] = img[y,x]  (x on odd bits, y on even bits). A rectangle is a row (w > h) or
    column (h > w) of twiddled squares of the shorter side, each square contiguous."""
    h = w if h is None else h
    s = min(w, h)
    ys, xs = np.mgrid[0:h, 0:w]
    t = (spread(xs % s) << 1) | spread(ys % s) | ((xs // s + ys // s) * s * s)
    return t.reshape(-1), (ys * w + xs).reshape(-1)


def pal8_encode(rgba):
    """RGBA uint8 (square) -> the FMT_PAL8 blob: 256 palette entries (k-means over RGBA, so the alpha ramp gets entries as the colour does; u32 ARGB, little endian),
    then the texels' nearest entry, twiddled. No dither: the palette's steps are under one 8 bit level on a ramp."""
    h, w = rgba.shape[:2]
    assert h == w and rgba.shape[2] == 4, "a square RGBA picture"
    flat = rgba.reshape(-1, 4).astype(np.float32)
    centers, _ = kmeans(flat, k=256, iters=PAL8_KMEANS_ITERS, seed=1)
    centers = np.clip(np.rint(np.asarray(centers, np.float32)), 0, 255)
    index = np.asarray(nearest(flat, centers)).astype(np.uint8)
    pal = np.zeros((256, 4), np.uint32)
    pal[:len(centers)] = centers.astype(np.uint32)
    argb = (pal[:, 3] << 24) | (pal[:, 0] << 16) | (pal[:, 1] << 8) | pal[:, 2]
    t, lin = twiddle_order(w, h)
    out = np.empty(w * h, np.uint8)
    out[t] = index[lin]
    return argb.astype("<u4").tobytes() + out.tobytes()


def pal8_decode(blob, side):
    """The FMT_PAL8 blob -> RGBA uint8 (side x side): what the PVR looks up."""
    argb = np.frombuffer(blob, "<u4", 256)
    index = np.frombuffer(blob, np.uint8, side * side, PAL8_HEAD)
    t, lin = twiddle_order(side, side)
    plain = np.empty(side * side, np.uint8)
    plain[lin] = index[t]
    c = argb[plain]
    return np.stack([(c >> 16) & 255, (c >> 8) & 255, c & 255, c >> 24], -1).astype(np.uint8).reshape(side, side, 4)


def pack_pixels(rgba, fmt):
    a = rgba[..., 3].astype(np.uint16); r = rgba[..., 0].astype(np.uint16)
    g = rgba[..., 1].astype(np.uint16); b = rgba[..., 2].astype(np.uint16)
    if fmt == FMT_565:
        return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
    if fmt == FMT_1555:
        return ((a >> 7) << 15) | ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3)
    return ((a >> 4) << 12) | ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4)


def pack_pixels_rounded(rgba, fmt):
    """pack_pixels with round-to-nearest instead of truncation. Truncation (c >> 4 for ARGB4444, c >> 3 for 565) has no mean bias on a ramp but a worst error of 15/255 in 4444 and a dead
    zone: every value up to 15/255 becomes 0, so a dim, thin transparent layer loses its alpha and colour. Rounding halves both (worst error 8/255, dead zone 8/255). Used for the sky cloud
    composites (transparent layers whose low alpha and dark colours are the whole picture: b30, d40); the other bitmaps keep truncation until the rest of the game is rebaked
    (docs/b10block.md, bitmap pack audit)."""
    a = rgba[..., 3].astype(np.uint16); r = rgba[..., 0].astype(np.uint16)
    g = rgba[..., 1].astype(np.uint16); b = rgba[..., 2].astype(np.uint16)
    q = lambda c, top: (c * top + 127) // 255   # noqa: E731
    if fmt == FMT_565:
        return (q(r, 31) << 11) | (q(g, 63) << 5) | q(b, 31)
    if fmt == FMT_1555:
        return ((a >> 7) << 15) | (q(r, 31) << 10) | (q(g, 31) << 5) | q(b, 31)
    return (q(a, 15) << 12) | (q(r, 15) << 8) | (q(g, 15) << 4) | q(b, 15)


def unpack_vec(px, fmt):
    """16-bit pixels -> float channels (for VQ distance)."""
    px = px.astype(np.int32)
    if fmt == FMT_565:
        return np.stack([(px >> 11) & 31, ((px >> 5) & 63) >> 1, px & 31, np.full_like(px, 31)], -1).astype(np.float32)
    if fmt == FMT_1555:
        return np.stack([(px >> 10) & 31, (px >> 5) & 31, px & 31, ((px >> 15) & 1) * 31], -1).astype(np.float32)
    return np.stack([((px >> 8) & 15) * 2, ((px >> 4) & 15) * 2, (px & 15) * 2, ((px >> 12) & 15) * 2], -1).astype(np.float32)


def twiddled_bytes(px16):
    t, lin = twiddle_order(px16.shape[1], px16.shape[0])
    out = np.empty(px16.size, dtype=np.uint16)
    out[t] = px16.reshape(-1)[lin]
    return out.astype("<u2").tobytes()


def scrub_outliers(img, ref_max):
    """#141 round 2: (PIL RGBA image, count). A texel with alpha <= SCRUB_ALPHA whose RGB is above ref_max (the source's per-channel RGB maximum) takes the
    median RGB of its 8 neighbours (edge texels see the edge repeated); its alpha is kept. One pass over the unchanged image, deterministic."""
    a = np.asarray(img.convert("RGBA"), dtype=np.int16)
    h, w = a.shape[:2]
    bad = (a[..., 3] <= SCRUB_ALPHA) & (a[..., :3] > np.asarray(ref_max, dtype=np.int16)).any(axis=2)
    p = np.pad(a, ((1, 1), (1, 1), (0, 0)), mode="edge")
    nb = np.stack([p[1 + dy:1 + dy + h, 1 + dx:1 + dx + w, :3] for dy in (-1, 0, 1) for dx in (-1, 0, 1) if (dy, dx) != (0, 0)])
    med = np.rint(np.median(nb, axis=0)).astype(np.int16)
    out = a.copy()
    out[..., :3][bad] = med[bad]
    return Image.fromarray(out.astype(np.uint8), "RGBA"), int(bad.sum())


def mip_chain(img, side, height=None):
    """Largest first. A rectangle (height given) is a single level: the PVR mips only squares."""
    size = (side, height or side)
    levels = [img.resize(size, Image.LANCZOS) if img.size != size else img]
    s = side
    while s > 1 and height is None:
        s //= 2
        levels.append(levels[-1].resize((s, s), Image.BOX))
    return levels  # largest first


LIGHTMAP_FILL = ((255, 255, 0), (255, 0, 0))   # convert_bsp.LIGHTMAP_FILL: what Halo fills a lightmap page's unused texels with


def dilate_lightmap(img, rounds=24):
    """A lightmap page with its padding (LIGHTMAP_FILL yellow / red) replaced by the nearest chart colours: each round a padding texel next to
    known texels takes their mean, so the shrink to 256 px, the bilinear filter at chart edges and the mip chain never pull the padding into
    the hull (convert_bsp LIGHTMAP_LAYER: the page is drawn per pixel). Padding still unknown after `rounds` takes the page's mean colour.
    Dreamcast adaptation of the texture only; chart texels are unchanged."""
    a = np.asarray(img.convert("RGBA")).astype(np.float32)
    rgb = a[..., :3].copy()
    px = np.rint(rgb).astype(np.int32)
    known = np.ones(rgb.shape[:2], bool)
    for f in LIGHTMAP_FILL:
        known &= ~(px == np.array(f)).all(-1)
    if known.all() or not known.any():
        return img
    for _ in range(rounds):
        if known.all():
            break
        h, w = known.shape
        kp = np.pad(known.astype(np.float32), 1)                       # no wrap: outside the page counts as unknown
        cp = np.pad(rgb * known[..., None], ((1, 1), (1, 1), (0, 0)))
        acc = np.zeros_like(rgb)
        cnt = np.zeros(rgb.shape[:2], np.float32)
        for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            acc += cp[1 + dy:1 + dy + h, 1 + dx:1 + dx + w]
            cnt += kp[1 + dy:1 + dy + h, 1 + dx:1 + dx + w]
        grow = ~known & (cnt > 0)
        rgb[grow] = acc[grow] / cnt[grow][:, None]
        known = known | grow
    rgb[~known] = rgb[known].mean(0)
    out = np.dstack([np.clip(np.rint(rgb), 0, 255), np.full(rgb.shape[:2], 255.0)]).astype(np.uint8)
    return Image.fromarray(out, "RGBA")


DETAIL_GREY = 0x7F   # OpenCE bitmap_extract.c: bitmap_fade(mipmap_bitmap, 0xFF7F7F7F, ...)


def detail_fade(levels, orig_mips, fade, shift):
    """Fade a detail map's mips toward grey like the Xbox tool (OpenCE bitmaps/bitmap_extract.c, detail map usage).
    levels: PIL RGBA images largest first; our level i stands for Xbox mip i + shift.  Per Xbox mip index j
    f = PIN(j / (mipmap_count*(1-detail_fade) + detail_fade), 0, 1), mipmap_count = Xbox mips past the base (loop 0..count
    inclusive), then bitmap_utilities.c bitmap_fade: a = floor(f*256+.5), out = (in*(256-a) + c*a + 0x7F) >> 8 with
    c = 0x7F colour, 0xFF alpha.  The Xbox fades every mip of an unfaded shrink of the source; mip_chain box-filters each
    level from the one above, so fade only after the whole chain is built."""
    denom = orig_mips * (1.0 - fade) + fade
    fill = np.array([DETAIL_GREY, DETAIL_GREY, DETAIL_GREY, 0xFF], np.int32)
    out = []
    for i, img in enumerate(levels):
        j = i + shift
        if denom > 0:
            f = min(max(j / denom, 0.0), 1.0)
        else:  # C float: 0/0 is NaN (bitmap_fade skips it), j/0 is +inf (PIN -> 1)
            f = 1.0 if j > 0 else 0.0
        if f <= 0.0:   # bitmap_fade: "if (fade_amount > 0.f)"
            out.append(img)
            continue
        a = int(math.floor(f * 256.0 + 0.5))
        px = np.asarray(img).astype(np.int32)
        px = (px * (256 - a) + fill * a + 0x7F) >> 8
        out.append(Image.fromarray(px.astype(np.uint8), "RGBA"))
    return out


def nearest(vecs, centers, step=2048):
    out = np.empty(len(vecs), np.int32)
    c2 = (centers ** 2).sum(1)
    if vecs.dtype != np.float32 or centers.dtype != np.float32:
        for i in range(0, len(vecs), step):
            v = vecs[i:i + step]
            out[i:i + step] = (c2[None, :] - 2 * v @ centers.T).argmin(1)
        return out
    # the same float32 arithmetic in one reused buffer: (2 v) @ C.T == 2 (v @ C.T) exactly (a power-of-two scale), c2 - that, first minimum
    buf = np.empty((min(step, len(vecs)), len(centers)), np.float32)
    for i in range(0, len(vecs), step):
        v = vecs[i:i + step]
        p = np.matmul(v, centers.T, out=buf[:len(v)])
        np.multiply(p, np.float32(2), out=p)
        np.subtract(c2, p, out=p)
        out[i:i + step] = p.argmin(1)
    return out


def kmeans(vecs, k=256, iters=10, seed=1, fixed=None):
    """fixed: optional vector pinned as center 0 (never moved; ties in nearest() go to the lowest index)."""
    rng = np.random.default_rng(seed)
    n = len(vecs)
    uniq = np.unique(vecs, axis=0)
    lead = 0
    if fixed is not None:
        fixed = np.asarray(fixed, np.float32)
        uniq = uniq[~(uniq == fixed).all(1)]
        lead = 1
    if len(uniq) <= k - lead:
        cb = np.zeros((k, vecs.shape[1]), np.float32)
        cb[lead:lead + len(uniq)] = uniq
        centers = cb
    else:
        centers = np.zeros((k, vecs.shape[1]), np.float32)
        centers[lead:] = uniq[rng.choice(len(uniq), k - lead, replace=False)]
    if fixed is not None:
        centers[0] = fixed
    assign = np.zeros(n, np.int32)
    # The VQ vectors are small non-negative integers (unpack_vec): when every column total stays below 2**24 each float32 partial sum of
    # vecs[sel].mean(0) is exact in any order, so one bincount per column (float64, exact) gives the same float32 mean bit for bit
    # (correctly rounded sum / count) in O(n) instead of 256 boolean scans per iteration. Anything else keeps the per-cluster loop.
    exact = bool(n) and n < 2 ** 31 and vecs.min() >= 0 and float(vecs.sum(0).max()) < 2 ** 24 and bool((vecs == np.floor(vecs)).all())
    cols = [vecs[:, j].astype(np.float64) for j in range(vecs.shape[1])] if exact else None
    for _ in range(iters):
        assign = nearest(vecs, centers)
        if exact:
            count = np.bincount(assign, minlength=k)
            sums = np.stack([np.bincount(assign, weights=col, minlength=k) for col in cols], 1)
            live = np.nonzero(count[lead:])[0] + lead
            centers[live] = (sums[live] / count[live, None]).astype(np.float32)
            continue
        for c in range(lead, k):
            sel = assign == c
            if sel.any():
                centers[c] = vecs[sel].mean(0)
    return centers, nearest(vecs, centers)


def vq_encode(levels_px, fmt, fixed_px=None, iters=10, protect=None):
    """levels_px: list of (h x w) uint16 arrays, largest first. Returns bytes (codebook + mip indices).
    fixed_px: optional 16-bit pixel forced as codebook entry 0 (a flat 2x2 block of exactly that pixel).
    protect: optional boxes (VQ_PROTECT) whose blocks weigh VQ_PROTECT_WEIGHT in the fit; None keeps today's bytes."""
    blocks_per_level = []
    for lv in levels_px:
        s = lv.shape[0]
        if s == 1:  # 1x1 level is stored as a replicated 2x2 block
            lv = np.repeat(np.repeat(lv, 2, 0), 2, 1)
            s = 2
        # block texel order (x0y0, x0y1, x1y0, x1y1)
        b = np.stack([lv[0::2, 0::2], lv[1::2, 0::2], lv[0::2, 1::2], lv[1::2, 1::2]], -1)  # [by, bx, 4]
        blocks_per_level.append(b)
    all_blocks = np.concatenate([b.reshape(-1, 4) for b in blocks_per_level])
    vecs = unpack_vec(all_blocks, fmt).reshape(len(all_blocks), 16)
    fixed = None if fixed_px is None else unpack_vec(np.full(4, fixed_px, np.uint16), fmt).reshape(16)
    if protect:
        keep = []
        for b in blocks_per_level:
            by, bx = b.shape[:2]
            for x0, y0, x1, y1 in protect:   # one block of margin: the filter blends the dot's edge into its neighbours
                r0, r1 = max(0, int(y0 * by) - 1), min(by, -int(-y1 * by) + 1)
                c0, c1 = max(0, int(x0 * bx) - 1), min(bx, -int(-x1 * bx) + 1)
                keep.append(b[r0:r1, c0:c1].reshape(-1, 4))
        dot = unpack_vec(np.concatenate(keep), fmt).reshape(-1, 16)
        centers, _ = kmeans(np.concatenate([vecs] + [dot] * VQ_PROTECT_WEIGHT), iters=iters, fixed=fixed)
        assign = nearest(vecs, centers)   # the real blocks only: the weighted copies shape the codebook, never the indices
    else:
        centers, assign = kmeans(vecs, iters=iters, fixed=fixed)
    # codebook entries: re-quantise the cluster mean back to the nearest member pixel format by rounding
    cb = np.zeros((256, 4), np.uint16)
    for i, c in enumerate(centers):
        c = np.clip(np.rint(c.reshape(4, 4)), 0, None)
        if fmt == FMT_565:
            cb[i] = (c[:, 0].astype(np.uint16) << 11) | (np.clip(c[:, 1] * 2, 0, 63).astype(np.uint16) << 5) | c[:, 2].astype(np.uint16)
        elif fmt == FMT_1555:
            cb[i] = (((c[:, 3] > 15).astype(np.uint16)) << 15) | (c[:, 0].astype(np.uint16) << 10) | (c[:, 1].astype(np.uint16) << 5) | c[:, 2].astype(np.uint16)
        else:
            cb[i] = (np.clip(c[:, 3] / 2, 0, 15).astype(np.uint16) << 12) | (np.clip(c[:, 0] / 2, 0, 15).astype(np.uint16) << 8) | \
                    (np.clip(c[:, 1] / 2, 0, 15).astype(np.uint16) << 4) | np.clip(c[:, 2] / 2, 0, 15).astype(np.uint16)
    if fixed_px is not None:
        cb[0] = fixed_px   # exact: requantising the center would lose 565 green's low bit (unpack_vec halves it)
    out = bytearray(cb.astype("<u2").tobytes())
    pos = 0
    pieces = []
    for b in blocks_per_level:
        n = b.shape[0] * b.shape[1]
        idx = assign[pos:pos + n].reshape(b.shape[0], b.shape[1]).astype(np.uint8)
        pos += n
        t, lin = twiddle_order(idx.shape[1], idx.shape[0])
        tw = np.empty(idx.size, np.uint8)
        tw[t] = idx.reshape(-1)[lin]
        pieces.append(tw.tobytes())
    # smallest first; 1x1 and 2x2 levels both have a single index
    chain = pieces[::-1]
    if len(levels_px) > 1 and levels_px[-1].shape[0] == 1:
        pass  # pieces already contains the replicated 1x1 block as its own index
    for p in chain:
        out += p
    return bytes(out)


# DITHER BAKE (docs/plans/PALETTE_TEXTURES.md; 2026-10-30 "approved across the board" with the condition "as long as it doesn't affect transparency culling").
# Banding: RGB565 keeps 5 / 6 bits a channel, `pack_pixels` truncates, and the VQ codebook lives in the same grid, so a smooth gradient steps. For a texture that is OPAQUE (fmt RGB565,
# no alpha plane at all), in a smooth gradient class (>= DITHER_SMOOTH_FRACTION of its texels change by less than DITHER_SMOOTH_GRADIENT grey levels a texel), and a plain colour category,
# the baker encodes three candidates with the SAME VQ (same codebook size and iterations, the same blob size): today's truncated pack, round-to-nearest, and an ordered (Bayer 8 x 8)
# dither of one LSB before rounding (every mip level), decodes each, and keeps the one with the lowest `banding_score` (smooth_rms + 0.25 RMSE). The three outputs have the same size, so
# the pak layout and the VRAM / disc cost do not change.
# HARD RULE: alpha is never touched. Only fmt RGB565 textures whose source alpha is opaque take part (a 4444 / 1555 texture, a cut-out, a glass or decal bitmap, a blended glow: never), and
# the baker does not change the fmt decision, so the per-bitmap "has transparency" information the loader and the opaque / translucent list split read is unchanged. Sky / planet bitmaps with
# a gradient alpha are SKIPPED by this rule (docs/plans/PALETTE_TEXTURES.md lists them).
DITHER_BAKE = False   # OFF by 2026-11-02 ("Dither was bad"): every texture takes today's truncating pack, the pre-F67 bytes. The code below stays; True turns the dither and round candidates back on.
#   A bitmaps.json entry that took a candidate carries "dither": "round" | "dither" ("current" = today's bytes), so tools/verify_build_inputs.py refuses a pak baked while this was True.
DITHER_CATS = ("default", "sky", "sprite")   # not interface (crisp art), detail / bump / cube / env / lightmap (derived or noise: the dither buys nothing)
DITHER_SMOOTH_GRADIENT = 1.5
DITHER_SMOOTH_FRACTION = 0.35
BAYER8 = (np.array([[0, 32, 8, 40, 2, 34, 10, 42], [48, 16, 56, 24, 50, 18, 58, 26], [12, 44, 4, 36, 14, 46, 6, 38], [60, 28, 52, 20, 62, 30, 54, 22],
                    [3, 35, 11, 43, 1, 33, 9, 41], [51, 19, 59, 27, 49, 17, 57, 25], [15, 47, 7, 39, 13, 45, 5, 37], [63, 31, 55, 23, 61, 29, 53, 21]], np.float32) + 0.5) / 64.0 - 0.5


def dither_pack565(rgba):
    """RGBA uint8 -> RGB565 pixels: round to nearest after an ordered dither of one LSB, a different phase per channel. Colour only (RGB565 has no alpha)."""
    h, w = rgba.shape[:2]
    thr = np.tile(BAYER8, (h // 8 + 1, w // 8 + 1))[:h, :w]
    f = rgba.astype(np.float32) / 255.0

    def q(c, top, shift):
        return np.clip(np.floor(c * top + 0.5 + np.roll(thr, shift, axis=1)), 0, top).astype(np.uint16)
    return (q(f[..., 0], 31, 0) << 11) | (q(f[..., 1], 63, 3) << 5) | q(f[..., 2], 31, 5)


def _box(a, r=3):
    k = 2 * r + 1
    p = np.pad(a.astype(np.float32), ((r, r), (r, r), (0, 0)), mode="edge")
    c = np.pad(np.cumsum(np.cumsum(p, 0), 1), ((1, 0), (1, 0), (0, 0)))
    return (c[k:, k:] - c[:-k, k:] - c[k:, :-k] + c[:-k, :-k]) / (k * k)


def smooth_mask(src):
    """Texels whose luminance gradient (on the 3 x 3 blurred image) is below DITHER_SMOOTH_GRADIENT grey levels a texel."""
    lum = src[..., :3].astype(np.float32) @ np.array([0.3, 0.59, 0.11], np.float32)
    gy, gx = np.gradient(_box(lum[..., None], 1)[..., 0])
    return np.hypot(gx, gy) < DITHER_SMOOTH_GRADIENT


def banding_score(src, dec, mask):
    """smooth_rms + 0.25 x RMSE: smooth_rms is the RMS difference of the 7 x 7 blurred decoded and source image over the smooth texels (a staircase keeps its half step error after the
    blur, a dither averages out), RMSE the plain error. Lower is better."""
    d = dec[..., :3].astype(np.float32) - src[..., :3].astype(np.float32)
    rmse = float(np.sqrt((d * d).mean()))
    bd, bs = _box(dec[..., :3]), _box(src[..., :3])
    return float(np.sqrt(((bd - bs)[mask] ** 2).mean())) + 0.25 * rmse


def decode_vq_level0(blob, side, fmt):
    """Level 0 of a square VQ blob (codebook, then the smallest mip first: level 0 is the last side/2 x side/2 indices) -> RGBA uint8 (side x side x 4)."""
    book = np.frombuffer(blob, "<u2", 1024).reshape(256, 4)
    bw = side // 2
    index = np.frombuffer(blob, np.uint8, bw * bw, len(blob) - bw * bw)
    t, lin = twiddle_order(bw, bw)
    plain = np.empty(bw * bw, np.uint8)
    plain[lin] = index[t]
    b = book[plain].reshape(bw, bw, 4)
    px = np.empty((side, side), np.uint16)
    px[0::2, 0::2], px[1::2, 0::2], px[0::2, 1::2], px[1::2, 1::2] = b[..., 0], b[..., 1], b[..., 2], b[..., 3]
    if fmt == FMT_4444:
        return np.stack([((px >> 8) & 15) * 17, ((px >> 4) & 15) * 17, (px & 15) * 17, ((px >> 12) & 15) * 17], -1).astype(np.uint8)
    r, g, b_ = ((px >> 11) & 31) * 255 // 31, ((px >> 5) & 63) * 255 // 63, (px & 31) * 255 // 31
    return np.stack([r, g, b_, np.full_like(r, 255)], -1).astype(np.uint8)


def decode_vq565_level0(blob, side):
    """Level 0 of a square RGB565 VQ blob -> RGB uint8 (side x side x 3)."""
    return decode_vq_level0(blob, side, FMT_565)[..., :3]


def dither_vq_choice(levels, px_today, fmt, grey_px, iters):
    """-> (blob, name): the VQ blob of the best of today's pack / round / dither, name "current" / "round" / "dither"; (None, reason) when the texture does not take part (not square, not
    smooth). Same codebook size and iteration count for all three, so the blob size is identical. See the DITHER BAKE note: RGB565 opaque textures only."""
    imgs = [np.asarray(l).astype(np.uint8) for l in levels]
    side = imgs[0].shape[0]
    if imgs[0].shape[1] != side or fmt != FMT_565 or len(imgs[0].shape) != 3:
        return None, "not square / not 565"
    src = imgs[0]
    mask = smooth_mask(src)
    if mask.sum() < 64 or mask.mean() < DITHER_SMOOTH_FRACTION:
        return None, "not smooth"
    cands = {"current": px_today, "round": [pack_pixels_rounded(a, fmt) for a in imgs], "dither": [dither_pack565(a) for a in imgs]}
    best = None
    for name in ("current", "round", "dither"):   # ties keep the earlier (today's) one
        blob = vq_encode(cands[name], fmt, grey_px, iters)
        score = banding_score(src, decode_vq565_level0(blob, side), mask)
        if best is None or score < best[0] - 1e-9:
            best = (score, blob, name)
    return best[1], best[2]


# WARTHOG WINDSHIELD SHEEN A (docs/plans/FEATURE_GAPS.md F65, 2026-10-30: bake the reflection in, no runtime pass). The sgla `warthog windshield` draws this bitmap
# (`warthog reflection mask`: black rgb, a hand drawn alpha mask) as an alpha blended base: a black smudge. OpenCE's glass reflects `cubemap dark gray` with a fresnel of 0.5 looking straight
# through and 1.0 at the edges: rgb = the cube's mean colour, alpha = the mask x (0.5 at the middle of the pane .. 1.0 at its edges). The windshield is mirrored in u: its texels run from
# u = 0.678 (the middle) to u = 0.878 (both edges) of this bitmap (measured from the model's vertices: raw uv x the model's base map scale, wrapped).
WINDSHIELD_MASK = "vehicles\\warthog\\bitmaps\\warthog reflection mask"
WINDSHIELD_CUBE = "characters\\elite\\bitmaps\\cubemap dark gray"
WINDSHIELD_U = (0.678, 0.878)
WINDSHIELD_CENTRE, WINDSHIELD_EDGE = 0.5, 1.0


def apply_windshield_sheen(m, img):
    """img (the mask, RGBA) -> RGBA: rgb = the dark gray cube's mean colour, alpha = mask alpha x the centre .. edge fresnel ramp across the windshield's u window."""
    cube = [t for t in m.find("bitm") if t.path.lower() == WINDSHIELD_CUBE][0]
    faces = np.asarray(er.read_cube(m, cube.node["bitmap data"][0]), np.float64).reshape(-1, 3)
    mean = faces.mean(0)
    mean = mean / 255.0 if mean.max() > 1.5 else mean
    a = np.asarray(img.convert("RGBA")).astype(np.float64)
    h, w = a.shape[:2]
    t = np.clip(((np.arange(w) + 0.5) / w - WINDSHIELD_U[0]) / (WINDSHIELD_U[1] - WINDSHIELD_U[0]), 0.0, 1.0)
    ramp = WINDSHIELD_CENTRE + (WINDSHIELD_EDGE - WINDSHIELD_CENTRE) * t
    out = np.empty_like(a)
    out[..., :3] = mean * 255.0
    out[..., 3] = np.clip(a[..., 3] * ramp[None, :], 0, 255)
    return Image.fromarray(np.rint(out).clip(0, 255).astype(np.uint8), "RGBA")


# WARTHOG WINDSHIELD FRESNEL (F-WARTHOG-GLASS-FRESNEL, DEPARTURE; 2026-11-02: "Warthog glass is weird ... no sheen ... It looks broken",: fresnel only).
# The pane (shader 4 of vehicles\warthog\warthog, 26 / 22 / 4 tris per LOD, no doors) leans up and the a30 object light comes from above, so it is lit at ~1.0: sheen A's even alpha
# read as a flat pale veil. Every map but the frozen a10 (which keeps sheen A byte for byte) keeps sheen A's colour (the dark gray cube's mean, OpenCE's reflection colour) and
# bakes a fresnel into the alpha in BOTH directions of the pane: clear at its lower middle, denser at its top edge and its sides. The pane's uv (raw x the model's base map scale,
# wrapped; the same in every LOD): u runs from WINDSHIELD_U[0] (the middle) to WINDSHIELD_U[1] (both sides), v from WINDSHIELD_V[0] (the front, low edge) to WINDSHIELD_V[1] (the
# top edge by the driver). Alpha = min(mask, the fresnel target): the hand mask (0.06 at the lower middle, 0.64 at the sides) caps it, never above it and zero where it is. Drawn LIT like OpenCE's sgla (rasterizer_xbox_transparent_geometry.c:3245-3258).
# #255 (2026-11-10): the colour and a minimum alpha floor now come from WINDSHIELD_GLASS below, which supersedes the cube-mean colour and the cap-only alpha described here (the target, ramp and mask rules still hold).
# This is the BASE diffuse only: the runtime glass shine (level.c draw_glass_part, after the diffuse; WALL + GLASS SHINE, REFLECTION DISTANCE) still draws over it.
# Leftover vs OpenCE: the diffuse holds the cube's mean colour and a fresnel alpha instead of OpenCE's black rgb + hand alpha (Parity 2026-11-02: DEPARTURE, small, logged).
WINDSHIELD_V = (0.338, 0.597)
WINDSHIELD_FRESNEL_MIN, WINDSHIELD_FRESNEL_MAX = 0.10, 0.40   # the target alpha: 0.10 at the lower middle .. 0.40 at the top edge and sides (capped by the mask)


def windshield_fresnel_ramp(h, w):
    """(h, w) ramp in 0..1 over the bitmap: 0 at the pane's lower middle, 1 at its top edge or its sides (clamped outside the pane's uv window)."""
    tu = np.clip(((np.arange(w) + 0.5) / w - WINDSHIELD_U[0]) / (WINDSHIELD_U[1] - WINDSHIELD_U[0]), 0.0, 1.0)
    tv = np.clip(((np.arange(h) + 0.5) / h - WINDSHIELD_V[0]) / (WINDSHIELD_V[1] - WINDSHIELD_V[0]), 0.0, 1.0)
    return np.clip(0.65 * tv[:, None] + 0.55 * tu[None, :] ** 2, 0.0, 1.0)


# WARTHOG WINDSHIELD COLOUR AND OPACITY (#255, 2026-11-10 via Lead: the windshield reads as a hole at distance). The live reflection stops at 12 wu (level.c draw_glass_near >
# reflection_reach), 36 m, so beyond that the baked pane above, 6 to 40 % opaque, was nearly clear. This block gives the pane a light violet-grey colour and a higher minimum opacity.
# The reflection pass and the a10 rule are untouched, and so are the Pelican, Longsword and lifepod glass (other tags). Halo's tag tint is white: on PC the violet-grey comes from the
# reflection, so this colour is a Halo: DCE DEPARTURE for the look only . The picture size and format do not change (the same encode as before, so the same VRAM). Tune by changing the numbers only, then rebake.
# 'rgb' the colour written into the bitmap, 0..255 per channel (151 / 143 / 164 = light violet-grey, from host PC reference shot).
# 'floor_centre' the minimum opacity 0.60 (60 %) at the pane's lower middle, where the old alpha was clearest (0.06 cap of the hand mask at that point).
# 'floor_top'    the minimum opacity 0.75 (75 %) at the top edge middle, the peak of the fresnel ramp.
# 'ramp_top'     0.65: about the value windshield_fresnel_ramp takes at the top edge middle (its 0.65 weight, plus a tiny term at the middle). The floor follows the SAME ramp (no new
#                shape): floor = floor_centre + (floor_top - floor_centre) x min(1, ramp / ramp_top). So the top middle is about floor_top, the bottom sides reach about 73 %.
# Alpha rule: where the mask alpha is above 0 the alpha = the larger of the old fresnel alpha (min(mask, the 0.10..0.40 target)) and the floor, so no existing alpha is ever lowered;
# where the mask is 0 the alpha stays 0 (the pane shape comes from the mask).
# #255 (2026-11-14): the runtime glass veil (level.c VEH_GLASS_VEIL_ALPHA, 25 %) now draws over every glass, this pane too; the floor is lowered so the two together
# keep the 60 / 75 % maintainers approved: 1 - (1 - 0.47) x 0.75 = 0.60, 1 - (1 - 0.67) x 0.75 = 0.75.
WINDSHIELD_GLASS = {"rgb": (151, 143, 164), "floor_centre": 0.47, "floor_top": 0.67, "ramp_top": 0.65}


def apply_windshield_fresnel(m, img):
    """img (the mask, RGBA) -> RGBA: rgb = WINDSHIELD_GLASS['rgb'] (#255), alpha = the larger of min(mask alpha, the lower middle .. top edge / sides fresnel target) and the
    WINDSHIELD_GLASS floor that follows the same ramp; zero where the mask is zero. The parameter m is kept for the call site (the a10 sheen takes the cube from it)."""
    a = np.asarray(img.convert("RGBA")).astype(np.float64)
    h, w = a.shape[:2]
    ramp = windshield_fresnel_ramp(h, w)
    target = WINDSHIELD_FRESNEL_MIN + (WINDSHIELD_FRESNEL_MAX - WINDSHIELD_FRESNEL_MIN) * ramp
    old = np.minimum(a[..., 3], 255.0 * target)
    floor_frac = np.minimum(1.0, ramp / WINDSHIELD_GLASS["ramp_top"])
    floor = WINDSHIELD_GLASS["floor_centre"] + (WINDSHIELD_GLASS["floor_top"] - WINDSHIELD_GLASS["floor_centre"]) * floor_frac
    out = np.empty_like(a)
    out[..., :3] = np.asarray(WINDSHIELD_GLASS["rgb"], np.float64)
    # Senior's review (#255): a faint outline texel (mask alpha 1..20) would jump straight to the floor and frame the pane with a hard line, so the floor is scaled by the
    # 3 x 3 box coverage of (mask > 0): 1 inside the pane (unchanged), down to 1/9 at a lone outline texel; past the texture's border the border texel repeats.
    inside = np.pad((a[..., 3] > 0).astype(np.float64), 1, mode="edge")
    cover = sum(inside[dy:dy + h, dx:dx + w] for dy in range(3) for dx in range(3)) / 9.0
    out[..., 3] = np.where(a[..., 3] > 0, np.maximum(old, 255.0 * floor * cover), 0.0)
    return Image.fromarray(np.rint(out).clip(0, 255).astype(np.uint8), "RGBA")


# ---- #141 THE COVENANT SHIELD BAKES (host PC shots 2026-11-10: the generator's bubble "still grey", the dropship's field between the forks "barely see anything") ----------
# Both are shader_transparent_generic (sotr) of 7 stages over 4 maps: map 0 / 1 the Jackal's `shield noise` (slid), map 2 an offset, map 3 the mask. Parity's trace of
# OpenCE (rasterizer/xbox/shader_transparent_generic_preprocessor.c: registers :172-241, input mappings :198-206, final combiner :603-604, combiner count | MUX_MSB :540;
# port/linux/src/nv2a_psh.c: the mappings :111-123, the muxed sum `r0.a >= 0.5 ? CD : AB` :218-224, write back after both portions read :236): a stage is AB + CD, and
#   stages 0-5 build one scalar a_f from the noise alphas, the offset and the mask's alpha (shield_noise_term below, stage by stage);
#   GENERATOR stage 6: rgb = a_f x mask.rgb + (1 - mask.alpha) x V1, V1 = the scenery tag's change colour C (0.459, 0.278, 0.996), going to red with A out (recent
#   shield damage: 0 at rest);
#   DROPSHIP stage 6: rgb = mask.rgb x (a_f + c0), c0 = the stage's constant, teal (0, 0.3294, 0.4235) at A out 0 (the vehicle's function is `zero`: always).
# The PVR draws one texture, so the drawn map (convert_bsp COLOUR_STAGE_PICKS: map 3) is BAKED from that formula; every number below is the tags' own, no colour is picked:
#   generator: rgb = mask.rgb x mean(a_f) + (1 - mask.alpha) x C: the white-violet rim and the thin inside (Gouache's look verdict 2026-11-10: the still texture is
#   enough, the inside stays thin, no moving veins). mean(a_f) is computed from the real maps at the bake (about 0.70 on a50).
#   dropship: rgb = mask.rgb x (a_f + teal) at ONE noise moment (SHIELD_BAKE_MOMENT): the thin blue-white arcs. Its size stays the 64 px of SIDE_CAPS (a30's VRAM).
# ALPHA is written 255 everywhere: `fb add` is ONE x ONE in OpenCE (rasterizer_xbox_transparent_geometry.c:1868-1871), the colour alone is the light added, black adds
# nothing; a build whose model additive pass still weights by the texture's alpha (level.c, before the per-shader ONE x ONE + unlit flag) then draws it at full weight
# too instead of 5 times dimmer (Senior's read of b12). DEPARTURE (Dreamcast: one texture a pass): no crawl; the generator's red on a hit and the stage 0 mix that rises
# with it are not drawn; the arcs are one moment. a10 has generators (7): the same bake there; it is no F78 / F82 display.
SHIELD_NOISE = "characters\\jackal\\bitmaps\\shield noise"
SHIELD_NOISE_SLIDE = ((1.6, 1.1), (1.4, 1.7))   # the u / v slide periods (s) of map 0 and map 1, the same in both tags
SHIELD_BAKE_MOMENT = 0.3                         # s: the noise moment the still texture holds
# WHO ELSE (census of the 23 baked maps, Senior's review 2026-11-10): the bake is keyed by BITMAP, so every shader that DRAWS one of these masks takes it. The dropship's
# mask has one user (its tractor beam). The generator's mask has two: `generator shield`, and the sotr levels\b40\shaders\b40_shaftenergy (b40, c40; its map 3), which
# the port draws by its map 0 (the noise; it has no convert_bsp COLOUR_STAGE_PICKS row), so it never shows this bitmap: unchanged. A pick of map 3 for that shader would
# show the generator's baked tint on the b40 shaft: tests/test_colour_stage_picks.py pins that it has none. All four maps of both shaders have u / v scale 1 and offset 0
# (the tags), so the noise and the offset are sampled at the mask's own uv.
# PRISON DOOR (a50; the same seven stages, Parity's trace): stage 5 writes map 3 := map 3 x c0 (c0 = A out x white), stage 6 rgb = that x (a_f + c1), c1 the stage's
# constant colour 1 = the same teal (0, 0.3294, 0.4235): rgb = P x mask.rgb x (a_f + teal). Its noise is its own `energy plasma` (maps 0 / 1, slide periods 10 / 6 and
# 11 / 7 s), not the Jackal's. P = A out = 1 - the door's position (Parity's trace: a machine's `a in` is its position, OpenCE devices/devices.c:271-345; function 0 is `one`
# scaled by `a in` and INVERTED, objects/objects.c:5365-5372): 1 for the CLOSED door, the state baked here; it falls to 0 as the door opens (the port hides the open door's
# mesh). So stage 0's constant is its UPPER bound, alpha 1 and blue 1 (lower 0.4 / 0.35 is A out 0): the two plasma maps alone drive the noise term, the
# offset map drops out. The door's other permutation, the opaque `prison energy door off` shader, is untouched. VRAM: the 512 x 256 mask was stored at 256 px (23,894 B) and drawn by nobody; the door drew the 128 px plasma (7,510 B).
# Drawn at 256 px it would add 16,384 B to a50, which has about 5.5 KB above its reserve once the generator's texture is in: SIDE_CAPS holds it at 64 px = 3,414 B
# (Lead's call 2026-11-10; Senior's review gate): the door no longer draws the 128 px plasma (7,510 B), so a50 shrinks by 4,096 B IF the plasma leaves VRAM there, and grows
# 3,414 B at worst, inside the margin. 128 px is Gouache's pick: it waits for the b13 a50 VRAM ledger. Census of the 23 baked maps 2026-11-10: on a50 the plasma is
# also maps 0 / 1 of the `shuttle bay doors` sotr, which draws its own map 3 (its pick above this table's: convert_bsp), no layers: nobody draws the plasma on a50
# after this (inferred from the converter's tables; the multiplayer maps' teleporter_shield keeps drawing it, this row does not touch it).
SHIELD_BAKES = {   # the drawn mask bitmap -> its offset map, stage 0's constant (alpha, blue) at A out 0, and the stage 6 colour: a tint (generator) or an added constant (dropship, door); `noise` / `slide`: its own noise map and slide periods when not the Jackal's
    "scenery\\c_field_generator\\bitmaps\\shield mask": {"offset": "scenery\\c_field_generator\\bitmaps\\shield offset", "stage0": (0.25, 0.35), "tint": (0.459, 0.278, 0.996)},
    "vehicles\\c_dropship\\bitmaps\\shield mask": {"offset": "vehicles\\c_dropship\\bitmaps\\shield offset", "stage0": (0.4, 0.35), "add": (0.0, 0.3294, 0.4235)},
    "levels\\a50\\devices\\prison door\\bitmaps\\prison energy door": {"offset": "levels\\a50\\devices\\prison door\\bitmaps\\prison energy door offset", "stage0": (1.0, 1.0), "add": (0.0, 0.3294, 0.4235),
                                                                   "noise": "levels\\a50\\devices\\prison door\\bitmaps\\energy plasma", "slide": ((10.0, 6.0), (11.0, 7.0))},
}


def _shield_wrap(tex, h, w, du=0.0, dv=0.0):
    """tex (float RGBA) sampled on an h x w grid of uv 0..1, slid by (du, dv), wrapped, nearest."""
    th, tw = tex.shape[:2]
    u = (np.arange(w) + 0.5) / w + du
    v = (np.arange(h) + 0.5) / h + dv
    return tex[(np.floor(v * th).astype(int) % th)[:, None], (np.floor(u * tw).astype(int) % tw)[None, :]]


def shield_noise_term(noise, offset, mask, stage0, t=SHIELD_BAKE_MOMENT, slide=SHIELD_NOISE_SLIDE):
    """a_f, the scalar stages 0-5 leave in scratch alpha 0 (h x w, 0..1). noise / offset / mask: float RGBA 0..1; stage0: the stage 0 constant's (alpha, blue).
    Registers are signed -1..1; `clamp x` = max(x, 0), `1 clamp x` = 1 - x, `2` = 2 x - 1, `1 2 clamp x` = 1/2 - x; a muxed alpha takes CD when the INCOMING scratch
    alpha is >= 0.5, else AB."""
    h, w = mask.shape[:2]
    sg = lambda x: np.clip(x, -1.0, 1.0)   # noqa: E731
    u = lambda x: np.clip(x, 0.0, 1.0)     # noqa: E731
    (pu0, pv0), (pu1, pv1) = slide
    n0, n1 = _shield_wrap(noise, h, w, t / pu0, t / pv0)[..., 3], _shield_wrap(noise, h, w, t / pu1, t / pv1)[..., 3]
    m2, m3 = _shield_wrap(offset, h, w)[..., 3], mask[..., 3]
    ca, cb = stage0
    s_rgb, s_a = sg((1.0 - ca) * m2 + ca * n0), sg((1.0 - cb) * 0.5 + cb * n1)                              # stage 0
    s_rgb, s_a = sg(m3 * 0.5 + (1.0 - m3) * u(s_rgb)), sg(m3 * 0.5 + (1.0 - m3) * u(s_a))                  # stage 1
    s_rgb, s_a = sg(u(s_rgb) + (0.5 - u(s_a))), sg(u(s_a) + (0.5 - u(s_rgb)))                               # stage 2
    a3 = sg(4.0 * np.where(s_a >= 0.5, u(s_rgb) ** 2, u(s_a) ** 2))                                         # stage 3 alpha, muxed, scale by 4
    a4 = sg(np.where(a3 >= 0.5, (2.0 * u(a3) - 1.0) ** 2, 0.0))                                             # stage 4 alpha, muxed
    return u(u(a4) + u(a4) * (1.0 - u(a4)))                                                                 # stage 5


def shield_bake(mask_img, noise_img, offset_img, row):
    """mask (PIL RGBA) -> the drawn texture (PIL RGBA, same size, alpha 255) of one SHIELD_BAKES row. Pure: the tests feed it small images."""
    f = lambda im: np.asarray(im.convert("RGBA")).astype(np.float64) / 255.0   # noqa: E731
    mask = f(mask_img)
    a_f = shield_noise_term(f(noise_img), f(offset_img), mask, row["stage0"], slide=row.get("slide", SHIELD_NOISE_SLIDE))
    if "tint" in row:
        rgb = mask[..., :3] * a_f.mean() + (1.0 - mask[..., 3:4]) * np.asarray(row["tint"], np.float64)
    else:
        rgb = mask[..., :3] * (a_f[..., None] + np.asarray(row["add"], np.float64))
    out = np.empty(mask.shape, np.float64)
    out[..., :3] = np.clip(rgb, 0.0, 1.0) * 255.0
    out[..., 3] = 255.0
    return Image.fromarray(np.rint(out).astype(np.uint8), "RGBA")


def apply_shield_bake(m, img, row):
    """The bake hook: the noise and the offset come from the map's own tags."""
    def other(path):
        hits = [t for t in m.find("bitm") if t.path.lower() == path]
        return decode(m, hits[0].node["bitmap data"][0]) if hits and hits[0].node["bitmap data"] else None
    noise = other(row.get("noise", SHIELD_NOISE))
    offset = other(row["offset"])
    if noise is None or offset is None:
        return img
    return shield_bake(img, noise, offset, row)


PC_SHIELD_DUST = "scenery\\c_field_generator\\bitmaps\\c_field_generator_dust"
PC_SHIELD_MASKS = {
    "scenery\\c_field_generator\\bitmaps\\shield mask",
    "powerups\\over shield\\bitmaps\\overshield",
    "characters\\jackal\\bitmaps\\shield mask",
}
PC_TP_SHIELD_MASK = "scenery\\teleporter_shield\\bitmaps\\teleporter_shield_mask"
PC_TP_SHIELD_DUST = "scenery\\teleporter_shield\\bitmaps\\teleporter_shield_dust"
PC_TP_CONE_DUST = "scenery\\teleporter_base\\bitmaps\\teleporter_dust"
PC_TP_VOL_DUST = "scenery\\teleporter_base\\bitmaps\\base volumetric dust"
PC_SHADE_TENDRIL_MASK = "levels\\c20\\devices\\index platform\\bitmaps\\energy tendril mask"
PC_SHADE_SHIELD_NOISE = "characters\\jackal\\bitmaps\\shield noise"
PC_SHADE_TENDRIL_OFFSET = "levels\\c20\\devices\\index platform\\bitmaps\\energy tendril offset"
# Exact Xbox/OpenCE `a50.map` `vehicles\c gun turret\shaders\beam tendril` (sotr) 7-stage constants:
# stage 0 lower bound (A out = 0, fn[0] `turret energy tendril` = `zero`) = (0.4, 0.35),
# stage 6 lower bound constant_color0 = (0.0, 0.329412, 0.423529) cool cyan-teal, blend ONE x ONE.
PC_SHADE_TENDRIL_ROW = {"stage0": (0.4, 0.35), "add": (0.0, 0.329412, 0.423529)}
_PC_SHADE_TENDRIL_OFFSET_CACHE = None


def _pc_shade_tendril_offset(m):
    """Return decoded `energy tendril offset` RGBA image from `m`, else cached from Xbox `a50` (same disc), else None."""
    global _PC_SHADE_TENDRIL_OFFSET_CACHE
    hits = [t for t in m.find("bitm") if t.path.lower() == PC_SHADE_TENDRIL_OFFSET]
    if hits and hits[0].node["bitmap data"]:
        return decode(m, hits[0].node["bitmap data"][0])
    if _PC_SHADE_TENDRIL_OFFSET_CACHE is None:
        try:
            m_a50 = ht.load_map("a50")
            ahits = [t for t in m_a50.find("bitm") if t.path.lower() == PC_SHADE_TENDRIL_OFFSET]
            _PC_SHADE_TENDRIL_OFFSET_CACHE = decode(m_a50, ahits[0].node["bitmap data"][0]).convert("RGBA") if ahits and ahits[0].node["bitmap data"] else False
        except Exception:
            _PC_SHADE_TENDRIL_OFFSET_CACHE = False
    return _PC_SHADE_TENDRIL_OFFSET_CACHE or None


def apply_pc_shade_tendril_bake(m, img):
    """PC-only bake for energy tendril mask (sole user on PC MP maps: vehicles\\c gun turret\\shaders\\beam tendril):
    evaluate OpenCE's exact 7-stage sotr formula via shield_bake (cool electric cyan-blue plasma tendrils, alpha=255,
    FMT_565 + ONE x ONE additive); falls back to retail PC schi map[0].rgb * map[1].rgb if Xbox a50 is unavailable."""
    hits = [t for t in m.find("bitm") if t.path.lower() == PC_SHADE_SHIELD_NOISE]
    noise_img = decode(m, hits[0].node["bitmap data"][0]) if hits and hits[0].node["bitmap data"] else None
    offset_img = _pc_shade_tendril_offset(m)
    if noise_img is not None and offset_img is not None:
        return shield_bake(img, noise_img, offset_img, PC_SHADE_TENDRIL_ROW)
    src = np.asarray(img.convert("RGBA"), dtype=np.float64) / 255.0
    h, w = src.shape[:2]
    rgb = src[..., :3]
    if noise_img is not None:
        noise = np.asarray(noise_img.convert("RGBA"), dtype=np.float64) / 255.0
        n_wrap = _shield_wrap(noise, h, w, 0.0, SHIELD_BAKE_MOMENT / 1.1)
        rgb = rgb * n_wrap[..., :3]
    out = np.empty(src.shape, dtype=np.float64)
    out[..., :3] = np.clip(rgb, 0.0, 1.0) * 255.0
    out[..., 3] = 255.0
    return Image.fromarray(np.rint(out).astype(np.uint8), "RGBA")


def apply_pc_tp_shield_mask_bake(img):
    """PC-only bake for teleporter_shield_mask: preserve rounded black corners, restore rich OpenCE
    emerald-teal portal glow across the interior without SRCALPHA squaring, and set alpha=255 (FMT_565)."""
    src = np.asarray(img.convert("RGBA"), dtype=np.float64) / 255.0
    g = src[..., 1]
    a = src[..., 3]
    corner = (g < 4.0 / 255.0) & (a < 4.0 / 255.0)
    m = np.clip(a / 0.38, 0.0, 1.0)
    vis = np.where(a >= 0.02, 1.0, 0.0)
    r = (26.0 / 255.0) * (g ** 2.0) + (6.0 / 255.0) * m
    gr = (235.0 / 255.0) * (g ** 0.78) + (42.0 / 255.0) * m * (0.65 + 0.35 * g)
    b = (56.0 / 255.0) * (g ** 1.4) + (30.0 / 255.0) * m * (0.75 + 0.25 * g)
    out = np.zeros(src.shape, dtype=np.float64)
    out[..., 0] = np.where(corner, 0.0, r * vis)
    out[..., 1] = np.where(corner, 0.0, gr * vis)
    out[..., 2] = np.where(corner, 0.0, b * vis)
    out[..., :3] = np.clip(out[..., :3], 0.0, 1.0) * 255.0
    out[..., 3] = 255.0
    return Image.fromarray(np.rint(out).astype(np.uint8), "RGBA")


def apply_pc_tp_shield_dust_bake(img):
    """PC-only bake for teleporter_shield_dust (sole user: teleporter_shield): high-contrast
    emerald-cyan swirling plasma veins with black valleys (zero haze/corner bleed), alpha=255 (FMT_565)."""
    src = np.asarray(img.convert("RGBA"), dtype=np.float64) / 255.0
    lum = src[..., :3].mean(axis=-1)
    v = np.clip((lum - 0.28) / 0.42, 0.0, 1.0) ** 1.55
    out = np.empty(src.shape, dtype=np.float64)
    out[..., 0] = np.clip((34.0 / 255.0) * v, 0.0, 1.0) * 255.0
    out[..., 1] = np.clip((165.0 / 255.0) * v, 0.0, 1.0) * 255.0
    out[..., 2] = np.clip((78.0 / 255.0) * v, 0.0, 1.0) * 255.0
    out[..., 3] = 255.0
    return Image.fromarray(np.rint(out).astype(np.uint8), "RGBA")


def apply_pc_tp_cone_bake(m, img):
    """PC-only bake for teleporter_dust (sole user: teleporter_cone): multiply vertical emerald
    gradient by dual-offset base volumetric dust wisps, smooth top fade to pure black, scaled to
    0.52x so two counter-rotating additive layers + |N.V| facing fade match OpenCE translucent mist."""
    grad_img = img.convert("RGBA")
    if grad_img.size != (64, 64):
        grad_img = grad_img.resize((64, 64), Image.BICUBIC)
    grad = np.asarray(grad_img, dtype=np.float64) / 255.0
    h, w = grad.shape[:2]
    rgb = grad[..., :3]
    hits = [t for t in m.find("bitm") if t.path.lower() == PC_TP_VOL_DUST]
    if hits and hits[0].node["bitmap data"]:
        dust = np.asarray(decode(m, hits[0].node["bitmap data"][0]).convert("RGBA"), dtype=np.float64) / 255.0
        d0 = _shield_wrap(dust, h, w, 0.13, 0.21)[..., :3].mean(axis=-1)
        d1 = _shield_wrap(dust, h, w, 0.67, 0.53)[..., :3].mean(axis=-1)
        d = 0.55 * d0 + 0.45 * d1
        d_mean = float(d.mean())
        if d_mean > 1.0e-4:
            mod = np.clip(0.25 + 1.15 * (d / d_mean), 0.15, 1.65) ** 1.25
            rgb = rgb * mod[..., None]
    y = (np.arange(h, dtype=np.float64) + 0.5) / h
    top_env = np.clip((y - 0.12) / 0.28, 0.0, 1.0) ** 1.3
    rgb = rgb * top_env[:, None, None] * 0.38
    out = np.empty(grad.shape, dtype=np.float64)
    out[..., :3] = np.clip(rgb, 0.0, 1.0) * 255.0
    out[..., 3] = 255.0
    return Image.fromarray(np.rint(out).astype(np.uint8), "RGBA")


def apply_pc_shield_bake(m, img):
    """PC retail scex shields pre-tint their mask RGB and modulate with c_field_generator_dust.
    Keep corners pure black for additive blending, add subtle dust veins, and set alpha = 255
    so ONE x ONE / alpha-weighted additive draws at full campaign brightness (matching a50)."""
    mask = np.asarray(img.convert("RGBA"), dtype=np.float64) / 255.0
    rgb = mask[..., :3]
    hits = [t for t in m.find("bitm") if t.path.lower() == PC_SHIELD_DUST]
    if hits and hits[0].node["bitmap data"]:
        dust = np.asarray(decode(m, hits[0].node["bitmap data"][0]).convert("RGBA"), dtype=np.float64) / 255.0
        h, w = mask.shape[:2]
        d0 = _shield_wrap(dust, h, w, 0.19, 0.27)[..., :3].mean(axis=-1)
        d1 = _shield_wrap(dust, h, w, 0.61, 0.43)[..., :3].mean(axis=-1)
        d = 0.5 * (d0 + d1)
        d_mean = float(d.mean())
        if d_mean > 1.0e-4:
            mod = np.clip(0.80 + 0.25 * (d / d_mean), 0.75, 1.30)
            rgb = rgb * mod[..., None]
    out = np.empty(mask.shape, np.float64)
    out[..., :3] = np.clip(rgb, 0.0, 1.0) * 255.0
    out[..., 3] = 255.0
    return Image.fromarray(np.rint(out).astype(np.uint8), "RGBA")


def _vq_blocks(levels_px):
    """The 2 x 2 blocks of every mip level, largest first, in vq_encode's texel order."""
    out = []
    for lv in levels_px:
        if lv.shape[0] == 1:   # a 1 x 1 level is stored as a replicated 2 x 2 block
            lv = np.repeat(np.repeat(lv, 2, 0), 2, 1)
        out.append(np.stack([lv[0::2, 0::2], lv[1::2, 0::2], lv[0::2, 1::2], lv[1::2, 1::2]], -1))
    return out


def _codebook(centers, fmt):
    """vq_encode's requantisation of cluster means back to 16 bit codebook entries."""
    cb = np.zeros((len(centers), 4), np.uint16)
    for i, c in enumerate(centers):
        c = np.clip(np.rint(c.reshape(4, 4)), 0, None)
        if fmt == FMT_565:
            cb[i] = (c[:, 0].astype(np.uint16) << 11) | (np.clip(c[:, 1] * 2, 0, 63).astype(np.uint16) << 5) | c[:, 2].astype(np.uint16)
        elif fmt == FMT_1555:
            cb[i] = (((c[:, 3] > 15).astype(np.uint16)) << 15) | (c[:, 0].astype(np.uint16) << 10) | (c[:, 1].astype(np.uint16) << 5) | c[:, 2].astype(np.uint16)
        else:
            cb[i] = (np.clip(c[:, 3] / 2, 0, 15).astype(np.uint16) << 12) | (np.clip(c[:, 0] / 2, 0, 15).astype(np.uint16) << 8) | \
                    (np.clip(c[:, 1] / 2, 0, 15).astype(np.uint16) << 4) | np.clip(c[:, 2] / 2, 0, 15).astype(np.uint16)
    return cb


def _vq_blob(cb, assign, blocks_per_level):
    """vq_encode's blob: the 256 entry codebook, then the twiddled indices of every level, smallest first."""
    out = bytearray(cb.astype("<u2").tobytes())
    pos, pieces = 0, []
    for b in blocks_per_level:
        n = b.shape[0] * b.shape[1]
        idx = assign[pos:pos + n].reshape(b.shape[0], b.shape[1]).astype(np.uint8)
        pos += n
        t, lin = twiddle_order(idx.shape[1], idx.shape[0])
        tw = np.empty(idx.size, np.uint8)
        tw[t] = idx.reshape(-1)[lin]
        pieces.append(tw.tobytes())
    for p in pieces[::-1]:
        out += p
    return bytes(out)


def vq_encode_alpha_locked(px_today, px_new, fmt, iters=10):
    """ARGB4444 VQ whose ALPHA PLANE IS BYTE IDENTICAL to today's encode of `px_today` (the VQ every blended texture gets), with the COLOUR re-clustered from `px_new`.
    Today's clustering gives every 2 x 2 block an entry and so an alpha pattern (4 nibbles). The blocks are grouped by that pattern; a group whose pattern is fully non transparent
    (every nibble > 0) is re-clustered on its own, with as many entries as today's group used, on the new colours with the alpha forced to the pattern: every block keeps its pattern, so
    the decoded alpha of every texel (and so every 0 <-> > 0 and 255 <-> < 255 decision, every filtered edge) is today's. A group with any fully transparent texel (the edge / clear blocks)
    keeps today's entries and colours untouched. -> (blob, info); the blob has today's size."""
    assert fmt == FMT_4444
    blocks_t = _vq_blocks(px_today)
    all_t = np.concatenate([b.reshape(-1, 4) for b in blocks_t])
    centers_t, assign_t = kmeans(unpack_vec(all_t, fmt).reshape(len(all_t), 16), iters=iters)
    cb_t = _codebook(centers_t, fmt)
    pat_entry = ((cb_t >> 12) & 15).astype(np.int64)            # (256, 4) alpha nibbles of every entry
    pat_block = pat_entry[assign_t]                              # (N, 4) the alpha pattern every block keeps
    weights = np.array([1, 16, 256, 4096], np.int64)
    key_entry, key_block = pat_entry @ weights, pat_block @ weights
    blocks_n = _vq_blocks(px_new)
    all_n = np.concatenate([b.reshape(-1, 4) for b in blocks_n]).astype(np.uint16)
    all_n = (all_n & 0x0FFF) | (pat_block.astype(np.uint16) << 12)   # the new colours under today's alpha
    vecs_n = unpack_vec(all_n, fmt).reshape(len(all_n), 16)
    cb_new, assign_new = cb_t.copy(), assign_t.copy()
    used = np.bincount(assign_t, minlength=256) > 0
    groups = changed = 0
    for key in np.unique(key_block):
        sel = key_block == key
        ents = [j for j in range(256) if used[j] and key_entry[j] == key]
        pat = pat_entry[ents[0]]
        if (pat == 0).any():
            continue   # edge / clear blocks: today's entries, colours and bleed untouched
        centers, a = kmeans(vecs_n[sel], k=len(ents), iters=iters)
        live = np.unique(a)
        cbg = _codebook(centers[live], fmt)
        cbg = (cbg & 0x0FFF) | (pat[None, :].astype(np.uint16) << 12)   # alpha exactly the pattern
        remap = np.full(len(centers), -1, np.int64)
        for rank, t in enumerate(live):
            cb_new[ents[rank]] = cbg[rank]
            remap[t] = ents[rank]
        assign_new[sel] = remap[a]
        groups += 1
        changed += int(sel.sum())
    assert ((cb_new[assign_new] >> 12) & 15 == pat_block).all()   # the alpha pattern of every block is today's: the alpha plane cannot differ
    return _vq_blob(cb_new, assign_new, blocks_t), dict(groups=groups, blocks=len(all_t), blocks_recoloured=changed)


def dither_pack4444(rgba):
    """RGBA uint8 -> ARGB4444 pixels: colour rounded after an ordered dither, alpha TRUNCATED exactly as pack_pixels does (it is replaced by today's pattern anyway)."""
    h, w = rgba.shape[:2]
    thr = np.tile(BAYER8, (h // 8 + 1, w // 8 + 1))[:h, :w]
    f = rgba.astype(np.float32) / 255.0

    def q(c, shift):
        return np.clip(np.floor(c * 15 + 0.5 + np.roll(thr, shift, axis=1)), 0, 15).astype(np.uint16)
    return ((rgba[..., 3].astype(np.uint16) >> 4) << 12) | (q(f[..., 0], 0) << 8) | (q(f[..., 1], 3) << 4) | q(f[..., 2], 5)


DITHER_MASK_WORDS = ("multipurpose", "multi", "mask")   # parity's cluster review 2026-10-30: a bitmap whose LAST path part holds one of these is DATA (a multipurpose / change colour / reflection mask), not colour; the dither noise moves mask values: it keeps today's bytes


def dither_excluded(path):
    last = path.lower().split("\\")[-1]
    return any(w in last for w in DITHER_MASK_WORDS)


DITHER_BLENDED = True   # parity PASS 2026-10-31 (docs/plans/PALETTE_TEXTURES.md section 7, tracker F67): the blended ARGB4444 textures take the alpha locked path under the gate below. The decoded alpha of every texel of every mip is today's.
DITHER_BLEND_FRACTION = 0.2   # a BLENDED gradient: at least this share of the texels has an alpha strictly between clear and opaque (a cutout is > 98 % extremes and is ARGB1555)
DITHER_SKY_SMOOTH = 0.15      # a `sky\` bitmap (planets, rings, fog bands) is only 3-7 % between clear and opaque: it takes the path when this share of its VISIBLE texels is smooth instead
DITHER_RMSE_RISE = 0.5        # any other blended bitmap: a candidate may not raise the visible-texel colour RMSE (vs the source) by more than this (sky is exempt: her approved dither trade, parity 2026-10-31)
DITHER_SCROLL_WORDS = ("offset",)   # a scrolled copy of a map (c_dropship `shield offset`, `energy tendril offset`): a fixed Bayer grid shimmers under a slide
FLOW_BITMAPS = set()      # bitmap tag indices a flowing river / waterfall / coolant material draws (convert_bsp.river_flow: shape + picture) or a chicago / generic shader slides (texanim.map_animates): never dithered
ALPHA_TESTED = set()      # bitmap tag indices an alpha tested shader environment (flag bit 0) draws as its base map: the cull test keeps today's bytes (the alpha plane is identical anyway)


def blended_class(src_rgba):
    a = src_rgba[..., 3]
    return float(((a >= 8) & (a <= 247)).mean()) >= DITHER_BLEND_FRACTION


def blended_excluded(tag_index, path):
    """A blended 4444 bitmap that keeps today's bytes whatever its gradient: a decal (bullet holes, wall decals: crisp stamps, parity 2026-10-30), a flowing / sliding map, a scrolled copy,
    or the base map of an alpha tested senv. (The mask words are dither_excluded, tested by the same hook.)"""
    p = path.lower()
    last = p.split("\\")[-1]
    return ("decal" in last or "\\decals" in p or "bullet holes" in p or tag_index in FLOW_BITMAPS or tag_index in ALPHA_TESTED or any(w in last for w in DITHER_SCROLL_WORDS))


def alpha_tested_bitmaps(m):
    """Base map tag indices of every shader environment with the alpha tested flag (OpenCE shader_environment_flags bit 0)."""
    out = set()
    for t in m.tags:
        if t.cls == "senv" and int(str(t.node["shader environment flags"])) & 1:
            bmap = t.node["base map"]
            if bmap and getattr(bmap, "tag", None):
                out.add(bmap.tag.index)
    return out


def flow_bitmaps(m):
    """Bitmaps a slide moves: both maps of every flowing river / waterfall / coolant chicago (convert_bsp.river_flow) and every map a chicago / generic shader animates (texanim.map_animates)."""
    import convert_bsp as cbsp   # lazy, as the vehicle path (convert_bsp imports this module)
    import texanim as ta
    from types import SimpleNamespace
    out = set()
    for t in m.tags:
        if t.cls not in ("schi", "scex", "sotr"):
            continue
        n = t.node
        maps = list((n["maps 4 stage"] or n["maps 2 stage"]) if t.cls == "scex" else n["maps"] or [])
        for mp in maps:
            if mp["map"] and getattr(mp["map"], "tag", None) and ta.map_animates(mp):
                out.add(mp["map"].tag.index)
        if t.cls == "schi" and cbsp.river_flow(SimpleNamespace(tag=t, cls=t.cls, path=t.path)):
            out.update(mp["map"].tag.index for mp in maps[:2] if mp["map"])
    return out


def dither_vq_blended_choice(levels, px_today, fmt, iters, sky=False):
    """ARGB4444 blended gradient: today's blob, or an alpha locked re-encode of the colour (round / dither), the one with the lowest banding_score on the texels that show
    (alpha >= 16). -> (blob, name, info) or (None, reason, None). The alpha plane of every candidate is today's by construction (vq_encode_alpha_locked) and is asserted again here.
    The gate: a `sky` bitmap needs DITHER_SKY_SMOOTH of its visible texels smooth; any other needs blended_class and DITHER_SMOOTH_FRACTION of all texels smooth AND a candidate whose
    visible colour RMSE stays within DITHER_RMSE_RISE of today's (the choice keeps today's blob otherwise)."""
    imgs = [np.asarray(l).astype(np.uint8) for l in levels]
    side = imgs[0].shape[0]
    if imgs[0].shape[1] != side or fmt != FMT_4444 or not (sky or blended_class(imgs[0])):
        return None, "not a square blended 4444", None
    src = imgs[0]
    vis = src[..., 3] >= 16
    mask = smooth_mask(src) & vis
    if mask.sum() < 64 or (mask.sum() < DITHER_SKY_SMOOTH * max(int(vis.sum()), 1) if sky else mask.mean() < DITHER_SMOOTH_FRACTION):
        return None, "not smooth", None
    today = vq_encode(px_today, fmt, None, iters)
    dec_today = decode_vq_level0(today, side, fmt)

    def rmse(dec):
        d = dec[..., :3].astype(np.float32) - src[..., :3].astype(np.float32)
        return float(np.sqrt((d[vis] ** 2).mean())) if vis.any() else 0.0
    base_rmse = rmse(dec_today)
    best = (banding_score(src, dec_today, mask), today, "current", None)
    for name, px in (("round", [pack_pixels_rounded(a, fmt) for a in imgs]), ("dither", [dither_pack4444(a) for a in imgs])):
        blob, info = vq_encode_alpha_locked(px_today, px, fmt, iters)
        dec = decode_vq_level0(blob, side, fmt)
        assert len(blob) == len(today) and np.array_equal(dec[..., 3], dec_today[..., 3]), "the alpha plane must be today's"
        if not sky and rmse(dec) > base_rmse + DITHER_RMSE_RISE:
            continue
        score = banding_score(src, dec, mask)
        if score < best[0] - 1e-9:
            best = (score, blob, name, info)
    return best[1], best[2], best[3]


def raw_encode(levels_px):
    """Twiddled uncompressed mip chain, smallest first, with the PVR 6-byte pad ahead of the 1x1 texel."""
    out = bytearray(b"\0\0\0\0\0\0")
    for lv in levels_px[::-1]:
        out += twiddled_bytes(lv)
    return bytes(out)


def choose(bm, bd, path, detail_slot=False):
    """(category, limit) for a bitmap tag; None category -> skip."""
    usage, btype, fmt = bm["usage"], bm["type"], bd["format"]
    if path in KEEP_ORIGINAL:
        return "default", 1024
    path = path.lower()
    parts = path.split("\\")
    if len(parts) == 3 and parts[0] == "levels" and fmt != "p8 bump":  # BSP lightmap atlas, named after the BSP
        return "lightmap", 256
    if fmt == "p8 bump":
        return "bump", LIMIT["detail"]
    if usage in ("height map", "vector map"):
        return None, 0
    if btype == "interface bitmaps" or "\\ui\\" in path or "\\hud" in path or path.startswith("ui\\"):
        return "interface", LIMIT["interface"]
    if bd["type"] == "3d texture":
        return None, 0
    if bd["type"] == "cube map":
        return "cube", LIMIT["cube"]
    if path.startswith("sky\\"):   # the sky fills the screen: larger, and rectangles keep their aspect (clouds are 1024x128)
        return "sky", LIMIT["sky"]
    if usage == "detail map":
        return "detail", LIMIT["detail"]
    if btype == "sprites":
        return "sprite", (256 if (IS_PC and path == PC_CLOUD_FIRE) else LIMIT["sprite"])
    if path in HIRES512_BITMAPS or _pc_terrain_hires512(path):
        return "default", HIRES512_SIDE
    if path in HIRES_BITMAPS or path in HIRES_BY_MAP.get(MAP_ID, ()) or (IS_PC and path in PC_HIRES_BITMAPS):
        return "default", HIRES_TEXTURE_LIMIT
    if path.startswith("levels\\") and not detail_slot:   # a WORLD base map (BSP materials, the level's own device / scenery maps): 256 px, the Xbox's own pixels at 4x today's texels (docs/plans/WORLD_LOOK.md item 1, 2026-10-31); detail, env, ui, sky, sprite, lightmap are decided above
        return "default", WORLD_TEXTURE_LIMIT
    return "default", LIMIT["default"]


def side_for(w, h, limit):
    g = int(round((w * h) ** 0.5))
    s = 8
    while s < g and s < limit:
        s *= 2
    return min(max(s, 8), limit)


def rect_for(w, h, limit):
    """(width, height) keeping the aspect of a power-of-two bitmap, the longer side at most limit, the shorter at least 8."""
    scale = min(1.0, limit / max(w, h))
    return max(int(w * scale), 8), max(int(h * scale), 8)


def target_size(path, w, h, cat, limit):
    """PVR upload dimensions. Named wide BSP trims retain their horizontal authored detail; skies retain aspect generally."""
    wide = WIDE_BITMAP_SIZES.get(path.lower())
    if wide:
        return wide
    if path.lower() in HIRES512_BITMAPS or _pc_terrain_hires512(path):
        return min(hero512_twin_side(w, h), limit), 0   # never upscaled
    if cat == "sky" and w != h:
        return rect_for(w, h, limit)
    if path.lower() in PAL8_BITMAPS:
        return min(side_for(w, h, limit), PAL8_BITMAPS[path.lower()]), 0   # #405
    if path.lower() in SIDE_CAPS and MAP_ID not in SIDE_CAP_SKIP_MAPS.get(path.lower(), ()):
        return min(side_for(w, h, limit), SIDE_CAPS[path.lower()]), 0   # #141: the dropship beam's colour map, the jackal shield noise (not a10)
    if IS_PC and path.lower() == PC_TP_CONE_DUST:
        return 64, 0
    if IS_PC and path.lower() == PC_SHADE_TENDRIL_MASK:
        return 64, 0
    return side_for(w, h, limit), 0


def apply_texture_override(tag, img):
    """The imported PNG (import_3d.texture_override_path) in place of the decoded base image, resized to its size, alpha kept."""
    f = i3.texture_override_path(MAP_ID, edit_stem(tag))
    if f is None:
        return img
    with Image.open(f) as src:
        has_alpha = src.mode in ("RGBA", "LA", "PA") or "transparency" in src.info
        new = src.convert("RGBA")
    if not has_alpha and np.asarray(img.convert("RGBA"))[..., 3].min() < 250:
        print(f"  WARNING import/3d: {f.name} has no alpha channel but the original bitmap does (cutouts / translucency): the edit is opaque; save it as RGBA")
    if new.size != img.size:
        new = new.resize(img.size, Image.LANCZOS)
    print(f"  import/3d: texture {f.name} replaces tag {tag.index}")
    return new


def opaque_flatten(img):
    """An opaque_at_runtime texture (RGB565, alpha never read): the alpha made 255 so the LANCZOS / BOX resize of mip_chain weights every texel's own RGB
    (PIL premultiplies RGBA before it resizes, so an alpha 0 texel with lit RGB went black or dotted into its neighbours). convert("RGB") first: P and LA modes work."""
    return img.convert("RGB").convert("RGBA")


def sky_dome_pictures(m):
    """Blue maps of skies drawn opaque (convert_bsp.sky_dome_opaque): their alpha is never read, so RGB565 and no black mips from alpha 0 texels. A tag any other shader uses keeps its alpha."""
    from types import SimpleNamespace
    import convert_bsp as cbsp   # lazy, as the vehicle path
    domes, others = set(), set()
    classes = ("schi", "scex") if getattr(m, "is_pc", False) else ("schi",)
    for cls in classes:
        for t in m.find(cls):
            s = SimpleNamespace(tag=t, cls=t.cls, path=str(t.path))
            maps = (t.node["maps 4 stage"] or t.node["maps 2 stage"]) if cls == "scex" else t.node["maps"]
            if cbsp.sky_dome_opaque(s):
                domes.add(maps[-1]["map"].tag.index)
            else:
                others.update(mp["map"].tag.index for mp in maps if mp["map"])
    return frozenset(domes - others)


def opaque_at_runtime(tag_index, cat, bi, veh, cc):
    """True when this base map's alpha is never read (opaque_runtime table) and no bake hook gives its alpha a job."""
    return ((MAP_ID != "a10" or tag_index in RELIEF_FROM_BUMP or tag_index in CLEAN_BASES) and cat == "default" and bi == 0 and tag_index in OPAQUE_AT_RUNTIME and tag_index not in OPAQUE_EXCLUDE
            and not veh and cc is None and tag_index not in CC_COPIES and tag_index not in ALPHA_FROM_BUMP and tag_index not in TINT and tag_index not in REFLECT and tag_index not in WEAR
            and tag_index not in globals().get("EMBOSS_BUMP", ()))   # F-BEAUTY-BUMP (a10 / a50 branches): its relief is colour only, but the map keeps its decided format


def pc_terrain_detail_table(m):
    """PC-only: base bitmap tag index -> senv node for macro ground/cliff/rock/snow/ice terrain shaders.
    Because MP runs VIDEO_PRESET_PERFORMANCE (detail_distance = 0, TEXCAP_SIDE = 128), baking a mip-safe
    detail + subtle bump relief pass directly into the base map restores crisp terrain with 0 extra VRAM."""
    out = {}
    if not getattr(m, "is_pc", False):
        return out
    keys = ("ground", "grass", "snow", "sand", "cliff", "rock", "ice", "dirt", "beach", "canyon")
    for t in m.find("senv"):
        n = t.node
        bm = n["base map"].tag if n["base map"] and n["base map"].tag else None
        if bm is None or bm.index in out:
            continue
        p = (t.path + " " + bm.path).lower()
        if not any(k in p for k in keys):
            continue
        if any(skip in p for skip in ("metal", "tubes", "decor_strip", "emblem", "flagstand", "base_roof")):
            continue
        if (n["primary detail map"] and n["primary detail map"].tag) or (n["secondary detail map"] and n["secondary detail map"].tag) or (n["bump map"] and n["bump map"].tag):
            out[bm.index] = n
    return out


def _tile_detail(m, dep, target_hw, tiles):
    """Decode a detail map and tile it `tiles x tiles` seamlessly across target_hw (H, W) as float32 0..1 RGB."""
    if not dep or not dep.tag:
        return None
    bds = dep.tag.node["bitmap data"]
    if not bds:
        return None
    dimg = decode(m, bds[0])
    if dimg is None:
        return None
    th, tw = target_hw
    cw = max(16, tw // tiles)
    ch = max(16, th // tiles)
    small = np.asarray(dimg.convert("RGB").resize((cw, ch), Image.BICUBIC), np.float32) / 255.0
    yy = np.arange(th) % ch
    xx = np.arange(tw) % cw
    return small[yy[:, None], xx[None, :]]


def apply_pc_terrain_detail_bake(m, img, senv_node):
    """PC-only: preserve clean original Halo PC terrain base RGB (runtime detail layer 0 supplies
    real tiled micro-detail) and add subtle Sobel height-bump relief where height maps exist."""
    rgba = np.asarray(img.convert("RGBA"), np.float32) / 255.0
    rgb = rgba[..., :3].copy()
    alpha = rgba[..., 3:4]
    h, w = rgb.shape[:2]
    # Subtle Sobel relief from PC x8r8g8b8/a8r8g8b8 height bump maps
    bump = senv_node["bump map"]
    if bump and bump.tag and bump.tag.node["bitmap data"]:
        bbd = bump.tag.node["bitmap data"][0]
        if bbd["format"] in ("x8r8g8b8", "a8r8g8b8"):
            bimg = decode(m, bbd)
            if bimg is not None:
                hf = np.asarray(bimg.convert("L").resize((w, h), Image.BILINEAR), np.float32) / 255.0
                gy = np.roll(hf, -1, axis=0) - np.roll(hf, 1, axis=0)
                gx = np.roll(hf, -1, axis=1) - np.roll(hf, 1, axis=1)
                shade = np.clip(1.0 + (-gx * 0.55 - gy * 0.65) * 1.4, 0.72, 1.28)
                rgb = np.clip(rgb * shade[..., None], 0.0, 1.0)
    out = np.empty_like(rgba)
    out[..., :3] = rgb
    out[..., 3:4] = alpha
    return Image.fromarray(np.rint(out * 255.0).clip(0, 255).astype(np.uint8), "RGBA")


def convert_tag(m, tag, cc=None, twin=None, legacy=False):
    """cc: (rgb, multipurpose tag) bakes a change colour copy of bitmap 0 (cc_copies). twin: (detail tag, su, sv, func) bakes the far Pelican's base x detail (far_twin_table). legacy: bitmap 0 with the ORIGINAL relief (RELIEF_LEGACY)."""
    node = tag.node
    info = {"tag": tag.index, "name": tag.path, "type": node["type"], "usage": node["usage"], "sequences": []}
    for seq in node["bitmap group sequence"]:
        info["sequences"].append({"name": seq["name"], "first": seq["first bitmap index"], "count": seq["bitmap count"],
                                  "sprites": [{"bitmap": s["bitmap index"], "left": s["left"], "right": s["right"],
                                               "top": s["top"], "bottom": s["bottom"], "reg": s["registration point"]}
                                              for s in seq["sprites"]]})
    entries = []
    bds = node["bitmap data"]
    for bi, bd in enumerate(bds):
        sub = {"w": bd["width"], "h": bd["height"], "format": bd["format"]}
        cat, limit = choose(node, bd, tag.path, tag.index in DETAIL_SLOT)
        if IS_PC and tag.path.lower() == PC_CLOUD_FIRE and bi != 0:
            limit = LIMIT["sprite"]   # Keep unused cloud fire[1] at 64 px to save ~20 KB VRAM
        if tag.index in ENV_CUBES and bi == 0 and bd["type"] == "cube map":
            cat, limit = "env", er.SPHERE_SIDE
        veh = VEHICLE.get(tag.index) if cat == "default" else None
        if veh:
            limit = min(veh["side"], VEHICLE_SIDE_CAP.get(tag.path.lower(), veh["side"]))
        if twin is not None:   # #175: the far twin keeps its 128 px whatever the hull base map's budget is
            limit = min(limit, FAR_TWIN_SIDE)
        if cat is None:
            sub["skipped"] = f"{bd['type']} {bd['format']} {node['usage']}"
            info.setdefault("data", []).append(sub)
            entries.append(None)
            continue
        if cat == "bump":
            w, h = bd["width"], bd["height"]
            data = _bitmap_raw(m, bd)
            indices = morton_unswizzle(data, w, h, 1)[..., 0] if bd["flags"] & 8 else np.frombuffer(data[:w*h], np.uint8).reshape(h, w)
            side = side_for(w, h, torch_bump.side(MAP_ID, tag.path) or BUMP_SIDE)   # F-TORCH-BUMP-B40: a listed map's live bumps at their own side
            normals = pvr_bump.normal_vectors(indices)
            blob = twiddled_bytes(pvr_bump.encode_vectors(normals, side))
            img = Image.fromarray(np.clip((normals + 1) * 127.5, 0, 255).astype(np.uint8), "RGB")
            sub.update(side=side, height=0, fmt=FMT_BUMP, flags=F_TWIDDLE, mips=1, bytes=len(blob), cat=cat)
            info.setdefault("data", []).append(sub)
            entries.append((tag.index, w, h, side, 0, FMT_BUMP, F_TWIDDLE, 1, blob, img))
            continue
        img = er.sphere_for_tag(m, tag) if cat == "env" else decode(m, bd)
        if img is None:
            sub["skipped"] = f"unsupported format {bd['format']}"
            info.setdefault("data", []).append(sub)
            entries.append(None)
            continue
        if cat == "lightmap":
            img = dilate_lightmap(img)   # every page: the per-pixel lightmap layer must not sample the padding (convert_bsp LIGHTMAP_LAYER)
        if bi == 0 and USE_IMPORT and cat not in ("env", "bump"):
            img = apply_texture_override(tag, img)
        if bi == 0 and cc is not None and len(cc) == 3:   # a Chief bot's armour: the UNTINTED map tinted with the bot's colour, as the player's own bake is (not the olive map times a colour)
            img = apply_tint(m, img.convert("RGBA"), (cc[1], cc[0]))
            img = detail_and_reflection(m, img, tag.index, True)   # F-CHIEF-DETAIL-BAKE: the bots' Chief maps too
            if WEAR_BAKE_ON and tag.index in WEAR:
                img = apply_wear(m, img, WEAR[tag.index])
        else:
            if bi == 0 and tag.index in TINT:
                img = apply_tint(m, img, TINT[tag.index])
            if bi == 0:   # F-CHIEF-DETAIL-BAKE: the detail and a tinted map's reflection in the shader's order (the hands: detail only)
                img = detail_and_reflection(m, img, tag.index, tag.index in TINT)
            if bi == 0 and tag.index in GLOW_BAKE:   # #102
                img = apply_glow(m, img, GLOW_BAKE[tag.index])
                if WEAR_BAKE_ON and tag.index in WEAR:
                    img = apply_wear(m, img, WEAR[tag.index])
            if bi == 0 and cc is not None:
                img = apply_cc_copy(m, img.convert("RGBA"), cc[0], cc[1])
        if bi == 0 and twin is not None:   # #175: before the vehicle bake, so the twin takes the same luma treatment as the base map
            img = apply_detail_bake(m, img, twin)
        if bi == 0 and tag.path.lower() == WINDSHIELD_MASK:
            img = apply_windshield_sheen(m, img) if MAP_ID == "a10" else apply_windshield_fresnel(m, img)   # a10 frozen: sheen A; every other map: her fresnel (F-WARTHOG-GLASS-FRESNEL)
        if bi == 0 and tag.path.lower() in SHIELD_BAKES:   # #141: the generator shield and the dropship field, baked from the PC stage formula (every map)
            img = apply_shield_bake(m, img, SHIELD_BAKES[tag.path.lower()])
        if IS_PC and bi == 0 and tag.path.lower() in PC_SHIELD_MASKS:
            img = apply_pc_shield_bake(m, img)
        if IS_PC and bi == 0 and tag.path.lower() == PC_TP_SHIELD_MASK:
            img = apply_pc_tp_shield_mask_bake(img)
        if IS_PC and bi == 0 and tag.path.lower() == PC_TP_SHIELD_DUST:
            img = apply_pc_tp_shield_dust_bake(img)
        if IS_PC and bi == 0 and tag.path.lower() == PC_TP_CONE_DUST:
            img = apply_pc_tp_cone_bake(m, img)
        if IS_PC and bi == 0 and tag.path.lower() == PC_SHADE_TENDRIL_MASK:
            img = apply_pc_shade_tendril_bake(m, img)
        if bi == 0 and tag.index in ALPHA_FROM_BUMP:
            img = apply_bump_alpha(m, img, ALPHA_FROM_BUMP[tag.index])
        if bi == 0 and legacy:   # F-BUMP-RELIEF-SET: the original bake of this base (the old key light, no campaign sampling), none where only the campaign pairs held it
            old_bump, old_scale = RELIEF_LEGACY[tag.index]
            if old_bump is not None:
                img = mrel.apply_relief(img, mrel.bump_normals(m, old_bump, img.size, morton_unswizzle, old_scale, None), None)
                sub["relief"] = old_bump.path
        elif bi == 0 and tag.index in RELIEF_FROM_BUMP:   # after the alpha: the cut-out stays, only the colour takes the relief
            img = mrel.apply_relief(img, mrel.bump_normals(m, RELIEF_FROM_BUMP[tag.index], img.size, morton_unswizzle, RELIEF_SCALE.get(tag.index, 1.0), MAP_ID), MAP_ID)   # F-RELIEF-BAKE-B21: a campaign map's key and sampling, any other map the old bake
            sub["relief"] = RELIEF_FROM_BUMP[tag.index].path
        if bi == 0 and tag.path.lower() in CORTANA_SCALED:
            img = apply_cortana_scale(img)
        if IS_PC and bi == 0 and cat == "default" and tag.index in PC_TERRAIN_DETAIL and cc is None and twin is None:
            img = apply_pc_terrain_detail_bake(m, img, PC_TERRAIN_DETAIL[tag.index])
        if veh and bi == 0 and veh["bake"] is not None:
            img, sub["luma_before"], sub["luma_after"] = vehicle_bake(m, img, veh["bake"])
            sub["luma_before"], sub["luma_after"] = round(sub["luma_before"], 3), round(sub["luma_after"], 3)
        side, height = target_size(tag.path, bd["width"], bd["height"], cat, limit)
        if cat == "env":
            side = er.SPHERE_SIDE
        if MAP_ID in RAMP_SQUARED_BITMAPS.get(tag.path.lower(), ()) and bi == 0 and not cc:   # #408
            img = ramp_squared(img)
        if tag.path.lower() in KEY_TO_ALPHA:   # #196: the vent sheet's black key colour is alpha
            img = key_black_to_alpha(img)
        a = np.asarray(img)[..., 3]
        if cat in ("detail", "bump"):
            fmt = FMT_565   # the detail pass modulates colour only (OpenCE rasterizer_xbox_environment.c); alpha unused
        elif a.min() >= 250:
            fmt = FMT_565
        elif opaque_at_runtime(tag.index, cat, bi, veh, cc) or (cat == "sky" and bi == 0 and tag.index in SKY_DOMES):
            fmt = FMT_565
            img = opaque_flatten(img)   # the alpha is never read at run time: PIL must not premultiply an alpha 0 texel's lit RGB to black in the resize
        elif ((a < 8) | (a > 247)).mean() > 0.98:
            fmt = FMT_1555
        else:
            fmt = FMT_4444
        if tag.path.lower() in KEY_TO_ALPHA and fmt == FMT_1555:
            fmt = FMT_4444   # #196: the ramped edge keeps its mid alphas (same VQ size as 1555)
        if tag.path.lower() in SCRUB_OUTLIERS and not height:   # #141 round 2: the dropship mask's lone dirt texels, scrubbed at the cap's own size
            ref_max = np.asarray(img.convert("RGBA"))[..., :3].reshape(-1, 3).max(axis=0)   # the source's own range, before any resize
            img = img.resize((side, side), Image.LANCZOS) if img.size != (side, side) else img
            img, sub["scrub"] = scrub_outliers(img, ref_max)
        levels = mip_chain(img, side, height or None)
        if cat == "interface":
            levels = levels[:1]  # UI: no mips (the reflection sphere map keeps its chain)
        pal8 = tag.path.lower() in PAL8_BITMAPS and bi == 0 and not cc and not height and fmt == FMT_4444   # #405
        if pal8:
            levels = levels[:1]   # one level: the texture cap and the fit ladder (texcap.h) halve 16 bit and VQ chains only, so this entry gives them no chain to take
        grey_px = None
        if cat == "detail":
            shift = int(round(math.log2(bd["width"] / side))) if bd["width"] > 0 else 0
            levels = detail_fade(levels, bd["mipmap count"], node["detail fade factor"], shift)
            # VQ shares one codebook over all levels; force the exact 565 grey block as entry 0 so the fully faded far
            # mips stay neutral under the double biased multiply instead of taking a tinted cluster mean.  Kept VQ over
            # raw for VRAM (~8 KB vs ~43 KB a 128 px detail map, 4-5 per outdoor map).
            grey_px = int(pack_pixels(np.array([[DETAIL_GREY, DETAIL_GREY, DETAIL_GREY, 0xFF]], np.uint8), FMT_565)[0])
        pack = pack_pixels_rounded if fmt == FMT_565 and bi == 0 and tag.index in RELIEF_FROM_BUMP else pack_pixels   # the relief is a smooth ramp: round to nearest, not truncate (a 565 truncation darkens every texel by half a step)
        px = [pack(np.asarray(l), fmt) for l in levels]
        leaf = tag.path.lower().split(chr(92))[-1]
        vq_ui = cat == "interface" and (leaf in VQ_INTERFACE or (IS_PC and leaf == "hud_ammo_alphas")) and side * (height or side) >= 64 * 64   # 32 px: codebook > raw
        env_vq = cat == "env" and ENV_VQ and tag.path.lower() not in ENV_RAW_PATHS
        use_vq = side * (height or side) >= 32 * 32 and (cat not in ("interface", "env") or vq_ui or env_vq) and tag.index not in GALLERY_RAW
        if env_vq and use_vq:   # the probe: the sphere's own 32 x 32 mip level, raw (a VQ sphere cannot be read back by src/env_probe.h)
            small = [l for l in levels if np.asarray(l).shape[0] == ENV_PROBE_SIDE]
            ENV_PROBES[tag.index] = twiddled_bytes(pack_pixels(np.asarray(small[0]), FMT_565)) if small else None
        flags = F_TWIDDLE | (F_MIPS if len(levels) > 1 else 0)
        if (tag.path.lower() in HIRES512_BITMAPS and side > 256) or (_pc_terrain_hires512(tag.path) and side > 256) or (IS_PC and tag.path.lower() in PC_TERRAIN_HIRES256 and side >= 256):
            flags |= F_KEEP512   # texcap.h: past TEXCAP_MAX_SIDE (or PC terrain hires past Performance TEXCAP_SIDE)
        if pal8:
            fmt, blob = FMT_PAL8, pal8_encode(np.asarray(levels[0]).astype(np.uint8))
        elif use_vq:
            iters_ = VEHICLE_KMEANS_ITERS if veh else VQ_KMEANS_ITERS
            blob = None
            protect = VQ_PROTECT.get(tag.path.lower()) if bi == 0 else None
            if protect:
                blob = vq_encode(px, fmt, grey_px, iters_, protect)   # no dither: its noise would spend the dot's entries again
                sub["vq_protect"] = len(protect)
            elif DITHER_BAKE and not dither_excluded(tag.path) and cat in DITHER_CATS and fmt == FMT_565 and a.min() >= 250 and not veh and grey_px is None and (height in (0, None) or height == side) and bi == 0 and not cc and tag.index not in REFLECT and tag.index not in WEAR and tag.index not in TINT:
                blob, dither_name = dither_vq_choice(levels, px, fmt, grey_px, iters_)   # opaque smooth RGB565 only: alpha is not touched (see DITHER BAKE)
                if blob is not None:
                    sub["dither"] = dither_name
            if blob is None and DITHER_BAKE and DITHER_BLENDED and not dither_excluded(tag.path) and not blended_excluded(tag.index, tag.path) and cat in DITHER_CATS and fmt == FMT_4444 and not veh and grey_px is None \
                    and (height in (0, None) or height == side) and bi == 0 and not cc and tag.index not in REFLECT and tag.index not in WEAR and tag.index not in TINT:
                blob, dither_name, dither_info = dither_vq_blended_choice(levels, px, fmt, iters_, cat == "sky")   # a blended 4444 gradient: the ALPHA PLANE stays today's (alpha locked VQ)
                if blob is not None:
                    sub["dither"] = dither_name
                    if dither_info:
                        sub["dither_info"] = dither_info
            if blob is None:
                blob = vq_encode(px, fmt, grey_px, iters_)
            flags |= F_VQ
        else:
            blob = raw_encode(px) if len(levels) > 1 else twiddled_bytes(px[0])
        sub.update(side=side, height=height, fmt=fmt, flags=flags, mips=len(levels), bytes=len(blob), cat=cat)
        info.setdefault("data", []).append(sub)
        entries.append((tag.index, bd["width"], bd["height"], side, height, fmt, flags, len(levels), blob, img))
    return info, entries


def encode_hero512(img, floor_side=0):
    """A PIL RGBA image as the cutscene-only better entry: square (hero512_twin_side), full mip chain, VQ with its own codebook, the colour format the gameplay
    entries choose by alpha. -> dict(ow, oh, side, fmt, flags, mips, blob), or None when the side is not larger than floor_side (the gameplay map's: nothing to add)."""
    img = img.convert("RGBA")
    side = hero512_twin_side(img.width, img.height)
    if side == 0 or side <= floor_side:
        return None
    a = np.asarray(img)[..., 3]
    if a.min() >= 250:
        fmt = FMT_565
    elif ((a < 8) | (a > 247)).mean() > 0.98:
        fmt = FMT_1555
    else:
        fmt = FMT_4444
    levels = mip_chain(img, side)
    blob = vq_encode([pack_pixels(np.asarray(lv), fmt) for lv in levels], fmt, None, VQ_KMEANS_ITERS)
    return dict(ow=img.width, oh=img.height, side=side, fmt=fmt, flags=F_TWIDDLE | F_MIPS | F_VQ, mips=len(levels), blob=blob)


def hero512_entry(m, tag, floor_side=0):
    """A character's cutscene-only better base map: the same image the gameplay entry is made from (decoded, the import override, the change colour tint), at its twin side.
    floor_side: the gameplay entry's side. -> (ow, oh, side, height, fmt, flags, mips, blob) or None."""
    bd = tag.node["bitmap data"][0]
    img = decode(m, bd)
    if img is None:
        return None
    if USE_IMPORT:
        img = apply_texture_override(tag, img)
    if tag.index in TINT:
        img = apply_tint(m, img, TINT[tag.index])
    img = detail_and_reflection(m, img, tag.index, tag.index in TINT)   # F-CHIEF-DETAIL-BAKE: as the gameplay map; cutscenes and matches draw no pass
    if tag.index in GLOW_BAKE:   # #102
        img = apply_glow(m, img, GLOW_BAKE[tag.index])
        if WEAR_BAKE_ON and tag.index in WEAR:
            img = apply_wear(m, img, WEAR[tag.index])
    e = encode_hero512(img, floor_side)
    if e is None:
        return None
    return e["ow"], e["oh"], e["side"], 0, e["fmt"], e["flags"], e["mips"], e["blob"]


HOLO_FACE_PATH = chr(92).join(["levels", "b30", "devices", "interior tech objects", "holo control", "bitmaps", "holo control"])   # holo_merge.FACE_PATH
HOLO_FLIP_DATA_INDEX = 0x60   # holo_merge.FLIP_DATA_INDEX, src/level.c HOLO_FLIP_DATA_INDEX


HOLO_FLIP_SIDE_DIR = Path(__file__).resolve().parent / "holo_flip_side"   # <map>.json {"max_side": N}: the plate size cap of that map's flipbooks; no file = the baked size (256 on b30 / c10 / c20 / a30 / b40 / c40)
HOLO_FLIP_SIDES = (8, 16, 32, 64, 128, 256)


def holo_flip_cap(map_id):
    """The max side of this map's holo flipbook plates (tools/assets/holo_flip_side/<map>.json), None when the map has no row. A bad number is an error (the stamp would rebake to nothing)."""
    path = HOLO_FLIP_SIDE_DIR / f"{map_id}.json"
    if not path.is_file():
        return None
    side = json.loads(path.read_text(encoding="utf-8")).get("max_side")
    if side not in HOLO_FLIP_SIDES:
        raise ValueError(f"{path.name}: max_side {side!r} is not one of {HOLO_FLIP_SIDES}")
    return side


def holo_flip_entries(m, cap=None):
    """[(type index, [8 PIL frames])] for each holo display type whose model the map holds (holo_merge.flip_frames); [] when the map has no holo control shader's bitmaps. cap: holo_flip_cap(MAP_ID)."""
    import holo_merge as hm
    try:
        layers = hm.load_layers(m=m)
    except ValueError:
        return []
    boxes = hm.display_uv_boxes(m=m)
    return [(i, hm.flip_frames(layers, boxes[name], cap=cap)) for i, name in enumerate(hm.FLIP_TYPES) if name in boxes]


CHIEF_MASK_SIDE = 256   # the armour mask pass (level.c cine_armour_mask_on): the narrow bands need 256 px (128 loses them); VQ + mips ~23.9 KB


def chief_mask_sources(m):
    """bitmap tag index -> (side, make) for the Chief armour shader's multipurpose map: the RED channel as a grey image (rs.ring_mask), data index rs.MASK_DATA_INDEX."""
    out = {}
    for t in m.find("soso"):
        n = t.node
        if t.path.startswith(TINT_SHADERS) and t.path.endswith(chr(92) + "armor") and n["multipurpose map"] and n["reflection cube map"]:
            mp = n["multipurpose map"].tag
            out[mp.index] = (CHIEF_MASK_SIDE, lambda mp=mp: rs.ring_mask(m, mp))
    return out


def sheen_mask_entry(tag):
    """The derived ring sheen mask of a bitmap tag (ring_sheen.py): grey RGB565, square, mipmapped (the ring tiles six times in x10), VQ.
    -> (ow, oh, side, height, fmt, flags, mips, blob) or None."""
    side, make = SHEEN_MASKS[tag.index]
    img = make()
    if img is None:
        return None
    levels = mip_chain(img.convert("RGB").convert("RGBA"), side)
    blob = vq_encode([pack_pixels(np.asarray(lv), FMT_565) for lv in levels], FMT_565, None, VQ_KMEANS_ITERS)
    return img.width, img.height, side, 0, FMT_565, F_TWIDDLE | F_MIPS | F_VQ, len(levels), blob


def sky_composite_entry(m, picture, mask, scale):
    """The baked product of a sky cloud shader's two maps (sky_clouds.py): ARGB4444, square, mipmapped, VQ. -> (ow, oh, side, height, fmt, flags, mips, blob) or None."""
    img = sc.make(m, picture, mask, scale)
    if img is None:
        return None
    levels = mip_chain(img, sc.SIDE)
    blob = vq_encode([pack_pixels_rounded(np.asarray(lv), FMT_4444) for lv in levels], FMT_4444, None, VQ_KMEANS_ITERS)   # rounded: a dim, thin cloud keeps its alpha and colour
    return img.width, img.height, sc.SIDE, 0, FMT_4444, F_TWIDDLE | F_MIPS | F_VQ, len(levels), blob


RIPPLE_DATA_INDEX = 0x90   # convert_bsp.RIPPLE_DATA_INDEX
RIPPLE_LIGHT = np.array([0.6, 0.6, 0.53])
RIPPLE_BLUR = 2.0       # px of the 256 px source
RIPPLE_CONTRAST = 34.0  # std of the grey, of 255: a chop that reads as moving water under the double biased multiply (22 was too faint to see, 2026-10-22)


def ripple_entry(m, tag):
    """The derived water ripple of a `waves bump` tag: the bump map's slopes lit from one side as a grey shading (neutral 127 under the double
    biased multiply of a detail layer), faded to grey with its mips like every detail map, RGB565, VQ. -> (ow, oh, side, height, fmt, flags, mips, blob) or None."""
    bd = tag.node["bitmap data"][0]
    w, h = bd["width"], bd["height"]
    if bd["format"] == "p8 bump":
        data = _bitmap_raw(m, bd)
        indices = morton_unswizzle(data, w, h, 1)[..., 0] if bd["flags"] & 8 else np.frombuffer(data[:w * h], np.uint8).reshape(h, w)
        normals = pvr_bump.normal_vectors(indices)
    else:   # a 32 bit bump (c10 `swamp waves bump`): the normal is in the colour, x r, y g, z b, each (c - 127.5) / 127.5
        img = decode(m, bd)
        if img is None:
            return None
        normals = (np.asarray(img)[..., :3].astype(np.float32) - 127.5) / 127.5
    slope = normals @ RIPPLE_LIGHT
    slope = slope - slope.mean()
    facets = np.clip(DETAIL_GREY + slope / max(float(np.abs(slope).max()), 1e-6) * 90.0, 0, 255).astype(np.uint8)
    # the palette's normals are flat facets (hard triangles): blurred, wrapped, to a soft chop, then scaled to a fixed contrast around the neutral grey
    from PIL import ImageFilter
    soft = np.asarray(Image.fromarray(np.tile(facets, (3, 3))).filter(ImageFilter.GaussianBlur(RIPPLE_BLUR)))[h:2 * h, w:2 * w].astype(np.float32)
    grey = np.clip(DETAIL_GREY + (soft - soft.mean()) / max(float(soft.std()), 1e-6) * RIPPLE_CONTRAST, 0, 255).astype(np.uint8)
    img = Image.fromarray(np.dstack([grey, grey, grey, np.full_like(grey, 255)]), "RGBA")
    side = side_for(w, h, LIMIT["detail"])
    levels = detail_fade(mip_chain(img, side), bd["mipmap count"], tag.node["detail fade factor"], int(round(math.log2(w / side))) if w > 0 else 0)
    grey_px = int(pack_pixels(np.array([[DETAIL_GREY, DETAIL_GREY, DETAIL_GREY, 0xFF]], np.uint8), FMT_565)[0])
    blob = vq_encode([pack_pixels(np.asarray(lv), FMT_565) for lv in levels], FMT_565, grey_px, VQ_KMEANS_ITERS)
    return w, h, side, 0, FMT_565, F_TWIDDLE | F_MIPS | F_VQ, len(levels), blob


def si_add_glow(m, red, base_index, size, side):
    """#103: the glow of an SI_ADD_SHADERS senv as level.c adds it: base x mask, shaped at the converted side (SI_ADD_* above)."""
    base = decode(m, m.tags[base_index].node["bitmap data"][0])
    b = np.asarray(base.convert("RGB").resize((side, side), Image.LANCZOS).resize(size, Image.BILINEAR), np.float32) / 255
    g = red.astype(np.float32)[..., None] / 255
    w = np.asarray(Image.fromarray(red).filter(ImageFilter.GaussianBlur(SI_ADD_BLUR * size[0] / 512)), np.float32)[..., None] / 255
    w = np.clip((w - 0.3) / 0.6, 0, 1)
    mean = float((b * g).sum() / max(g.sum() * 3, 1e-3))
    rel = np.clip(b / max(mean, 1e-3), 0, 2) ** 3
    rgb = np.clip(g * (SI_ADD_RIM + (1 - SI_ADD_RIM) * w ** 2) * rel * SI_ADD_GAIN * np.array(SI_ADD_TINT, np.float32), 0, 1)
    out = (rgb * 255 + 0.5).astype(np.uint8)
    return Image.fromarray(np.dstack([out, np.full(out.shape[:2], 255, np.uint8)]), "RGBA")


def self_illum_entry(m, tag):
    """The derived self-illumination mask of a senv `map` (CE fidelity plan B3): OpenCE adds RED x primary colour + GREEN x secondary colour +
    the plasma (BLUE / alpha) to the lightmap light (rasterizer_xbox_environment.c :725-900). The PVR draws one texture times the vertex colour,
    so the RED channel becomes a grey RGB565 mask the runtime tints by the primary colour (src/level.c draw_self_illum; the secondary and plasma
    channels are a documented departure). Square at the default size, mipmapped, VQ. -> (ow, oh, side, height, fmt, flags, mips, blob) or None."""
    bd = tag.node["bitmap data"][0]
    img = decode(m, bd)
    if img is None:
        return None
    red = np.asarray(img)[..., 0]
    grey = Image.fromarray(np.dstack([red, red, red, np.full_like(red, 255)]), "RGBA")
    side = side_for(bd["width"], bd["height"], LIMIT["default"])
    if tag.index in SI_ADD_BASE:
        grey = si_add_glow(m, red, SI_ADD_BASE[tag.index], grey.size, side)
    levels = mip_chain(grey, side)
    blob = vq_encode([pack_pixels(np.asarray(lv), FMT_565) for lv in levels], FMT_565, None, VQ_KMEANS_ITERS)
    return bd["width"], bd["height"], side, 0, FMT_565, F_TWIDDLE | F_MIPS | F_VQ, len(levels), blob


def vehicle_report(infos):
    """Print the base texture bytes of every vehicle model and fail above its budget (VEHICLE_TEXTURE_BUDGET)."""
    by_tag = {i["tag"]: i for i in infos}
    over = []
    print("vehicle base textures:")
    for path, bases in sorted(VEHICLE_BASES.items()):
        total = 0
        for b in bases:
            data = by_tag.get(b, {}).get("data") or [{}]
            total += data[0].get("bytes", 0)
        budget = VEHICLE_TEXTURE_BUDGET.get(path, VEHICLE_DEFAULT_BUDGET)
        print(f"  {path}: {total / 1024:.1f} KB of {budget / 1024:.0f} KB, {len(bases)} bitmaps")
        if total > budget:
            over.append(path)
    if over:
        raise SystemExit(f"vehicle base textures over their budget: {over}")


def pack_pak(rows, blobs):
    """rows: (tag, bitmap-data index, offset in blobs, size, orig w, orig h, side, height, fmt, flags, mips) -> bitmaps.pak bytes."""
    hdr = 8 + 32 * len(rows)
    hdr = (hdr + 31) & ~31
    pak = bytearray(b"DCBM" + struct.pack("<I", len(rows)))
    for idx, bi, off, size, ow, oh, side, height, fmt, flags, mips in rows:
        pak += struct.pack("<IIIHHHBBBBH8x", idx, hdr + off, size, ow, oh, side, fmt, flags, mips, bi, height)
    pak += b"\0" * (hdr - len(pak))
    pak += blobs
    return pak


def replace_tag_entries(archive, tag_index, new):
    """Repack bitmaps.pak with the entries of one bitmap tag replaced; every other blob stays byte-identical.
    new: (bi, ow, oh, side, height, fmt, flags, mips, blob) per converted bitmap of the tag (in order)."""
    if len(archive) < 8 or archive[:4] != b"DCBM":
        raise ValueError("not a DCBM bitmap archive")
    count, = struct.unpack_from("<I", archive, 4)
    if 8 + count * 32 > len(archive):
        raise ValueError("truncated bitmap table")
    rows, blobs, done = [], bytearray(), False

    def add(row, blob):
        while len(blobs) % 32:
            blobs.append(0)
        rows.append((*row[:2], len(blobs), len(blob), *row[2:]))
        blobs.extend(blob)

    def add_new():
        for bi, ow, oh, side, height, fmt, flags, mips, blob in new:
            add((tag_index, bi, ow, oh, side, height, fmt, flags, mips), blob)
    for i in range(count):
        idx, off, size, ow, oh, side, fmt, flags, mips, bi, height = struct.unpack_from("<IIIHHHBBBBH8x", archive, 8 + i * 32)
        if off + size > len(archive):
            raise ValueError("invalid bitmap table entry")
        if idx == tag_index:
            if not done:
                add_new()
                done = True
            continue
        add((idx, bi, ow, oh, side, height, fmt, flags, mips), archive[off:off + size])
    if not done:
        add_new()
    return pack_pak(rows, blobs)


def convert_one(m, t, kind, preview, out):
    """One bitmap tag's whole share of the pak: (info row, [(tag, data index, blob, ow, oh, side, height, fmt, flags, mips), ...]) in pak order:
    its own entries, then the derived ones (env probe, sheen mask, ripple, self-illum, hero512, far twin, change colour copies, sky composites,
    holo flipbooks). Reads only the tables main set up and the tag itself (ENV_PROBES: this tag's own probe), so tags convert in any order or process."""
    try:
        info, ents = convert_tag(m, t)
    except Exception as e:  # noqa: BLE001
        print(f"  FAILED {t}: {e!r}")
        return {"tag": t.index, "name": t.path, "error": repr(e)}, []
    out_ents = []
    for bi, e in enumerate(ents):
        if e is None:
            continue
        idx, ow, oh, side, height, fmt, flags, mips, blob, img = e
        if stubbed_for_kind(t.path, kind):
            blob = b""
        out_ents.append((idx, bi, blob, ow, oh, side, height, fmt, flags, mips))
        if preview:
            p = out / "preview"
            p.mkdir(exist_ok=True)
            img.save(p / f"{t.index:04d}_{bi}_{t.path.replace(chr(92), '_')[-40:]}.png")
    if ENV_PROBES.get(t.index):
        blob = ENV_PROBES.pop(t.index)
        out_ents.append((t.index, ENV_PROBE_DATA_INDEX, blob, ENV_PROBE_SIDE, ENV_PROBE_SIDE, ENV_PROBE_SIDE, 0, FMT_565, F_TWIDDLE, 1))
        info["env_probe"] = {"data index": ENV_PROBE_DATA_INDEX, "side": ENV_PROBE_SIDE, "bytes": len(blob)}
    if t.index in SHEEN_MASKS:
        e = sheen_mask_entry(t)
        if e is not None:
            ow, oh, side, height, fmt, flags, mips, blob = e
            out_ents.append((t.index, rs.MASK_DATA_INDEX, blob, ow, oh, side, height, fmt, flags, mips))
            info["sheen_mask"] = {"data index": rs.MASK_DATA_INDEX, "side": side, "bytes": len(blob)}
    if t.index in RIPPLES:
        e = ripple_entry(m, t)
        if e is not None:
            ow, oh, side, height, fmt, flags, mips, blob = e
            out_ents.append((t.index, RIPPLE_DATA_INDEX, blob, ow, oh, side, height, fmt, flags, mips))
            info["water_ripple"] = {"data index": RIPPLE_DATA_INDEX, "side": side, "bytes": len(blob)}
    if t.index in SELF_ILLUM:
        e = self_illum_entry(m, t)
        if e is not None:
            ow, oh, side, height, fmt, flags, mips, blob = e
            out_ents.append((t.index, SELF_ILLUM_DATA_INDEX, blob, ow, oh, side, height, fmt, flags, mips))
            info["self_illum"] = {"data index": SELF_ILLUM_DATA_INDEX, "side": side, "bytes": len(blob)}
    if (hero512_candidate(t.path) or cine_twin_candidate(t.path)) and ents and ents[0] is not None:   # #151 the x70 Longsword / ring maps (d40 only)
        e = hero512_entry(m, t, ents[0][3])
        if e is not None:
            ow, oh, side, height, fmt, flags, mips, blob = e
            out_ents.append((t.index, HERO512_DATA_INDEX, blob, ow, oh, side, height, fmt, flags, mips))
            info["hero512"] = {"data index": HERO512_DATA_INDEX, "side": side, "bytes": len(blob)}
    if t.index in FAR_TWINS:   # #175: the far Pelican's hull base x its detail map, a second entry of the same tag
        _, ents = convert_tag(m, t, None, FAR_TWINS[t.index])
        if ents and ents[0] is not None:
            _, ow, oh, side, height, fmt, flags, mips, blob, _ = ents[0]
            out_ents.append((t.index, FAR_TWIN_DATA_INDEX, blob, ow, oh, side, height, fmt, flags, mips))
            info["far_twin"] = {"data index": FAR_TWIN_DATA_INDEX, "side": side, "bytes": len(blob)}
    if t.index in RELIEF_LEGACY:   # F-BUMP-RELIEF-SET: the original relief of this base, a second entry of the same tag (level.c: the Bump row OFF)
        _, ents = convert_tag(m, t, None, None, True)
        if ents and ents[0] is not None:
            _, ow, oh, side, height, fmt, flags, mips, blob, _ = ents[0]
            out_ents.append((t.index, RELIEF_LEGACY_DATA_INDEX, blob, ow, oh, side, height, fmt, flags, mips))
            info["relief_legacy"] = {"data index": RELIEF_LEGACY_DATA_INDEX, "side": side, "bytes": len(blob)}
    for row, colour, mask, *chief in CC_COPIES.get(t.index, []):   # change colours, step 2: one tinted copy per palette row (chief: a Chief bot's colour)
        _, ents = convert_tag(m, t, (colour, mask, True) if chief else (colour, mask))
        if ents and ents[0] is not None:
            _, ow, oh, side, height, fmt, flags, mips, blob, _ = ents[0]
            out_ents.append((t.index, CC_COPY_DATA_INDEX + row, blob, ow, oh, side, height, fmt, flags, mips))
            info.setdefault("cc_copies", []).append({"data index": CC_COPY_DATA_INDEX + row, "row": row, "rgb": [round(c, 4) for c in colour],
                                                     "mask": mask.path, "side": side, "bytes": len(blob)})
    for data_index, (mask, scale) in sorted(SKY_COMPOSITES.get(t.index, {}).items()):
        e = sky_composite_entry(m, t, mask, scale)
        if e is not None:
            ow, oh, side, height, fmt, flags, mips, blob = e
            out_ents.append((t.index, data_index, blob, ow, oh, side, height, fmt, flags, mips))
            info.setdefault("sky_composites", []).append({"data index": data_index, "mask": mask.path, "scale": scale, "side": side, "bytes": len(blob)})
    if t.path == HOLO_FACE_PATH:   # the holo displays' flipbooks (holo_merge.py, 2026-10-30): 8 frames a placed display type, under the face atlas tag
        for type_index, frames in holo_flip_entries(m, holo_flip_cap(MAP_ID)):
            for f, img in enumerate(frames):
                levels = mip_chain(img, img.width)
                blob = vq_encode([pack_pixels(np.asarray(lv), FMT_565) for lv in levels], FMT_565, None, VQ_KMEANS_ITERS)
                out_ents.append((t.index, HOLO_FLIP_DATA_INDEX + type_index * 8 + f, blob, img.width, img.height, img.width, 0, FMT_565, F_TWIDDLE | F_MIPS | F_VQ, len(levels)))
                info.setdefault("holo_flip", []).append({"data index": HOLO_FLIP_DATA_INDEX + type_index * 8 + f, "type": type_index, "frame": f, "side": img.width, "bytes": len(blob)})
    return info, out_ents


def add_entries(rows, blobs, ents):
    """The pak layout: each entry's blob at the next 32 byte boundary."""
    for idx, bi, blob, ow, oh, side, height, fmt, flags, mips in ents:
        while len(blobs) % 32:
            blobs.append(0)
        rows.append((idx, bi, len(blobs), len(blob), ow, oh, side, height, fmt, flags, mips))
        blobs += blob


CHUNK_MAX = 8   # "auto" stops here: each process holds the map and main's tables (c40 MEASURED 2026-11-12: 30 processes 18.2 s, 14.3 GB peak; 8: 21.5 s, 5.0 GB; one: 99.6 s, 0.34 GB)
CHUNK_ARG = "--chunk"   # internal: "--chunk K/N" converts tags K, K+N, K+2N, ... and pickles them to stdout (convert_all's child processes)


CHUNK_RAM_MB = 700   # one chunk process: the map and main's tables (c40 MEASURED 2026-11-12: 8 chunks + parent 5037 MB = 560 MB each; the largest, d40: 5817 MB / 9 = 650 MB), rounded up
OOM_EXITS = (3221225495, -1073741801, -9, 137)   # STATUS_NO_MEMORY unsigned and signed, a kill. NOT 0xC0000005 (an access violation is a crash: retried at half the count it would hide a bug)


class ChunkMemory(Exception):
    """A chunk process ran out of memory (MemoryError in its stderr, or a kill / no-memory exit code)."""


def chunk_count(argv):
    """#315 sharding 2: "--chunks N" (or "auto": this process's share of the #314 bake thread budget, bake_limits.worker_threads, at most CHUNK_MAX) processes for the
    tag loop; 1 = today's single loop. Each process gets budget share // N BLAS threads, so the total never passes the budget. What is WANTED: convert_all grants
    what the RAM allows (bake_ram), N included."""
    if "--chunks" not in argv:
        return 1
    v = argv[argv.index("--chunks") + 1]
    if v == "auto":
        import bake_limits
        return min(bake_limits.worker_threads(), CHUNK_MAX)
    return max(1, int(v))


def convert_all(m, tags, kind, preview, out, argv, chunks):
    """(info, entries) per tag, in tag order. chunks > 1: tags K::chunks go to child K (the same entry script, so mp_bitmaps' patches run there
    too; each repeats main's setup); this process only waits (its own BLAS threads were sized before the split), so chunks x share <= the budget.
    The merge puts every tag back at its own place, so the pak is the single loop's byte for byte (tests/test_bitmap_chunks.py). A failed child
    stops the others and raises before anything is written: the old pak stays whole.
    RAM (Parity 2026-11-12): the wanted count (auto or an explicit N alike) is capped by the free RAM now and by the slots every map baking at once shares
    (bake_ram: total chunk processes x CHUNK_RAM_MB <= RAM - reserve); a child out of memory sends this map back at half the count, down to the single loop."""
    chunks = min(chunks, max(1, len(tags)))
    if chunks > 1:
        import bake_ram
        want = chunks
        chunks = min(want, bake_ram.afford(CHUNK_RAM_MB))
        slots = bake_ram.Slots()
        try:
            chunks = slots.take(chunks, min(bake_ram.capacity(CHUNK_RAM_MB), 4096)) if chunks > 1 else 1
            if chunks < want:
                print(f"  --chunks {want} capped to {max(chunks, 1)}: {bake_ram.ram_mb()[1]} MB RAM free, {CHUNK_RAM_MB} MB a chunk, {bake_ram.RESERVE_MB} MB reserve, "
                      f"slots shared by every map baking")
            done = None
            while chunks > 1 and done is None:
                try:
                    done = run_chunks(m, tags, kind, preview, out, argv, chunks)
                except ChunkMemory as e:
                    print(f"  out of memory: fewer chunks ({e}); {chunks} -> {chunks // 2}")
                    chunks //= 2
                    slots.keep(chunks if chunks > 1 else 0)
            if done is not None:
                yield from done
                return
        finally:
            slots.release()
    for t in tags:
        yield convert_one(m, t, kind, preview, out)


def run_chunks(m, tags, kind, preview, out, argv, chunks):
    """The tag loop in `chunks` child processes -> [(info, entries)] in tag order. ChunkMemory when a child ran out of memory (nothing else was touched); RuntimeError
    for any other failure."""
    import os
    import pickle
    import subprocess
    import tempfile
    import bake_limits
    env = dict(os.environ)
    share = str(max(1, bake_limits.worker_threads() // chunks))
    for var in bake_limits.THREAD_VARS:
        env[var] = share
    env[bake_limits.WIDTH_VAR] = str(bake_limits.current_width() * chunks)
    plain = [a for i, a in enumerate(argv) if a != "--chunks" and (i == 0 or argv[i - 1] != "--chunks")]
    errs = [tempfile.TemporaryFile() for _ in range(chunks)]   # each child's stderr: the step's log gets it below, and a MemoryError is read from it
    kids = [subprocess.Popen([sys.executable, sys.argv[0], *plain, CHUNK_ARG, f"{k}/{chunks}"], env=env, stdout=subprocess.PIPE, stderr=errs[k],
                             creationflags=0x08000000 if os.name == "nt" else 0) for k in range(chunks)]
    print(f"  {len(tags)} bitmaps in {chunks} processes, {share} threads each (--chunks)")
    done = [None] * len(tags)
    try:
        for k, kid in enumerate(kids):
            data = kid.stdout.read()
            code = kid.wait()
            if code != 0:
                errs[k].seek(0)
                text = errs[k].read().decode("utf-8", "replace")
                sys.stderr.write(text[-4000:])
                if "MemoryError" in text or code in OOM_EXITS:
                    raise ChunkMemory(f"chunk {k}/{chunks}: exit {code}")
                raise RuntimeError(f"bitmaps chunk {k}/{chunks}: exit {code}")
            errs[k].seek(0)
            sys.stderr.write(errs[k].read().decode("utf-8", "replace"))
            for i, row in zip(range(k, len(tags), chunks), pickle.loads(data)):
                done[i] = row
    finally:
        for kid in kids:
            if kid.poll() is None:
                kid.kill()   # a sibling failed (or this process was stopped): no chunk keeps running
                kid.wait()
        for f in errs:
            f.close()
    return done


def write_whole(path, data):
    """data (bytes, or text written as Path.write_text writes it) to path through a temporary file beside it and one rename (os.replace): readers
    see the old file or the new one, never half."""
    import os
    tmp = path.with_name(path.name + ".part")
    if isinstance(data, str):
        tmp.write_text(data)
    else:
        tmp.write_bytes(data)
    os.replace(tmp, path)


def run_chunk(m, tags, kind, preview, out, spec, stream):
    """A child of convert_all: its tags' (info, entries), pickled to `stream`; it writes no pak."""
    import pickle
    k, n = (int(x) for x in spec.split("/"))
    stream.write(pickle.dumps([convert_one(m, t, kind, preview, out) for t in tags[k::n]], protocol=pickle.HIGHEST_PROTOCOL))
    stream.flush()


def main(argv):
    global MAP_ID, USE_IMPORT
    stream = None
    if CHUNK_ARG in argv:   # a child of convert_all: the pickle goes to the real stdout, every print to stderr
        stream, sys.stdout = sys.stdout.buffer, sys.stderr
    chunks = chunk_count(argv)
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    MAP_ID, USE_IMPORT = name, "--no-import" not in argv
    preview = "--preview" in argv
    only = int(argv[argv.index("--only-tag") + 1]) if "--only-tag" in argv else None
    only_bumps = "--only-bumps" in argv
    out = Path(argv[argv.index("--out") + 1]) if "--out" in argv else ht.ROOT / "assets_build" / name   # --out: a scratch folder (byte compares)
    out.mkdir(parents=True, exist_ok=True)
    m = ht.load_map(name)
    global IS_PC
    IS_PC = bool(getattr(m, "is_pc", False))
    global TINT_GAIN, TINT_SAT
    if "--tint-gain" in argv:
        TINT_GAIN = float(argv[argv.index("--tint-gain") + 1])
    if "--tint-sat" in argv:
        TINT_SAT = float(argv[argv.index("--tint-sat") + 1])
    global OPAQUE_AT_RUNTIME
    OPAQUE_AT_RUNTIME = orun.load(name, OPAQUE_TIER_B)
    global SKY_DOMES
    import mp_maps
    SKY_DOMES = sky_dome_pictures(m) if name in mp_maps.MP_MAPS else frozenset()   # match maps: the part scale that keeps Threshold in front is in the match path of level.c gsky_load; b30 keeps its old sky
    TINT.update(tint_table(m))
    GLOW_BAKE.clear()
    GLOW_BAKE.update(glow_table(m))   # #102
    REFLECT.clear()
    REFLECT.update(reflect_table(m))   # the baked armour reflection (REFLECT_K, her Option 1)
    WEAR.clear()
    WEAR.update(wear_table(m))   # the low-frequency wear (Plan A)
    DETAIL_BAKE.clear()
    DETAIL_BAKE.update(detail_bake_table(m))   # F-CHIEF-DETAIL-BAKE: the Chief's and the hands' detail layers in their gameplay maps
    PC_TERRAIN_DETAIL.clear()
    if IS_PC:
        PC_TERRAIN_DETAIL.update(pc_terrain_detail_table(m))
        print(f"  {len(PC_TERRAIN_DETAIL)} PC terrain base maps get mip-safe detail/bump baking")
    if USE_IMPORT:
        check_texture_edits(m, name)
    ENV_CUBES.clear()
    ENV_CUBES.update(er.env_cube_tags(m))
    print(f"  {len(ENV_CUBES)} cube maps baked as reflection sphere maps")
    SHEEN_MASKS.clear()
    SHEEN_MASKS.update(rs.mask_sources(m))
    SHEEN_MASKS.update(chief_mask_sources(m))   # the Chief armour's multipurpose RED as a grey mask (the cutscene mask pass)
    print(f"  {len(SHEEN_MASKS)} ring sheen masks")
    RIPPLES.clear()
    RIPPLES.update(t.node['ripple maps'].tag.index for t in m.find('swat') if t.node['ripple maps'] and t.node['ripple maps'].tag)
    print(f"  {len(RIPPLES)} water ripple maps")
    DETAIL_SLOT.clear()
    for cls in ("senv", "soso"):
        for t in m.find(cls):
            for field in ("primary detail map", "secondary detail map", "micro detail map"):
                ref = t.node[field] if field in t.node else None
                if ref and ref.tag:
                    DETAIL_SLOT.add(ref.tag.index)
    print(f"  {len(DETAIL_SLOT)} shader detail maps")
    SELF_ILLUM.clear()
    SELF_ILLUM.update(t.node["map"].tag.index for t in m.find("senv") if t.node["map"] and t.node["map"].tag)
    SI_ADD_BASE.clear()
    SI_ADD_BASE.update((t.node["map"].tag.index, t.node["base map"].tag.index) for t in m.find("senv")
                       if t.path.startswith(SI_ADD_SHADERS) and t.node["map"] and t.node["map"].tag and t.node["base map"] and t.node["base map"].tag)
    print(f"  {len(SELF_ILLUM)} self-illumination masks")
    SKY_COMPOSITES.clear()
    SKY_COMPOSITES.update(sc.scan(m))
    print(f"  {sum(len(v) for v in SKY_COMPOSITES.values())} sky cloud composites")
    print(f"  {len(TINT)} bitmaps tinted (change color baked), {len(REFLECT)} with the armour reflection baked")
    CC_COPIES.clear()
    CC_COPIES.update(cc_copy_table(m))
    print(f"  {sum(len(v) for v in CC_COPIES.values())} change colour copies of {len(CC_COPIES)} base maps (step 2)")
    FAR_TWINS.clear()
    FAR_TWINS.update(far_twin_table(m))
    print(f"  {len(FAR_TWINS)} far Pelican detail twins")
    ALPHA_FROM_BUMP.clear()
    ALPHA_FROM_BUMP.update(bump_alpha_table(m))
    print(f"  {len(ALPHA_FROM_BUMP)} bitmaps take alpha from an alpha-tested bump map")
    RELIEF_FROM_BUMP.clear()
    RELIEF_FROM_BUMP.update(mrel.relief_table(m, MAP_ID))
    RELIEF_SCALE.clear()
    RELIEF_SCALE.update(mrel.relief_scales(m, MAP_ID))
    CLEAN_BASES.clear()
    for base_index in [b for b, bump in RELIEF_FROM_BUMP.items() if torch_bump.side(MAP_ID, bump.path) and not torch_bump.keeps_relief(MAP_ID)]:   # F-TORCH-BUMP-B40: the live bump is the relief, the picture stays clean ('layers': relief stays, the bump adds on top)
        del RELIEF_FROM_BUMP[base_index]
        CLEAN_BASES.add(base_index)   # #466: still RGB565 (opaque at runtime), only the relief is gone
        RELIEF_SCALE.pop(base_index, None)
    RELIEF_LEGACY.clear()
    if torch_bump.listed(MAP_ID) and torch_bump.keeps_relief(MAP_ID) and mrel.campaign(MAP_ID):   # F-BUMP-RELIEF-SET: the second, original relief of every base that now holds the soft one
        old_pairs, old_scales = mrel.relief_table(m, None), mrel.relief_scales(m, None)
        RELIEF_LEGACY.update({b: (old_pairs.get(b), old_scales.get(b, 1.0)) for b in RELIEF_FROM_BUMP})
        print(f"  {len(RELIEF_LEGACY)} bases also bake the original relief as a second entry (F-BUMP-RELIEF-SET)")
    print(f"  {len(RELIEF_FROM_BUMP)} metal bitmaps take the baked bump relief (F-BUMP-BAKE-METAL)")
    ALPHA_TESTED.clear()
    ALPHA_TESTED.update(alpha_tested_bitmaps(m))
    FLOW_BITMAPS.clear()
    FLOW_BITMAPS.update(flow_bitmaps(m))
    print(f"  {len(ALPHA_TESTED)} alpha tested and {len(FLOW_BITMAPS)} flowing / sliding bitmaps keep today's bytes (blended dither)")
    VEHICLE.clear()
    VEHICLE_BASES.clear()
    if "--vehicle-lod" in argv:   # a map whose campaign module declares VEHICLES (build_map.py); every other map converts as before
        vehicle_table(m)
        print(f"  {len(VEHICLE)} vehicle base maps at up to {VEHICLE_TEXTURE_LIMIT} px, {sum(1 for v in VEHICLE.values() if v['bake'])} baked")
    kind = argv[argv.index("--kind") + 1] if "--kind" in argv else KIND_CAMPAIGN
    if kind not in KINDS:
        raise ValueError(f"--kind {kind}: expected one of {', '.join(KINDS)}")
    tags = [t for t in m.find("bitm") if not skipped_for_kind(t.path, kind)]
    print(f"  {len(m.find('bitm')) - len(tags)} bitmaps the {kind} kind never draws left out (convert_bitmaps.py KINDS)")
    if only_bumps:
        tags = [t for t in tags if any(bd["format"] == "p8 bump" for bd in t.node["bitmap data"])]
    if only is not None:
        tags = [t for t in tags if t.index == only]
        if not tags:
            raise ValueError(f"bitmap tag {only} absent from map")
    if "--limit" in argv:
        tags = tags[:int(argv[argv.index("--limit") + 1])]
    if stream is not None:
        run_chunk(m, tags, kind, preview, out, argv[argv.index(CHUNK_ARG) + 1], stream)
        return
    if only is not None or only_bumps:
        chunks = 1   # one tag, or the bump maps patched into the old pak: the single loop
    infos, rows, blobs = [], [], bytearray()
    for n, (info, ents) in enumerate(convert_all(m, tags, kind, preview, out, argv, chunks)):
        infos.append(info)
        add_entries(rows, blobs, ents)
        if n % 50 == 0 and "error" not in info:
            print(f"  {n}/{len(tags)}  pak so far {len(blobs) / 1048576:.2f} MB")
    if only is None and not only_bumps and "--limit" not in argv and USE_IMPORT:   # the lily quads' baked top-down bitmaps (lily_quads.py), each under its own bake tag
        import lily_quads as lq
        for btag, (ow, oh, side, height, fmt, flags, mips, blob), info, img in lq.bitmap_entries(m, name):
            while len(blobs) % 32:
                blobs.append(0)
            rows.append((btag, 0, len(blobs), len(blob), ow, oh, side, height, fmt, flags, mips))
            blobs += blob
            infos.append(dict(tag=btag, name=info["name"] + BS_LILY, type="2d textures", usage="default", sequences=[], lily_quad=info,
                              data=[dict(w=ow, h=oh, format="a1r5g5b5 (baked)", side=side, fmt=fmt, flags=flags, mips=mips, bytes=len(blob), cat="default")]))
            print(f"  lily quad {info['name'][-40:]}: {side} px, {len(blob)} bytes (bitmap tag {btag})")
            if preview:
                (out / "preview").mkdir(exist_ok=True)
                img.save(out / "preview" / f"lily_{btag}_{info['name'].rsplit(chr(92), 1)[-1]}.png")
    if only_bumps:
        if any("error" in i for i in infos):
            raise ValueError("native bump conversion failed; archive unchanged")
        pak = (out / "bitmaps.pak").read_bytes()
        for tag in tags:
            new = [(bi, ow, oh, side, height, fmt, flags, mips, bytes(blobs[off:off + size]))
                   for idx, bi, off, size, ow, oh, side, height, fmt, flags, mips in rows if idx == tag.index]
            pak = replace_tag_entries(pak, tag.index, new)
        previous = json.loads((out / "bitmaps.json").read_text())
        replacement = {i["tag"]: i for i in infos}
        infos = [replacement.pop(i["tag"], i) for i in previous] + list(replacement.values())
        rows = [None] * struct.unpack_from("<I", pak, 4)[0]
    elif only is not None:
        if any("error" in i for i in infos):
            raise ValueError("selected bitmap conversion failed; archive unchanged")
        new = [(bi, ow, oh, side, height, fmt, flags, mips, bytes(blobs[off:off + size]))
               for _, bi, off, size, ow, oh, side, height, fmt, flags, mips in rows]
        pak = replace_tag_entries((out / "bitmaps.pak").read_bytes(), only, new)
        previous = json.loads((out / "bitmaps.json").read_text())
        infos = [infos[0] if row["tag"] == only else row for row in previous] if any(r["tag"] == only for r in previous) else previous + infos
        rows = [None] * struct.unpack_from("<I", pak, 4)[0]
    else:
        pak = pack_pak(rows, blobs)
    write_whole(out / "bitmaps.pak", pak)   # never a half pak: a stopped bake leaves the old one
    # bitmap index inside a tag is implicit: entries are listed per tag in bitmap-data order (skipped ones omitted);
    # the json records which data indices were skipped.
    write_whole(out / "bitmaps.json", json.dumps(infos, indent=1))
    if VEHICLE_BASES:
        vehicle_report(infos)
    skipped = sum(1 for i in infos for d in i.get("data", []) if "skipped" in d)
    errs = sum(1 for i in infos if "error" in i)
    print(f"{len(rows)} textures, {skipped} skipped, {errs} failed, pak {len(pak) / 1048576:.2f} MB")


if __name__ == "__main__":
    main(sys.argv[1:])
