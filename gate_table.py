import json, sys, types
from pathlib import Path
import numpy as np
REPO = Path(r"D:\Workspace-Claude\dc-homebrew\dc-halo")
sys.path.insert(0, str(REPO / "tools" / "assets"))
import halotags as ht, convert_bitmaps as cb, texture_audit as ta, build_map as bm
name = sys.argv[1]
shim = types.SimpleNamespace(**{k: getattr(ht, k) for k in dir(ht) if not k.startswith("__")}); shim.ROOT = Path(r"D:\dc-halo-tmp\powervr\bake") / name
cb.ht = shim
rows = []
orig = cb.convert_tag
pak = (REPO / "assets_build" / name / "bitmaps.pak").read_bytes(); ents = ta.pak_entries(pak)
targets = {ti for (ti, di), e in ents.items() if di == 0 and e["fmt"] == 2 and (e["flags"] & cb.F_VQ)}
def w(m, tag, cc=None):
    if cc is not None or tag.index not in targets: return {"tag": tag.index, "name": tag.path, "skipped": True}, []
    cb.DITHER_BLENDED = False
    info, e = orig(m, tag, cc)
    ee = e[0]; side = ee[3]
    src = np.asarray(cb.mip_chain(ee[9], side, None)[0]).astype(np.uint8); a = src[..., 3]
    sm = cb.smooth_mask(src); vis = a >= 16
    rows.append(dict(map=name, tag=tag.index, path=tag.path, side=side, between=float(((a >= 8) & (a <= 247)).mean()), clear=float((a < 8).mean()), opaque=float((a > 247).mean()),
                     smooth_vis=float((sm & vis).mean()), smooth_vis_of_vis=float((sm & vis).sum() / max(vis.sum(), 1)), cat=info["data"][0].get("cat"), nlev=int(len(np.unique(a >> 4)))))
    return info, e
cb.convert_tag = w
cb.main(["--map", name] + (["--vehicle-lod"] if bm.has_vehicles(name) else []))
json.dump(rows, open(rf"D:\dc-halo-tmp\powervr\gate_{name}.json", "w"), indent=1)
