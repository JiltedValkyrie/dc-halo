# a10 (Pillar of Autumn) asset pipeline

All assets are converted from the user's own Xbox disc (`HALO_XISO` in `config/config.local`); nothing is committed.

```
python tools/assets/build_a10.py          # everything, stages assets_build/disc/ (menu files + a10/ + a30 and every other built map)
make disc                                  # (or tools/build-game.ps1) uses assets_build/disc when assets_build/disc/a10/map.bin exists
```

The other nine maps are built by `tools/assets/build_map.py` (docs/MAPS.md). The runtime reads every map from
`map_root()` (`/cd/<map>`, `src/map.c`); the table below is a10's.

Individual steps (all take `--map a10`): `halotags.py inventory|dump`, `convert_bitmaps.py [--preview]`,
`convert_bsp.py [--obj]`, `convert_models.py [--obj]`, `export_tags.py`, `convert_video.py`, `tools/audio/convert_audio.py`.

Staging copies only runtime files: `build_map.disc_file` refuses `.json`, `.png`, `.obj`, `.md`, `.txt` and `.py` files and
anything under `assets_editable`. The json files named below stay in `assets_build/<map>/` for the PC tools and the map editor.
Shared reader: `tools/assets/halotags.py` (generic tag walker driven by Invader's definition JSON in
`build/invader-reference/src/tag/hek/definition/`).

| Output (`a10/` on disc) | Source tags | Format |
| --- | --- | --- |
| `tagindex.bin` | all 3357 tags | `DCTI` + `{class[4], name_off, reachable}` + names. **Tag index is the id used by every pak.** |
| `fonts.pak` (disc root, `/cd/fonts.pak`) | 4 `font` (`ui\interstate`, `ui\large_ui`, `ui\small_ui`, `old tags\internal system plain`) | `DCFT`: per font metrics, Latin-1 map, glyph table, 8-bit coverage atlas (`convert_fonts.py`, format in its docstring). Drawn by `src/font.c` for the menu, loading screen and HUD text; the BIOS font is only a fallback. |
| `bitmaps.pak` (+ `bitmaps.json`, PC only) | 485 `bitm` | `DCBM`, 32-byte entries, PVR textures: twiddled, mipmapped, VQ (≥32px), RGB565/ARGB1555/ARGB4444; default 128px, except original 512px first-person hands, nine named high-detail base maps at 256px, the PoA `panel strip` 1024x128 rectangle, and separately budgeted a30 vehicle maps; 64 sprite/cube, 256 UI/lightmap, 512 sky. Detail maps: 128px, always RGB565, mips faded to grey like the Xbox tool (`detail_fade`, OpenCE `bitmap_extract.c`), VQ codebook entry 0 pinned to exact grey ([DETAIL_MAPS.md](DETAIL_MAPS.md)). Rectangles are rows or columns of twiddled squares, no mips. The cube map of the Chief's visor shader (tag 222) is baked into one 128 px RGB565 sphere map of the world direction (no mips, no VQ) instead of its first face; other cube maps are unchanged. Sprite sequences in json. 3D textures and unsupported height/vector maps are skipped. |
| `bsp/*.dcb` | 9 `sbsp` | `DCBS` v5 render chunks per cluster x material, Halo's own triangles as halo-64 keeps them (`--ratio < 1` decimates, but MeshLab collapses stretch textures), wound for back-face culling, stored as strips (~1.9 vertices per triangle), lightmaps baked into vertex colour (`--lm-gain`), 32-byte PVR-ready vertices, portals, player start. v5 adds a `detail_layers` side blob (header words 108/112; 2 layers x 20 B per material: detail bitmap, uv scale, far distance, blend function; [DETAIL_MAPS.md](DETAIL_MAPS.md)). Older v2-4 files load without detail. |
| `models.pak` | 76 `mode` | `DCMD` skinned models: nodes, regions/permutations (best + lowest LOD), markers (every instance of the model-level markers with its region and permutation, e.g. "right hand", "primary trigger"; 388 on a10), 24-byte vertices, per-shader base bitmap and blend kind. Part flag bit 15 = cinematic only (see below). Version 2 adds a detail table: header `@72` offset u32, `@76` count u32 (= shader count), 32 B aligned after the indices, one 20 B entry per shader in shader order, struct `<I3fBBH` = detail bitmap tag (`0xFFFFFFFF` none), su, sv (applied to the runtime base uv, shader map scale folded in), far_sq (3.4e38 unlimited, 0 ineligible), func (0 `2ab`, 1 `ab`, 2 `a+2b-1`), mask, flags (bit 0 eligible). v1 blobs (custom models, `@72/@76` zero) have no detail. `refresh_materials.py` keeps the table byte-identical and refuses a kind change under an eligible layer ([DETAIL_MAPS.md](DETAIL_MAPS.md) Object detail). Optional env table (the Chief visor reflection): header `@80` env_off u32, `@84` env_count u32 (zero in every older blob; the version stays 2), 56 B per shader after the detail table, written only when a shader qualifies; the vertex pad byte carries that part's reflection mask; env record word `@52` = the lowest quality level that draws the shader (0: 1); part record bytes `32..35` (the old pad) = u16 index + 1 of the visor part's 4x and 16x tessellated alternatives, which are parts at the end of the part table that no geometry lists (the Chief: +1138 vertices, +2080 triangles); the two reflection sphere maps in `bitmaps.pak` (visor tag 222, armor tag 43 on a10) are 128 px RGB565 with the mip chain, 43,696 B each ([CAMPAIGN_PRESENTATION.md](CAMPAIGN_PRESENTATION.md) Chief visor reflection). |
| `weapons.bin` | the map's `weap` (8 player kinds), grenades, `actv` variants, palette items, projectile and `jpt!` damage effects, the matg difficulty rows, unit `coll` bodies | `DCWP` **version 4** (version 2 at M1, 3 at W1): weapon / trigger / grenade / actor variant / pickup / projectile / response tables, plus (v4, 2026-10-17) an 80 B header, the 20 x 4 matg difficulty rows (320 B), one 192 B AI firing and vitality record per variant, deduplicated 140 B damage definitions (33 material modifiers each), 4 damage slots per projectile, and 512 B body records (vitality, shield recharge and stun, materials, head height bands per view) per distinct unit and for the player's cyborg; 14.5-31.3 KB per map. The loader refuses v2, v3, v5 and any malformed v4 (`level.c` then falls back to the built-in pistol and rifle), so a v3 file in `assets_build/disc` must be restaged. Layout: the header comment of `export_weapons.py` and `src/weapon.h`; `export_weapons.py`, docs/WEAPON_AUDIT.md M1, W1 and "Difficulty, enemy fire and headshots". |
| `map.bin` | `scnr` starting profile, skies, hud messages and hud warning sound tags | `DCMI` version 2, 228 bytes: the per-map facts the runtime once hard-coded for a10 (`export_map_info.py`, docs/MAPS.md). |
| `anims.pak` `DCWC` | 4 biped `antr` | key `0xC0000000 | antr`: the `stand` seat's weapon classes, label -> idle / move-front clip (`convert_anims.py bake_stances`); the actor stance by weapon (docs/IMPOSTORS.md held weapons). Held weapon models get 512 px impostor atlases (`bake_impostors.py`, from `weapons.json`). |
| `anims.pak` `DCDA` | 5 biped `antr` (marine 239, captain 413, elite 2438, grunt 2664, the cyborg 1393) | M4, key `0xA0000000 \| antr` (additive: DCN2, DCAR, DCWC, DCDV are unchanged; an absent key means the old death). Blob `'DCDA'`, 2.7-11.4 KB per graph: 32 B header (`table_count` u16 = 176, `clip_count` u16 = the graph's DCN2 animation count, stand-seat `airborne-dead` s16 and `landing-dead` s16, `variant_count` u16, `flags` u16 bit 0 = every variant row identical, `table_off`, `clips_off`, `variants_off`, `info_off` u32); the OpenCE `unit damage` table as s16[176] (raw index `((type*4+dir)*11+part)`, type s-ping / h-ping / s-kill / h-kill, dir front / left / right / back, part gut / chest / head / l-arm ... r-foot, value = DCN2 clip, -1 none); per clip 16 B `{weight f32, next s16, main s16, info_type u8, flags u8, info_frames u16, info_off u32}` (the permutation chain: `relative weight` is cumulative, `main` = `runtime_parent_animation_index`, flag bit 0 = damage clip); per biped tag 24 B `{bipd tag u32, soft, hard, hard_death f32, soft_ticks u16, hard_ticks u16, flags u32}` (row 0 is the default; ticks are seconds x 30; flags resists pings / does not reorient / no dying airborne); then the raw float32 `frame_info` (root motion) of the damage clips. Layout in the `convert_anims.py` docstring, reader `anim_damage_*` in `src/anim.c`. a10 holds 132 populated entries for the grunt and cyborg (no s-ping, no h-ping) and 176 for the rest; other maps get their rows with `build_map.py --all --only anims`. WEAPON_AUDIT.md M4. |
| `anims.pak` `DCFA` | the same 4 `antr` that have a fire clip (marine, elite, grunt, cyborg; captain, cortana and the cinematic graphs have none) | M4, key `0xE0000000 \| antr`, 144-420 B on a10. Blob `'DCFA'`, `label_count` u16, `chain_count` u16, per weapon label of the `stand` seat 28 B `{label char[16] lower case, clips s16[6]}` (the six weapon-type overlay slots in OpenCE `overlay_action` order: fire-1 = type slot 4, fire-2 = 5, charged-1 = 6, charged-2 = 7, chamber-1 = 2, chamber-2 = 3; DCN2 clip, -1 none), then per chain clip 8 B `{clip s16, next s16, weight f32}`. Self-contained so a graph without a DCDA row still works. Reader `anim_fire_find` / `anim_fire_pick`. |
| `anims.pak` `DCMA` | every biped `antr` with a `stand` seat (a10: 239 marine, 413 captain, 399 and 1919 have a mouth clip; the Chief's cinematic graph 1911 and the elite 2438, grunt 2664 and cyborg 1393 graphs have none: -1) | Key `0x60000000 \| antr`, 8 B: `'DCMA'`, `int16` DCN2 clip, 2 spare. The `stand` seat's slot 10 (OpenCE `_unit_seat_animation_mouth_aperture`, `stand talk`); -1 none. The clip has ONE frame and keeps the tag's own animated-node flags (`convert_anims.py bake_values tag_flag_clips`, the one clip that does: the change-between-frames rule of every other clip left it with no node, which made the baked mouth a no-op). Reader `anim_mouth_find`; `tests/test_anim_mouth.py` checks the built clips move a node. |
| `anims.pak` `DCVS` | a30 only (a map whose campaign module declares `VEHICLES`; a10 and every other map have none): the 6 palette vehicles' graphs and the biped graphs that can sit in their seats | P-B1, key `0x20000000 \| antr` (the DCDV prefix: a tag index is a machine's graph or a vehicle's / biped's, never both, `convert_anims.py` raises on a duplicate key; the magic tells the blobs apart). `'DCVS'`, version u16 (1), kind u16. **Kind 0** (a vehicle's own graph; the Warthog antr has no node list, so the graph nodes are the model's 18, like a machine): 24 B header `{steering s16, ground_speed s16, suspension_count u16, pad, steering_frames u16, ground_speed_frames u16, yaw_bound f32}` then `suspension_count` x `{mass point s16, clip s16}`; the clips are DCN2 indices of `0x80000000 \| antr` (Warthog: steering 3 frames, ground-speed 4, 4 suspension overlays of 2 frames). The steering overlay is OpenCE's aiming-screen grid (`aiming_screen_apply`), kept as one symmetric yaw bound (0.6109 rad per frame). **Kind 1** (a rider graph: the cyborg 396 B, marine 684 B, grunt 396 B, elite 540 B): 12 B header then 48 B rows `{label[32], enter, exit, idle, acc_front_back, acc_left_right, acc_up_down, look s16, flags u16}`, the antr seat's animations 7, 8, the first weapon class' 0, and 2, 3, 4, 9 (`units.h _unit_seat_animation_*`) as DCN2 indices of the SAME biped graph. **The seated Chief costs no new clip data**: the cyborg's 778,168 B graph already carries every antr clip, the 27 clips of the Warthog / Pelican seats are 86.2 KB of it, so `PLAYER_BODY_LIMIT` is untouched (824 KB of 1024). Layout in the `convert_anims.py` docstring. |
| `vehpaths.bin` | a30 only (`recorded_paths.py --pack`, build_map step `vehicle-paths`, staged to `a30/`; 96,036 B since P-C3 for the 4 `foehammer_*` chains and the 13 scripted c_dropship chains = 38 paths; 28,052 B / 9 paths after P-C2) | P-C2 `DCVQ` v1: `'DCVQ'`, version u16 (1), count u16, then 12 B rows `{object name index u16 (campaign `object names`), recording u16, offset u32, size u32}` sorted by (name, recording), then the P-C1 `DCVP` v1 blobs (32 B header + 14 B keys at stride 4: the scripted ship's object position and orientation quaternion). Read by `vehicle_paths_load` (`src/vehicle.c`), loaded by `vehicle_defs_load` in `src/level.c` (missing or refused: the ships stay at their placements). The dropship chains are in it since P-C3 (the c_dropship is in `kinematic_mask`). Details: [VEHICLES.md](VEHICLES.md) "Pelican and cargo" |
| `vehicles.bin` | a30 only (`export_vehicles.py`, build_map step `vehicles`, staged to `a30/`; 14,824 B for 6 types and 31 placements) | P-B1 `DCVH` v1: header 52 B, then per-type rows (184 B: tags, jeep / plane type, flags, speeds and turn limits in radians, bounding sphere, 5 `lod_cutoff` by index, table ranges, steering / ground-speed clips, marker indices), physics (152 B), mass points (60 B, 82 in all), powered points (28 B), suspension (12 B), seats (152 B: exact label, marker, flags, rates in rad/tick, camera track, `enter_offset`, bit 31 not enterable, `icon_text` since P-B4; the type row's former pad holds the vehicle's), placements (44 B, the 31 `.pl` vehicle rows with their object name, `not placed` word and BSP mask), the camera tracks (108 B = 9 control points x i j k) and the 32 `matg` ground material scales (20 B). Written from the cache tags (Invader names) plus the built `models.pak` (marker indices), `anims.pak` and `bsp/*.dcb`; refuses a build over 64 KB, over 6 MB of vehicle models + bitmaps, over 256 KB of vehicle anims or over 1 MB of vehicle textures in one BSP. Reader contract and every field: the `export_vehicles.py` docstring, [VEHICLES.md](VEHICLES.md). `vehicles.json` (the decoded twin and the budget report) stays on the PC. P-B3 reads the file in `src/level.c` (`vehicle_defs_load`); next to it `a30/vehicle_preview.flag` (one byte, written by staging only when `DC_VEHICLE_PREVIEW=1`, removed by every restage) makes the dev image create the Warthogs at load. |
| `anims.pak` | 9 antr graphs (marine/crewman/captain, cortana, pilot, grunt, elite, pistol and rifle first person) + 12 model maps | `DCAP` of `DCN2` graph blobs (key `0x80000000 \| antr tag`: node tree, animations, first-person slot table) and `DCAR` maps (key = model tag, or `0x40000000 \| fp weapon model tag` for the Chief's hands: model node -> graph node by name). Built as the engine does it (OpenCE `model_animations.c`, `first_person_weapons.c`): graph matrices from the graph's own tree, then `skin = graph[map[i]] * inverse bind`. Runtime: `src/anim.c`, `src/fp_weapon.c` (state machine, move/turn/push-back overlays, cross-fades), SH4ZAM XMTRX math. Compressed (cinematic) graphs are skipped. Machines (doors, platforms, gears): every `scnr` machine palette entry with a model and an animation graph gets a graph, a model map (nodes taken from the model when the antr lists none) and a `DCDV` blob under key `0x20000000 \| antr tag`: `'DCDV'`, int16 position animation, int16 power animation (DCN2 animation indices, -1 none; from antr `devices[0].animations`). The DCN2 animation rows keep their 48 bytes; the old 4 pad bytes now hold `left_foot u8, right_foot u8` and 2 spare bytes (the antr `left/right foot frame index`, `anim_foot_frames`; old files decode as 0 0 = no footstep, docs/AUDIO.md Footsteps). Runtime: `anim_device_find`, `pose_device` in `src/level.c`. |
| player body (M4, no new pak row) | `characters\cyborg\cyborg` mode 1386, antr 1393, bipd 3103 (a10 tag indices) | The Chief's third person body for the player's corpse. Nothing was added to the paks: `models.pak` already packs every `mode` (19 nodes, 56,656 B), `anims.pak` already holds graph key `0x80000000 \| 1393` (DCN2, 195 clips, 778,168 B), its `DCDA` (8,440 B on a10, s-kill front gut = row 88 = clip 102, 69 frames) and `DCWC` (268 B), and the rig map `DCAR` of model 1386 (32 B; on a10 it names the empty cinematic graph 1911, whose 19 node names and parents equal 1393's, so the loader takes the map from key 1386 and the graph by name from 1393). The Chief tint is baked into the shared 128 px VQ 565 base bitmap (a10 tag 1388, 7,510 B VRAM). Cost per map: **843,564 B RAM (824 KB: 56,656 + 778,168 + 8,440 + 268 + 32) of the 1 MiB `PLAYER_BODY_LIMIT`, 7,510 B VRAM, one `MAX_GRAPHS` slot** (limit 48; a10 areas use 9-18). `tools/assets/player_body.py` (`check`, called by `build_a10.py` and `build_map.py` after the anims step) fails the build when a piece is missing or the RAM is over the limit, and prints the budget line; the asset floor of every area now counts the body and the graph-sibling rows (worst area a10b 9.09 MiB, 8.34 MiB without the body). A death-only graph would be about 112 KB (not built). `PLAYER_BODY_LIMIT` is a port-chosen ceiling, not a measured one (HYPOTHESIS: the extra 0.8 MiB fits; read the VERBOSE PEAK of a10b on the first boot). |
| `hud_sprites.pak` | the `ui\hud` / scope `bitm` sprite sequences of `bitmaps.json` | `DCHS`: per bitmap the sequences, the sprite rectangles (plain bitmap sequences become whole-bitmap sprites) and, for the meter bitmaps, pip band tables (one threshold alpha per pip, straight-edged quads). `tools/assets/export_hud_sprites.py`, read by `src/hud_game.c`. docs/HUD.md. |
| `tags.pak` | scnr, matg, shaders, objects, actors, dialogue, animations, collision, effects, UI, ... (1191 tags) | `DCTG`; original Xbox struct layout with rebased pointers (see header of `export_tags.py`). Scripts (hsc) are the scenario's syntax-node and string data, untouched. Staging strips the `sbsp` blobs (`build_map.strip_sbsp`): the console reads BSPs from `bsp/*.dcb/.dcc/.dcv`, so the staged a10 `tags.pak` is 7.4 MB instead of 38 MB. |
| `bsp/<name>.dcc` | collision BSP of each sbsp (nodes + planes + two-sided sheets + a material byte per plane, 110-900 KB) | `DCCB` v4 (v3 coll models keep v3, v2 hull-only still loads): solid-leaf tree, planes 16-byte aligned for FIPR, v4 appends `plane_material` u8[plane_count] (padded to 4; the OpenCE `runtime_physics_material_type` of the surface that covers most of the plane's floor-facing area, 255 NONE) and stores each sheet's material in its last word; `bsp/<name>.materials.json` (PC only) is the walkable-area census per material. See `tools/assets/convert_collision.py`, docs/AUDIO.md Footsteps. Runtime: `src/collision.c` (exact point sweeps, sphere approximated by 14 sample points; walls, ceilings, slopes, stairs). |
| `audio/{music,dialog,cutscene}.bin` | 1468 `snd!` | AICA ADPCM paks (streamed from CD; sfx and dialogue 11025 Hz, music and cutscene 22050 Hz), see `docs/AUDIO.md`. The manifest stays on the PC. |
| `sfx/sfx_{common,script,<bsp>,play}.bin` + `sfx_index.bin` (DCSX v2) | sfx-category `snd!` | The sound effects split by residency group (`tools/assets/sfx_areas.py`: tag dependency walk from globals, scenario and per-BSP placements) with per-area preload lists (`sfx_areas.json`, PC only); each tag is stored in one group, `play` holds the feature blocks (docs/AUDIO.md Sound core). |
| `sfx/footsteps.bin` | biped foot tag -> sound per event and material | `DCFS` v1 (`tools/assets/export_footsteps.py`, `src/footstep.c`): 112 B header (counts, player foot, landing velocities and times, the player's 16 move clips as frames/loop/left/right), feet `u16 snd[6 events][32 materials]`, biped model tag -> foot, sound tag + gain. The sounds it names are the `footsteps` block of the `play` group (3 permutations per sound). docs/AUDIO.md Footsteps. |
| `sfx/ambient.bin` (DCAB v1) | sbsp background sound palettes, sound scenery | Tables for `src/ambient.c`: bed lsnds and tracks, ssce placements per BSP, detail sounds, cluster PAS data. The loop and detail clips are `play` blocks `ambl<n>` / `ambd<n>` in `sfx_play.bin` (mono, at most 65534 samples). `tools/assets/ambient_bank.py`, docs/AUDIO.md Ambient. |
| `sfx/aivox.bin` (DCAV v1) | unit dialog (sound class 19) `snd!` of the a10 actors | Voices, slots (vocalization -> sound tag, `sound_timer` ticks, exact flag) and actor variants (voice or marine pool, idle bounds) for `src/aivox.c`. The clips are the `v_<name>` blocks of the `play` group, one per voice, loaded per BSP. 992 bytes; class 19 itself lives in the PC-only `aivox.bin` audio pak, not on the disc. `tools/assets/aivox.py`, docs/AUDIO.md Vocals. |
| `bsp/*.pl` | scenario placements | `DCPL` per BSP: model tag, position, yaw/pitch/roll for scenery, bipeds, vehicles, equipment, weapons, machines, controls, light fixtures (1126 placements, rest pose). Byte 29 of each row is the representation chosen in the map editor (0 default = model for every kind, vehicles included; 1 model; 2 card), bytes 30-31 the draw distance; `placements.json` (PC only) lists every placement with its stable id. |
| `video/intro.{vqv,pcm}` | `bink/intro.bik` | Optional generic movie playback. Campaign story scenes use in-engine timelines instead. |
| `campaign/doorcoll.pak` | collision models of door machines | `DCD2`: model_count, models `{tag, first part, part count}`, parts 88 B `<12f2IiI6f>` = to_node 3x4 row major, offset, size, node s32 (the model node whose pose moves this part), pad, lo[3], hi[3] (bind-space bounds of that node's collision vertices), DCCB blobs 16 B aligned (`convert_door_collision.py`). One BSP per node: region valid (not NONE, under 8), `bsps[0]`, empty bsp3d skipped (OpenCE `collision_model_test_vector`). Runtime: `src/level.c` door boxes, `devices_trace`. |
| `campaign/objcoll.pak` | collision models of scenery (kind 0), controls (6) and light fixtures (7) | `DCOC` v2 (`convert_object_collision.py`, shared code in `collision_parts.py`): header 16 B `'DCOC'`, version, model_count, script_count; models 36 B `<3I6f>` = model tag (models.pak key), first part, part count, model-space AABB, sorted by tag; script rows 16 B = model tag, pos (the `not automatic` placements, left non-solid); parts 56 B `<12f2I>` = to_node 3x4 row major, blob offset, size; then DCCB v3 blobs, each 16 B aligned. Runtime: `src/objcoll.c` ([CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) Object collision). |
| `campaign/a10.dccp` | inspected scenario scripts, triggers, encounters and devices | `DCAM` version 5 (5: the `CAMP_WAKE` event, dormant tracks = bit 8 of a track's gate word, up to 160 tracks and 64 conversations; the row layouts are those of v4, vehicles spec P-A3). Compact checked event tracks, predicates and persistent identifiers; `convert_campaign.py`. v4 machine rows are 128 B (`<4I8f6I7fI5fI`): the 12 v1-3 fields, then type (0 door, 1 platform, 2 gear), machine flags, device flags, tag flags, power group, position group, `v_pow a_pow v_pos a_pos v_dep a_dep` (per-tick), delay ticks, door open ticks, bound offset[3], bound radius, activation radius, graph tag. One row per machine placement. Initial position and power come from the group's initial value when grouped, else the placement flags. After the globals comes the device group table: 40 B `<32sfI>` rows (name, initial value, flags bit0 can change only once), count in header `reserved[0]`, at most 32. `CAMP_DOOR` events carry aux 0-5 (CAMPAIGN_RUNTIME.md Devices). Version 1-3 packages are rejected by the runtime. |
| `campaign/bodies.bin` | scenario bipeds placed dead (a30) | `DCBD` count + 60 byte rows `<iIIffffII24s>`: object name (-1 none), model tag, BSP, x y z, yaw, flags (bit 0 script-made, bit 1 attached), custom_animation graph (antr tag index, 0xFFFFFFFF none), clip name. `placed_bodies.py`; runtime `level.c placed_bodies_*` makes corpse-pool bodies ([CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md)). Only a map whose campaign module sets `PLACED_DEAD_OBJECTS` has the file; the `.pl` biped rows are skipped by the loader. |
| `campaign/cinematics.bin` | x10/x20/x30 camera, object and audio operations | Reduced in-engine timelines; `build_cinematics.py`. Static/idle actor approximation. |
| `audio/dialogue_index.bin` | converted audio manifest, looping sound tags and source mouth curves | DCDL v4 keeps each selected permutation's OpenCE 30 Hz mouth-aperture bytes beside its stream record. `build_dialogue.py`; x10/x20/x30 route a speech cue to its source object and blend that unit's stand-seat mouth overlay. |

Runtime access: `src/assets.c` (`asset_pak_open/find/load`, `asset_tagindex_open`). `src/level.c` now integrates campaign gameplay and the optional debug viewer: CPU transform, cluster/portal visibility, PVR textures and baked vertex lighting. It re-initialises PVR with a 2 MB vertex buffer and has no punch-through list, so alpha-tested surfaces are drawn blended.

Alpha-tested environment shaders (senv flag `alpha tested`, e.g. a30 `trees_filler` tree lines) test the **bump map's** alpha on
Xbox, not the base map's: OpenCE `rasterizer_xbox_environment.c` environment pass sets `D3DRS_ALPHATESTENABLE` from
`_shader_environment_alpha_tested_bit` with texture stage 0 = bump map (none when `bump map is specular mask`). A p8 bump pixel's
alpha is `global_vector_palette[i] >> 24` (OpenCE `bitmaps.c`: entries 250..255 have alpha 0). The DC draws only the base map, so
`convert_bitmaps.py` (`ALPHA_FROM_BUMP`) bakes that alpha into the base map, which then packs as ARGB1555/4444. DC difference: the
mask is resampled to the base map's size and UVs; a shader with `bump map scale` != 1 prints a warning (its mask would tile
differently on Xbox).

Model shaders (soso: scenery trees, boughs) alpha-test the **base map's** alpha by default: OpenCE `rasterizer_xbox_models.c`
model pass sets `D3DRS_ALPHATESTENABLE` unless `_shader_model_not_alpha_tested_bit` (flags bit 2) or an alpha-blended decal,
`ALPHAREF 0x7F` (`ALPHAFUNC GREATER`, `rasterizer_xbox.c`). `convert_bsp.base_map` gives such a shader kind 3 (tested), but only when
its base map has texels at alpha <= 0x7F (`alpha_cuts`): an all-solid base cuts nothing on Xbox either, and kind 3 would move it
to the translucent list for no visible change. `refresh_materials.py --map X` re-binds the kinds without rebuilding geometry.
`python tools/assets/preview_bsp.py a10a` renders a quick software preview on the PC.
`src/video.c` plays the intro. `src/sfx.c` loads only sounds selected for the current gameplay area or cinematic before rendering starts. Playback uses resident AICA handles and never seeks the CD. Stereo and >65534-sample effects remain unplayable.
Current controls: [CONTROLS.md](CONTROLS.md). Gameplay has collision, crouch, skinned idle/first-person animations, bounded AI and weapon state. Full script fidelity and cinematic actor choreography remain approximations. Build/test evidence: [CAMPAIGN_VALIDATION.md](CAMPAIGN_VALIDATION.md).

## Budgets (current numbers in `assets_build/disc_report/a10_index.json`, PC only)
- Disc (staged 2026-10-16, decimal MB): a10 about 130 MB. Textures 7.7 MB for the whole level (not all resident). Models 2.9 MB. BSP render data 21.3 MB (max 3.4 MB per section). Tag blobs 7.4 MB (the `sbsp` blobs are stripped at staging). Streamed audio 60.4 MB (dialogue at 11025 Hz).
- Sound RAM: all effects are 7.4 MB against ~1.8 MB usable AICA RAM. The converter's broad dependency list selected 600 possible clips for `a10_space`; the runtime now preloads only effects it can actually trigger (weapon fire/reload/dryfire, script fallbacks, and cinematic SFX for the current BSP). Unselected effects stay silent instead of causing a CD seek during play.

## Cinematic-only model parts (departure)
- OpenCE `source/models/models.c` `render_model`: picks one geometry per region permutation by `detail_cutoff_pixels`
  and draws all of its parts. No mechanism hides a part.
- `levels\a10\devices\cryotube\cryotube` (the 8 cryo-bay machines and the `cryotube_1`/`x10_tube` vehicles) has the
  Chief baked into its near geometry: one part with shader `characters\cyborg\shaders\armor`, 1833 of the 2960 vertices.
  Its far geometry has no such part. So OpenCE shows a Chief in every tube up close.
- Dreamcast departure: eight tubes in one room filled the object vertex budget (CPU transform, PVR list). The player never
  sees the Chief in a tube during gameplay. `convert_models.py` `CINEMATIC_ONLY` sets part flag `PART_CINEMATIC_ONLY`
  (0x8000) on that part. `level.c` `draw_regions` skips the part outside cinema mode, and `bake_impostors.py` leaves it
  out of cards. Cutscenes still draw it.

## Object variants (desired permutation)
- OpenCE `objects.c`: a scenario object's `variant_number` is its placement's desired permutation (`object_new` from
  scenario). `object_choose_random_region_permutations` -> `object_select_random_region_permutations_by_variant`: per region,
  a permutation whose `variant_number` matches and is not flagged "cannot be chosen randomly". If none match, it uses one
  of variant 0's. Several matches are picked at random.
- x10 hangar: `johnson` is `marine_armored` with desired permutation 100. That gives `sgt_johnson-100` arms and head, with
  `__base` legs and torso. The cryo `assistant` and `technician` crewmen use variants 10 and 12.
- Port: DCMD perms store the variant (`convert_models.py`). `build_cinematics.py` emits `VARIANT` (op 15) after `CREATE`,
  and `level.c` `region_permutation` picks the permutation. Departures: the port takes the first match, not a random one.
  Objects without a variant keep each region's first permutation (OpenCE picks a random variant below 100). Gameplay
  placements (`.pl`) do not carry variants yet.

## Performance texture cap (Dreamcast departure, 2026-10-19)
User order: the PERFORMANCE video preset never uploads a 256 px texture for an actor or for the landscape. OpenCE has no such cap (its bitmaps are up to 512 and 1024); this is a VRAM and fill-rate departure and only runs in
that preset (`video_preset_of(video) == VIDEO_PRESET_PERFORMANCE`, `level.c video_apply_options`). Balanced, Fidelity and any custom mix keep the baked sizes.
* **Scope.** Actors (`characters\` models: `texture_for_scope(.., TEXCAP_SCOPE_ACTOR)` in the actor preload and in `draw_models` for `m->character`) and landscape (BSP material base maps: `texture_land`). NOT capped: skies and sky
  objects (`gsky_load`), the a10 space backdrop, vehicles, weapons, scenery, particle sheets, the HUD, detail layers. One pak entry is one upload, so a bitmap shared by an actor and, say, a vehicle follows whoever asks first
  (`tex_cap_stats` counts what was halved; the boot log prints `TEXCAP:` after the level loads).
* **Method** (`src/texcap.h`). The top mip is dropped before the upload: `convert_bitmaps.py` stores a chain smallest first, so the top level is the last `(side/2)^2` bytes of a VQ texture (one index byte per 2x2 block; the 2 KB
  codebook is shared by all levels and stays) or the last `side^2 * 2` bytes of a raw twiddled one. What is left is the valid chain of half the side at the same offset. `pak_texture.side/size/mips` are rewritten and the dropped
  level count is kept in `pad[0]`, so the next upload with the cap off restores the baked geometry from the entry itself. VRAM is accounted by the uploaded size (`upload_texture` allocates `size`).
* **Cannot be halved:** a texture with no mip chain or a rectangle (sky clouds). They upload as baked and are counted (`kept_no_mips`).
* **Baked sizes.** `convert_bitmaps.py` limits default maps to 128 except the original 512 px first-person hands, the nine exact high-detail maps below, and separately budgeted a30 vehicle hulls; detail and env stay 128. Other textures over 128 px are skies 256 / 512, `interface` 256 without mips, and `lightmap` 256 with mips (the port draws baked vertex light and never uploads them). The Performance cap halves the Chief body texture and first-person hands to 128, plus selected BSP maps used in that preset; it leaves the four first-person weapon maps at 256 because weapons are explicitly exempt. A 256 px VQ mip chain costs 16 KB more than its 128 px version.
* Tests: `tests/texcap_test.c` (chain sizes as the converter writes them, drop and restore round trip, no chain, rectangle, policy), `tests/test_texcap.py` (also the `level.c` wiring). `level.c` itself is not host built.

## Selective source texture detail (Dreamcast adaptation, 2026-10-19)

`tools/assets/convert_bitmaps.py` keeps the default 128 px limit and raises only these exact source base maps to 256 px:

* Chief body: `characters\\cyborg\\bitmaps\\cyborg` (512 px source).
* First-person color maps: assault rifle, its `display_fp`, pistol and plasma rifle (512 px sources except the 256 px display).
* Pillar of Autumn BSP: `levels\\a10\\bitmaps\\panel scuff`, `panel strip`, `panel generic` and `tech rack plate`. These are the most-used high-detail authored surfaces in a10a-a10g by exported BSP triangle count; their sources are 256x256, 1024x256, 512x512 and 256x256. `panel strip` is a named 1024x128 PVR rectangle: it keeps every horizontal source texel, halves the vertical axis, and has no mip chain (34,816 B VQ instead of the former 23,894 B 256px square chain).

This uses authored Xbox texels, with the four weapon maps visible in first person and the selected ship/interior materials sampled at more detail. OpenCE binds each shader's tagged base map in `source/rasterizer/xbox/rasterizer_xbox.c` (`rasterizer_set_texture`, returns the bitmap's authored width/height); the model pass samples `shader_model->model.base_map` in `source/rasterizer/xbox/rasterizer_xbox_models.c`, while BSP diffuse rendering samples its base map with linear min/mag/mip filters in `source/rasterizer/xbox/rasterizer_xbox_environment.c` (`_rasterizer_environment_diffuse_texture_draw`). Dreamcast keeps one base-map pass and caps selected uploads at 256 px for VRAM. The existing Performance actor/landscape cap still drops top mips to 128; first-person weapons stay 256 as the existing scope policy requires.

At 256 px, a VQ map with mips uses 23,894 bytes versus 7,510 at 128. Nine selected maps add at most 144 KiB when all are resident; lazy uploads mean the live increase depends on the scene. `convert_bitmaps.py` also now spends 24 k-means refinement passes per VQ texture instead of 10 (vehicle textures already used 24). This changes offline conversion time and texture quality only; runtime CPU work and texture bytes do not change from the extra passes.

The first-person hand bitmap is a pre-existing exception: `characters\\cyborg\\fp\\bitmaps\\cyborg hands` keeps its 512 px source size outside Performance; the actor cap reduces its upload to 128 px in Performance.

## Per material reflections (Dreamcast performance adaptation, 2026-10-20)

OpenCE: every `soso` model shader and `senv` bumped-cube shader with a cube map reflects (rasterizer_xbox_models.c, rasterizer_xbox_environment.c).
The converters keep that rule (env_reflect.py ENV_SPECS / VEHICLE_ENV_SPEC / SHEEN_ENV_SPEC, convert_bsp.py world_env). Departure: the map editor can
opt single materials out.
- Constraint: each reflective vertex costs a second PowerVR pass. Smallest adaptation: a build-time opt-out per material; nothing is invented, a
  material that never qualified never reflects, and with no file everything that reflected still does (a10 pak byte-identical).
- Difference from OpenCE: the opted-out materials do not reflect.
- File `<project dir>/reflection_materials.json` (`assets_editable/dce-map-editor`, `.../maps/<map>` for other maps; tools/assets/reflection_materials.py,
  `--no-reflection-file` on both converters ignores it): `{"version":1,"models":{model tag path:{shader tag path:false}},"bsp":{bsp short:{"<material index>:<shader tag path>":false}}}`.
  Only explicit entries; `true` equals the default. A model opt-out drops that shader's env record, its vertex mask and its tessellated
  alternatives (and the visor's FULL_DETAIL budget exemption); a model with no record left writes no env table (header 0/0, as any model without one).
  A BSP opt-out writes the non-reflective world_env row (cube tag 0xFFFFFFFF, flags 0). The cube bitmap is still baked (convert_bitmaps) so
  an opt-out frees no texture memory yet.
- Sidecar `assets_build/<map>/reflection_catalog.json` lists every material that qualified before the opt-out (`models`: path -> shader paths,
  `bsp`: short -> `{key,label}`), merged per item on `--only-model` / `--bsp` rebuilds, so the editor lists a material after it is turned off.
- Rebuild one item: `reflection_materials.apply_command(map, "model", tag_index)` / `(map, "bsp", short)`.
- Editor panel (Details, Reflections): materials with the same name (case-insensitive, a trailing "(material N)" ignored) share one row with a master
  checkbox (all on / all off, written in one save) and an arrow that shows the individual materials. The search box filters by name, kind or shader
  path, and All on / All off / Reset to default act on the rows it shows. Hovering a name shows its base texture (Dreamcast size) with the shader path.
  Ticking a box updates in place and never moves the scroll position.
- Shared rule for all maps: `assets_editable/dce-map-editor/reflection_all_maps.json` = `{"version":1,"names":{name_key:bool}}`
  (`reflection_materials.set_global` / `load_global`). `name_key` is the material's file name: the part after the last slash, lowercase, a
  trailing "(material N)" dropped (works on a shader path, a BSP key "<idx>:<shader path>" or a row label). Models and BSP walls both use it.
  Precedence: the per-map entry above, then the shared rule, then the built-in default (`reflection_materials.source()` says which decides).
  A shared `true` still never adds reflection to a material the built-in rule does not qualify. `--no-reflection-file` ignores the shared file too.
  Caveat: the rule matches the name only, so two maps' same-named but different-looking materials share it. Nothing changes in a map until it is
  rebuilt (no files: output unchanged). `affected_items(name)` lists the items whose sidecar has the name on every map in assets_build with models.pak;
  `apply_commands(items)` returns `(argv list, skipped reasons)`: one rebuild per (map, scope, item), models resolved to their tag index through
  `assets_build/<map>/models.json`, unresolved ones skipped with a reason. A sidecar only lists items converted since it existed (a10's lists a10a only, not a10c..a10g), so the editor's "Rebuild all maps that use this" always scans the built models.pak and .dcb files of every map as well and takes the union with the sidecars.

## Acceptance still open
- Rendered full-campaign playthrough and measured Dreamcast timing/memory. See [phase gates](CAMPAIGN_IMPLEMENTATION_PLAN.md).
- BSP is not decimated (texture slivers); the budget is kept by culling (PVS, portal rectangles, back faces) and strips. Models have per-group budgets and far versions. Exception, the hero tiers (user ruling 2026-10-20, `convert_models.py HERO_TIERS`, `src/model_tier.h`): the Chief and his first-person hands also store a Balanced (Chief 1600 budget, hands 0.8) and a Fidelity (whole Xbox source) near geometry; OBJECT DETAIL picks one.
- Stereo SFX, skipped bitmaps (3D, bump), `antr` keyframe quantization (animations are raw tag data, 4.5 MB).
- `credits.bik` and attract videos (intentionally skipped).
- Xbox-only `Soul` tag class has no struct mapping (1 tag, unreachable).

## Hand decimation by an artist (export/3d, import/3d)
Both folders are git-ignored (content comes from the user's disc).
```
python tools/assets/export_3d.py           # -> export/3d/ : 76 models + 9 BSPs as OBJ(+MTL, UV), LIST.md, MANIFEST.csv, README.txt
# artist decimates, puts the changed files in import/3d/ with the SAME relative paths
python tools/assets/import_3d.py           # dry run: lists what matches
python tools/assets/build_a10.py --only models,bsp   # convert_models.py / convert_bsp.py pick up import/3d automatically (--no-import to skip)
```
Textures: `export/3d/textures/*.png` (142 base-map PNGs, referenced by the .mtl files).
Folders: `weapons characters vehicles scenery devices powerups cinematics effects sky level/<bsp>`; first-person weapons are `<weapon>_fp`.
Models: best LOD only, one object per part `G<geometry>_P<part>`; the lowest LOD stays automatic; bone weights/indices are copied from the nearest original vertex.
Level: undecimated chunks, one object per `C<cluster>_M<material>`; baked lightmap colour comes from the nearest original vertex; keep chunk outlines or cracks appear. Imported chunks skip the automatic decimation.
Round trip tested: re-importing the unchanged export gives identical triangle and vertex counts.

### Per-map folders, textures and the override manifest (map editor)

The map editor (right-click a model, File menu) drives the same tools for any map. `import_3d.export_root(map)` / `import_root(map)`:
a10 keeps the flat `export/3d` and `import/3d`, every other map uses `export/3d/<map>` and `import/3d/<map>`.
```
python tools/assets/export_3d.py --map a30 --only-model 123   # one model (.obj + .mtl + its textures)
python tools/assets/export_3d.py --map a30 --bsp a30a          # one BSP -> level/a30a/a30a.obj
python tools/assets/export_3d.py --map a30 --textures          # base map PNG of every shader -> textures/<name>_<tag>.png
python tools/assets/convert_models.py --map a30 --only-model 123   # apply one imported model
python tools/assets/convert_bsp.py --map a30 --bsp a30a            # apply one imported BSP
python tools/assets/convert_bitmaps.py --map a30 --only-tag 45     # apply one imported texture
```
- An edited texture is `import/3d/[<map>/]textures/<name>_<tag>.png` (the PNG stem export_3d writes). `convert_bitmaps.py` swaps it in
  for the first bitmap of that tag right after decoding (resized to the decoded size, alpha kept; tint, size cap, VQ and mips still
  run on it). `--no-import` skips it. `--only-tag` converts just that tag and patches `bitmaps.pak` / `bitmaps.json` in place
  (`replace_tag_entries`, every other texture stays byte-identical); it needs an existing full build.
- `import/3d/[<map>/]overrides.json` (`{"models": {"<category>/<name>": {"enabled": true}}, "bsp": {...}, "textures": {...}}`) switches
  an imported file on or off without deleting it. An item with no entry keeps the old rule (file exists -> it applies), so existing
  imports (H2_Cortana) are unchanged; items imported through the editor (`import_3d.import_files`) always get an entry.
- Originals stay untouched: `export/` and `assets_build/` are never written by an import. An override only reaches the game after
  its item is applied (the commands above, `import_3d.apply_command`); Revert (`clear_override`, or disable the entry) followed by
  an apply restores the original geometry or texture.

### Preferred replacement models

`import/prefer/` is an opt-in, local replacement overlay. A package at
`import/prefer/<retail tag path>.dcactor` replaces that retail model's mesh and
base bitmap on every map build; for example,
`import/prefer/characters/cortana/cortana.dcactor`. The package's `donor` must
be the same retail model path. The build therefore retains its retail tag,
skeleton, markers and animation graph, while the imported geometry inherits
that bind pose and skinning. Missing `import/prefer/` is a no-op.

This is a Dreamcast modding departure: OpenCE has no preferred external model
overlay. Its safety constraint follows OpenCE `models/model_animations.c`
`animation_get_node_orientations` (base clips require matching model/animation
node counts) and `models/models.c` `render_model` (pose matrices multiply the
model's inverse-bind matrices).

Skinning of a preferred package, first rule that applies (`apply_preferred_models.skin_rule`):
- `skin.json` in the package: the package's own bones per OBJ `v`, `{"nodes": [donor node names], "vertices": [[n0, n1, w], ...]}`
  (donor node indices, `w` = n0's share 0..32767), used as is (`custom_models.read_skin`, the node count must be the donor's);
- `"skin": "nearest"` in `actor.json`: each vertex copies the nearest donor vertex's bones;
- else the target's `custom_models.LIMB_SKIN` row (limbs by bone distance), if any.
A package whose material names differ from the earlier one's reuses that earlier bitmap tag (no orphan texture row).

#### Halo 2 Cortana (`tools/assets/h2_cortana.py`)

The Cortana package is the Halo 2 Cortana from the user's own Halo 2 disc, retargeted onto the Halo 1 rig (user request
2026-10-20; supersedes the fan-made 3DS conversion `import_h2_cortana.py`, kept in `import/3d/H2_Cortana/` as a backup package):
1. `python tools/audio/xiso.py extract "<Halo 2 iso>" maps/01b_spacestation.map export/h2/maps/01b_spacestation.map`
   (also `shared.map`, `single_player_shared.map`; `export/` is git-ignored).
2. `python tools/assets/h2_cortana.py` (needs the built a10): reads `objects\characters\cortana\cortana` at its hollywood LOD
   (1999 vertices, 2688 triangles, 65 bones; `tools/assets/h2map.py`, Halo 2 Xbox cache layout from XboxChaos Assembly) and moves
   each main H2 bone onto its H1 node (`BONE_MAP`): body scale 0.315, every limb segment stretched to the H1 bone's length, so
   she stands H1 tall (0.18 wu) with the H1 bind arms. Face, hair and finger bones ride the head / hand; their weights go to the H1
   face frames and `finger0`. Two bones per vertex kept (2.2 % of weight dropped on average). One additive texture: H2
   `cortana_alpha` with its alpha baked in and a faint still `trace_a` code in the circuit lines (the runtime draws her ONE + ONE). The moving rain is a
   second tiny texture, a 128 px `trace_a` tile, shipped as the package's part-less `"extras"` entry (`actor.json`): `custom_models.build_blob` gives it a
   shader with no parts and flags bit 2 (`SHADER_RAIN`, `MODEL_SHADER_RAIN` in `src/level.c`), `apply_preferred_models.py` its own bitmap tag.
   OBJECT DETAIL tiers (user ruling 2026-10-20, `tier_meshes`): Halo 2's own levels of detail, each retargeted the same way:
   Performance (and her far LOD in every mode) the H2 low sections (1162 triangles), Balanced the high ones (1820), Fidelity the
   hollywood ones (2688). A first try decimated the hollywood mesh to 720 / 1500: fins on the arms (long triangles across the
   elbow), a broken hair bob, spiky fingers; Bungie's sections are made to deform. Her model is 158 KB per map (a10, d40).
   Hidden layers (`hide_layers`, user boot 2026-10-20): H2 draws her depth-tested, the DC additive (ONE + ONE, no depth write;
   the TR list autosorts, so no per-object depth pre-pass), so everything under her skin shone through: whole white eyeball
   discs, doubled lips. Each tier drops the teeth, cuts the eyeballs where they go into the head (signed distance to the head
   shell) and drops head-zone triangles hidden over 3x as much as shown from front views (mouth pocket, lid folds under the eye
   caps): 1162 / 1820 / 2688 -> 1135 / 1738 / 2551 triangles. Left as is: the far cheek and ears seen through her face at an
   angle and the back of the hair bob behind her face (real surfaces, shown from other views).
   Writes `import/prefer/characters/cortana/cortana.dcactor` (`model.obj` + `skin.json` = Fidelity, `model_<tier>.obj` +
   `skin_<tier>.json` for Performance / Balanced, listed under `"tiers"` in `actor.json`; `custom_models.build_blob` makes three
   geometries and the `model_tier.h` table) and `export/h2/cortana/preview.npz`.
3. Check in Blender: run `tools/assets/blender_cortana_preview.py` inside Blender (MCP: `exec(open(path).read())`). It builds the
   "Cortana Retarget" collection: H2 source pose, retail H1, retargeted H2 on the H1 rig, both rigs playing every H1 Cortana base
   and a10 cinematic clip (timeline markers).
4. Map build: the `preferred-models` step (a10, d40). She is never a card (user ruling 2026-10-20): `characters\cortana\` is in
   `bake_impostors.EXCLUDE` / `cutscene_profiles.EXCLUDE_PREFIXES` and no longer defaults to Card in cutscenes; a profile row that
   still asks for a card gets the "will draw the model" warning.
Her animations stay the Halo 1 graph and a10 cinematic clips (OpenCE behaviour); only mesh, skin and texture change.
