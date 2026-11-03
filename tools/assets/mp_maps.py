"""MULTIPLAYER map set (docs/archive/multiplayer/MP_PORT_PLAN.md S4; tracker F15): the disc 3 maps and what their bake adds to the alpha-map pipeline.

The maps are CE multiplayer scenarios on her ISO (Scholar's picks, Lead ratified 2026-11-02; MP_DISC3_MAP_PICKS.md). They build through build_map.steps
like an alpha map (no campaign module: no scripts, no AI encounters) plus two MP steps:
  - netgame: tools/assets/export_netgame.py -> <map>/mpgame.bin (starts, netgame flags, equipment, item collections);
  - mp-nav:  tools/assets/mp_nav_bake.py --map -> <map>/mpnav.bin (bot waypoints over the map's collision BSP, after collision and netgame).
Not here yet, and why:
  - BODY ALIAS (S5, runtime): a CE multiplayer map's player unit is the matg `player information` unit (export_weapons.build: bodies.add(players[0]
    ["unit"])), so weapons.bin already carries its body; the level's bot bodies (firefight_bot_bodies) look the Chief up by tag path, so S5 maps
    BODY_PATHS below to it. HYPOTHESIS: the path; the bake prints the matg unit path, S5 reads that.
  - BOT FIRE ROW (S5 + export_weapons): an MP scenario has no character actor palette (Blood Gulch: vehicle gunner / pilot rows only), so
    weapons.bin has no actor variant row a bot can fire with. The plan: copy the firing / perception numbers of BOT_ACTV_SOURCE from that map's
    weapons.json into an MP variant row at bake time. Tag indices are map-local (unit, weapon, actv), so the copy is by values, re-pointed at the MP
    map's own cyborg unit and weapons; it needs export_weapons' row layout (VARIANT / aifire / percep) and lands with S5 when the level reads it.
Disc 3 staging: tools/stage_discs.py (DISC_MP, these folders + the root files every disc takes + MP.BIN)."""

DISC_MP = 3
MP_MAPS = {"bloodgulch": DISC_MP, "hangemhigh": DISC_MP}   # map name (her ISO maps/<name>.map) -> disc; the folder is the name
BODY_PATHS = ("characters\\cyborg_mp\\cyborg_mp", "characters\\cyborg\\cyborg")   # HYPOTHESIS: the MP player unit's path first, the campaign Chief's second
BOT_ACTV_SOURCE = ("b30", "marine_armored")   # the map and the actv path part whose firing / perception numbers a bot's row copies (plan section 5)
MP_STEPS = ("netgame", "mp-nav")


def mp_step_commands(name, tools="tools/assets/"):
    """{step: argv after the python executable} of the MP steps of map `name`."""
    return {
        "netgame": [tools + "export_netgame.py", name, f"assets_build/{name}/mpgame.bin"],
        "mp-nav": [tools + "mp_nav_bake.py", "--map", name],
    }
