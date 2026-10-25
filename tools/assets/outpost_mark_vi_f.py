#!/usr/bin/env python3
"""OUTPOST female Mark VI body (Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight and no Halo 2 armour; docs/plans/OUTPOST.md 3.7, Question F).

The Halo 2 armour's performance play tier (h2_chief.play_tiers: 819 triangles, bound to the cyborg's 19 node rig by h2_chief.to_cyborg) reshaped like the
female Spartan v4 (outpost_bodies.SPARTAN_V4: narrower waist, slimmer limbs and shoulders, a flat chest plate a little forward), the strength tuned by eye
in Blender (her pick, v2 of 2026-10-25: limbs x1.5, torso x1.35, chest x1.6 of v4's deviation from 1). Same vertices, UVs, skin and triangles as the male's
low tier, so every Chief clip plays on it; the male Mark VI's own shaders: the base map with the detail map and the armour reflection, and the SEPARATE
visor part with its own reflection and the baked 4x / 16x tessellation (h2_chief.Model.tessellate, as alt_item does for the near tiers).

  python tools/assets/outpost_mark_vi_f.py     # read only: the row's triangles, vertices, model and map bytes
"""
from __future__ import annotations

import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

ROW = 7                      # gallery row = its place in outpost_bodies.BODIES (src/outpost_bodies.h ob_bodies[OB_SPARTAN_F_MARK_VI].row): catalog OB_ROW_CATALOG | ROW
TUNE = dict(limb=1.5, torso=1.35, chest=1.6, hip_w=0.12, butt=0.022)   # her pick v2; hips and rear added at her request (v3: hip_w widens the hips, butt pushes the rear back, wu)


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
    # hips and rear (her words, 2026-10-25: "a bit wider hips and a little more badonkadonk"): weighted by the pelvis and thigh bones, so the hanging hands are not touched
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
    diffuse, alpha = hc.tinted_diffuse(mp, top["uvs"][top["triangles"][top["materials"] == 2]])
    red = hc.armour_mask(alpha, diffuse)
    small = diffuse.resize((hc.ALT_SIDE, hc.ALT_SIDE), Image.LANCZOS)
    maps = {hc.ID_DIFFUSE: (hc.ID_DIFFUSE,) + hc.encode_vq_small(cbm, small) + (None,),
            hc.ID_DETAIL: (hc.ID_DETAIL,) + hc.encode_raw(cbm, mp.bitmap(hc.DETAIL)) + (None,),
            hc.ID_ARMOR_SPHERE: (hc.ID_ARMOR_SPHERE,) + hc.encode_raw(cbm, hc.sphere_map(er, mp, hc.ARMOR_CUBE)) + (None,),
            hc.ID_VISOR_SPHERE: (hc.ID_VISOR_SPHERE,) + hc.encode_raw(cbm, hc.sphere_map(er, mp, hc.VISOR_CUBE)) + (None,),
            hc.ID_BLACK: (hc.ID_BLACK,) + hc.encode_raw(cbm, Image.new("RGB", (8, 8), (0, 0, 0))) + (None,)}
    import convert_bsp as cb
    model = hc.Model(cm, er, node_bytes, count, us, vs)
    detail = (hc.ID_DETAIL, hc.DETAIL_SCALE, hc.DETAIL_SCALE, cb.DETAIL_FAR_UNLIMITED, cb.DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY, 0, cm.DETAIL_ELIGIBLE)
    sh_armour = model.shader(hc.ID_DIFFUSE, detail, hc.env_row(er, hc.ID_ARMOR_SPHERE, hc.ARMOR_ENV, hc.ENV_LEVEL_ARMOR))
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
        if sh == sh_armour:
            uvf = v["uv"].astype(np.float64) / 32767.0 * np.array([us, vs])
            v["pad"] = er.fit_vertex_mask(red, uvf, flat)
        else:
            v["pad"] = full(v, flat)
        model.V[-1] = v
        if sh == sh_visor:
            visor = (index, v, flat)
    geometry_parts = len(model.parts)
    if visor and er.ENV_SPECS[er.VISOR].tess:   # the visor's baked 4x / 16x, as the male's near tiers
        model.tessellate(*visor, full)
    blob = model.blob(geometry_parts, markers=markers)
    stats = dict(triangles=len(level["triangles"]), vertices=len(level["positions"]), row_flags=4 | ob.ROW_BODY, anims=[], name="SPARTAN F MARK VI",
                 id_base=ob.ID_BASE + body * ob.ID_STRIDE, body=body, info=dict(tune=TUNE))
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
