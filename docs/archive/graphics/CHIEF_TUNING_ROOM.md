# Chief tuning room (her-only test image, spec)

Written for: dc-halo-lead (builds the image), the implementing session (graphics or a fresh one), her (tunes by eye against the Xbox shots).
Status: SPEC 2026-10-30 (parity). Not a numbered release; like the gallery / x10perf test images. Tracker: FEATURE_GAPS.md F60.

## What already exists (read in src/level.c, src/gallery_ui.h)

- The viewer's slider table (`gallery_halo[]`, `gallery_halo_sliders[]`, tabs in `gallery_halo_tab_first`) with on-screen values, and `tuners_live()` (level.c ~9029): with DEBUG INFO on after a visit to the viewer, the game itself reads the sliders live (`holo_knob`, `jet_knob`, `lamp_knob`). So live tuning INSIDE a campaign scene already works for the holo panels, jets and lamps: the same pattern serves the Chief.
- Screenshots: the emulator's own capture (Flycast) is enough; no hotkey code is needed.

## What is missing (the whole job)

A CHIEF tab of knobs (`chief_knob(i)`, the jet_knob pattern) read by the Chief's draw in the game and the viewer:

| knob | range | default (today) | what it changes |
|---|---|---|---|
| OBJ LIGHT GAIN | 1.0 .. 2.5 | 1.6 | `OBJ_LIGHT_GAIN` (today a #define, level.c:810) for the Chief only while the tab is live |
| AMBIENT x | 0.5 .. 2.0 | 1.0 | the object light ambient term |
| LIGHT 0 R / G / B x | 0.5 .. 1.5 | 1.0 | the colour of distant light 0 (the x30 orange question) |
| LIGHT 1 x | 0.5 .. 2.0 | 1.0 | distant light 1 |
| ARMOUR TINT R / G / B | 0.7 .. 1.3 | 1.0 | a multiplier on the armour parts' vertex colour (per PART, not per texel region: plates and undersuit share one texture and part) |
| VISOR x | 0.5 .. 1.5 | 1.0 | the visor part |
| REFLECTION MIX | 0 .. 1.5 | 0.5 gameplay, the op value in scenes | Option 1's reflection strength (once Option 1 is in) |
| WEAR | off / on | on | the ARMOUR DETAIL layer |

Readout: the existing slider page shows every value; the lead asks her to photograph with the page open so the numbers are in the shot.

## Room

x20 bridge (a10, the Chief standing, her Xbox frame exists; lighting nearly right there, so the armour knobs can be judged on their own), and a30 bridge as the second scene for the lighting knobs (we are 23 % darker there). a10 is stills only (frozen rule); a test image may still play the scene.

## Cheapest implementation

The CHIEF tab in the existing viewer table plus `chief_knob()` reads in the Chief's light and colour path, used in the game through `tuners_live()`: no new room code, no new input mapping (the viewer's pad mapping), about a dozen knobs. Limit stated: per-REGION gains (plates vs undersuit inside one texture) are not live-tunable without a mask pass; the tab tunes per part and per light. Region gains, if she still wants them after this, are a bake on her chosen values.

## Small image: minimum content and the cheapest build (addendum, her word: SMALL)

- The gallery CANNOT host a BSP: its backdrops are skies / a flat grey floor and it has no light grid, lamps or BSP floor (src/gallery.h ~590, the gallery video profile note: "no BSP: no light grid, no lamps, no floor"). So "a gallery page with the room as a backdrop" is not available without new code.
- What the Chief's colour actually depends on is NOT the room's geometry but the object light sample at his position (ambient + light 0 + light 1 + reflection tint, src/objlight.h, read from the BSP's .dcl grid). So the cheapest faithful route: a gallery-only image whose CHIEF tab has a ROOM LIGHT preset per scene = the exact objlight sample at the Chief's position in x20 bridge (a10b) and a30 bridge (a30_a), exported once from the .dcl grids (a few dozen bytes each), plus the live knobs above. The Chief is lit exactly as in the room; the room itself is not drawn.
- Minimum content (the existing gallery-only recipe, tools/stage_gallery.py, HALO_GALLERY_ONLY): fonts.pak, a gallery.pak reduced to the Chief entries (the Chief's tiers with their bitmaps: the 512 hero map, the cube, the multipurpose mask, the detail / wear map; the first-person hands and pistol entry if wanted), a10's map.bin / tagindex.bin / bitmaps.pak / models.pak (the viewer opens one map's four files for its backdrops), no music beyond silence (music.dat is required by the recipe: keep the smallest track or patch the requirement), no campaign scripts, no other maps.
- Size estimate: fonts + reduced gallery.pak (Chief only, about 2 to 4 MB of the full 28 MB) + a10's four files (about 11.3 MB: bitmaps.pak 7.8, models.pak 3.4) = about 15 MB. With the real room drawn instead (a single-map campaign start into the scene: a10b's BSP files about 4.7 MB + the map's paks + the scene data) about 20 MB and new boot code: not the cheap route.
- Build: tools/stage_gallery.py with a reduced gallery.pak list (a catalog filter) and the CHIEF tab; graphics or a fresh session implements, the lead builds.

## Implementation 2026-10-30 (graphics; CODED, host-tested, nothing booted)

The CHIEF tabs are four viewer tabs (the panel keeps 1 to 5 rows a tab), shown only while the Chief is on show and only in the tuning UI (the gallery-only image, or the game's ONI DATABASE with DEBUG INFO on):

| tab | rows (default) | read in |
|---|---|---|
| CHLIT | ROOM (0 = the viewer's own), OBJ LIGHT GAIN (1.6), AMBIENT X (1), LIGHT 1 X (1) | `build_ctx`: the lit colours (ambient, light 0, light 1) of every Chief draw; `dyn_object_prepare`: the same gain on his point lights |
| CHL0 | LIGHT 0 R, G, B (1) | `build_ctx`, light 0's colour |
| CHARM | TINT R, G, B (1), VISOR X (1) | `chief_part_set` / `draw_part`: the vertex colour of the armour parts (the soso with the FULL reflection record) and of the visor part (the VISOR record), the base pass only; a part, not a region |
| CHFX | REFLECTION X (1), WEAR (ON) | REFLECTION X: `chief_refl_scale` on the lighting reflection tint's alpha (the per pixel pass in a scene, the vertex pass in the viewer; the 0.5 baked into the colour map stays); WEAR: the ARMOUR DETAIL layer's queue gate |

- Release is unchanged: `chief_knob` reads `gallery_halo_sliders[i].def` unless `tuners_live()` (the viewer, or `show_stats > 0` after an ONI DATABASE visit), and every default is today's value (OBJ LIGHT GAIN 1.6 is `OBJ_LIGHT_GAIN`, pinned by tests/test_chief_tuning_room.py).
- ROOM is the viewer's only (the gallery-only image has no BSP and no light grid): 1 x20 bridge, 2 a30 bridge, 3 a10 cryo, 4 x30 lifepod; the object light sample at the scene's Chief position, printed by `tools/assets/chief_room_lights.py` from the shipped grids (a30 bridge has no floor under him, so it is the BSP's default lighting; see FEATURE_GAPS F70). The game ignores ROOM: there the Chief takes the room he is in. The test pins the table against the tool when an `assets_build` exists.
- In the game: set the knobs in the ONI DATABASE viewer, leave it, play the scene with DEBUG INFO on; the sliders reset on every visit to the viewer. A scene's capture with the page open carries the numbers (the CHIEF tabs' readout line).
- Without a light grid the Chief is lit by the fixed mono sun (PV_SHADE): CHARM's tint then takes the mean of R, G, B.
- CHIEF LIGHT rows (serial log, DEBUG INFO on, every 2 s while the Chief is drawn): the grid sample or the BSP's default lighting, gain, OBJECT LIGHTING mode, and every dynamic point light that reached him (view position, colour after the gain, radius, cone). At the default OBJECT LIGHTING (ROOM LIGHT, mode 1) the placed lights are not run as point lights (only folded into the ambient by `lamp_glow_object`), OpenCE always runs `lights_prepare_for_object_dynamic` (object_lights.c:2311-2358): test the cryo, x30 and a30 scenes with OBJECT LIGHTING = LIGHTS (mode 2) as well.
- Small image: the existing `make gallery` image (tools/stage_gallery.py) already holds gallery.pak with the Chief and enables the tuning UI; nothing to stage.

## Correction and the real Chief in the viewer (2026-10-30, FEATURE_GAPS F77)

- ROOM did nothing in the first implementation: the viewer lights its model in gallery_model_pass, not through placement_lighting. It now builds the Chief's light from the ROOM table when one is picked and hands it to env_light_update (the mask pass strength is the room's tint alpha).
- The viewer's Chief is the real campaign Chief once gallery.pak is rebuilt (build_gallery.py PACKAGES 'MASTER CHIEF', row flag ROW_BAKED): the map's blob with its hand cut tiers at the Xtreme setting, the baked colour map, the 512 twin and the mask entry, drawn as a baked scene. A pak without the flag keeps the old Halo-own super high look.

## Her approved values (2026-10-31)

- REFLECTION X 1.350 and WEAR ON (tuning image screenshot 52): the default of the viewer slider and of the Chief in every baked scene / cinematic (level.c chief_refl_scale; gameplay stays 1.0 unless the tuners are live). It multiplies the lighting reflection tint alpha, so the per pixel pass draws (alpha x 1.35 - 0.5) beyond the 0.5 baked into the colour map, and the visor's reflection pass takes the same alpha.
