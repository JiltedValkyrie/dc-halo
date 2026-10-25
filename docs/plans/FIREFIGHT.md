# FIREFIGHT (c5): a wave arena for Halo: DCE

**DEPARTURE, not OpenCE.** OpenCE has no Firefight (it is a Halo 3: ODST mode). The user asked for it (2026-10-24); the lead approved it as an extras mode of the
MAIN MENU, the row after DREAMCAST MAGIC. It never reads or writes a campaign save and changes no setting. Dreamcast only. Status: **piece A (the arena) coded,
compiled, host tested; boot pending.** B (waves, enemies, drops), C (score, HALOFIRE VMU file, HIGH SCORE screen), D (menu rows MODE / FIGHT / ARENA, docs), F (TEST DRIVE
DUMMY) follow; the full plan and her changes are in the session plan files (c5_firefight_plan.md, _plan_B.md: score formula, PURGATORY, drops, waves, Dummy).

## How the arena is built with no new map

- `src/firefight.h` (portable, `tests/firefight_test.c`): the arena is a function. A floor plane z = 0, a barrier cylinder of `FF_RADIUS` 18 wu swept from inside, and a streamed set
  of props. The world is cut into `FF_CELL` 3 wu cells; a cell's prop (crate, pillar, low wall, slab, or none: about 45 % hold one) is a pure hash of (seed, cell), so a seed always
  makes the same arena and nothing is stored. Only props within `FF_LIVE_R` 9 wu of the player exist, at most `FF_PROPS_MAX` 24 (the nearest). None within 3 wu of the start or
  1 wu of a ring item. Measured over 1800 builds: mean 9.7 props, most 19.
- `ff_trace` sweeps a sphere against that function. `collision.c coll_set_analytic(1)` makes `coll_loaded()` true and `coll_set_extra(firefight_extra_trace)` makes the function the
  whole world: with no BSP loaded `coll_trace` returns the hook's answer alone. So the player's body, the actors (`actor_move`), the projectiles, the camera rays and the pickups
  all collide with the arena through the code they already use.
- The level is hosted in `level_view` as a campaign with a package built in memory (`campaign.c campaign_synth`: one start point, 64 unit rows for the waves, one finished
  track, nothing to script). `load_assets` takes the `firefight_mode` branch (`load_assets_firefight`): ONE empty cluster spanning the world carries the host map's first sky
  (as d40_space's no-surface set does), no materials, chunks, portals, PVS, light grid or `.dcm` mover; the bitmaps pak, HUD, `weapons.bin`, models, cards and render buffers are
  the normal path. `load_models` makes the weapon ring: `.pl` rows (kind 4 weapon, kind 3 equipment) built from the host pak's index, so `populate_pickups`, the pickup residency,
  the swap prompt and the drawing are the campaign's own code.
- `firefight_draw` (render_world): the white floor disc (72 triangles), the props (flat colour, faces drawn only when facing the eye) and the barrier (32 translucent additive
  triangles, alpha rising to 1 at the edge) through `clip_emit`: no texture, no VRAM.
- `level_firefight` (level.c) runs one pass per run: `campaign_synth`, `campaign_begin_state`, the loadout (pistol, 2 frag), the seed, the host map's music through the
  campaign's dialogue music path, `level_view("ff", ...)`. Death (status 5) is a fresh run, not a revert. Leaving frees everything and puts the menu's map back.

## Host map per disc (`firefight_host`, one table in level.c)

One host map's tables are all there is (its models.pak, weapons.bin, tag index, sky). Census of the built paks (first person gun models): d40 has pistol, assault rifle, plasma
pistol, plasma rifle, needler, shotgun, rocket launcher, **no sniper**; b30 has pistol, assault rifle, plasma pistol, plasma rifle, needler, rocket launcher, **no shotgun, no
sniper**; c40 and d20 have all eight. Default: **disc 2 d40** (the Maw's sky and music, Flood and Covenant), **disc 1 b30** (sky, Covenant). The ring offers a weapon only when the
host pak has both its world model and its first person model (`firefight_ring_rows`), so adding the sniper to d40 and the shotgun and sniper to b30 (about 0.24 MB and 0.42 MB
plus sounds; no campaign RAM, see the plan files) is a build change and nothing else: they appear on their own. Flood models exist on disc 2 only.

## Budgets (numbers)

Props 24 at most (flat boxes, no VRAM); floor 72 triangles; barrier 32 translucent triangles; ring 12 placements (models of the host pak, 10 to 60 triangles each);
actors 0 in A (B: 12 live, a pool of 48 records, `FF_SPAWN_ROWS` 64 here); no BSP, no light grid, no mover (about a campaign BSP's worth of RAM less); music the host's own stream.
The campaign floors (`campaign_floor.py`) do not move: nothing here changes a campaign load.

## Reused unchanged, and its OpenCE trace

Player movement, weapons, HUD, pickups, the swap rule, grenades, melee, the sound: the campaign's code, unchanged. Its OpenCE sources are the ones already cited in `level.c` and
`gameplay.c`: `players.c:4261 player_examine_nearby_item` and `:3768 player_handle_weapon_swap` (the swap offer and the hold), `players.c:1491 player_add_equipment` (what a
player starts with, here replaced: the pistol and two frag grenades, a FIREFIGHT departure), `units.c:7743` (a dropped weapon), the weapon and equipment palettes of the scenario
(`.pl` kinds 3 and 4, `convert_campaign.py OBJECT_TABLES`) for the ring. The arena, the seed, the barrier and the loadout are the departure; there is no OpenCE counterpart.

## Not done in A (open, said plainly)

Third person camera and the Chief's body on foot (the `chase_cam` path exists for the vehicle seat; the on-foot body needs a walking pose); the shield flash on touching the barrier
(only the glow today); enemies, waves, drops, score (B, C); the viewer's own Maw song `gallery_long.dcm` (it is the title music stream, which cannot run beside the campaign's sound;
the host map's own looping music plays instead); `ai.bin` (no encounter AI: the units will do what `gameplay.c` does until B decides); a Flood carrier's infection forms need
`campaign_dynamic_enable` rows (B). Ramps (non-flat analytic ground) are not in A. **Boot pending: the whole hosted path is compiled and host tested only.**

## Test plan

Host: `tests/firefight_test.c` (props deterministic, budget, clear zones, floor, barrier, boxes and pillars, 36 walks never leave the barrier), `tests/campaign_synth_test.c`,
`tests/menu_test.c` (the row, launch 9), `tests/test_firefight.py` (source pins). Boot checklist for A: the loading screen; the serial lines `FIREFIGHT enter`, `ring: N of 12`, `arena
built`, `seed`; the sky and the white floor; walk to the barrier (blue glow, stopped, no sinking through the floor); props solid from every side; take a weapon from the ring and fire
it; the pause menu QUIT returns to the main menu with the title music back; die and see a fresh run; nothing written to the VMU.
