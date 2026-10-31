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
