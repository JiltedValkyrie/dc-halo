#!/usr/bin/env python3
r"""The Halo 2 Spartan as the male players' body on a Halo 2 arena (#558): a match body next to the female one (spartan_f.bin), drawn only on a Halo 2 arena.

Halo: DCE DEPARTURE (Halo 2 asset; decided 2026-12-11): on a Halo 2 arena every male match player (the bots and the roster's other players) draws the Halo 2 Chief
instead of the Halo CE cyborg; a female player keeps spartan_f.bin, and the far figure (models_x.pak XFAR) stays the Halo CE one. The body is the same build as the
campaign's MASTER CHIEF = HALO 2 row (h2_chief.alt_item): Halo 2's level 3 with the top level's visor and the black backing behind it (819 triangles) and level 2 as the
far geometry (378), the fingers baked into the grip, bent onto the Halo CE cyborg's 19 nodes (h2_chief.to_cyborg), so every Halo CE clip, seat and death plays on it.

Colour follows the Halo CE body in a match (mp_cc.py, OpenCE game_engine.c:7319-7346: one colour a player, in every change colour): the base map is the armour UNTINTED
(the colour mask's areas at NEUTRAL), and the colour mask (masterchief_cc: red primary, green secondary, both take the player's one colour) is fitted to the vertices
into the pad byte, shader flag SHADER_CC, change colour index 0 (level.c cc_part_vertices multiplies the lit vertex colour by lerp(1, colour, mask)). VRAM: one 256 px
VQ map for every player; the visor has no reflection pass (no sphere map; its amber is painted into the base map).

The host folder gains, and the Halo CE map in the same folder ignores (level.c mp_h2body_load reads it only on a Halo 2 arena):
  spartan_h2.bin   one DCMD (version 2): geometry 0 the near body (lod0), geometry 1 the far one (lod1), the cyborg's markers and tier head
  bitmaps.pak      + BODY_BITMAP_TAG, data index 0: the untinted base map
Not a step of its own: mp_h2_assets.py add_models / add_bitmaps call add_models / add_bitmaps here, after the arms. Idempotent.
  python tools/assets/mp_h2_body.py --map bloodgulch [--plan]"""
import json
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

ROOT = HERE.parents[1]
BODY_FILE = "spartan_h2.bin"
BODY_BITMAP_TAG = 0x00F9FD00   # h2_weapon_model.BITMAP_TAG_BASE + 0xFD00 (the gun icons are 0xFE00, the arms 0xFF00); src/level.c H2_BODY_BITMAP_TAG
NEUTRAL = np.array([0.62, 0.62, 0.62], np.float32)   # the colour mask's areas, untinted: x 1.5 in armour_diffuse, about the unmasked armour's brightness


def _cyborg(host: str) -> bytes:
    """the host's own Halo CE cyborg row (its node table, markers and tier head are the body's)"""
    import h2_chief as hc
    return hc.cyborg_blob(ROOT / "assets_build", host)


def build(mp, cyborg: bytes):
    """-> (DCMD blob, base map PIL image, report)"""
    import convert_models as cm
    import env_reflect as er
    import h2_chief as hc
    import outpost_mark_vi_f as mk6
    from PIL import Image
    _count, _parents, W1, node_bytes, markers, head = hc.cyborg_skeleton(cyborg)
    chief = hc.model_levels(mp, hc.CHIEF)
    names = [nd["name"] for nd in chief["nodes"]]
    W2 = hc.bind_worlds(chief["nodes"])
    tiers = hc.play_tiers(mp)
    near = hc.to_cyborg(tiers["performance"], names, W2, W1)
    far = hc.to_cyborg(tiers["far"], names, W2, W1)
    top = chief["levels"][-1]
    visor_uvs = top["uvs"][top["triangles"][top["materials"] == 2]]
    diffuse, _alpha = mk6.armour_diffuse(mp, NEUTRAL, NEUTRAL, visor_uvs)
    base = diffuse.resize((256, 256), Image.LANCZOS)
    cc = np.asarray(mp.bitmap(hc.CC_MASK).convert("RGB")).astype(np.float32) / 255.0
    mask = np.rint(np.clip(cc[..., 0] + cc[..., 1], 0.0, 1.0) * 255).astype(np.uint8)   # primary and secondary both take the player's one colour
    all_uv = np.concatenate([near["uvs"], far["uvs"]])
    us = max(1.0, float(np.ceil(np.abs(all_uv[:, 0]).max())))
    vs = max(1.0, float(np.ceil(np.abs(all_uv[:, 1]).max())))
    model = hc.Model(cm, er, node_bytes, _count, us, vs)
    sh = model.shader(BODY_BITMAP_TAG)
    report = {}
    geoms = []
    for name, level in (("near", near), ("far", far)):
        n0, n1, w16, _ = hc.two_bones(level["bones"], level["weights"])
        tris = np.asarray(level["triangles"])
        uv = np.asarray(level["uvs"], np.float64)
        pad = er.fit_vertex_mask(mask, uv, tris)
        first = len(model.parts)
        model.part(sh, hc.vout(cm, level["positions"], level["normals"], uv, n0, n1, w16, us, vs, pad), tris)
        geoms.append((first, 1))
        report[name] = dict(vertices=int(len(level["positions"])), triangles=int(len(tris)), masked_vertices=int((pad > 127).sum()))
    blob = bytearray(model.blob(geoms, tiers=[(0, 0, -1)], lods=(0, 1), markers=markers, tier_head=head))
    import struct
    sh_off = struct.unpack_from("<9I", blob, 36)[4]
    struct.pack_into("<I", blob, sh_off + sh * 16 + 12, cm.SHADER_CC)   # change colour index 0 (bits 16..17)
    report["bytes"] = len(blob)
    return bytes(blob), base, report


def _arena_map(host: str):
    import mp_h2_assets
    found = mp_h2_assets.active(host)
    return found[1] if found else None


def add_models(host: str, plan: bool = False):
    path = _arena_map(host)
    if not path:
        return None
    import h2map
    import h2_weapon_model as wm
    blob, _base, report = build(h2map.H2Map(path), _cyborg(host))
    wm.check(blob)
    if not plan:
        (ROOT / "assets_build" / host / BODY_FILE).write_bytes(blob)
        (ROOT / "assets_build" / host / "spartan_h2.json").write_text(json.dumps(report, indent=1), encoding="utf-8")
    print(f"mp_h2_body {host}: near {report['near']['vertices']} v / {report['near']['triangles']} t, far {report['far']['vertices']} v / {report['far']['triangles']} t, "
          f"{report['bytes']} B")
    return report


def add_bitmaps(host: str, plan: bool = False):
    path = _arena_map(host)
    if not path:
        return None
    import h2map
    import convert_bitmaps as cbm
    import h2_chief as hc
    _blob, base, _report = build(h2map.H2Map(path), _cyborg(host))
    rows = [(0,) + hc.encode_vq_small(cbm, base)]
    pak = ROOT / "assets_build" / host / "bitmaps.pak"
    data = pak.read_bytes()
    out = bytes(cbm.replace_tag_entries(data, BODY_BITMAP_TAG, rows))
    if not plan:
        pak.write_bytes(out)
    print(f"mp_h2_body {host}: base map {len(rows[0][-1])} B; bitmaps.pak +{len(out) - len(data)} B")
    return dict(texture_bytes=len(rows[0][-1]), pak_growth=len(out) - len(data))


if __name__ == "__main__":
    host = sys.argv[sys.argv.index("--map") + 1]
    add_models(host, "--plan" in sys.argv)
    add_bitmaps(host, "--plan" in sys.argv)
