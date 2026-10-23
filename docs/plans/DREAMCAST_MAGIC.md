# Dreamcast Magic (extras model viewer + main menu restyle)

Status: G0 design + census 2026-10-22 (session dc-halo-40), approved by the lead (dc-halo-3d) as an EXTRAS mode. Slice 1 coded 2026-10-22 (src/gallery.h, level.c level_gallery): the menu row, picker, viewer, grey / a10 space / map sky backdrops, mip bias, texcap exemption; it shows what the built paks hold (models_f top tier, baked maps). Slice 1b (2026-10-22): the gallery video profile (every VIDEO knob at max), the pivot camera (focus ray, lens to 5 deg, adaptive near plane), the VMU text and button toggle, the title music looping through every load. Slice 2 = G1 pak (super high + 512 + backdrops) and idle poses; slice 3 = G5 menu restyle. G1a (2026-10-22): tools/assets/build_gallery.py + gallery.pak (Chief super high, Cortana H2) read by level.c; the rest of the catalog follows (G1b characters, G1c vehicles, G1d weapons / props / ring). G1b (2026-10-22): the characters (HEROES, HUMANS, ENEMY) in gallery.pak with colour variants: build_gallery.py cc_variants / cc_copies (the actv change colours; step 2 models get one baked tinted copy of each armour base map per variant at data index 0xC0 + variant), pak row v2 (var_off, var_count), level.c gallery_vars and the COLOUR row of the panel. LIGHTS (2026-10-22): MORE row KEY + FILL / SUN, two fixed world lights through build_ctx's objlight_lighting_t path (zero VRAM), the room's bump light (level.c bump_setup, camera side) untouched; bump on models waits for 66's decode and takes the key direction. Pak row flags: bit 0 has animations, bit 1 (2) start on the first clip when the graph has no stand idle, bit 3 (8) has a bump map (else the HELP page says "NO BUMP MAP EXISTS FOR THIS MODEL ON THE XBOX"; 66 sets it for the H2 Chief once bump is drawn), bit 2 (4) hidden (never listed or loaded; catalog 0xFFFF; for later mods). Default clip (2026-10-22): a character starts on its stand idle, else any idle, else the first non damage / ride base clip (gallery_anim.h gallery_default_clip), bind pose only when nothing fits; clips authored far from the model (the Flood Keyes' idle stood 100 wu away) are re-anchored to the bind root (gallery_orient_anchored, limit 2 radii). D-PAD TURN: gallery.h gallery_spin_step (30 -> 240 deg/s over 1.2 s, stop within 0.09 s). ENV PASS FOR EVERY CUBE SHADER (viewer only; a departure: OpenCE's pixel shader reflects every soso with a cube map, the game draws it only for the Chief, vehicles and enemy sheen): convert_models.py GALLERY gives every model's opaque cube shaders ENV_LEVEL_FULL rows (vehicle_env_source + VEHICLE_ENV_SPEC) except the enemies in er.SHEEN_MODELS, which keep their sheen records. The HALO ring scenery's 2048 px base map is stored at 1024 (the PVR's largest side). FLOOR (2026-10-22): MORE row FLOOR ON / OFF (default ON): a plain matte light disc (gallery.h GALLERY_FLOOR_*) in the plane of the bottom of the model's box, fading to the backdrop grey at 3x the farthest camera distance; opaque list, flat colour, skipped while the eye is below it. Shadows (next) fall on it. ANALOGUE TRIGGERS (2026-10-22): controls_input_t.ltrig / rtrig (0..255) reach the viewer; the zoom rate is gallery_trigger_curve ((t - 23) / 232)^1.5 of the pull (0 under 9%) for an action bound to a pad trigger; a key or a button-only trigger zooms at full speed. BACKDROPS (2026-10-22): MORE > BACKDROP cycles SPACE and SKY (where the disc offers them) then nine untextured gradients (gallery.h gallery_gradients: DARK GREY first, GREY, BRICK RED, DEEP BLUE, FOREST GREEN, WARM COPPER, PURPLE DUSK, STEEL TEAL, WHITE STUDIO), each top / horizon / bottom with the horizon at a fraction of the height, drawn as two quads behind the model (no VRAM); the floor's rim fades into the horizon colour; the backdrop's name shows for 1.8 s when it changes (the HUD toggle hides it with everything else). The floor itself stays white-grey under the lights. VMU BIOS (2026-10-22): docs/plans/DREAMCAST_MAGIC_BIOS.txt -> tools/assets/gen_gallery_bios.py -> src/gallery_bios.inc (const table, gallery_bios.h gallery_bio_of); src/vmu_bio.h wraps a bio at 12 characters and schedules the vertical scroll (hold 2 s, a line per 0.9 s, hold, loop), src/vmu_font.h is the 3x5 font with the new . , ' ! ? ( ) / J K Q W glyphs, vmu.c vmu_bio_set / tick / stop write VMU 1 only, one write per step and 250 ms apart at most, never inside a load (the viewer's frame loop only). level_gallery sets the bio from the picker's selection or the loaded model. SHADOWS (2026-10-22): MORE row SHADOW (gallery.h GALLERY_SHADOWS, the nine values of video_shadow_order, default WORLD SERIES (LOW), the viewer's own, never saved), needs the FLOOR. The viewer calls the game's own passes (draw_shadows, draw_shadow_volumes, fairy_capture, shadow_hero_capture, ws_capture, head_ss_prepare) with the floor plane as the receiver and the KEY light (leant to 45 degrees at most) as the room's lighting: the hooks in level.c (marked DREAMCAST MAGIC VIEWER HOOK: gallery_ground_trace instead of coll_trace_vision, shadow_lighting, shadow_in_cutscene, the light grid gates, shadow_options_set) are the only game code touched. VRAM: the PVR modifier list is open from the start of the viewer (8 word bins, 262 KB of texture RAM at 640x480 AA 2X, 131 KB without AA; logged by level_pvr_start); the three shadow textures are a few KB. The characters (any model with a humanoid skeleton, not Cortana) get the limb prisms or the WORLD SERIES mesh volumes, the rest the round blob and a caster prism; the floor and the model's own opaque parts receive. GAUGES (2026-10-22, viewer only; a departure: the game draws no meter shader and OpenCE draws one EMPTY at rest because its value is the weapon's heat / charge): a shader_transparent_meter (the plasma rifle and pistol heat gauge, the flamethrower's meters, the Warthog's gauges) is converted in GALLERY mode as an additive map with the gauge's bitmap (convert_models.py SHADER_METER, shader flag 32) and shown CHARGING: its brightness breathes in a slow sine between 0.25 and 1.0, period 2.5 s, on the texanim clock (it stands still while paused). NOT drawn: the Sentinel's shield (shader_transparent_plasma sentinel_shield: invisible at rest in OpenCE too, it flares only when the Sentinel is hit). THE HALO 2 EGG, the viewer's piece (2026-10-22): gallery.h holds his catalog row, the LAST of the HEROES list (maps 0: gallery.pak only, by catalog index); the picker draws it with a BLANK label and no value until the first A on it, which sets gallery_egg_revealed (RAM, reset on every visit, never saved) and loads him; the VMU bio and the load screen name him only after that. BUMP PASS (2026-10-22): for a ROW_BUMP entry (the Halo 2 Chief and his SMGs) the viewer draws his parts once more in the translucent list under the PVR's native bump header (the BSP detail layer's), one POLYGON PER TRIANGLE (a posed character has no single uv frame): gallery.h gallery_bump_params takes the triangle's three corners in world space and its uv, builds the tangent frame as bump_setup does (same constants: 0.65 strength, K1 + K2 = 255) and packs the key light's direction in that frame into the vertex offset colour; the key light stands still in the room, so turning the model with the D-Pad or the sticks moves the relief's lighting. level.c: draw_bump_part, a branch in draw_regions / draw_part (bump_pass_on), gallery_bump_prepare (finds the 0xF4 texels of each shader's base map and uploads them at load; no VRAM = the plain look and a note), gallery_bump_pass. Cost (estimated, to be measured by the boot's VERBOSE rows): about 4400 triangles = 13.3k vertices of the translucent list's 30000, one more transform of the model's vertices and about 350 cycles a triangle of frame maths (~8 ms at 200 MHz); VRAM 131 KB (Chief) + 32 KB (SMG) of bump texels. MENU WIDGETS (2026-10-22): the picker's tab strip (mw_draw_tabs), list rows (the shared gallery_row_draw: mw_selected_bar, mw_text_centre_y, mw_text_fit), scrollbar (mw_scrollbar_*) and help strip (mw_help_strip, the L / R / A / B chips) are menu_widgets drawn through the HUD sink (menu_sink_hud.c), the menus' look; the viewer panel's rows share the row drawer. The text roles take the menus' palette (MW_ITEM, MW_WHITE, MW_VALUE). CHEST (2026-10-22): MORE row CHEST = f2's AGE live in the viewer: starts at the player's saved AGE (gallery_video_profile), LEFT / RIGHT step 1 and 5 once held 700 ms (the repeat runs on that row), A toggles OFF / 30, 0..99, through jig_set_age; never saved; the player's AGE is put back on leaving. The slider bar of the menu card is not drawn in the panel row (the value reads OFF or AGE n).

**DEPARTURE, not OpenCE.** OpenCE has no model viewer and no MCC/Infinite style menu. The user asked for both (2026-10-22). It is a separate
mode reached from the main menu. It never runs during a game, it writes nothing to saves, and gameplay stays byte for byte the same
(G2 adds a hash pin test). README and ROADMAP will mark it EXTRAS / DEPARTURE when it lands.

## What the user asked for

- A main-menu entry, DREAMCAST MAGIC. It shows one model at a time, at the best quality the port can draw: Halo's best LOD, full-size textures (512 where authored), detail map and reflection on.
- Tabs: HEROES (the Halo ring is in this tab), HUMANS, ENEMY, VEHICLES, WEAPONS, PROPS. ENEMY has sub-tabs COVENANT / FLOOD / FORERUNNER (user, 2026-10-22).
- Controls:
  - Right stick orbits the camera around the model, so the backdrop shows behind it.
  - Left stick pans the camera. The pan is clamped so the model never leaves the screen completely.
  - LT/RT zoom. Zoom goes close enough to read a 512x512 hero texture.
  - Y shows or hides the controls text. The text is the size of the ammo/grenade counter.
  - Buttons follow the player's control scheme and remap.
- D-pad left/right changes the backdrop: Pillar of Autumn space (a10), a30, b30 (Silent Cartographer), a50 (lead's pick, c10 if a50 does not fit), and a plain grey ramp.
- No LODs. Mips are picked by the distance from the camera to the model's nearest surface, not to its centre.
- A modern Halo (MCC / Infinite) look for the whole main menu, using the small weapons font in places.

User rulings, 2026-10-22:
1. The gallery is an exception to the "no super high on characters / vehicles" ruling. It shows Halo's own best LOD from the tag. Gameplay is unchanged.
2. The whole gallery (disc 1 and disc 2 models) goes on both discs.
3. Cortana is only ever the Halo 2 model in Halo: DCE. The gallery shows the H2 model; her Halo CE model is not an entry.

## Lead's conditions

- Separate mode. No change to gameplay.
- Same render path as the game: `draw_regions`, `model_tier_geom`, detail through `draw_hero_detail` / `draw_model_detail`, reflection through `load_model_env`.
- Idle pose: the OpenCE stand-seat idle where the graph has one, else the bind pose. Each entry states which.
- Own pak and an empty world. No BSP, so no `level_view`. The 11.0 MiB map floors are not raised.
- Mip bias only in gallery mode. It uses per-polygon TSP bits 11:8 (KOS `pvr.h:623` `PVR_TA_PM2_MIPBIAS`, `pvr_poly_cxt_t.txr.mipmap_bias`). Everywhere else it stays `PVR_MIPBIAS_NORMAL`.

## Pieces

| piece | what | waits on |
|---|---|---|
| G0 | this doc + census | - |
| G1 | `tools/assets/build_gallery.py`: manifest + one `gallery/` pak set per disc. Reuses `convert_models` / `convert_bitmaps` / `convert_anims`, with no model duplicated in another tool | ce's models.pak tier split (piece A), c5's vehicle hand-cut paths |
| G2 | `gallery_load` (no BSP), a texcap exemption only while the gallery is open, drawing through the same path, mip-bias table, gameplay hash pin test | G1 |
| G3 | orbit / pan / zoom camera (SH4ZAM mat3x4 pattern from `scene.c`), controls text, scheme mapping | G2 |
| G4 | backdrops: a10 `draw_space_*`; a30/b30/a50 `gsky_draw` with `sky_index` set by the viewer; grey ramp | G2 |
| G5 | main menu restyle, its own patch, last. An ASCII layout mock goes to the user before any code | user OK on the mock |

Each piece goes to the lead as `D:/tmp/patches/40_<piece>.patch`, verified in a clean copy.

## Hardware limits that shape it

- **PVR max texture side is 1024.** `halo_inner_ring` is authored 2048x128, so it loads as 1024x128: half the detail across the ring. `halo_outer_ring` (1024x512) fits.
- **The 256 texture cap.** `TEXCAP_MAX_SIDE 256` (`src/texcap.h:19`) drops every 512 level. The gallery needs its own exemption, active only in gallery mode. Gameplay keeps the cap.
- **VRAM is about 1.8 MB at 640x480.** One model is resident at a time. A 512 VQ base map with mips is about 89 KB.
- **The mip bias moves the hardware's choice; it does not pick a level.** The PVR picks a mip per pixel. The gallery sets D-adjust from the distance between the camera and the nearest surface, so a close zoom stays sharp and an orbit stays shimmer-free. G2 brings the table (nearest-surface distance -> bias).
- **LT/RT are digital** (cut at > 64 in `controls_dc.c`), so zoom moves at a fixed rate while the trigger is held.

## Census (session 55, 2026-10-22, from export/3d + tag presence over the ten maps)

"top" = the best LOD Halo ships for the model (tris / verts). Textures = the authored base maps; detail and cube maps are not counted. Disc 1 = a10 a30 a50 b30 b40, disc 2 = c10 c20 c40 d20 d40.

Model -> graph is the `antr_tag` of the model rows in the same files. Idle comes from the stand-seat stance rows in `assets_build/*/anims.json` (`convert_anims.bake_stances`, the OpenCE `units.h` stand seat, idle slot), checked 2026-10-22:
- **stand idle**: the unarmed row.
- **stand idle (weapon row)**: the graph has idle only under weapon labels. The gallery uses the first one with empty hands.
- **bind**: no stand seat.

### HEROES

| model | disc | top | base textures | idle |
|---|---|---|---|---|
| characters/cyborg (Master Chief) | 1+2 | 2016t / 2256v | cyborg 512x512 | stand idle |
| Cortana, Halo 2 model (import/prefer, H1 rig) | 1+2 | 2551t (H2 hollywood) | H2 base 512 | stand idle (cortana graph) |
| characters/captain (Keyes) | 1+2 | 1309t / 1036v | captain_body 512x256, head 256 | stand idle |
| cinematics/johnson (Sgt. Johnson) | 1+2 | count at G1 | count at G1 | stand idle (own johnson graph) |
| characters/monitor (343 Guilty Spark) | 2 | not in export (count at G1) | - | stand idle |
| scenery/halo/halo (the ring) | 1 | 1894t / 1330v | halo_inner_ring 2048x128 -> 1024x128, outer 1024x512 | bind |

### HUMANS

| model | disc | top | base textures | idle |
|---|---|---|---|---|
| characters/marine | 1+2 | 4256t / 3616v | faces 128 | stand idle |
| characters/marine_armored | 1+2 | 3771t / 3783v | faces 128 | stand idle (marine graph) |
| characters/crewman | 1 | 2008t / 1578v | crewman_body 512x256 | stand idle (marine graph) |
| characters/pilot | 1 | 2036t / 1747v | pilot_body 512x512 | bind (only the x30 cinematic graph, no stand seat) |
| characters/captain_ingame/fatigues | 2 | not in export | - | stand idle (marine graph) |

### ENEMY / COVENANT

| model | disc | top | base textures | idle |
|---|---|---|---|---|
| characters/elite | 1+2 | 3014t / 2920v | elite_torso 512x256, rest 256 | stand idle (weapon row) |
| characters/elite_special | 1+2 | 1050t / 1167v | elite_special 512x512 | stand idle (weapon row, elite graph) |
| characters/grunt | 1+2 | 2602t / 2295v | 256 | stand idle (weapon row) |
| characters/jackal | 1+2 | 2677t / 2660v | 256 | stand idle (weapon row) |
| characters/hunter | 1+2 | 2006t / 2170v | 256 | stand idle (weapon row) |
| characters/engineer | 1 | 700t / 588v | engineer 512x512 | bind (no graph built) |

### ENEMY / FLOOD (all disc 2, not in export, counted at G1)

flood_infection, floodcarrier, floodcombat_human, floodcombat elite, flood_captain: all stand idle.

### ENEMY / FORERUNNER (all disc 2, not in export, counted at G1)

sentinel: stand idle (weapon row). monitor (343 Guilty Spark) stays in HEROES.

### VEHICLES (all bind: no stand seat in their graphs)

| model | disc | top | base textures |
|---|---|---|---|
| vehicles/warthog | 1+2 | 3430t / 4337v | warthog 512x512 |
| vehicles/scorpion | 1 | 1966t / 2395v | scorpion_body 512x512 |
| vehicles/pelican | 1+2 | 4469t / 5668v | pelican 512, pelican_bay 512 |
| vehicles/fighterbomber (Longsword) | 1+2 | 2514t / 4217v | fighterbomber 512, fb_cockpit 512 |
| vehicles/lifepod | 1 | 7486t / 10613v | lifepod 512, lifepod_interior 512 |
| vehicles/banshee | 1+2 | 2732t / 2206v | banshee 512x512 |
| vehicles/ghost | 1+2 | 2162t / 2551v | ghost 512x512 |
| vehicles/wraith | 1+2 | 2379t / 2862v | wraith 512x512 |
| vehicles/c_dropship (+ cd_gun) | 1+2 | 2956t / 3056v (+280t) | c_dropship 512x512 |
| vehicles/c gun turret | 1+2 | 924t / 1208v | 256 |

### WEAPONS (world models, bind; the fp models have no arms, so they are left out)

| model | disc | top | base textures |
|---|---|---|---|
| assault rifle | 1+2 | 764t / 819v | assault_rifle_fp 512x512 |
| pistol | 1+2 | 787t / 1033v | pistol 512x512 |
| sniper rifle | 1+2 | 1380t / 1564v | sniper_rifle 512x512 |
| rocket launcher | 1+2 | 1468t / 1822v | rocket_launcher 512x512 |
| needler | 1+2 | 608t / 760v | needler 512x512 |
| plasma pistol | 1+2 | 772t / 736v | plasma_pistol 512x512 |
| plasma rifle | 1+2 | 1029t / 1070v | plasma_rifle_fp 512x512 |
| energy sword | 1+2 | 128t / 136v | energy_sword 128x128 |
| frag grenade | 1+2 | 168t / 158v | frag_grenade 256x256 |
| plasma grenade | 1+2 | 138t / 106v | plasma_grenade 256x256 |
| shotgun, flamethrower, fuel rod gun | 2 | not in export (count at G1) | - |

### PROPS (bind, except where the device graph has a pose; checked at G1)

| model | disc | top | base textures |
|---|---|---|---|
| scenery/vehicles/lifepod_crashed | 1 | 6954t / 10015v | 512 x2 |
| scenery/vehicles/pelican_crashed | 1+2 | 4277t / 5429v | 512 x2 |
| scenery/vehicles/lifepod_atmosphere_entry | 1 | 2234t / 2700v | lifepod_burn 512 |
| levels/a10/devices/lifepod device | 1 | 1679t / 1960v | lifepod 512 |
| levels/a30/devices/torpedo_bridge | 1 | 1566t / 3168v | 512x256 |
| levels/b40/devices/holo halo ring | 1+2 | 1748t / 1200v | ring 2048x128 -> 1024x128 |
| levels/b40/devices/holo halo control | 1+2 | 344t / 354v | 512x512 |
| levels/b40/devices/holo halo solar system | 1+2 | 1008t / 614v | solar_system 512x512 |

## The Halo 2 Master Chief (the user's easter egg, session 66, 2026-10-22)

**What it is.** The last row of the picker list, selectable but with a blank label; the first A on it shows `Master Chief (Halo 2)` and loads him, and a
RAM flag (static, not saved, not on the VMU) keeps the label until she leaves DREAMCAST MAGIC (the row and the label are 40's viewer piece). He exists
nowhere else in the game. Nothing about him goes in the README, CONTROLS.md or the menu hints: this section is his documentation.

**Source, and what OpenCE says.** The user's own Halo 2 disc (Xbox, cache version 8). OpenCE has no Halo 2: like the H2 Cortana, this is an asset
source for her request, never gameplay. The build needs `single_player_shared.map` (his tags) **and** `mainmenu.map` (his raw geometry and maps live
there) in `export/h2/maps`; a missing one stops `build_gallery.py` with the exact `tools/audio/xiso.py extract` command (`h2map.require_maps`).

**Pieces.** `tools/assets/h2map.py` (the reader: vertex layouts 0x08 / 0x06 / 0x04 / 0x02, the P8 bump format 17), `tools/assets/h2_chief.py` (the
entry and its hidden rows), `tools/assets/h2_chief_poses.json` (the three poses), `tools/assets/build_gallery.py` (`H2_SOURCES`, his row and the
hidden rows, the bump texels at data index 0xF4). Tests: `test_h2map.py`, `test_h2_chief.py` (+ `h2_chief_test.c`: every pose through `src/anim.c`),
`test_gallery_h2.py`.

**The model.** `objects\characters\masterchief\masterchief` at its best level, whole (no machine decimation): 3086 triangles / 2719 vertices minus the
44 emblem triangles (material 3 addresses the player emblem atlas; she asked for the shoulder pads without the ring), on his **own 33-node H2
skeleton** (not retargeted onto the Halo CE Chief). DCMD vertices carry two bones: his body section's third weights (at most 0.10) are dropped and
the pair renormalised. The visor gets the port's 4x / 16x tessellated alternatives (66 -> 264 -> 1056 triangles). Guns: the Halo 2 SMG
(`objects\weapons\rifle\smg\smg`, 690 triangles; the key art's guns: "I mean the SMGs"), one mesh rigid on each hand at the grip she posed.
Visible row: 4422 triangles.

**The poses (no animation).** Three one-frame base clips of his own graph, which the viewer's ANIMATION list shows (ICONIC first: row flag
START_FIRST): **ICONIC** = the Halo 2 key art, posed by the user herself on an armature built from his skeleton in Blender and read back exactly;
**POSTER** and **AIM** = script poses. Through the runtime's own animation code every vertex lands within 2 mm of its pose; ICONIC is 0.01 mm from her
Blender rig on average (1.8 mm at worst, three torso vertices that lost a third weight).

**The look (departures by her approval, tuned by eye with her).** Olive armour (the colour-change mask baked: red = primary olive, green = secondary),
the visor's uv island painted amber glass with the reflection as glints ("it looked like a lightbulb" with a glowing visor), a matte armour
reflection (env weight 0.30 facing / 0.10 grazing, gated off the black undersuit texels: "the black non-armour areas shouldn't shine"), metal_dirty
detail. The Halo 2 cache keeps his shader constants but not their names (templates `tex_bump_env_four_change_color` for the armour, `tex_bump_env`
for the visor); the tints come from those constants (an inference), the weights from her eye.

**The bump map (decoded by structure).** The H2 bump maps are P8: one byte per texel indexing a normal palette the cache does not carry. Decoded
2026-10-22 from the data: index 10 is flat (0-9 unused), and from there the palette is a sunflower (Vogel) spiral: the tilt direction turns by the
golden angle per index (measured against the diffuse map's own gradients), the tilt grows as sqrt(n), 0.8 at the last index; the radius law and the
handedness are a fit she validated by eye on a lit render. Stored as PVR S/R texels (Chief 256, SMG 128) under the base map's id at data index 0xF4,
row flag BUMP; the model bump pass that draws them is 40's piece (waits for the lead's go).

**Hidden rows** (catalog 0xFFFF, flag HIDDEN: never listed or loaded; on the disc for "crazy mods later", referenced by nothing): his lower levels L1-L4
(198 / 378 / 732 / 2124 triangles), the first-person arms (1660, 37 nodes, their own fp_arms map) and body (976), the SMG's lower levels (86 / 494).
They name the visible row's map ids.

**Size.** gallery.pak with his row and the hidden rows: 0.77 MB per disc. His maps are 398 KB: the 512 diffuse VQ with its own codebook (87 KB,
her "512 VQ"), the SMG map VQ (23 KB), the bump texels 160 KB (Chief 128, SMG 32), detail and the two reflection spheres raw (126 KB). No raw 16 bit
upgrade (lead 2026-10-22, 40's VRAM numbers: the viewer pool is about 1.24 MB after the 262 KB shadow list; with the raw 512 diffuse, 1141 KB of maps,
the 160 KB of bump did not fit). Pak budget 42 MB per disc (40 MB + 2 MB for this group, the lead's ruling).

## Size estimate (to be measured in G1)

- About 8-10 MB of gallery paks per disc. The full set is on both discs (user ruling 2).
- Biggest single resident model: the lifepod, about 180 KB VRAM (its two 512 maps with mips, plus detail/cube) and about 0.45 MB RAM of geometry.
- The backdrop sky adds up to about 0.5 MB VRAM. Both fit in the 640x480 pool with the menu shell unloaded.

## Open items

- Models not in export/3d (all disc 2): counted when G1 builds them.
- The menu restyle mock (G5) goes to the user first.
