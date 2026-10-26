#!/usr/bin/env python3
"""SH4DER-CORE Cortana (cortana2) storyboard (docs/plans/SH4DER_CORTANA.md (b)).

  python tools/sh4der_cortana_storyboard.py [--actor import/prefer/characters/cortana/cortana.dcactor] [--map b40]
                                            [--out docs/images/sh4der_cortana_storyboard.png]

Draws Cortana's real Balanced mesh (the Halo 2 package on the Halo 1 rig, the one Cortana of every map) posed by her own Halo 1
idle clip 'stand unarmed idle%1' (90 frames, 3.0 s, the breath of her animation graph), front view, in 8 frames across the
clip, with the cortana2 look: the cortana2 texture (cortana2_texture below, from Halo 2's cortana_alpha + trace_a: dark opaque
trim bands with cyan-white code strokes, translucent violet-blue flesh), alpha blended over a lit grid so the see-through parts
show, each vertex coloured by the chest core glow, whose strength follows her breath (breath_push / core_ref).  The maths here
is the reference the library's host tests pin (third_party/sh4der-core test/sh4der_core_test.c, tests/test_sh4der_core.py);
change both together.  Needs numpy + Pillow, the built map's tags (--map) and the user's Halo 2 map (tools/assets/h2map.py);
writes only --out.
"""
import argparse
import json
import math
import sys
import zipfile
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]

# ---------------------------------------------------------------------------------------------------------------- maths
# The breath: her animation graph's own.  Halo 1 'stand unarmed idle%1' (characters\cortana\cortana, every map) is a 90-frame
# loop in which only the spine moves: spine1 arches 8.5 degrees and back, and marker 'body' (the chest) goes 0.0013 wu forward of
# the pelvis and back.  Chest forward = breath in.  The game reads that from the pose it already skins her with.
BREATH_WINDOW = 90      # frames the tracker remembers: one idle loop (3.0 s)
BREATH_SPAN = 0.0013    # the least chest travel that counts as a full breath (the idle loop's, wu)
GLOW = dict(base=0.90, amp=0.10)          # whole body: 0.90 .. 1.00 (+-5 % around 0.95)
CORE = dict(base=0.60, amp=0.40)          # chest core strength: 0.60 .. 1.00 ("never off")
BODY = 0.62             # vertex colour of the body away from the core (the texture is baked 1 / BODY brighter)
CORE_ADD = 0.40         # white the core adds at its centre (CE he light colour (1, 1, 1))
# Chest point: OpenCE marker 'body' of characters\cortana\halo_enhanced (node 6 bip01 spine1, offset (0.0098, 0.0010, 0)),
# the attachment point of ligh 'characters\cortana\halo_enhanced\he light' (b40 attachments.json): bind model space.
CHEST = (-0.00642, 0.0, 0.13477)
MARKER = (0.00977608934044838, 0.0009842700092121959, 0.0)   # on node 6, node space
CORE_INNER = 0.010      # full core within this distance (wu): the breastbone
CORE_OUTER = 0.055      # no core from here: shoulders, waist, chin (she is 0.18 wu tall)
LEVELS = 64             # weight steps a vertex stores (the per frame colour table)
# CE's glint (lens flare 'he lense flare' of ligh 'he light'): soft flares bitmap 5, radius 0.025 wu, brightness 0.4, tint (rgb of the
# ARGB), fade full within 3 wu and gone past 6.5 wu (OpenCE rasterizer_lights.c:983-990)
GLINT = dict(radius=0.025, brightness=0.4, tint=(0.208, 0.475, 0.361), bitmap=5,
             scale=(4.0, 6.0),   # the flare's corona scale (horizontal, vertical): reflection 0's quad is radius x this
             near=3.0, far=6.5, offset=0.0075)   # fade distances; occlusion offset toward the viewer


def smooth(x):
    x = min(max(x, 0.0), 1.0)
    return x * x * (3.0 - 2.0 * x)


def falloff(d, inner, outer):
    """sh4dow-dc's column falloff: 1 inside inner, smoothstep down to 0 at outer."""
    if d <= inner:
        return 1.0
    return 1.0 - smooth((d - inner) / (outer - inner))


def core_weight(x, y, z):
    """Load time, per vertex: the core weight 0..LEVELS-1 from the bind position (rounded)."""
    d = math.sqrt((x - CHEST[0]) ** 2 + (y - CHEST[1]) ** 2 + (z - CHEST[2]) ** 2)
    return int(falloff(d, CORE_INNER, CORE_OUTER) * (LEVELS - 1) + 0.5)


class Breath:
    """The breath tracker: the chest's forward offset from the pelvis each frame in, the breath 0 (out) .. 1 (in) out.  It
    remembers BREATH_WINDOW frames and scales by their range, at least BREATH_SPAN, around their middle."""

    def __init__(self):
        self.ring = []

    def push(self, raw):
        self.ring.append(raw)
        if len(self.ring) > BREATH_WINDOW:
            self.ring.pop(0)
        lo, hi = min(self.ring), max(self.ring)
        span = max(hi - lo, BREATH_SPAN)
        return min(1.0, max(0.0, (raw - 0.5 * (lo + hi)) / span + 0.5))


def state(breath):
    return dict(pulse=breath, glow=GLOW["base"] + GLOW["amp"] * breath, core=CORE["base"] + CORE["amp"] * breath)


def core_ref(s, w, fade=1.0):
    """Per frame table entry for weight w: (grey level 0..1, alpha 0..1).  Vertex colour = level x (1,1,1); alpha = fade (an
    alpha blended draw fades by its alpha, so the level does not take the fade)."""
    c = w / (LEVELS - 1)
    return min(1.0, s["glow"] * BODY + s["core"] * CORE_ADD * c), fade


def port_today(t):
    """What the port draws today (src/level.c update_glow_time cortana_level), t in seconds: breath + 8.7 rad/s shimmer."""
    return 0.72 * (0.93 + 0.05 * math.sin(2.3 * t) + 0.025 * math.sin(8.7 * t + 0.6))


def ce_flicker(t):
    """OpenCE halo_enhanced cortana_he_body stage 0: constant alpha cosine 1.0 <-> 0.85, period 0.1 s (noise mask scale)."""
    return 0.925 + 0.075 * math.cos(2.0 * math.pi * t / 0.1)


# ---------------------------------------------------------------------------------------------------------------- texture
FLESH_GAIN = 1.0 / BODY * 1.6   # Halo 2 flesh colour is dim (mean 0.23, 0.23, 0.48); lifted so BODY x it reads like the Xbox shot
H2_TINT = (0.41, 0.06, 1.0)     # Halo 2 shad cortana_body colour constant (LIKELY her tint; the cache drops parameter names)
TINT_MIX = 0.5                  # flesh x (white mixed half way to H2_TINT): violet-blue, not lavender
FLESH_ALPHA = 0.55              # translucent flesh: 55 % her, 45 % what is behind
TRIM_ALPHA = 1.0                # trim bands: opaque
STROKE = (0.55, 0.75, 1.0)      # code strokes, the tint h2_cortana.py already uses for trace_a
STROKE_GAIN = 1.35


def cortana2_texture(rgba, trace):
    """Halo 2 cortana_alpha (H x W x 4, 0..1) + trace_a luminance (tiled) -> cortana2 RGBA 0..1, then ARGB4444 with an
    ordered dither (what the PVR gets).  Halo 2 alpha 1 = flesh, alpha 0 = the circuit trim bands."""
    a = rgba[..., 3:4]
    rgb = rgba[..., :3]
    reps = (rgb.shape[0] // trace.shape[0] or 1, rgb.shape[1] // trace.shape[1] or 1)
    t = np.tile(trace, reps)[:rgb.shape[0], :rgb.shape[1], None]
    tint = 1.0 + TINT_MIX * (np.array(H2_TINT) - 1.0)
    flesh = np.clip(rgb * FLESH_GAIN * tint, 0, 1)
    trim = np.clip(rgb + STROKE_GAIN * t * np.array(STROKE), 0, 1)
    out = np.concatenate([a * flesh + (1 - a) * trim, a * FLESH_ALPHA + (1 - a) * TRIM_ALPHA], axis=-1)
    bayer = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16.0 - 0.5
    h, w = out.shape[:2]
    d = np.tile(bayer, (h // 4 + 1, w // 4 + 1))[:h, :w, None]
    return np.clip(np.floor(out * 15 + 0.5 + d), 0, 15) / 15.0


def flesh_mean(rgba):
    a = rgba[..., 3]
    return rgba[a > 0.8][:, :3].mean(0)


# ---------------------------------------------------------------------------------------------------------------- mesh + pose
def load_obj(actor, name):
    text = zipfile.ZipFile(actor).read(name).decode()
    V, T, F = [], [], []
    for line in text.splitlines():
        if line.startswith("v "):
            V.append([float(x) for x in line.split()[1:4]])
        elif line.startswith("vt "):
            T.append([float(x) for x in line.split()[1:3]])
        elif line.startswith("f "):
            F.append([int(c.split("/")[0]) - 1 for c in line.split()[1:4]])
    uv = np.array(T)
    uv[:, 1] = 1.0 - uv[:, 1]   # OBJ v up -> image rows down
    return np.array(V), uv, np.array(F)


def node_matrix(q, p):
    """Halo node transform: its quaternion is the inverse rotation (i j k w), so the matrix is the transpose."""
    import anim_lib as al
    M = np.eye(4)
    M[:3, :3] = al.quat_matrix(np.asarray(q, float)).T
    M[:3, 3] = p
    return M


def idle_pose(mapname):
    """Halo 1 Cortana's model nodes (name, parent, bind world) and her idle clip's per-frame world matrices, model node order."""
    import anim_lib as al
    import convert_anims as ca
    import halotags as ht
    m = ht.load_map(mapname)
    # a10 / d40 carry characters\cortana\cortana, b40 / c40 halo_enhanced: the same rig (node and marker tables byte equal)
    mode = next(t for t in m.tags if t.cls == "mode" and t.path in ("characters\\cortana\\cortana",
                                                                     "characters\\cortana\\halo_enhanced\\halo_enhanced"))
    names = [n["name"] for n in mode.node["nodes"]]
    parents = [n["parent node index"] if n["parent node index"] is not None else -1 for n in mode.node["nodes"]]
    bind = []
    for n, (x, par) in enumerate(zip(mode.node["nodes"], parents)):
        M = node_matrix(x["default rotation"], x["default translation"])
        bind.append(bind[par] @ M if par >= 0 else M)
    antr = next(t for t in m.tags if t.cls == "antr" and t.path == "characters\\cortana\\cortana")
    anodes, anims = al.load_antr(ca.read_pak(ROOT / "assets_build" / mapname)[antr.index][1], decode_compressed=True)
    clip = next(a for a in anims if a.name == "stand unarmed idle%1")
    order = [[a[0] for a in anodes].index(nm) for nm in names]
    frames = []
    for f in range(clip.frames):
        W = []
        for n, par in enumerate(parents):
            M = node_matrix(clip.rot[f, order[n]], clip.pos[f, order[n]])
            W.append(W[par] @ M if par >= 0 else M)
        frames.append(W)
    return names, parents, bind, frames, clip.name


def chest_forward(W, names):
    """The breath signal: marker 'body' (on spine1) in the pelvis frame, its forward component (pelvis y = the body's forward)."""
    pelvis, spine1 = W[names.index("bip01 pelvis")], W[names.index("bip01 spine1")]
    return float((np.linalg.inv(pelvis) @ spine1 @ np.array([*MARKER, 1.0]))[1])


def skin(V, skin_rows, skin_names, names, bind, W):
    """The package's two-bone skin, pelvis held at its bind place (the front view stays put; the upper body moves)."""
    fix = bind[0] @ np.linalg.inv(W[0])
    K = np.array([fix @ W[n] @ np.linalg.inv(bind[n]) for n in range(len(names))])
    idx = [names.index(nm) for nm in skin_names]
    rows = np.asarray(skin_rows)
    n0 = np.array([idx[i] for i in rows[:, 0]]); n1 = np.array([idx[i] for i in rows[:, 1]]); w = rows[:, 2] / 32767.0
    P = np.c_[V, np.ones(len(V))]
    a = np.einsum("vij,vj->vi", K[n0], P)[:, :3]
    b = np.einsum("vij,vj->vi", K[n1], P)[:, :3]
    return a * w[:, None] + b * (1 - w[:, None])


# ---------------------------------------------------------------------------------------------------------------- raster
def raster(V, UV, F, tex, vcol, valpha, img, scale, origin, additive=False, cull=True):
    """Front view (camera on +x looking down -x; screen right = -y, up = +z), triangles back to front.  Alpha blend (or ONE+ONE
    with additive): vcol / valpha per vertex (Gouraud), the texture sampled nearest at the interpolated uv, as the PVR does."""
    img = img.copy()
    H, W = img.shape[:2]
    th, tw = tex.shape[:2]
    sx = origin[0] - V[:, 1] * scale
    sy = origin[1] - V[:, 2] * scale
    depth = V[F].mean(1)[:, 0]
    for k in np.argsort(depth):
        i0, i1, i2 = F[k]
        x0, y0, x1, y1, x2, y2 = sx[i0], sy[i0], sx[i1], sy[i1], sx[i2], sy[i2]
        area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0)
        if abs(area) < 1e-9 or (cull and area > 0):
            continue
        xa, xb = int(max(min(x0, x1, x2), 0)), int(min(max(x0, x1, x2) + 1, W - 1))
        ya, yb = int(max(min(y0, y1, y2), 0)), int(min(max(y0, y1, y2) + 1, H - 1))
        if xa > xb or ya > yb:
            continue
        gx, gy = np.meshgrid(np.arange(xa, xb + 1) + 0.5, np.arange(ya, yb + 1) + 0.5)
        w1 = ((gx - x0) * (y2 - y0) - (x2 - x0) * (gy - y0)) / area
        w2 = ((x1 - x0) * (gy - y0) - (gx - x0) * (y1 - y0)) / area
        w0 = 1 - w1 - w2
        m = (w0 >= 0) & (w1 >= 0) & (w2 >= 0)
        if not m.any():
            continue
        b = np.stack([w0[m], w1[m], w2[m]], -1)
        uv = b @ UV[[i0, i1, i2]]
        t = tex[np.clip((uv[:, 1] * th).astype(int), 0, th - 1), np.clip((uv[:, 0] * tw).astype(int), 0, tw - 1)]
        py, px = gy[m].astype(int), gx[m].astype(int)
        src = np.clip(t[:, :3] * (b @ vcol[[i0, i1, i2]]), 0, 1)
        if additive:
            img[py, px] = np.clip(img[py, px] + src, 0, 1)
        else:
            al = (b @ valpha[[i0, i1, i2]]) * t[:, 3]
            img[py, px] = src * al[:, None] + img[py, px] * (1 - al[:, None])
    return img


def backdrop(w, h):
    """A dim room with a lit grid and a bright bar: what shows through translucent parts and is hidden by opaque ones."""
    y = np.linspace(0, 1, h)[:, None, None]
    img = np.ones((h, w, 3)) * (0.10 + 0.05 * y) * np.array([0.9, 0.95, 1.0])
    img[::24, :, :] = [0.42, 0.34, 0.20]
    img[:, ::24, :] = [0.42, 0.34, 0.20]
    img[int(h * 0.40):int(h * 0.44), :, :] = [0.85, 0.55, 0.25]
    return img


def add_glint(img, flare, cx, cy, half_w_px, half_h_px):
    """CE's glint (OpenCE rasterizer_lights.c:1054-1140): reflection 0 is a quad of radius x the flare's corona scale (world units:
    flag 'not scaled by distance' unset), the soft flare bitmap tinted x brightness, added (ONE+ONE) at the light's marker."""
    from PIL import Image
    w, h = max(2, int(2 * half_w_px)), max(2, int(2 * half_h_px))
    spr = np.asarray(Image.fromarray((flare * 255).astype(np.uint8)).resize((w, h), Image.BILINEAR)).astype(float) / 255
    spr = spr[..., :3] * np.array(GLINT["tint"]) * GLINT["brightness"]
    x0, y0 = int(cx - w / 2), int(cy - h / 2)
    H, W = img.shape[:2]
    xa, ya, xb, yb = max(x0, 0), max(y0, 0), min(x0 + w, W), min(y0 + h, H)
    img = img.copy()
    img[ya:yb, xa:xb] = np.clip(img[ya:yb, xa:xb] + spr[ya - y0:yb - y0, xa - x0:xb - x0], 0, 1)
    return img


# ---------------------------------------------------------------------------------------------------------------- page
def main(argv):
    from PIL import Image, ImageDraw, ImageFont
    sys.path.insert(0, str(ROOT / "tools" / "assets"))
    import convert_bitmaps as cb
    import h2map
    import halotags as ht
    ap = argparse.ArgumentParser()
    ap.add_argument("--actor", default=str(ROOT / "import/prefer/characters/cortana/cortana.dcactor"))
    ap.add_argument("--map", default="b40")
    ap.add_argument("--out", default=str(ROOT / "docs/images/sh4der_cortana_storyboard.png"))
    ap.add_argument("--ss", type=int, default=2, help="supersampling")
    args = ap.parse_args(argv)

    bs = chr(92)
    mp = h2map.H2Map(h2map.MAPS / "01b_spacestation.map")
    h2 = np.asarray(mp.bitmap(bs.join(("objects", "characters", "cortana", "bitmaps", "cortana_alpha")))).astype(float) / 255
    trace = np.asarray(mp.bitmap(bs.join(("objects", "characters", "cortana", "bitmaps", "trace_a"))).convert("L")).astype(float) / 255
    tex2 = cortana2_texture(h2, trace)
    tex_add = np.asarray(Image.open(zipfile.ZipFile(args.actor).open("textures/cortana.png")).convert("RGBA")).astype(float) / 255
    V, UV, F = load_obj(args.actor, "model_balanced.obj")
    sk = json.loads(zipfile.ZipFile(args.actor).read("skin_balanced.json"))
    W8 = np.array([core_weight(*v) for v in V])
    names, parents, bind, frames, clip_name = idle_pose(args.map)
    hm = ht.load_map(args.map)
    flare_tag = next(t for t in hm.tags if t.cls == "bitm" and t.path.endswith("lens flare" + bs + "bitmaps" + bs + "soft flares"))
    flare = np.asarray(cb.decode(hm, flare_tag.node["bitmap data"][GLINT["bitmap"]]).convert("RGBA")).astype(float) / 255

    # the breath over the clip, the tracker warmed by one loop first (as after 3 s of standing)
    NF = len(frames)
    raw = [chest_forward(W, names) for W in frames]
    tracker = Breath()
    for r in raw:
        tracker.push(r)
    breath = [tracker.push(r) for r in raw]

    def font(sz, bold=False):
        for name in (("arialbd.ttf" if bold else "arial.ttf"), "DejaVuSans.ttf"):
            try:
                return ImageFont.truetype(name, sz)
            except OSError:
                pass
        return ImageFont.load_default()
    f_s, f_m, f_b = font(12), font(14, True), font(19, True)

    SS = args.ss
    PW, PH = 340, 470
    SCALE, ORIGIN = 2350.0, (PW / 2, PH - 26)
    COLS = 4
    TOP, REF, CURVES = 64, PH + 26, 330
    W, H = COLS * PW + 20, TOP + REF + 2 * PH + CURVES + 30
    page = Image.new("RGB", (W, H), (16, 18, 24))
    dr = ImageDraw.Draw(page, "RGBA")
    dr.text((14, 10), "SH4DER-CORE cortana2: steady fill, chest light that follows her own breathing (Halo 1 idle clip, %d frames, %.1f s)"
            % (NF, NF / 30.0), font=f_b, fill=(235, 235, 235))
    dr.text((14, 36), "Real Balanced mesh (Halo 2 Cortana on the Halo 1 rig, 1738 tris / 1719 verts), posed by '%s', front view, over a lit grid. "
            "NO FLICKER, NO VERTEX DISTORTION: alpha constant, glow only follows the breath." % clip_name, font=f_s, fill=(175, 175, 175))

    bg = backdrop(PW * SS, PH * SS)
    org = (ORIGIN[0] * SS, ORIGIN[1] * SS)
    white = np.ones((len(V), 3))
    ones = np.ones(len(V))

    def panel(img):
        return Image.fromarray((np.clip(img, 0, 1) * 255 + 0.5).astype(np.uint8)).resize((PW, PH), Image.LANCZOS)

    def chest_xy(Vp):
        c = Vp[np.argmax(W8)] if W8.max() > 0 else np.array(CHEST)
        return ORIGIN[0] - c[1] * SCALE, ORIGIN[1] - c[2] * SCALE

    def frame_mesh(f):
        return skin(V, sk["vertices"], sk["nodes"], names, bind, frames[f])

    # ---- reference row: today, fill classes, glint off / on, colours
    ry = TOP
    V0 = frame_mesh(0)
    p0 = panel(raster(V0, UV, F, tex_add, white * port_today(0.0), ones, bg, SCALE * SS, org, additive=True))
    d0 = ImageDraw.Draw(p0, "RGBA")
    d0.rectangle([0, 0, PW - 1, PH - 1], outline=(60, 64, 76))
    d0.text((6, 4), "TODAY (port): additive ONE+ONE", font=f_m, fill=(255, 200, 120))
    d0.text((6, 22), "dark trim = holes, grid shows through", font=f_s, fill=(220, 220, 220))
    d0.text((6, 38), "everywhere; level 0.72 x (0.93 +-0.05", font=f_s, fill=(220, 220, 220))
    d0.text((6, 54), "+-0.025 at 8.7 rad/s): a shimmer", font=f_s, fill=(220, 220, 220))
    page.paste(p0, (10, ry))

    classes = tex2.copy()
    trim_mask = h2[..., 3] < 0.5
    classes[..., :3] = np.where(trim_mask[..., None], [0.95, 0.35, 0.15], [0.25, 0.55, 1.0])
    classes[..., 3] = 1.0
    p1 = panel(raster(V0, UV, F, classes, white, ones, bg, SCALE * SS, org))
    d1 = ImageDraw.Draw(p1, "RGBA")
    d1.rectangle([0, 0, PW - 1, PH - 1], outline=(60, 64, 76))
    d1.text((6, 4), "cortana2 FILL CLASSES (steady)", font=f_m, fill=(240, 240, 240))
    d1.text((6, 22), "ORANGE  trim (H2 alpha < 0.5): alpha %.2f opaque" % TRIM_ALPHA, font=f_s, fill=(255, 140, 90))
    d1.text((6, 38), "BLUE    flesh: alpha %.2f translucent" % FLESH_ALPHA, font=f_s, fill=(120, 170, 255))
    d1.text((6, 54), "blend between them follows H2 alpha", font=f_s, fill=(200, 200, 200))
    cx, cy = ORIGIN[0] - CHEST[1] * SCALE, ORIGIN[1] - CHEST[2] * SCALE
    for r in (CORE_INNER, CORE_OUTER):
        rr = r * SCALE
        d1.ellipse([cx - rr, cy - rr, cx + rr, cy + rr], outline=(255, 255, 255, 200), width=1)
    d1.line([cx - 6, cy, cx + 6, cy], fill=(255, 255, 255), width=2)
    d1.line([cx, cy - 6, cx, cy + 6], fill=(255, 255, 255), width=2)
    d1.text((6, PH - 74), "+ CHEST CORE: OpenCE marker 'body'", font=f_m, fill=(255, 255, 255))
    d1.text((6, PH - 56), "(node 6 bip01 spine1; CE he light's spot)", font=f_s, fill=(230, 230, 230))
    d1.text((6, PH - 40), "circles: inner %.3f / outer %.3f wu" % (CORE_INNER, CORE_OUTER), font=f_s, fill=(230, 230, 230))
    d1.text((6, PH - 24), "she is 0.18 wu tall", font=f_s, fill=(230, 230, 230))
    page.paste(p1, (10 + PW, ry))

    # glint: breath-in peak, whole body (the glint is bigger than she is), without and with CE's glint
    fpk = int(np.argmax(breath))
    Vp = frame_mesh(fpk)
    s = state(breath[fpk])
    lut = np.array([core_ref(s, w)[0] for w in range(LEVELS)])
    half = PH // 2
    SM = SCALE * 0.48
    og = (PW * SS / 2, half * SS - 10 * SS)
    small = raster(Vp, UV, F, tex2, np.repeat(lut[W8][:, None], 3, 1), ones, backdrop(PW * SS, half * SS), SM * SS, og)
    c = Vp[np.argmax(W8)]
    gx, gy = og[0] - c[1] * SM * SS, og[1] - c[2] * SM * SS
    hw, hh = (GLINT["radius"] * GLINT["scale"][0] * SM * SS, GLINT["radius"] * GLINT["scale"][1] * SM * SS)
    lit = add_glint(small, flare, gx, gy, hw, hh)
    p2 = Image.new("RGB", (PW, PH), (22, 24, 32))
    for k, im in enumerate((small, lit)):
        p2.paste(Image.fromarray((np.clip(im, 0, 1) * 255 + 0.5).astype(np.uint8)).resize((PW, half), Image.LANCZOS), (0, k * half))
    d2 = ImageDraw.Draw(p2, "RGBA")
    d2.rectangle([0, 0, PW - 1, PH - 1], outline=(60, 64, 76))
    d2.line([0, half, PW, half], fill=(90, 94, 110), width=2)
    d2.text((6, 4), "GLINT? breath in (frame %d)" % (fpk + 1), font=f_m, fill=(240, 240, 240))
    d2.text((6, 22), "TOP: no glint (core glow only)", font=f_s, fill=(220, 220, 220))
    d2.text((6, half + 4), "BOTTOM: + CE's glint (he lense flare)", font=f_m, fill=(140, 255, 210))
    d2.text((6, half + 22), "soft flares #5, %.2f x %.2f wu quad, x%.1f" % (2 * GLINT["radius"] * GLINT["scale"][0],
            2 * GLINT["radius"] * GLINT["scale"][1], GLINT["brightness"]), font=f_s, fill=(200, 230, 220))
    d2.text((6, half + 38), "full within 3 wu, gone past 6.5 wu", font=f_s, fill=(200, 230, 220))
    d2.text((6, PH - 20), "additive, 4 verts, 2 KB (32 px 4444)", font=f_s, fill=(200, 230, 220))
    page.paste(p2, (10 + 2 * PW, ry))

    # colour swatches
    p3 = Image.new("RGB", (PW - 8, PH), (22, 24, 32))
    d3 = ImageDraw.Draw(p3, "RGBA")
    d3.rectangle([0, 0, PW - 9, PH - 1], outline=(60, 64, 76))
    d3.text((6, 4), "COLOUR", font=f_m, fill=(240, 240, 240))
    fm = flesh_mean(h2)
    flesh2 = np.clip(fm * FLESH_GAIN * (1.0 + TINT_MIX * (np.array(H2_TINT) - 1.0)), 0, 1)
    sw = (("H2 cortana_alpha flesh mean", fm),
          ("H2 shad colour constant (likely tint)", np.array(H2_TINT)),
          ("cortana2 flesh, breath out", flesh2 * BODY * GLOW["base"]),
          ("cortana2 flesh at the core, breath in", flesh2),
          ("cortana2 trim band (mean)", tex2[trim_mask][:, :3].mean(0)),
          ("code stroke (trace_a x %.2f)" % STROKE_GAIN, np.clip(np.array(STROKE) * STROKE_GAIN, 0, 1)),
          ("CE he light (white; lights nothing)", np.array([1.0, 1.0, 1.0])),
          ("CE glint tint", np.array(GLINT["tint"])))
    for i, (lab, col) in enumerate(sw):
        y = 30 + i * 46
        cc = tuple(int(v * 255 + 0.5) for v in np.clip(col, 0, 1))
        d3.rectangle([8, y, 56, y + 36], fill=cc, outline=(120, 120, 130))
        d3.text((64, y + 2), lab, font=f_s, fill=(225, 225, 225))
        d3.text((64, y + 18), "%.2f %.2f %.2f" % tuple(np.clip(col, 0, 1)), font=f_s, fill=(150, 150, 160))
    d3.text((8, PH - 66), "Xbox target: violet-blue translucent", font=f_s, fill=(200, 200, 255))
    d3.text((8, PH - 50), "flesh, bright cyan-white strokes, dark", font=f_s, fill=(200, 200, 255))
    d3.text((8, PH - 34), "opaque trim bands.", font=f_s, fill=(200, 200, 255))
    d3.text((8, PH - 18), "Texture: ARGB4444 + ordered dither.", font=f_s, fill=(200, 200, 255))
    page.paste(p3, (10 + 3 * PW, ry))

    # ---- 8 frames across the idle clip
    fy = TOP + REF
    picks = [round(k * NF / 8) for k in range(8)]
    for k, f in enumerate(picks):
        s = state(breath[f])
        lut = np.array([core_ref(s, w)[0] for w in range(LEVELS)])
        Vf = frame_mesh(f)
        p = panel(raster(Vf, UV, F, tex2, np.repeat(lut[W8][:, None], 3, 1), ones, bg, SCALE * SS, org))
        d = ImageDraw.Draw(p, "RGBA")
        d.rectangle([0, 0, PW - 1, PH - 1], outline=(60, 64, 76))
        d.text((6, 4), "FRAME %d  clip frame %d (%.2f s)" % (k + 1, f, f / 30.0), font=f_m, fill=(240, 240, 240))
        d.text((6, 22), "BREATH %.2f %s  ALPHA const" % (breath[f], "in" if breath[f] > 0.66 else "out" if breath[f] < 0.33 else "--"),
               font=f_s, fill=(170, 210, 255))
        d.text((6, 38), "chest %.3f  body %.3f" % (core_ref(s, LEVELS - 1)[0], core_ref(s, 0)[0]), font=f_s, fill=(170, 210, 255))
        if k == 0:
            d.text((8, PH - 40), "trim: opaque, hides the grid", font=f_s, fill=(255, 170, 130))
            d.text((8, PH - 24), "flesh: 55 % her, grid shows", font=f_s, fill=(150, 190, 255))
        page.paste(p, (10 + (k % COLS) * PW, fy + (k // COLS) * PH))

    # ---- curves
    gy = fy + 2 * PH + 34
    gx0, gx1, gh = 70, W - 30, 220
    dr.rectangle([gx0, gy, gx1, gy + gh], outline=(70, 74, 86))
    dr.text((14, gy - 22), "curves over the idle clip (x = frame 0..%d, %.1f s, it loops); y 0 .. 1.05" % (NF, NF / 30.0),
            font=f_m, fill=(235, 235, 235))

    def gxp(t):
        return gx0 + (gx1 - gx0) * t / NF

    def gyp(v):
        return gy + gh - v / 1.05 * gh
    lo, hi = min(raw), max(raw)
    series = (("chest forward of pelvis (marker 'body'), %.4f wu travel" % (hi - lo), [(r - lo) / (hi - lo) for r in raw], (255, 200, 90)),
              ("BREATH 0 out .. 1 in (tracker, window %d frames)" % BREATH_WINDOW, breath, (255, 120, 220)),
              ("chest vertex level %.2f..%.2f" % (core_ref(state(0), 63)[0], core_ref(state(1), 63)[0]),
               [core_ref(state(b), LEVELS - 1)[0] for b in breath], (255, 255, 255)),
              ("body vertex level %.3f..%.3f" % (core_ref(state(0), 0)[0], core_ref(state(1), 0)[0]),
               [core_ref(state(b), 0)[0] for b in breath], (120, 170, 255)),
              ("fill alpha: constant 1.00 x texture (no flicker)", [1.0] * NF, (120, 255, 140)),
              ("port today cortana_level (dropped)", [port_today(t / 30.0) for t in range(NF)], (255, 170, 80)))
    for k, (label, vals, colr) in enumerate(series):
        prev = None
        for t, v in enumerate(vals):
            p = (gxp(t), gyp(v))
            if prev:
                dr.line([prev, p], fill=colr + (255 if k < 5 else 150,), width=2 if k < 5 else 1)
            prev = p
        dr.text((gx0 + 10 + (k % 3) * 430, gy + gh + 8 + (k // 3) * 17), label, font=f_s, fill=colr)
    for k, f in enumerate(picks):
        x = gxp(f)
        dr.line([x, gy, x, gy + gh], fill=(255, 255, 255, 45))
        dr.text((x + 3, gy + 3), str(k + 1), font=f_s, fill=(200, 200, 200))
    for v in (0.0, 0.5, 1.0):
        dr.text((gx0 - 34, gyp(v) - 7), "%.1f" % v, font=f_s, fill=(150, 150, 160))
    Path(args.out).parent.mkdir(parents=True, exist_ok=True)
    page.save(args.out)
    print("wrote", args.out, page.size, "breath-in peak at clip frame", fpk)


if __name__ == "__main__":
    main(sys.argv[1:])
