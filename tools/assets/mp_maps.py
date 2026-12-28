"""MULTIPLAYER map set (docs/archive/multiplayer/MP_PORT_PLAN.md S4; tracker F15): the disc 3 maps and what their bake adds to the alpha-map pipeline.

The maps are CE multiplayer scenarios on her ISO (Scholar's picks, Lead ratified 2026-11-02; MP_DISC3_MAP_PICKS.md). They build through build_map.steps
like an alpha map (no campaign module: no scripts, no AI encounters) plus two MP steps:
  - netgame: tools/assets/export_netgame.py -> <map>/mpgame.bin (starts, netgame flags, equipment, item collections);
  - mp-nav:  tools/assets/mp_nav_bake.py --map -> <map>/mpnav.bin (bot waypoints over the map's collision BSP, after collision and netgame).
A hosted Halo 2 map (MP_H2_HOSTED: MIDSHIP in hangemhigh, ; Halo: DCE DEPARTURE) adds to its host:
  - netgame-<h2>: tools/assets/export_netgame_h2.py -> <host>/mpgame_<h2>.bin (the H2 scnr rows, Scholar's weapon swap onto the host's CE tags);
  - mp-nav-<h2>:  tools/assets/mp_nav_bake.py --map <host> --arena <h2> -> <host>/mpnav_<h2>.bin (over assets_build/h2/<h2>/<h2>.dcc, convert_h2bsp.py);
  the BSP files themselves are staged as FIREFIGHT's Halo 2 arenas are (stage_h2_arena.py), S5b with the level's MP map table (S7).
BODY ALIAS (S5, CODED): in a game engine the player unit is matg `multiplayer information` unit, characters\\cyborg_mp\\cyborg_mp on both CE maps (CONFIRMED,
  ISO 2026-11-03; OpenCE game/players.c:1363 player_spawn); export_weapons.mp_player_body adds its body to a multiplayer scenario's weapons.bin (a solo
  scenario: nothing, byte for byte). Its collision model is the cyborg's (same 75 / 75 vitality).
Bot fire (B7, RULED 2026-11-03 Lead): no actor variant row and no copy of a campaign actv. A bot fires like the player (the weapon tag's trigger, damage
  1.0) through mp_fire_as_actor (level.c, S5b); its rounds / reload are src/mp_bot_gun.h. Bot ACTOR (Lead ruling 2026-11-03 "A1 as data"): export_weapons
  adds one synthetic variant row (tag 0, index 0: cyborg_mp body 75 / 75, marine kind, no trigger) to a multiplayer scenario's weapons.bin (+444 B on
  bloodgulch and hangemhigh); the level links each bot actor to it (gameplay_set_actor_variant(slot, 0)), gameplay.c unchanged.
Disc 3 staging: tools/stage_discs.py (DISC_MP, these folders + the root files every disc takes + MP.BIN)."""

DISC_MP = 3
# Optional Halo CE Retail PC-exclusive multiplayer maps (tools/assets/pc_map.py, HALO_PC_DIR):
# included only when HALO_PC_DIR is configured and has all 6 maps + bitmaps.map + sounds.map.
MP_PC_MAPS = ("dangercanyon", "deathisland", "gephyrophobia", "icefields", "infinity", "timberland")


def pc_maps_installed():
    from pathlib import Path
    import sys
    here = str(Path(__file__).resolve().parent)
    if here not in sys.path:
        sys.path.insert(0, here)
    import pc_map
    return pc_map.pc_maps_installed(required=MP_PC_MAPS)


MP_CE_MAPS = {"beavercreek": DISC_MP, "sidewinder": DISC_MP, "damnation": DISC_MP, "ratrace": DISC_MP, "prisoner": DISC_MP, "hangemhigh": DISC_MP, "chillout": DISC_MP, "carousel": DISC_MP, "boardingaction": DISC_MP, "bloodgulch": DISC_MP, "wizard": DISC_MP, "putput": DISC_MP, "longest": DISC_MP}   # map name (her ISO maps/<name>.map) -> disc; the folder is the name
MP_MAPS = {**MP_CE_MAPS, **({m: DISC_MP for m in MP_PC_MAPS} if pc_maps_installed() else {})}
BODY_PATHS = ("characters\\cyborg_mp\\cyborg_mp", "characters\\cyborg\\cyborg")   # the MP player unit (matg multiplayer information, CONFIRMED) first, the campaign Chief's second
MP_H2_RETAIL = {"midship": "hangemhigh", "lockout": "hangemhigh", "cyclotron": "hangemhigh", "zanzibar": "bloodgulch",
                "foundation": "hangemhigh", "colossus": "hangemhigh", "burial_mounds": "bloodgulch", "ascension": "hangemhigh"}   # Halo 2 map -> its CE host folder (decision 2026-11-02, plan section 1; #541: a map with Warthogs or Ghosts goes to bloodgulch, the folder with those vehicle types, the rest to hangemhigh)
MP_H2_PACK = {"dune": "bloodgulch", "warlock": "hangemhigh", "deltatap": "hangemhigh", "gemini": "hangemhigh", "elongation": "hangemhigh",
              "containment": "bloodgulch", "triplicate": "bloodgulch", "turf": "bloodgulch", "backwash": "hangemhigh"}   # the Map Pack maps (#589): only from the builder's own Map Pack disc (HALO2_MMP_XISO, h2_maps.ensure_pack); same host rule (Relic, Containment, Terminal and Turf place vehicles)
MP_H2_RETAIL2 = {"coagulation": "bloodgulch", "headlong": "bloodgulch", "waterworks": "bloodgulch", "h2_beavercreek": "hangemhigh"}   # #594: four more retail Halo 2 maps, rows 30-33 after the Map Pack (a row number names the same map on every console); always on the disc (HALO2_XISO). Beaver Creek is h2_beavercreek: the CE map holds beavercreek (h2map.FILE_ALIAS)
MP_H2_ALL = {**MP_H2_RETAIL, **MP_H2_PACK, **MP_H2_RETAIL2}   # map.c row order
# hosted Halo 2 arena -> the Halo CE campaign vehicles its spawns get (mp_banshee.py VEHICLES keys, in VEHICLES order; F-MMP-BANSHEE, F-MMP-WRAITH): the host's
# vehicle-imports step copies each once and writes the arena's own vehicle, collision and weapon files
# The Halo 2 gun turret ("h_turret_ap") is read from the arena's own Halo 2 map. Zanzibar places
# no turret where Halo 2 places 2, a departure: 551 KB of video memory free at the end of its
# load, above the 448 KB reserve, but 377 KB once play starts, under it; the turret needs
# 55,298 B more (newest serial log).
MP_VEHICLE_ARENAS = {
    "containment": ("banshee", "h_turret_ap"),
    "triplicate": ("wraith", "h_turret_ap"),
    "coagulation": ("banshee",),
    "headlong": ("banshee", "h_turret_ap"),
    "waterworks": ("banshee", "wraith", "h_turret_ap"),
    "foundation": ("h_turret_ap",),
    "burial_mounds": ("h_turret_ap",),
    "dune": ("h_turret_ap",),
    "deltatap": ("h_turret_ap",),
}
# An arena's Halo 2 vehicle textures (vehicle-imports, mp_banshee.py): a DCBM pak beside the
# host's files, appended to the arena's staged bsp/<arena>.h2bm (build_map.stage_mp_hosted), so
# only that arena's load reads them (src/level.c h2_arena_textures_prepare)
MP_ARENA_TEXTURES = "h2tex_{}.pak"


def _pack_installed(name):
    """True when <name>.map is in a DCE_H2_MAPS folder or export/h2/maps (the h2map.find_map folders; standard library only here)."""
    from pathlib import Path
    import os
    folders = [Path(p) for p in os.environ.get("DCE_H2_MAPS", "").split(os.pathsep) if p] + [Path(__file__).resolve().parents[2] / "export" / "h2" / "maps"]
    return any((d / f"{name}.map").is_file() for d in folders)


MP_H2_HOSTED = {**MP_H2_RETAIL, **{h2: host for h2, host in MP_H2_PACK.items() if _pack_installed(h2)}, **MP_H2_RETAIL2}   # what this build hosts: the retail maps, then each Map Pack map whose .map was extracted (none: the retail set, byte for byte)
# The arenas whose house gate moves: their objects conversion writes <arena>.objects.gate
# (h2_gate.py) and the match reads gate_<arena>.bin (src/level.c mp_gate_load).
MP_H2_GATES = ("zanzibar",)
MP_H2_OBJECTS = ("midship", "lockout", "cyclotron", "zanzibar", "foundation", "colossus", "burial_mounds", "ascension") + tuple(MP_H2_PACK) + tuple(MP_H2_RETAIL2)   # the hosted Halo 2 maps staged as the convert_h2bsp.py --objects variant (placed scenery, machines and crates + their solids, the props cut by h2_level_cut.cut_prop): Midship since #499, every arena since 2026-12-10 (F-H2-PROPS-CUT)
# the hosted Halo 2 maps that place vehicles: <host>/vehicles_<h2>.bin (export_vehicles_h2.py,
# map_mp_t vehicles)
MP_H2_VEHICLES = ("zanzibar", "foundation", "burial_mounds", "dune", "containment", "triplicate",
                  "turf", "coagulation", "headlong", "waterworks", "deltatap")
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
            if h2 in MP_H2_VEHICLES:   # after the host's own vehicles step (it reads the host's vehicles.bin)
                steps[f"vehicles-{h2}"] = [tools + "export_vehicles_h2.py", h2, f"assets_build/{name}/vehicles.bin", f"assets_build/{name}/vehicles_{h2}.bin"]
    if any(MP_H2_ALL.get(h2) == name for h2 in MP_VEHICLE_ARENAS):   # after every vehicles-<h2> step (it rewrites the files they wrote) and every shared-pak step
        steps["vehicle-imports"] = [tools + "mp_banshee.py", "--map", name]
    return steps
