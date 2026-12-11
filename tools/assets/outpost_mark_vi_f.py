#!/usr/bin/env python3
"""OUTPOST female Mark VI body (Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight and no Halo 2 armour; docs/plans/OUTPOST.md 3.7, Question F).

The Halo 2 armour's performance play tier (h2_chief.play_tiers: 819 triangles, bound to the cyborg's 19 node rig by h2_chief.to_cyborg) reshaped like the
female Spartan v4 (outpost_bodies.SPARTAN_V4: narrower waist, slimmer limbs and shoulders, a flat chest plate a little forward), the strength tuned by eye
in Blender (v2 of 2026-10-25: limbs x1.5, torso x1.35, chest x1.6 of v4's deviation from 1). Same vertices, UVs, skin and triangles as the male's
low tier, so every Chief clip plays on it; the male Mark VI's own shaders: the base map with the detail map and the armour reflection, and the SEPARATE
visor part with its own reflection and the baked 4x / 16x tessellation (h2_chief.Model.tessellate, as alt_item does for the near tiers).

  python tools/assets/outpost_mark_vi_f.py     # read only: the row's triangles, vertices, model and map bytes
"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

ROW = 7                      # gallery row = its place in outpost_bodies.BODIES (src/outpost_bodies.h ob_bodies[OB_SPARTAN_F_MARK_VI].row): catalog OB_ROW_CATALOG | ROW
PLAYER_SWATCH = (0, 2, 3, 5, 6, 7, 8, 13)   # src/outpost_bodies.h ob_player_swatch: indices into the recruit palette (pinned by tests/test_outpost_mark_vi_f.py)
SHEEN_GAIN = 0.55 * 0.75   # #chief-wiring (decision 2026-12-10): the baked sheen added at 75 % of its first strength (armour_diffuse)
# The armour's change colour (the H2 shader's primary and secondary: tools/assets/h2_chief.tinted_diffuse, the mask masterchief_cc: red primary, green secondary, black untinted).
# Her request (2026-10-25): darker and a little more foresty than the olive h2_chief.OLIVE, and the player's colour in place of it.
FOREST = np.array([0.26, 0.36, 0.17], np.float32)
FOREST_SECOND = np.array([0.42, 0.36, 0.13], np.float32)
TUNE = dict(limb=1.5, torso=1.35, chest=1.6, hip_w=0.12, butt=0.022)   # chosen v2; hips and rear added at her request (v3: hip_w widens the hips, butt pushes the rear back, wu)


def feminize(P, bones, weights, W1, parents, names, v4, tune=None):
    """Positions P (n, 3) in the cyborg bind, skinned by bones / weights (n, 3), -> the reshaped positions. v4: outpost_bodies.SPARTAN_V4; names: the
    cyborg's 19 node names; W1: their bind world matrices. Vertices move only along limbs (radially about the bone) and through the torso profile."""
    tune = tune or TUNE
    spine = {names.index(x) for x in ("bip01 pelvis", "bip01 spine", "bip01 spine1")}
    xc = W1[0][0, 3]

    def limb(v, b):
        name, hand = names[b], names[b].endswith("hand")
        if hand:
            name = name.replace("hand", "forearm")
            b = names.index(name)
        if name not in v4["limbs"]:
            return v
        child = [c for c in range(len(names)) if parents[c] == b][0]
        a, e = W1[b][:3, 3], W1[child][:3, 3]
        length = np.linalg.norm(e - a)
        u = (e - a) / length
        t = (v - a) @ u
        c = a + np.outer(t, u)
        f0, f1, f2 = v4["limbs"][name]
        tn = np.clip(t / length, 0, 1)
        f = np.where(tn < 0.5, f0 + (f1 - f0) * tn * 2, f1 + (f2 - f1) * (tn - 0.5) * 2)
        f = 1 + (f - 1) * tune["limb"]
        if hand:
            f = np.full(len(v), v4["hand"])
        return c + (v - c) * f[:, None]

    def torso(v):
        k = np.array(v4["torso"])
        s = tune["torso"]
        out = v.copy()
        out[:, 1] = v[:, 1] * (1 + (np.interp(v[:, 2], k[:, 0], k[:, 1]) - 1) * s)
        out[:, 0] = xc + (v[:, 0] - xc) * (1 + (np.interp(v[:, 2], k[:, 0], k[:, 2]) - 1) * s)
        ch = v4["chest"]
        front = np.clip((v[:, 0] - xc) / 0.03, 0, 1)
        dz = v[:, 2] - ch["z"]
        gz = np.clip(1 - np.where(dz > 0, dz / ch["z_up"], -dz / ch["z_dn"]), 0, 1)
        gy = np.clip((ch["y_flat"] + ch["y_fall"] - np.abs(v[:, 1])) / ch["y_fall"], 0, 1)
        uz = np.exp(-((v[:, 2] - ch["under_z"]) / ch["under_zs"]) ** 2)
        out[:, 0] += tune["chest"] * front * (ch["amp"] * gz * gy + ch["under"] * uz * np.exp(-(v[:, 1] / 0.05) ** 2))
        return out

    P = np.asarray(P, float)
    Q = np.zeros_like(P)
    for k in range(bones.shape[1]):
        wk = weights[:, k]
        for b in np.unique(bones[:, k]):
            sel = (bones[:, k] == b) & (wk > 0)
            if sel.any():
                Q[sel] += wk[sel, None] * (torso(P[sel]) if b in spine else limb(P[sel], int(b)))
    # hips and rear (2026-10-25: "a bit wider hips and a little more badonkadonk"): weighted by the pelvis and thigh bones, so the hanging hands are not touched
    hipbones = [names.index(x) for x in ("bip01 pelvis", "bip01 l thigh", "bip01 r thigh")]
    hw = sum((weights[:, k] * np.isin(bones[:, k], hipbones)) for k in range(bones.shape[1]))
    hz = W1[0][2, 3]
    g = np.exp(-(((Q[:, 2] - hz) / 0.07) ** 2)) * hw
    Q[:, 1] = Q[:, 1] * (1 + tune.get("hip_w", 0.0) * g)
    back = np.clip((xc - Q[:, 0]) / 0.03, 0, 1)
    gb = np.exp(-(((Q[:, 2] - (hz - 0.02)) / 0.05) ** 2)) * np.exp(-((Q[:, 1] / 0.07) ** 2)) * hw
    Q[:, 0] -= tune.get("butt", 0.0) * back * gb
    rest = 1.0 - weights.sum(1)   # weight the skin leaves unassigned stays where it was
    Q += np.clip(rest, 0, 1)[:, None] * P
    return Q


def swatch_colours(argb):
    """A swatch (ARGB, the recruit palette) -> the (primary, secondary) the H2 colour mask takes. The mask's multiply is followed by a x1.5 gain (h2_chief.tinted_diffuse), so the
    swatch is lifted off black (a charcoal stays armour, not a hole) and scaled toward the olive's brightness; the secondary is the same colour two steps darker."""
    c = np.array([(argb >> 16) & 255, (argb >> 8) & 255, argb & 255], np.float32) / 255.0
    primary = 0.12 + 0.46 * c
    return primary.astype(np.float32), (primary * 0.55).astype(np.float32)


def relief_gain(side=512, mp=None):
    """The bump relief as a gain map (float, side x side): I = 1 + 1.25 * min(D, 0) + 0.5 * max(D, 0), D = dot(n_bump, L) - dot(n_geom, L), L = (0.55, -0.45, 0.70)
    (#chief-wiring: chief_sheen.relief_gain, rendered from the Halo 2 Chief's top level and bump map in the build, cached). The Dreamcast has no runtime bump for a
    model that is not the viewer's."""
    import chief_sheen
    from PIL import Image
    gain, _sheen = chief_sheen.cached(mp)
    return gain if gain.shape == (side, side) else np.asarray(Image.fromarray(gain).resize((side, side), Image.BILINEAR))


def armour_diffuse(mp, primary=None, secondary=None, visor_uv_tris=None):
    """His 512 px diffuse (h2_chief.tinted_diffuse's recipe) with the colour mask taking (primary, secondary), the bump relief baked in (gamma space multiply), the visor's
    amber island painted last (the relief leaves it alone: its lines are the reflection's), then the baked sheen (chief_sheen.sheen_layer, added at SHEEN_GAIN) over all but
    the visor island. -> (RGB PIL image, the diffuse alpha uint8)."""
    import h2_chief as hc
    from PIL import Image, ImageDraw
    primary = FOREST if primary is None else primary
    secondary = FOREST_SECOND if secondary is None else secondary
    d = np.asarray(mp.bitmap(hc.DIFFUSE).convert("RGBA")).astype(np.float32) / 255.0
    cc = mp.bitmap(hc.CC_MASK).convert("RGB").resize((d.shape[1], d.shape[0]), Image.BILINEAR)
    cc = np.asarray(cc).astype(np.float32) / 255.0
    r, g = cc[..., 0:1], cc[..., 1:2]
    tint = r * primary + g * secondary + (1.0 - np.clip(r + g, 0.0, 1.0))
    rgb = np.clip(d[..., :3] * tint * 1.5 * relief_gain(d.shape[0], mp)[..., None], 0.0, 1.0)
    img = Image.fromarray(np.rint(rgb * 255).astype(np.uint8), "RGB")
    if visor_uv_tris is not None:
        draw = ImageDraw.Draw(img)
        w, h = img.size
        col = tuple(int(round(c * 255)) for c in hc.VISOR_AMBER)
        for tri in visor_uv_tris:
            draw.polygon([(float(u) * w, float(v) * h) for u, v in tri], fill=col)
        # #chief-wiring: the sheen over everything but the visor island (the same triangles at the sheen's side)
        import chief_sheen
        _gain, sheen = chief_sheen.cached(mp)
        side = sheen.shape[0]
        island = Image.new("L", (side, side), 0)
        mark = ImageDraw.Draw(island)
        for tri in visor_uv_tris:
            mark.polygon([(float(u) * side, float(v) * side) for u, v in tri], fill=255)
        r = np.asarray(img).astype(np.float32) / 255.0
        sh = sheen.astype(np.float32) / 255.0
        if r.shape[:2] != sh.shape[:2]:
            raise ValueError(f"armour_diffuse: the diffuse is {r.shape[1]} px, the sheen {side} px")
        keep = (np.asarray(island) > 0)[..., None]
        img = Image.fromarray(np.rint(np.where(keep, r, np.clip(r + SHEEN_GAIN * sh, 0, 1)) * 255).astype(np.uint8))
    return img, np.rint(d[..., 3] * 255).astype(np.uint8)


def swatch_copies(mp, base_id, visor_uv_tris, side):
    """The player's armour colours as copy rows of the base map: {(base id, copy row): the VQ entry}, one per swatch of the 8, row = RECRUIT_ROW0 + palette index
    (the same rows 9c's palette copies use: level.c cc_copy_texture draws the row the player's ff_player_cc_row names, and only a worn row costs VRAM)."""
    import convert_bitmaps as cbm
    import h2_chief as hc
    from PIL import Image
    out = {}
    for idx in PLAYER_SWATCH:
        primary, secondary = swatch_colours(cbm.RECRUIT_ARGB[idx])
        img, _alpha = armour_diffuse(mp, primary, secondary, visor_uv_tris)
        small = img.resize((side, side), Image.LANCZOS)
        out[(base_id, cbm.RECRUIT_ROW0 + idx)] = (base_id,) + hc.encode_vq_small(cbm, small) + (None,)
    return out


def mark_shader_flags(blob, shader=0):
    """Mark the armour shader as one with tinted copies of its base map (convert_models SHADER_CC_MAP, change colour index 0): the runtime then draws the copy row a placement names."""
    import convert_models as cm
    out = bytearray(blob)
    sh_off = struct.unpack_from("<9I", out, 36)[4]
    struct.pack_into("<I", out, sh_off + shader * 16 + 12, cm.SHADER_CC_MAP)
    return bytes(out)


def build_item(src=None, body=ROW, mp=None, poses=None, cuts=None):
    """-> one build_gallery item for the body row (outpost_bodies.build_body's shape): (entry, map, model tag, DCMD blob, stats, maps, upgrades)."""
    import convert_models as cm
    import convert_bitmaps as cbm
    import env_reflect as er
    import h2_chief as hc
    import outpost_bodies as ob
    from PIL import Image
    src = src or ob.Sources()
    mp = mp or hc.open_maps()
    poses = poses or hc.load_poses()
    cyborg = hc.cyborg_blob(src.assets, "a10")
    count, parents, W1, node_bytes, markers, _head = hc.cyborg_skeleton(cyborg)
    chief = hc.model_levels(mp, hc.CHIEF)
    names = [nd["name"] for nd in chief["nodes"]]
    W2 = hc.bind_worlds(chief["nodes"])
    level = hc.to_cyborg(hc.play_tiers(mp, poses, cuts)["performance"], names, W2, W1)
    level = dict(level, positions=feminize(level["positions"], level["bones"], level["weights"], W1, parents, ob.CYB_NAMES, ob.SPARTAN_V4))
    uv = level["uvs"]
    us = max(1.0, float(np.ceil(np.abs(uv[:, 0]).max())))
    vs = max(1.0, float(np.ceil(np.abs(uv[:, 1]).max())))
    top = chief["levels"][-1]
    visor_uvs = top["uvs"][top["triangles"][top["materials"] == 2]]
    diffuse, _alpha = armour_diffuse(mp, None, None, visor_uvs)   # forest green, the relief and the sheen baked in; the swatch copies below
    small = diffuse.resize((hc.ALT_SIDE, hc.ALT_SIDE), Image.LANCZOS)
    maps = {hc.ID_DIFFUSE: (hc.ID_DIFFUSE,) + hc.encode_vq_small(cbm, small) + (None,),
            hc.ID_VISOR_SPHERE: (hc.ID_VISOR_SPHERE,) + hc.encode_raw(cbm, hc.sphere_map(er, mp, hc.VISOR_CUBE)) + (None,),
            hc.ID_BLACK: (hc.ID_BLACK,) + hc.encode_raw(cbm, Image.new("RGB", (8, 8), (0, 0, 0))) + (None,)}
    import convert_bsp as cb
    model = hc.Model(cm, er, node_bytes, count, us, vs)
    detail = None   # 2026-10-25: no detail layer on the Halo 2 body (every map here is at most 256 px)
    sh_armour = model.shader(hc.ID_DIFFUSE, detail, None)   # #chief-wiring (decision 2026-12-10): no armour reflection pass, its light is in the base map
    sh_visor = model.shader(hc.ID_DIFFUSE, None, hc.env_row(er, hc.ID_VISOR_SPHERE, hc.VISOR_ENV, hc.ENV_LEVEL_VISOR))
    sh_black = model.shader(hc.ID_BLACK)

    def full(v, flat):
        return np.full(len(v), 255, np.uint8)

    n0, n1, w16, _ = hc.two_bones(level["bones"], level["weights"])
    mats = np.asarray(level["materials"])
    visor = None
    for sh, mask in ((sh_armour, (mats != 2) & (mats != hc.BACKING_MATERIAL)), (sh_visor, mats == 2), (sh_black, mats == hc.BACKING_MATERIAL)):
        if not mask.any():
            continue
        used, tris = hc.subset(level, mask)
        v = hc.vout(cm, level["positions"][used], level["normals"][used], level["uvs"][used], n0[used], n1[used], w16[used], us, vs)
        index, v, flat = model.part(sh, v, tris)
        v = v.copy()
        v["pad"] = full(v, flat)   # no armour reflection: no vertex mask for it
        model.V[-1] = v
        if sh == sh_visor:
            visor = (index, v, flat)
    geometry_parts = len(model.parts)
    if visor and er.ENV_SPECS[er.VISOR].tess:   # the visor's baked 4x / 16x, as the male's near tiers
        model.tessellate(*visor, full)
    blob = mark_shader_flags(model.blob(geometry_parts, markers=markers))
    stats = dict(triangles=len(level["triangles"]), vertices=len(level["positions"]), row_flags=4 | ob.ROW_BODY, anims=[], name="SPARTAN F MARK VI",
                 id_base=ob.ID_BASE + body * ob.ID_STRIDE, body=body, info=dict(tune=TUNE), copies=swatch_copies(mp, hc.ID_DIFFUSE, visor_uvs, hc.ALT_SIDE))
    entry = dict(index=ob.CATALOG_BODY | body, tab="HEROES", sub=0, label="SPARTAN F MARK VI", tag="outpost\\bodies\\spartan_f_mark_vi", alt=None, maps=0, h2=True,
                 hidden=True)
    return (entry, "a10", ob.MODEL_SRC + body, bytes(blob), stats, maps, {})


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    import outpost_bodies as ob
    src = ob.Sources(Path(argv[argv.index("--assets") + 1]) if "--assets" in argv else None)
    entry, _m, _t, blob, stats, maps, _ = build_item(src)
    mb = sum(len(e[8]) for e in maps.values())
    print(f"{entry['label']:<20} {stats['triangles']:5d} tris {stats['vertices']:5d} verts  model {len(blob) / 1024:6.1f} KB  maps {mb / 1024:6.1f} KB ({len(maps)})")


if __name__ == "__main__":
    main()
