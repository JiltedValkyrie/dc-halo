#!/usr/bin/env python3
r"""The Halo 2 first-person arms on a multiplayer map that hosts a Halo 2 arena (#h2-arms): a second hands model next to the Halo CE one, drawn only on the Halo 2 arenas.

Halo: DCE DEPARTURE (decided 2026-12-10, look approved the same day): on a Halo 2 arena the first-person hands are Halo 2's own arms (objects\characters\masterchief\fp\fp),
cut to about the Halo CE hands' vertex count (h2_arms_cut.py) with their colour map baked with the Chief's relief and sheen (arms_sheen.py). Their rig is the Halo CE hands'
(37 nodes, same order and bind: h2_fp_anims.bind_check), so every gun's hands node map (anims.pak ARMS_KEY | the gun's first person model tag) drives them unchanged.

The host folder (hangemhigh, bloodgulch) gains, and the Halo CE map in the same folder ignores:
  models.pak   + ARMS_MODEL_TAG: the cut arms, one part, one shader naming ARMS_BITMAP_TAG
  bitmaps.pak  + ARMS_BITMAP_TAG: one 256 px VQ map per match colour, data index = the colour's row (COLOURS): rows 0..17 the profile colours, 18 team red, 19 team blue
The colour follows OpenCE: game_engine.c:7319-7346 game_engine_player_get_change_color gives a player ONE colour (team red / blue, else the profile colour) and players.c puts it in
every change colour, so the arms' colour mask (fp_arms_cc: red primary, green secondary) takes that one colour in both channels, as the body does (mp_cc.py). The runtime
(level.c #h2-arms) draws the row of the local player's colour; only that map is uploaded. The arena list is mp_maps.MP_H2_HOSTED (the runtime: a map with its own .h2bm).

Not a step of its own: mp_h2_assets.py add_models / add_bitmaps call add_models / add_bitmaps here, after the guns. Idempotent (the rows are replaced)."""
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

ROOT = HERE.parents[1]
FP_ARMS = "objects\\characters\\masterchief\\fp\\fp"
ARMS_MODEL_TAG = 0x00F8FF00    # h2_weapon_model.MODEL_TAG_BASE + 0xFF00: far above the guns' 2 x weapon number; src/level.c H2_ARMS_MODEL_TAG
ARMS_BITMAP_TAG = 0x00F9FF00   # h2_weapon_model.BITMAP_TAG_BASE + 0xFF00; src/level.c H2_ARMS_BITMAP_TAG
TEAM_RED_ROW, TEAM_BLUE_ROW = 18, 19   # src/level.c h2_arms_row


def colours():
    """[(row, rgb 0..1)]: src/mp_colours.h mp_profile_colours (18), then team red (1, 0, 0) and team blue (0, 0, 1) (cseries.c:171-215 global_real_rgb_red / blue)."""
    text = (ROOT / "src" / "mp_colours.h").read_text(encoding="utf-8")
    body = text[text.index("mp_profile_colours[MP_PROFILE_COLOURS] = {") + 42:]
    body = body[:body.index("};")]
    rows = [int(x.strip().rstrip("u"), 16) for x in body.replace("\n", " ").split(",") if x.strip()]
    if len(rows) != 18:
        raise ValueError(f"mp_colours.h: {len(rows)} profile colours, not 18")
    out = [(r, np.array([(c >> 16) & 255, (c >> 8) & 255, c & 255], np.float32) / 255.0) for r, c in enumerate(rows)]
    return out + [(TEAM_RED_ROW, np.array([1, 0, 0], np.float32)), (TEAM_BLUE_ROW, np.array([0, 0, 1], np.float32))]


def model_blob(mp) -> tuple:
    """(the DCMD row of the cut arms, report)"""
    import convert_models as cm
    import h2_chief as hc
    import h2_arms_cut as ac
    rm = mp.render_model(FP_ARMS)
    level = dict(sections=[{k: (np.asarray(v) if k in ac.PER_VERTEX + ("triangles", "materials") else v) for k, v in s.items()} for s in rm["sections"]])
    cut, report = ac.cut(level)
    pos = np.vstack([s["positions"] for s in cut["sections"]]).astype(np.float64)
    nrm = np.vstack([s["normals"] for s in cut["sections"]]).astype(np.float64)
    uv = np.vstack([s["uvs"] for s in cut["sections"]]).astype(np.float64)
    bones = np.vstack([np.asarray(s["bones"]).reshape(len(s["positions"]), -1) for s in cut["sections"]])
    weights = np.vstack([np.asarray(s["weights"], np.float64).reshape(len(s["positions"]), -1) for s in cut["sections"]])
    base, tris = 0, []
    for s in cut["sections"]:
        tris.append(np.asarray(s["triangles"]).reshape(-1, 3) + base)
        base += len(s["positions"])
    tris = np.vstack(tris)
    us = max(1.0, float(np.ceil(np.abs(uv[:, 0]).max())))
    vs = max(1.0, float(np.ceil(np.abs(uv[:, 1]).max())))
    model = hc.Model(cm, None, hc.node_rows(rm["nodes"]), len(rm["nodes"]), us, vs)
    sh = model.shader(ARMS_BITMAP_TAG)
    n0, n1, w16, _ = hc.two_bones(bones, weights)
    model.part(sh, hc.vout(cm, pos, nrm, uv, n0, n1, w16, us, vs), tris)
    blob = bytes(model.blob(len(model.parts)))
    report.update(model_bytes=len(blob), nodes=len(rm["nodes"]))
    return blob, report


def bitmap_rows(mp) -> list:
    """bitmaps.pak rows of ARMS_BITMAP_TAG: (data index = colour row, VQ entry fields ...)"""
    import convert_bitmaps as cbm
    import h2_chief as hc
    import arms_sheen
    rows = []
    for row, rgb in colours():
        img, _alpha = arms_sheen.arms_diffuse(mp, rgb, rgb)
        rows.append((row,) + hc.encode_vq_small(cbm, img))
    return rows


ROW_ARMS = 256        # build_gallery ROW_ARMS (level.c GALLERY_ROW_ARMS)
CATALOG_ARMS = 0xFFFF  # a hidden row: the viewer never lists it


def gallery_item(mp=None):
    """The gallery.pak row of the arms everywhere but a Halo 2 arena (SETTINGS > MASTER CHIEF = HALO 2: the campaign and an offline Halo CE match, never FIREFIGHT / OUTPOST;
    level.c alt_arms_prepare): the cut arms, their map in the campaign Chief's colours (FOREST, data index 0) and one copy per match colour at
    CC_COPY_DATA_INDEX + row (rows as COLOURS). -> build_gallery item (entry, map name, model tag, DCMD blob, stats, maps, upgrades)."""
    import convert_bitmaps as cbm
    import h2_chief as hc
    import arms_sheen
    mp = mp or hc.open_maps()
    blob, report = model_blob(mp)
    img, _alpha = arms_sheen.arms_diffuse(mp)
    maps = {ARMS_BITMAP_TAG: (ARMS_BITMAP_TAG,) + hc.encode_vq_small(cbm, img) + (None,)}
    copies = {}
    for row, rgb in colours():
        img, _alpha = arms_sheen.arms_diffuse(mp, rgb, rgb)
        copies[(ARMS_BITMAP_TAG, row)] = (ARMS_BITMAP_TAG,) + hc.encode_vq_small(cbm, img) + (None,)
    stats = dict(triangles=report["triangles"][1], vertices=report["vertices"][1], row_flags=4 | ROW_ARMS, anims=[], name=FP_ARMS, copies=copies)
    entry = dict(index=CATALOG_ARMS, tab="HEROES", sub=0, label="HALO 2 ARMS", tag=FP_ARMS, alt=None, maps=0, h2=True, hidden=True)
    return (entry, "a10", ARMS_MODEL_TAG, blob, stats, maps, {})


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
    pak = ROOT / "assets_build" / host / "models.pak"
    data = pak.read_bytes()
    blob, report = model_blob(h2map.H2Map(path))
    wm.check(blob)
    out = wm.add_model_blob(data, ARMS_MODEL_TAG, blob)
    if not plan:
        pak.write_bytes(out)
    print(f"h2_arms {host}: arms {report['vertices'][1]} v / {report['triangles'][1]} t, {report['model_bytes']} B; models.pak +{len(out) - len(data)} B")
    return report


def add_bitmaps(host: str, plan: bool = False):
    path = _arena_map(host)
    if not path:
        return None
    import h2map
    import convert_bitmaps as cbm
    pak = ROOT / "assets_build" / host / "bitmaps.pak"
    data = pak.read_bytes()
    rows = bitmap_rows(h2map.H2Map(path))
    out = bytes(cbm.replace_tag_entries(data, ARMS_BITMAP_TAG, rows))
    if not plan:
        pak.write_bytes(out)
    sizes = sorted({len(r[-1]) for r in rows})
    print(f"h2_arms {host}: {len(rows)} colour maps, {sizes[0]}..{sizes[-1]} B each; bitmaps.pak +{len(out) - len(data)} B")
    return dict(maps=len(rows), bytes_each=sizes, pak_growth=len(out) - len(data))


if __name__ == "__main__":
    host = sys.argv[sys.argv.index("--map") + 1]
    add_models(host, "--plan" in sys.argv)
    add_bitmaps(host, "--plan" in sys.argv)
