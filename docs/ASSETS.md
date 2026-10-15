# a10 (Pillar of Autumn) asset pipeline

All assets are converted from the user's own Xbox disc (`HALO_XISO` in `config/config.local`); nothing is committed.

```
python tools/assets/build_a10.py          # everything, stages assets_build/disc/ (menu files + a10/)
make disc                                  # (or tools/build-game.ps1) uses assets_build/disc when present
```

Individual steps (all take `--map a10`): `halotags.py inventory|dump`, `convert_bitmaps.py [--preview]`,
`convert_bsp.py [--obj]`, `convert_models.py [--obj]`, `export_tags.py`, `convert_video.py`, `tools/audio/convert_audio.py`.
Shared reader: `tools/assets/halotags.py` (generic tag walker driven by Invader's definition JSON in
`build/invader-reference/src/tag/hek/definition/`).

| Output (`a10/` on disc) | Source tags | Format |
| --- | --- | --- |
| `tagindex.bin` | all 3357 tags | `DCTI` + `{class[4], name_off, reachable}` + names. **Tag index is the id used by every pak.** |
| `fonts.pak` (disc root, `/cd/fonts.pak`) | 4 `font` (`ui\interstate`, `ui\large_ui`, `ui\small_ui`, `old tags\internal system plain`) | `DCFT`: per font metrics, Latin-1 map, glyph table, 8-bit coverage atlas (`convert_fonts.py`, format in its docstring). Drawn by `src/font.c` for the menu, loading screen and HUD text; the BIOS font is only a fallback. |
| `bitmaps.pak` (+ `.json`) | 485 `bitm` | `DCBM`, 32-byte entries, PVR textures: twiddled, mipmapped, VQ (≥32px), RGB565/ARGB1555/ARGB4444; max 128px (64 detail/sprite/cube, 256 UI/lightmap). Sprite sequences in json. 3D textures and P8 bump/height maps skipped (32 data elements). |
| `bsp/*.dcb` | 9 `sbsp` | `DCBS` v4 render chunks per cluster x material, Halo's own triangles as halo-64 keeps them (`--ratio < 1` decimates, but MeshLab collapses stretch textures), wound for back-face culling, stored as strips (~1.9 vertices per triangle), lightmaps baked into vertex colour (`--lm-gain`), 32-byte PVR-ready vertices, portals, player start. |
| `models.pak` | 76 `mode` | `DCMD` skinned models: nodes, regions/permutations (best + lowest LOD), markers, 24-byte vertices, per-shader base bitmap and blend kind. Part flag bit 15 = cinematic only (see below). |
| `anims.pak` | 9 antr graphs (marine/crewman/captain, cortana, pilot, grunt, elite, pistol and rifle first person) + 12 model maps | `DCAP` of `DCN2` graph blobs (key `0x80000000 \| antr tag`: node tree, animations, first-person slot table) and `DCAR` maps (key = model tag, or `0x40000000 \| fp weapon model tag` for the Chief's hands: model node -> graph node by name). Built as the engine does it (OpenCE `model_animations.c`, `first_person_weapons.c`): graph matrices from the graph's own tree, then `skin = graph[map[i]] * inverse bind`. Runtime: `src/anim.c`, `src/fp_weapon.c` (state machine, move/turn/push-back overlays, cross-fades), SH4ZAM XMTRX math. Compressed (cinematic) graphs are skipped. |
| `hud_sprites.pak` | the `ui\hud` / scope `bitm` sprite sequences of `bitmaps.json` | `DCHS`: per bitmap the sequences, the sprite rectangles (plain bitmap sequences become whole-bitmap sprites) and, for the meter bitmaps, pip band tables (one threshold alpha per pip, straight-edged quads). `tools/assets/export_hud_sprites.py`, read by `src/hud_game.c`. docs/HUD.md. |
| `tags.pak` | scnr, matg, shaders, objects, actors, dialogue, animations, collision, effects, UI, sbsp logic data, ... (1191 tags) | `DCTG`; original Xbox struct layout with rebased pointers (see header of `export_tags.py`). Scripts (hsc) are the scenario's syntax-node and string data, untouched. |
| `bsp/<name>.dcc` | collision BSP of each sbsp (nodes + planes only, 110-320 KB) | `DCCB` v2: solid-leaf tree, planes 16-byte aligned for FIPR, see `tools/assets/convert_collision.py`. Runtime: `src/collision.c` (exact point sweeps, sphere approximated by 14 sample points; walls, ceilings, slopes, stairs). |
| `audio/{music,dialog,cutscene}.bin` + manifest | 1468 `snd!` | AICA ADPCM paks (streamed from CD; sfx 11025 Hz, rest 22050 Hz), see `docs/AUDIO.md`. |
| `sfx/sfx_{common,script,<bsp>}.bin` + `sfx_index.bin` + `sfx_areas.json` | sfx-category `snd!` | The sound effects split by residency group (`tools/assets/sfx_areas.py`: tag dependency walk from globals, scenario and per-BSP placements) with per-area preload lists. |
| `bsp/*.pl` | scenario placements | `DCPL` per BSP: model tag, position, yaw/pitch/roll for scenery, bipeds, vehicles, equipment, weapons, machines, controls, light fixtures (1126 placements, rest pose). Byte 29 of each row is the representation chosen in the map editor (0 default, 1 model, 2 card); `placements.json` lists every placement with its stable id. |
| `video/intro.{vqv,pcm}` | `bink/intro.bik` | Optional generic movie playback. Campaign story scenes use in-engine timelines instead. |
| `campaign/a10.dccp` | inspected scenario scripts, triggers, encounters and devices | Compact checked event tracks, predicates and persistent identifiers; `convert_campaign.py`. |
| `campaign/cinematics.bin` | x10/x20/x30 camera, object and audio operations | Reduced in-engine timelines; `build_cinematics.py`. Static/idle actor approximation. |
| `audio/dialogue_index.bin` | converted audio manifest and looping sound tags | Bounded streamed dialogue/music index; `build_dialogue.py`. |

Runtime access: `src/assets.c` (`asset_pak_open/find/load`, `asset_tagindex_open`). `src/level.c` now integrates campaign gameplay and the optional debug viewer: CPU transform, cluster/portal visibility, PVR textures and baked vertex lighting. It re-initialises PVR with a 2 MB vertex buffer and has no punch-through list, so alpha-tested surfaces are drawn blended.
`python tools/assets/preview_bsp.py a10a` renders a quick software preview on the PC.
`src/video.c` plays the intro. `src/sfx.c` loads only sounds selected for the current gameplay area or cinematic before rendering starts. Playback uses resident AICA handles and never seeks the CD. Stereo and >65534-sample effects remain unplayable.
Current controls: [CONTROLS.md](CONTROLS.md). Gameplay has collision, crouch, skinned idle/first-person animations, bounded AI and weapon state. Full script fidelity and cinematic actor choreography remain approximations. Build/test evidence: [CAMPAIGN_VALIDATION.md](CAMPAIGN_VALIDATION.md).

## Budgets (current numbers in `a10/index.json`)
- Disc: ~183 MB total. Textures 7.3 MB for the whole level (not all resident). Models 2.7 MB. BSP render data 20.7 MB (max 3.3 MB per section). Tag blobs 36.6 MB (30 MB are `sbsp` collision/pathfinding/nodes, streamed per section).
- Sound RAM: all effects are 7 MB against ~1.8 MB usable AICA RAM. The converter's broad dependency list selected 600 possible clips for `a10_space`; the runtime now preloads only effects it can actually trigger (weapon fire/reload/dryfire, script fallbacks, and cinematic SFX for the current BSP). Unselected effects stay silent instead of causing a CD seek during play.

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
- Viewer is untested on hardware and only partly on Demul (first boot looped the title music and crashed because the PT list was not enabled and the music stream was not polled; both fixed, not re-tested).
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
