# ONI DATABASE (extras model viewer + main menu restyle; named DREAMCAST MAGIC until her rename of 2026-10-27, the file keeps the old name)

Status: G0 design + census 2026-10-22 (session dc-halo-40), approved by the lead (dc-halo-3d) as an EXTRAS mode. Slice 1 coded 2026-10-22 (src/gallery.h, level.c level_gallery): the menu row, picker, viewer, grey / a10 space / map sky backdrops, mip bias, texcap exemption; it shows what the built paks hold (models_f top tier, baked maps). Slice 1b (2026-10-22): the gallery video profile (every VIDEO knob at max), the pivot camera (focus ray, lens to 5 deg, adaptive near plane), the VMU text and button toggle, the title music looping through every load. Slice 2 = G1 pak (super high + 512 + backdrops) and idle poses; slice 3 = G5 menu restyle. G1a (2026-10-22): tools/assets/build_gallery.py + gallery.pak (Chief super high, Cortana H2) read by level.c; the rest of the catalog follows (G1b characters, G1c vehicles, G1d weapons / props / ring). G1b (2026-10-22): the characters (HEROES, HUMANS, ENEMY) in gallery.pak with colour variants: build_gallery.py cc_variants / cc_copies (the actv change colours; step 2 models get one baked tinted copy of each armour base map per variant at data index 0xC0 + variant), pak row v2 (var_off, var_count), level.c gallery_vars and the COLOUR row of the panel. LIGHTS (2026-10-22): MORE row KEY + FILL / SUN, two fixed world lights through build_ctx's objlight_lighting_t path (zero VRAM), the room's bump light (level.c bump_setup, camera side) untouched; bump on models waits for 66's decode and takes the key direction. Pak row flags: bit 0 has animations, bit 1 (2) start on the first clip when the graph has no stand idle, bit 3 (8) has a bump map (else the HELP page says "NO BUMP MAP EXISTS FOR THIS MODEL ON THE XBOX"), bit 2 (4) hidden (never listed or loaded; catalog 0xFFFF; for later mods). Default clip (2026-10-22): a character starts on its stand idle, else any idle, else the first non damage / ride base clip (gallery_anim.h gallery_default_clip), bind pose only when nothing fits; clips authored far from the model (the Flood Keyes' idle stood 100 wu away) are re-anchored to the bind root (gallery_orient_anchored, limit 2 radii). D-PAD TURN: gallery.h gallery_spin_step (30 -> 240 deg/s over 1.2 s, stop within 0.09 s). ENV PASS FOR EVERY CUBE SHADER (viewer only; a departure: OpenCE's pixel shader reflects every soso with a cube map, the game draws it only for the Chief, vehicles and enemy sheen): convert_models.py GALLERY gives every model's opaque cube shaders ENV_LEVEL_FULL rows (vehicle_env_source + VEHICLE_ENV_SPEC) except the enemies in er.SHEEN_MODELS, which keep their sheen records. The HALO ring scenery's 2048 px base map is stored at 1024 (the PVR's largest side). FLOOR (2026-10-22): MORE row FLOOR ON / OFF (default ON): a plain matte light disc (gallery.h GALLERY_FLOOR_*) in the plane of the bottom of the model's box, fading to the backdrop grey at 3x the farthest camera distance; opaque list, flat colour, skipped while the eye is below it. Shadows (next) fall on it. ANALOGUE TRIGGERS (2026-10-22): controls_input_t.ltrig / rtrig (0..255) reach the viewer; the zoom rate is gallery_trigger_curve ((t - 23) / 232)^1.5 of the pull (0 under 9%) for an action bound to a pad trigger; a key or a button-only trigger zooms at full speed. BACKDROPS (2026-10-22): MORE > BACKDROP cycles SPACE and SKY (where the disc offers them) then nine untextured gradients (gallery.h gallery_gradients: DARK GREY first, GREY, BRICK RED, DEEP BLUE, FOREST GREEN, WARM COPPER, PURPLE DUSK, STEEL TEAL, WHITE STUDIO), each top / horizon / bottom with the horizon at a fraction of the height, drawn as two quads behind the model (no VRAM); the floor's rim fades into the horizon colour; the backdrop's name shows for 1.8 s when it changes (the HUD toggle hides it with everything else). The floor itself stays white-grey under the lights. VMU BIOS (2026-10-22): docs/plans/DREAMCAST_MAGIC_BIOS.txt -> tools/assets/gen_gallery_bios.py -> src/gallery_bios.inc (const table, gallery_bios.h gallery_bio_of); src/vmu_bio.h wraps a bio at 12 characters and schedules the vertical scroll (hold 2 s, a line per 0.9 s, hold, loop), src/vmu_font.h is the 3x5 font with the new . , ' ! ? ( ) / J K Q W glyphs, vmu.c vmu_bio_set / tick / stop write VMU 1 only, one write per step and 250 ms apart at most, never inside a load (the viewer's frame loop only). level_gallery sets the bio from the picker's selection or the loaded model. SHADOWS (2026-10-22, fixed 2026-10-26): no SHADOW row any more (her ask): the viewer draws FOGGY HILL (HIGH) (gallery.h GALLERY_SHADOW_DEFAULT = its position in video_shadow_order; the names stay for the serial log), with the FLOOR (no floor, no shadow). FOGGY HILL (HIGH) casts no volume, so no OP_MOD list opens for it. The viewer calls the game's own passes (draw_shadows, draw_shadow_volumes, fairy_capture, shadow_hero_capture, ws_capture, head_ss_prepare) with the floor plane as the receiver and the KEY light (leant to 45 degrees at most) as the room's lighting: the hooks in level.c (marked DREAMCAST MAGIC VIEWER HOOK: gallery_ground_trace instead of coll_trace_vision, shadow_lighting, shadow_in_cutscene, the light grid gates, shadow_options_set) are the only game code touched. VRAM: the PVR modifier list is open from the start of the viewer (8 word bins, 262 KB of texture RAM at 640x480 AA 2X, 131 KB without AA; logged by level_pvr_start); the three shadow textures are a few KB. The characters (any model with a humanoid skeleton, not Cortana) get the limb prisms or the WORLD SERIES mesh volumes, the rest the round blob and a caster prism; the floor and the model's own opaque parts receive. GAUGES (2026-10-22, viewer only; a departure: the game draws no meter shader and OpenCE draws one EMPTY at rest because its value is the weapon's heat / charge): a shader_transparent_meter (the plasma rifle and pistol heat gauge, the flamethrower's meters, the Warthog's gauges) is converted in GALLERY mode as an additive map with the gauge's bitmap (convert_models.py SHADER_METER, shader flag 32) and shown CHARGING: its brightness breathes in a slow sine between 0.25 and 1.0, period 2.5 s, on the texanim clock (it stands still while paused). NOT drawn: the Sentinel's shield (shader_transparent_plasma sentinel_shield: invisible at rest in OpenCE too, it flares only when the Sentinel is hit). HELD WEAPONS (2026-10-26, her ask): the Halo CE Chief holds the assault rifle, the Elite (ELITE) his energy sword; no other entry holds one. gallery.h gallery_entry_held names the weapon, gallery_held_maps cuts the entry's maps to the weapon's (the Elite's 0x19f to the sword's 0x09c), level.c loads the weapon beside the model into models[1]: gallery_held_load_row from gallery.pak's own row (the disc's gallery.pak holds every entry), gallery_held_load from the map's models.pak when there is no gallery.pak; the hand is the entry's marker (the Chief's "right hand", the Elite's sword "right hand elite", node 21) and gallery_held_pass draws it at the right hand with the composition capture_held uses (place * skin[hand] * bind[hand] * marker), as draw_weapon_mesh draws a dropped weapon, lit by the viewer's KEY + FILL. The Elite's start clip is `stand sword idle` (the default when the graph has no such clip). The energy sword's SH4DER blade follows the models.pak rebake (the sword's shader flag).
MENU WIDGETS (2026-10-22): the picker's tab strip (mw_draw_tabs), list rows (the shared gallery_row_draw: mw_selected_bar, mw_text_centre_y, mw_text_fit), scrollbar (mw_scrollbar_*) and help strip (mw_help_strip, the L / R / A / B chips) are menu_widgets drawn through the HUD sink (menu_sink_hud.c), the menus' look; the viewer panel's rows share the row drawer. The text roles take the menus' palette (MW_ITEM, MW_WHITE, MW_VALUE).

**DEPARTURE, not OpenCE.** OpenCE has no model viewer and no MCC/Infinite style menu. The user asked for both (2026-10-22). It is a separate
mode reached from the main menu. It never runs during a game, it writes nothing to saves, and gameplay stays byte for byte the same
(G2 adds a hash pin test). README and ROADMAP will mark it EXTRAS / DEPARTURE when it lands.

## What the user asked for

- A main-menu entry, ONI DATABASE (DREAMCAST MAGIC until 2026-10-27). It shows one model at a time, at the best quality the port can draw: Halo's best LOD, full-size textures (512 where authored), detail map and reflection on.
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

Each piece goes to the lead as `<patches>/40_<piece>.patch`, verified in a clean copy.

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
| characters/pilot | 1 | 2036t / 1747v | pilot_body 512x512 | idle (the clips of his own x30 cutscene graph, baked for the viewer, see Viewer fixes 2026-10-25) |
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

## Size estimate (to be measured in G1)

- About 8-10 MB of gallery paks per disc. The full set is on both discs (user ruling 2).
- Biggest single resident model: the lifepod, about 180 KB VRAM (its two 512 maps with mips, plus detail/cube) and about 0.45 MB RAM of geometry.
- The backdrop sky adds up to about 0.5 MB VRAM. Both fit in the 640x480 pool with the menu shell unloaded.

## Viewer fixes 2026-10-25 (her asks, via the lead)

DEPARTURE, not OpenCE: OpenCE has no model viewer. What the clips are, from the Halo CE tags (a10 antr `cinematics\animations\pilot\x30\x30`, 21 nodes, the same nodes as `characters\pilot\pilot`):

- **Pilot squashed.** His first viewer rows borrowed Cortana's graph, matched by node name; her skeleton is smaller, so his bones were placed at her proportions. a10's own bake of his graph keeps only the clips the cutscene plays (`death_pose`, the talk overlay), because the others are stored compressed and `convert_anims` skips those. `build_gallery.own_anims` bakes the clips of his tag itself with the compressed decoder (`anim_lib.load_antr(decode_compressed=True)`, `convert_anims.bake_values`): `idle` (50 frames, the start clip), `aye_aye_sir` (75), `heads_up` (170), `hell_if_I_know` (90). The model's 21 nodes all map onto the graph's 21 (`DCAR` unmapped 0), so nothing is re-weighted (`follow_parent` and `borrowed_anims` are gone). No clip is invented. Check: the graph's frame 0 bone offsets sit on the model's own bind offsets (mean 0.016 model units, the largest one the root, which the cutscene clip moves); Cortana's own graph on her own model reads 0.0002.
- **Cortana.** No synthetic or test clip exists in the pak builder or the viewer. Her answer: the flopping clip is `stand unarmed move-front` (the run that 50a7609 made her start clip). Her graph holds `stand unarmed idle%1`, `move-front`, `turn-left`, `turn-right` as base clips plus four overlays the list does not show. The run and both turns are left out of her list (`gallery.h gallery_entry_hidden_clip`); what remains is the idle (`stand unarmed idle%1`, 90 frames), and it is the start clip through `gallery_default_clip` (no named start clip).
- **AGE.** The viewer's AGE row is gone (`GUI_ROW_AGE`, `GUI_AGE`, the number helpers, the HELP line, the row state in `level.c`). The viewer uses the saved SETTINGS value as the video profile hands it over (`gallery.h gallery_video_profile`, `video_apply_options` -> `jig_set_age`), with the viewer's 10 % amplitude scale as before. The MODEL tab now holds only BUMP, DETAIL and COLOUR, so a model with none of them shows no MODEL tab (`gallery_ui_tabs`; L / R pass over it).
- **Female Spartans.** HUMANS gets `FEMALE SPARTAN` (OUTPOST body SPARTAN F) and `FEMALE SPARTAN, MARK VI` (the female player's body) as catalog 62 and 63 after the three marines, pak-only rows on the Chief's gameplay graph with the rifle run. Their tinted FIREFIGHT colour copies stay on the hidden body rows only.

## Gallery test pieces 2026-10-26 (her asks after the b2 gallery boot)

DEPARTURE, not OpenCE (a viewer test mode and a test image). GLOW and its MAX WHITE stay in the viewer; the energy sword's colour ramp and bloom that MAX WHITE shows at full are her approved change to the game's blade too (docs/plans/SH4DER_BLOOM.md), so NORMAL here is what the game draws.

- **Spec Ops held no sword.** `gallery.h gallery_entry_held` named only `characters\elite\elite`. `ELITE, SPEC OPS` (`characters\elite\elite_special\elite_special`, catalog 13) has the same `right hand elite` marker on node 21 as the plain Elite (catalog 12): both read from their gallery.pak rows. Both Elite entries now hold the energy sword at that marker. Minor / Major / Ultra are COLOUR variants of the one ELITE entry; COMBAT FORM, ELITE is a flood form and holds nothing.
- **LIGHT > GLOW** (`gallery_ui.h` GLOW, `level.c gallery_glow`): NORMAL / MAX WHITE, NORMAL on every visit, never saved. NORMAL is the game's look, and the viewer now also gives a held sword its light on the holder as the game does at OBJECT LIGHTING LIGHTS and up (`gallery_sword_light`: `sword_lights_update`'s omni light, cyan (0, 1, 1) x the blade pulse 0.85..1.00, radius 0.875 wu, gain `OBJ_LIGHT_GAIN` 1.6 x brightness; before it the viewer had no sword light). MAX WHITE: the blades white-hot with their structure kept (`sh4der_white`: the white-hot blade params, the white ramp and the big bloom, docs/plans/SH4DER_BLOOM.md; never a flat silhouette), the sword light white (1, 1, 1), steady, radius `GALLERY_GLOW_SWORD_RADIUS` 1.75 wu, same gain; Cortana's CORTANA2 levels a = `GALLERY_GLOW_CORTANA_BODY` 0.85 (game 0.56..0.62) and k = `GALLERY_GLOW_CORTANA_CORE` 1.00 (game 0.24..0.40), so her level is 1.0 wherever the core weight is 0.15 or more and the texture still shapes the rest. Her pass multiplies the texture, so 1.0 is her texture at full, not a flat white; true white on her would need another (additive) pass.
- **Cortana in the viewer**: one entry, `CORTANA` (her Halo 2 package, built onto both her tags `characters\cortana\cortana` and `characters\cortana\halo_enhanced\halo_enhanced`; one gallery.pak row). Her ANIMATION list: the bind pose and `stand unarmed idle%1` (90 frames, the start clip, which carries her breath); the run and the two turns are hidden by her earlier ruling.
- **The glow sliders** (her asks after the gallery-2..4 boots; `gallery_ui.h` `gallery_halo_sliders`, one array `level.c gallery_halo[GALLERY_HALO_SLIDERS]`, defaults on every visit, never saved; viewer only, the game reads none of them). Tabs of at most 5 rows, each set shown only for its model; a strip too wide for the panel scrolls (`gallery_hud_draw`: a window round the current tab, `<` / `>` at the cut ends). Every change prints `GALLERY SLIDERS ...` with all the values, and on these tabs small lines above the panel show them (`gallery_halo_readout`, each under 100 characters; she reads screenshots).
  - **Cortana** (`has_cortana`): **HALO** (BRIGHT, SIZE, FEATHER, DEPTH, HUE) and **XYZ** (X, Y, Z, DRAW): SH4DER-CORE's feathered disc (`sh4der_bloom_disc_feather`, 16 around: the centre and an inner ring at BRIGHT out to (1 - FEATHER) x SIZE, an outer ring at 0, so no straight or hard edge) at her chest core plus XYZ in her bind model space, carried by bip01 spine1 (node 6) when posed, pulled DEPTH toward the camera, on the HUE ramp, added after her translucent parts. DRAW (her ask 2026-10-27: the halos over her only, never through walls or the Chief): TEST, the default, is `sh4der_header`, depth tested with no depth write; every part of her is a translucent header with no depth write (`make_headers` tr / add / add_full), so only opaque geometry hides a halo, and DEPTH pulls it toward the camera so the list sorts it after her. ON TOP (the gallery-3 mode, kept for comparison) is `sh4der_header_top`, depth compare ALWAYS, its depth pushed nearest (`emit_z_scale`): over everything, walls included. The disc faces the camera and rides its node; no orientation lock was needed. **INNER** (LIGHT X / Y / Z, LEVEL, RANGE): a point light in her bind space adding HUE x LEVEL x (1 - d^2 / RANGE^2) to her vertex level in `cortana2_part_vertices`. **HEAD** / **HXYZ**: a second halo block (`GH_HEAD`, the same nine values) drawn the same way, its XYZ also from the chest core in bind space, but carried by her head node (`GALLERY_HALO_HEAD_NODE` 12): in the bind pose it lands on the same spot as the chest anchor would, and posed it follows her head. No inner light of its own (her head readout had LEVEL 0). **HIPS** / **PXYZ**: a third block (`GH_HIPS`), XYZ from her pelvis's bind origin (`cortana2_pelvis_bind`), carried by the pelvis (`CORTANA2_PELVIS_NODE` 0). **HAND** / **HAXYZ**: one block (`GH_HAND`) drawn twice, at bip01 l hand (node 35, bind origin -0.0088, 0.0391, 0.0989) and bip01 r hand (node 36, -0.0085, -0.0391, 0.0984), each carried by its hand; Y (her left / right) is mirrored for the right hand, so one set stays symmetric. The node indices are read from her own tags, not the biped template: a10 `characters\cortana\cortana` and b40 `characters\cortana\halo_enhanced\halo_enhanced` list the same rig (pelvis 0, spine1 6, head 12, l hand 35, r hand 36), and the hands' bind origins come from the same tag (`tools/assets/h2_cortana.py` `load_h1` / `bind_worlds`; the pelvis's agrees with `cortana2_pelvis_bind`). Defaults: her presets, chest from the gallery-6 image `H b0.55 s0.020 f0.60 d0.010 h230 top1 | XYZ 0 0 0`, `L 0 0 0.025 l0.15 r0.09`; head from the gallery-4 image `HD b0.60 s0.010 f1.00 d0.015 h250 top1 | XYZ 0 0 0.030`; hips and hands from the gallery-7 image, `HP b0.55 s0.015 f0.60 d0.040 h250 top1 | XYZ 0 0 0` and `HN b0.50 s0.005 f1.00 d0.020 h240 top1 | XYZ 0 0 0` (her final presets, 2026-10-27). LIGHT > GLOW opens on NORMAL for every entry, Cortana too (a MAX WHITE default for her was tried in gallery-7 and dropped on her word). Each halo is one contiguous block, so baking per model later is one memcpy. **SHADE** / **BONE1..3** (her ask 2026-10-27, the viewer first). Is SH4DOW on her? Not as a self shade: the soft limb shade, the shadow volumes, the soft groups and the viewer's hero shadow all skip her (`m->cortana` in their gates); her body is lit only by `cortana2_part_vertices` (the breathing chest light, and the viewer's INNER). SHADE puts the camera in the light's place: per vertex of her alpha parts, f = her bind normal . the unit vector to the camera in that vertex's node space (`cortana_shade.eye[node]`, the view origin through the node's rows, as the sword's bloom), s = smoothstep(f / FEATHER), colour += HSV(HUE, SAT) x INTENSITY x s, only where the vertex's node is in a group switched on (`cortana_shade_group`: her 41 nodes from her own tags, face frames and neck with the head, the hair frames as HAIR, fingers with the hands). Cost in her existing pass: about 30 FPU ops and one FSRRA a vertex, plus the per node eye (41 nodes x about 15 ops) once a draw. SOLID: the PVR modulates the texel's alpha by the vertex alpha, so her own pass cannot make a see-through band more opaque; SOLID draws her alpha parts a second time untextured and additive (`sh4der_header`) at that glow x SOLID, which lights the bands. That doubles her alpha parts' transform and submit (about her tier's vertex count again). Defaults: INTENSITY 0 and SOLID 0 (off), every group on. To ship in the game: the colour term is cheap (the same per-vertex cost on her draws only); SOLID is the expensive half (a second pass of her body every frame she is on screen). **RIM** (her option B; the viewer only): a faint additive Fresnel rim, the stand-in for Halo 2's bumped_environment_additive, as its own pass of her alpha parts (`gallery_model_pass`: `cortana_shade.rim_pass`, `draw_tier = MODEL_TIER_PERFORMANCE`, `sh4der_header`): per vertex c = n . v (the same per-node eye as SHADE), f = c^2, colour = mix((0.92, 0.99, 1.00) x 0.15, (0.65, 0.88, 1.00) x 0.10, f) x INTENSITY (the lead's mock tints, without its cube map). RIM toggles it, OFF by default. Note: her gallery.pak blob has ONE geometry and no tier table (row 0: 1 permutation, 1 geometry, tier count 0), so `MODEL_TIER_PERFORMANCE` is the mesh she is drawn with, not the 1135-triangle Performance cut; to draw the rim on that cut, build_gallery.py must stage her tier ladder into her row (the base geometry the Performance mesh, as in the map paks) and the rim pass then picks it with no code change.
  - **The energy sword** (`has_sword`: held or the entry): **SWORD** (SIZE x the whole bloom, BRIGHT x the ribbon's levels, WIDTH x its width, LENGTH its tail past the tip, FEATHER its soft share), **TIP** (TIP SIZE, TIP BRIGHT x the disc, FLARE its side-on floor), **TINT** (FADE: the blade's base fade length, `sh4der_blade_params_now` fade_x0 and the bloom's root; HUE; TINT mixes the HUE's ramp into the texture's, `sh4der_ramp_of`, 0 the game's). `sh4der_bloom_viewer` applies them; on MAX WHITE the multipliers apply and LENGTH / FEATHER / FLARE replace MAX WHITE's own only once moved off the default. **ROT** (ROLL about the blade's axis, YAW, PITCH about the hilt, degrees) and **TPOS** (TIP X / Y / Z: the tip disc moved off the blade tip in blade space, up to 0.4 wu, detached like a halo): `sh4der_bloom_aim` moves the disc's vertices and then turns the whole mesh about the hilt (SH4ZAM `shz_quat_from_rotation_zyx`: roll first). **OSC**: SPEED scales the viewer's own clock (`gallery_osc_s`, which `sh4der_tick` returns in the viewer: the tubes' turns, the knot's passes and the pulse all follow; 0 holds the frame), AMOUNT is `glow_amp` (the game's 0.45; MAX WHITE keeps its 0.20 until moved), PULSES is `pulses` (the game's 2 a 6.4 s period), DETAIL / DEPTH drive SH4DER-CORE's new `ripple_freq` / `ripple_depth` (DETAIL ripples between the blade's base and its tip, travelling one ripple a pulse; 0 ripples, the game's, leaves the intensity untouched). The existing params cover the rest of 'detail' too (2 tubes and 1 blocker a sword, `SH4DER_TUBE_MAX` / `SH4DER_BLOCKER_MAX` 2, their turns and passes), but none of them made ripples along the blade, hence the new param. The tip disc has 8 rim vertices now (no hexagonal flat), the ribbon tapers to 0 at its edge and tail. Defaults: her tuned values from the gallery-7 image (`S s1.00 b0.20 w1.50 l0.12 f1.00 | T s0.60 b0.50 fl0.70 | C fd0.355 h230 t0.70`, `R r0 y0 p0 | TP 0 0 0 | O sp0.80 a0.90 pu6 d16 dp1.00`); the GAME's sword takes them too (her yes 2026-10-27): `level.c sh4der_tuning` is filled from the same table's defaults and `sh4der_knobs` hands the draw either the viewer's live sliders or it (`sh4der_bloom_tune`, `sh4der_blade_params_now`, `sh4der_ramp_of`, `sh4der_bloom_aim`, and `sh4der_tick` x SPEED in the game), so the game and the viewer's defaults cannot drift. The sword as first shipped was `S s1.00 b1.00 w1.00 l0.10 f0.86 | T s1.00 b1.00 fl0.15 | C fd0.065 t0.00`, `O sp1.00 a0.45 pu2 d0` (the table's comments name the library's base values). The ripples (DETAIL 16) cost one fsca a sword vertex, accepted. The bridge's values stay the viewer's. On MAX WHITE, LENGTH / FEATHER / FLARE / AMOUNT replace MAX WHITE's own only once moved off these defaults.
  - **The torpedo bridge** (`has_bridge`: the entry's texture animation reads a device input): **BRIDGE** (DECK, ENERGY). The energy deck (a30 tag 1924, shader 2, additive) fades with function `bridge power` on input A = the machine's position (clip-normalise 0.5..1, `tests/texanim_device_test.c`); the viewer has no machines, so `texanim_object` gives it a device at power 1 and position DECK (default 1: the deck fully lit), and ENERGY scales the device-driven values. **HUE / TINT** multiply the deck's colour per channel (`ta_rgb` in `texanim_part_apply`, mixed from white by TINT). **PULSE** (SPEED, AMOUNT, FLOW, PHASE): test knobs with no counterpart in what the port draws. The deck's one texanim record (index 2) only fades: `fade_src` A out (`bridge power`, wave `one`, no period) and no u / v / r animation, so there is no oscillation to scale. CE's moving light is in the shader's three sliding layers (`bridge energy pulse`), which the port does not draw (one texture per shader; docs/CAMPAIGN_PRESENTATION.md "Device inputs"). In the viewer `texanim_part` multiplies the gain by 1 - AMOUNT x 0.5 x (1 - cos 2 pi (turns + PHASE)) (turns advance at SPEED cycles a second) and adds FLOW's scroll to the u offset (u[2]), forcing the uv pass for this fade-only record (`ta_force_uv`). Defaults: her tuned values from the gallery-7 image, `B deck1.00 e2.30 h150 t1.00 ce0 | P sp1.20 a0.35 fl0.00 ph0.35`; the GAME deck takes the same values (her ask 2026-10-27: `texanim_part` / `texanim_object` read `sh4der_knobs`, the viewer's sliders or `sh4der_tuning`; a departure with no CE source, docs/CAMPAIGN_PRESENTATION.md). **CE PULSE** (BRIDGE, OFF by default): the shader's real three `bridge energy pulse` layers (bitm 1933 on maps 1..3 of schi 1931, v slide 10 / 6 / -16 s, v scale 5 / 3 / 1, colour function add, the shader's fade A out). `texanim.py layer_rows` / `extend_layers` write them as an optional DCMD v3 table (@104 offset, @108 count, 96 B rows: the bitmap tag + a texanim record), for GALLERY conversions only (`convert_models.py`), so the game's a30 / c10 paks stay one texture per shader until she says; `build_gallery.py` stages their bitmap and renumbers the tag; `level.c load_model_texanim` reads the table, `draw_regions` draws each layer as its own added pass over its part while `ta_layers_on` (set only by the viewer) is on, `texanim_part` evaluating the layer's record (its slide, the shader's fade). How they combine: PULSE, HUE and TINT act on the deck's base layer only; ENERGY scales the device values, so it brightens the CE layers' fade too. Cost in the viewer: the deck's part three more times (transform + submit), one 64 px VQ texture. The CE-faithful way to get the motion is drawing those pulse layers as a second additive pass, which needs her yes. The deck's geometry does not slide in the viewer. **Needs a gallery.pak rebuild**: the shipped one (2026-10-26 18:48) predates the device-input marking (e64282c), so its deck reads `in_kind 0` and neither the BRIDGE tab nor the feed triggers until `python tools/assets/build_gallery.py` is run again.
- **The sword's light adds a FAIRY cone** (her ask after gallery-3, the viewer first, then the game on her yes): `gallery_sword_light` records the held sword's light, and `fairy_capture` appends it as one extra LAYER of the character on show (the holder; never the main cone), inside the existing caps (4 lights a foot, `SHADOW_FOOT_LAYER_FRAME`), weight `shadow_foot_layer_weight(distance, SWORD_CONE_REACH)`. The cone has its own reach, 2.0 wu (GLOW MAX WHITE 4.0), because the light's 0.875 wu would leave a cone from the hand to the feet almost invisible. The game counts it too (her ask): `fairy_capture` outside the viewer adds each held sword's light (`sword_lights[]`, reach `SWORD_CONE_REACH`) as an extra layer of the characters it reaches, replacing the weakest candidate when they are full; it is never the main cone (`DYNLIGHT_F_PORT_HELD`), since OpenCE casts one shadow an object.
- **Gallery-only image controls**: the image starts in the DUAL STICK scheme with INVERT Y on (`menu.controls.invert_y = 1`, which the viewer camera reads for the right stick; `src/main.c`, her only image, no menu to change it); the game's default (SOUTHPAW, `menu.c`) is unchanged.
- **Gallery-only image** (`make gallery`, docs/BUILD.md): `HALO_GALLERY_ONLY` main boots into `level_gallery` and enters it again when it is left; the disc is `tools/stage_gallery.py`'s list only.

## Open items

- Models not in export/3d (all disc 2): counted when G1 builds them.
- The menu restyle mock (G5) goes to the user first.
