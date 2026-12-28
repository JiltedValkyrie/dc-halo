#!/usr/bin/env python3
"""MULTIPLAYER models step: convert_models.py for a multiplayer map, then the female Spartan (mp_spartan_f.py: assets_build/<map>/spartan_f.bin from the
map's baked cyborg, read by level.c mp_female_load in the MP ELF only).

  python tools/assets/mp_models.py --map bloodgulch [convert_models.py arguments]    (build_map.steps: the MP maps' "models" step)

spartan_f.bin is cut from this step's models.pak, so it is made in the same step (a later `--only models` keeps them together). A separate module, as
mp_anims.py: convert_models.py is a gallery input (verify_build_inputs GALLERY_SOURCES) and the campaign maps never run this step. The XFAR Spartan row (mp_xfar.py:
the cyborg's hand cut far figure, a models_x.pak row the match reads, level.c sxfar_load_meshes) is added after it."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_models  # noqa: E402
import mp_cc  # noqa: E402
import mp_cut  # noqa: E402
import mp_spartan_f  # noqa: E402
import mp_xfar  # noqa: E402


PC_XFAR_MAPS = frozenset(("dangercanyon", "deathisland", "gephyrophobia", "icefields", "infinity", "timberland"))


def main(argv):
    name = argv[argv.index("--map") + 1]
    undo = mp_cc.patch_models(convert_models)   # F15.c team colours (Option B): the cyborg's armour mask in the vertex pad byte (mp_cc.py)
    mp_cut.patch_models(convert_models, name)   # the scenery of the maps in mp_cut.CUTS, cut
    convert_models.XFAR_MP_TREES = True   # 11-04 order: no cross-quads in a match; a far tree / plant is the XFAR QEM cut in models_x.pak (convert_models.xfar_mp_tree)
    convert_models.XFAR_MP_PC = name in PC_XFAR_MAPS
    try:
        convert_models.main(argv)
    finally:
        convert_models.XFAR_MP_PC = False
        convert_models.XFAR_MP_TREES = False
        undo()
    mp_spartan_f.add_row(name)
    mp_xfar.add_rows(name)
    import mp_h2_assets   # the Halo 2 gun's two model rows (#530), on the maps that host a Halo 2 arena
    mp_h2_assets.add_models(name)


if __name__ == "__main__":
    main(sys.argv[1:])
