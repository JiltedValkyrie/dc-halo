#!/usr/bin/env python3
"""Generate optional GDEMU / openMenu cover art for Halo CE PC: Dreamcast Evolved.

Derives custom GDEMU / openMenu artwork locally from a user-supplied 1080x1080
base cover image (never ships copyrighted artwork). Preserves the main cover
composition, "HALO" logotype, and top-right Dreamcast swirl corner badge,
replaces the subtitle banner with a high-contrast Halo PC UNSC tactical ribbon
reading:

    PC EDITION  *  DREAMCAST EVOLVED

and adds a configurable bottom-left edition badge (default: "HALO PC /
PC EXCLUSIVES") aligned to the cover's print margins.

Exports:
  - 1080x1080 PNG + high-quality JPG master cover
  - 256x256 PNG + RGB565 square-twiddled PVR (openMenu BOX.DAT, 131,104 bytes)
  - 128x128 PNG + RGB565 square-twiddled PVR (openMenu ICON.DAT, 32,800 bytes)
  - gdemu_entry.json (ready-to-use openMenu metadata; NEVER modifies any SD card)
  - Optional mirror directory copy for halo-pc-* filenames
  - Optional 1440x1080 composite preview sheet showing the 1080px master alongside
    decoded RGB565 PVR 256x256 BOX.DAT and 128x128 ICON.DAT outputs.

Usage:
    python tools/assets/pc_cover_art.py [--src PATH] [--out-dir DIR]
                                        [--badge-title TEXT] [--badge-sub TEXT]
                                        [--mirror-dir DIR] [--preview PATH]
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_SRC = REPO_ROOT / "assets_editable" / "halo-box-art-NA.jpg"
DEFAULT_OUT_DIR = REPO_ROOT / "assets_build" / "gdemu_artwork"
DEFAULT_MIRROR_DIR: Path | None = None

# openMenu PVR texture constants (matches tools/gdemu_cover.py)
GBIX_INDEX = 1001
PVR_RGB565 = 0x01
PVR_TWIDDLED = 0x01
BOX_SIDE = 256
ICON_SIDE = 128
BOX_PVR_BYTES = 32 + BOX_SIDE * BOX_SIDE * 2    # 131,104 bytes
ICON_PVR_BYTES = 32 + ICON_SIDE * ICON_SIDE * 2  # 32,800 bytes

# openMenu / GDEMU suggested metadata for Halo CE PC Dreamcast edition.
# Uses unique 10-char Dreamcast product serial HALODCEPC1 so it never collides with
# HALODCE001 (NA), HALODCE002 (EU), or HALODCEG01 (Gallery) on the same SD card.
GDEMU_METADATA = {
    "serial": "HALODCEPC1",
    "product": "HALODCEPC1",
    "name": "HALO PC: DREAMCAST EVOLVED",
    "short_title": "HALO PC EDITION",
    "edition": "PC Exclusives",
    "disc": "1/1",
    "region": "JUE",
    "vga": True,
    "vga_flag": "1",
    "version": "V0.910",
    "date": "20261228",
    "genre": "First-Person Shooter",
    "players": 1,
    "vmu_blocks": 35,
    "network": 0,
    "meta_genre_flags": 0,
    "meta_accessory_flags": 0,
    "description": (
        "Halo: Combat Evolved PC Edition for Sega Dreamcast (PC Exclusives). "
        "Includes all 6 PC multiplayer maps (Danger Canyon, Death Island, "
        "Gephyrophobia, Ice Fields, Infinity, Timberland), Flamethrower, "
        "Fuel Rod Gun, and Rocket Warthog."
    ),
}

# Font lookup order: Bahnschrift variable font matches Halo CE's DIN-condensed subtitle aesthetic
FONT_CANDIDATES = (
    Path(r"C:\Windows\Fonts\bahnschrift.ttf"),
    Path(r"C:\Windows\Fonts\DejaVuSansCondensed-Bold.ttf"),
    Path(r"C:\Windows\Fonts\arialbd.ttf"),
)


def _find_font_path() -> Path:
    for p in FONT_CANDIDATES:
        if p.is_file():
            return p
    raise FileNotFoundError(f"None of the expected TrueType fonts were found: {FONT_CANDIDATES}")


def load_condensed_font(size: int, weight: int = 700, width: int = 75) -> ImageFont.FreeTypeFont:
    path = _find_font_path()
    font = ImageFont.truetype(str(path), size)
    if path.name.lower() == "bahnschrift.ttf":
        try:
            font.set_variation_by_axes([weight, width])
        except Exception:
            pass
    return font


def chamfer_poly(
    x0: float, y0: float, x1: float, y1: float,
    tl: float = 0, tr: float = 0, br: float = 0, bl: float = 0,
) -> list[tuple[float, float]]:
    pts: list[tuple[float, float]] = []
    pts += [(x0 + tl, y0)] if tl else [(x0, y0)]
    pts += [(x1 - tr, y0), (x1, y0 + tr)] if tr else [(x1, y0)]
    pts += [(x1, y1 - br), (x1 - br, y1)] if br else [(x1, y1)]
    pts += [(x0 + bl, y1), (x0, y1 - bl)] if bl else [(x0, y1)]
    if tl:
        pts += [(x0, y0 + tl)]
    return pts


def measure_tracked_text(
    text: str, font: ImageFont.FreeTypeFont, tracking: float = 2.0,
) -> tuple[float, tuple[int, int, int, int]]:
    if not text:
        return 0.0, (0, 0, 0, 0)
    total = sum(font.getlength(ch) for ch in text) + tracking * (len(text) - 1)
    bbox = font.getbbox(text)
    return total, bbox


def draw_gradient_text(
    canvas_rgba: Image.Image,
    xy: tuple[float, float],
    text: str,
    font: ImageFont.FreeTypeFont,
    top_rgb: tuple[int, int, int],
    bot_rgb: tuple[int, int, int],
    tracking: float = 2.0,
    glow_rgba: tuple[int, int, int, int] | None = None,
    shadow_rgba: tuple[int, int, int, int] | None = (0, 0, 0, 220),
    shadow_offset: tuple[int, int] = (2, 2),
) -> tuple[float, int]:
    """Render tracked uppercase typography with vertical metallic gradient, shadow, and optional glow."""
    w_est, bbox = measure_tracked_text(text, font, tracking)
    pad = 24
    tw = int(np.ceil(w_est)) + pad * 2
    th = (bbox[3] - bbox[1]) + pad * 2

    mask = Image.new("L", (tw, th), 0)
    md = ImageDraw.Draw(mask)
    x = float(pad)
    y_draw = float(pad - bbox[1])
    for i, ch in enumerate(text):
        md.text((x, y_draw), ch, font=font, fill=255)
        x += font.getlength(ch) + (tracking if i < len(text) - 1 else 0)

    grad = np.zeros((th, tw, 4), dtype=np.uint8)
    y_start = pad
    y_end = max(pad + 1, th - pad)
    for row in range(th):
        t = float(np.clip((row - y_start) / max(1, (y_end - y_start)), 0.0, 1.0))
        grad[row, :, 0] = int(round(top_rgb[0] * (1.0 - t) + bot_rgb[0] * t))
        grad[row, :, 1] = int(round(top_rgb[1] * (1.0 - t) + bot_rgb[1] * t))
        grad[row, :, 2] = int(round(top_rgb[2] * (1.0 - t) + bot_rgb[2] * t))
    grad[:, :, 3] = np.asarray(mask)
    fg = Image.fromarray(grad, "RGBA")

    px = int(round(xy[0] - pad))
    py = int(round(xy[1] - pad))

    if shadow_rgba is not None:
        sh_mask = mask.filter(ImageFilter.GaussianBlur(2.0))
        sh = Image.new("RGBA", (tw, th), shadow_rgba[:3] + (0,))
        sh_a = (np.asarray(sh_mask, dtype=np.float32) * (shadow_rgba[3] / 255.0)).astype(np.uint8)
        sh.putalpha(Image.fromarray(sh_a, "L"))
        canvas_rgba.alpha_composite(sh, (px + shadow_offset[0], py + shadow_offset[1]))

    if glow_rgba is not None:
        gl_mask = mask.filter(ImageFilter.GaussianBlur(4.0))
        gl = Image.new("RGBA", (tw, th), glow_rgba[:3] + (0,))
        gl_a = (np.asarray(gl_mask, dtype=np.float32) * (glow_rgba[3] / 255.0)).astype(np.uint8)
        gl.putalpha(Image.fromarray(gl_a, "L"))
        canvas_rgba.alpha_composite(gl, (px, py))

    canvas_rgba.alpha_composite(fg, (px, py))
    return w_est, (bbox[3] - bbox[1])


def clean_old_subtitle(base_rgb: Image.Image) -> Image.Image:
    """Erase the original 'DREAMCAST EVOLVED' subtitle strictly inside the new banner footprint.

    Inpainting stays strictly inside x=[86..642], y=[159..208] so the 'HALO' logo above (y<=148),
    Master Chief's Assault Rifle barrel below (y>=209), and the sky outside are untouched.
    """
    arr = np.asarray(base_rgb, dtype=np.float32)
    x0, y0, x1, y1 = 86, 159, 642, 208
    sub = arr[y0:y1, x0:x1]
    r, g, b = sub[:, :, 0], sub[:, :, 1], sub[:, :, 2]

    core_mask = ((r > 135) & (g > 135) & (b > 135)) | (
        (r > 110) & (g > 115) & (b > 155) & ((r + g) > 235)
    )
    mask_img = Image.fromarray((core_mask.astype(np.uint8) * 255), mode="L").filter(ImageFilter.MaxFilter(9))
    mask_d = np.asarray(mask_img) > 0

    cleaned = arr.copy()
    sub_c = cleaned[y0:y1, x0:x1].copy()
    H, W = mask_d.shape
    for x in range(W):
        col_mask = mask_d[:, x]
        if not col_mask.any():
            continue
        gx = x0 + x
        top_col = np.median(arr[y0 - 4:y0, gx], axis=0)
        if 388 <= gx <= 465:
            bot_col = top_col * 0.96 + np.array([2.0, 4.0, 8.0], dtype=np.float32)
        else:
            bot_col = np.median(arr[y1 + 1:y1 + 6, gx], axis=0)
        ys = np.where(col_mask)[0]
        for y in ys:
            t = (y + 1.0) / (H + 1.0)
            sub_c[y, x] = (1.0 - t) * top_col + t * bot_col

    blurred = np.asarray(
        Image.fromarray(np.clip(sub_c, 0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.4)),
        dtype=np.float32,
    )
    sub_c[mask_d] = 0.55 * sub_c[mask_d] + 0.45 * blurred[mask_d]
    cleaned[y0:y1, x0:x1] = sub_c
    return Image.fromarray(np.clip(cleaned, 0, 255).astype(np.uint8), "RGB")


def draw_pc_subtitle_banner(canvas_rgba: Image.Image) -> None:
    """Draw the Halo PC tactical ribbon: 'PC EDITION * DREAMCAST EVOLVED' at x=[36..726], y=[158..209].

    Aligned flush left with the 'HALO' logotype (x=36), 10px below 'HALO' (y=148),
    75px clear of the orange Dreamcast badge (x=801), and stopping cleanly above
    Master Chief's Assault Rifle barrel (y>=209).
    """
    x0, y0, x1, y1 = 36, 158, 726, 209
    w, h = x1 - x0, y1 - y0

    # Soft outer drop shadow
    sh = Image.new("RGBA", canvas_rgba.size, (0, 0, 0, 0))
    ImageDraw.Draw(sh).polygon(chamfer_poly(x0 + 2, y0 + 4, x1 + 2, y1 + 4, tl=10, br=10), fill=(0, 0, 0, 175))
    sh = sh.filter(ImageFilter.GaussianBlur(6))
    canvas_rgba.alpha_composite(sh)

    # Dark UNSC obsidian-navy translucent glass body
    mask = Image.new("L", canvas_rgba.size, 0)
    ImageDraw.Draw(mask).polygon(chamfer_poly(x0, y0, x1, y1, tl=10, br=10), fill=255)
    ga = np.zeros((h, w, 4), dtype=np.uint8)
    for row in range(h):
        t = row / max(1, h - 1)
        ga[row, :, 0] = int(round(7 + 10 * (1.0 - t)))
        ga[row, :, 1] = int(round(17 + 19 * (1.0 - t)))
        ga[row, :, 2] = int(round(32 + 28 * (1.0 - t)))
        ga[row, :, 3] = 234
    # Subtle glass top highlight strip
    ga[0:14, :, 0] = np.clip(ga[0:14, :, 0].astype(int) + 10, 0, 255)
    ga[0:14, :, 1] = np.clip(ga[0:14, :, 1].astype(int) + 20, 0, 255)
    ga[0:14, :, 2] = np.clip(ga[0:14, :, 2].astype(int) + 32, 0, 255)

    body = Image.new("RGBA", canvas_rgba.size, (0, 0, 0, 0))
    body.paste(Image.fromarray(ga, "RGBA"), (x0, y0))
    body.putalpha(Image.fromarray(np.minimum(np.asarray(body)[:, :, 3], np.asarray(mask)), "L"))
    canvas_rgba.alpha_composite(body)

    f_pc = load_condensed_font(50, weight=700, width=78)
    f_sub = load_condensed_font(50, weight=700, width=75)
    t1 = "PC EDITION"
    t2 = "DREAMCAST EVOLVED"
    w1, bb1 = measure_tracked_text(t1, f_pc, tracking=2.2)
    w2, _bb2 = measure_tracked_text(t2, f_sub, tracking=1.8)

    # Electric Halo-PC cyan angled left tab for "PC EDITION" (maximizes readability down to 128x128)
    split_x = int(x0 + w1 + 42)
    slant = 12
    tab_pts = [(x0 + 10, y0), (split_x + slant, y0), (split_x - slant, y1), (x0, y1), (x0, y0 + 10)]
    tmask = Image.new("L", canvas_rgba.size, 0)
    ImageDraw.Draw(tmask).polygon(tab_pts, fill=255)
    ta = np.zeros((h, w, 4), dtype=np.uint8)
    for row in range(h):
        t = row / max(1, h - 1)
        ta[row, :, 0] = int(round(134 * (1.0 - t) + 36 * t))
        ta[row, :, 1] = int(round(247 * (1.0 - t) + 196 * t))
        ta[row, :, 2] = int(round(255 * (1.0 - t) + 242 * t))
        ta[row, :, 3] = 252
    tab_img = Image.new("RGBA", canvas_rgba.size, (0, 0, 0, 0))
    tab_img.paste(Image.fromarray(ta, "RGBA"), (x0, y0))
    tab_img.putalpha(Image.fromarray(np.minimum(np.asarray(tab_img)[:, :, 3], np.asarray(tmask)), "L"))
    canvas_rgba.alpha_composite(tab_img)

    # Crisp metallic borders + diagonal foil seam highlight
    ov = Image.new("RGBA", canvas_rgba.size, (0, 0, 0, 0))
    od = ImageDraw.Draw(ov)
    od.polygon(chamfer_poly(x0, y0, x1, y1, tl=10, br=10), outline=(92, 228, 255, 228), width=2)
    od.line([(x0 + 10, y0 + 1), (x1 - 1, y0 + 1)], fill=(200, 252, 255, 248), width=2)
    od.line([(split_x + slant, y0 + 1), (split_x - slant, y1 - 1)], fill=(215, 253, 255, 235), width=2)
    canvas_rgba.alpha_composite(ov)

    # Optical vertical centering inside the 51px bar
    ty = y0 + (h - (bb1[3] - bb1[1])) / 2.0

    # Left tab text: dark navy on bright electric cyan
    draw_gradient_text(
        canvas_rgba, (x0 + 19, ty), t1, f_pc,
        top_rgb=(4, 15, 26), bot_rgb=(10, 30, 48),
        tracking=2.2, glow_rgba=None, shadow_rgba=(215, 252, 255, 130), shadow_offset=(0, 1),
    )

    # Right dark glass text: cyan diamond bullet + pure silver-white DREAMCAST EVOLVED
    right_start = split_x + 12
    right_end = x1 - 16
    dot_gap = 24
    sx2 = right_start + (right_end - right_start - (dot_gap + w2)) / 2.0
    dcx = sx2 + 5.0
    dcy = y0 + h / 2.0
    ov2 = Image.new("RGBA", canvas_rgba.size, (0, 0, 0, 0))
    ImageDraw.Draw(ov2).polygon(
        [(dcx, dcy - 5.5), (dcx + 5.5, dcy), (dcx, dcy + 5.5), (dcx - 5.5, dcy)],
        fill=(112, 242, 255, 255),
    )
    canvas_rgba.alpha_composite(ov2)

    draw_gradient_text(
        canvas_rgba, (sx2 + dot_gap, ty), t2, f_sub,
        top_rgb=(255, 255, 255), bot_rgb=(220, 240, 255),
        tracking=1.8, glow_rgba=(100, 200, 255, 55), shadow_rgba=(0, 0, 0, 225), shadow_offset=(2, 2),
    )


def draw_edition_badge(
    canvas_rgba: Image.Image,
    badge_title: str = "HALO PC",
    badge_sub: str = "PC EXCLUSIVES",
) -> None:
    """Draw the bottom-left UNSC edition badge at x=[36..366], y=[930..1040].

    Matches the cover's exact 36px left / 40px bottom outer print margin, diagonally balancing
    the orange Dreamcast badge in the top-right corner with zero overlap on any character.
    """
    bx0, by0, bx1, by1 = 36, 930, 366, 1040
    w, h = bx1 - bx0, by1 - by0

    sh = Image.new("RGBA", canvas_rgba.size, (0, 0, 0, 0))
    ImageDraw.Draw(sh).polygon(chamfer_poly(bx0 + 3, by0 + 5, bx1 + 3, by1 + 5, tl=14, br=14), fill=(0, 0, 0, 165))
    sh = sh.filter(ImageFilter.GaussianBlur(7))
    canvas_rgba.alpha_composite(sh)

    mask = Image.new("L", canvas_rgba.size, 0)
    ImageDraw.Draw(mask).polygon(chamfer_poly(bx0, by0, bx1, by1, tl=14, br=14), fill=255)

    ga = np.zeros((h, w, 4), dtype=np.uint8)
    for row in range(h):
        t = row / max(1, h - 1)
        ga[row, :, 0] = int(round(10 + 9 * (1.0 - t)))
        ga[row, :, 1] = int(round(22 + 16 * (1.0 - t)))
        ga[row, :, 2] = int(round(38 + 22 * (1.0 - t)))
        ga[row, :, 3] = 232
    ga[0:24, :, 0] = np.clip(ga[0:24, :, 0].astype(int) + 12, 0, 255)
    ga[0:24, :, 1] = np.clip(ga[0:24, :, 1].astype(int) + 22, 0, 255)
    ga[0:24, :, 2] = np.clip(ga[0:24, :, 2].astype(int) + 32, 0, 255)
    for col in range(min(96, w)):
        s = (1.0 - col / 96.0) ** 2
        ga[:, col, 0] = np.clip(ga[:, col, 0].astype(float) + 12 * s, 0, 255).astype(np.uint8)
        ga[:, col, 1] = np.clip(ga[:, col, 1].astype(float) + 42 * s, 0, 255).astype(np.uint8)
        ga[:, col, 2] = np.clip(ga[:, col, 2].astype(float) + 56 * s, 0, 255).astype(np.uint8)

    body = Image.new("RGBA", canvas_rgba.size, (0, 0, 0, 0))
    body.paste(Image.fromarray(ga, "RGBA"), (bx0, by0))
    body.putalpha(Image.fromarray(np.minimum(np.asarray(body)[:, :, 3], np.asarray(mask)), "L"))
    canvas_rgba.alpha_composite(body)

    ov = Image.new("RGBA", canvas_rgba.size, (0, 0, 0, 0))
    od = ImageDraw.Draw(ov)
    # Left glowing cyan vertical bevel
    od.polygon([
        (bx0 + 14, by0 + 1), (bx0 + 22, by0 + 1),
        (bx0 + 8, by0 + 15), (bx0 + 8, by1 - 2),
        (bx0 + 2, by1 - 2), (bx0 + 2, by0 + 14),
    ], fill=(86, 234, 255, 245))
    od.polygon(chamfer_poly(bx0, by0, bx1, by1, tl=14, br=14), outline=(74, 214, 248, 208), width=2)
    od.line([(bx0 + 14, by0 + 1), (bx1 - 1, by0 + 1)], fill=(165, 247, 255, 245), width=2)

    # Minimalist UNSC angular emblem (beveled octagonal open-right cyan ring + white core diamond)
    cx, cy = bx0 + 44, (by0 + by1) // 2
    od.polygon([
        (cx + 16, cy - 13), (cx + 9, cy - 23), (cx - 10, cy - 23), (cx - 19, cy - 12),
        (cx - 19, cy + 13), (cx - 10, cy + 24), (cx + 9, cy + 24), (cx + 16, cy + 14),
        (cx + 8, cy + 9), (cx + 4, cy + 14), (cx - 6, cy + 14), (cx - 9, cy + 9),
        (cx - 9, cy - 8), (cx - 6, cy - 13), (cx + 4, cy - 13), (cx + 8, cy - 8),
    ], fill=(86, 234, 255, 250))
    od.polygon([(cx + 10, cy - 7), (cx + 17, cy), (cx + 10, cy + 7), (cx + 3, cy)], fill=(242, 253, 255, 255))

    # Symmetrical divider between badge title and subtitle
    tx0 = bx0 + 76
    tx1 = bx1 - 18
    div_y = by0 + 60
    od.line([(tx0, div_y), (tx1, div_y)], fill=(84, 230, 255, 180), width=2)
    canvas_rgba.alpha_composite(ov)

    title_upper = badge_title.strip().upper() or "HALO PC"
    sub_upper = badge_sub.strip().upper() or "PC EXCLUSIVES"
    f_val = load_condensed_font(48, weight=700, width=82)
    f_sub = load_condensed_font(31, weight=700, width=78)
    w_val, _ = measure_tracked_text(title_upper, f_val, tracking=5.5)
    w_sub, _ = measure_tracked_text(sub_upper, f_sub, tracking=3.0)
    area_w = tx1 - tx0

    draw_gradient_text(
        canvas_rgba, (tx0 + (area_w - w_val) / 2.0, by0 + 15), title_upper, f_val,
        top_rgb=(255, 255, 255), bot_rgb=(215, 240, 255),
        tracking=5.5, glow_rgba=(72, 220, 255, 80), shadow_rgba=(0, 0, 0, 215), shadow_offset=(2, 2),
    )
    draw_gradient_text(
        canvas_rgba, (tx0 + (area_w - w_sub) / 2.0, by0 + 72), sub_upper, f_sub,
        top_rgb=(154, 249, 255), bot_rgb=(64, 218, 252),
        tracking=3.0, glow_rgba=(50, 215, 255, 75), shadow_rgba=(0, 0, 0, 210), shadow_offset=(1, 2),
    )


def render_cover_1080(
    src_path: Path,
    badge_title: str = "HALO PC",
    badge_sub: str = "PC EXCLUSIVES",
) -> Image.Image:
    """Compose the 1080x1080 RGB Halo CE PC Dreamcast Evolved master cover art."""
    with Image.open(src_path) as im:
        im.load()
        if im.size != (1080, 1080):
            im = im.convert("RGB").resize((1080, 1080), Image.LANCZOS)
        else:
            im = im.convert("RGB")
    cleaned = clean_old_subtitle(im)
    canvas = cleaned.convert("RGBA")
    draw_pc_subtitle_banner(canvas)
    draw_edition_badge(canvas, badge_title=badge_title, badge_sub=badge_sub)
    return canvas.convert("RGB")


def twiddle_index(x: int, y: int) -> int:
    """Square twiddled Morton index matching tools/gdemu_cover.py (y bits even, x bits odd)."""
    n = 0
    for bit in range(16):
        n |= ((y >> bit) & 1) << (2 * bit)
        n |= ((x >> bit) & 1) << (2 * bit + 1)
    return n


def encode_pvr_rgb565_twiddled(img: Image.Image) -> bytes:
    """Encode a square RGB image into openMenu's GBIX+PVRT RGB565 square-twiddled PVR format."""
    if img.mode != "RGB":
        img = img.convert("RGB")
    side = img.size[0]
    if img.size[1] != side or (side & (side - 1)) != 0:
        raise ValueError(f"PVR requires square power-of-two dimensions, got {img.size}")
    raw = img.tobytes()
    texels = [0] * (side * side)
    for y in range(side):
        row_base = y * side
        for x in range(side):
            i = 3 * (row_base + x)
            texels[twiddle_index(x, y)] = ((raw[i] >> 3) << 11) | ((raw[i + 1] >> 2) << 5) | (raw[i + 2] >> 3)
    data = struct.pack(f"<{side * side}H", *texels)
    head = b"GBIX" + struct.pack("<III", 8, GBIX_INDEX, 0)
    head += b"PVRT" + struct.pack("<IBBHHH", len(data) + 8, PVR_RGB565, PVR_TWIDDLED, 0, side, side)
    return head + data


def decode_pvr_rgb565_twiddled(blob: bytes) -> Image.Image:
    """Decode an openMenu GBIX+PVRT RGB565 square-twiddled PVR back to RGB for verification."""
    if len(blob) < 32 or blob[:4] != b"GBIX" or blob[16:20] != b"PVRT":
        raise ValueError("Invalid GBIX/PVRT header")
    gbix_len, gbix_idx, _ = struct.unpack_from("<III", blob, 4)
    pvrt_len, fmt, layout, _res, w, h = struct.unpack_from("<IBBHHH", blob, 20)
    if (gbix_len, gbix_idx, fmt, layout) != (8, GBIX_INDEX, PVR_RGB565, PVR_TWIDDLED):
        raise ValueError(f"Unexpected PVR header fields: gbix=({gbix_len},{gbix_idx}) fmt={fmt} layout={layout}")
    if w != h or pvrt_len != w * h * 2 + 8 or len(blob) != 32 + w * h * 2:
        raise ValueError(f"PVR payload size mismatch for {w}x{h}: len={len(blob)} pvrt_len={pvrt_len}")
    texels = struct.unpack_from(f"<{w * h}H", blob, 32)
    out = np.zeros((h, w, 3), dtype=np.uint8)
    for y in range(h):
        for x in range(w):
            px = texels[twiddle_index(x, y)]
            r5 = (px >> 11) & 0x1F
            g6 = (px >> 5) & 0x3F
            b5 = px & 0x1F
            out[y, x, 0] = (r5 << 3) | (r5 >> 2)
            out[y, x, 1] = (g6 << 2) | (g6 >> 4)
            out[y, x, 2] = (b5 << 3) | (b5 >> 2)
    return Image.fromarray(out, "RGB")


def render_preview_sheet(
    cover_1080: Image.Image,
    box_pvr_rgb: Image.Image,
    icon_pvr_rgb: Image.Image,
) -> Image.Image:
    """Build a crisp 1440x1080 presentation sheet: 1:1 1080px cover + RGB565 PVR 256/128 previews."""
    sheet = Image.new("RGBA", (1440, 1080), (10, 15, 24, 255))
    # Subtle dark slate right sidebar background gradient
    side_arr = np.zeros((1080, 360, 4), dtype=np.uint8)
    for row in range(1080):
        t = row / 1079.0
        side_arr[row, :, 0] = int(round(12 + 6 * (1.0 - t)))
        side_arr[row, :, 1] = int(round(20 + 10 * (1.0 - t)))
        side_arr[row, :, 2] = int(round(34 + 14 * (1.0 - t)))
        side_arr[row, :, 3] = 255
    sheet.paste(Image.fromarray(side_arr, "RGBA"), (1080, 0))
    sheet.paste(cover_1080.convert("RGBA"), (0, 0))

    d = ImageDraw.Draw(sheet)
    d.line([(1080, 0), (1080, 1080)], fill=(72, 212, 248, 220), width=3)

    f_hdr = load_condensed_font(34, weight=700, width=80)
    f_lbl = load_condensed_font(24, weight=700, width=82)
    f_meta = load_condensed_font(21, weight=600, width=85)

    sx = 1080
    # Header block
    draw_gradient_text(
        sheet, (sx + 32, 34), "GDEMU / OPENMENU", f_hdr,
        top_rgb=(170, 248, 255), bot_rgb=(64, 220, 252), tracking=2.0,
        glow_rgba=(40, 200, 255, 70), shadow_rgba=(0, 0, 0, 180), shadow_offset=(1, 2),
    )
    draw_gradient_text(
        sheet, (sx + 32, 74), "HALO CE PC EXCLUSIVES", f_lbl,
        top_rgb=(255, 255, 255), bot_rgb=(210, 232, 250), tracking=1.5,
        shadow_rgba=(0, 0, 0, 180), shadow_offset=(1, 1),
    )
    d.line([(sx + 32, 114), (1440 - 32, 114)], fill=(72, 212, 248, 160), width=2)

    # 256x256 BOX.DAT PVR round-trip preview (1:1 pixels)
    bx = sx + (360 - 256) // 2
    by = 152
    d.rectangle([bx - 3, by - 3, bx + 258, by + 258], outline=(82, 226, 255, 210), width=2)
    sheet.paste(box_pvr_rgb.convert("RGBA"), (bx, by))
    draw_gradient_text(
        sheet, (bx, by + 272), "BOX.DAT  256x256 PVR", f_lbl,
        top_rgb=(150, 246, 255), bot_rgb=(68, 218, 250), tracking=1.5,
        shadow_rgba=(0, 0, 0, 180), shadow_offset=(1, 1),
    )
    d.text((bx, by + 302), "RGB565 Twiddled  |  131,104 B", font=f_meta, fill=(185, 210, 230, 240))

    # 128x128 ICON.DAT PVR round-trip preview (1:1 pixels)
    ix = sx + (360 - 128) // 2
    iy = 532
    d.rectangle([ix - 3, iy - 3, ix + 130, iy + 130], outline=(82, 226, 255, 210), width=2)
    sheet.paste(icon_pvr_rgb.convert("RGBA"), (ix, iy))
    draw_gradient_text(
        sheet, (sx + 56, iy + 144), "ICON.DAT  128x128 PVR", f_lbl,
        top_rgb=(150, 246, 255), bot_rgb=(68, 218, 250), tracking=1.5,
        shadow_rgba=(0, 0, 0, 180), shadow_offset=(1, 1),
    )
    d.text((sx + 56, iy + 174), "RGB565 Twiddled  |  32,800 B", font=f_meta, fill=(185, 210, 230, 240))

    # Metadata summary card
    d.line([(sx + 32, 766), (1440 - 32, 766)], fill=(72, 212, 248, 140), width=2)
    lines = [
        ("SERIAL", GDEMU_METADATA["serial"]),
        ("TITLE", "HALO PC: DREAMCAST EVOLVED"),
        ("REGION", f"{GDEMU_METADATA['region']}  |  VGA  |  DISC 1/1"),
        ("VMU", f"{GDEMU_METADATA['vmu_blocks']} BLOCKS  |  GBIX {GBIX_INDEX}"),
        ("MASTER", "1080x1080 PNG + JPG"),
    ]
    ly = 790
    for k, v in lines:
        d.text((sx + 32, ly), f"{k}:", font=f_meta, fill=(104, 234, 255, 255))
        d.text((sx + 32, ly + 22), v, font=f_meta, fill=(235, 245, 255, 250))
        ly += 54

    return sheet.convert("RGB")


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def build_gdemu_entry(
    out_dir: Path,
    mirror_dir: Path | None,
    pvr_stats: dict[str, dict],
    badge_title: str = "HALO PC",
) -> dict:
    entry = dict(GDEMU_METADATA)
    entry["edition"] = f"{badge_title.strip()} (PC Exclusives)"
    entry["openmenu_ini"] = {
        "name": GDEMU_METADATA["name"],
        "disc": GDEMU_METADATA["disc"],
        "vga": GDEMU_METADATA["vga_flag"],
        "region": GDEMU_METADATA["region"],
        "version": GDEMU_METADATA["version"],
        "date": GDEMU_METADATA["date"],
        "product": GDEMU_METADATA["product"],
    }
    entry["pvr_format"] = {
        "container": "GBIX+PVRT",
        "gbix_index": GBIX_INDEX,
        "pixel_format": "RGB565 (0x01)",
        "layout": "SQUARE_TWIDDLED (0x01)",
        "box_dat": pvr_stats["box"],
        "icon_dat": pvr_stats["icon"],
    }
    entry["artwork_files"] = {
        "cover_1080_png": "halo-pc-dce-cover-1080.png",
        "cover_1080_jpg": "halo-pc-dce-cover-1080.jpg",
        "box_256_png": "halo-pc-dce-box-256.png",
        "icon_128_png": "halo-pc-dce-icon-128.png",
        "box_256_pvr": "halo-pc-dce-box-256.pvr",
        "icon_128_pvr": "halo-pc-dce-icon-128.pvr",
    }
    if mirror_dir is not None:
        entry["mirror_files"] = {
            "cover_1080_png": "halo-pc-cover-1080.png",
            "cover_1080_jpg": "halo-pc-cover-1080.jpg",
            "box_256_png": "halo-pc-box-256.png",
            "icon_128_png": "halo-pc-icon-128.png",
            "box_256_pvr": "halo-pc-box-256.pvr",
            "icon_128_pvr": "halo-pc-icon-128.pvr",
        }
    return entry


def generate_all(
    src_path: Path,
    out_dir: Path,
    mirror_dir: Path | None = None,
    preview_path: Path | None = None,
    badge_title: str = "HALO PC",
    badge_sub: str = "PC EXCLUSIVES",
) -> dict[str, Path]:
    if not src_path.is_file():
        raise FileNotFoundError(f"Base artwork not found: {src_path}")

    out_dir.mkdir(parents=True, exist_ok=True)
    if mirror_dir is not None:
        mirror_dir.mkdir(parents=True, exist_ok=True)

    cover_1080 = render_cover_1080(src_path, badge_title=badge_title, badge_sub=badge_sub)
    box_256 = cover_1080.resize((BOX_SIDE, BOX_SIDE), Image.LANCZOS)
    icon_128 = cover_1080.resize((ICON_SIDE, ICON_SIDE), Image.LANCZOS)

    box_pvr = encode_pvr_rgb565_twiddled(box_256)
    icon_pvr = encode_pvr_rgb565_twiddled(icon_128)
    assert len(box_pvr) == BOX_PVR_BYTES, f"Unexpected BOX PVR size {len(box_pvr)}"
    assert len(icon_pvr) == ICON_PVR_BYTES, f"Unexpected ICON PVR size {len(icon_pvr)}"

    # Cross-check against repo's tools/gdemu_cover.py if available
    tools_dir = REPO_ROOT / "tools"
    if (tools_dir / "gdemu_cover.py").is_file():
        sys.path.insert(0, str(tools_dir))
        import gdemu_cover  # noqa: E402
        assert box_pvr == gdemu_cover.to_pvr(box_256), "BOX PVR mismatch vs tools/gdemu_cover.to_pvr"
        assert icon_pvr == gdemu_cover.to_pvr(icon_128), "ICON PVR mismatch vs tools/gdemu_cover.to_pvr"

    # Round-trip decode verification
    box_pvr_rgb = decode_pvr_rgb565_twiddled(box_pvr)
    icon_pvr_rgb = decode_pvr_rgb565_twiddled(icon_pvr)

    paths: dict[str, Path] = {}
    p_cover_png = out_dir / "halo-pc-dce-cover-1080.png"
    p_cover_jpg = out_dir / "halo-pc-dce-cover-1080.jpg"
    p_box_png = out_dir / "halo-pc-dce-box-256.png"
    p_icon_png = out_dir / "halo-pc-dce-icon-128.png"
    p_box_pvr = out_dir / "halo-pc-dce-box-256.pvr"
    p_icon_pvr = out_dir / "halo-pc-dce-icon-128.pvr"
    p_json = out_dir / "gdemu_entry.json"

    cover_1080.save(p_cover_png, format="PNG", optimize=True)
    cover_1080.save(p_cover_jpg, format="JPEG", quality=95, subsampling=0, optimize=True)
    box_256.save(p_box_png, format="PNG", optimize=True)
    icon_128.save(p_icon_png, format="PNG", optimize=True)
    p_box_pvr.write_bytes(box_pvr)
    p_icon_pvr.write_bytes(icon_pvr)

    pvr_stats = {
        "box": {"side": BOX_SIDE, "bytes": len(box_pvr), "sha256": sha256_bytes(box_pvr)},
        "icon": {"side": ICON_SIDE, "bytes": len(icon_pvr), "sha256": sha256_bytes(icon_pvr)},
    }
    entry = build_gdemu_entry(out_dir, mirror_dir, pvr_stats, badge_title=badge_title)
    p_json.write_text(json.dumps(entry, indent=2) + "\n", encoding="utf-8")

    paths.update({
        "cover_1080_png": p_cover_png,
        "cover_1080_jpg": p_cover_jpg,
        "box_256_png": p_box_png,
        "icon_128_png": p_icon_png,
        "box_256_pvr": p_box_pvr,
        "icon_128_pvr": p_icon_pvr,
        "gdemu_entry_json": p_json,
    })

    if mirror_dir is not None:
        mirror_map = (
            (p_cover_png, mirror_dir / "halo-pc-cover-1080.png"),
            (p_cover_jpg, mirror_dir / "halo-pc-cover-1080.jpg"),
            (p_box_png, mirror_dir / "halo-pc-box-256.png"),
            (p_icon_png, mirror_dir / "halo-pc-icon-128.png"),
            (p_box_pvr, mirror_dir / "halo-pc-box-256.pvr"),
            (p_icon_pvr, mirror_dir / "halo-pc-icon-128.pvr"),
            (p_json, mirror_dir / "halo-pc-gdemu-entry.json"),
        )
        for src_f, dst_f in mirror_map:
            shutil.copyfile(src_f, dst_f)
            paths[f"mirror_{dst_f.name}"] = dst_f

    if preview_path is not None:
        preview_path.parent.mkdir(parents=True, exist_ok=True)
        sheet = render_preview_sheet(cover_1080, box_pvr_rgb, icon_pvr_rgb)
        sheet.save(preview_path, format="PNG", optimize=True)
        paths["preview_png"] = preview_path

    return paths


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Generate optional Halo CE PC Dreamcast Evolved GDEMU artwork.")
    ap.add_argument("--src", type=Path, default=DEFAULT_SRC, help="User-supplied base 1080x1080 cover art image.")
    ap.add_argument("--out-dir", type=Path, default=DEFAULT_OUT_DIR, help="Primary output directory (git-ignored).")
    ap.add_argument("--mirror-dir", type=Path, default=DEFAULT_MIRROR_DIR, help="Optional mirror directory for halo-pc-* files.")
    ap.add_argument("--no-mirror", action="store_true", help="Skip writing halo-pc-* mirrors.")
    ap.add_argument("--badge", "--badge-title", dest="badge_title", default="HALO PC", help="Bottom-left badge top title (default: 'HALO PC').")
    ap.add_argument("--badge-sub", default="PC EXCLUSIVES", help="Bottom-left badge subtitle (default: 'PC EXCLUSIVES').")
    ap.add_argument("--preview", type=Path, default=None, help="Optional path to save a 1440x1080 preview sheet PNG.")
    args = ap.parse_args(argv)

    mirror_dir = None if args.no_mirror else args.mirror_dir
    paths = generate_all(
        args.src,
        args.out_dir,
        mirror_dir=mirror_dir,
        preview_path=args.preview,
        badge_title=args.badge_title,
        badge_sub=args.badge_sub,
    )
    for label, p in paths.items():
        print(f"[ok] {label:32s} -> {p} ({p.stat().st_size:,} B)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
