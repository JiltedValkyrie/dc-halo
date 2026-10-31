"""Cortana as a camera-facing, high resolution card (the user's ask, 2026-10-19).

She is a hologram: additive, always turned to the viewer, and the rest of the card pipeline cannot draw her (additive parts are left out
of every card and `characters\\cortana\\` was excluded). Her card is therefore its own thing:

  * ONE view, from the front (+X, the way her rig faces), 256 x 256 texels per picture instead of the usual 32 / 64 px cells of a
    58 or 8 view atlas. At run time the single view is always the one nearest the camera, so the card is a billboard.
  * ADDITIVE: the picture holds her light on black (the sum of every surface the ray crosses, as an additive shader draws), level.c draws it
    with the additive header, so the black costs nothing and nothing is cut out.
  * Static card (impostors.pak row, her idle frame): one 256 x 256 picture, VQ, mipmapped.
  * Scripted clips (scripted_impostors.pak, key scene << 24 | clip << 16 | model): up to 16 poses of one clip in a 1024 x 1024 atlas
    (4 x 4 cells), root motion stored per source frame exactly as bake_scripted_impostors.py does. Her longest clip is 296 frames, so it is
    sampled at about 1.6 Hz (the rest of the cards sample at 6 Hz); that is the price of 256 px per pose in 350 KB of VRAM.

Not OpenCE: OpenCE draws her mesh with the cortana_body / cortana_hair shaders (docs/archive/campaign/CAMPAIGN_PRESENTATION.md). A card is a Dreamcast
adaptation for vertex and fill cost, the same departure as every card (docs/archive/graphics/IMPOSTORS.md); the mesh remains the fallback when the card
cannot be had.
"""
from __future__ import annotations

import io
import math
import struct
import zlib
from pathlib import Path

import numpy as np
from PIL import Image

import bake_impostors as bi
import bake_scripted_impostors as bs
import convert_bitmaps as cbm
import custom_models as cm

PATH = "characters\\cortana\\cortana"
CELL = 256
STATIC_SIDE = 256
CLIP_SIDE = 1024
CLIP_GRID = CLIP_SIDE // CELL
MAX_POSES = CLIP_GRID * CLIP_GRID
POSE_HZ = 6
MARGIN = 6                      # texels of black around the figure inside a cell, so bilinear and mip filtering stay inside it
SS = 2                          # supersampling per texel (256 px cells: the figure is already large)
# The view looks at her from +X (the camera at +X, up Z): image right is +Y. bake_scripted_impostors VIEWS[0] is the same triple.
FRONT = (np.array([1.0, 0.0, 0.0]), np.array([0.0, 1.0, 0.0]), np.array([0.0, 0.0, 1.0]))
PREFER = Path(__file__).resolve().parents[2] / "import" / "prefer" / "characters" / "cortana" / "cortana.dcactor"


def is_cortana(path: str) -> bool:
    return str(path) == PATH


def load_textures(root: Path, model: dict, retail=None, tint=None) -> dict:
    """{bitmap tag: RGBA float array} of every shader of the model. A preferred replacement's bitmaps are not retail tags: their pixels come
    from the package's own PNG, found through the tagindex row `preferred\\<path>\\<material>` the build wrote (apply_preferred_models.py)."""
    out = {}
    rows = cm.read_tagindex((Path(root) / "tagindex.bin").read_bytes())
    prefix = "preferred\\" + PATH + "\\"
    package = cm.read_package(PREFER) if PREFER.is_file() else None
    materials = {}
    if package:
        for name, spec in (package["meta"].get("materials") or {}).items():
            materials[cm.clean(name)] = spec.get("texture")
    for _kind, base in model["shaders"]:
        if base in out or base == 0xFFFFFFFF:
            continue
        name = rows[base][1] if base < len(rows) else ""
        if name.startswith(prefix) and package:
            texture = materials.get(name[len(prefix):])
            if texture in package["files"]:
                image = Image.open(io.BytesIO(package["files"][texture])).convert("RGBA")
                out[base] = np.asarray(image).astype(np.float64)
                continue
        if retail is not None and base < len(retail.tags):
            out.update(bi.load_textures(retail, dict(model, shaders=[(0, base)]), tint or {}))
    return out


def render(model: dict, textures: dict, cell: int, centre, half: float) -> np.ndarray:
    """One additive picture of the posed model, RGBA uint8: light on black, alpha 255 where any light fell."""
    right, up, d = FRONT[1], FRONT[2], FRONT[0]
    size = cell * SS
    scale = size / (2.0 * half)
    colour = np.zeros((size * size, 3))
    p = model["p"] - centre
    xy = np.stack([p @ right * scale + size / 2, size / 2 - p @ up * scale], 1)
    uv = model["verts"]["uv"].astype(np.float64) / 32767.0
    for shader, _first, idx in model["pieces"]:
        base = model["shaders"][shader][1]
        tex = textures.get(base)
        if tex is None or not len(idx):
            continue
        tri, pix, bary = bi.rasterize(xy, idx, size)
        if not len(tri):
            continue
        corners = idx[tri]
        u = (uv[corners, 0] * bary).sum(1) * model["uscale"]
        v = (uv[corners, 1] * bary).sum(1) * model["vscale"]
        th, tw = tex.shape[:2]
        texel = tex[np.floor((v % 1.0) * th).astype(np.int64) % th, np.floor((u % 1.0) * tw).astype(np.int64) % tw]
        np.add.at(colour, pix, texel[:, :3])   # additive: every surface the ray crosses adds its light
    mean = colour.reshape(cell, SS, cell, SS, 3).mean((1, 3))
    out = np.zeros((cell, cell, 4), np.uint8)
    out[..., :3] = np.clip(mean, 0, 255).astype(np.uint8)
    out[..., 3] = np.where(mean.max(-1) > 0.5, 255, 0)
    return out


def frame_of(model: dict, textures: dict):
    """Card centre and half size for a posed model: the box of every vertex that has a texture, square, with the margin."""
    used = np.unique(np.concatenate([idx.ravel() for shader, _f, idx in model["pieces"]
                                     if textures.get(model["shaders"][shader][1]) is not None and len(idx)]))
    pts = model["p"][used]
    lo, hi = pts.min(0), pts.max(0)
    centre = (lo + hi) / 2
    extent = max(float(hi[1] - lo[1]), float(hi[2] - lo[2]), 0.01) / 2   # the picture is right (Y) by up (Z)
    return centre, extent * CELL / (CELL - 2 * MARGIN)


def encode(atlas: np.ndarray, side: int):
    image = Image.fromarray(atlas, "RGBA")
    levels = cbm.mip_chain(image, side)
    texture = cbm.vq_encode([cbm.pack_pixels(np.asarray(lv), cbm.FMT_1555) for lv in levels], cbm.FMT_1555)
    return image, levels, texture


def static_card(model: dict, textures: dict, cutoff0: float):
    """-> (DCIM blob, image): her idle frame (the caller posed the model) as one 256 x 256 additive picture, or None."""
    if not any(textures.get(model["shaders"][s][1]) is not None for s, _f, _i in model["pieces"]):
        return None
    centre, half = frame_of(model, textures)
    atlas = render(model, textures, CELL, centre, half)
    if not atlas[..., 3].any():
        return None
    image, levels, texture = encode(atlas, STATIC_SIDE)
    flags = cbm.F_TWIDDLE | cbm.F_VQ | cbm.F_MIPS
    table = bi.CEL.pack(*FRONT[0], *FRONT[1], *FRONT[2])
    tex_offset = (bi.HEADER.size + len(table) + 31) & ~31
    head = bi.HEADER.pack(b"DCIM", 1, 1, STATIC_SIDE, 1, cbm.FMT_1555, flags, len(levels), 0, half, model["radius"], cutoff0,
                          *centre, tex_offset, len(texture))
    blob = head + table
    return blob + b"\0" * (tex_offset - len(blob)) + texture, image


def clip_card(model: dict, textures: dict, graph: bytes, clip: int, model_crc: int):
    """-> (DCIA blob, image, info): one cutscene clip, up to 16 poses in a 1024 x 1024 atlas, one view."""
    name, parents, rotations, positions = bs.decode_clip(graph, clip)
    if len(parents) != len(model["nodes"]):
        raise ValueError("cinematic graph/model node mismatch")
    frames = len(rotations)
    count = min(MAX_POSES, max(2 if frames > 1 else 1, math.floor((frames - 1) * POSE_HZ / 30) + 1))
    times = np.unique(np.rint(np.linspace(0, frames - 1, count)).astype(int))
    atlas = np.zeros((CLIP_SIDE, CLIP_SIDE, 4), np.uint8)
    records = []
    for sample, frame in enumerate(times):
        posed = bs.root_relative_pose(model, parents, rotations[frame], positions[frame])
        centre, half = frame_of(posed, textures)
        records.append((float(frame), half, *centre))
        y, x = sample // CLIP_GRID * CELL, sample % CLIP_GRID * CELL
        atlas[y:y + CELL, x:x + CELL] = render(posed, textures, CELL, centre, half)
    if not atlas[..., 3].any():
        raise ValueError(f"empty scripted atlas: {name}")
    image, levels, texture = encode(atlas, CLIP_SIDE)
    roots = bs.root_track(model, rotations, positions).astype("<f4").tobytes()
    poses = np.asarray(records, dtype="<f4").tobytes()
    roots_at = bs.HEADER.size
    poses_at = roots_at + len(roots)
    atlas_at = (poses_at + len(poses) + 31) & ~31
    table = bi.CEL.pack(*FRONT[0], *FRONT[1], *FRONT[2])
    tex_at = (bi.HEADER.size + len(table) + 31) & ~31
    atlas_header = bi.HEADER.pack(b"DCIM", 1, 1, CLIP_SIDE, CLIP_GRID, cbm.FMT_1555, cbm.F_TWIDDLE | cbm.F_VQ | cbm.F_MIPS,
                                  len(levels), 0, records[0][1], model["radius"], 0., *records[0][2:], tex_at, len(texture))
    blob = bs.HEADER.pack(b"DCIA", 1, frames, len(times), 1, atlas_at, roots_at, poses_at, zlib.crc32(graph), model_crc) + roots + poses
    blob += bytes(atlas_at - len(blob)) + atlas_header + table
    blob += bytes(atlas_at + tex_at - len(blob)) + texture
    return blob, image, dict(name=name, frames=frames, poses=len(times), views=1, bytes=len(blob),
                             pose_hz=round((len(times) - 1) * 30 / max(1, frames - 1), 3))
