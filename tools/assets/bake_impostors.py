#!/usr/bin/env python3
"""Bake object models into impostor atlases: camera-facing cards drawn in place of a far (or budget-starved) mesh.

  python tools/assets/bake_impostors.py [--map a10] [--only-model TAG[,TAG]] [--preview] [--assets DIR] [--json-progress]

Dreamcast adaptation, not Halo behaviour: OpenCE draws every visible object as a mesh (render_objects.c
object_get_level_of_detail_pixels, models.c render_model). See docs/IMPOSTORS.md for the evidence and the runtime rules.

Method after oot-sat (saturn-homebrew/oot-sat/game/tools/build_npc_sprites.py): the converted model itself (models.pak, the
geometry the Dreamcast draws: near LOD, first permutation of every region) rendered offline, orthographic and z-buffered,
from a fixed set of directions; the runtime picks the view nearest to the camera. Sized for the PowerVR instead of VDP1:
58 views (side ring of 16, rings of 12 at +-35 degrees and 8 at +-65, straight above and below) on an 8 x 8 grid, 64 px
cells (32 px for small objects), ARGB1555, VQ, mipmapped. No mirrored views: Halo models are not symmetric.

Pose: a model with an animation graph in anims.pak is posed as level.c poses a placement (frame 0 of anim_find_idle's
animation, anim.c anim_world + rig_skin, same quaternion convention); everything else in its rest pose. Shading is baked
as level.c lights a mesh (0.45 ambient + 0.55 sun) with the sun's horizontal part averaged over yaw: the runtime card
cannot re-light per placement. Additive and glass shaders are left out (a card is one blended layer); alpha-tested and
blended ones are cut at alpha 0.5.

Output: assets_build/<map>/impostors.pak, impostors.json (rows carry `model_crc`, crc32 of the models.pak blob they were baked
from, so a later models.pak change shows up as a stale card; the DCIP pak format itself is unchanged)
  pak  : 'DCIP' | count u32 | count x {model tag u32, offset u32, size u32} | blobs, 32 B aligned
  blob : header 48 B: 'DCIM', version u16 (1), cels u16, side u16, grid u16, fmt u8 (0 ARGB1555), flags u8 (as bitmaps.pak:
         1 twiddled, 2 VQ, 4 mipmapped), mips u8, pad u8, half f32 (card half size, world units at scale 1), radius f32
         (model radius about its origin, as level.c), cutoff0 f32 (OpenCE detail_cutoff_pixels[0]: below this projected
         diameter the object is not drawn), centre 3f (card centre, model space), texture offset u32 (from blob start,
         32 B aligned), texture size u32
         cels x 36 B: toward-camera direction 3f, image right 3f, image up 3f (model space, unit); cel i is grid cell
         (i % grid, i / grid), v down
         texture: PVR texture side x side as bitmaps.pak (twiddled VQ, codebook then mips smallest first)
"""
import json
import math
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_bitmaps as cbm  # noqa: E402  (decode, change colour tint, PVR VQ encoder)

RINGS = ((90, 1), (65, 8), (35, 12), (0, 16), (-35, 12), (-65, 8), (-90, 1))   # (elevation degrees, views)
GRID = 8
GUTTER = 2           # transparent texels around each cell: bilinear and mip filtering stay inside it
SS = 4               # supersampling per texel
SMALL_RADIUS = 0.25  # world units (card reach): weapons, ammo, grenades get a 256 atlas (32 px cells)
SUN = (-0.30, -0.40, 0.86)   # level.c build_ctx
YAW_SAMPLES = 8
HEADER = struct.Struct("<4sHHHHBBBBfff3fII")
CEL = struct.Struct("<9f")
PART_CINEMATIC_ONLY = 0x8000   # convert_models.py: part drawn in cutscenes only
GRAPH_KEY = 0x80000000
IDLE_NAMES = ("stand pistol idle", "stand rifle idle", "alert pistol idle", "alert rifle idle", "stand unarmed idle",
              "alert unarmed idle", "first-person idle")   # anim.c anim_find_idle, each tried by find_name_or_permutation
ANIM_NAME_CAP = 32   # anim.c entry_t.name


def find_name_or_permutation(names, target):
    """src/anim.c find_name_or_permutation over a list of names: the exact name (first 31 characters), else a '<name>%N'
    permutation, preferring '%0' (the first other one if there is no '%0'). -> index or -1."""
    for i, n in enumerate(names):
        if n[:31] == target[:31]:
            return i
    if len(target) + 2 >= ANIM_NAME_CAP:
        return -1
    first = -1
    for i, n in enumerate(names):
        if not n.startswith(target) or len(n) <= len(target) or n[len(target)] != "%":
            continue
        digit = len(target) + 1
        if digit >= len(n) or not "0" <= n[digit] <= "9":
            continue
        while digit < ANIM_NAME_CAP and digit < len(n) and "0" <= n[digit] <= "9":
            digit += 1
        if digit == ANIM_NAME_CAP or digit < len(n):
            continue
        if first < 0:
            first = i
        if digit == len(target) + 2 and n[len(target) + 1] == "0":
            return i
    return first


def find_idle(entries):
    """src/anim.c anim_find_idle over [(name, frames), ...] -> the clip index level.c poses a placement with, or None."""
    names = [e[0] for e in entries]
    for target in IDLE_NAMES:
        i = find_name_or_permutation(names, target)
        if i >= 0:
            return i
    return next((i for i, (name, frames) in enumerate(entries) if "idle" in name and frames > 1), None)
# Never cards: space-scale geometry and skies (level.c model_t.distant: no distance cut), first-person rigs, effects that are additive
# throughout, markers, and Cortana: the user ruled 2026-10-20 that she is always her mesh (the Halo 2 swap's OBJECT DETAIL tiers,
# h2_cortana.py; her far LOD is the Performance mesh). cortana_card.py stays for a later change of mind.
EXCLUDE = ("sky\\", "\\fp\\", "scenery\\halo\\halo", "scenery\\planets\\", "effects\\",
           "single_marker", "point light", "emitters\\", "blast bolt", "\\custom\\", "characters\\cortana\\")


def views():
    out = []
    for elev, count in RINGS:
        e = math.radians(elev)
        for k in range(count):
            a = 2 * math.pi * k / count
            d = np.array([math.cos(e) * math.cos(a), math.cos(e) * math.sin(a), math.sin(e)])
            f = -d
            ref = np.array([0.0, 0.0, 1.0]) if abs(d[2]) < 0.999 else np.array([1.0, 0.0, 0.0])
            right = np.cross(f, ref)
            right /= np.linalg.norm(right)
            up = np.cross(right, f)
            out.append((d, right, up))
    return out


VDT = np.dtype([("p", "<f4", 3), ("n", "i1", 3), ("pad", "u1"), ("uv", "<i2", 2), ("n0", "u1"), ("n1", "u1"), ("w", "<u2")])


def parse_dcmd(b, cinematic=False):
    """The geometry level.c draws for a placement: per region its first permutation's near (lod0) geometry."""
    if b[:4] != b"DCMD":
        raise ValueError("not a DCMD blob")
    nodes, markers, regions, perms, shaders, geoms, parts, version = struct.unpack_from("<8H", b, 4)
    vcount = struct.unpack_from("<I", b, 20)[0]
    uscale, vscale = struct.unpack_from("<2f", b, 28)
    off = struct.unpack_from("<9I", b, 36)
    verts = np.frombuffer(b, dtype=VDT, count=vcount, offset=off[7])
    node_rows = [struct.unpack_from("<h6x3f4f", b, off[0] + 44 * i) for i in range(nodes)]
    shader_rows = []
    for i in range(shaders):
        tag, perm, kind, base, flags = struct.unpack_from("<IHHII", b, off[4] + i * 16)
        shader_rows.append((kind, base))
    pieces = []
    for r in range(regions):
        first_perm, perm_count = struct.unpack_from("<HH", b, off[1] + r * 40 + 32)
        if not perm_count or first_perm >= perms:
            continue
        lod = struct.unpack_from("<hh", b, off[2] + first_perm * 48 + 32)
        g = lod[0] if lod[0] >= 0 else lod[1]
        if g < 0 or g >= geoms:
            continue
        first_part, part_count = struct.unpack_from("<HH", b, off[5] + g * 8)
        for q in range(part_count):
            if first_part + q >= parts:
                break
            shader, part_flags, fv, nv, fi, ni = struct.unpack_from("<hHIIII", b, off[6] + (first_part + q) * 40)
            if not (0 <= shader < shaders) or fv + nv > vcount or (part_flags & PART_CINEMATIC_ONLY and not cinematic):
                continue   # cards are gameplay views: level.c drops cinematic-only parts there
            idx = np.frombuffer(b, dtype="<u2", count=ni, offset=off[8] + fi * 2)[: ni - ni % 3].reshape(-1, 3).astype(np.int64)
            idx = idx[(idx < nv).all(1)]
            pieces.append((shader, fv, idx + fv))
    p = verts["p"].astype(np.float64)
    radius = float(np.sqrt((p ** 2).sum(1)).max()) if vcount else 0.0
    return {"shaders": shader_rows, "pieces": pieces, "uscale": uscale, "vscale": vscale, "verts": verts,
            "nodes": node_rows, "p": p, "n": verts["n"].astype(np.float64), "radius": max(radius, 0.1)}


def mat_from(q, t):
    """anim.c mat_from: the standard rotation matrix of the conjugate quaternion (columns = images of x, y, z), scaled
    by 2/|q|^2 so non-unit quaternions still rotate."""
    x, y, z, w = q
    n2 = x * x + y * y + z * z + w * w
    s = 2.0 / n2 if n2 > 1e-12 else 0.0
    m = np.eye(4)
    m[:3, :3] = np.array([[1 - s * (y * y + z * z), s * (x * y + w * z), s * (x * z - w * y)],
                          [s * (x * y - w * z), 1 - s * (x * x + z * z), s * (y * z + w * x)],
                          [s * (x * z + w * y), s * (y * z - w * x), 1 - s * (x * x + y * y)]])
    m[:3, 3] = t
    return m


def read_anims(path):
    """anims.pak -> {key: blob}"""
    if not path.exists():
        return {}
    data = path.read_bytes()
    if data[:4] != b"DCAP":
        return {}
    out = {}
    for i in range(struct.unpack_from("<I", data, 4)[0]):
        key, off, size = struct.unpack_from("<III", data, 8 + 12 * i)
        out[key] = data[off:off + size]
    return out


def graph_world(graph):
    """Frame 0 of the graph's idle (anim.c anim_find_idle, anim_orient_base, anim_world) -> world matrices, or None."""
    nn, na = struct.unpack_from("<HH", graph, 4)
    parents = struct.unpack_from("<%dh" % nn, graph, 64)
    table = 64 + ((nn * 2 + 3) & ~3)
    entries = []
    for i in range(na):
        name, frames, loop, nxt, kind, offset = struct.unpack_from("<32sHHhHI", graph, table + 48 * i)
        entries.append((name.split(b"\0")[0].decode("latin-1"), frames, offset))
    pick = find_idle([(e[0], e[1]) for e in entries])
    if pick is None:
        return None
    flags_at = entries[pick][2]
    flags = graph[flags_at:flags_at + nn]
    defaults = flags_at + ((nn + 3) & ~3)
    frame = defaults + nn * 20
    world = []
    for n in range(nn):
        q = np.array(struct.unpack_from("<4h", graph, defaults + 20 * n)) / 32767.0
        t = np.array(struct.unpack_from("<3f", graph, defaults + 20 * n + 8))
        if flags[n] & 1:
            q = np.array(struct.unpack_from("<4h", graph, frame)) / 32767.0
            frame += 8
        if flags[n] & 2:
            t = np.array(struct.unpack_from("<3f", graph, frame))
            frame += 12
        local = mat_from(q, t)
        p = parents[n]
        world.append(world[p] @ local if n and 0 <= p < n else local)
    return world


def pose(model, tag, anims):
    """Skin the vertices into the placement's idle pose when level.c would animate this model (anim.c rig_skin)."""
    rig = anims.get(tag)
    if not rig or rig[:4] != b"DCAR":
        return
    antr, count = struct.unpack_from("<IH", rig, 4)
    graph = anims.get(GRAPH_KEY | antr)
    nodes = model["nodes"]
    if not graph or count != len(nodes):
        return
    world = graph_world(graph)
    if world is None:
        return
    mapping = rig[12:12 + count]
    skin_pose(model, world, mapping)


def skin_pose(model, world, mapping):
    """Skin bind vertices with explicit graph matrices (also used by scripted card bakes)."""
    nodes = model["nodes"]
    count = len(nodes)
    bind = []
    for parent, tx, ty, tz, qx, qy, qz, qw in nodes:
        local = mat_from((qx, qy, qz, qw), (tx, ty, tz))
        bind.append(bind[parent] @ local if 0 <= parent < len(bind) else local)
    skin = np.array([world[mapping[i]] @ np.linalg.inv(bind[i]) if mapping[i] != 255 and mapping[i] < len(world)
                     else np.eye(4) for i in range(count)])
    v = model["verts"]
    n0 = v["n0"].astype(np.int64)
    n0[n0 >= count] = 0
    n1 = v["n1"].astype(np.int64)
    n1 = np.where(n1 >= count, n0, n1)
    w = (v["w"] / 32767.0)[:, None]
    h = np.c_[model["p"], np.ones(len(v))]
    a = np.einsum("vij,vj->vi", skin[n0], h)[:, :3]
    b = np.einsum("vij,vj->vi", skin[n1], h)[:, :3]
    blend = (w < 0.999) & (n1 != n0)[:, None]
    model["p"] = np.where(blend, a * w + b * (1 - w), a)
    model["n"] = np.einsum("vij,vj->vi", skin[n0][:, :3, :3], model["n"])   # level.c lights with node0's frame


def rasterize(xy, tris, size):
    """Pixel-centre coverage of every triangle. -> (triangle, pixel, barycentrics (n,3)); pure numpy, no culling."""
    a, b, c = xy[tris[:, 0]], xy[tris[:, 1]], xy[tris[:, 2]]
    area = (b[:, 0] - a[:, 0]) * (c[:, 1] - a[:, 1]) - (c[:, 0] - a[:, 0]) * (b[:, 1] - a[:, 1])
    lo = np.minimum(np.minimum(a, b), c)
    hi = np.maximum(np.maximum(a, b), c)
    x0 = np.clip(np.ceil(lo[:, 0] - 0.5), 0, size).astype(np.int64)
    y0 = np.clip(np.ceil(lo[:, 1] - 0.5), 0, size).astype(np.int64)
    x1 = np.clip(np.floor(hi[:, 0] - 0.5), -1, size - 1).astype(np.int64)
    y1 = np.clip(np.floor(hi[:, 1] - 0.5), -1, size - 1).astype(np.int64)
    w = np.maximum(x1 - x0 + 1, 0)
    h = np.maximum(y1 - y0 + 1, 0)
    count = np.where(np.abs(area) > 1e-12, w * h, 0)
    keep = np.nonzero(count)[0]
    tri = np.repeat(keep, count[keep])
    start = np.repeat(np.cumsum(count[keep]) - count[keep], count[keep])
    local = np.arange(len(tri)) - start
    px = x0[tri] + local % w[tri]
    py = y0[tri] + local // w[tri]
    fx, fy = px + 0.5, py + 0.5
    A, B, C, ar = a[tri], b[tri], c[tri], area[tri]
    l0 = ((B[:, 0] - fx) * (C[:, 1] - fy) - (C[:, 0] - fx) * (B[:, 1] - fy)) / ar
    l1 = ((C[:, 0] - fx) * (A[:, 1] - fy) - (A[:, 0] - fx) * (C[:, 1] - fy)) / ar
    l2 = 1.0 - l0 - l1
    inside = (l0 >= -1e-7) & (l1 >= -1e-7) & (l2 >= -1e-7)
    return tri[inside], (py * size + px)[inside], np.stack([l0, l1, l2], 1)[inside]


def light(normals):
    """level.c shading with the sun's horizontal part averaged over yaw: 0.45 + 0.55 * mean(max(0, n . sun))."""
    h = math.hypot(SUN[0], SUN[1])
    lit = np.zeros(len(normals))
    for k in range(YAW_SAMPLES):
        phi = 2 * math.pi * k / YAW_SAMPLES
        lit += np.maximum(normals @ np.array([h * math.cos(phi), h * math.sin(phi), SUN[2]]), 0.0)
    return 0.45 + 0.55 * lit / YAW_SAMPLES


def drawn_pieces(model, textures):
    return [(s, idx) for s, _, idx in model["pieces"]
            if model["shaders"][s][0] not in (2, 4) and textures.get(model["shaders"][s][1]) is not None and len(idx)]


def render_view(model, textures, view, cell, centre, half):
    """One cell: RGBA uint8 (cell x cell), `centre` in the middle, texel = 2 * half / cell."""
    d, right, up = view
    size = cell * SS
    scale = size / (2.0 * half)
    colour = np.zeros((size * size, 3))
    depth = np.full(size * size, -np.inf)
    p = model["p"] - centre
    xy = np.stack([p @ right * scale + size / 2, size / 2 - p @ up * scale], 1)
    z = p @ d
    uv = model["verts"]["uv"].astype(np.float64) / 32767.0
    frags = []   # (pixel, depth, rgb) of every surviving fragment over all pieces
    for shader, idx in drawn_pieces(model, textures):
        kind, base = model["shaders"][shader]
        tex = textures[base]
        tri, pix, bary = rasterize(xy, idx, size)
        if not len(tri):
            continue
        corners = idx[tri]
        zf = (z[corners] * bary).sum(1)
        u = (uv[corners, 0] * bary).sum(1) * model["uscale"]
        v = (uv[corners, 1] * bary).sum(1) * model["vscale"]
        th, tw = tex.shape[:2]
        texel = tex[np.floor((v % 1.0) * th).astype(np.int64) % th, np.floor((u % 1.0) * tw).astype(np.int64) % tw]
        if kind in (1, 3):
            solid = texel[:, 3] >= 128
            pix, bary, zf, texel, corners = pix[solid], bary[solid], zf[solid], texel[solid], corners[solid]
        n = (model["n"][corners] * bary[:, :, None]).sum(1)
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        frags.append((pix, zf, texel[:, :3] * light(n)[:, None]))
    if frags:
        pix = np.concatenate([f[0] for f in frags])
        zf = np.concatenate([f[1] for f in frags])
        rgb = np.concatenate([f[2] for f in frags])
        order = np.lexsort((-zf, pix))   # per pixel, nearest to the camera first
        first = np.ones(len(order), bool)
        first[1:] = pix[order][1:] != pix[order][:-1]
        win = order[first]
        colour[pix[win]] = rgb[win]
        depth[pix[win]] = zf[win]
    mask = np.isfinite(depth).reshape(cell, SS, cell, SS)
    rgb = colour.reshape(cell, SS, cell, SS, 3)
    cover = mask.mean((1, 3))
    total = (rgb * mask[..., None]).sum((1, 3)) / np.maximum(mask.sum((1, 3)), 1)[..., None]
    out = np.zeros((cell, cell, 4), np.uint8)
    out[..., :3] = np.clip(total, 0, 255).astype(np.uint8)
    out[..., 3] = np.where(cover >= 0.5, 255, 0)
    return out


def bleed(rgba, steps=8):
    """Spread colour into transparent texels (alpha stays 0) so filtering and mips do not darken the edges."""
    rgb = rgba[..., :3].astype(np.float64)
    known = rgba[..., 3] > 0
    for _ in range(steps):
        acc = np.zeros_like(rgb)
        n = np.zeros(known.shape)
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            k = np.roll(known, (dy, dx), (0, 1))
            acc += np.roll(rgb, (dy, dx), (0, 1)) * k[..., None]
            n += k
        grow = ~known & (n > 0)
        rgb[grow] = acc[grow] / n[grow][:, None]
        known = known | grow
    out = rgba.copy()
    out[..., :3] = rgb.astype(np.uint8)
    return out


def load_textures(m, model, tint):
    out = {}
    for kind, base in model["shaders"]:
        if base == 0xFFFFFFFF or base in out or base >= len(m.tags):
            continue
        tag = m.tags[base]
        img = cbm.decode(m, tag.node["bitmap data"][0]) if tag.cls == "bitm" and tag.node["bitmap data"] else None
        if img is not None and base in tint:
            img = cbm.apply_tint(m, img, tint[base])
        out[base] = np.asarray(img.convert("RGBA")).astype(np.float64) if img is not None else None
    return out


def bake(model, textures, cutoff0):
    """-> (blob bytes, atlas RGBA image) or None when no view shows anything."""
    used = np.unique(np.concatenate([idx.reshape(-1) for _, idx in drawn_pieces(model, textures)] or [np.zeros(0, np.int64)]))
    if not len(used):
        return None
    pts = model["p"][used]
    centre = (pts.min(0) + pts.max(0)) / 2
    reach = float(np.sqrt(((pts - centre) ** 2).sum(1)).max())
    side = 256 if reach < SMALL_RADIUS else 512
    cell = side // GRID
    half = max(reach, 0.01) * cell / (cell - 2 * GUTTER)   # the model fills the cell inside the gutter
    vs = views()
    atlas = np.zeros((side, side, 4), np.uint8)
    for i, view in enumerate(vs):
        y, x = (i // GRID) * cell, (i % GRID) * cell
        atlas[y:y + cell, x:x + cell] = render_view(model, textures, view, cell, centre, half)
    if not atlas[..., 3].any():
        return None
    atlas = bleed(atlas)
    image = Image.fromarray(atlas, "RGBA")
    levels = cbm.mip_chain(image, side)
    texture = cbm.vq_encode([cbm.pack_pixels(np.asarray(lv), cbm.FMT_1555) for lv in levels], cbm.FMT_1555)
    flags = cbm.F_TWIDDLE | cbm.F_VQ | cbm.F_MIPS
    table = b"".join(CEL.pack(*d, *r, *u) for d, r, u in vs)
    tex_offset = (HEADER.size + len(table) + 31) & ~31
    head = HEADER.pack(b"DCIM", 1, len(vs), side, GRID, cbm.FMT_1555, flags, len(levels), 0,
                       half, model["radius"], cutoff0, *centre, tex_offset, len(texture))
    blob = head + table
    blob += b"\0" * (tex_offset - len(blob)) + texture
    return blob, image


def pack(rows):
    """rows: [(model tag, blob)] -> DCIP archive bytes."""
    hdr = (8 + 12 * len(rows) + 31) & ~31
    body = bytearray()
    index = bytearray(b"DCIP" + struct.pack("<I", len(rows)))
    for tag, blob in rows:
        while len(body) % 32:
            body.append(0)
        index += struct.pack("<III", tag, hdr + len(body), len(blob))
        body += blob
    return bytes(index + b"\0" * (hdr - len(index)) + body)


def read_pak(data):
    if data[:4] != b"DCIP":
        raise ValueError("not an impostor pak")
    out = []
    for i in range(struct.unpack_from("<I", data, 4)[0]):
        tag, off, size = struct.unpack_from("<III", data, 8 + 12 * i)
        out.append((tag, data[off:off + size]))
    return out


# --- command line (not part of the cache fingerprint: only code above this line can change a baked clip) ---


def held_weapon_models(out):
    """Third person models of the weapons actors hold (weapons.json, export_weapons.py). M2 draws them as a card at an actor's
    hand marker (docs/IMPOSTORS.md, held weapons), close to the camera, so they get the 512 atlas (64 px cells) that larger
    props get instead of the 256 one their small reach would give."""
    path = out / "weapons.json"
    if not path.exists():
        print("weapons.json missing: held weapons keep the small-prop atlas", file=sys.stderr)
        return set()
    data = json.loads(path.read_text(encoding="utf-8"))
    held = {w["model"] for w in data["weapons"] if "model" in w}   # a missing weapon has no model
    # a weapon that is no weapons.bin kind but goes in an actor's hand (the energy sword, the flamethrower, a grunt's fuel rod gun):
    # export_weapons.held_model_of, 0xFFFF none (an older weapons.json has no held_model)
    return held | {v["held_model"] for v in data.get("variants", []) if v.get("held_model", 0xFFFF) not in (0, 0xFFFF)}


def main(argv=None):
    global SMALL_RADIUS
    import argparse
    import zlib
    import halotags as ht
    from cutscene_baking import Progress
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--map", default="a10")
    parser.add_argument("--only-model", help="comma-separated model tags to (re)bake; every other row is kept as is")
    parser.add_argument("--preview", action="store_true")
    parser.add_argument("--assets", type=Path, help="asset root (default assets_build/<map>); needs models.pak and anims.pak")
    parser.add_argument("--out", type=Path, help="write impostors.pak / .json (and previews) here instead of the asset root (#315 byte-compare runs)")
    parser.add_argument("--json-progress", action="store_true",
                        help="print one JSON object per line on stdout (stage, model, done, total, status); log text goes to stderr")
    args = parser.parse_args(argv)
    progress = Progress(args.json_progress)
    only = {int(t) for t in args.only_model.split(",") if t.strip()} if args.only_model else None
    out = args.assets or ht.ROOT / "assets_build" / args.map
    dest = args.out or out
    dest.mkdir(parents=True, exist_ok=True)
    data = (out / "models.pak").read_bytes()
    if data[:4] != b"DCMP":
        raise ValueError("models.pak missing or invalid: run convert_models.py first")
    anims = read_anims(out / "anims.pak")
    m = ht.load_map(args.map)
    cbm.enable_edits(m, args.map)   # the static cards are baked from the edited textures too (below the fingerprint marker: scripted clips are not restaled)
    tint = cbm.tint_table(m)
    held = held_weapon_models(out)
    rows, infos = [], []
    count = struct.unpack_from("<I", data, 4)[0]
    todo = [i for i in range(count) if only is None or struct.unpack_from("<III", data, 8 + 12 * i)[0] in only]
    for n, i in enumerate(todo):
        tag, off, size = struct.unpack_from("<III", data, 8 + 12 * i)
        if tag >= len(m.tags):   # an imported actor (custom_models.py): no retail tag behind it, never a card
            infos.append({"tag": tag, "name": f"custom model {tag}", "skipped": "excluded"})
            continue
        path = m.tags[tag].path
        crc = zlib.crc32(data[off:off + size])   # lets tools see a card was baked from an older models.pak
        progress.emit("static", model=tag, done=n, total=len(todo), status="baking", name=path)
        if any(e in path for e in EXCLUDE):
            infos.append({"tag": tag, "name": path, "skipped": "excluded", "model_crc": crc})
            progress.emit("static", model=tag, done=n + 1, total=len(todo), status="skipped", reason="excluded")
            continue
        model = parse_dcmd(data[off:off + size])
        pose(model, tag, anims)
        # OpenCE model_definitions.h: detail_cutoff_pixels[0] is the struct's first cutoff (halotags calls it
        # "super high detail cutoff"); render_model draws nothing below it.
        cutoff0 = float(m.tags[tag].node["super high detail cutoff"] or 0.0)
        if path == "characters\\cortana\\cortana":   # one additive 256 px front view, not a 58 view atlas (cortana_card.py)
            import cortana_card
            baked = cortana_card.static_card(model, cortana_card.load_textures(out, model, m, tint), cutoff0)
            if baked is None:
                infos.append({"tag": tag, "name": path, "skipped": "no textured surface", "model_crc": crc})
                continue
            blob, image = baked
            if args.preview:
                (dest / "preview").mkdir(exist_ok=True)
                image.save(dest / "preview" / f"impostor_{tag:04d}_cortana.png")
            rows.append((tag, blob))
            infos.append({"tag": tag, "name": path, "side": cortana_card.STATIC_SIDE, "radius": round(model["radius"], 3),
                          "half": round(struct.unpack_from("<f", blob, 16)[0], 3), "cutoff0": cutoff0, "bytes": len(blob),
                          "model_crc": crc})
            progress.emit("static", model=tag, done=n + 1, total=len(todo), status="baked", bytes=len(blob))
            continue
        small = SMALL_RADIUS
        try:
            if tag in held:
                SMALL_RADIUS = 0.0   # bake() picks its side from this global: held weapons always get 64 px cells
            baked = bake(model, load_textures(m, model, tint), cutoff0)
        finally:
            SMALL_RADIUS = small
        if baked is None:
            infos.append({"tag": tag, "name": path, "skipped": "no opaque textured surface", "model_crc": crc})
            progress.emit("static", model=tag, done=n + 1, total=len(todo), status="skipped", reason="no opaque textured surface")
            continue
        blob, image = baked
        if args.preview:
            (dest / "preview").mkdir(exist_ok=True)
            image.save(dest / "preview" / f"impostor_{tag:04d}_{path.replace(chr(92), '_')[-40:]}.png")
        rows.append((tag, blob))
        side = struct.unpack_from("<H", blob, 8)[0]
        infos.append({"tag": tag, "name": path, "side": side, "radius": round(model["radius"], 3),
                      "half": round(struct.unpack_from("<f", blob, 16)[0], 3), "cutoff0": cutoff0, "bytes": len(blob),
                      "model_crc": crc, **({"held": True} if tag in held else {})})
        progress.log(f"  {path[-50:]:50} r {model['radius']:6.2f}  {side}  {len(blob) // 1024} KB")
        progress.emit("static", model=tag, done=n + 1, total=len(todo), status="baked", bytes=len(blob))
    if only is not None:
        previous = dict(read_pak((dest / "impostors.pak").read_bytes())) if (dest / "impostors.pak").exists() else {}
        for tag in only:
            previous.pop(tag, None)
        previous.update(dict(rows))
        rows = sorted(previous.items())
        if (dest / "impostors.json").exists():
            infos = [i for i in json.loads((dest / "impostors.json").read_text()) if i["tag"] not in only] + infos
            infos.sort(key=lambda i: i["tag"])
    archive = pack(rows)
    (dest / "impostors.pak").write_bytes(archive)
    (dest / "impostors.json").write_text(json.dumps(infos, indent=1))
    progress.log(f"{len(rows)} impostors, pak {len(archive) / 1048576:.2f} MB")
    progress.emit("done", done=len(todo), total=len(todo), status="ok", impostors=len(rows))


if __name__ == "__main__":
    main()
