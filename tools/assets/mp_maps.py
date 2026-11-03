"""MULTIPLAYER map set (docs/archive/multiplayer/MP_PORT_PLAN.md S4; tracker F15): the disc 3 maps and what their bake adds to the alpha-map pipeline.

The maps are CE multiplayer scenarios on her ISO (Scholar's picks, Lead ratified 2026-11-02; MP_DISC3_MAP_PICKS.md). They build through build_map.steps
like an alpha map (no campaign module: no scripts, no AI encounters) plus two MP steps:
  - netgame: tools/assets/export_netgame.py -> <map>/mpgame.bin (starts, netgame flags, equipment, item collections);
  - mp-nav:  tools/assets/mp_nav_bake.py --map -> <map>/mpnav.bin (bot waypoints over the map's collision BSP, after collision and netgame).
A hosted Halo 2 map (MP_H2_HOSTED: MIDSHIP in hangemhigh, her pick; Halo: DCE DEPARTURE) adds to its host:
  - netgame-<h2>: tools/assets/export_netgame_h2.py -> <host>/mpgame_<h2>.bin (the H2 scnr rows, Scholar's weapon swap onto the host's CE tags);
  - mp-nav-<h2>:  tools/assets/mp_nav_bake.py --map <host> --arena <h2> -> <host>/mpnav_<h2>.bin (over assets_build/h2/<h2>/<h2>.dcc, convert_h2bsp.py);
  the BSP files themselves are staged as FIREFIGHT's Halo 2 arenas are (stage_h2_arena.py), S5b with the level's MP map table (S7).
BODY ALIAS (S5, CODED): in a game engine the player unit is matg `multiplayer information` unit, characters\\cyborg_mp\\cyborg_mp on both CE maps (CONFIRMED,
  ISO 2026-11-03; OpenCE game/players.c:1357 player_spawn); export_weapons.mp_player_body adds its body to a multiplayer scenario's weapons.bin (a solo
  scenario: nothing, byte for byte). Its collision model is the cyborg's (same 75 / 75 vitality).
Not here yet, and why:
  - BOT FIRE ROW (S5 + export_weapons): an MP scenario has no character actor palette (Blood Gulch: vehicle gunner / pilot rows only), so
    weapons.bin has no actor variant row a bot can fire with. The plan: copy the firing / perception numbers of BOT_ACTV_SOURCE from that map's
    weapons.json into an MP variant row at bake time. Tag indices are map-local (unit, weapon, actv), so the copy is by values, re-pointed at the MP
    map's own cyborg unit and weapons; it needs export_weapons' row layout (VARIANT / aifire / percep) and lands with S5 when the level reads it.
Disc 3 staging: tools/stage_discs.py (DISC_MP, these folders + the root files every disc takes + MP.BIN)."""

DISC_MP = 3
MP_MAPS = {"bloodgulch": DISC_MP, "hangemhigh": DISC_MP}   # map name (her ISO maps/<name>.map) -> disc; the folder is the name
BODY_PATHS = ("characters\\cyborg_mp\\cyborg_mp", "characters\\cyborg\\cyborg")   # the MP player unit (matg multiplayer information, CONFIRMED) first, the campaign Chief's second
MP_H2_HOSTED = {"midship": "hangemhigh"}   # Halo 2 map -> its CE host folder (Scholar 2026-11-02, plan section 1)
BOT_ACTV_SOURCE = ("b30", "marine_armored")   # the map and the actv path part whose firing / perception numbers a bot's row copies (plan section 5)
MP_STEPS = ("netgame", "mp-nav")


def mp_step_commands(name, tools="tools/assets/"):
    """{step: argv after the python executable} of the MP steps of map `name` (a host also gets its hosted Halo 2 maps' steps)."""
    steps = {
        "netgame": [tools + "export_netgame.py", name, f"assets_build/{name}/mpgame.bin"],
        "mp-nav": [tools + "mp_nav_bake.py", "--map", name],
    }
    for h2, host in MP_H2_HOSTED.items():
        if host == name:
            steps[f"netgame-{h2}"] = [tools + "export_netgame_h2.py", h2, f"assets_build/{name}/mpgame_{h2}.bin"]
            steps[f"mp-nav-{h2}"] = [tools + "mp_nav_bake.py", "--map", name, "--arena", h2]
    return steps
