#!/usr/bin/env python3
"""MULTIPLAYER bitmaps step (F15.c team colours, Option B): convert_bitmaps.py for a multiplayer map with the third person armour base map untinted
(mp_cc.patch_bitmaps: the match colour comes from the vertex mask at run time, level.c cc_colour_prepare).

  python tools/assets/mp_bitmaps.py --map bloodgulch [convert_bitmaps.py arguments]    (build_map.steps: the MP maps' "bitmaps" step)

A separate module, as mp_anims.py: convert_bitmaps.py is a gallery input (verify_build_inputs GALLERY_SOURCES) and stays byte-untouched; the campaign maps
never run this step."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_bitmaps  # noqa: E402
import mp_cc  # noqa: E402

from PIL import Image  # noqa: E402

# F-MP-BLENDED-GROUND (Lead 2026-11-04, her Battle Creek grass): a blended shader environment's base map (beavercreek ground 1712, sidewinder cliff 1733 and
# ground 1738; bloodgulch ground 1780 is already RGB565 flat) keeps its ALPHA (OpenCE rasterizer_xbox_environment.c:1627-1629: the blend reads it) but PIL premultiplies
# RGBA before it resizes, so every alpha < 0.25 texel (4.4 % of 1712) pulled its neighbours dark in the 4444 mips: the dark spots. straight_resize resizes the
# colour as RGB and the alpha as its own channel (nothing premultiplied); format, side and VQ byte count are unchanged (0 RAM / VRAM / AICA / disc). MP maps only.
# WIDENED (Lead 2026-11-04, executive): every shader environment base map of the map, normal ones too (b30 metal strips 8-16 % alpha < 0.25 and the like):
# the same resize, alpha untouched. A texture with no alpha hole comes out byte for byte as before (test), one already RGB565 flat (opaque_runtime table) too.


def straight_resize(img, size, resample):
    """`img` at `size` with the colour resized un-premultiplied and the alpha resized on its own."""
    if img.mode != "RGBA":
        return img.resize(size, resample)
    out = img.convert("RGB").resize(size, resample)
    out.putalpha(img.getchannel("A").resize(size, resample))
    return out


def straight_mip_chain(img, side, height=None):
    """convert_bitmaps.mip_chain (largest first, a rectangle is one level) with straight_resize at every step."""
    size = (side, height or side)
    levels = [straight_resize(img, size, Image.LANCZOS) if img.size != size else img]
    s = side
    while s > 1 and height is None:
        s //= 2
        levels.append(straight_resize(levels[-1], (s, s), Image.BOX))
    return levels


def senv_bases(m):
    """Bitmap tag indices that are the base map of any shader environment (normal, blended, blended base specular) of map `m`."""
    out = set()
    for t in m.find("senv"):
        n = t.node
        if n["base map"] and n["base map"].tag:
            out.add(n["base map"].tag.index)
    return out


def patch_senv_straight(cb):
    """convert_bitmaps module `cb`: convert_tag marks a senv base map, and mip_chain resizes that one un-premultiplied. Returns the undo function."""
    orig_tag, orig_chain = cb.convert_tag, cb.mip_chain
    state = {"on": False, "map": None, "tags": frozenset()}

    def convert_tag(m, tag, *args, **kw):
        if state["map"] is not m:
            state["map"], state["tags"] = m, frozenset(senv_bases(m))
        state["on"] = tag.index in state["tags"]
        try:
            return orig_tag(m, tag, *args, **kw)
        finally:
            state["on"] = False

    def mip_chain(img, side, height=None):
        return straight_mip_chain(img, side, height) if state["on"] else orig_chain(img, side, height)

    cb.convert_tag, cb.mip_chain = convert_tag, mip_chain

    def undo():
        cb.convert_tag, cb.mip_chain = orig_tag, orig_chain
    return undo


def main(argv):
    undo_cc = mp_cc.patch_bitmaps(convert_bitmaps)
    undo_blend = patch_senv_straight(convert_bitmaps)
    try:
        convert_bitmaps.main(argv)
    finally:
        undo_blend()
        undo_cc()
    if "--map" in argv:
        import mp_h2_assets   # the Halo 2 gun's textures (#530), on the maps that host a Halo 2 arena
        mp_h2_assets.add_bitmaps(argv[argv.index("--map") + 1])


if __name__ == "__main__":
    main(sys.argv[1:])
