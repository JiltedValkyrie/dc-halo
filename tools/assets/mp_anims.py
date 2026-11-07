#!/usr/bin/env python3
"""MULTIPLAYER anims step (F15; docs/archive/multiplayer/MP_PORT_PLAN.md section 13): convert_anims.py for a multiplayer map, plus the match's player unit.

  python tools/assets/mp_anims.py --map hangemhigh [convert_anims.py arguments]    (build_map.steps: the MP maps' "anims" step)

The match's player unit is matg `multiplayer information` unit (OpenCE game/players.c:1448-1454 player_spawn: game_engine_running -> multiplayer_information[0].unit,
else player_information.player_unit): characters\\cyborg_mp\\cyborg_mp on Blood Gulch and Hang 'Em High, whose model is the cyborg mode and whose graph is the
cyborg antr. convert_anims.py pairs a model with its graph only through the biped palette, BIPEDS and the actor palette; Hang 'Em High's biped palette is empty,
so its anims.pak had the cyborg graph but no rig map (DCAR) for the model, and the human's body and the bots (actor_body = cyborg_mp, export_weapons.mp_bot_rows)
had no rig (MP bake 2026-11-03: build_map's player body check stopped the bake). This step runs convert_anims.main with that one pair added to its first pairing
pass (placed_biped_graphs, setdefault), so a model the palette already pairs keeps its graph (Blood Gulch: 151 -> 160, unchanged).

A separate module, not an edit of convert_anims.py (Lead call 2026-11-03): convert_anims.py is a gallery input (verify_build_inputs GALLERY_SOURCES), and the
campaign tool stays byte-untouched. A solo scenario adds nothing (mp_player_unit_pairs returns {}); the campaign maps never run this step."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_anims  # noqa: E402
import halotags as ht  # noqa: E402

SCENARIO_MULTIPLAYER = 1   # scenario `type`: singleplayer 0, multiplayer 1, user interface 2 (export_weapons.SCENARIO_MULTIPLAYER)


def mp_player_unit_pairs(m, scn):
    """{model tag: graph tag} of the match's player unit (OpenCE game/players.c:1448-1454), {} for a solo scenario or a map without the unit."""
    kind = scn["type"]
    if isinstance(kind, str):
        _, _, f = scn.f["type"]
        kind = ht.schema().defs[f["type"]]["options"].index(kind)
    if kind != SCENARIO_MULTIPLAYER:
        return {}
    matg = m.find("matg")
    info = matg[0].node["multiplayer information"] if matg else []
    unit = info[0]["unit"] if len(info) and info[0]["unit"] else None
    o = unit.tag.node if unit else None
    if not o or not o["model"] or not o["animation graph"]:
        return {}
    return {o["model"].tag.index: o["animation graph"].tag.index}


def with_pairs(extra, base):
    """placed_biped_graphs `base` with the `extra` pairs added (setdefault: the palette's own pair wins)."""
    def placed(scn):
        pairs = base(scn)
        for model_tag, graph_tag in extra.items():
            pairs.setdefault(model_tag, graph_tag)
        return pairs
    return placed


def main(argv):
    name = argv[argv.index("--map") + 1]
    m = ht.load_map(name)
    extra = mp_player_unit_pairs(m, m.find("scnr")[0].node)
    base = convert_anims.placed_biped_graphs
    convert_anims.placed_biped_graphs = with_pairs(extra, base)
    try:
        convert_anims.main(argv)
    finally:
        convert_anims.placed_biped_graphs = base
    print(f"mp_anims: {name}: player unit pair {extra or 'none'}")


if __name__ == "__main__":
    main(sys.argv[1:])
