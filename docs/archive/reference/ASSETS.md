# a10 (Pillar of Autumn) asset pipeline

All assets are converted from the user's own Xbox disc (`HALO_XISO` in `config/config.local`); nothing is committed.

```
python tools/assets/build_map.py --map a10   # everything, stages assets_build/disc/ (menu files + a10/ + a30 and every other built map)
make disc                                    # (or tools/build-game.ps1) uses assets_build/disc when assets_build/disc/a10/map.bin exists
```

The other nine maps are built by the same `tools/assets/build_map.py` (docs/archive/campaign/MAPS.md); a10 has its own step table there (`A10_STEPS`) and
always restages the disc folder. `tools/assets/build_a10.py` (the old a10 script) forwards to `build_map.py --map a10` for one release. The runtime reads every map from
`map_root()` (`/cd/<map>`, `src/map.c`); the table below is a10's.

Individual steps (all take `--map a10`): `halotags.py inventory|dump`, `convert_bitmaps.py [--preview]`,
`convert_bsp.py [--obj]`, `convert_models.py [--obj]`, `export_tags.py`, `convert_video.py`, `tools/audio/convert_audio.py`.

Staging copies only runtime files: `build_map.disc_file` refuses `.json`, `.png`, `.obj`, `.md`, `.txt` and `.py` files and
anything under `assets_editable`. The json files named below stay in `assets_build/<map>/` for the PC tools and the map editor.
Shared reader: `tools/assets/halotags.py` (generic tag walker driven by Invader's definition JSON in
`third_party/invader/src/tag/hek/definition/`).

| Output (`a10/` on disc) | Source tags | Format |
| --- | --- | --- |
| `tagindex.bin` | all 3357 tags | `DCTI` + `{class[4], name_off, reachable}` + names. **Tag index is the id used by every pak.** |
| `fonts.pak` (disc root, `/cd/fonts.pak`) | 4 `font` (`ui\interstate`, `ui\large_ui`, `ui\small_ui`, `old tags\internal system plain`) | `DCFT`: per font metrics, Latin-1 map, glyph table, 8-bit coverage atlas (`convert_fonts.py`, format in its docstring). Drawn by `src/font.c` for the menu, loading screen and HUD text; the BIOS font is only a fallback. |
| `bitmaps.pak` (+ `bitmaps.json`, PC only) | 485 `bitm` | `DCBM`, 32-byte entries, PVR textures: twiddled, mipmapped, VQ (≥32px), RGB565/ARGB1555/ARGB4444; default 128px, except original 512px first-person hands, nine named high-detail base maps at 256px, the PoA `panel strip` 1024x128 rectangle, and separately budgeted a30 vehicle maps; 64 sprite/cube, 256 UI/lightmap, 512 sky. Detail maps: 128px, always RGB565, mips faded to grey like the Xbox tool (`detail_fade`, OpenCE `bitmap_extract.c`), VQ codebook entry 0 pinned to exact grey ([docs/archive/graphics/DETAIL_MAPS.md](../graphics/DETAIL_MAPS.md)). Rectangles are rows or columns of twiddled squares, no mips. The cube map of the Chief's visor shader (tag 222) is baked into one 128 px RGB565 sphere map of the world direction (no mips, no VQ) instead of its first face; other cube maps are unchanged. Sprite sequences in json. 3D textures and unsupported height/vector maps are skipped. |
| `bsp/*.dcb` | 9 `sbsp` | `DCBS` v5 render chunks per cluster x material, Halo's own triangles as halo-64 keeps them (`--ratio < 1` decimates, but MeshLab collapses stretch textures), wound for back-face culling, stored as strips (~1.9 vertices per triangle), lightmaps baked into vertex colour (`--lm-gain`), 32-byte PVR-ready vertices, portals, player start. v5 adds a `detail_layers` side blob (header words 108/112; 2 layers x 20 B per material: detail bitmap, uv scale, far distance, blend function; [docs/archive/graphics/DETAIL_MAPS.md](../graphics/DETAIL_MAPS.md)). Older v2-4 files load without detail. |
| `models.pak` | 76 `mode` | `DCMD` skinned models: nodes, regions/permutations (best + lowest LOD), markers (every instance of the model-level markers with its region and permutation, e.g. "right hand", "primary trigger"; 388 on a10), 24-byte vertices, per-shader base bitmap and blend kind. Part flag bit 15 = cinematic only (see below). Version 2 adds a detail table: header `@72` offset u32, `@76` count u32 (= shader count), 32 B aligned after the indices, one 20 B entry per shader in shader order, struct `<I3fBBH` = detail bitmap tag (`0xFFFFFFFF` none), su, sv (applied to the runtime base uv, shader map scale folded in), far_sq (3.4e38 unlimited, 0 ineligible), func (0 `2ab`, 1 `ab`, 2 `a+2b-1`), mask, flags (bit 0 eligible). v1 blobs (custom models, `@72/@76` zero) have no detail. `refresh_materials.py` keeps the table byte-identical and refuses a kind change under an eligible layer ([docs/archive/graphics/DETAIL_MAPS.md](../graphics/DETAIL_MAPS.md) Object detail). Optional env table (the Chief visor reflection): header `@80` env_off u32, `@84` env_count u32 (zero in every older blob; the version stays 2), 56 B per shader after the detail table, written only when a shader qualifies; the vertex pad byte carries that part's reflection mask; env record word `@52` = the lowest quality level that draws the shader (0: 1); part record bytes `32..35` (the old pad) = u16 index + 1 of the visor part's 4x and 16x tessellated alternatives, which are parts at the end of the part table that no geometry lists (the Chief: +1138 vertices, +2080 triangles); the two reflection sphere maps in `bitmaps.pak` (visor tag 222, armor tag 43 on a10) are 128 px RGB565 with the mip chain, 43,696 B each ([docs/archive/campaign/CAMPAIGN_PRESENTATION.md](../campaign/CAMPAIGN_PRESENTATION.md) Chief visor reflection). |
| `weapons.bin` | the map's `weap` (8 player kinds), grenades, `actv` variants, palette items, projectile and `jpt!` damage effects, the matg difficulty rows, unit `coll` bodies | `DCWP` **version 4** (version 2 at M1, 3 at W1): weapon / trigger / grenade / actor variant / pickup / projectile / response tables, plus (v4, 2026-10-17) an 80 B header, the 20 x 4 matg difficulty rows (320 B), one 192 B AI firing and vitality record per variant, deduplicated 140 B damage definitions (33 material modifiers each), 4 damage slots per projectile, and 512 B body records (vitality, shield recharge and stun, materials, head height bands per view) per distinct unit and for the player's cyborg; 14.5-31.3 KB per map. The loader refuses v2, v3, v5 and any malformed v4 (`level.c` then falls back to the built-in pistol and rifle), so a v3 file in `assets_build/disc` must be restaged. Layout: the header comment of `export_weapons.py` and `src/weapon.h`; `export_weapons.py`, docs/archive/feature/WEAPON_AUDIT.md M1, W1 and "Difficulty, enemy fire and headshots". |
| `map.bin` | `scnr` starting profile, skies, hud messages and hud warning sound tags | `DCMI` version 2, 228 bytes: the per-map facts the runtime once hard-coded for a10 (`export_map_info.py`, docs/archive/campaign/MAPS.md). |
| `anims.pak` `DCWC` | 4 biped `antr` | key `0xC0000000 | antr`: the `stand` seat's weapon classes, label -> idle / move-front clip (`convert_anims.py bake_stances`); the actor stance by weapon (docs/archive/graphics/IMPOSTORS.md held weapons). Held weapon models get 512 px impostor atlases (`bake_impostors.py`, from `weapons.json`). |
| `anims.pak` `DCDA` | 5 biped `antr` (marine 239, captain 413, elite 2438, grunt 2664, the cyborg 1393) | M4, key `0xA0000000 \| antr` (additive: DCN2, DCAR, DCWC, DCDV are unchanged; an absent key means the old death). Blob `'DCDA'`, 2.7-11.4 KB per graph: 32 B header (`table_count` u16 = 176, `clip_count` u16 = the graph's DCN2 animation count, stand-seat `airborne-dead` s16 and `landing-dead` s16, `variant_count` u16, `flags` u16 bit 0 = every variant row identical, `table_off`, `clips_off`, `variants_off`, `info_off` u32); the OpenCE `unit damage` table as s16[176] (raw index `((type*4+dir)*11+part)`, type s-ping / h-ping / s-kill / h-kill, dir front / left / right / back, part gut / chest / head / l-arm ... r-foot, value = DCN2 clip, -1 none); per clip 16 B `{weight f32, next s16, main s16, info_type u8, flags u8, info_frames u16, info_off u32}` (the permutation chain: `relative weight` is cumulative, `main` = `runtime_parent_animation_index`, flag bit 0 = damage clip); per biped tag 24 B `{bipd tag u32, soft, hard, hard_death f32, soft_ticks u16, hard_ticks u16, flags u32}` (row 0 is the default; ticks are seconds x 30; flags resists pings / does not reorient / no dying airborne); then the raw float32 `frame_info` (root motion) of the damage clips. Layout in the `convert_anims.py` docstring, reader `anim_damage_*` in `src/anim.c`. a10 holds 132 populated entries for the grunt and cyborg (no s-ping, no h-ping) and 176 for the rest; other maps get their rows with `build_map.py --all --only anims`. docs/archive/feature/WEAPON_AUDIT.md M4. |
| `anims.pak` `DCFA` | the same 4 `antr` that have a fire clip (marine, elite, grunt, cyborg; captain, cortana and the cinematic graphs have none) | M4, key `0xE0000000 \| antr`, 144-420 B on a10. Blob `'DCFA'`, `label_count` u16, `chain_count` u16, per weapon label of the `stand` seat 28 B `{label char[16] lower case, clips s16[6]}` (the six weapon-type overlay slots in OpenCE `overlay_action` order: fire-1 = type slot 4, fire-2 = 5, charged-1 = 6, charged-2 = 7, chamber-1 = 2, chamber-2 = 3; DCN2 clip, -1 none), then per chain clip 8 B `{clip s16, next s16, weight f32}`. Self-contained so a graph without a DCDA row still works. Reader `anim_fire_find` / `anim_fire_pick`. |
| `anims.pak` `DCMA` | every biped `antr` with a `stand` seat (a10: 239 marine, 413 captain, 399 and 1919 have a mouth clip; the Chief's cinematic graph 1911 and the elite 2438, grunt 2664 and cyborg 1393 graphs have none: -1) | Key `0x60000000 \| antr`, 8 B: `'DCMA'`, `int16` DCN2 clip, 2 spare. The `stand` seat's slot 10 (OpenCE `_unit_seat_animation_mouth_aperture`, `stand talk`); -1 none. The clip has ONE frame and keeps the tag's own animated-node flags (`convert_anims.py bake_values tag_flag_clips`, the one clip that does: the change-between-frames rule of every other clip left it with no node, which made the baked mouth a no-op). Reader `anim_mouth_find`; `tests/test_anim_mouth.py` checks the built clips move a node. |
| `anims.pak` `DCVS` | a30 only (a map whose campaign module declares `VEHICLES`; a10 and every other map have none): the 6 palette vehicles' graphs and the biped graphs that can sit in their seats | P-B1, key `0x20000000 \| antr` (the DCDV prefix: a tag index is a machine's graph or a vehicle's / biped's, never both, `convert_anims.py` raises on a duplicate key; the magic tells the blobs apart). `'DCVS'`, version u16 (1), kind u16. **Kind 0** (a vehicle's own graph; the Warthog antr has no node list, so the graph nodes are the model's 18, like a machine): 24 B header `{steering s16, ground_speed s16, suspension_count u16, pad, steering_frames u16, ground_speed_frames u16, yaw_bound f32}` then `suspension_count` x `{mass point s16, clip s16}`; the clips are DCN2 indices of `0x80000000 \| antr` (Warthog: steering 3 frames, ground-speed 4, 4 suspension overlays of 2 frames). The steering overlay is OpenCE's aiming-screen grid (`aiming_screen_apply`), kept as one symmetric yaw bound (0.6109 rad per frame). **Kind 1** (a rider graph: the cyborg 396 B, marine 684 B, grunt 396 B, elite 540 B): 12 B header then 48 B rows `{label[32], enter, exit, idle, acc_front_back, acc_left_right, acc_up_down, look s16, flags u16}`, the antr seat's animations 7, 8, the first weapon class' 0, and 2, 3, 4, 9 (`units.h _unit_seat_animation_*`) as DCN2 indices of the SAME biped graph. **The seated Chief costs no new clip data**: the cyborg's 778,168 B graph already carries every antr clip, the 27 clips of the Warthog / Pelican seats are 86.2 KB of it, so `PLAYER_BODY_LIMIT` is untouched (824 KB of 1024). Layout in the `convert_anims.py` docstring. |
| `vehpaths.bin` | a30 only (`recorded_paths.py --pack`, build_map step `vehicle-paths`, staged to `a30/`; 96,036 B since P-C3 for the 4 `foehammer_*` chains and the 13 scripted c_dropship chains = 38 paths; 28,052 B / 9 paths after P-C2) | P-C2 `DCVQ` v1: `'DCVQ'`, version u16 (1), count u16, then 12 B rows `{object name index u16 (campaign `object names`), recording u16, offset u32, size u32}` sorted by (name, recording), then the P-C1 `DCVP` v1 blobs (32 B header + 14 B keys at stride 4: the scripted ship's object position and orientation quaternion). Read by `vehicle_paths_load` (`src/vehicle.c`), loaded by `vehicle_defs_load` in `src/level.c` (missing or refused: the ships stay at their placements). The dropship chains are in it since P-C3 (the c_dropship is in `kinematic_mask`). Details: [docs/archive/feature/VEHICLES.md](../feature/VEHICLES.md) "Pelican and cargo" |
| `vehicles.bin` | a30 only (`export_vehicles.py`, build_map step `vehicles`, staged to `a30/`; 14,824 B for 6 types and 31 placements) | P-B1 `DCVH` v1: header 52 B, then per-type rows (184 B: tags, jeep / plane type, flags, speeds and turn limits in radians, bounding sphere, 5 `lod_cutoff` by index, table ranges, steering / ground-speed clips, marker indices), physics (152 B), mass points (60 B, 82 in all), powered points (28 B), suspension (12 B), seats (152 B: exact label, marker, flags, rates in rad/tick, camera track, `enter_offset`, bit 31 not enterable, `icon_text` since P-B4; the type row's former pad holds the vehicle's), placements (44 B, the 31 `.pl` vehicle rows with their object name, `not placed` word and BSP mask), the camera tracks (108 B = 9 control points x i j k) and the 32 `matg` ground material scales (20 B). Written from the cache tags (Invader names) plus the built `models.pak` (marker indices), `anims.pak` and `bsp/*.dcb`; refuses a build over 64 KB, over 6 MB of vehicle models + bitmaps, over 256 KB of vehicle anims or over 1 MB of vehicle textures in one BSP. Reader contract and every field: the `export_vehicles.py` docstring, [docs/archive/feature/VEHICLES.md](../feature/VEHICLES.md). `vehicles.json` (the decoded twin and the budget report) stays on the PC. P-B3 reads the file in `src/level.c` (`vehicle_defs_load`); next to it `a30/vehicle_preview.flag` (one byte, written by staging only when `DC_VEHICLE_PREVIEW=1`, removed by every restage) makes the dev image create the Warthogs at load. |
| `anims.pak` | 9 antr graphs (marine/crewman/captain, cortana, pilot, grunt, elite, pistol and rifle first person) + 12 model maps | `DCAP` of `DCN2` graph blobs (key `0x80000000 \| antr tag`: node tree, animations, first-person slot table) and `DCAR` maps (key = model tag, or `0x40000000 \| fp weapon model tag` for the Chief's hands: model node -> graph node by name). Built as the engine does it (OpenCE `model_animations.c`, `first_person_weapons.c`): graph matrices from the graph's own tree, then `skin = graph[map[i]] * inverse bind`. Runtime: `src/anim.c`, `src/fp_weapon.c` (state machine, move/turn/push-back overlays, cross-fades), SH4ZAM XMTRX math. Compressed (cinematic) graphs are skipped. Machines (doors, platforms, gears): every `scnr` machine palette entry with a model and an animation graph gets a graph, a model map (nodes taken from the model when the antr lists none) and a `DCDV` blob under key `0x20000000 \| antr tag`: `'DCDV'`, int16 position animation, int16 power animation (DCN2 animation indices, -1 none; from antr `devices[0].animations`). The DCN2 animation rows keep their 48 bytes; the old 4 pad bytes now hold `left_foot u8, right_foot u8` and 2 spare bytes (the antr `left/right foot frame index`, `anim_foot_frames`; old files decode as 0 0 = no footstep, docs/archive/audio/AUDIO.md Footsteps). Runtime: `anim_device_find`, `pose_device` in `src/level.c`. |
| player body (M4, no new pak row) | `characters\cyborg\cyborg` mode 1386, antr 1393, bipd 3103 (a10 tag indices) | The Chief's third person body for the player's corpse. Nothing was added to the paks: `models.pak` already packs every `mode` (19 nodes, 56,656 B), `anims.pak` already holds graph key `0x80000000 \| 1393` (DCN2, 195 clips, 778,168 B), its `DCDA` (8,440 B on a10, s-kill front gut = row 88 = clip 102, 69 frames) and `DCWC` (268 B), and the rig map `DCAR` of model 1386 (32 B; on a10 it names the empty cinematic graph 1911, whose 19 node names and parents equal 1393's, so the loader takes the map from key 1386 and the graph by name from 1393). The Chief tint is baked into the shared 128 px VQ 565 base bitmap (a10 tag 1388, 7,510 B VRAM). Cost per map: **843,564 B RAM (824 KB: 56,656 + 778,168 + 8,440 + 268 + 32) of the 1 MiB `PLAYER_BODY_LIMIT`, 7,510 B VRAM, one `MAX_GRAPHS` slot** (limit 48; a10 areas use 9-18). `tools/assets/player_body.py` (`check`, called by `build_map.py` after the anims step and by a10's staging) fails the build when a piece is missing or the RAM is over the limit, and prints the budget line; the asset floor of every area now counts the body and the graph-sibling rows (worst area a10b 9.09 MiB, 8.34 MiB without the body). A death-only graph would be about 112 KB (not built). `PLAYER_BODY_LIMIT` is a port-chosen ceiling, not a measured one (HYPOTHESIS: the extra 0.8 MiB fits; read the VERBOSE PEAK of a10b on the first boot). |
| `hud_sprites.pak` | the `ui\hud` / scope `bitm` sprite sequences of `bitmaps.json` | `DCHS`: per bitmap the sequences, the sprite rectangles (plain bitmap sequences become whole-bitmap sprites) and, for the meter bitmaps, pip band tables (one threshold alpha per pip, straight-edged quads). `tools/assets/export_hud_sprites.py`, read by `src/hud_game.c`. docs/archive/feature/HUD.md. |
| `tags.pak` | scnr, matg, shaders, objects, actors, dialogue, animations, collision, effects, UI, ... (1191 tags) | `DCTG`; original Xbox struct layout with rebased pointers (see header of `export_tags.py`). Scripts (hsc) are the scenario's syntax-node and string data, untouched. Staging strips the `sbsp` blobs (`build_map.strip_sbsp`): the console reads BSPs from `bsp/*.dcb/.dcc/.dcv`, so the staged a10 `tags.pak` is 7.4 MB instead of 38 MB. |
| `bsp/<name>.dcc` | collision BSP of each sbsp (nodes + planes + two-sided sheets + a material byte per plane, 110-900 KB) | `DCCB` v4 (v3 coll models keep v3, v2 hull-only still loads): solid-leaf tree, planes 16-byte aligned for FIPR, v4 appends `plane_material` u8[plane_count] (padded to 4; the OpenCE `runtime_physics_material_type` of the surface that covers most of the plane's floor-facing area, 255 NONE) and stores each sheet's material in its last word; `bsp/<name>.materials.json` (PC only) is the walkable-area census per material. See `tools/assets/convert_collision.py`, docs/archive/audio/AUDIO.md Footsteps. Runtime: `src/collision.c` (exact point sweeps, sphere approximated by 14 sample points; walls, ceilings, slopes, stairs). |
| `bsp/<name>.dcm` | collision features for OpenCE `collision_move_pill`: leaf surface lists, surface rings with plane designator / flags / material, feature edge ownership, vertices, biped physics rows (3-490 KB each, 17.95 MB for all 68 BSPs) | `DCMF` v2, bit packed (Exp-Golomb), next to the `.dcc` of the same BSP; read in place by `src/bipmove.c` (not yet called by the game). Full specification, OpenCE trace, sizes and what is still missing: [Collision features](#collision-features-bspnamedcm-dcmf-v2-2026-10-21). `tools/assets/collision_features.py`, written by `convert_collision.py`. |
| `audio/{music,dialog,cutscene}.bin` | 1468 `snd!` | AICA ADPCM paks (streamed from CD; sfx and dialogue 11025 Hz, music and cutscene 22050 Hz), see `docs/archive/audio/AUDIO.md`. The manifest stays on the PC. |
| `sfx/sfx_{common,script,<bsp>,play}.bin` + `sfx_index.bin` (DCSX v2) | sfx-category `snd!` | The sound effects split by residency group (`tools/assets/sfx_areas.py`: tag dependency walk from globals, scenario and per-BSP placements) with per-area preload lists (`sfx_areas.json`, PC only); each tag is stored in one group, `play` holds the feature blocks (docs/archive/audio/AUDIO.md Sound core). An empty group pak and `weapon_charge.bin` (copied into `sfx_play.bin`) are not staged (`build_map.disc_sfx_files`). |
| `sfx/footsteps.bin` | biped foot tag -> sound per event and material | `DCFS` v1 (`tools/assets/export_footsteps.py`, `src/footstep.c`): 112 B header (counts, player foot, landing velocities and times, the player's 16 move clips as frames/loop/left/right), feet `u16 snd[6 events][32 materials]`, biped model tag -> foot, sound tag + gain. The sounds it names are the `footsteps` block of the `play` group (3 permutations per sound). docs/archive/audio/AUDIO.md Footsteps. |
| `sfx/ambient.bin` (DCAB v1) | sbsp background sound palettes, sound scenery | Tables for `src/ambient.c`: bed lsnds and tracks, ssce placements per BSP, detail sounds, cluster PAS data. The loop and detail clips are `play` blocks `ambl<n>` / `ambd<n>` in `sfx_play.bin` (mono, at most 65534 samples). `tools/assets/ambient_bank.py`, docs/archive/audio/AUDIO.md Ambient. |
| `sfx/aivox.bin` (DCAV v1) | unit dialog (sound class 19) `snd!` of the a10 actors | Voices, slots (vocalization -> sound tag, `sound_timer` ticks, exact flag) and actor variants (voice or marine pool, idle bounds) for `src/aivox.c`. The clips are the `v_<name>` blocks of the `play` group, one per voice, loaded per BSP. 992 bytes; class 19 itself lives in the PC-only `aivox.bin` audio pak, not on the disc. `tools/assets/aivox.py`, docs/archive/audio/AUDIO.md Vocals. |
| `bsp/*.pl` | scenario placements | `DCPL` per BSP: 48 bytes a row: model tag, position, yaw/pitch/roll for scenery, bipeds, vehicles, equipment, weapons, machines, controls, light fixtures (1126 placements, rest pose). Byte 29 of each row is the representation chosen in the map editor (0 default = model for every kind, vehicles included; 1 model; 2 card), bytes 30-31 the draw distance, bytes 32-47 the FX > Glow override (a brightness byte of 0 is no glow, same cost as an older 32-byte row); `placements.json` (PC only) lists every placement with its stable id. |
| `video/intro.{vqv,pcm}` | `bink/intro.bik` | Optional generic movie playback. Campaign story scenes use in-engine timelines instead. |
| `campaign/doorcoll.pak` | collision models of door machines | `DCD2`: model_count, models `{tag, first part, part count}`, parts 88 B `<12f2IiI6f>` = to_node 3x4 row major, offset, size, node s32 (the model node whose pose moves this part), pad, lo[3], hi[3] (bind-space bounds of that node's collision vertices), DCCB blobs 16 B aligned (`convert_door_collision.py`). One BSP per node: region valid (not NONE, under 8), `bsps[0]`, empty bsp3d skipped (OpenCE `collision_model_test_vector`). Runtime: `src/level.c` door boxes, `devices_trace`. |
| `campaign/objfeat.pak` | the OpenCE collision FEATURES of the same parts, so placed scenery is a feature source of `collision_move_pill` (16-45 KB a map) | `DCOF` v1 (`convert_object_collision.py build_feature_pak`): header 16 B `'DCOF'`, version, part_count (= the parts of `objcoll.pak`, same order), 0; part_count x `<II>` offset, size; then one `DCMF` v2 blob per part (4 B aligned), the surfaces of that part over the bsp3d nodes and planes of its DCCB v3 blob (no biped rows, no climb or neighbour rows). Runtime: `src/objcoll.c objcoll_load_features`. [Object collision features](#object-collision-features-campaignobjfeatpak-dcof-v1-2026-10-21). |
| `campaign/objcoll.pak` | collision models of scenery (kind 0), controls (6) and light fixtures (7) | `DCOC` v2 (`convert_object_collision.py`, shared code in `collision_parts.py`): header 16 B `'DCOC'`, version, model_count, script_count; models 36 B `<3I6f>` = model tag (models.pak key), first part, part count, model-space AABB, sorted by tag; script rows 16 B = model tag, pos (the `not automatic` placements, left non-solid); parts 56 B `<12f2I>` = to_node 3x4 row major, blob offset, size; then DCCB v3 blobs, each 16 B aligned. Runtime: `src/objcoll.c` ([docs/archive/campaign/CAMPAIGN_RUNTIME.md](../campaign/CAMPAIGN_RUNTIME.md) Object collision). |
| `campaign/a10.dccp` | inspected scenario scripts, triggers, encounters and devices | `DCAM` version 5 (5: the `CAMP_WAKE` event, dormant tracks = bit 8 of a track's gate word, up to 160 tracks and 64 conversations; the row layouts are those of v4, vehicles spec P-A3). Compact checked event tracks, predicates and persistent identifiers; `convert_campaign.py`. v4 machine rows are 128 B (`<4I8f6I7fI5fI`): the 12 v1-3 fields, then type (0 door, 1 platform, 2 gear), machine flags, device flags, tag flags, power group, position group, `v_pow a_pow v_pos a_pos v_dep a_dep` (per-tick), delay ticks, door open ticks, bound offset[3], bound radius, activation radius, graph tag. One row per machine placement. Initial position and power come from the group's initial value when grouped, else the placement flags. After the globals comes the device group table: 40 B `<32sfI>` rows (name, initial value, flags bit0 can change only once), count in header `reserved[0]`, at most 32. `CAMP_DOOR` events carry aux 0-5 (docs/archive/campaign/CAMPAIGN_RUNTIME.md Devices). Version 1-3 packages are rejected by the runtime. |
| `campaign/bodies.bin` | scenario bipeds placed dead (a30) | `DCBD` count + 60 byte rows `<iIIffffII24s>`: object name (-1 none), model tag, BSP, x y z, yaw, flags (bit 0 script-made, bit 1 attached), custom_animation graph (antr tag index, 0xFFFFFFFF none), clip name. `placed_bodies.py`; runtime `level.c placed_bodies_*` makes corpse-pool bodies ([docs/archive/campaign/CAMPAIGN_RUNTIME.md](../campaign/CAMPAIGN_RUNTIME.md)). Only a map whose campaign module sets `PLACED_DEAD_OBJECTS` has the file; the `.pl` biped rows are skipped by the loader. |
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
Current controls: [CONTROLS.md](../../CONTROLS.md). Gameplay has collision, crouch, skinned idle/first-person animations, bounded AI and weapon state. Full script fidelity and cinematic actor choreography remain approximations. Build/test evidence: [docs/archive/campaign/CAMPAIGN_VALIDATION.md](../campaign/CAMPAIGN_VALIDATION.md).

## Cutscene patches (`tools/assets/cs_patch/<map>.json`, any map, 2026-10-27)

A map's baked cutscenes are the rows of its `CINEMATIC_SCENES` (`tools/assets/campaign_maps/<map>.py`), written from OpenCE: scene name,
script, options. A Dreamcast rule laid over those rows (a stitch of two scenes, a START lock, a trim) is not edited into them but kept in
the map's cutscene patch, one JSON file per map in `tools/assets/cs_patch/`. `campaign_maps.cinematic_scenes` lays it over the rows, so every
reader of the table (`build_cinematics.py`, `convert_campaign.py`, `cinematic_table.py`, the cutscene audio audit) sees the same patched scenes, and
`build_map.py` checks it before the map's first step. No file: the rows as written.

```
{"map": "a10",                       the file's map (must match the name)
 "notes": "...",                     optional
 "scenes": {"x20": {                 a scene name of the map's rows
     "why": "DEPARTURE (...)",       required: the Dreamcast reason (AGENTS.md: every departure explained)
     "merge": "x20_handover"}}}      options, as the rows spell them; null removes one
```

Options: `merge` (bake that tail scene onto the end of this one: the player sees one scene, the BSP and actors load once; START does
nothing from the merged part's first tick, `lock_tick` in `cinematics_report.json`; the target must have `tail` and `player_camera` and
merge nothing itself), `skippable` (false: START-locked, CINEMATIC_SCENE_LOCKED), `tail` + `player_camera` (only the statements after that
call, shot from the unit's camera at that cutscene flag), `bsp`, `difficulty`, `vm`, `movie_at` (campaign_maps/__init__.py). The build
stops with the file and the reason when a patch names a scene the map does not have, an unknown option, a wrong type, or a merge target
that is no tail scene; `build_cinematics.py` stops when a `tail` call is not in the script, a `player_camera` flag is not in the scenario, or
a merge lock tick passes 65535 (16 bits of the DCCI scene word). Today one patch: `a10.json`, x20 + the Keyes handover
(docs/archive/campaign/CAMPAIGN_PRESENTATION.md "Keyes handover merged into x20"); moving it out of `campaign_maps/a10.py` left every output byte-identical.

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

## Texture width limit and fit by shrinking (Dreamcast departure, 2026-10-20)

* Exception (user rulings 2026-10-22, `src/hero512.h`): the Chief's base map (`characters\cyborg\bitmaps\cyborg`, 512 px source) and Cortana's body map (her H2 package texture `cortana.png`, 512 px) also have a SECOND bitmaps.pak entry at data index 0xB0 (`HERO512_DATA_INDEX`), a full 512 px VQ chain of about 89 KB with its own codebook (`convert_bitmaps.py encode_hero512` / `hero512_entry`; `apply_preferred_models.py HERO512_PREFERRED` for Cortana, a10 and d40). It is selected only by `level.c hero512_pick` in a cutscene at Balanced and up while the character is within 1 wu of the camera; the 256 px (Chief) gameplay entry is byte for byte what it was. Cortana's gameplay body entry is 256 px since her ruling 2026-10-27 (`apply_preferred_models.py GAMEPLAY_SIDE_PREFERRED`, VQ ARGB4444 23,894 B against 7,510 B at 128: +16 KB VRAM and disc on a10, b40, c40 and d40; at `TEXCAP_MAX_SIDE`, and the Performance actor cap still drops it to 128 at upload); her rain and glint tiles stay 128. The rule below still holds for every other texture and every other frame.
* No upload is wider than 256 px at any preset (`TEXCAP_MAX_SIDE`, `texcap_limit`): the 12 square 512 px maps of the ten maps drop their top mip (sky: `sky\planets\threshold *`, `sky\ring\ring *`, the a50 / d20 / d40 / b30 sky maps; `characters\cyborg\fp\bitmaps\cyborg hands`; `vehicles\warthog\bitmaps\warthog`). Exceptions, because they have no mip chain and are not square: `levels\a10\bitmaps\panel strip` 1024x128, `sky\planets\threshold dusk` and `sky\sky_a30\skydusk0\bitmaps\horizon land` 512x256, `sky\sky_x10\bitmaps\galaxy` 512x128, `clouds dusk` 512x64 (97 KB in all).
* Fit by shrinking (`fit_shrink_one`, `fit_room`, level.c): during a load, a texture that does not fit makes the largest landscape or model base map upload again one mip level smaller until it does; never a HUD sheet, bump, sky or rectangle map, never below 64 px, never after the load. A gameplay load ends with 192 KB free for weapons picked up later.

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
- Rendered full-campaign playthrough and measured Dreamcast timing/memory. See [phase gates](../campaign/CAMPAIGN_IMPLEMENTATION_PLAN.md).
- BSP is not decimated (texture slivers); the budget is kept by culling (PVS, portal rectangles, back faces) and strips. Models have per-group budgets and far versions, except props (user ruling 2026-10-21, `convert_models.py PROP_MODELS`): scenery, doors and devices are Halo's own meshes, near and far, whole; only the models listed in [docs/archive/graphics/PROP_REDUCTIONS.md](../graphics/PROP_REDUCTIONS.md) are cut, by hand in Blender (`blender_decimate_prop.py`), and a prop over 3000 triangles without a cut stops the build. Other exceptions: the Chief (user ruling 2026-10-21, `convert_models.py HALO_LODS`, `src/model_tier.h`) is Halo's own levels of detail, never decimated: lod0 low, lod1 super low, and Balanced medium / Fidelity high / Xtreme super high near geometries (tier table: @92 high bits 3, far_pixels and radius for OpenCE's far switch, 6 B rows), each with its own visor and its 4x / 16x tessellations; his first-person hands (user ruling 2026-10-20, `HERO_TIERS`) also store a Balanced (0.8) and a Fidelity (whole Xbox source) near geometry. OBJECT DETAIL picks one.
- Stereo SFX, skipped bitmaps (3D, bump), `antr` keyframe quantization (animations are raw tag data, 4.5 MB).
- `credits.bik` and attract videos (intentionally skipped).
- Xbox-only `Soul` tag class has no struct mapping (1 tag, unreachable).

## Hand decimation by an artist (export/3d, import/3d)
Both folders are git-ignored (content comes from the user's disc).
```
python tools/assets/export_3d.py           # -> export/3d/ : 76 models + 9 BSPs as OBJ(+MTL, UV), LIST.md, MANIFEST.csv, README.txt
# artist decimates, puts the changed files in import/3d/ with the SAME relative paths
python tools/assets/import_3d.py           # dry run: lists what matches
python tools/assets/build_map.py --map a10 --only models,bsp   # convert_models.py / convert_bsp.py pick up import/3d automatically (--no-import to skip)
```
Textures: `export/3d/textures/*.png` (142 base-map PNGs, referenced by the .mtl files).
Folders: `weapons characters vehicles scenery devices powerups cinematics effects sky level/<bsp>`; first-person weapons are `<weapon>_fp`.
Models: best LOD only, one object per part `G<geometry>_P<part>`; the lowest LOD stays automatic; bone weights/indices are copied from the nearest original vertex.
Level: undecimated chunks, one object per `C<cluster>_M<material>`; baked lightmap colour comes from the nearest original vertex; keep chunk outlines or cracks appear. Imported chunks skip the automatic decimation.
Round trip tested: re-importing the unchanged export gives identical triangle and vertex counts.

**A hand-made mesh carries no game texture** (her rule 2026-10-27). An imported model OBJ is geometry, UVs and normals plus, at most, a material NAME; the `.mtl` and any image beside it are never read by a build (`import_3d.parse_obj` skips `mtl`, `usemtl` and `map_Kd`; 84 of the 392 `map_` lines of today's `.mtl` files point at images that are not there and nothing notices). The game texture of an imported part is the original part's own shader and bitmap: `model_overrides` replaces the vertices and triangles of the part `G<g>_P<p>` and keeps its shader index, so Halo's rock shader (or whatever the model has) is applied from the staged map data at build time. Do not copy a texture file into `import/3d`; a stray image there is harmless and ignored (the only images the importer ever reads are the explicit `textures/<name>_<tag>.png` replacements above, which are texture edits, not mesh textures).
**How an imported mesh gets its texture, exactly (build rule).** For every group of faces in the OBJ (an `o` / `g` name plus the `usemtl` in force) `import_3d.resolve_parts` picks the original parts it replaces, in this order: (1) the name holds `G<g>_P<p>` (the exporter's own): that part (a `usemtl` that names ANOTHER shader of the model is an error); (2) `usemtl G<g>_P<p>`: that part; (3) `usemtl <original shader's short name>` (the last word of its tag path, any case, e.g. `boulder_granite_large`, `interior_vinyl`): every part of the model that uses that shader; (4) `_xfar.obj` only, one group with neither: part 0 of every geometry. Anything else stops the model step with the group named: nothing is ignored or guessed. The replaced part keeps its shader index, so the game texture is that shader's base bitmap through the OBJ's own UVs (as authored; v is 1 - stored v, divided by the model's base map scale).
**Blended joints: `<name>.skin.json` beside the OBJ** (2026-10-29). A hand cut gets the skin of its nearest original vertex, so it can only bend rigidly; to add a blended joint (an elbow loop, as Halo's own shoulder rows) write `{"G<g>_P<p>": [[x, y, z, node0, node1, weight_of_node0], ...]}` next to the OBJ (`<name>_far.skin.json`, `_xfar`, `_arena` follow their OBJ). Nodes are the model's own indices (0 .. nodes-1), the weight is node 0's share (1 = node 0 only, the rest goes to node 1, OpenCE `rasterizer.c` two node skinning), and every corner of the part at that position takes the row. Every check runs when the overrides are built and stops the build: a row that matches no vertex, a part the OBJ does not have, a node outside the model, two different rows on one vertex, a bad number (`import_3d.py check_skin_rows`, `load_skin_blends`). A part with sidecar rows is never decimated again (`convert_models.py blended_exempt`: `decimate_to` keeps one node per vertex and would collapse the blended vertices). Tests: `tests/test_import_3d_blend.py`, `tests/test_convert_models_blend.py`.

**`.mtl` files and images beside an OBJ are preview only** (Blender shows them; no build reads them). The shader of an imported part comes from `G<g>_P<p>` in the object name or `usemtl` as listed above, never from `map_Kd`. The exporter writes `map_Kd ../../textures/<name>_<tag>.png` (forward slashes, relative to `export/3d/[<map>/]<category>/<name>/`, which resolve: checked on a30); the 84 dangling `map_Kd ../../../<category>/<name>/textures/...` lines in the committed `import/3d/*/**.mtl` are from an older exporter layout and are harmless.
**UVs are stored as int16 / 32767 of u / (base map u scale) and (1 - v) / (base map v scale)**, so its quantized integer must lie in -32768..32767 (the decoded lower endpoint is -32768/32767, slightly below -1). The validator checks the rounded stored integers, including that exported endpoint. `model_overrides` moves a part that sticks out by WHOLE tiles (one shift for the whole part, so seams stay continuous; textures repeat, the look is unchanged) and reports `uv_shift_tiles` in the part table; a part whose UVs span more than the range (3.5 tiles with scale 1) stops the build with its name. Nothing is clipped silently (the marine head parts G17/25/30/40/45/50_P1 had two vertices at v = -0.052).

The model step prints one table per imported mesh and stores it in `models.json` (`import_3d`: per kind model / far / arena / xfar, rows `part`, `shader`, `bitmap`, `triangles`, `vertices`, `uv` box, `orig_uv` box, `tiled`):
```
import/3d 88 scenery/boulder_granite_large: part -> shader (bitmap) -> triangles / UV range (xfar: one rock for every permutation)
  G0_P0 -> boulder_granite_large (boulder_granite_large) -> 16 triangles, UV [0.157, 0.873, -0.996, -0.084]
```
The build STOPS (`ImportMaterialError`) when a group matches no part, names a part the original does not have, says a different shader than the part's own, has no UVs where the shader has a base map, has non-finite UVs, or has a UV box more than one tile outside the original part's box on either axis (`import_3d.UV_TILES`). A UV box that merely reaches past the original's (tiling) is allowed and printed as `tiled`. All 71 imported meshes of today's `import/3d` pass these rules.

The far versions follow the same convention: `<name>_far.obj` (far geometry of a vehicle cut), `<name>_arena.obj` (OUTPOST / FIREFIGHT arena tier, `models_a.pak`) and `<name>_xfar.obj` (the far-far prop tier, `models_x.pak`, docs/PERF_NOTES.md "Far-far props"). A `_xfar.obj` whose objects carry no `G<g>_P<p>` name is part 0 of EVERY geometry of the model (one rock for the five permutations of a boulder).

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
- **Texture edit names are per map.** The stem is `<clean(bitmap tag name)>_<that map's bitmap tag index>` (tag indices differ between maps: `cyborg_1388` is a30's, b30's is another number); a10's `import/3d/textures/` is its edit folder, every other map has `import/3d/<map>/textures/`. A file whose index is not a bitmap of that map, or whose name differs from that bitmap's, prints `WARNING import/3d: textures/<file> replaces nothing in <map>` (with the tag the name WOULD be) in convert_bitmaps, convert_models, convert_bsp, bake_impostors and export_3d, and is ignored. Save an edit as RGBA: an RGB PNG makes the bitmap opaque and a warning says so when the original had cutout or translucent alpha.
- Every derived product sees the edit, not only the game texture: after `convert_bitmaps.enable_edits(m, map)` (called by convert_models, convert_bsp, bake_impostors, export_3d) `convert_bitmaps.decode` returns the edited first bitmap of a tag, so the far cards (`impostors.pak`), the BSP alpha cuts, the model soft / SH4DER colours, the reflection masks and the exported base maps follow an edited texture. `--no-import` turns it off.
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
   Hidden layers (`hide_layers`, user boot 2026-10-20): H2 draws her depth-tested, the DC without depth write (the TR list
   autosorts, so no per-object depth pre-pass), so everything under her skin shows through: whole eyeball discs, doubled lips.
   `hide_layers` dropped the teeth, cut the eyeballs at the head shell and dropped the mostly hidden mouth pocket and lid folds
   (1135 / 1738 / 2551 triangles). Undone 2026-10-27 (the user: her original, unchanged model): `HIDE_LAYERS = False`, every tier
   ships Halo 2's section as is, teeth and eyeballs included: 1162 / 1820 / 2688 triangles, 1569 / 1806 / 1999 vertices. Teeth
   and eyes sample the same `cortana_alpha` texture, so no new bitmap. Halo 2's low section (Performance) has no eyes or teeth.
   Writes `import/prefer/characters/cortana/cortana.dcactor` (`model.obj` + `skin.json` = Fidelity, `model_<tier>.obj` +
   `skin_<tier>.json` for Performance / Balanced, listed under `"tiers"` in `actor.json`; `custom_models.build_blob` makes three
   geometries and the `model_tier.h` table) and `export/h2/cortana/preview.npz`.
3. Check in Blender: run `tools/assets/blender_cortana_preview.py` inside Blender (MCP: `exec(open(path).read())`). It builds the
   "Cortana Retarget" collection: H2 source pose, retail H1, retargeted H2 on the H1 rig, both rigs playing every H1 Cortana base
   and a10 cinematic clip (timeline markers).
4. Map build: the `preferred-models` step (a10, d40). She is never a card (user ruling 2026-10-20): `characters\cortana\` is in
   `bake_impostors.EXCLUDE` / `cutscene_profiles.EXCLUDE_PREFIXES` and no longer defaults to Card in cutscenes; a profile row that
   still asks for a card gets the "will draw the model" warning.
   b40 and c40 (user request 2026-10-22) draw her as `characters\cortana\halo_enhanced\halo_enhanced` (3460 triangles, the Halo 1
   enhanced model), which the swap above never touched. It has the same rig as `characters\cortana\cortana`: 41 nodes, 4 markers,
   the node and marker tables byte for byte equal (sha1 `RIG_SHA1`, checked by `apply_preferred_models.rig_sha1`; the same bind
   pose, so the same `BONE_MAP` and the same package skin). `apply_preferred_models.PREFER_ALSO` therefore builds the one package
   onto that model too (donor still `characters\cortana\cortana`; a model whose rig differs is refused), with its own bitmap tags
   `preferred\characters\cortana\halo_enhanced\halo_enhanced\<material>` and the same 512 px cutscene entry (`HERO512_PREFERRED`).
   Runtime: `src/level.c is_cortana_model_name` (additive dim, code rain, 512 px map, hero tier, hologram draw) and
   `convert_models.HERO_MODELS` / `tools/mapeditor/state.py HERO_MODELS` (a hero: no QEM character tiers, no low actor version)
   know both names. Model 91,324 B -> 158,212 B in b40 and c40; only the BSPs that place her (`b40_c`, `c40_c`) move, +66,888 B each.
Her animations stay the Halo 1 graph and a10 cinematic clips (OpenCE behaviour); only mesh, skin and texture change.

## Collision features (`bsp/<name>.dcm`, DCMF v2, 2026-10-21)

Stage 2 of replacing the port's body mover (`src/collision.c coll_slide_height` step-up redo, ring spheres) by OpenCE's `collision_move_pill`
(`units/bipeds.c:2633` from `biped_update_physics`; `physics/collisions.c collision_move_pill` / `collision_move_point`;
`physics/collision_features.c`). The file holds exactly what that move reads from the sbsp collision BSP, next to the `.dcc` it pairs with
(same leaf and plane index space; the `.dcc` still holds the bsp3d nodes and planes, the `.dcm` repeats only their counts to cross check).
Writer `tools/assets/collision_features.py` (called by `convert_collision.py`; `--no-features` skips it, `--features-only` writes only the `.dcm`
and leaves `.dcc` / `.dcv` untouched), executable specification `collision_features.Dcm` (reference reader) and
`query_baked`, tests `tests/test_collision_features.py`. Read in place by `src/bipmove.c` (`bipmove_init_tables`, tests `tests/test_bipmove.py`); the game's actors AND the player move on it through `src/actor_mover.c` (loaded next to the `.dcc` by `level.c load_assets`, in every gameplay BSP; a cutscene does not load it; a missing, stale or short file, or a heap that is short of the file + structures + the derived reserve, leaves the old fallback mover running and prints one line, but that mover has no step-up and cannot leave the a30 start pod: since K2-C3 a missing or stale `.dcm` is a disc BUILD failure, `tools/assets/mover_files.py` called by `build_map.stage_map` and `build_map.stage_a10_disc`, docs/PERF_NOTES.md "K2-C3"). **v2** (2026-10-21) adds the `neigh` table below and the version check of the reader refuses v1.
Staging: `build_map.stage_map` / `build_map.stage_a10_disc` copy it with the other `bsp/*` files (suffix `.dcm` added to their list; `bsp/<name>.features.json`
is PC only); the loader finds it by the same path rule as the `.dcc` (the `"%s/bsp/%s.dcc"` format string in `level.c` with the `.dcm` suffix instead), no C file changes needed to stage it.

**OpenCE trace (what is confirmed, what the file drops).** `collision_bsp_test_sphere` (`physics/collision_bsp.c:1184`) descends the bsp3d,
keeping a plane stack (`bsp3d_test_sphere_recursive` :1990), and for each leaf reference whose `plane_designator` is on the stack projects the
centre onto that plane and walks the reference's bsp2d (`bsp2d_test_sphere_recursive` :1783) to surfaces that
`collision_surface_test_sphere` (:1378) tests exactly (ring vertex inside radius, ring edge hits the sphere, else centre inside the projected
polygon). Results (vertex, edge, surface indices, 256 entries each, `add_feature` :1354 first occurrence only) become features through
`collision_features_from_vertex/edge/surface` (`collision_features.c:263/321/426`) with radius + 0.0625 (`collisions.c:875`).
Verified by exporter assertions on all 68 BSPs of the ten maps: every surface a reference reaches has the reference's full 32 bit plane
designator (index and flip bit), so the reference is dropped and the bsp2d is flattened into one ordered surface list per leaf; every ring closes
in 3..8 edges with continuous vertices; no edge has a NONE surface; the owner key below is unique.
The bsp2d distance cuts only skip surfaces whose exact test rejects them: **sets are identical** to OpenCE's pruned walk; the discovery
order of a surface that lies in several bsp2d cells of one reference can differ (OpenCE finds it at the first cell its cuts reach, the flat list at
its first cell). That only reorders equal-t ties between prisms of the same plane (identical hit plane). Not reproduced: the 256 entry cap
counts invalid edges in OpenCE (no identity here), the runtime caps valid edges, surfaces and vertices independently.

**File layout** (little endian, sections 4 byte aligned, offsets from the file start; header 128 B = `DCMF` + 31 u32 words in this order):
`version`=2, `dcc_nodes`, `dcc_planes` (the `.dcc` header's counts, loader must refuse a mismatch), `leaves`, `surfaces`, `vertices`, `file_size`,
`vmode`, `nx ny nz`, `bits` (bx | by<<8 | bz<<16), `off_axis`, `off_vert`, `off_vsurf`, `off_sdir`, `off_sbits`, `sbit_count`, `off_ldir`,
`off_lbits`, `lbit_count`, `off_breakable`, `breakable_count`, `off_climb`, `climb_count`, `off_phys`, `phys_bytes`, `off_neigh`, `neigh_count`, 2 reserved zeros.

| Section | Content |
| --- | --- |
| axis (`vmode` 0 only) | `f32 X[nx], Y[ny], Z[nz]`: the distinct vertex coordinates per axis, bit exact (ascending as bit patterns). |
| vertices | `vmode` 0: `vertices` records of `bx+by+bz` bits (<= 48), back to back from bit 0 of `off_vert` (LSB first): x index in `bx` bits, then y, then z. `vmode` 1: `f32 x y z` x vertices (chosen when smaller; terrain). Vertex ids are first use order along the surfaces. |
| vsurf | `u16[vertices]`: the surface `collision_features_from_vertex` takes flags / material / surface id from (`edges[vertex.first_edge].surface_indices[0]`). |
| surface directory | per block of 8 surfaces (`SURFACE_BLOCK`), blocks grouped by 32 (`SUPER_BLOCKS`): first `nsuper` x `{u32 bit offset, u32 vertex top}` then `nblocks` x `{u16, u16}` relative to the superblock's pair. The bit offset indexes `off_sbits`; the vertex top is how many vertices surfaces before the block introduced. |
| surface bits | per surface of a block, in order (state reset at the block start: previous plane / flags+material = none): **plane** 1 bit "same 16 bit value as the previous surface", else 16 bits `index (15) | flip << 15` = OpenCE `plane_designator` (index into the `.dcc` planes, flip = bit 31 of the designator); **fm** 1 bit "same as previous", else 10 bits `flags (4: two_sided 1, invisible 2, climbable 4, breakable 8) | material << 4` (material 63 = none, OpenCE `material_index` -1); **n-3** 3 bits (ring length 3..8); **ring** n times: 1 bit (0 = a new vertex, id = vertex top, top++; 1 = back reference, id = top-1-EG3); **valid** 1 bit "any ring edge is a feature edge"; if 1: n mask bits (bit k = the ring edge starting at ring vertex k, to vertex k+1 cyclic) and for each set bit in ascending k: 1 bit "this surface owns the edge" (1) else 0, 1 sign bit (1 = owner id above this id), EG2(\|owner - this\| - 1). |
| leaf directory | same structure per block of 8 leaves; the state is the surface top (how many surfaces earlier leaves introduced). |
| leaf bits | per leaf (leaf index = the `.dcc` node leaf index): EG0(count), then per item 1 bit (0 = the next new surface, id = surface top, top++; 1 = EG3(top-1-id)). Item order is query order. |
| breakable | `{u16 surface, u8 breakable_surface_index, u8 pad}` sorted by surface (OpenCE keeps the index only for flag 8 surfaces; `breakable_surface_flags` runtime state decides which are broken). |
| climb | `{u16 surface, u16 first}` x climb_count then a sentinel `{0xFFFF, total}`, then `{u16 neighbor surface, u8 ring edge k, u8 reverse}` entries (reverse = the surface is the edge's surface_indices[1]): for every surface the ring edges whose neighbor has the climbable flag, i.e. what `bipeds.c:2731` reads for a non `climbs_anything` biped. |
| neigh | same layout as `climb` (`{u16 surface, u16 first}` x neigh_count, sentinel, `{u16 neighbour or 0xFFFF none, u8 ring edge k, u8 reverse}`), listing the ring edges where the run time neighbour rule below is not exact: what `bipeds.c:2731` reads for a `climbs_anything` biped (flood forms), which walks **every** ring edge, not only climbable neighbours. Measured on the 68 BSPs: 107,699 entries in 55,654 rows over 3,993,404 ring edges (2.7%), mean 9.6 KB, largest `c10_interiord` 30.4 KB. |
| phys | biped physics rows, below. |

Bit order: bit i of a stream is bit (i & 7) of byte (i >> 3); a field's first bit is its least significant bit. EGk (Exp-Golomb order k): q one bits, a zero
bit, then the q+k low bits of (v + 2^k) (its leading one is implied); cost 2q+k+1 bits. Orders are `EG_VERTEX 3, EG_OWNER 2, EG_COUNT 0, EG_SURFACE 3`.

**Edges.** A ring edge k of surface S is OpenCE edge e = (v0, v1, s0, s1): S is s0 (the owner, ring runs v0 -> v1) or s1 (ring runs v1 -> v0). Only edges for
which `collision_features_from_edge` (:321) makes a cylinder are marked: different plane designators and (same plane index) or (same flip: triple product
`(n0 x n1) . (v1 - v0) > -0.0001`) or (different flip: `< 0.0001`), computed in float32 at export (0 of 744,663 valid edges decide differently in float64; 10 lie within 2e-6 of
a threshold). The feature takes flags, material, surface id from the owner (surface0). Dedupe key of an edge = (owner surface, canonical start vertex v0); any
ring edge hit that is unmarked only sets `hit_feature` (the surface is added without the centre test) and needs no identity.
**Runtime query** (stage 3): OpenCE's plane stack descent over the `.dcc` nodes; per overlapped leaf decode its surface list (decode a block of 8, cache decoded surfaces);
for each surface whose designator is on the stack: `plane = planes[index]` negated if flip, projection axis / sign / `center2d` as in `collision_bsp.c:2090` (the
`projection_sign != flip` rule), run `collision_surface_test_sphere` over the ring points; vertex hits add vertex ids, hits on marked edges add (owner, v0), then
the surface; build features exactly as `collision_features.c` (vertex: `collision_features_from_point` with the vsurf surface; edge: line from the canonical v0 along v1-v0
with the owner's attributes; surface: polygon prism from the ring in ring order with the surface's own designator plane).

**Flattening verified (MEASURED, `python tests/test_collision_features.py --verify <map>:<bsp> --queries N`, sample centres near random surface vertices, radii 0.26-1.7):** a10a 2000 queries, a30_a 2000, a30_b 2000, b30a 600, b30b 300, c20_3 600, d20_hangar 600, d40b 600: 0 differences in sets (surfaces, vertices, valid edges, leaves) against OpenCE's pruned bsp2d walk, 0 differences in order against the unpruned walk, structure check (every ring vertex position, valid bit, owner, material, flags, designator, leaf list, vsurf against the sbsp tables) 0 problems; queries that fill the 256 entry arrays are compared on surfaces and vertices only. The Python walk equals the scratchpad C port of OpenCE on 1500 a10a queries (0 differences).

**Sizes (MEASURED, 68 BSPs of the ten maps, `tests/test_collision_features.py test_size_gate`, v2).** Largest `c20_3` 501,564 B (489.8 KB; v1 was 489,504 B: the `neigh` table adds 12 KB there, 9.6 KB on average, 30.4 KB at most;
v1 section sizes of c20_3: vertices 142 KB incl. axis tables, vsurf 47, surfaces 191 + dir 15, leaves 84 + dir 9); a30_b 458,668 B; mean 270.3 KB; total 18,821,292 B (17.95 MB, v1 18,167,616 B) on disc for all maps (b40 and c40 share most
BSPs, staged once per map). Per map (files, bytes, mean KB, largest): a10 9 / 2,888,880 / 313.5 / a10f 443,096; a30 2 / 833,032 / 406.8 / a30_b 458,668; a50 4 / 1,370,640 /
334.6 / a50_hangar 371,716; b30 2 / 621,496 / 303.5 / b30a 416,868; b40 13 / 2,415,940 / 181.5 / b40_b 368,296; c10 6 / 1,788,700 / 291.1 / c10_exteriora 336,868;
c20 4 / 1,765,064 / 430.9 / c20_3 501,564; c40 13 / 2,451,092 / 184.1 / c40_b 397,236; d20 5 / 1,717,764 / 335.5 / d20_hangar 450,924; d40 10 / 2,968,684 / 289.9 / d40b 433,180. All under the 600 KB limit; with the
bipmove caches (36,112 B) the largest is 525.1 KB, and 600.1 KB with the 76,820 B scratch block the loaded BSPs share.
RAM at runtime = the file (the sections above are read in place) + a decoded surface cache. The raw sbsp tables are about 2-4 MB per BSP (counted from the element sizes: 12 B surfaces, 24 B edges, 16 B vertices, 20 B bsp2d nodes, 8 B references and leaves); the first
estimate (1.4-1.9 MB) assumed raw u32 tables. How the size came down: flat leaf lists instead of refs + bsp2d nodes, edge records dropped (ring + owner delta), renumbering by first
use, per axis coordinate tables with bit packed indices (a10a vertices 240 KB -> 90 KB), Exp-Golomb back references (rings 160 KB -> 90 KB in a10g), plane / flags /
material "same as previous" bits. Tried and not kept: plane delta codes (no gain, planes are not local), a u8-delta byte layout (703 KB for c20_3).

**Biped physics rows (`phys` section, same bytes in every `.dcm` of a map).** `u32 biped_count, row_size (=128), player_unit_tag, variant_count`; the matg
`player information` as 17 f32 (`walking_speed, double_speed_multiplier, run_forward/backward/sideways_speed, run_acceleration, sneak_forward/backward/sideways_speed, sneak_acceleration,
airborne_acceleration, multiplayer_only_speed_multiplier, stun_movement/turning/jumping_penalty, minimum/maximum_stun_time`) + `global_gravity` f32 (0.0035651792 wu/tick^2, `physics/physics.c:287`);
then one 128 B row per `bipd` tag in the map's tags.pak (8-19 per map), sorted by tag index, 32 words: `tag_index` (tagindex.bin), `gp_kind` (`actor_kinds.unit_kind`), `biped_flags`, `unit_flags`, `collision_radius`,
`collision_height_standing`, `collision_height_crouching`, `maximum_slope_angle`, `minimum_normal_k`, `downhill_k0`, `downhill_k1`, `downhill_velocity_scale`, `uphill_k0`, `uphill_k1`,
`uphill_velocity_scale`, `jump_velocity`, `crouch_transition_velocity`, `crouch_transition_time`, `maximum_soft/hard_landing_time`, `minimum_soft/hard_landing_velocity`,
`maximum_hard_landing_velocity`, `death_hard_landing_velocity`, `flying_velocity`, `flying_sidestep_velocity`, `flying_acceleration`, `flying_deceleration`,
`flying_crouch_velocity_modifier`, `stunned_movement_threshold`, `standing_camera_height`, `crouching_camera_height`. These are `biped_definition.h` fields read by `biped_get_physics_pill` (:664),
`biped_update_moving` (:3540-3860) and `biped_update_physics`. **Resolved unknown:** the cache tags carry the runtime fields the OpenCE source never computes
(`runtime_minimum_normal_k` = `cosine maximum slope angle`, `runtime_downhill_k0/k1` = `negative sine downhill falloff / cutoff angle`, `runtime_uphill_k0/k1` = `sine uphill falloff / cutoff angle`,
`runtime_crouch_transition_velocity` = `crouch camera velocity`); checked on every bipd of the ten maps: minimum_normal_k = cos(maximum_slope_angle) (grunt / elite 0.5, marines and the Chief 0.7071), the
four sines equal +-sin of the angle fields, crouch velocity = 1/(crouch_transition_time x 30), all to 1e-5. Tags of one GP kind differ (marine 3-4 distinct rows per map), so rows are per tag; the runtime
needs the actor's unit tag: the **variant table** after the rows, `variant_count` pairs `u32 actv_tag_index, u32 bipd_tag_index` sorted by actv (every `actv` in the map's tags.pak whose `unit` has a row; 14-36 pairs a map, 8 bytes each), is the actv -> unit link of OpenCE (`actor_customize_unit` / `unit_new` take the variant's unit). An actor's spawn row already carries its `variant_tag` (the actv tag index), so the spawn rows did not need a new field and `CAMPAIGN_VERSION` stays; `src/actor_mover.c` looks the row up by the variant and falls back to the first row of the actor's GP kind (a counter on the VERBOSE MOVE row, `fb`) only for an actor without a variant. The reader is strict: it accepts the section only when its size is exactly head + player information + rows + the variant table. Flood infection forms (`flood_infection`, `nopop`) have `climbs_anything`.

**Neighbour across a ring edge, any edge (`neigh` table + run time rule, v2).** `bipeds.c:2713` takes `edge->surface_indices[!reverse]` of every ring edge of the support surface; a
`climbs_anything` biped (44 of the 1,018 biped rows, flags 0x5f9 / 0xdf9) accepts any of them, others only climbable ones (the `climb` table, 5,556 entries). A full adjacency would cost about 1 B per ring entry
(~60 KB a BSP, not built). `bipmove_surface_neighbour` finds it without that: (1) the `neigh` table above when the edge is listed; (2) otherwise the one other surface whose ring runs end -> start over the same two
vertex ids (the `.dcm` numbers each bsp vertex once), looked for with a sphere query of radius 0.004 at the edge middle (surfaces, and owners of the feature edges it reports), then in the surface lists of
the leaves a sphere of radius `NEIGH_LEAF_RADIUS` 0.25 visits. The writer lists a ring edge unless exactly one other surface runs the edge backwards, it is the edge's other surface, and a leaf within that
radius lists it (vectorised bsp3d descent at export, 10% radius margin, leaf cap of the query state 256 counted with a 10% larger radius); the other 97.3% need nothing. Why the simple rule is not enough: 2.4% of
the ring edges have a vertex pair shared by four surfaces (two edge records between the same two vertices, e.g. thin walls on a floor: any of two backwards rings fits), and the neighbour polygon of a few
(1-8 per BSP: sky box polygons with edges 300 wu long at coordinates of 260 wu, thin geometry whose cell the sphere does not touch) is not in the leaves around the edge middle. **Verified on every ring edge of all 68 BSPs
(3,993,404 edges): 0 differ from the raw edge records** (`tests/test_bipmove.py NeighbourTests`, C mode `neighbours`, 5 BSPs by default). Cost, host x86-64: 0.40-0.72 us per lookup (mean 0.55 us, a table hit is a binary search,
a miss is one tiny sphere query); a chained climber walk costs +4 to +6% per tick over the baked-climbable-only code (a10a 11.8 -> 12.3 us, c20_3 4.56 -> 4.82, d40h 5.25 -> 5.55 us) while sticking on 150-240x more ticks. The `reverse` byte is
only known for listed edges and climbable neighbours; the other edges use the ring direction for the order of the end points of the distance test (float rounding of the closest point, tie breaks identical in 3,296 stuck ticks against the compiled OpenCE).

**Still missing for the OpenCE mover (not exported here).** (1) Adjacency: done in v2 (see above). (2) Collision-model surfaces of door machines (`doorcoll.pak` stays a DCCB v3 hull; scenery, controls and light
fixtures have them since K2-C2, see the next section), other bipeds, vehicles. (3) The matg `physics`/water blocks, `collision_cluster_index_from_leaf`
(object cluster lookup by collision leaf, `collisions.c:~990`) - the `.dcv` DCLF table maps structure leaves, not collision leaves. (4) Frame-info root motion that decides AI velocity (`bipeds.c:3663`). (5) The loader
and C query exist (`src/bipmove.c`, stage 3, host tests only); the game calls it for the gameplay actors (`src/actor_mover.c`, 2026-10-21) and, since K2, for the player's body too (the step-up redo and `device_step` are deleted). (6) Breakable surface runtime flags (the reader takes a bit vector). The exporter's queries
were first checked against a hand port of OpenCE (`oce.c`, 0 differences in 1,500 a10a queries); the stage 3 tests compare the C reader with OpenCE's own functions compiled on the host (`tests/oracle/`, `tests/test_bipmove.py CompiledOpenCETests`).

## Object collision features (`campaign/objfeat.pak`, DCOF v1, 2026-10-21)

OpenCE `physics/collisions.c collision_get_features_in_sphere` :870-960 puts the structure's features AND those of every nearby object (`object_get_features_in_sphere` -> `collision_models.c
collision_model_get_features_in_sphere` :295 -> `collision_features.c collision_bsp_get_features_in_sphere` with the node matrix) into ONE list, and `collision_move_pill` resolves it in
one pass. The player and the actors do the same since K2-C2 for static scenery, controls and light fixtures: the coll tag parts of `objcoll.pak` (one bsp per valid coll node, permutation 0)
now also have a `DCMF` each (the format above, `collision_features.py build_model(bsp, objects=True)`: no climb / neighbour tables, no biped rows, the part's bsp3d nodes and planes stay in its
DCCB v3 blob and the `.dcm` repeats only their counts). `objfeat.pak` holds them in `objcoll.pak`'s part order (`DCOF` v1: 16 B header, `<II>` offset / size per part, 4 B aligned blobs).
`objcoll.pak` itself is byte for byte what it was (the DCCB trees serve rays, projectiles, sight and the fallback mover).

Sizes (all ten maps, from the tags; 8 bytes a part more in the pak): a10 18.9 KB (14 parts, 940 surfaces), a30 18.3 KB (14, 873), a50 42.5 KB (26, 2,216), b30 19.5 KB (23, 885), b40 24.6 KB,
c10 25.1 KB, c20 16.9 KB (5 parts, the largest part 15.1 KB), c40 20.2 KB, d20 44.7 KB, d40 16.6 KB. RAM at run time = the pak + 1 `bipmove_bsp_t` per part (about 250 B) + ONE decode cache shared
by all the parts of the map (`bipmove_cache_t`, 37 KB: a cache per part would be 0.5-0.9 MB); the per-slot `owner` pointer lets the parts share it.

Placement (`objcoll.c objcoll_gather`, the provider `bipmove_set_objects` takes): per instance the placement's translation, rotation and uniform scale are composed with the part's `to_node`
(a rotation + translation: the inverse of the node's bind matrix) into the 3x4 node -> world matrix OpenCE keeps for the object and its inverse; the query sphere goes through the inverse
(radius divided by the scale, `collision_models.c:380`), the part's own bsp3d descent finds its surfaces / feature edges / vertices, and the features are built from the points ALREADY
transformed (`collision_features_from_*` with a matrix: the polygon's points and plane, so the prism's projection axis, the lowering of a ceiling facing plane by the pill height and the
edge cylinders are world space). An object's feature has no surface index (`surface = -1`), as in OpenCE (`object_index != NONE`).

Verified by `tests/objfeat_test.c` (python: `tests/test_object_features.py`): random placements (yaw / pitch / roll, scale 1 and 1.3) of every model of a10, a30, a50 and b30 (1.66 million random pill
points, widths 0.12-0.3, heights 0 and 0.2-0.5) against an independent double precision polygon oracle (slab over each polygon, cylinder per marked edge, the two vertical prisms of an edge,
sphere and vertical cylinder per vertex, all moved by the pill height as OpenCE does): 0 disagree beyond 2 mm (float noise); the 150 queries that fill a 256 entry feature list are skipped (the
engine drops what the oracle sees there, as OpenCE does).

## Flood soft groups channel (F1, 2026-10-24; cosmetic departure, boot pending)

`convert_models.convert` writes the Stage C sparse channel (part flag 0x2000 PART_BODY_MOTION, part +36 the model-relative channel offset) on the sac parts of two retail models, flagged 0x1000 PART_BODY_SOFT so the weight byte reads differently: bits 6..7 the group, bits 0..5 the weight / 63. `body_weights.py` SOFT_MODELS / `soft_weights` (SOFT_VERSION 1) decide it from bone names and mesh topology, no hand paint: a vertex's skin weight to its group's bones, faded to 0 over 2 welded mesh rings from any vertex skinned to no sac bone. Only the listed shaders: the infection form's `infection_tentacles` part never has a channel; the tentacle, `body-tail` and antenna bones are never in a group. Each group's anchor is the node whose DCMD node pad (+6, 0 elsewhere) is group + 1; the runtime (`level.c soft_model_flags`) reads the pads at load. An unknown skeleton gets nothing.

| Model | Groups (anchor first) | Moving vertices (all geometries) | Blob growth |
|---|---|---|---|
| `characters\flood_infection\flood_infection` | `frame body-sac` | 61 (the sac's 13 .. 33 per LOD; 0 on the tentacle part) | +212 B (19,816 -> 20,028) |
| `characters\floodcarrier\floodcarrier` | `frame sack root` + `frame sack center`; `frame sack left`; `frame sack right` | 177 of 590 | +546 B (22,164 -> 22,710) |

Vertices, indices, the pad byte (byte 15) and every other part byte are identical with and without the channel (`tests/test_body_motion.py FloodSoft`, needs the Xbox image). The viewer's pak (GALLERY) and low-only builds carry none. Rebuild: models.pak of the maps that load these two models (c10, c20, c40, d20, d40) and restage; nothing else changes.

## Flood soft groups, combat forms (F2, 2026-10-24; cosmetic departure, boot pending)

Her pick (option 2 of `69_flood_F2_STOP.md`): the combat forms have one body shader for host and growth and no growth bone, so `body_weights.growth_weights` (SOFT_VERSION 2) finds the growth by the skin texture's growth colour AND the mesh. Weight = growth colour (HSV box round the pale cream-yellow growth: hue 45 deg +- 20..32, saturation under 0.42..0.58, value over 0.42..0.56; a 5 x 5 texel average at the vertex uv; camo green, leather brown, the Elite's grey-blue skin and the brown fibres score 0) x (0.3 + 0.7 x protrusion), where protrusion is the vertex's height along its normal above its welded neighbours over the mean edge length MINUS the same measure averaged over its 2-ring (a cyst, lump or hanging end stands out; a convex shoulder or chest does not). Only vertices whose first bone is `bip01 spine`, `spine1`, `l clavicle` or `r clavicle`; the part's open edges (the joins to the other regions) and every other vertex stay still, faded over 1 ring. Groups: spine1 + spine, l clavicle, r clavicle. The anchors' node pad carries bit 0x10 (SOFT_RANDOM): the runtime rolls each actor.

| Model | Moving vertices (all geometries) | Super high, base: strong / light | Blob growth |
|---|---|---|---|
| `characters\floodcombat_human\floodcombat_human` | 202 | torso 15 / 85, shoulders 0 / 26 | +626 B (112,092 -> 112,718) |
| `characters\floodcombat elite\floodcombat elite` | 88 | torso 3 / 13, shoulder hump 2 / 32, head-region hump 0 / 10 | +284 B (74,460 -> 74,744) |

Strong = weight 0.6 .. 1 (protruding growth), light = under 0.6 (flat growth skin), none = host anatomy and the joins. Vertex, index and pad bytes unchanged (`tests/test_body_motion.py FloodGrowth`). The preview stills for her approval: `<scratch>\dc-halo-69\flood\f2_mask_*.png` (scratch, not shipped). Rebuild: models.pak of c10 c20 c40 d20 d40.

## 512 px VQ picks: command display, Keyes, Johnson (2026-10-29, her quality choice)

Halo: DCE DEPARTURE on texture size only (OpenCE uploads the source size; the port stores 128 px by default). `convert_bitmaps.py HIRES512_BITMAPS`:
VQ with mips, side `hero512_twin_side` (never upscaled: only a 512x512 source becomes 512; 512x256, 256x512 and 256x256 sources become 256).
A side over 256 sets pak flag 8 (`texcap.h TEXCAP_F_KEEP512`), which lets it past `TEXCAP_MAX_SIDE`. The Performance cap still makes Keyes and Johnson 128,
and the load's FIT shrink still drops mips under VRAM pressure. When the gameplay entry is as large as the cutscene twin (`hero512`), the twin is not made.
Bytes: VQ 512 = 89,430, 256 = 23,894, 128 = 7,510.

| map | tag | bitmap | source | old side | new side | VRAM in gameplay | cutscene twin no longer made |
| --- | ---: | --- | --- | ---: | ---: | ---: | ---: |
| a10 | 1706 | command display | 512x512 | 128 | 512 | +81,920 | - |
| a10 | 407 | captain_head (Keyes) | 256x256 | 128 | 256 | +16,384 | 23,894 |
| a10 | 409 | captain_body (Keyes) | 512x256 | 128 | 256 | +16,384 | 23,894 |
| a10 | 441 | marine_arms_johnson | 256x512 | 128 | 256 | +16,384 | 23,894 |
| a30 | 394 | marine_arms_johnson | 256x512 | 128 | 256 | +16,384 | 23,894 |
| a30 | 2087 | marine_body johnson | 512x256 | 128 | 256 | +16,384 | 23,894 |
| a50 | 89 / 91 | captain_head / captain_body | 256x256 / 512x256 | 128 | 256 | +32,768 | 47,788 |
| a50 | 170 / 1296 | marine_arms_johnson / marine_body johnson | 256x512 / 512x256 | 128 | 256 | +32,768 | 47,788 |
| b30 | 694 | marine_arms_johnson | 256x512 | 128 | 256 | +16,384 | 23,894 |
| b40 | 1422 | marine_arms_johnson | 256x512 | 128 | 256 | +16,384 | 23,894 |
| c10 | 1415 / 1604 | captain_head / captain_body | 256x256 / 512x256 | 128 | 256 | +32,768 | 47,788 |
| c10 | 594 / 2919 | marine_body johnson / marine_arms_johnson | 512x256 / 256x512 | 128 | 256 | +32,768 | 47,788 |
| d20 | 64 | flood_captain (Keyes, Flood form) | 512x512 | 128 | 512 | +81,920 | 89,430 |
| d40 | 1475 / 1477 | captain_head / captain_body | 256x256 / 512x256 | 128 | 256 | +32,768 | 47,788 |
| d40 | 962 | marine_body johnson | 512x256 | 128 | 256 | +16,384 | 23,894 |
| c10 | 1377 | monitor_base (343 Guilty Spark) | 512x512 | 128 | 512 | +81,920 | 89,430 |
| c20 | 60 | monitor_base (343 Guilty Spark) | 512x512 | 128 | 512 | +81,920 | 89,430 |

Per map, VRAM in gameplay / disc net: a10 +128 KB / +58 KB, a30 +32 / -15, a50 +64 / -29, b30 +16 / -7, b40 +16 / -7, c10 +64 / -29, d20 +80 / -7, d40 +48 / -22 (KB).
Not changed: the siblings `command nos` and `static blue-v`, Keyes' `_multi`, eyes and patch decal, Johnson's 128 px face (no larger source).
