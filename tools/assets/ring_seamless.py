"""Optional build-time seamless Halo ring textures (RING_SEAMLESS=1).

Game pixels are read from the user's own Xbox Halo CE ui.map at build time and never committed.
When RING_SEAMLESS=1 is enabled, this module applies a source-hashed RGB565 binary delta patch
(`tools/assets/data/ring_seamless.dcp`, DCP1 format) directly onto the user's retail Xbox
`halo outer ring` (1024x512) and `halo inner ring` (1024x64) bitmaps to produce the exact
grid-free, flat-shaded, color-neutralized seamless ring textures.

Without the user's own retail Xbox Halo CE `ui.map`, the DCP1 patch cannot reconstruct any
image (the source bitmap's RGB565 SHA-256 is verified before applying the modular delta).
If a non-retail/modded `ui.map` is supplied whose bitmap hash differs from retail Xbox,
this module falls back cleanly to a pure procedural seamless/banding/green-neutralization
filter. Optional local git-ignored overrides in `assets_editable/` are also supported:
  - assets_editable/ring_seamless_outer.png (1024x512 outer hull)
  - assets_editable/ring_seamless_inner.png (1024x64 inner land)
"""
from __future__ import annotations

import hashlib
import lzma
import struct
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
PATCH_PATH = Path(__file__).resolve().parent / "data" / "ring_seamless.dcp"
OVERRIDE_OUTER = ROOT / "assets_editable" / "ring_seamless_outer.png"
OVERRIDE_INNER = ROOT / "assets_editable" / "ring_seamless_inner.png"
LUMA = np.array((0.299, 0.587, 0.114), np.float32)

DCP_MAGIC = b"DCP1"
DCP_VERSION = 1


def patch_files() -> list[Path]:
    """Return existing delta patch / local override files (for scene-manifest fingerprinting)."""
    files: list[Path] = []
    if PATCH_PATH.is_file():
        files.append(PATCH_PATH)
    for p in (OVERRIDE_OUTER, OVERRIDE_INNER):
        if p.is_file():
            files.append(p)
    return files


def _to_rgb565_planes(image: Image.Image) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    c = np.asarray(image.convert("RGB"), np.float32) / 255.0
    r5 = np.rint(c[..., 0] * 31.0).astype(np.uint8)
    g6 = np.rint(c[..., 1] * 63.0).astype(np.uint8)
    b5 = np.rint(c[..., 2] * 31.0).astype(np.uint8)
    return r5, g6, b5


def _planes_sha256(r5: np.ndarray, g6: np.ndarray, b5: np.ndarray) -> bytes:
    h = hashlib.sha256()
    h.update(r5.tobytes())
    h.update(g6.tobytes())
    h.update(b5.tobytes())
    return h.digest()


def _planes_to_rgba(r5: np.ndarray, g6: np.ndarray, b5: np.ndarray) -> Image.Image:
    # Lossless inverse of extract-menu-graphics.py's rgb565() rounding for all 5/6/5 levels.
    r8 = np.rint(r5.astype(np.float32) * (255.0 / 31.0)).astype(np.uint8)
    g8 = np.rint(g6.astype(np.float32) * (255.0 / 63.0)).astype(np.uint8)
    b8 = np.rint(b5.astype(np.float32) * (255.0 / 31.0)).astype(np.uint8)
    a8 = np.full_like(r8, 255)
    return Image.fromarray(np.dstack((r8, g8, b8, a8)), "RGBA")


def build_patch(
    xbox_outer: Image.Image,
    target_outer: Image.Image,
    xbox_inner: Image.Image,
    target_inner: Image.Image,
    out_path: Path = PATCH_PATH,
) -> Path:
    """Create a DCP1 source-hashed RGB565 modular delta patch from Xbox + target images."""
    entries = []
    specs = (
        ("outer", (1024, 512), xbox_outer, target_outer),
        ("inner", (1024, 64), xbox_inner, target_inner),
    )
    for kind, size, src_im, tgt_im in specs:
        s_im = src_im.resize(size, Image.Resampling.LANCZOS) if src_im.size != size else src_im
        t_im = tgt_im.resize(size, Image.Resampling.LANCZOS) if tgt_im.size != size else tgt_im
        sr, sg, sb = _to_rgb565_planes(s_im)
        tr, tg, tb = _to_rgb565_planes(t_im)
        src_hash = _planes_sha256(sr, sg, sb)
        dst_hash = _planes_sha256(tr, tg, tb)
        dr = ((tr.astype(np.int16) - sr.astype(np.int16)) & 31).astype(np.uint16)
        dg = ((tg.astype(np.int16) - sg.astype(np.int16)) & 63).astype(np.uint16)
        db = ((tb.astype(np.int16) - sb.astype(np.int16)) & 31).astype(np.uint16)
        d16 = ((dr << 11) | (dg << 5) | db).astype("<u2")
        payload = lzma.compress(d16.tobytes(), preset=6)
        entries.append((kind.encode("ascii"), size[0], size[1], src_hash, dst_hash, payload))

    buf = bytearray(DCP_MAGIC)
    buf.extend(struct.pack("<HH", DCP_VERSION, len(entries)))
    for kind_b, w, h, src_hash, dst_hash, payload in entries:
        buf.extend(struct.pack("<B", len(kind_b)))
        buf.extend(kind_b)
        buf.extend(struct.pack("<HH", w, h))
        buf.extend(src_hash)
        buf.extend(dst_hash)
        buf.extend(struct.pack("<I", len(payload)))
        buf.extend(payload)

    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_bytes(bytes(buf))
    return out_path


def load_patch(path: Path = PATCH_PATH) -> dict[str, dict]:
    """Parse a DCP1 binary delta patch into {kind: entry_dict}."""
    raw = path.read_bytes()
    if len(raw) < 8 or raw[:4] != DCP_MAGIC:
        raise ValueError(f"Invalid DCP1 patch header in {path}")
    version, count = struct.unpack_from("<HH", raw, 4)
    if version != DCP_VERSION:
        raise ValueError(f"Unsupported DCP1 version {version} in {path}")
    pos = 8
    entries: dict[str, dict] = {}
    for _ in range(count):
        if pos >= len(raw):
            raise ValueError(f"Truncated DCP1 patch in {path}")
        klen = raw[pos]
        pos += 1
        kind = raw[pos : pos + klen].decode("ascii")
        pos += klen
        w, h = struct.unpack_from("<HH", raw, pos)
        pos += 4
        src_sha256 = raw[pos : pos + 32]
        pos += 32
        dst_sha256 = raw[pos : pos + 32]
        pos += 32
        plen = struct.unpack_from("<I", raw, pos)[0]
        pos += 4
        payload = raw[pos : pos + plen]
        pos += plen
        if len(payload) != plen:
            raise ValueError(f"Truncated DCP1 payload for {kind} in {path}")
        entries[kind] = {
            "width": w,
            "height": h,
            "src_sha256": src_sha256,
            "dst_sha256": dst_sha256,
            "payload": payload,
        }
    return entries


def apply_patch(image: Image.Image, kind: str, path: Path = PATCH_PATH) -> Image.Image | None:
    """Apply the DCP1 RGB565 delta for `kind` if `image` matches its retail Xbox `src_sha256`."""
    if not path.is_file():
        return None
    entries = load_patch(path)
    entry = entries.get(kind)
    if entry is None:
        return None
    size = (entry["width"], entry["height"])
    src_im = image.resize(size, Image.Resampling.LANCZOS) if image.size != size else image
    sr, sg, sb = _to_rgb565_planes(src_im)
    if _planes_sha256(sr, sg, sb) != entry["src_sha256"]:
        return None
    d16 = np.frombuffer(lzma.decompress(entry["payload"]), dtype="<u2").reshape(size[1], size[0])
    dr = ((d16 >> 11) & 31).astype(np.uint8)
    dg = ((d16 >> 5) & 63).astype(np.uint8)
    db = (d16 & 31).astype(np.uint8)
    rr = ((sr.astype(np.int16) + dr.astype(np.int16)) & 31).astype(np.uint8)
    rg = ((sg.astype(np.int16) + dg.astype(np.int16)) & 63).astype(np.uint8)
    rb = ((sb.astype(np.int16) + db.astype(np.int16)) & 31).astype(np.uint8)
    if _planes_sha256(rr, rg, rb) != entry["dst_sha256"]:
        raise ValueError(f"DCP1 reconstructed SHA-256 mismatch for {kind}")
    return _planes_to_rgba(rr, rg, rb)


def _blur_1d_periodic(vec: np.ndarray, passes: int, radius: int) -> np.ndarray:
    a = vec.astype(np.float32, copy=True)
    for _ in range(passes):
        s = a.copy()
        for k in range(1, radius + 1):
            s = s + np.roll(a, k) + np.roll(a, -k)
        a = s / float(2 * radius + 1)
    return a


def _wrap_feather(rgb: np.ndarray, margin: int, axis: int) -> np.ndarray:
    """Remove periodic seam discontinuities along `axis` with cosine boundary feathering."""
    out = rgb.copy()
    n = out.shape[axis]
    m = min(margin, n // 4)
    if m < 2:
        return out

    idx = np.arange(m, dtype=np.float32)
    w_broad = 0.5 * (1.0 + np.cos(np.pi * idx / float(m)))
    m_local = min(8, m)
    w_local = 0.5 * (1.0 + np.cos(np.pi * np.arange(m_local, dtype=np.float32) / float(m_local)))
    strip = min(4, m)

    if axis == 1:
        left_mean = out[:, :strip, :].mean(axis=1, keepdims=True)
        right_mean = out[:, -strip:, :].mean(axis=1, keepdims=True)
        diff = right_mean - left_mean
        wb = w_broad[None, :, None]
        out[:, :m, :] += 0.5 * diff * wb
        out[:, -m:, :] -= 0.5 * diff * wb[:, ::-1, :]

        d_edge = out[:, -1:, :] - out[:, :1, :]
        wl = w_local[None, :, None]
        out[:, :m_local, :] += 0.5 * d_edge * wl
        out[:, -m_local:, :] -= 0.5 * d_edge * wl[:, ::-1, :]
    else:
        top_mean = out[:strip, :, :].mean(axis=0, keepdims=True)
        bot_mean = out[-strip:, :, :].mean(axis=0, keepdims=True)
        diff = bot_mean - top_mean
        wb = w_broad[:, None, None]
        out[:m, :, :] += 0.5 * diff * wb
        out[-m:, :, :] -= 0.5 * diff * wb[::-1, :, :]

        d_edge = out[-1:, :, :] - out[:1, :, :]
        wl = w_local[:, None, None]
        out[:m_local, :, :] += 0.5 * d_edge * wl
        out[-m_local:, :, :] -= 0.5 * d_edge * wl[::-1, :, :]

    return np.clip(out, 0.0, 1.0)


def _flatten_banding(rgb: np.ndarray) -> np.ndarray:
    """Attenuate low-frequency row/column brightness stripes and tubular center banding."""
    luma = np.maximum(rgb @ LUMA, 1e-4)
    mean_luma = float(luma.mean())
    if mean_luma < 1e-4:
        return rgb

    row_prof = _blur_1d_periodic(luma.mean(axis=1), passes=2, radius=10)
    col_prof = _blur_1d_periodic(luma.mean(axis=0), passes=2, radius=12)

    gain_y = np.clip((mean_luma / np.maximum(row_prof, 1e-4)) ** 0.55, 0.78, 1.28)
    gain_x = np.clip((mean_luma / np.maximum(col_prof, 1e-4)) ** 0.40, 0.84, 1.20)
    return np.clip(rgb * gain_y[:, None, None] * gain_x[None, :, None], 0.0, 1.0)


def _neutralize_green_cast(rgb: np.ndarray) -> np.ndarray:
    """Neutralize olive-green tint along outer hull strips while preserving luminance."""
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    rb_max = np.maximum(r, b)
    g_excess = np.maximum(0.0, g - rb_max)
    pull = 0.85 * g_excess
    rb_lift = pull * (0.587 / (0.299 + 0.114)) * 0.35
    return np.stack(
        (
            np.clip(r + rb_lift, 0.0, 1.0),
            np.clip(g - pull, 0.0, 1.0),
            np.clip(b + rb_lift, 0.0, 1.0),
        ),
        axis=-1,
    )


def _match_luminance(rgb: np.ndarray, ref_rgb: np.ndarray) -> np.ndarray:
    ref_mean = float((ref_rgb @ LUMA).mean())
    cur_mean = float((rgb @ LUMA).mean())
    if cur_mean < 1e-5 or ref_mean < 1e-5:
        return rgb
    scale = float(np.clip(ref_mean / cur_mean, 0.85, 1.18))
    return np.clip(rgb * scale, 0.0, 1.0)


def hull(rgb: np.ndarray) -> np.ndarray:
    """Procedural fallback filter for a 1024x512 outer Halo ring hull texture."""
    out = _flatten_banding(rgb)
    out = _neutralize_green_cast(out)
    out = _wrap_feather(out, margin=24, axis=1)
    out = _wrap_feather(out, margin=16, axis=0)
    return _match_luminance(out, rgb)


def land(rgb: np.ndarray) -> np.ndarray:
    """Procedural fallback filter for a 1024x64 inner Halo ring landscape texture."""
    out = _wrap_feather(rgb, margin=24, axis=1)
    return _match_luminance(out, rgb)


def apply(image: Image.Image, inner: bool = False) -> Image.Image:
    """Return a seamless RGBA ring hull or land texture derived at build time.

    Priority:
      1. Optional git-ignored local override PNG under `assets_editable/` if present.
      2. Source-hashed DCP1 RGB565 delta patch (`tools/assets/data/ring_seamless.dcp`)
         applied onto the user's retail Xbox Halo CE `ui.map` ring bitmap.
      3. Procedural fallback filter for non-retail/custom `ui.map` ring bitmaps.
      Unrelated texture dimensions are returned unchanged.
    """
    is_inner = inner or (image.width == 16 * image.height and image.width >= 1024) or image.height <= 128
    override = OVERRIDE_INNER if is_inner else OVERRIDE_OUTER
    if override.is_file():
        target = (1024, 64) if is_inner else (1024, 512)
        custom = Image.open(override).convert("RGBA")
        if custom.size != target:
            custom = custom.resize(target, Image.Resampling.LANCZOS)
        return custom

    is_outer_ring = (not is_inner) and (image.size == (1024, 512))
    is_inner_ring = is_inner and (
        image.size == (1024, 64) or (image.width == 16 * image.height and image.width >= 1024)
    )
    if not (is_outer_ring or is_inner_ring):
        return image

    patched = apply_patch(image, "inner" if is_inner_ring else "outer")
    if patched is not None:
        return patched

    if is_inner_ring and image.size != (1024, 64):
        image = image.resize((1024, 64), Image.Resampling.LANCZOS)
    fn = land if is_inner_ring else hull
    rgba = np.asarray(image.convert("RGBA"), np.float32) / 255.0
    filtered = fn(rgba[..., :3])
    rgb_u8 = np.floor(filtered * 255.0 + 0.5).astype(np.uint8)
    alpha_u8 = np.floor(rgba[..., 3] * 255.0 + 0.5).astype(np.uint8)
    return Image.fromarray(np.dstack((rgb_u8, alpha_u8)), "RGBA")
