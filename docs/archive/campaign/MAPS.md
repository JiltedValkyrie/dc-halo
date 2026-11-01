# All campaign maps (M7)

All ten Halo campaign maps load from the level select. a10 (The Pillar of Autumn) is the full campaign; a30 (Halo) has been a
compiled campaign since vehicles spec phase P-A4 (its scenario scripts, AI, encounters and checkpoints run; no vehicles, dropships,
dialogue, music or cutscenes yet: [plans/vehicles/SPEC.md](../feature/VEHICLES_SPEC.md), [docs/archive/campaign/CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md)); a50 (The Truth and
Reconciliation) is a compiled campaign since work item J1 (2026-10-19; cutscene + sequence audit 2026-11-01 docs/archive/campaign/CINEMATIC_AUDIT_a50.md, see [docs/archive/campaign/CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) "a50 as a compiled campaign"), and so is b30 (The Silent Cartographer) since work item K1 (2026-10-20, "b30 as a compiled campaign"), and so is b40 (Assault on the Control Room) since work item L1 (2026-10-20, "b40 as a compiled campaign"); the other five (c10, c20, c40, d20, d40) are compiled campaigns too: `src/map.h` says all ten are, since the disc 2 bring-up (2026-10-22, ROADMAP M17+); host tested, not booted. An Alpha map (the alpha flag in `src/map.h`) loads and is walkable, with no AI, scripts, vehicles or cutscenes; the Alpha rules below still apply to any map that carries the flag.

**Mission chain.** Winning a compiled map (`alpha == 0`) begins the next map in this order at the same difficulty and writes a "won" save (a10 -> a30 -> a50 -> b30 -> b40;
OpenCE `main.c` `main_won_map_private`: level+1, `ui_set_next_level`). The last compiled map (b40 until c10 is compiled) shows the THANK YOU screen instead, because
OpenCE would go on to a map that is only an Alpha map here (a Dreamcast adaptation; past the last real level OpenCE rolls the credits). CONTINUE after a won save begins
the next compiled map, or the last compiled map again; it never drops the player into an Alpha map. When c10 is compiled the chain extends by itself (`map.c` alpha flag).

| Map | Title | Release disc | BSPs |
| --- | --- | --- | --- |
| a10 | The Pillar of Autumn | 1 | 9 (7 played: a10_space and x10hangar are cutscene sets) |
| a30 | Halo (compiled campaign since P-A4, `map.bin` alpha 0, level select offers each BSP with a start point) | 1 | 2 |
| a50 | The Truth and Reconciliation (compiled campaign since J1; all scripts, AI, vehicles, dialogue, music, cutscenes compiled; `map.bin` alpha 0; level select offers each BSP with a start point; boot checks open in FEATURE_GAPS) | 1 | 4 |
| b30 | The Silent Cartographer (compiled campaign since K1; all scripts, AI, vehicles, dialogue, music, cutscenes compiled; `map.bin` alpha 0; level select offers each BSP with a start point; boot checks open in FEATURE_GAPS) | 1 | 2 |
| b40 | Assault on the Control Room (compiled campaign since L1; all scripts, AI, vehicles, dialogue, music, cutscenes compiled; `map.bin` alpha 0; level select offers each BSP with a start point; boot checks open in FEATURE_GAPS) | 1 | 13 |
| c10 | 343 Guilty Spark | 2 | 6 |
| c20 | The Library | 2 | 4 |
| c40 | Two Betrayals | 2 | 13 |
| d20 | Keyes | 2 | 5 |
| d40 | The Maw | 2 | 10 |

The map order and ids are OpenCE's (`main/main.c:712` scenario_paths, `interface/ui_widget.c:1520`). The runtime table is
`src/map.c`. The dev image holds every map on one CD; the release build splits them over two discs (see below).

## What an Alpha map does

**It has:**
- every BSP, with the scenario's own BSP switch volumes. OpenCE switches BSP when the player stands in a switch volume of the
  current BSP (`game/players.c:5072-5114`); this is engine behaviour, not script, so it works on Alpha maps from the first tick.
- the placed scenery, machines, doors (from the scenario device groups), weapons and equipment, minus the objects only
  scripts create (`placement_flags` bit 0; OpenCE `objects.c` object_new_from_scenario skips them at level load).
- pickups for the supported weapon kinds, ammo, frag grenades and health.
- the starting profile 0 of the scenario (`game/players.c:1491-1510` player_add_equipment): weapons, rounds, grenades.
- the HUD, motion sensor, damage, death and respawn at the chosen start point.
- the map's own sky model (below) and area sound effects.

**It does not have (yet):** enemies or allies, script triggers, objectives, cutscenes, checkpoints (death restarts at the start
point), dialogue, music, vehicles, an ending.

## Level select

The campaign page has LEVEL (all ten maps, in OpenCE order), DIFFICULTY and START POINT. On a10 the start point is the existing
campaign section. On a30, a50, b30 and b40 (compiled campaigns) it is the start BSP: the first entry is the map's beginning, the others are developer teleports to the BSP's own start point (a50's muster has none, so it is not offered); the scripts run from their beginning. On an Alpha map it is the BSP the map starts in. That stands in for OpenCE's `switch_bsp` developer command
(`hs/hs.c:14990`); OpenCE itself always starts at BSP 0 (`scenario/scenario.c:1211`). Some BSPs are joined only by scripts
(a50 0->1, d20 0/1->2, d40 7->8->9), so START POINT is the only way into them until the script milestones land. a50 is a compiled campaign since J1:
its script `switch_bsp` is a real op (`mission_area5` switches to the muster BSP).

On an Alpha map the menu and every loading screen say "ALPHA: map only - no AI, scripts, vehicles or cutscenes yet". a30 shows neither the line nor the banner.

## Build

- `tools/assets/build_map.py --map X` (or `--all`) converts an Alpha map into `assets_build/X`. Its steps are tags, bitmaps,
  hud sprites, bsp, models, placements (`--skip-not-automatic`), weapons, map info, collision, door collision, anims, impostors,
  audio (sound effects only), sfx areas, the scenario inventory, and the Alpha campaign package. It takes about 2-3 minutes per
  map.
- Hand-edited meshes and textures of any map (`export_3d.py --map X`, `import/3d/X/`, per-item `overrides.json`, single-item apply with `convert_models.py --only-model`, `convert_bsp.py --bsp`, `convert_bitmaps.py --only-tag`): see docs/archive/reference/ASSETS.md "Per-map folders, textures and the override manifest".
- a30 is built by the same tool, but `campaign-runtime` writes its full package (`convert_campaign.py --map a30`: scripts, AI, checkpoints, `objects.bin`, `ai.bin`,
  `cameras.bin`, `runtime_audit.json`, and `bodies.bin` for the scenario bipeds placed dead; staging copies those and `controls.bin`; the placements step keeps the script-created rows (`intro_tree`, `rifle`) in the `.pl`, absent until `object_create`, where an Alpha map leaves them out). Any map with a `ctrl` placement (a30, a50, b30, b40, c10, c40, d40) also gets `campaign/controls.bin` (`DCCT`, device controls, F1), written by the Alpha package step as well and staged for every map that has one. `--only campaign,campaign-runtime` rebuilds just that after a compiler change. Since F4 (2026-10-19) a30 also converts every audio category (`DIALOGUE_MAPS` in `build_map.py`: `audio`, `stitch-music`, `dialogue`) and stages `audio/{dialogue_index,music,dialog,cutscene}.bin` (22.3 MB) and its unit vocals (`aivox`); docs/archive/audio/AUDIO.md "Dialogue and music on a30".
- a50 is built the same way as a30 (work item J1, 2026-10-19): `tools/assets/campaign_maps/a50.py` is its module, `build_map.py --map a50 --only models,anims,vehicles,vehicle-paths,campaign,campaign-runtime,map-info,object-lights`
  (plus `placements`, which keeps its 59 script-created rows in the `.pl`) and `build_map.py --map a10 --stage-only`. Its package: 139 tracks, 689 spawns (the table is 768 now), 216 devices, 113 of its 128 scenario globals (the 15 no script touches are
  left out), `vehpaths.bin` with 19 baked Pelican and c_dropship recordings. Nothing of its audio beyond sound effects is built (no dialogue, music or unit vocals). The census of what it skips and which waits can deadlock:
  [docs/archive/campaign/CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) "a50 as a compiled campaign".
- a30 also has gameplay vehicles (its campaign module sets `VEHICLES = True`, vehicles spec P-B1): its `models` step runs `convert_models.py --vehicle-lod` (the five placed palette vehicles as 600 triangle meshes
  with a far version), its `anims` step `convert_anims.py --vehicles` (the vehicle graphs and the seat clips of the riders, `DCVS`), and an extra `vehicles` step after `anims` writes `vehicles.bin` (staged to
  `a30/`). `--only models,anims,vehicles` rebuilds just that. No other map has the step or the flags; [docs/archive/feature/VEHICLES.md](../feature/VEHICLES.md). Since P-B3 the game creates, simulates and draws the a30 Warthogs; with `DC_VEHICLE_PREVIEW=1` in the environment
  at staging time (`build_map.stage_map`) the staged `a30/` also gets the empty `vehicle_preview.flag`, which makes a dev image create the Warthogs at load so one can be looked at (docs/archive/feature/VEHICLES.md "Look at it on a dev image"); a normal build never has it.
- a10 is built by `tools/assets/build_map.py --map a10` (its own step table `A10_STEPS`; until 2026-10-27 the script `build_a10.py`, now a
  one-release shim). Its staging step (`build_map.stage_a10_disc`) then also stages every built Alpha map into the same disc folder
  (`build_map.stage_alpha_maps`). Cutscene patches of any map: `tools/assets/cs_patch/<map>.json` (docs/archive/reference/ASSETS.md "Cutscene patches").
- `map.bin` (`export_map_info.py`, `DCMI` version 2, 228 bytes) carries what used to be a10 constants in the runtime: the starting profile, the HUD messages
  tag, the five HUD warning sounds (tag numbers differ per map: a30's shield-hit sound is tag 1288, not a10's 1416), the skies
  and the far clip.
- The Alpha campaign package (`convert_campaign.py --alpha`, DCAM version 5) holds the trigger and switch volumes, doors, one
  start point per BSP and a single track that ends at once. Its header flags word is 0. a10's package sets
  `CAMPAIGN_FLAG_A10_STAGES`, which keeps its cryo and bridge stage gates on BSP switching.
- Staging leaves the `sbsp` blobs out of `tags.pak`. The console reads BSPs from `bsp/*.dcb/.dcc/.dcv`, so the blobs are dead
  weight on the disc: a10's staged `tags.pak` drops from 38 MB to 7.4 MB.
- Staging copies runtime files only (`build_map.disc_file`): `.json`, `.png`, `.obj`, `.md`, `.txt` and `.py` files and
  anything under `assets_editable` never reach the disc. Build reports go to `assets_build/disc_report/` (a10's file list and
  budgets: `disc_report/a10_index.json`). `make disc` uses the staged folder when `assets_build/disc/a10/map.bin` exists.

## Sky (any map but a10)

OpenCE `render/render_sky.c` draws the sky's model at the camera, before the world, so it turns with the view and never moves.

The port does the same:
- It loads the current cluster's sky model (from map.bin's skies, in scenario order: the cluster sky index) out of models.pak.
- It draws every region's best geometry, each part with its shader's base map, scaled to unit radius.
- Opaque parts go on the opaque list first, alpha and additive parts on the translucent list. Later regions sit in front of
  earlier ones (00.sky, then land, clouds, rings).
- The screen clears to the sky tag's outdoor fog colour (black when the cluster has no sky).
- One sky is resident at a time and reloads when the cluster's sky changes.
- Depth (`src/sky_depth.h`, 2026-10-23): the sky is submitted at 1/w 2e-7 .. 1e-4 and `pvr_set_zclip(1e-9)` puts the background plane below it. Before, the 1/w was 1e-12 .. 1e-9, below the PVR background plane (KOS zclip 0.0001, bg polygon z FLT_EPSILON): an emulator that ignores that depth showed the sky, the console showed only the background colour. DEBUG INFO VERBOSE has a SKY row; L + R in the pause menu swap safe / legacy depth live; the serial line `SKY:` logs each load.
- a10 keeps its hand-tuned space backdrop.
- A sun corona (`src/sun_glow.h`) sits on the sky light: OpenCE's Euler direction and the lens tag's 20 degree cutoff, one additive disc. Opaque world depth hides it. Skies with no small sun (c10 swamp, c20, d20 exterior) draw none.

### Sky ring sheen (not OpenCE, user request 2026-10-20)

The Halo arch in the a30, a50, b30, d20 and d40 skies (`sky\ring\ring dusk` / `night` / `clear afternoon` / `doom`) is a
sotr shader in OpenCE: alpha blend, one painted map, no cube map, no mask. OpenCE gives it no sheen. The port adds a fixed
water sheen anyway, one extra additive part over the ring's triangles (`tools/assets/ring_sheen.py`, `level.c gsky_sheen`):
- Mask: a 128 px texture derived from the painted map (bitmaps.pak data index `0xF0` of the ring map's tag). Per UV island of
  the ring's own triangles, texels bluer and darker than that island's median count as water; it fades out over the island's
  border (the blue rim walls) and is off on haze islands (median brightness above 0.7, the horizon glow).
- Colour: the sky tag's outdoor fog colour times the x10 ring shader's own tints (perpendicular 0.60 0.59 0.76, parallel
  1.0 0.98 0.98) with their Fresnel, at brightness 0.4. Night skies (dark fog) barely show it.
- The sky sits at the camera and never translates, so each vertex's colour is baked once at sky load: no per-frame CPU.
- It is the BASIC kind (no reflected image) and is always drawn: no reflection setting turns it on, off or up.

Cost: one more additive pass over the ring part (86 triangles) and one 7.5 KB VQ texture per sky.

## Water (swat, 2026-10-21; body colour, flow and rivers 2026-10-22)

Until now a water surface was its base map alone, alpha blended: b30's `water mask` is white with a shore alpha, so the sea was a flat white
sheet with no motion. OpenCE `rasterizer_xbox_water.c` :690-1027 draws it in two passes: the destination alpha = the base map's alpha x the view
tints' alphas (`view perpendicular` = looking straight down, 0.1 on b30, to `view parallel` = grazing, 1.0), then an ADDITIVE reflection (SRCBLEND
DESTALPHA, DESTBLEND ONE) of the reflection cube map, offset by the ripple normals, which scroll along `ripple animation angle` at
`ripple animation velocity` (:948-953, ripple uv = surface uv x `ripple scale` + cos / sin(angle) x velocity x game time), times the tint colour
blended by the camera's pitch against the water plane (:997-1006).

The port (`convert_bsp.py water_env` / `water_ripple_layers` / `river_flow`, `level.c XF_WATER` / `draw_detail`), one PVR pass plus a moving layer:
- **Colour and opacity** (changed 2026-10-22, the user: the water was white and did not flow): the mask texture drawn ALPHA BLENDED (`t->tr`); vertex
  colour = the view tint lit by the sky's mean colour (the cube's baked sphere map, in the material's `world_env` row, flags bit 1 `WATER_ROW`, bits
  8..31): `tint x (0.35 + 0.65 sky)`; vertex alpha = the tints' alphas, never below 0.55 (`WATER_BODY`, `WATER_OPACITY`); both by a per vertex view
  angle (`(1 - cos)^2` to the surface normal), where OpenCE blends the tint by the camera's pitch. **Why:** the first port drew OpenCE's additive
  reflection (`SRCBLEND DESTALPHA, DESTBLEND ONE`) over the PVR background, which is the sky's pale fog colour (b30: 0.62 0.64 0.80), and the
  tints' alphas are 0.1 looking down: the sea was the fog colour plus blue, clipped to white, with the bed barely showing. Now b30 is slate blue
  near you and meets the horizon fog far away, c10 a dark green swamp, a30's river_fronta and d20's coolant their own tints.
- **Ripples**: a detail layer of the `ripple maps` bump, as a grey shading (the slopes lit from one side, blurred 2 px, contrast 34 of 255 (it was
  22, too faint to read as moving water), faded to grey with its mips; bitmaps.pak data index `0x90` of the bump tag; detail layer tag bits
  16..23), multiplied over the frame (2ab) and scrolled by the tag's angle and speed (stored in the row's cube field). It draws out to
  `FLOW_REACH` (48 wu, or the draw distance when shorter) at EVERY DETAIL DISTANCE value including OFF, fading over its last 30%: before, it stopped
  at the setting (3-24 wu), so the sea past it was a still sheet. Speeds are the tags': b30 0.03 repeats a second, a30's river 0.05, c10's swamp 0.002
  (stagnant) and d20's coolant sheet 0 (OpenCE's coolant sheet is still; its drain flows, below).
- **Rivers, waterfalls, coolant drain** (2026-10-22; one pass 2026-10-28, `convert_bsp.py flow_base` / `flow_vertices` / `nudge_coincident_sheets`,
  `level.c draw_list` flowing header and the surf row): a30's `river_a / b / c / central hub / falls start / frontatop` and `waterfall_*`, d20's
  `d20_coolant_drain` are `shader transparent chicago` of two maps: a static shape (map 0: the river's colour and alpha) and a `waterfall_color` /
  `d20_coolant_flow` picture (map 1: double multiply, `v animation function slide`, period -4 to -8 s, scale 1 to 4) that OpenCE
  (`shader_texture_animation_evaluate`, shaders.c:563) slides under it. OpenCE draws the two in ONE pass
  (`rasterizer/xbox/shader_transparent_chicago_preprocessor.c` :140-195, the combiner stages with map 0 first; `rasterizer/xbox/rasterizer_xbox_transparent_geometry.c`
  :2397-2620, the framebuffer blend, alpha blended). The tag names the picture's function `double multiply`; the combiner table entry for that encoding is
  0x080c080c (`shader_transparent_chicago_combiner_table`, the same bits as the 2ab detail layer): 2 x C x D with C the stage before it.
  Not byte-checked: which table index the flow's function selects, and that the shape's alpha is the framebuffer alpha.
  Dreamcast port, one PVR pass per sheet (the PVR has one texture a pass and no alpha on its multiply):
  - the material's texture is the PICTURE (map 1), drawn as a surf row (`level.c surf_slide`: the slide is map 1's, the speed in the row's perpendicular
    u / v, one layer: `FLOW_ROW` stops the second layer); the picture's own alpha is ignored (the header's texture-alpha bit set, `flow_hdr`);
  - the SHAPE is per vertex: its alpha in the vertex alpha byte (sampled at the vertex uv, bilinear with wrap, as `surf_vertices` does), so the
    framebuffer alpha is the shape's; the picture's uv is multiplied by its map scale (OpenCE map_scale);
  - the vertex colour is 2 x the shape's alpha-weighted mean colour, clamped to 1: OpenCE's base colour per texel becomes one colour per material
    (the texels of the shape are not carried). Brightness: 2 x mean shape x picture, so a bright fog behind a sheet is not doubled (the old
    multiply of the frame by 2 x picture is gone: that was the white band on a30's waterfalls, and the black edge where the picture was dark over
    clear shape texels);
  - flowing triangles are subdivided to `FLOW_MAX_EDGE` 8 wu (the shape's alpha is per vertex: 8 wu adds ~2% tris on a30; 4 wu ~9% for a finer
    silhouette); d20's coolant sheets are already finer (+0%);
  - coincident sheets (a30_a: the swat lake under its river sheets, 0.019 wu apart; a30_b: a duplicate flow sheet at identical height) draw in the
    same translucent list; the PVR sorts each triangle on its own, so the order of two coincident triangles is not fixed. The upper sheet is lifted
    `COINCIDENT_NUDGE` 0.05 wu along its normal: the flow over a water, else the higher material index. Only sheets with at least 3 corners on the
    other within 0.5 wu in z (90% of them) and parallel normals; an edge-sharing sheet, a wall on a floor, a fold are left alone.
  A waterfall's second picture (a different period) is not drawn. Needs the map rebuild to take effect (a30_a, a30_b, d20_exterior).
- Departures: the sky is its mean colour, not the cube's pixels bent by each ripple normal; the reflection is a body colour over the frame, not
  added to it; the ripples shade the frame instead of bending the reflection, and they are not masked by the base map's alpha, so a shore texel the
  mask makes clear still gets the shading; one ripple map, not the block's four; a river's picture shades (2ab) instead of multiplying colour and
  alpha. Affected maps: a30 (sea, river, waterfalls), b30, c10 (swamp), d20 (coolant, drain). d40's `d40_water` is an opaque `shader environment`
  with a bump map and no animation in the tag, so it stays as it was (brown, still).
- Not done: water sound. b30 has surf and wind loops (`6070medsurf`, `windlight`) in its ambient bank, played by the ambient system by cluster
  (docs/archive/audio/AUDIO.md); the water shader itself has no sound.
- **Boot check (not booted)**: b30 from the beach: the sea is blue (not white), ripples slide away to the horizon; a30 river and waterfalls: the
  picture slides down; c10 swamp: dark green, nearly still; d20 coolant drain slides. DEBUG INFO VERBOSE DRAW row: the detail pass vertices stay
  within 8000. If the sea reads too dark or too opaque, the constants are `WATER_BODY` / `WATER_OPACITY` in `level.c`.

## Dreamcast departures

1. **All ten levels are unlocked.** OpenCE unlocks a level by profile progress (`ui_widget_event_handler_functions.c:4224, 4349`).
2. **START POINT picks the start BSP on an Alpha map.** Modelled on OpenCE's `switch_bsp` dev command.
3. **Two release discs.** A CD-R holds about 700 MB:
   - disc 1: a10, a30, a50, b30, b40;
   - disc 2: c10, c20, c40, d20, d40;
   - both will also carry multiplayer.

   A map on the other disc asks for it (**INSERT DISC N**, `src/disc_prompt.c`, `src/disc_swap.c`; docs/CONTROLS.md "Level select"): DEPARTURE, OpenCE
   is one DVD. The decision is whether the map's folder (`/cd/<id>/map.bin`) is readable, never a disc number, so the single dev image never asks. The SINGLE-IMAGE RULE makes that a rule (her ruling 2026-10-26, GDemu): `disc_single_image` (all MAP_COUNT `map.bin` present, probed once at boot) turns the prompt off outright, a missing file then fails the load with an error, and the menus drop "Disc N." / "DISC n"; a release CD-R holds five maps and can never pass it. Every
   map start passes `level_campaign`'s `begin_map`, which asks before it loads anything (CONTINUE, the win chain b40 -> c10, NEW CAMPAIGN); main.c asks
   before a level select drops a running game. B cancels. KOS needs no manual re-init: `fs_iso9660.c:1093-1113` clears `percd_done` when the drive
   reports OPEN / NO_DISC and the next open runs `init_percd` (:332-345, `cdrom_reinit`); `iso_reset` (:1082) forces it, which also covers an emulator that
   swaps the image without a lid event (the prompt looks again every 3 s). A swap breaks every open `/cd` handle (`iso_break_all`): none is open at the
   prompt (menu music shut down, the previous level's paks, sfx groups and dialogue closed). `DISC_SWAP_PROMPT 0` turns the prompt off (the old
   "<title> is on disc N" failure). Unlocks: `menu_map_unlocked` (src/menu.c) is the one place a save's unlocks plug in; today every map is unlocked.
   Testing: `tools/stage_discs.py` splits the staged folder into `assets_build/discs/disc1` and `disc2` (disc 1 also gets `ffmaw`, the Maw's FIREFIGHT-only files: `build_map.stage_firefight_host`, docs/archive/firefight/FIREFIGHT.md); `make disc DISC_ASSETS=<disc1> CDI_OUT=...` builds
   each (docs/BUILD.md). In Demul the disc is changed with the GD-ROM plugin's image change while the game waits (UNVERIFIED here: the build cannot boot an
   emulator); on hardware, open the lid.
4. **Alpha maps run no scripts.** They have no AI, vehicles, cutscenes, dialogue or music, and leave out the objects only
   scripts create.
5. **Sky shading.** Each sky part is drawn with one map only; the multi-stage sky shaders (cloud scroll, horizon blend)
   are not reproduced. Since 2026-10-21 that map is the shader's LAST stage at its own map scale (`convert_bsp.py sky_stage`;
   OpenCE `shader_transparent_chicago_preprocessor.c` :162-198 feeds map N into stage N + 1, so the picture is the last map and the
   earlier ones only modulate it). Before, the first stage was drawn: b30's clouds showed their grey `cloud mask` and the sky
   its star noise, on every map. The scale is folded into the sky model's uv (header scales carry the largest), so a detail tiles as in
   OpenCE. A cloud shader (b30 `clouds puffy light`, d40 `clouds doom tiled`) multiplies a cover mask (a vortex-shaped alpha, clear sky
   between) with a cloud picture tiled 6 or 10 times; the one-texture PVR cannot, so `tools/assets/sky_clouds.py` bakes the product
   into a 256 px ARGB4444 texture (about 24 KB, the size of the picture it replaces) at the picture tag's bitmaps.pak data index
   `0x80 + scale`, and the sky model's base tag carries that index in bits 16..23 (`level.c gsky_load`). Not reproduced: the stars
   of the night and dusk skies, the picture sliding under a fixed cover mask (since 2026-10-21 the baked composite drifts instead, `1 / (period x scale)` of its width per second, b30 once round in 180 s; its edge alpha is 0 so the wrap is seamless; period in bits 24..31 of the sky base tag, `sky_composite_period`), and the picture's fine detail (its tiles are averaged about 3x down). Sky bitmaps are converted larger than the rest (512 px, [docs/archive/reference/ASSETS.md](../reference/ASSETS.md)) and a rectangle keeps
   its aspect without mips, so the 1024x128 cloud strips are not crushed square.
5b. **Scrolling surf** (2026-10-21, b30 `levels\b30\shaders\waves`, `convert_bsp.py surf_scroll`). OpenCE sums two copies of the wave picture sliding at 14 s and 19 s per repeat (`shader_texture_animation_evaluate`, shaders.c:563: frac((phase + t) / period) x scale) under a soft mask, plus a fine ripple detail. Here the mask is sampled into the strip's seven vertex columns (vertex alpha and luma), the picture is the material's texture, and `level.c draw_list` draws it once per layer with that layer's slide added to the uv (layer B reuses layer A's transform; Performance draws layer A only). Not drawn: the ripple detail. Two alpha-blended layers stand in for OpenCE's sum. The world_env row carries the speeds (flag bit 2). Other sliding level shaders (a30's rivers and waterfalls multiply a scrolling picture into a 2D mask) are not covered.
6. **Atmospheric fog on the PVR fog table** (2026-10-19, `src/atmofog.h`, map.bin version 3 carries each sky's outdoor and indoor
   fog). The far clip stays the sky's outdoor fog opaque distance, within 90-400 world units. Planar fog (BSP fog planes): a10 only was exported, and it is off in every mode since 2026-10-25 (her ruling; `PLANAR_FOG_ENABLED` 0, `ENABLED_MAPS` empty) (the a10a smoke, user ruling 2026-10-21; `src/planarfog.h`, `docs/archive/campaign/CAMPAIGN_PRESENTATION.md`
   "Planar fog"); the other maps' fogs (a30 valley, b30 / d20 / d40 water, b40 / c40 snow, b40 machine and pit, c10 swamp, c20 shaft) are not
   exported yet (`export_planar_fog.py ENABLED_MAPS`).
7. **Dialogue at 22050 Hz** by default (`convert_audio.py --dialog-rate`; 11025 Hz is `LEGACY_ENCODING`). Sound effects are 11025 Hz.
8. **No sbsp on the disc** (see Build).
9. **Starting profile**: the map's `weapons.bin` is loaded before the start state (`level_campaign`), so every profile weapon
   resolves (a50 sniper 4/64 + assault rifle 60/360, c40 plasma pistol + shotgun). The profile writes its rounds raw, as
   OpenCE `create_weapon` does (players.c:4547); pickups keep the tag's ammo cap. A weapon the table still cannot resolve
   logs `Start profile: weapon tag N is not in this map's weapons.bin`.

## Tests

- `tests/test_maps.py`:
  - `map_test.c` (the table, `map_select`, start counts, `map.bin` parsing against the a10, a30, a50, b30 and b40 exports);
  - the runtime BSP names against each built map;
  - sbsp stripping;
  - PC-only files never reach the disc;
  - per-map build steps;
  - staging touches only its own map;
  - an Alpha package (c10) and the full a30 package (version, 250 spawns, 103 tracks, byte-equal to a fresh compile) and a10's v3 flags;
  - `map.bin` values.
- `tests/menu_test.c`: LEVEL wraps over ten maps, START POINT wraps per map and resets with the level.
