#!/usr/bin/env python3
r"""MULTIPLAYER team colours, bake half (F15.c, Lead ruling 2026-11-03 "Option B"): the Spartan's armour takes the match colour from a per vertex mask.

OpenCE game/game_engine.c:7319-7346 game_engine_player_get_change_color: Team games red (team 0) / blue (team 1), free for all the profile colour; players.c
puts it in the unit's change colours, and rasterizer_xbox_models.c:1994-2016 multiplies the soso's base map by change colour [source - 1] where the
multipurpose map masks it (BLUE, the channel convert_bitmaps.py's Chief tint reads). The campaign bakes the Chief's olive INTO the armour base map
(convert_bitmaps.py TINT, his tag colour); a match needs every colour, so on an MP map:
  models   characters\cyborg\cyborg joins the step 1 change colour models (convert_models.py CC_VERTEX_MODELS): the multipurpose BLUE fitted to the
           vertices into the pad byte, shader flag SHADER_CC (level.c cc_colour_prepare / cc_part_vertices multiply the lit vertex colour by
           lerp(1, colour, mask)), and leaves step 2 (CC_BITMAP_MODELS: tinted copies of the base map, VRAM) for the cyborg.
  bitmaps  the third person armour base map is NOT tinted (convert_bitmaps.py tint_table without it). The first person arms keep the olive (their own base
           map, viewmodel draw: owed, HYPOTHESIS that a match shows them in the profile colour).
Cost: VRAM 0 (no texture), RAM 0 (the pad byte exists), CPU about one multiply per masked vertex. The plate edge is softer than the texture mask (the
vertex fit): Cortana judges it at 640x480 after the bake. The campaign tools stay byte-untouched; only the MP maps' models / bitmaps steps run this
(mp_models.py, mp_bitmaps.py)."""

MP_CC_VERTEX_MODELS = ("characters\\cyborg\\cyborg",)   # the match player's model (cyborg_mp's mode tag), the bots' too
FP_MARK = "\\fp\\"


def patch_models(cm):
    """convert_models module `cm`: the cyborg in step 1 (its default `models` list), out of step 2. Returns the undo function."""
    orig_src, orig_bitmap = cm.cc_vertex_source, cm.CC_BITMAP_MODELS
    vertex = tuple(cm.CC_VERTEX_MODELS) + tuple(p for p in MP_CC_VERTEX_MODELS if p not in cm.CC_VERTEX_MODELS)

    def cc_vertex_source(shader, model_path, models=None):
        return orig_src(shader, model_path, vertex if models is None else models)

    cm.cc_vertex_source = cc_vertex_source
    cm.CC_BITMAP_MODELS = tuple(p for p in orig_bitmap if p not in MP_CC_VERTEX_MODELS)

    def undo():
        cm.cc_vertex_source, cm.CC_BITMAP_MODELS = orig_src, orig_bitmap
    return undo


def keep_fp_tint(table, path_of):
    """tint_table's {base map tag: (mask, colour)} without the third person armour: only the first person arms keep the olive."""
    return {base: v for base, v in table.items() if FP_MARK in path_of(base)}


def patch_bitmaps(cb):
    """convert_bitmaps module `cb`: tint_table keeps only the first person arms. Returns the undo function."""
    orig = cb.tint_table

    def tint_table(m):
        return keep_fp_tint(orig(m), lambda t: m.tags[t].path)

    cb.tint_table = tint_table

    def undo():
        cb.tint_table = orig
    return undo
