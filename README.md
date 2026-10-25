# Halo: Dreamcast Evolved (Halo: DCE)

Dreamcast port of Halo: Combat Evolved (Xbox) for Sega Dreamcast. Title, settings, and a level select
with all ten campaign maps. The Pillar of Autumn (a10) is the full campaign: cutscenes, combat, doors,
checkpoints, ending, Thank You, back to title. a30, a50, b30 and b40 are **compiled-campaign bring-ups** (scripts, AI and
checkpoints run, not complete). The other five are **Alpha maps**: they load and are
walkable, with placed objects, pickups and the HUD, but no AI, scripts, vehicles or cutscenes yet
(see [maps](docs/MAPS.md)). Original music, sounds, logo, models and camera paths come from
your Xbox disc. Story scenes use source cameras/audio with simplified actor poses
([presentation limitations](docs/CAMPAIGN_PRESENTATION.md)).

Status and roadmap: [docs/ROADMAP.md](docs/ROADMAP.md).

Edit `assets_editable/halo-logo.png` (640x256 transparent PNG), then rebuild.
Extraction preserves edits; `halo-logo-original.png` is the untouched backup.
Menu labels and the separate DREAMCAST EVOLVED text remain editable in `src/menu_draw.c` (the pages) and `src/main.c` (the title).

## Build

You supply your own original Xbox Halo CE and Halo 2 discs (XISOs or extracted folders). Both are required. No game files are included in this repo.

**Install once**
- Python 3 with `python -m pip install "Pillow>=12.3" numpy` (the editor also needs `PySide6-Essentials PyOpenGL`)
- MSYS2 (make, git), FFmpeg
- KallistiOS with the sh-elf toolchain built (`utils/dc-chain`, then `make` in the KOS root)
- [mkdcdisc](https://gitlab.com/simulant/mkdcdisc) 0.0.4: bootstrap source is `third_party/mkdcdisc/`; put its Windows executable in `third_party/mkdcdisc/build/` or on your MSYS2 PATH
- Demul, or a real Dreamcast, to run it

**Build and run**
```
python launcher/launcher.py repos     # fetch public build/reference repos only; no BIOS or game files
python launcher/launcher.py setup     # find and save your paths (private, git-ignored)
python launcher/launcher.py doctor    # shows what is missing
python launcher/launcher.py build     # menu assets, then compile
python launcher/launcher.py run       # or double-click dc-halo.bat
```
Set `HALO_XISO` and `HALO2_XISO` to your own original Xbox Halo CE and Halo 2 discs. Both discs are required; you supply both. No game files are included, downloaded, or linked for download. MCC installed assets are not build input. The build runs `tools/assets/h2_cortana.py --prepare-map`: it uses `tools/audio/xiso.py` to extract `maps/01b_spacestation.map` from a Halo 2 XISO, or copies that map from an extracted Halo 2 disc, into ignored `export/h2/maps/`. If `HALO2_XISO` is missing, it stops before build with:

```
HALO2_XISO is required: set it to your own Halo 2 Xbox XISO or extracted disc folder; DCE needs maps/01b_spacestation.map for Cortana.
```

The launcher links to the official [Halo: The Master Chief Collection page](https://www.halowaypoint.com/halo-the-master-chief-collection) for game information only. In an MSYS2 shell, source KOS
`environ.sh` first so `kos-cc` is found.

**Campaign disc (all ten maps)**
```
python tools/assets/build_map.py --all   # converts the nine maps other than a10; needs HALO_XISO
python tools/assets/build_a10.py         # converts a10 (models, textures, levels, audio, campaign), stages every built map
.\tools\build-game.ps1                   # PowerShell: bakes the editor's pinned version, builds the dev image
```
The output is `out/halo-dce-dev.cdi`. Copy it over `out/halo-dce.cdi` by hand once it looks good. Burn the CDI with a
compatible image writer for a real console, or open it in Demul (the launcher's **Use latest build** picks the newer image).
Name every image `halo-dce-build<N>.cdi` (the title-screen build number, for example `halo-dce-build333.cdi`); never `batch##`.

The release is two discs (a10-b40, c10-d40). The development image holds all ten maps and never asks for a disc; on the two real discs every map is
selectable on both, and starting one that is on the other disc shows INSERT DISC 1 / 2 (B goes back to the menu); see
[docs/CONTROLS.md](docs/CONTROLS.md) "Level select".

Details, outputs and host tests: [docs/BUILD.md](docs/BUILD.md). Controls: [docs/CONTROLS.md](docs/CONTROLS.md).

**First start.** With no saved settings the game asks, after PRESS START, which controls you have: CLASSIC, SOUTHPAW, DUAL STICK or KEYBOARD + MOUSE. DUAL STICK warns that it needs two
sticks, so a PantherDC or a USB4Maple adapter, and lets you keep it or choose another. The answer is saved with the settings (CONTROLS changes it later). With KEYBOARD + MOUSE the menus show
the keys (ENTER, ESC, Q, E) instead of the pad's buttons and the title says PRESS ENTER. BUTTON GUIDE lists the bindings of the scheme you picked, remaps included.

## Video settings

Main menu (or pause) > VIDEO. The page has five tabs, switched with the **L and R triggers** (keyboard: Q and E, or
PgUp and PgDn): **DISPLAY**, **WORLD**, **OBJECTS**, **REFLECTIONS** and **EFFECTS**. **QUALITY** is in **DISPLAY** only.
It (Performance, Balanced, Fidelity, Xtreme) sets resolution, anti-aliasing and every performance option on every tab at once. Change any one of those and the label reads **CUSTOM**. Pick a preset again, or **RESTORE DEFAULTS**,
to set them all. Defaults are **Balanced**. Screen shape and HUD margin are never part of a preset
(RESTORE DEFAULTS still resets them: screen shape 4:3, HUD margin medium).

All of these are Dreamcast-only (OpenCE has no quality slider), except anti-aliasing (OpenCE's own option). Pause-menu changes apply on resume; a resolution
or anti-aliasing change applies only after exiting to the menu and loading again. **XTREME** recommends 320x240; its confirmation can keep the current resolution instead. Menus and movies stay 640x480.

**768x480 WIDE (experimental).** On the main menu, RESOLUTION has a third value, **768x480 WIDE**. Stepping onto it does not change anything yet: the display switches to 768x480 and a test screen asks **ACCEPT CHANGES** or **CANCEL**, with the focus on CANCEL. Press **LEFT then A** to accept; A on CANCEL, **B**, or no button for **10 seconds** puts the display back to 640x480 and keeps the old value (nothing is saved). It can make the screen go blank on some TVs and adapters: if it does, do nothing and it comes back by itself in 10 seconds (the buttons are read even on a blank screen). 768x480 loads a map with the Performance texture cap (128 px actors and landscape); a map that still does not fit goes back to 640x480 for that level with a note on the loading screen. **2X anti-aliasing is forced off** and its row is greyed ("Off at 768x480: 2X does not fit the wider picture."), and the screen shape offers 16:10 and 16:9 only (4:3 moves to 16:10). The QUALITY presets keep 768x480; cutscenes, the credits and DREAMCAST MAGIC run at 640x480. Dreamcast only: OpenCE draws any window size (the view width follows the window's aspect, `render_cameras.c:739-762`); the Xbox build has no video-mode change.

**In a running game** (the pause menu, and the main menu you reach from it) **RESOLUTION cannot be changed at all**: the row is greyed, with "Locked in a running game. Quit to the title to change it.", and no button does anything on it. The four QUALITY presets and RESTORE DEFAULTS set everything else and leave the resolution as it is. The one exception is **XTREME** when the game is at 640x480: it asks first, and **SAVE, MAIN MENU** saves the game to the VMU and leaves for the main menu with XTREME on; **CONTINUE** (loading that save) then runs at 320x240. **KEEP CURRENT** applies XTREME at the current resolution and the game goes on. If the save fails (no VMU, VMU full), nothing changes: you stay in your game and the VIDEO page says why. From the main menu with no game running every resolution change works as before. Saved on the first VMU
(`HALOCFG`). Menu copy and extra notes: [docs/CONTROLS.md](docs/CONTROLS.md).

Keep this section in sync with `menu.c video_presets` / `video_apply_options` (see AGENTS.md).

### Presets (what QUALITY sets)

Every row climbs from Performance to Xtreme (HALOCFG v27), except Balanced, which is the user's own
hand-tuned mix (HALOCFG v28, picked for its gameplay frame rate): 40% draw distance (less than Performance), with 16 wu detail maps and full armour
shine bought back from the shorter clip. Since HALOCFG v37 (user 2026-10-22) its objects draw to 16 wu and its reflections reach 12 wu
(24 wu and 24 wu before; its shadows were Fairy in v37-38 and are Foggy Hill (low) again); a save that was exactly the old Balanced loads as the new one, any other mix keeps its values.

| Setting | Performance | Balanced (default) | Fidelity | Xtreme |
|---|---|---|---|---|
| Resolution | 640x480 | 640x480 | 640x480 | 320x240 recommended (pixel-doubled) |
| Draw distance | 50% of the map far clip | 40% | 75% | 90% |
| Object detail | Low | Medium | High | Super high |
| Master Chief model (set by Object detail; Halo's own models, except the top one: Halo's super high cut by hand) | 653 triangles (Halo's low) | 1134 triangles (Halo's medium) | 1605 triangles (Halo's high) | 1767 triangles (Halo's super high cut by hand: its 3D back vents and every other plate kept, 1982 vertices against Xbox's 2023 triangles / 2256 vertices) |
| Live enemy far visibility (every Object detail) | Source lowest mesh past 7.5 wu; survives preset distance cut | past 6 wu | past 11.25 wu | past 13.5 wu |
| Plasma ground light (PARTICLES) | Nearest 2 bolts within 12 wu; 0.9 wu wide patches | same | same | same |
| Master Chief far model (every Object detail) | 313 triangles (Halo's super low) past about 8 wu | same | same | same |
| Armoured marines (set by Object detail **at each load**: a change on the pause menu reaches them at the next load screen, the next area, map or new game; Halo's own models cut by hand, never super high) | 570 triangles (Halo's low cut by hand, from 594) | 834 (Halo's medium cut by hand, from 910) | 1017 (Halo's high cut by hand, from 1147) | 1017 (same as Fidelity) |
| Armoured marine far model (every Object detail) | at most 256 triangles (Halo's super low cut by hand, from 352; the two capped heads keep Halo's own, 88 triangles) | same | same | same |
| Other characters (set by Object detail **at each load**; Halo's own models) | Halo's own low, whole: marines 460 triangles, Elites 573, Grunts 734, Jackals 940 (the Flood's combat forms their medium, the lowest Halo draws them at); crewmen, pilots and Hunters have one model | the model as before (Halo's best cut by the port to about 1200 triangles) | same as Balanced | same as Balanced |
| Characters up close (every Object detail, gameplay and cutscenes) | never their far model or a card while bigger on screen than Halo's own switch to its lowest model: marines and armoured marines 30 px across (about 12 wu), Elites about 8 wu, Grunts 8.8, Jackals 8.2; only a full vertex list drops one sooner | same | same | same |
| Master Chief in cutscenes | 653 triangles (Halo's low), as in gameplay | 1134 triangles (Halo's medium), as in gameplay; smaller on screen it steps down by his size (low below 120 px tall), never up | 1605 triangles (Halo's high) when he is large (above 250 px tall), medium (above 120) or low below that | 1767 triangles (the hand cut super high) when he is large (above 400 px) or the cutscene stars him (most cutscenes); high above 250, medium above 120, low above 50 |
| Vehicles (set by Object detail; Halo's own models, except the Scorpion's low / medium, cut by hand from 575) | Halo's low: Warthog 588, Banshee 181, Ghost 236, Pelican 972 triangles; Scorpion 423 | Halo's medium: Warthog 924, Banshee 356, Pelican 972; Scorpion 423 | Halo's high: Warthog 1772, Banshee 600, Pelican 1983, Scorpion 1298 | Halo's super high: Warthog 2798, Banshee 1326, Pelican 4469, Scorpion 1628 |
| Vehicle far models (every Object detail) | Halo's super low (the low model again for most). Hand cut far models: Scorpion 331 triangles once under 20 px wide (Halo's own switch), Pelican 670 once under 115 px wide (A30 / A50 / B30 flying Pelicans; elsewhere by the usual model detail distance) ([docs/PROP_REDUCTIONS.md](docs/PROP_REDUCTIONS.md)) | same | same | same |
| Vehicles with one model (every Object detail) | Covenant dropship 2956, its gun 280, turret 924, Wraith 1086, Longsword 2514 triangles (Halo has no smaller version) | same | same | same |
| Props: scenery, doors, devices (every Object detail) | Halo's own mesh, whole at every distance (the oxy tank is 335 triangles near and far; the port makes no simpler far copy). Four models are too heavy for the Dreamcast and are reduced by hand, that is their most detail: the A10 / A30 / B30 lifepod 7486 → 2622, the A30 crashed lifepod 6954 → 2089, the B30 hologram display 2720 → 852, the crashed Pelican (B30, C10) 4277 → 2744 triangles ([docs/PROP_REDUCTIONS.md](docs/PROP_REDUCTIONS.md)) | same | same | same |
| First-person arms (set by Object detail) | 990 triangles | 1300 triangles | 1618 triangles (full Xbox) | 1618 triangles (full Xbox) |
| Cortana model (set by Object detail; Halo 2 Cortana) | 1135 triangles (Halo 2 low model), still code | 1738 triangles (Halo 2 high model), moving code rain | 2551 triangles (Halo 2 cutscene model), moving code rain | 2551 triangles (full Halo 2 cutscene model), moving code rain |
| Pillar of Autumn hull light (opening cutscene's space shots; set by Object detail) | one colour per corner (Halo's light map sampled at each corner) | same | per pixel (Halo's own 7 light map pages over the hull: lit panels and sharp shadow edges) | per pixel |
| Particles (live sprites) | 32 | 64 | 128 | 256 (Xtreme) |
| Vehicle particles (the vehicles' own dust, spray, smoke, fire and exhaust, as a share of Halo's count) | 50% | 70% | 80% | 100% |
| Steam, fire and smoke from Halo's own emitters (burning wreckage, steam pipes and vents, sparking panels, the A30 crash site's smouldering debris and pod smoke, waterfall spray) | the 4 nearest within 15 wu, at half Halo's rate | the 8 nearest within 25 wu, 3/4 rate | the 16 nearest within 40 wu, Halo's rate | every one in view, Halo's rate and counts |
| Scorch marks (count / life / fade) | 24 / 8 s / 2 s | 64 / 22 s / 5 s | 128 / 45 s / 10 s | 128 / 45 s / 10 s |
| Flashlight on objects | off (world only) | on | on | on |
| Detail maps | 3 wu | 16 wu | 16 wu | 24 wu |
| Bump maps | off | 3 wu | 12 wu | 24 wu |
| Object distance | 24 wu | 16 wu | 55 wu | far clip |
| Wall + glass shine | Off (glass: tint only) | Glass only (chrome on every glass, no wall shine) | Real map (Halo's reflection maps on walls and glass) | Real map |
| Reflection distance | 6 wu | 12 wu | 16 wu | 24 wu |
| Vehicle shine | Off | Chrome, yours (the vehicle you ride) | Real, near (yours and vehicles in reach) | Real, all |
| Armour shine | Visor | Full armour (16x finer visor + all his armour + enemies) | Full armour (16x finer visor + all his armour + enemies) | Full armour |
| Actor + landscape textures | cap 128 px | baked size | baked size | baked size |
| Any texture, every preset | never wider than 256 px (the 512 px sky, Warthog and first-person hand maps load at 256); on a tight map the biggest landscape and model maps shrink one more step until everything loads. The one exception is below | same | same | same |
| Chief + Cortana base maps in cutscenes (the exception) | stay low: the Chief 128 px, Cortana 128 px | 512 px (VQ, with mips) while the camera is within 1 wu of the character, else the usual 256 px (Chief) / 128 px (Cortana) | same | same |
| Object lighting | Fixed sun (one grey sun; the lamps' glow baked into the walls) | Room light (Halo's lightmap under each model; the lamps' glow baked into the walls and the characters near them) | Room + lamps (alarm lights, fires, panels light the characters near them and the nearest 1500 wall vertices a frame) | Room + all lamps (every wall a lamp reaches, as on Xbox) |
| Object shadows | Fairy | Foggy Hill (low) | Foggy Hill (high) | Foggy Hill (high) |
| Armour detail (the Chief's detail map) | off | on | on | on |
| Anti-aliasing | off | 2X | 2X | 2X |
| Moving beach surf (Silent Cartographer) | 1 wave layer | 2 | 2 | 2 |

Live enemies keep their lowest authored mesh beyond normal mesh reach on every preset, including enemies not yet shooting. Animation stays active. Walls, portals, screen edges, natural map fog and the absolute vertex limit still apply. Plasma ground light is on at **every PARTICLES value** (32, 64, 128, Xtreme): at most two soft patches, tracing floors up to 1.5 wu below nearby bolts.

Weapon battery percentage and heat follow the held weapon. Ammo/grenade digits use Halo's own size at Halo anchors, with solid colour and a one-pixel dark shadow for TV readability; empty counts show zero. Plasma pistol hold keeps its charging hum and green glow. Overheated plasma weapons vent at up to 12 puffs/s on all presets.

Scorches and the steam / fire / smoke emitters share the **PARTICLES** row (same index as the preset; Xtreme keeps Fidelity's
scorches). Custom mixes use that row for sprite count, scorch pool and emitters. An emitter out of view, or past the nearest ones, pauses
until it is picked again. One black plasma-burn stamp for every weapon: tiny on bullets, larger on explosions.

### Not in a preset (display)

| Setting | Choices | Default |
|---|---|---|
| Screen shape (DISPLAY) | 4:3 / 16:10 / 16:9 | 4:3. Your TV's shape: the picture is squeezed into the frame so a TV set to stretch fills with the right proportions. The 3D view and the HUD squeeze to **1.0** (4:3), **0.833** (16:10) or **0.75** (16:9) of their width at 640x480, and **1.0** (16:10) or **0.9** (16:9) at 768x480 WIDE (no 4:3 there); the field of view gets wider, never taller. Menus and the intro movie are centred at 4:3 proportions. A save from before screen shape that had "widescreen on" loads as 16:9. |
| Resolution (DISPLAY) | 320x240 / 640x480 / 768x480 WIDE (experimental) | 640x480. 768x480 WIDE is chosen on the main menu only, behind a test screen (below); it is never changeable in a running game. |
| Frame rate (DISPLAY) | 30 cap / uncapped | 30 cap, in every preset (none sets it; RESTORE DEFAULTS puts it back). Halo ticks its game 30 times a second and throttles the picture to 30 (the screen's 60 Hz, one frame every second refresh). 30 cap does the same. Uncapped draws a frame every refresh, up to 60 (Dreamcast only): the game logic still runs at 30, so it mostly smooths the camera and aim, not the actors. Applies at once, also from the pause menu. DREAMCAST MAGIC (the model viewer) is always 30 and ignores the row. OUTPOST FIREFIGHT has its own FRAME RATE row (default 60: that run is uncapped on the Performance preset, your saved settings untouched; see OUTPOST FIREFIGHT). |
| HUD margin | none / small / medium / large | medium (24x18 px in from the edges; none is OpenCE's edge placement) |

### Cost pips on the card

Most VIDEO rows show three small meters on the card, **CPU**, **GPU** and **VRAM**, four pips each, filled for the value you are on. They are **relative to that row's own values**: no pips is the cheapest value of the row, four is its dearest, and one row's four pips are not the same size as another's. A dash means the row has no honest figure for that resource. They are estimates from the measurements and notes in `docs/PERF_NOTES.md`, not measurements of your console: the card says "Relative cost, estimated from measurements." The rows with pips: RESOLUTION, FRAME RATE, ANTI-ALIASING, DRAW DISTANCE, DETAIL DISTANCE, BUMP MAP, OBJECT DISTANCE, OBJECT DETAIL, OBJECT LIGHTING, OBJECT SHADOWS, WALL + GLASS SHINE, REFLECTION DISTANCE, VEHICLE SHINE, ARMOUR SHINE, PARTICLES (for example 90 % draw distance is 4 CPU and 4 GPU pips, 40 % is 1 and 1; 2X anti-aliasing is 4 GPU and 4 VRAM against none for OFF). QUALITY, SCREEN SHAPE, HUD MARGIN, FLASHLIGHT ON OBJECTS and ARMOUR DETAIL have no figure, so they show none. The table and where each figure comes from is `src/video_costs.c`.

### Every row, by tab (including values a preset does not pick)

| Tab | Rows |
|---|---|
| DISPLAY | Quality, Screen shape, Resolution, Frame rate, HUD margin, Restore defaults |
| WORLD | Draw distance, Detail distance, Bump map, Object distance |
| OBJECTS | Object detail, Object lighting, Object shadows, Armour detail |
| REFLECTIONS | Wall + glass shine, Reflection distance, Vehicle shine, Armour shine |
| EFFECTS | Particles, Vehicle particles, Flashlight on objects, Anti-aliasing |


| Setting | Values | What it does |
|---|---|---|
| Object detail | low, medium, high, super high (Halo's own LOD names) | Low: every actor with a card is a card, everything else lowest LOD (most props have only one Halo model, so they look the same at every setting); characters with Halo LOD steps only once they are past Halo's own switch to their lowest model (marines about 12 wu, Elites, Grunts and Jackals 8 to 9 wu), at every setting and in cutscenes too: closer than that they always show their near model. Medium: far mesh then cards by size/distance. High and super high: near mesh while the vertex budget allows. These card/threshold rules are gameplay-only. The Master Chief uses Halo's own models: in gameplay Performance 653 triangles (Halo's low), Balanced 1134 (medium), Fidelity 1605 (high), Xtreme 1767 (Halo's super high cut by hand in Blender: the 3D back vents and every plate kept, 1982 vertices against Xbox's 2023 triangles / 2256 vertices). In cutscenes at Balanced and up he follows Halo's own choice by his size on screen (super high above 400 px, high above 250, medium above 120, low above 50; whenever the cutscene stars him, as on Xbox, the top tier), but never above the Object detail setting: Balanced stops at medium (1134), Fidelity at high (1605), and only Xtreme reaches the 1767 cut. Performance keeps 653 in cutscenes. Riding any vehicle in gameplay (Warthog, Ghost, Banshee, Scorpion, a turret) and his body after he dies always use Halo's low (653) at every setting, to spend the vertices on the vehicle and the world; in a cutscene (the Pelican and dropship scenes) he follows the cutscene rule above. Once he is smaller than 50 pixels across on screen (about 8 wu away; farther when zoomed) every setting shows Halo's super low model (313 triangles), as on Xbox; a cutscene that makes him its star never does. Vehicles follow the same pattern with Halo's own models (Performance low, Balanced medium, Fidelity high, Xtreme super high; their far model is Halo's super low once they are smaller on screen than their tag's cutoff). The Covenant dropship, its gun, the turret, the Wraith and the Longsword have only one model each, so they look the same at every setting. First-person arms are 990 / 1300 / 1618 triangles. In cutscenes at Balanced and up the Master Chief's armour map and Cortana's body map are drawn from a 512x512 version (the original Xbox size) while the camera is within 1 wu of the character's surface, and let go again beyond 1.5 wu; Performance keeps the usual map. Outside cutscenes nothing changes, byte for byte. Cortana is 1135 / 1738 / 2551 triangles (Halo 2's own low, high and cutscene models, less the teeth, eyeball backs and mouth inside that would shine through her see-through face); far away she always uses the low one, and she is never a card. At Balanced and Fidelity the code rain on her body slides down her (a second see-through layer over her); Performance and her far version keep it still. The Pillar of Autumn's hull in the opening space shots: Fidelity and Xtreme light it per pixel with Halo's own light map; Performance and Balanced use one light colour per triangle corner, so its lit panels and shadow edges come out softer. |
| Particles | 32, 64, 128, 256 + all emitters | Live muzzle/impact/explosion/steam/fire sprites (Xtreme: 256). At every value the nearest 2 plasma bolts within 12 wu also light the floor (see Plasma ground light above). Also sets scorch count and lifetime (table above) and Halo's steam, fire and smoke emitters: 32 the 4 nearest within 15 wu at half rate, 64 the 8 nearest within 25 wu at 3/4 rate, 128 the 16 nearest within 40 wu at Halo's rate, Xtreme every emitter in view at Halo's rate and counts. Splashes and tyre slip (Halo's own material effects: water spray where you or an enemy walk in water, dust, gravel, spray, grass or sparks from a skidding vehicle's tyres; Halo has no foot dust on dry ground): 32 your own feet only, at 1/4 of Halo's sprite count; 64 also the tyres of the vehicle you ride, 1/3 of the count; 128 also enemies' feet and every vehicle within 10 wu, 1/2 of the count; Xtreme every vehicle at Halo's full count. Water entry splashes (a bullet, plasma bolt, needle, rocket or grenade crossing the sea, swamp or coolant surface starts the splash Halo's tag gives that weapon): 32 none, 64 your own shots, 128 also enemies' shots within 10 wu, Xtreme every shot, at the same fractions of Halo's count as the tyres. |
| Vehicle particles | 25, 40, 50, 60, 70, 80, 90, 100 % | How much of Halo's particle count the vehicles' effects make: the dust, dirt and water spray under slipping tyres, the burning particles of a destroyed vehicle, the smoke from a damaged one and its exhaust, steam and damage fire. 100% is Halo's count (the Xtreme preset); Performance 50%, Balanced 70%, Fidelity 80%. Every step keeps at least one particle of each effect, so nothing vanishes at 25%. The fireball of a destroyed vehicle and bullet impacts are not thinned. Moving the slider off its preset's value reads CUSTOM. Visual only: damage, sounds and the vehicles themselves never change. |
| Flashlight on objects | on / off | Off: beam lights the BSP only. |
| Moving beach surf (no menu row, QUALITY only) | 1 or 2 layers | The Silent Cartographer's surf band slides in as in OpenCE: the wave picture drifts across a soft mask, two layers at 14 and 19 second speeds. The Dreamcast draws one picture per pass, so each layer is one more pass over the strip (about 1,100 vertices when the beach is in view). Quality: Performance draws one layer (thinner foam), every other tier two. Not drawn: OpenCE's fine ripple detail over the surf. The clouds on that map drift too: the whole cloud layer slides once around its sky every 3 minutes (OpenCE slides the cloud picture under a fixed cover shape; here the shape drifts with it). |
| Anti-aliasing | off, 2X | (Greyed and off at 768x480 WIDE.) 2X draws every frame at twice the width (1280x480, or 640x240 at 320x240) and the video chip blends each pair of pixels: smoother, steadier near-vertical edges (poles, door frames, walls' sides). Horizontal only: flat, near-horizontal edges keep their steps (the Dreamcast cannot supersample vertically). The HUD is drawn the same way. Quality: Performance off, 2X on the others (OpenCE's own default is off: the Xbox drew without any). A saved Performance preset loads with OFF since HALOCFG v25. 2X chosen by hand stays 2X. Applies after exiting to the menu and loading again. |
| Detail distance | off, 3, 6, 9, 12, 16, 24 wu | How far real OpenCE detail maps draw; they fade over the last 30%. Not water: the moving ripples on the sea, river and coolant surfaces (a30, b30, c10, d20) and the sliding picture on a30's rivers and waterfalls and d20's coolant drain show out to 48 wu (the draw distance when that is shorter) at every setting, fading over the last 30%, even with this off. [DETAIL_MAPS.md](docs/DETAIL_MAPS.md), [MAPS.md](docs/MAPS.md) Water. |
| Bump map | off, 3, 6, 9, 12, 16, 24 wu | Real PVR bump lighting on supported walls: moving camera-side light reveals the normal-map surface. Range fades over the last 30%. Native maps up to 64x64; one extra surface pass. Quality: Performance off, Balanced 3 wu, Fidelity 12 wu, Xtreme 24 wu. [DETAIL_MAPS.md](docs/DETAIL_MAPS.md). |
| Object distance | 12, 16, 24, 36, 55 wu, far clip | How far props (rocks, trees, crates, other scenery), vehicles, and friendly or neutral characters (marines and the like) are drawn, never past the draw distance's far clip. They fade in over the last 15% of the distance instead of popping (at 36 wu: see-through from 30.6 wu, gone at 36 wu). In OUTPOST FIREFIGHT the distance is at least 40 wu and enemies, your allies and every vehicle fade the same way. Quality: Performance 24, Balanced 24, Fidelity 55, Xtreme far clip. Doors, panels and wall lights do not follow this slider: they draw to 15 wu x draw distance (6 wu at 40%, 7.5 at 50%, 9 at 60%, 11.25 at 75%, 13.5 at 90%, 4.5 at 30%) and also fade over the last 15% instead of popping. Not affected: live hostile enemies (they draw their lowest mesh past the 15 wu x draw distance range on every preset, see Live enemy far visibility above), anyone shooting at you, snipers, the world itself, cutscenes, and anything the map editor gave its own draw distance. A vehicle you ride, or one with a gunner or driver shooting at you, always draws to the far clip, and so does the Chief seated in a vehicle; the crew sitting in a vehicle is drawn as far as the vehicle. Enemy ships (Banshee, Ghost, Wraith, Covenant dropship), crewed or empty, ignore both this slider and DRAW DISTANCE: they draw out to the map's full fog distance (a30 160 wu, b40 200 wu, most maps 90 wu; the distance Halo itself stops drawing at), fading out over its last 15%, and past the shortened far clip they wear Halo's own fog for their real distance, not the solid fog that hides the cut-off world, so you see what can shoot you. Once one is under 32 pixels across on screen it becomes a flat picture of itself instead of its mesh. Their crew keeps the vehicle rule above. Allies past 12 wu use their low version and keep animating. An older save takes its preset's distance, or the far clip for a hand-picked mix (what it drew to before). |
| Wall + glass shine | off, glass only, chrome, tinted chrome, real map | Shine on the level's metal walls, floors and pipes, and on every glass (windows, doors, cryo tubes, monitors, lifepods, vehicle windshields). OFF: no shine, glass only tinted. GLASS ONLY (the Balanced preset): the chrome picture on every glass, nothing on the walls (at most 3000 glass vertices a frame). Glass over a screen (the bridge display) glows at its edges and fades to 10% across the middle, flickering gently, each screen on its own beat, so the picture behind shows clearly. CHROME: the shared 64x64 chrome picture slides over metal walls too, as you turn and move (the N64 look, not the real reflected scene), up to the nearest 3000 reflective wall vertices a frame. TINTED CHROME: the chrome tinted by each reflection map's colour in the reflected direction, 6000 wall vertices. REAL MAP: Halo's own reflection maps drawn over walls and glass a second time. When the vertex allowance runs out, the reach pulls in and fades rather than cutting off. Glass shine stops at REFLECTION DISTANCE too, fading over its last 30%. Quality: Performance off, Balanced glass only, Fidelity/Xtreme real map. |
| Reflection distance | 6, 9, 12, 16, 24, 32 wu | How far wall and glass shine (and the near vehicles' real reflections) reach; they fade out over the last 30%, like the detail maps. Looking through a scope multiplies it by the zoom (2x zoom: twice as far). Quality: Performance 6, Balanced 24, Fidelity 16, Xtreme 24 wu.
| Vehicle shine | off, chrome yours, real near, real all | Shine on vehicle bodies (their glass follows WALL + GLASS SHINE). CHROME, YOURS: the chrome picture on the metal of the vehicle you ride (shares a 4000 vertex chrome allowance with enemy armour, ahead of them). REAL, NEAR: Halo's reflection maps on yours and every vehicle within REFLECTION DISTANCE. REAL, ALL: every vehicle (most). Quality: Performance off, Balanced chrome yours, Fidelity real near, Xtreme real all. |
| Armour shine | off, visor, fine visor + foes, full armour | Master Chief. VISOR: the visor on its base mesh. FINE VISOR, FOES: the visor on a 4x finer mesh (smoother reflection). FULL ARMOUR: the visor on a 16x finer mesh plus the armour. Cutscenes always use the finest level unless this is OFF. FINE VISOR and FULL ARMOUR also give enemies (Elites, Grunts, Jackals) chrome armour on their close-up model only (never on far models or cards, never on Performance): the shared chrome picture at their shader's own strength and distance fade (Elites fade out between 10 and 12 wu), limited to the armour parts by the shader's mask, up to 4000 vertices a frame shared with the chrome on the vehicle you ride (the vehicle is drawn first). Quality: Performance visor, Balanced/Fidelity/Xtreme full armour.
| Object lighting | fixed sun, room light, room + lamps, room + all lamps | ROOM LIGHT (OpenCE): characters, vehicles, props and your gun take the colour and direction of the light on the floor under them, so they darken in dim rooms and pick up coloured light. ROOM + LAMPS adds Halo's own moving and switchable lights of the placed objects: the red alarm lights of the Pillar of Autumn (2 wu reach, on while the alarm is powered; the red light on the wall stands still, as on Xbox: the turning beam you see on Xbox is a lens flare the Dreamcast does not draw), the burning fires (1.25 to 1.5 wu, flickering), the command displays (1 wu blue), the shield chargers, door and panel lights (a50 and d20 doors 2.5 to 5 wu) and the like. Each character, vehicle or prop takes the two brightest lights that reach it, and the walls within a light's reach are lit too; at most 16 lights a frame (the nearest), up to 1500 wall vertices a frame (nearest walls first; past that a wall keeps its normal light). ROOM + ALL LAMPS lights every wall in a lamp's reach, with no cap, as Halo does. Lit per vertex, so the light on a wall is softer than Halo's per pixel light. FIXED SUN: one fixed grey sun, the same in every room. FIXED SUN and ROOM LIGHT draw no live lamps, so each lamp's glow is baked once into the walls when the level loads (as if switched on: no alarm on / off, no flicker; the same falloff and colour as the live light), and with ROOM LIGHT each character, vehicle, prop and your hands also take the glow of the two nearest lamps (softer than the live light: no direction). Switching to ROOM + LAMPS takes the baked glow out again (the live lamps draw it). Quality: Performance Fixed sun, Balanced Room light, Fidelity Room + lamps, Xtreme Room + all lamps. An older Fidelity save takes Room + lamps and an older Xtreme save Room + all lamps; a hand-picked value stays. |
| Object shadows | off, Italian, Fairy (Performance), Foggy Hill (low) (Balanced), Foggy Hill (high) (Fidelity, Xtreme), Calibur, World Series | Off: no shadows. **Italian** (16 blobs): the 16 nearest characters and bodies get a soft round shadow with a feathered edge straight underneath them. **Fairy** (like the foot shadows in Ocarina of Time; Performance): every character in view up to 20 wu from the camera (through a scope, 20 wu times its zoom; at most 32 at once) gets two shadows, one under each foot: a cone that starts at the heel and stretches away from the nearest light (the brightest lamp reaching the character with Object lighting room + lamps, else the room's light), 3 foot widths long under a light straight above, up to 9 when the light is low. They never leave the feet, turn as the light moves, fade out as a foot lifts (gone 0.35 wu above the floor), and fade out between 18 and 20 wu. A character past 20 wu casts none; a character without feet (a hovering or legless one) and a body get the round blob; a vehicle its box. Lamps add cones: within 8 wu of the camera (full to 6, gone at 8; a scope multiplies both by its zoom) every further light that reaches the character casts a fainter cone from the same heels in its own direction, up to 4 more a foot, at most 48 extra cones a frame. The farther the light, the fainter and less obvious its shadow: 60% of the main cone's darkness at the character, falling to nothing at the light's reach; the room's own light, when the main cone follows a lamp, adds one at 35%. A light in nearly the same direction (within 15 degrees across the floor) as a cone already there adds nothing. The lights are the live ones with Object lighting room + lamps and up (the main cone follows the nearest), the room's lamps with room light (the main cone follows the room's light), none with fixed sun. **Foggy Hill (low)** (Balanced): Fairy's two foot cones under every character in view up to 20 wu, as Fairy (lamp cones included), instead of a blob (a model without feet, a body and a character past 20 wu keep a soft blob leaning with the light, a vehicle its box), and in cutscenes every character (up to 6 at once, the nearest first; never Cortana or a body) also shades its own body softly from up to 14 of its limbs (head, neck, torso, arms, forearms, legs, hips), the shade falling along the room's light (the same vector the blobs lean along), so it moves with the light. Distance: full strength within 3 wu of the camera, fading to nothing at 5 wu, only the 5 main limbs (head, neck, torso, arms) past 4 wu; a character past 5 wu gets none and does not take one of the 6 places. Each column is 1.8 wu long, full strength over the first 1.4 wu then fading out over the last 0.4, darkening the colour to 35% at its centre with a thin feathered edge (2026-10-22: sharper than before); the head's column starts at the base of the neck, so the face is never in it. A soft character's floor blob in a cutscene is 1.9 x wider, at 85% of its darkness, straight down from the middle of its posed body. The soft limb shade is the SH4DOW-DC library: SH4DOW-DC (c) 2026 Jilted Valkyrie. **Foggy Hill (high)** (Fidelity, Xtreme): Foggy Hill (low), and in gameplay too the 4 nearest characters, enemies included, shade their own bodies the same way, with the same distance rule (full within 3 wu, nothing past 5 wu); vehicles and scenery never; cutscenes keep their 6. SH4DOW-DC (c) 2026 Jilted Valkyrie. **Calibur** (our own look; in no preset; a saved Calibur (low), Calibur (high) or Hedgehog loads as it): in cutscenes the heroes within 3 wu of the camera (the Chief, Keyes, Johnson and the pilot, engineer and crewman actors who have lines in the scene: not the panic or sitting crew, not the pilot of the lifepod scene, never Cortana), and then any other friendly character the shadow budget has room for (marines, the crew extras), cast a dark, hard shadow of their whole body laid FLAT on the floor: their own posed body (for the Chief, Keyes, Johnson, the crew, the pilot, the elite and the jackal a hand built 84 point stand-in fitted to their skeleton, for the rest their own low-detail model) projected along the room's light (leaning up to 45 degrees, as Halo's shadow vector does) onto the floor under them, starting at the feet, in one even darkness (where an arm's shadow overlaps the body's the floor is not darker), and only on the floor: never on a wall, a table, a vehicle or anyone's body, the casting character's own included (a detailed body is merged into chunks the size of its bones until it fits, so the arms, legs and head keep their outline; a floor that rises more than 12 cm or falls more than 15 cm inside the shadow, stairs or the foot of a ramp, ends it there). The shadowed floor keeps about 30% of its light, as in SoulCalibur (World Series keeps 60%). The character's own body does not take the hard shadow (this value has no soft limb shade: that is Foggy Hill's alone). The Chief keeps his shadow at any range in a cutscene; in first-person gameplay he has a plain round blob under him (this value and World Series only); riding a vehicle he has no shadow of his own here, the vehicle keeps its box (Calibur and World Series keep his volume beside the vehicle's). Enemies (Covenant, Flood, sentinels) get no volume unless the map editor flags them hero. Beyond 3 wu (a character that is not a hero, or any character in gameplay), a character takes Fairy's behaviour: a cone under each foot up to 20 wu and nothing past it (plain Fairy: the blob past it is Foggy Hill's alone); a vehicle keeps its dark box. Up to 4 bodies a frame draw a volume, within the frame's 1,536 hardware shadow triangles (250 to 560 for a body: about two of the larger ones), the heroes first, then the vehicles, then the others; a body with no room keeps the cones or the blob. The limb blocks of Hedgehog are gone. **Calibur's vehicles**: a vehicle (Warthog, Ghost, Banshee, Wraith, Scorpion, Pelican, turrets) within 5 wu of its hull, in gameplay as well as cutscenes, casts the same dark shadow of its own low-detail body (merged into chunks to fit, up to 560 hardware shadow triangles) on top of its box, which stays as the contact patch under it; a vehicle farther off, or with no room left in the frame's 1,536 triangles, keeps the dark box alone. Cutscene vehicles (the x10 hangar's Warthogs) get their box too. **World Series** (John Brooks' World Series Baseball 2K2 character shadows; Used with permission by John Brooks; in no preset; a saved World Series (low), (high) or (colour) loads as it): as Calibur (the heroes within 3 wu of the camera, then the other friendly characters, a hard shadow; farther Fairy's cones), but in Brooks' look: each character's hard shadow is built from their own posed low-detail body: the triangles facing the room's light, dropped along the light to the floor, so the shadow on the floor has the body's outline (arms, head, legs). The shade is a softer grey (never darker than 60%, his ambient-only shadow), and the shadow turns blue-grey (his in-shadow colour 0.41 / 0.41 / 0.45). The hero's own body never takes the hard shadow (a first version did, and drew hard triangular holes across a close-up face: the soft limb shade is the self shadow). Every character with a skeleton gets its body outline, not only the simple ones: a detailed low-detail body (Keyes, the Chief, Johnson, Cortana, the pilot) is merged into chunks the size of its bones until it fits the shadow limits (the Chief's own 313 triangles used to be a hair over them, Keyes' 317 well over, and each fell back to limb blocks), so the shadow starts at the feet and keeps the arms, the legs and the head's outline. Up to 4 characters a frame use their body (the nearest within 3 wu), but the frame's 1,536 hardware shadow triangles hold only two of the larger ones whole; a body with no room, or the camera right next to it, takes Fairy's cones or the blob (limb blocks are gone). A vehicle within 5 wu of its hull also casts a soft grey shadow of its own body on top of its box (which stays as the contact patch), as Calibur's does for its look. **World Series in colour** (the same value; Used with permission by John Brooks), as that game does it: everything inside the heroes' shadow, the floor included (never the heroes themselves), keeps its texture and turns a soft blue-grey (about 55% red and green, 60% blue) instead of the grey. Every value but off: vehicles ALWAYS get a dark, feathered box about their own size straight underneath them (never a hard shadow): the 8 nearest vehicles, drawn before any character's shadow and not counted in the 16 character shadows above, so a crowd cannot push one out; anyone riding in a vehicle casts none of their own. Every floor shadow (blobs, boxes, cones) is half as dark as it was before 2026-10-24. Blobs and boxes fade out below 30-45 px on screen (the cones use their 20 wu range instead), in bright light, and as the object rises above the floor (a jumping character), as on Xbox. World Series human heads and hair cast onto the body and floor but receive no volume shadow (crew, pilots, marines/Johnson and Keyes); Chief keeps his existing self-shadow. Calibur and World Series apply on the next level load. Calibur (low) and World Series (low) / (high) were removed 2026-10-25 (the one Calibur and the one World Series are the former Calibur (high) and World Series (colour)). The older 4 blobs and 8 blobs (now Italian), 4 volumes and 8 volumes (Hedgehog low / med: now Calibur) and 16 + soft limbs (now Foggy Hill (low)) are no longer offered; a saved one loads as its replacement (HALOCFG v31). Quality (2026-10-24): Performance Fairy, Balanced Foggy Hill (low), Fidelity and Xtreme Foggy Hill (high); every preset was Foggy Hill before, and a save that was exactly Performance, Fidelity or Xtreme with it takes the new value once. |
| Armour detail | off, on | Halo's fine corroded-metal grain on the Master Chief: his armour (only where Halo marks it as metal, the same parts that take armour reflections) and his first-person hands, as on Xbox, in gameplay and cutscenes. Halo's grain map is dark (26% grey on average, doubled by the shader), so up close it also darkens his metal to about half, as on Xbox; farther away Halo's own smaller copies of the map turn plain grey and he looks as without it (fully by 30 wu for the armour, 13 to 22 wu for the hands). It does not follow DETAIL DISTANCE: it draws as far as Halo's grain does, even with Detail distance off. DEBUG INFO VERBOSE shows it: `chief` on the DRAW row is the vertices it sent this frame (0 = not drawn). Quality: Performance off, Balanced/Fidelity/Xtreme on. An older save takes its preset's value, or on for a hand-picked mix. |

Draw distance: 30% to 100% in 5% steps (presets use 50 / 40 / 75 / 90%, Balanced 40% since HALOCFG v28; an older save that was a preset takes its preset's new value, a hand-picked percent stays). It also scales model/card far ranges. Below 100% the
fog thickens from 60% to 90% of the shorter far clip and is solid from there to the clip (60% on a30: clip 96 wu, OpenCE fog
up to 57.6 wu, solid fog colour from 86.4 wu), so what draws in at the clip is already hidden; 100% keeps OpenCE's fog exactly. Static scenery (trees, rocks, crates) draws to the OBJECT DISTANCE (capped by the scaled far clip),
fading in over its last 15%; its low LOD comes sooner: always at 30-60% draw distance (so Performance and Balanced always use it), then from 4 / 8 / 12 / 16 wu at 65 / 70 / 75 / 80%, 18 / 20 / 22 / 24 wu at
85 / 90 / 95 / 100%.
Cutscenes and per-placement editor distances are not scaled.
Object-detail pixel/distance thresholds: Performance 96 px / 6 px / 9 wu, Balanced 64 / 4 / 12, Fidelity near-always /
3 px / unlimited (`impostor_detail_levels`). Culling: [docs/CULLING.md](docs/CULLING.md).

Which materials may reflect at all is chosen per object and per level in the map editor (Details panel, Reflections): an object's
shiny materials can be switched off to save the second pass. That choice is built into the game files and is not a QUALITY or VIDEO
setting; the presets above only decide how the materials that are left reflect. By default every shiny material reflects.
"Use on all maps" in that panel applies one choice to every map for materials with the same file name (a choice made on one map or object still wins); each map must be rebuilt to use it.
The list groups materials of the same name under one master checkbox, has a search box, and shows the material's texture when you hover its name.

Distance fog is always on (the Dreamcast fog table): each map uses its sky's fog. On the Pillar of
Autumn the interior fades to black from 1 wu to fully black at 120 wu; on a30 the outdoors fades toward blue-grey up to
half density at 160 wu, the interiors toward purple up to 80% at 120 wu. Draw distance under 100% adds the fade to the far
clip described above.
The thick smoke fog inside the Pillar of Autumn (the Covenant decks of a10a, a second fog drawn over the walls and the models) is drawn at **Object detail
High and Super high only (Fidelity and Xtreme)**; Performance and Balanced keep just the distance fog.

## DREAMCAST MAGIC (extras: model viewer)

MAIN MENU > DREAMCAST MAGIC shows one model at a time on its own, outside any game. It is an extra, not part of Halo
(a departure from OpenCE): it changes no setting and writes nothing to the VMU's memory. While a campaign is in progress the
row is not listed (the main menu over a running game shows RESUME, SETTINGS, VIDEO and CONTROLS only: the credits, the real roll, are the title's main menu only). The title music keeps looping the whole time, through every model load, and is still
playing when you go back to the menu.

- Tabs: HEROES (the Chief, Cortana's Halo 2 model, Keyes, Johnson, 343 Guilty Spark, the Halo ring), HUMANS, ENEMY
  (COVENANT / FLOOD / FORERUNNER), VEHICLES, WEAPONS, PROPS. 58 models; an entry from the other disc reads OTHER DISC.
- Its own video settings, whatever the VIDEO tabs say (yours are not changed): every option at its top value, 640x480,
  ANTI-ALIASING 2X, DRAW DISTANCE 100%, DETAIL and BUMP 24 wu, OBJECT DETAIL XTREME, every reflection at its real map,
  REFLECTION DISTANCE 32 wu, ARMOUR DETAIL on, PARTICLES 256, no texture cap, plus the graphics chip's super-sampled
  texture filter. Only WIDESCREEN and HUD MARGIN are yours (they describe your TV). OBJECT LIGHTING and OBJECT SHADOWS
  use the viewer's lights and floor. CALIBUR and WORLD SERIES use each character's custom shadow shell when available.
- Quality: the HEROES, HUMANS and ENEMY tabs come from the viewer's own pak, gallery.pak (build it with `python tools/assets/build_gallery.py`, which
  reads the Xbox disc image and writes assets_build/gallery/disc1 and disc2; the disc build stages disc1's, or the one DISC_GALLERY names, in the
  disc root). Each model is Halo's own super high from the tag whole (the Master Chief 2023 triangles, not the hand cut the game ships), every
  bitmap at its authored size (the Chief's base map 512 px as uncompressed 16 bit with all its mips), with its detail map and reflection;
  Cortana is the Halo 2 model at 512 px. Vehicles, weapons, props and the ring are still drawn from the maps on the disc as the game draws
  them at Xtreme (Halo's high cut, built-size maps, 256 px for almost all) until their turn comes; every model uses the largest picture
  available of each of its bitmaps.
- LIGHTS (LIGHT) has a third value, KEY SWEEP: the same key and fill, with the key light swinging slowly in a wide pattern about where you put it
  (LIGHT > KEY LIGHT sets the middle; the sweep pauses while you hold the light).
- LIGHTS (LIGHT): KEY + FILL (the default) lights the model with two fixed lights, a warm key from the front, left and above and a cool fill
  from the right, plus a little ambient; SUN is the single grey sun the viewer had. The lights stay where they are in the room, so the camera
  orbit does not move them and turning the model (STICKS: MODEL) moves the highlights across it. The walls and the backdrop are not lit by them.
- COLOUR (MODEL, shown when the model has colour variants): the Elites (also Spec Ops), Grunts, Jackals and Crewmen wear the colours the campaign
  gives each rank (an Elite minor is blue, a major red; up to 8 per model). LEFT / RIGHT steps through them; the armour is tinted exactly where
  the game tints it.
- The camera gets as close as you like: zoom stops about 5 cm (0.015 wu) from the surface in the middle of the screen,
  then narrows the lens from 70 to 5 degrees. The near plane follows the nearest surface (down to 0.002 wu), so a
  surface in front of the camera is never cut away. The readout shows the lens, the pivot and surface distances.
- Animation: the model's own animations (the ones the game plays), from the HUD panel (START): a dropdown of every animation the model has
  (the stand idle first when it has one), PLAY / PAUSE, RESET, and one-frame STEP and SPEED 1x, 0.5x, 0.25x (the panel has five tabs, PLAY, VIEW, LIGHT, MODEL and MORE, switched with L / R, or Q / E on a keyboard, so it stays short). The
  clip plays IN PLACE: nothing walks off camera (the game's walk, run and turn clips already stay put; vehicle enter / exit, dives
  and machine clips lose their root travel and net turn, keeping their height). A model with none reads NO ANIMATIONS FOR THIS
  MODEL. Orbit, move the pivot and zoom keep working while paused. STICKS: MODEL makes the sticks turn and slide the model
  instead of the camera.
  Lighting is the fixed sun.
- The HUD is small: the model's name, the playing animation and "START: MENU". Y (or a VMU button) hides all of it for a clean view;
  HELP in the panel lists every control by your bindings.
- Backdrops: PILLAR OF AUTUMN SPACE and the sky of every other map on the disc that has one (disc 1: HALO, TRUTH AND RECONCILIATION,
  SILENT CARTOGRAPHER; disc 2: KEYES, THE MAW), then nine gradients. Picking another map's sky loads that map under the model (a short
  loading screen after the choice rests 0.6 s). FLOOR: MATCHING (the backdrop's colour; the default), WHITE or OFF.
- B goes back to the model list, and B there leaves.
- VMU 1 reads PUSH Y TO TOGGLE HUD and any other VMU shows the Halo screen; the SWITCH WEAPON button (Y) hides or shows the HUD, and so does the VMU's own A or B button when you can reach it (not on a VMU docked in a standard pad). Each VMU shows what it
  showed before when you leave.
- Cost: no extra disc space (it reads the maps' own model and texture files); one model is in memory at a time.

Controls: [CONTROLS.md](docs/CONTROLS.md#dreamcast-magic-controls).

## OUTPOST FIREFIGHT (extras: wave arena)

MAIN MENU > OUTPOST FIREFIGHT is a Halo: DCE extra that is **not in the original Halo** (a departure from OpenCE, which has no
Firefight). It is its own mode: no campaign map, no save is read or written, no saved setting changes. While a campaign is in
progress the row is not listed. This build has the arena, the waves and the high score table.

**OUTPOST** (departure, not in Halo): the main menu row reads OUTPOST and opens a hub of four rows. **MISSIONS** is the page below (FIGHT, ARENA, FRAME RATE, PLAYERS, START, HIGH SCORES, CODEX); its ARENA row now carries **eight missions**, each an arena you hold for ten waves against one of three sides (FLOOD, COVENANT, FORERUNNER): LANDFALL is open at the start, a first clear of an arena opens the next, and TERMINUS opens when the other seven are cleared once; the card shows the briefing and whether that contract is cleared. **ROSTER** lists 21 people: 20 you can recruit (REEF is there from the start; every first clear of a contract brings one more) and one reward after TERMINUS. A recruits an unlocked person (free; the BARRACKS caps the recruits at 6 until it is upgraded); A on a recruited person walks them through your team's seats 1, 2, 3 and out. The seats are the bots that fly with you, so PLAYERS never gives you more bots than the team has seats filled. **YOU** is your Spartan: a 3 character tag (it replaces "Chief" in the chat), an armour colour (0 to 255 around the hue circle), gender, up to three interests and five background picks, and ROMANCE FLAVOUR (on by default); it opens by itself the first time. Every run pays SUPPLY (score / 100, +10 for a wave 10 clear, +25 for a contract's first clear) and the same amount of EARNED, which only goes up: 150 EARNED earns MARK V armour and 900 MARK VI, announced on an ARMOUR UP page after the report. Everything is kept in one memory card file, HALOPOST (2 blocks); without a card the progress lasts until you switch the console off.

**BASE** (the hub's third row) opens at the first clear of KESTREL YARD. Six facilities go from level 0 to 3 for SUPPLY (100, 250, then 500): the ARMOURY (a grenade more, then you pick your second weapon: rifle or plasma rifle, later shotgun or rocket launcher), the BARRACKS (6, 10, 15, 20 recruits kept), the MOTOR POOL (more vehicles at the start, a gun turret at level 3; an ENGINEER in your roster takes 10% off its price), the MED BAY (reviving 15, 30, 40% faster), COMMS (affinity grows 10, 20, 30% faster) and the SHOOTING RANGE (6, 10, 14 target dummies). PRACTICE starts a solo run on the range: no waves, no score, your records stay as they are.

**CODEX** (the hub's fourth row) has two sections, switched with L and R: ROSTER and STORY. ROSTER shows the card of each of the 21 people (rank and role, hometown, who they are to the others, how they drive, what they say, how they fight, their story). UP / DOWN pick a person, LEFT / RIGHT scroll the card (L / R a page), A talks to someone you have unlocked. **TALK** lists what that person can answer now, new topics first; a topic about someone, something you like or a place asks you to choose which. Their answers depend on how well they know you (the trust tiers STRANGER, ACQUAINTED, TRUSTED, CLOSE, BONDED), on what you told them in YOU and on what happened in your last missions. Talking earns trust, +1 the first time you use a topic with a person in a run, for at most three topics a person; a missing lines file on the disc leaves them speechless. While you fly, your seated team speaks in the chat in their own words.

**STORY** (the CODEX's second section, and the hub's last row as a shortcut to it) keeps the outpost's writing for you to read again: the opening (listed once it has played), a report and a diary page for every contract you clear (24), and the ending once TERMINUS is held; an entry you have not earned yet reads ???. A reads one in the reader: it scrolls by itself, UP / DOWN scroll by hand, A pauses, B leaves; reading one to the end the first time earns 25 EARNED, reading it again earns nothing. The opening plays once, right after you finish YOU for the first time. Clearing TERMINUS the first time brings the simulator online and adds CHIEF (SIM) to the ROSTER, announced on a page before the ARMOUR UP page.

- **ARENA**: PURGATORY (the arena below) or **TERMINUS**, a second, tighter arena (departure, not in Halo): the barrier 14 wu out (PURGATORY 18), enemies appear 11 wu out, the weapon ring 4 wu
  from the start, a dark slate floor fading to black, a red-violet barrier glow. Fewer props (the same models), the same waves and scoring; both discs offer both.
  **Real-level arenas** (departure): after the two flat ones, ARENA offers two pieces of the map that hosts your side, with that level's own ground, ramps, structures, scenery and
  lighting, the barrier **22 wu** out round them and Halo's own gravity. On the Silent Cartographer (COVENANT on disc 1): **LANDFALL**, the landing beach under the Forerunner pylons
  and their stairs and decks, and **HIGH GROUND**, the plateau with its structure and slopes down to the shore. On Two Betrayals (disc 2, and FLOOD on disc 1): **ICEFALL**, the snow
  canyon with its cliffs and rock terraces, and **WHITEOUT**, the open snow bowl by a Forerunner door. LANDFALL and ICEFALL play like PURGATORY (its music), HIGH GROUND and
  WHITEOUT like TERMINUS (its music and MAYHEM wave 10, without the half gravity). The Warthog and the Ghost drive on their open ground. So a host offers four arenas, and the mission arenas below.
  **OUTPOST missions** (departure): six more flat arenas, all with normal gravity and PURGATORY's music: **LANDFALL** (barrier 13 wu, enemies 10 wu out; on the Silent Cartographer
  LANDFALL is the real beach instead), **SALT PAN** (18 wu, a bare white flat), **KESTREL YARD** (15 wu, walls and crates), **VARGA RING** (16 wu, pillars, dark rust), **LOW CAIRN** (16 wu, rocks) and
  **DEAD LIGHT** (16 wu, a floor near black at night). With PURGATORY and TERMINUS they are the eight missions, in that order: one fought against FLOOD, COVENANT or FORERUNNER is a contract (24 in all),
  cleared by winning wave 10. LANDFALL is open at the start, clearing a mission on any side opens the next, and TERMINUS opens once the first seven are each cleared once.
  **Half gravity**: the gravity is halved for you, the enemies, bullets with drop, grenades, shell casings, sparks and dust (Halo has one fixed gravity; this is a departure): you jump twice as high and stay
  up twice as long (about 0.6 wu, 1.7 s against 0.3 wu, 0.9 s), grenades throw twice as far, falls are gentler.
  **MAYHEM**: from wave 10 on (TERMINUS only) the wave goes wild: **48 enemies** instead of 36, one every 0.4 s in bursts of three, up to **16 alive** (12 in every other wave); about a fifth of them are
  **giants** (the side's smallest unit at 2.4 to 5 times its size, slow, four times the health, at most 4 at a time), up to 4 are carriers, the rest are a little bigger or smaller than usual. The screen says MAYHEM!
  Scoring is unchanged. High scores remember the arena.
- **FIGHT / START**: the row opens a page. FIGHT (LEFT / RIGHT) picks what the waves are made of: **FLOOD** (both discs),
  **COVENANT** or **FORERUNNER** (the sentinels; both discs, on Two Betrayals, else the Maw); a side the inserted disc cannot host says NOT ON THIS DISC. START begins. The **host map** (its sky, floor, props, enemies, weapons, music): on disc 2 both sides fight on
  Two Betrayals (c40); on disc 1 FLOOD fights on Two Betrayals too (disc 1 carries only the Two Betrayals data OUTPOST FIREFIGHT reads; it is still a disc 2 campaign map) and COVENANT on the
  Silent Cartographer.
- **FRAME RATE**: **60** (the default) or **30** (departure: Halo runs at 30). **60**: for that run only, every video option is the **PERFORMANCE**
  preset's (resolution 640x480, 50 % draw distance, anti-aliasing off, and the rest of the Performance column of Presets in Video settings) and a frame is drawn every
  screen refresh, up to **60 fps**; screen shape and HUD margin stay yours. Changes made in the pause menu's VIDEO pages during that run last for the run
  only. Your saved settings are not changed and nothing is written to HALOCFG for it. 60 is the most it can show, not a promise: a frame that takes longer than
  a refresh shows at 30, and crowded waves (12 alive, 16 in MAYHEM) will run below 60. The game itself still ticks 30 times a second, so 60 smooths the camera,
  aim, weapon and particles, not the enemies. **30**: your own video settings and FRAME RATE setting, as in the campaign. The choice is remembered in HALOFIRE.
  With DEBUG INFO on, a line under the score shows the mode, fps, the frame time in ms (and its busy part), the worst frame, enemies alive against the cap, and triangles.
- **PLAYERS**: **1** to **4**, default **2** (remembered in HALOFIRE). The other players are Chief bots: **2** adds REEF (Blue), **3** adds KILN
  (Red), **4** adds QUILL (White); **1** is you alone. A bot follows you (about 6 wu), shoots what it sees with its own gun and cannot hurt you. When you die with a bot alive you are **DOWN for 30 seconds**
  (the countdown shows, the waves go on) and a bot comes to **revive** you: it crouches inside the glowing ring on the ground around you for 5 seconds, and you get up with half your health and shield and
  2 seconds of invulnerability. The countdown stops while someone is crouched in the ring. If the 30 seconds run out, or every bot is down or dead, the run ends as usual. You can revive a downed bot the same way: crouch inside its ring for 5 seconds.
- **Waves**: **30 seconds** after the start wave 1 comes (the clock is on the screen), then 10 waves. Wave *w* makes **2 + 2w**
  enemies and no more (4 in wave 1, 6, 8 ... 22 in wave 10), one every **3.95 s** in wave 1 down to one every **1.25 s** in wave 10 (two at a time from
  wave 6), never more than **12 alive at once**. A wave **ends when all its enemies are dead**: **12 seconds** of rest follow, with the ring of weapons,
  ammo, grenades and health put out again (RESUPPLY), then the next wave. (A wave not cleared in 150 seconds lets the next one in, so a stuck enemy cannot stop the run.)
  You take less damage early: **40 %** of it in wave 1, 50, 60, 70, 80, 85, 90, 95 %, the full damage from wave 9. In waves 1 and 2 the enemies have to find you; from wave 3 they come straight at you. When a wave has made all its enemies and **3 or fewer** are left, they always know where you are and come for you (they still shoot only when they can see you). Enemies appear on a circle at least **10 wu** from you and at least **4 wu** from where any of the last **8** appeared, so they come from all sides, never in a pile. The enemies are the campaign's own units, mixed per wave: waves 1-2 are grunts (or infection forms and unarmed Flood) with plasma pistols and pistols, jackals and minor elites from wave 3, heavier elites from
  5, stealth elites from 6, hunters (at most 2, never the first of a wave) from 7, the commander at 10; assault rifles and plasma rifles from wave 3, needlers from 5, shotguns, rocket launchers and fuel rods from 6.
  A wave's threat grows with it (14 points in wave 1, 68 in wave 10; a grunt costs 1, a hunter 8), the count stays 2 + 2w. A unit may carry a lighter weapon than its kind usually does (it fires at that weapon's
  rate). What they carry drops
  for you (at most **8** drops lie on the ground; the oldest goes). Flood: infection forms, combat forms with the guns the
  campaign gives them (pistol, plasma pistol, assault rifle, needler, plasma rifle, shotgun, rocket launcher), carriers.
  Covenant: grunts, jackals, elites, hunters (two at a time at most). Forerunner: sentinels (80 health), major sentinels (120) from wave 4, shielded sentinels (60 to 80 health and as much shield) from wave 6. They **fly**:
  each holds its own height, **1.2 to 2.6 wu** over the floor (higher over you when you stand on something), keeps **5 to 8 wu** from what it is shooting and slides **2 wu** left and right between bursts,
  at up to **2.25 wu/s**; their beam reaches **12 wu**. One that lost you flies to where it last saw you. They drop nothing. The ring of pickups is full again at the start of every wave.
- **Score**: each wave scores **wave x kills in the wave + health at its end (0 to 100) x style points x 0.14**, and the run is
  the sum. Style: headshot 3, melee 2, grenade kill 2, airborne 2 (you or the enemy off the ground), a weapon taken from an
  enemy +1, a multikill (a kill within 3 s of the last) +1 each kill after the first, a wave with no damage taken +10 (the
  roadkill, 4, needs a vehicle and does not score here). The callouts (HEADSHOT +3, MULTIKILL +1, ...) show on the screen.
  Example: wave 3, 14 kills, 80 health, 12 style = 3 x 14 + 80 x 12 x 0.14 = 176.
- **CODEX**: the OUTPOST FIREFIGHT page's last row opens a character codex of the three bots that fight beside you (REEF in blue armour, KILN in red, QUILL in white). UP / DOWN pick a bot; the card shows its name, full name and age, then rank and role, hometown, relationship, how it feels about driving, its saying, how it shows in a fight, its backstory and what its callsign means in legend; LEFT / RIGHT scroll the card a line (L / R a page), B goes back. Original characters invented for this port, not from the game.
- **HIGH SCORES**: the OUTPOST FIREFIGHT page's last row lists your **best sixteen runs** by score (a tie ranks below the older run; the seventeenth best is dropped, so the list never grows). The list shows the score, the match's
  players (**1H 1B** = 1 human and 1 bot, as the match started) and the wave reached (a star: all 10 waves cleared); the card shows the side you fought, whether it went on into endless, the **time survived**, the kills and the
  **favourite weapon** (the one you fired most). A run is kept when you die, when you finish after the victory, or when you choose QUIT RUN in the START menu during a wave
  (that wave counts as it stands); a run that never reached wave 1 is not kept. The table is its own VMU file, **HALOFIRE** (492 bytes at most, two blocks, the same size however many runs it holds), written when
  a run changes it; settings and the campaign save are not touched. With no memory card the page says "No VMU: scores not saved" and the table lasts until you switch off.
- **End**: clearing wave 10 is **VICTORY**: A goes on (ENDLESS: wave 11 and up, the same rules), B finishes. Dying shows GAME
  OVER with the wave and the score for 2.5 seconds (when every player is down or dead, or the 30 seconds of being down run out). Both end on the **CARNAGE REPORT** (below). After a death the
  report has two buttons under it: **RETRY** starts a fresh run at once with the same side, arena and PLAYERS, **MAIN MENU** (or B) leaves to the OUTPOST FIREFIGHT page (LEFT / RIGHT choose, A
  selects, after half a second). After VICTORY, A or B leaves to the OUTPOST FIREFIGHT page as before.
- **CARNAGE REPORT**: the end-of-run screen, after GAME OVER or after VICTORY's finish (not after QUIT RUN in the START menu). It is the menus' own look (the same fonts, grey
  plates and colours as HIGH SCORES) drawn with flat quads and text only: **no picture, nothing on the disc**. The title says RUN SUMMARY, the arena, the side and VICTORY or
  GAME OVER, and NEW HIGH SCORE #n when the run made the list. **PLAYERS** (left, top): you and your allies in their armour colours, ranked by kills, with SCORE (yours), KILLS and DOWNS; the best KILLS is lit. **Under it**: WAVE (ENDLESS past 10), TIME, HEADSHOTS, MELEE KILLS, GRENADE KILLS, MULTIKILLS (chains of two or more kills each within 3 seconds), BEST CHAIN (the longest chain), ACCURACY (hits over shots fired, at most 100 %: a shotgun blast can hit more than once), DAMAGE TAKEN (percent of one full health and shield bar; a full bar lost is 100, healing is not subtracted), TOP WEAPON (the most kills) and your FAVOURITE (the most fired). **CHAT LOG** (right): the last 12 lines your allies said, newest at the bottom, in their armour colours; the chat goes on while the report is up (and in the pause menu's CARNAGE tab), and when the box is full the oldest line falls off the top (the pause menu's CHAT LOG tab keeps the last 24). A or B (Enter or Esc on the keyboard) continues, after half a second so a held button is no press.
  The original game's counterpart is the multiplayer-only postgame carnage report (place, name, score, kills, assists, deaths); a run here has one life and no assists.

- **PURGATORY**: an arena with no end inside its barrier. The barrier is a circle of **18 wu** (about 55 m, ten seconds of
  running): a blue wall that only shows within 3 wu of it and glows brighter the closer you are; you cannot pass it. The
  floor is a steel plate taken from the map that hosts the mode (one tiling picture of that map's own level: the Maw's "lt steel", the Silent Cartographer's and Two Betrayals' "metal plate floor"; one repeat
  every 3 wu; a plain colour if the map lacks it); the sky is the sky of the map that hosts the mode (Two Betrayals', the Maw's or the Silent Cartographer's).
- **Props**: every prop is a real model of the host map, none is a flat box, and every one is solid. About **40** stand in the PURGATORY arena (about 29 in TERMINUS), made from a random **seed** (printed on the serial log,
  `FIREFIGHT PURGATORY seed`), so a seed always builds the same arena; none stands within 3 wu of the start or on a pickup, none overlaps another, and a prop can be turned any way. About **17** of them are **cover**: 8 short walls of 2 or 3 low props of one kind, halfway out from the centre, bent round so you can crouch behind one and be hidden from the middle and the sides. Ten kinds on the Maw (the Pillar of Autumn's
  small and large barricades, the barricade with a visor and with a gap, an oxy tank, two computer banks, a gun rack and a field generator) and ten on the Silent Cartographer (a storage crate, two fallen trunks, two stumps,
  three boulders, an uplink and a field generator) and up to ten on Two Betrayals (a storage crate, three Covenant metal blocks, two boulders, a small
  snow pine, two snow bushes and a field generator; a kind that has no collision shape in the map's data is left out); the field generator and the uplink (about 1,000 triangles) are at most 2 in an arena. The nearest props are drawn and solid, up to **3,000 triangles** of them
  (at most 28), nearest first, with margin so a prop does not appear and vanish as you walk; everything within 4 wu of you is always there. You cannot walk, jump or shoot through one, and if one comes up round you (or you or a bot spawn inside one) you are walked out of it in a few ticks, never stuck; a bullet meets the model's own collision shape (it passes through
  the gap of the barricade with a gap), a body meets the model's bounding box.
- **Ammo**: generous on purpose. You start with the pistol and the assault rifle, both full (pistol 12 + 108, rifle 60 + 540) and two frag grenades. A weapon lying on the floor carries a FULL reserve (the weapon's maximum: pistol 120, assault rifle 600, shotgun 60, rocket launcher 8, needler 80;
  the plasma weapons are batteries), an outer ring of **ammo boxes** gives half the maximum each (pistol 60, rifle 300, shotgun 30, rocket 4, needler 40), and the whole ring is put out again at the start of every wave. A weapon an enemy drops is full:
  its whole magazine and half its maximum in reserve (a battery weapon is fresh).
- **Weapons**: a ring of pickups lies 5 wu from the start: the weapons the host map really has, 2 grenade kinds and 2 health
  packs. You start with the pistol and 2 frag grenades. Two Betrayals (host c40, disc 2): all eight (pistol, assault rifle, plasma pistol, plasma rifle,
  needler, shotgun, sniper rifle, rocket launcher), FLOOD on disc 1 too. The Maw (host d40, an older disc 1): pistol, assault rifle, plasma pistol, plasma rifle,
  needler, shotgun, rocket launcher (the Maw's data has no sniper rifle). The Silent Cartographer (host b30, COVENANT on disc 1): pistol, assault rifle, plasma
  pistol, plasma rifle, needler, rocket launcher (the Silent Cartographer's data has no shotgun and no sniper rifle). A weapon
  appears only when the host map's data holds both its model and its first person model.
- **Pickups, what they are**: every pickup lying in the arena (the ring, the drops of the dead, the wave-end loot) has a tall **light shaft** and, within **28 wu**, a small **icon** floating over it: a red cross
  for health, a shield for an overshield, a grenade (green frag, blue plasma), the bullets, shells, rocket, battery or needles of the weapon an ammo box feeds, and for a weapon its own silhouette (pistol,
  assault rifle, plasma pistol, plasma rifle, sniper rifle, shotgun, rocket launcher, needler). Within **8 wu** its name appears under the icon (HEALTH, AR AMMO, ROCKETS, SHELLS, PLASMA CELL, SHOTGUN ...) and
  fades out between 5 and 8 wu. The shaft's colour tells the type: **green** health, **blue** shield, **orange** grenades, **white** weapons, **yellow** ammo (the same line is on the pause menu's ITEMS tab,
  with every icon). The small orange flecks that jump off a wall or the floor where a bullet lands are impact sparks, not pickups; in a run they are smaller (60 %) and redder than before.
- **Music**: through the campaign's sound, at the MUSIC setting. PURGATORY plays "Svet Sinteze" all the way; TERMINUS plays "AnniH8tion (Terminus Arena Song)" for waves 1 to 9 and "No God Amongst Men" from wave 10 (the
  songs the DISCOGRAPHY player lists, carried again on the disc as arena loops). A disc without those loops plays the host map's own looping music instead.
- **Third person** (departure: Halo has no on-foot third person): the camera sits over the right shoulder, 1.6 wu behind, 0.45 wu beside and 0.22 wu above your eye, and follows
  you: turning and looking up or down move it at once (no lag), standing still it stays put, running it trails a little (about 0.3 wu at a run, never more than 0.6 wu) and
  catches up within 0.2 s of a stop; while a zoom level is on (the ZOOM button) it moves in to
  0.95 wu behind and 0.5 wu beside. It goes to the left shoulder by itself when a wall or prop is close on the right, and is pulled in by the arena and its props. Your shots, grenades
  and melee go to what is under the reticle (the red reticle means that target), never bending more than 25 degrees from where you face. You see the Chief, not his hands: he faces
  where you aim, walks forward, back and sideways with the stick (when the map's data has those clips), steps when you turn fast standing still, and plays the grenade throw (the
  grenade leaves 0.27 s after the button, at the throw's release frame, as in Halo) and the melee swing when the data has them (the melee and turning clips are a small FIREFIGHT-only file, about 30 KB per host map,
  read only in OUTPOST FIREFIGHT). The zoom view of the sniper and the scope overlays are off in this view. START does not pause (see PAUSE below).

- **DRAW DISTANCE** and **OBJECT DISTANCE**: in FIREFIGHT the world's DRAW DISTANCE is fixed at **30%** whatever the quality, and everything in the arena (enemies, your allies, the props, the vehicles)
  is drawn out to at least **40 wu** at every quality (an arena is 28 to 36 wu across), more when OBJECT DISTANCE asks for more. Every one of them fades in over the last 6 wu of that
  distance, and out again, instead of popping (your own vehicle excepted). Your saved settings are not changed.
- **PAUSE**: START does **not** stop the game, as in Halo's multiplayer (departure: Halo pauses a solo game). It opens a menu over the running fight: the enemies,
  your allies, the waves, the clock and the music go on, and you stand still and can be hurt or downed while it is open. **L / R** change the tab: **CONTROLS** (what each
  button does in your control scheme), **CHAT LOG** (the last 24 chat lines), **WAVE** (the wave, enemies alive against the cap, seconds to the next wave, score, kills, time,
  side, arena, frame rate and your allies), **ITEMS** (every pickup icon, its light colour and the one line legend), **CARNAGE** (the run so far). **LEFT / RIGHT** and **A**: **RESUME**, **SETTINGS** (the usual settings pages, still over the
  running game; what you change is saved after the run, on the main menu), **QUIT RUN** (the run is kept on the list as it stands, then the OUTPOST FIREFIGHT page). **B** or **START** goes back to the fight.
- **ALLY CHAT**: your allies REEF (blue), KILN (red) and QUILL (white) talk to you in the bottom left: the last 5 lines, each shown for 8 seconds and fading over 1.5 (the pause menu's CHAT LOG
  tab keeps the last 24, the CARNAGE REPORT shows the last 12). They speak about the fight (your kills, headshots and multikills, a new wave, the last wave, big enemies and carriers, a weapon you
  pick up, low health, running dry, being downed or revived, victory and game over) and each keeps its own manner; a downed ally only cries for help. **Type to them** on a
  keyboard: **T** or **Enter** opens a line (up to 40 characters), **Enter** sends, **Esc** cancels; they understand plain words ("get close", "cover me", "hold here", "drive", "thanks") and answer
  in character. Start a line with a name to send it to one of them (a first name, surname, call sign, colour, or a short form such as "tam", "rez" or "sorr"), otherwise all three answer. **On the
  pad**, HOLD the chat button (**B** where B is only your melee button, as on DUAL STICK and CLASSIC: a quick tap of B is still the melee, a hold of a third of a second opens the wheel; on SOUTHPAW B walks, so there it is the first D-pad direction your scheme does not use, or START held for a third of a second, a quick START tap being the menu), pick one of eight
  orders with the stick (FOLLOW ME, COVER ME, ATTACK, HELP ME, HOLD, GO AWAY, THANKS, NICE), LEFT / RIGHT chooses who gets it, release sends it, **B** cancels. The orders are real: your allies
  stay closer or farther, take cover, hold, push or revive you first. The CONTROLS tab of the pause menu and the BUTTON GUIDE show the chat button for your scheme.
  The first three waves of a run also show a line low on the screen that names it ("HOLD B: CHAT WHEEL   (A QUICK TAP: MELEE)", "HOLD START: CHAT WHEEL   (A QUICK TAP: MENU)" or "HOLD D-PAD UP: CHAT WHEEL   (START: MENU)"), and while you hold B or START
  a small CHAT WHEEL bar fills for a third of a second: let go before it is full and B is the melee (START opens the menu) instead. With a keyboard beside the pad the same line adds
  "KEYBOARD ON PORT B: PRESS T TO CHAT" (the port it was found on): T or Enter then opens the typing line.
- **WAVE PLATE**: a dark plate at the top of the screen is always there: "WAVE 3 OF 10" and the enemies left, the score and the kills; before the first wave "GET READY  WAVE 1 IN 5"; between waves
  "WAVE 3 CLEARED  NEXT WAVE IN 8"; MAYHEM and ENDLESS say so. When **three enemies or fewer** are left and none is still to arrive, each gets an orange marker: a pointer over its head with the
  distance in metres when it is on the screen, an arrow on the screen edge when it is not (seen through walls, so the last ones are found fast).
- **NAME TAGS**: every ally's name floats over its head in its armour colour (REEF blue, KILN red, QUILL white, another player's 3 letter TAG), with a drop shadow so it reads on any floor. A tag is at full strength up to 18 world
  units, fades out by 30, and is left out when its owner is behind you or off the screen; a downed ally keeps a dim tag, a dead one has none, and your own tag is never shown (in third person it appears only while you
  type). At most 7 tags are drawn, the nearest. Tags are not hidden behind walls. Halo 2 floats names over allies; Halo: CE does not. **TYPING DOTS**: while an ally is typing, or about to answer (its line is queued),
  three dots walk over its tag (one, two, three lit, a step every quarter second) and stop the very frame its line appears or is dropped; over your own head they show while your chat line is open.
- **HIT DIRECTION**: when something hurts you, a red arrow appears on the screen edge at the direction the shot came from, all the way round (in front, behind, either side), in first and third
  person, and it turns with you as you turn. One arrow per direction (a second hit from about the same way refreshes it), up to four at once, full for one second and gone by one and a half.
  Halo: CE has four fixed arrows (top, left, bottom, right, one second) that the campaign keeps; here they are replaced by these. An **ENEMY MUZZLE FLASH** (a big bright flash, about five times the size of yours,
  orange for bullets and blue for plasma, a tenth of a second) shows at every enemy gun that fires within 45 world units, so you can see who is shooting.

Controls: [CONTROLS.md](docs/CONTROLS.md#outpost-firefight-controls).

## DISCOGRAPHY (extras: music player)

MAIN MENU > DISCOGRAPHY is a Halo: DCE extra that is **not in the original Halo** (a departure from OpenCE, which has no music player). It plays music from the
menu: nothing else is loaded, so it uses no extra video memory and no extra main RAM (the title music's own stream and 256 KB read-ahead are reused). With a campaign
in progress the row is not listed, like the other extras. Leaving the page stops the player and the title music comes back.

- **PLAY ALL** is the first row: every album, back to back, in the order below. Then the albums, one row each; A opens an album's track list, A on a track plays it
  (then NEXT and BACK walk that album only).
- **HALO** (artist Marty O'Donnell): the six whole pieces of Halo's music this port carries, in this order: TITLE THEME, PILLAR OF AUTUMN OPENING, UNDER COVER OF NIGHT,
  THE MAW: LONG ENCOUNTER, ENDING, CREDITS. They are the same files the title screen, DREAMCAST MAGIC and the credits already play (no extra disc space). Halo's
  other music exists in the game as loop layers its scripts mix, not as songs, so it is not listed.
- **DC EVOLVED**: Svet Sinteze (Jilted Valkyrie), No God Amongst Men (X@GrimfelOfficial) and AnniH8tion (Terminus Arena Song) (X@GrimfelOfficial). These come from
  your own files: put the full path of each WAV in `config/config.local` (git-ignored) as `DISCOGRAPHY_SVET_SINTEZE`, `DISCOGRAPHY_NO_GOD` and `DISCOGRAPHY_ANNIH8TION`
  (the empty keys are in `config/paths.example.cfg`), then run `python tools/import-discography.py`. It writes three 32000 Hz stereo files into
  `assets_build/menu`: 25.1 MB, 24.9 MB and 29.8 MB, **79.8 MB on each disc**. A song whose key is not set is simply not on the disc and not in the list.
- **The player** shows the title, the artist, the album, and the time as `M:SS / M:SS`. Five buttons, LEFT / RIGHT to pick, A to press: **BACK** (more than 3 seconds
  into a track it restarts the track, otherwise it goes to the one before), **PLAY / PAUSE**, **NEXT**, **LOOP 1** (repeat this track) and **LOOP ALL** (repeat the album,
  or all albums after PLAY ALL). Both loops are off when the page opens; LOOP 1 and LOOP ALL switch each other off. With no loop, the last track of the list stops and waits at 0:00.
  B goes back one step (the music keeps playing while you browse; B on the first list stops it). The keyboard + mouse scheme uses Enter, Esc and the arrow keys, drawn as key plates.
- Not booted yet: the clock is the stream's position minus what the sound chip has buffered, good to about 0.2 s.

Controls: [CONTROLS.md](docs/CONTROLS.md#discography-controls).

## dce-map-editor

![dce-map-editor: a cutscene open with an actor selected, the Outliner, Details and Budget & Issues panels](docs/images/dce-map-editor.png)

dce-map-editor (PySide6, Unreal Engine 5 viewport controls) edits which actors and placements in maps and cutscenes are
drawn as impostor cards or models, with multi-select, group convert, card baking and saved versions. Map and cutscene
support grows as Halo DCE development progresses.
`python -m pip install PySide6-Essentials PyOpenGL numpy pillow`, build the map assets, then run `dce-map-editor.bat` (or
`python -m tools.mapeditor`). **Save** (Ctrl+S) stores your changes as a version and makes it the one the next game build
uses. **Build game** (Ctrl+B) saves if needed and builds the dev disc image `out/halo-dce-dev.cdi`; it never touches
`out/halo-dce.cdi`. Outside the editor, `tools/build-game.ps1` or `python tools/assets/build_a10.py` bakes the same saved
version (a bare `make disc` needs a Windows Python with numpy and Pillow). See [dce-map-editor](docs/DCE_MAP_EDITOR.md) and
[version settings](docs/CUTSCENE_EDITOR.md).

## Legal
No Halo game files here. You must own Xbox Halo CE and supply your own disc
image via launcher. Halo is Microsoft IP. This project distributes only original code/tools, plus the third-party
code below, which keeps its own licence and notices.

## Credits and third-party code
- **SH4ZAM** (`third_party/sh4zam`, fetched by `setup-repos.bat` / `launcher ... repos`, not committed here): Dreamcast SH-4 maths library by Falco Girgis, MIT licence (its own licence and notices stay with it). The engine does its vector and matrix maths with it.
- **World Series 2K2 renderer files** (`third_party/JBrooksBSI`): by John Brooks, copyright Blue Shift, Inc., used with permission by John Brooks; see its `NOTICE.md`. The OBJECT SHADOWS "World Series" values use his technique.
- **KallistiOS**: the Dreamcast SDK the engine is built on (own licence). **mkdcdisc** (Simulant): writes the disc image.
- **Invader** (SnowyMouse, GPLv3): its tag definitions are fetched separately by the repo bootstrap and read at build time as a reference for the Halo tag layouts; none of its code or files is included here.
- **OpenCE** and the Halo decompilation behind it (bnunu's halo-1, from punpckhdq's halo): the authoritative reference for how the game behaves. **Halo 64** (Jack Tulli): optimisation ideas.
- The same names, and the Halo credits as the Xbox movie shows them, roll in the in-game credits.

## Approach
A DC-native KallistiOS engine (`src/`) plus asset converters (`tools/assets/`) that read YOUR disc.
The OpenCE Xbox decomp is the authoritative reference for game behaviour; the engine follows it and
records each Dreamcast departure (see [AGENTS.md](AGENTS.md)). See docs/DESIGN.md.
