# a10 (Pillar of Autumn) asset pipeline

All assets are converted from the user's own Xbox disc (`HALO_XISO` in `config/config.local`); nothing is committed.

```
python tools/assets/build_a10.py          # everything, stages assets_build/disc/ (menu files + a10/ + every built Alpha map)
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
| `bitmaps.pak` (+ `bitmaps.json`, PC only) | 485 `bitm` | `DCBM`, 32-byte entries, PVR textures: twiddled, mipmapped, VQ (≥32px), RGB565/ARGB1555/ARGB4444; max 128px (64 sprite/cube, 256 UI/lightmap, 512 sky). Detail maps: 128px, always RGB565, mips faded to grey like the Xbox tool (`detail_fade`, OpenCE `bitmap_extract.c`), VQ codebook entry 0 pinned to exact grey ([DETAIL_MAPS.md](DETAIL_MAPS.md)). Sky bitmaps keep their aspect: a rectangle (row `height` != 0) is a row or column of twiddled squares, no mips. Sprite sequences in json. 3D textures and P8 bump/height maps skipped (32 data elements). |
| `bsp/*.dcb` | 9 `sbsp` | `DCBS` v5 render chunks per cluster x material, Halo's own triangles as halo-64 keeps them (`--ratio < 1` decimates, but MeshLab collapses stretch textures), wound for back-face culling, stored as strips (~1.9 vertices per triangle), lightmaps baked into vertex colour (`--lm-gain`), 32-byte PVR-ready vertices, portals, player start. v5 adds a `detail_layers` side blob (header words 108/112; 2 layers x 20 B per material: detail bitmap, uv scale, far distance, blend function; [DETAIL_MAPS.md](DETAIL_MAPS.md)). Older v2-4 files load without detail. |
| `models.pak` | 76 `mode` | `DCMD` skinned models: nodes, regions/permutations (best + lowest LOD), markers (every instance of the model-level markers with its region and permutation, e.g. "right hand", "primary trigger"; 388 on a10), 24-byte vertices, per-shader base bitmap and blend kind. Part flag bit 15 = cinematic only (see below). Version 2 adds a detail table: header `@72` offset u32, `@76` count u32 (= shader count), 32 B aligned after the indices, one 20 B entry per shader in shader order, struct `<I3fBBH` = detail bitmap tag (`0xFFFFFFFF` none), su, sv (applied to the runtime base uv, shader map scale folded in), far_sq (3.4e38 unlimited, 0 ineligible), func (0 `2ab`, 1 `ab`, 2 `a+2b-1`), mask, flags (bit 0 eligible). v1 blobs (custom models, `@72/@76` zero) have no detail. `refresh_materials.py` keeps the table byte-identical and refuses a kind change under an eligible layer ([DETAIL_MAPS.md](DETAIL_MAPS.md) Object detail). |
| `weapons.bin` | 4 `weap`, 2 grenades, 14 `actv`, 7 palette items | `DCWP` version 2: weapon / trigger / grenade / actor variant / pickup tables (`export_weapons.py`, docs/WEAPON_AUDIT.md M1). |
| `map.bin` | `scnr` starting profile, skies, hud messages and hud warning sound tags | `DCMI` version 2, 228 bytes: the per-map facts the runtime once hard-coded for a10 (`export_map_info.py`, docs/MAPS.md). |
| `anims.pak` `DCWC` | 4 biped `antr` | key `0xC0000000 | antr`: the `stand` seat's weapon classes, label -> idle / move-front clip (`convert_anims.py bake_stances`); the actor stance by weapon (docs/IMPOSTORS.md held weapons). Held weapon models get 512 px impostor atlases (`bake_impostors.py`, from `weapons.json`). |
| `anims.pak` | 9 antr graphs (marine/crewman/captain, cortana, pilot, grunt, elite, pistol and rifle first person) + 12 model maps | `DCAP` of `DCN2` graph blobs (key `0x80000000 \| antr tag`: node tree, animations, first-person slot table) and `DCAR` maps (key = model tag, or `0x40000000 \| fp weapon model tag` for the Chief's hands: model node -> graph node by name). Built as the engine does it (OpenCE `model_animations.c`, `first_person_weapons.c`): graph matrices from the graph's own tree, then `skin = graph[map[i]] * inverse bind`. Runtime: `src/anim.c`, `src/fp_weapon.c` (state machine, move/turn/push-back overlays, cross-fades), SH4ZAM XMTRX math. Compressed (cinematic) graphs are skipped. Machines (doors, platforms, gears): every `scnr` machine palette entry with a model and an animation graph gets a graph, a model map (nodes taken from the model when the antr lists none) and a `DCDV` blob under key `0x20000000 \| antr tag`: `'DCDV'`, int16 position animation, int16 power animation (DCN2 animation indices, -1 none; from antr `devices[0].animations`). The DCN2 layout is unchanged. Runtime: `anim_device_find`, `pose_device` in `src/level.c`. |
| `hud_sprites.pak` | the `ui\hud` / scope `bitm` sprite sequences of `bitmaps.json` | `DCHS`: per bitmap the sequences, the sprite rectangles (plain bitmap sequences become whole-bitmap sprites) and, for the meter bitmaps, pip band tables (one threshold alpha per pip, straight-edged quads). `tools/assets/export_hud_sprites.py`, read by `src/hud_game.c`. docs/HUD.md. |
| `tags.pak` | scnr, matg, shaders, objects, actors, dialogue, animations, collision, effects, UI, ... (1191 tags) | `DCTG`; original Xbox struct layout with rebased pointers (see header of `export_tags.py`). Scripts (hsc) are the scenario's syntax-node and string data, untouched. Staging strips the `sbsp` blobs (`build_map.strip_sbsp`): the console reads BSPs from `bsp/*.dcb/.dcc/.dcv`, so the staged a10 `tags.pak` is 7.4 MB instead of 38 MB. |
| `bsp/<name>.dcc` | collision BSP of each sbsp (nodes + planes only, 110-320 KB) | `DCCB` v2: solid-leaf tree, planes 16-byte aligned for FIPR, see `tools/assets/convert_collision.py`. Runtime: `src/collision.c` (exact point sweeps, sphere approximated by 14 sample points; walls, ceilings, slopes, stairs). |
| `audio/{music,dialog,cutscene}.bin` | 1468 `snd!` | AICA ADPCM paks (streamed from CD; sfx and dialogue 11025 Hz, music and cutscene 22050 Hz), see `docs/AUDIO.md`. The manifest stays on the PC. |
| `sfx/sfx_{common,script,<bsp>}.bin` + `sfx_index.bin` | sfx-category `snd!` | The sound effects split by residency group (`tools/assets/sfx_areas.py`: tag dependency walk from globals, scenario and per-BSP placements) with per-area preload lists (`sfx_areas.json`, PC only). |
| `bsp/*.pl` | scenario placements | `DCPL` per BSP: model tag, position, yaw/pitch/roll for scenery, bipeds, vehicles, equipment, weapons, machines, controls, light fixtures (1126 placements, rest pose). Byte 29 of each row is the representation chosen in the map editor (0 default, 1 model, 2 card), bytes 30-31 the draw distance; `placements.json` (PC only) lists every placement with its stable id. |
| `video/intro.{vqv,pcm}` | `bink/intro.bik` | Optional generic movie playback. Campaign story scenes use in-engine timelines instead. |
| `campaign/doorcoll.pak` | collision models of door machines | `DCD2`: model_count, models `{tag, first part, part count}`, parts 88 B `<12f2IiI6f>` = to_node 3x4 row major, offset, size, node s32 (the model node whose pose moves this part), pad, lo[3], hi[3] (bind-space bounds of that node's collision vertices), DCCB blobs 16 B aligned (`convert_door_collision.py`). One BSP per node: region valid (not NONE, under 8), `bsps[0]`, empty bsp3d skipped (OpenCE `collision_model_test_vector`). Runtime: `src/level.c` door boxes, `devices_trace`. |
| `campaign/objcoll.pak` | collision models of scenery (kind 0), controls (6) and light fixtures (7) | `DCOC` v2 (`convert_object_collision.py`, shared code in `collision_parts.py`): header 16 B `'DCOC'`, version, model_count, script_count; models 36 B `<3I6f>` = model tag (models.pak key), first part, part count, model-space AABB, sorted by tag; script rows 16 B = model tag, pos (the `not automatic` placements, left non-solid); parts 56 B `<12f2I>` = to_node 3x4 row major, blob offset, size; then DCCB v3 blobs, each 16 B aligned. Runtime: `src/objcoll.c` ([CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md) Object collision). |
| `campaign/a10.dccp` | inspected scenario scripts, triggers, encounters and devices | `DCAM` version 4. Compact checked event tracks, predicates and persistent identifiers; `convert_campaign.py`. v4 machine rows are 128 B (`<4I8f6I7fI5fI`): the 12 v1-3 fields, then type (0 door, 1 platform, 2 gear), machine flags, device flags, tag flags, power group, position group, `v_pow a_pow v_pos a_pos v_dep a_dep` (per-tick), delay ticks, door open ticks, bound offset[3], bound radius, activation radius, graph tag. One row per machine placement. Initial position and power come from the group's initial value when grouped, else the placement flags. After the globals comes the device group table: 40 B `<32sfI>` rows (name, initial value, flags bit0 can change only once), count in header `reserved[0]`, at most 32. `CAMP_DOOR` events carry aux 0-5 (CAMPAIGN_RUNTIME.md Devices). Version 1-3 packages are rejected by the runtime. |
| `campaign/cinematics.bin` | x10/x20/x30 camera, object and audio operations | Reduced in-engine timelines; `build_cinematics.py`. Static/idle actor approximation. |
| `audio/dialogue_index.bin` | converted audio manifest and looping sound tags | Bounded streamed dialogue/music index; `build_dialogue.py`. |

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

## Acceptance still open
- Rendered full-campaign playthrough and measured Dreamcast timing/memory. See [phase gates](CAMPAIGN_IMPLEMENTATION_PLAN.md).
- BSP is not decimated (texture slivers); the budget is kept by culling (PVS, portal rectangles, back faces) and strips. Models have per-group budgets and far versions.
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
