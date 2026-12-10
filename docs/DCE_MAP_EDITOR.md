# dce-map-editor

One editor for what you can decide per object on the Dreamcast build: **is it drawn as a model or as an impostor card**
(and, for cutscene actors, which model/variant). It replaces the old Tk "cutscene editor" (and was briefly called "map editor"). It shows what the Dreamcast
build contains (the same `models.pak`, `impostors.pak`, `.dcb` BSPs, `cinematics.bin`), not a second interpretation of
the Xbox data, and it never boots an emulator. Where the viewport is not the console (an optional lift of the dark level light,
full-resolution textures, a card's still view of an animated actor) the View menu says so, see
[What the viewport shows](#what-the-viewport-shows).

## Install and run

```text
python -m pip install PySide6-Essentials PyOpenGL numpy pillow
dce-map-editor.bat                   (Windows)
python -m tools.mapeditor            (from the project root)
python tools/mapeditor/main.py
python -m tools.mapeditor --check    (install and assets report, opens no window)
```

Options: `--scene a10b|x10|...`, `--tick N`, `--select TEXT`, `--screenshot out.png`, `--fallback-viewport` (2D plan view
without OpenGL), `--project-dir DIR`, `--reset-settings`. `tools/cutscene_editor.py` is a shim that starts this editor.

It needs the converted assets under `assets_build/a10`. If they are missing the window shows what is missing and the exact
commands (copy buttons), for example:

```text
python tools/assets/build_map.py --map a10 --only models,bitmaps,bsp,tags,campaign
python tools/assets/bake_impostors.py --map a10 --preview          # optional: card previews and card status
python tools/assets/export_3d.py                                   # optional: full-size textures (View > Full-resolution textures)
```

Baking cards additionally needs your retail map (`HALO_XISO` in `config/config.local`) and numpy/Pillow in the Python that
runs the editor; the editor checks that **before** it launches anything and tells you what is missing.

## Getting started (5 steps)

The first time the editor opens it shows these steps above the 3D view (*Got it* hides them, *Help > Getting started* shows
them again):

1. **Click a thing** in the 3D view, or in the list on the right (the Outliner).
2. **Change it on the right** (the Inspector): *Show as*, *Detail*, *In the game*. Hover any field for help.
3. **Delete removes it from the game** (Ctrl+Z brings it back). **Right click** (without moving the mouse) opens a menu.
4. **Press Save** (Ctrl+S). The big chip turns green: *Saved - next game build uses it*. Orange means *Unsaved changes - not
   in the game yet*.
5. **Press Build game** (Ctrl+B, or *Build > Build game*): it saves, then opens the game launcher on its BUILD page (the launcher is the one build path, #316 / #317); press BUILD there. The launcher bakes every map at once, so it is a long build, and it writes a new numbered file
   `out/halo-dce-v<M.m.p>-b<N>.cdi` (the name the window shows), then try it in the emulator. Earlier numbered images are never overwritten.

## Workflow

1. **Pick a scene** in the toolbar: `Level: a10a ... Level: x10hangar` (the level placements that BSP holds, exactly the
   `.pl` rows the game loads there) or `Cutscene: x10 / x20 / x30` (the actors of the scripted scenes, scrubbed on the
   timeline).
2. **Select**: click in the viewport, click or Ctrl/Shift-click in the Outliner, click a group to take all of it, or right-click
   > *Select all of this model*. Viewport and Outliner stay in sync both ways. The status bar and the hover tooltip say what a
   thing is in one line, for example `Crate #12 - Props - a10b - 3D model, low detail`.
   The Outliner lists things by plain category (**People, Enemies & allies** (spawns by faction), **Vehicles, Doors & switches**
   (a door's model and its door marker together, under its name), **Props, Weapons & pickups, Lights, Triggers, Script events,
   Start points**) with plain names (the level's own name in brackets) and notes: *Removed*, *Script uses it*, *Not in campaign*.
   The category chips above the list show only those categories; the filter button adds *Removed from game (only those)* and
   more. The Outliner has no type-ahead search; use the search box. An actor that does not exist at the playhead is
   dimmed in the list. **Double-click** it (or click an Issue, or start with `--select TEXT` and no `--tick`) and the playhead
   jumps to where most of the selection exists; **F** only frames and, when nothing selected is alive, says
   *Not alive at tick N; next at tick M* in the status bar without moving the playhead.
3. **Change it** in the Inspector (Details): **Show as** *3D model / Flat picture (card) / Automatic*, **Detail** *Automatic /
   Always high / Always low*, **In the game** (untick = removed), **Visible up to** (metres; 1 world unit = 3.048 m), **Move** (X / Y / Z in world units and a turn in degrees), **Look
   variant**. Or use the Edit menu or the right-click menu. Every change is one undo step. If a model has no card yet the editor
   asks: **Bake now / Keep as Model / Cancel**.
   Number boxes and dropdowns take the mouse wheel only after a click into them (or Tab): over an unfocused box the wheel
   scrolls the panel. To change a number with the mouse, drag sideways on its label (MOVE: *X*, *Y*, *Z (up)*, *Turn*) or
   Alt + drag in the box: one step (0.1 wu, 1 degree, 5 m...) per 10 px, Shift = 10x finer (one step per 100 px), Ctrl = 10
   steps at a time. A drag is one undo step; a plain drag in the box still selects its text.
4. **Bake** (only when asked, or press *Bake card* in Details): a live log, a progress bar, cancel. When it succeeds the
   catalog reloads and the conversion is applied. Models that can never be cards (skies, first-person rigs, Cortana, effects,
   markers) say so and their bake button is disabled with the reason.
5. **Check** the Budget and Issues dock: per scene/BSP card VRAM against the caps (green, yellow within the 768 KB reserve,
   red over) and the validator's findings; click one to select the offenders.
   **View cost (#319):** a small readout in the viewport corner (View > View cost, on by default) says how many triangles and vertices the view puts on screen (world and models), the chunks in view, models and cards drawn, lights (blank until the editor has the light data) and an estimate in milliseconds, red when over the 6,000-triangle budget. The **Cameras** tab of the Budget and Issues dock lists every camera keyframe of the cutscene with the same numbers at the pose the shot arrives at, so the dear shots (the sweeps) stand out; click one to look through it. EVERYTHING there is an ESTIMATE counted from the data, not measured: frustum only (the game also walks the portals, so indoors the editor reads high), no strip clipping, extra passes, effects or shadows; the milliseconds are vertices times the per-vertex costs of PERF_NOTES (a range). Calibration against the game needs a PARITYTEST serial row (CINE VIEW tick N Tris T Verts V).
   **Camera keys (#319 B):** in the **Cameras** tab click a key, change its eye (x y z wu), yaw / pitch / roll and field of view (degrees), move length (ticks, 0 = a cut) and tick, then **Apply values**; **Set from this view** takes the editor camera as the key; **Insert here** adds a key at the timeline's tick; **Delete** leaves a key out (press again to restore); **Reset** / **Reset scene** go back to the original. Changed keys are bold with what changed; the original stays shown. Edits are profile rows (`cameras`, `camera_inserts`), pinned with the version, one undo step each; the bake (`build_cinematics`) applies them to the compiled events, so the game plays the edited keys with no runtime change (a new key costs 48 bytes in cinematics.bin, an edit 0). The first version edits absolute cameras only (a camera that follows a focus object shows as not editable). **Scholar's rule:** keep the subject in frame, the look point, the cut points and the side of the line; change distance, height and move speed. A change that moves the look direction more than 5 degrees, lets a framed actor leave the picture, or changes a cut (retime, delete, new, cut turned into a move) is NOT the same shot: it waits for Lead (WAITING FOR LEAD) and is not baked until Lead ticks *Lead has approved this change*; the editor still previews it. Camera-critical scenes (d20 x20: Keyes; c40 x10: the Chief turns; Scholar extends the list) always wait. The bake recomputes the rule itself and refuses a change that waits for Lead (the build prints CAMERA EDIT REFUSED and bakes the source key); it does not trust the flag alone.
6. **Save** (Ctrl+S): one click, no questions. It saves your work as a new version with an automatic name (`Saved 2026-10-19
   14:03`) and makes it the version the next game build uses. *File > Save as named version...* does the same with a name you
   pick; *File > Versions...* loads an older version or picks which one the build uses. Spawn changes count like every other
   change. Closing the window with unsaved changes asks *Save / Close without saving / Cancel*. *File > Reset to source
   defaults...* (asks first, undoable) forgets every change. A bake that has to rebuild `cinematics.bin` (a model swap) does it
   from your **unsaved work**, and the bake dialog and the status line warn: a normal build bakes it again from the saved
   version, but `-SkipProfileBake` / `PROFILE_BAKED=1` would ship the unsaved file, so Save before using them.
7. **Build game** (Ctrl+B, *Build > Build game*): saves first if needed, then opens the game launcher on its BUILD page (`dc-halo.exe --page build`; else `dc-halo.bat`, else `python launcher/launcher.py --page build`) and builds nothing itself.
   The status line names the saved profile the launcher bakes (the pinned version) and the image it writes, `<DC_OUT>/halo-dce-v<M.m.p>-b<N>.cdi`. The launcher bakes every map at once (a long build). No launcher in the folder: the editor says to double-click `dc-halo.bat` once.
   One build at a time: the launcher's build and this editor's **Bake cards** share one lock file (`build/build.lock`, `tools/build_lock.py`), so a card bake is refused while the launcher builds and the launcher refuses while cards bake (a lock left by a crashed process is taken over). A launcher this window already opened is not started twice. The editor never copies or promotes an image. `make disc` and `python tools/assets/build_map.py --map a10` still work as before; the build
   writes placement overrides into `.pl` byte 29 and cutscene overrides into `cinematics.bin`.

## Position readout and object IDs (#121)

The 3D view always shows, bottom left, the **camera** x y z with its facing and pitch. A left click adds the **object** (its origin, the
number the .pl, the serial log and `src/level.c` use) and the **surface** point under the cursor (level geometry too). The numbers are the
game's own: Z up, +X forward at yaw 0, world units, two decimals, no flip (bsp5_door, machine:223, reads x -54.79 y -19.51 z 2.04).
**Ctrl+C** copies the lines. One selected level object also gets Details rows: **ID** (`scenery:181`), **Name index** (`150  bsp5_bank`),
**Placement flags** (bit 0 = not automatic), **OpenCE** (placed at level load, or *Not placed by OpenCE: not automatic, no script creates
it*: objects.c object_new_from_scenario skips it) and **Scripts** (the compiled mission events that name it; scripts.json keeps object
names as raw ids, so only the campaign package's create / destroy / door events are listed). A not-automatic row's label says NOT
AUTOMATIC. The Outliner search matches the id (`scenery:181`). *Remove from game* warns only when a script really references the object.
Editor only: no game RAM, VRAM or audio cost.

## This light affects (#299)

Details > *In the game* has **This light affects** for a placed light (a lamp, a display, a fixture: a scenery, machine, control or light-fixture placement that owns a dynamic light;
once the map is baked, `assets_build/<map>/lights.json` says which ones do). Five boxes, all ticked by default: **Characters, Vehicles, Scenery and machines, Weapons and pickups,
The level**. Untick a kind and the light leaves it alone: it still lights everything else. A mixed selection shows a half tick; one click changes only its own class and applies to
every selected light. All five unticked is refused (a light that shines on nothing is a removed placement: use *In the game* off). One undo step. Profile field `light_mask` (placement
row: the classes the light leaves out, none = the default, no row), baked into bits 8..15 of the light's flags in `bsp/<name>.dyl`; **needs a lights rebake**
(`build_map.py --only placements,dynamic-lights`). The game filters once per object (`src/level.c dyn_class_of`, `dynlight_pick_for`) and once per chunk for the level, never per vertex.
A Dreamcast-side departure chosen (FEATURE_GAPS F-EDITOR-LIGHT-MASK-299, F-LIGHT-OBJECT-MASK-299): OpenCE picks the lights of an object by distance and brightness only
(`objects/object_lights.c`). Editor only: no game RAM, VRAM or audio cost.

## Draw: off (still in game)

Details > *In the game* has **Draw: off (still in game)** for level objects (any selection, many at once; *mixed* when they disagree; one undo step). The object stays
in the game: it is loaded, solid, a door or lift keeps working, scripts create and destroy it as ever. Only the drawing is skipped, so the game spends no time on its
triangles (a cryotube is 2,031 triangles in 9 parts). The Outliner says *Not drawn*, the label ends `NOT DRAWN`. A cutscene still draws it (a cinematic keeps its own
budget). It saves draw time only: the model and its textures stay in memory when another object uses them (the Chief's tubes use the same model), so RAM, VRAM and audio
are the same. Different from *In the game* off, which removes the object. Profile field `draw_off` (placement row), baked as `.pl` byte 29 bit 6 (`0x40`, `src/level.c
PL_NO_DRAW`, `placement_t.nodraw`, one skip in `draw_models`). OpenCE draws every object (`render_objects.c render_object_list`): a Dreamcast departure
(FEATURE_GAPS F-DRAW-OFF). The shipped Recommended Settings are her saved file: a10 carries her own ticks (the a10a cryotube machines machine:0, :2, :3, :7), not the Chief's tubes.

## Remove from game (Delete)

**Delete** (viewport or Outliner), *Edit > Remove from game*, the right-click menu, or unticking **In the game** removes the
selection from the Dreamcast build (profile `disabled`; a placement leaves every `.pl`, an AI spawn gets the disabled flag).
*Edit > Put back*, ticking the box, or Ctrl+Z bring it back. Removed things stay in the editor as see-through **ghosts**
labelled `[REMOVED]` (so you can find and put them back) and are left out of the cutscene props. What cannot be removed says so:

| Selected | What happens |
|---|---|
| Doors, lifts and switches (machines, controls) | *Can't remove: doors, lifts and tubes are game devices the scripts rely on. Use 'Draw: off' to hide one.* (switches: *the mission script uses this switch*) |
| Triggers, script events, start points | *Can't remove: triggers, script events and start points belong to the mission script.* |
| Cutscene actors | *Cutscene people can't be removed - make them a flat picture or change their model.* |
| A named object a mission script creates or destroys (the package's object events), a "not automatic" row, or an object a cutscene uses | asks *A mission script uses this - remove anyway?* |
| A level `.pl` biped or vehicle row | removed, with the note *no effect in the campaign* (the campaign never loads those rows) |
| An AI spawn | removed; scripts see that squad member as never placed |

*Show as: Automatic* (forget the show-as choice) moved to **Ctrl+Shift+D** only; Delete no longer resets it.

## Hide in cutscene (H)

**H**, *Edit > Hide in cutscene*, the right-click menu, or ticking **Hide in cutscene** in the Inspector stops cutscenes from
drawing the selection. Nothing is removed: H again (*Show in cutscene*), unticking, or Ctrl+Z bring it back. It works on
cutscene actors and on level objects, and a cutscene's level props (the static `.pl` rows drawn around the actors) can be
**clicked** in the cutscene view for this (a marquee still never sweeps them up, and they stay out of the Outliner).

| Selected | What the Dreamcast does |
|---|---|
| A cutscene actor | Profile actor row `cutscene_hidden: true` -> `cinematics.bin` OP_HIDE (op 25) right after its CREATE. The actor still lives, moves, speaks and carries what is attached to it (a hidden Pelican still carries its riders); `src/level.c draw_models` skips it. |
| A level object | Profile placement row `cutscene_hidden: true` -> `.pl` byte 29 bit 4. Cutscenes do not draw it; **gameplay draws it as before**. |
| A model nothing drawn uses in that cutscene BSP | `src/level.c preload_scene_models` marks it `cinema_invisible` and loads **no texture and no card** for it: that is the VRAM saving. One visible actor or prop of the model keeps its textures. |
| Gameplay markers, removed rows, `.pl` biped / vehicle rows | refused with the reason (not in cutscenes / nothing to hide / never loaded by the campaign). |

In the viewport a hidden thing is a see-through ghost in the cutscene; **G** (game view) leaves it out, as the console does.
Rebuild after hiding: actors need the cinematics step, level objects the placements step (*Build game* does both).

## Hero shadow (auto / always / never)

On WORLD SERIES and CALIBUR the full shadow volume goes to a short list of people (the Chief, Keyes, Johnson and the pilot, engineer or
crew who speak; `src/shadow.c shadow_character_class`); the rest get the plain cone. The **Hero shadow** box in the Inspector picks
per cutscene actor: **Automatic** (that list), **Always a hero** (this person joins it, an enemy or an extra too) or **Never a hero**.
Cortana never has a volume, whatever the box says. Every volume costs modifier triangles and the frame has a fixed budget, so a crowd of
heroes drops the farthest ones: keep *Always* for the one or two people a shot is about. It works on cutscene actors only (gameplay
characters and level objects have no profile row for it) and is one undo step.

| Selected | What the Dreamcast does |
|---|---|
| A cutscene actor | Profile actor row `hero: "on" / "off"` (absent = Automatic) -> `cinematics.bin` OP_HERO (op 36, aux 1 on / 2 off) right after its CREATE -> `actor->shadow_hero` -> `placement_t.shadow_hero` -> `shadow_actor_t.override`. CREATE resets it. |
| Anything else | refused with the reason. |

Rebuild after changing it: the cinematics step (*Build game*).

## Move (offset X / Y / Z and turn)

**Move actor here (#320):** select ONE actor or movable placement, right click the level where it should stand > *Move actor here (to the surface under the cursor)*. It goes to the level's collision surface under the cursor, keeps its height above the floor and its facing, and the shift is stored as the offset below (at most 500 wu per axis; past it the move is refused with the reason), so *changed from the original* and **Reset** are the ones below, one undo step. The status line says how far it moved and the view triangles before -> after (ESTIMATE, the corner readout's counting). *Budget and Issues* warns about the spot (ESTIMATES from the collision tree alone, which holds no walk surfaces, scripts or firing positions): not walkable (floor steeper than 45 degrees), at a ledge, no floor, body inside solid collision, low ceiling (under 1.6 wu of headroom). A warning stays while the offset is the one the move made. An **AI spawn** (an enemy) moves the same way (#320 D2): its *starting position* is baked shifted (rebake the map; nothing changes in the game's code or the disc size), its patrol route and facing stay (it starts elsewhere and walks the original route). Warnings for a spawn (ESTIMATES): no floor under the start, no nav cell at the start (the level has no cluster there, so the AI has no path to its first go-to), *rebake needed* (the editor shows the move, the built package does not hold it yet), and from the scenario data: near a player start (under 8 wu and closer than before), inside a script trigger volume. A moved enemy keeps its AI and scripts, but its place changes the fight: check it in play. Triggers, events, doors and player starts are not moved here.

An actor that sits in a bad spot on the Dreamcast (inside a wall, floating, facing the wrong way) can be nudged: the **MOVE**
box in the Inspector holds **X**, **Y**, **Z (up)** in world units (0.1 steps, at most 100 each) and **Turn** in degrees
(1 degree steps, at most 180), plus **Reset**. Each box changes only its own axis, so a selection whose things disagree shows
*mixed* in that box and a nudge of another axis leaves it alone. Every change is one undo step (spin-box drags coalesce). The
viewport draws the moved pose, so you see where it ends up; the selection gizmo and picking use it too.

| Selected | What the Dreamcast does |
|---|---|
| A cutscene actor | Profile actor row `offset: [dx, dy, dz]` and `yaw_offset` (degrees) -> `cinematics.bin` OP_OFFSET (op 26, aux 1, value[0..2] wu, value[3] radians) right after its CREATE (CREATE resets it). `src/level.c cinematic_models` adds it to the drawn pose **after** the floor snap of a path actor and after the match that hides a static prop standing where the actor is, both of which see the unmoved position; `cinematic_mount` then carries everything attached to the actor. The actor's own position, its PATH origin and its recorded motion are not touched. It moves in cutscenes only. |
| A level object | Profile placement row `offset` / `yaw_offset` -> added to the written position and yaw of the `.pl` row by `convert_placements.py`. **It moves in the game and in cutscenes** (the row is the object). `placements.json` and the row's `pos` keep the scenario position: BSP membership and the staleness check use that. |
| Doors, lifts, switches (machines, controls); objects the mission script names | refused with the reason: doors bind to their collision by position (`src/level.c` device binding) and `assign_script_names` finds a script name by the scenario position. |
| Gameplay markers, removed rows, `.pl` biped / vehicle rows | refused with the reason (AI spawns are not moved here / nothing to move / never loaded by the campaign). |

A cutscene actor attached to a parent follows the parent (its own offset is ignored while it is attached). The turn is about
the world up axis added to the yaw, which is exact for an upright object; a tilted one (pitch or roll) turns about the world
axis in the game and about its own yaw in the editor, as `rotation()` differs from the editor (see the departures table).
Rebuild after moving: actors need the cinematics step, level objects the placements step (*Build game* does both).

## FX > Glow (a camera-facing light disc)

A level object (any kind — scenery, a door, a vehicle, anything placed) can carry one **Glow**: a soft, camera-facing light
disc, the same look the gallery viewer already draws on Cortana. It is under the **FX** heading in the Inspector, since more
effects may join it there later.

Tick **Glow** to give the selection one (it starts at a modest brightness); untick to remove it. With it on:

| Field | What it does |
|---|---|
| **Brightness** | How strong the glow is. |
| **Size** | Its radius, world units. |
| **Feather** | The edge falloff: 0 a hard edge, 1 fully soft. |
| **Pull forward** | World units it is pulled toward the camera, so it sorts correctly over whatever else is drawn there. |
| **Colour** | Its hue, 0-360 degrees, the same ramp Cortana's own glow uses. |
| **X / Y / Z** | Offset from the object's own position, world units. |
| **Draw over everything** | Off (the usual choice): hidden by a wall or anything else in front of it. On: always shows. |

**Copy glow** remembers the current selection's Glow (or that it has none); **Paste glow** gives every selected object that
exact Glow. Since the same glow is often wanted on many objects, select them all and paste once rather than setting each by
hand. The copy is session-only: it is not saved with the profile and does not go on the undo list, but every paste does.

A selection with different Glows per object shows *mixed*; the panel is greyed with the reason when nothing selected can
have one (a cutscene actor or a gameplay marker — Glow is a level-object field only, unlike Move it has no further
restriction: a door or a named object can have one). Rebuild the placements step to see it in the game (*Build game* does
this).

## Representation: what the three states mean

| State | Profile row | What the Dreamcast does |
|---|---|---|
| **Default** | none | The model, for every kind, vehicles included (OpenCE `render_objects.c render_object_list` draws every object as a mesh; Halo-64 draws vehicles as models too, `tools/n64/models.py` `LOD_PREFERENCE` / `GROUP_BUDGETS["vehi"]`). Only actors and placements marked Card are ever drawn as cards. |
| **Model** | `mesh` | Always the model; same as Default. A model with Model and Card instances in one BSP is mixed: it keeps its atlas and its mesh textures. |
| **Card** | `card` | The baked impostor card, chosen by view direction like `src/impostor.c` does. |

Runtime policy (`docs/archive/graphics/IMPOSTORS.md`, `src/level.c`, `src/impostor.c`):

- A card request that cannot be satisfied (no atlas, a clip missing, VRAM cap) **degrades to the model for that model and
  never aborts or hides the object**, vehicles included; the log says why.
  The viewport does the same (`src/impostor.c impostor_card_verdict`, `src/level.c resolve_card_requests`): a Card actor whose
  model has no complete card in that scene is drawn as its **model** and labelled `[CARD -> MODEL]` with the reason in the
  hover text. The red **NO CARD** quad only marks a card the editor itself cannot load.
- A model can be card for some actors and model for others in the same BSP; both its atlas and its textures stay resident.
- Level placements: `.pl` byte 29 is 0 default (model, for every kind), 1 model, 2 card. Campaign mode does not load `.pl` biped and vehicle rows
  (`src/level.c load_models`), so those placements are badged **unused** in the Outliner with a tooltip; a card override on
  them has no effect in the campaign (the validator warns).

The Details panel only shows controls that apply to the whole selection:

The header says *1 thing selected* / *N things selected*; every field has hover help.

| Control | Shown when |
|---|---|
| **Show as** (3D model / Flat picture (card) / Automatic = Model / Card / Default, nothing checked when the selection disagrees) | always |
| **Model**, **Look variant** | cutscene actors only, and all selected actors share one model (otherwise hidden, not greyed) |
| Card status per model, **Bake card** / **Bake all missing** | always (per distinct model; Bake disabled with the reason when excluded) |
| Read-only rows (*What* = the category, name, kind, model, alive, in campaign, *Script uses it* (real script references only), *Draws out to*; one level object also ID, Name index, Placement flags, OpenCE, Scripts) | always; source-specific rows only when the selection does not mix cutscene actors and placements |
| **In the game**, **Visible up to** (metres) | level placements (the box is greyed with the reason for doors and switches); AI spawns get *In the game*; cutscene actors show it greyed with the reason |
| **MOVE** X / Y / Z (wu), **Turn** (degrees), **Reset** | cutscene actors and level placements (greyed with the reason for doors, switches, script-named objects, `.pl` biped / vehicle rows); not gameplay markers |
| **Detail** (a dropdown: Automatic / Always high / Always low, then the model's own detail levels, greyed) | anything drawn with a model that has two detail levels; greyed with *The game always shows heroes in full detail* for hero models and cutscene movie stars, and *This model has only one detail level* when its far version is missing or the same |

## Gameplay layers (level views)

A level view also shows what the Dreamcast campaign package holds (`campaign/a10.dccp`, the file `src/campaign.c` loads,
parsed by `tools/assets/convert_campaign.py read_package`), where it is. *View > Show > Gameplay layers* switches each on
and off; hidden layers leave the viewport, the Outliner and the selection:

| Layer | What | Drawn as |
|---|---|---|
| **Encounters** | every AI spawn of the package: encounter > squad > starting location, with the unit's model | the unit's model at its start, yaw as placed; its first command-list points as a dashed path |
| **Trigger volumes** | the scenario's trigger volumes and the BSP-switch volumes | wireframe box in the volume's own frame (`campaign_contains` test); click inside it to select |
| **Script events** | the `event` instructions of the compiled tracks (spawn, erase, kill, checkpoint, teleport, door, movie, music, ...) | a marker at what the event acts on (the encounter's first spawn, the teleport point, the door), else at the track's last trigger volume; events before any anchor are not shown |
| **Doors and devices** | every machine placement of the package (`campaign_door_t`, DCAM v4: doors, platforms, gears, 245 rows on a10) | a cylinder-sized marker (collider radius / height). Details add Type (door, platform, gear), Groups (power and position group with the group's initial value) and the Placement flags; *Automatic* is now true only for a type-door machine that is not flagged as not operating automatically. Read-only; the editor unpacks the first 12 fields of each row and the extra v4 fields by index |
| **Start points and flags** | the per-BSP player starts and the cutscene flags (teleport targets) | a small marker |

Details shows the package rows read-only (encounter, squad, unit, faction, waypoints, which tracks use a volume, the event's
track and instruction index). Pickups are the equipment / weapon placements the level already lists; their Details row
*Pickup at runtime* applies the old model-name substring rule (`tools/mapeditor/gameplay.py pickup_kind`). The runtime
(`src/level.c populate_pickups`) now matches the `weapons.bin` item table by model tag, so the row can disagree with the game.

**Remove a spawn** (Delete, or untick *In the game*; AI spawns only): the profile's `spawns` row makes
`convert_campaign.py` write `CAMPAIGN_SPAWN_DISABLED` into that spawn's flags (added in DCAM version 2; the package is now
version 3). The runtime never activates
it, so `living`/`strength` predicates count it as never placed and a script waiting for the squad to die proceeds. This is a
user departure from OpenCE (`ai/encounters.c` places every squad); the Issues dock lists each one. **Replace an actor's model** (Details, *Model*, AI spawns that share one model): the profile's `spawns[].model_tag` makes
`convert_campaign.py` write that model into the spawn row (and the audit manifest the disc staging reads), so the runtime
loads and draws it. Only the look changes: health, shield, size, weapon and behaviour stay those of the original actor kind
(`src/gameplay.c` reads the kind, not the model). A model without an animation rig stands in its bind pose (Details says
so); the Issues dock lists each swap as info. User departure from OpenCE.
Triggers, events, doors and starts cannot be changed here: they are script scope.

## Export and import actors

*File > Export actor...* saves the selected actor's model as a `.dcactor` package (a zip: `model.obj`, `model.mtl`, `textures/*.png`,
`actor.json`). It reads the model from the build the editor shows, so it needs no retail map and works on imported models too.
`actor.json` also carries the settings that one instance had (Card / Model, draw distance, variant). Open the OBJ in Blender, edit it,
keep its pose and scale (bind pose, model space, one material per `usemtl`), and import it back.

*File > Import actor...* adds a package to the project's **library** (`assets_editable/dce-map-editor/library/`, git-ignored user data):

- **Global**: the actor gets its own model number (from 3357 up, never reused) and is listed in the model list of every map, scene and
  saved version, like a retail model. Saved profiles keep pointing at it.
- **Per instance**: only the actors you tick in the import dialog (selected cutscene actors and AI spawns) use it, with the package's
  settings. The library holds no instance data. Swap any other instance later from Details > Model.
- **Rig**: a new mesh borrows the skeleton, markers and animation graph of a **rig donor** (a retail character such as the grunt),
  and each new vertex copies its bone weights from the nearest donor vertex (the same method as `import/3d`). It walks and idles like the
  donor. Keep the mesh around the donor's skeleton or the weights will be wrong.
- **Build**: the `custom-models` step of `tools/assets/build_a10.py` (also first in `profile-bake`) appends the library to the built
  `models.pak`, `bitmaps.pak`, `anims.pak` and `tagindex.bin`. It needs no retail map and is idempotent, so converters may run before
  or after it. Name: `<donor family>\custom\<name>`. The import also runs it at once so the model shows immediately.
- **Limits**: 65535 vertices per material, textures at most 128 px (VQ), one level of detail (the far LOD is the near one), 1024 models
  per pak, model numbers below 65536. Imported actors are never cards (the card baker skips `\custom\`). A cutscene actor swapped to
  one bakes its animation clips against the donor's skeleton. Attachment points come from the donor.
- **Not done yet**: no UI to delete an imported actor (`custom_models.Library().remove(name)`; its numbers stay burnt), and no
  vehicles or weapons rigs beyond what the donor's model provides.

OpenCE trace: none. OpenCE has no user models; this is a modding departure (like draw distance and disabled spawns). The runtime
loads an imported model exactly like a retail one (`src/level.c load_slot` reads `models.pak`, `anims.pak` and the name from
`tagindex.bin`), so no runtime code changed for it.

## Dreamcast tuning: draw distance and disabled placements

Two more per-placement choices, both **departures from OpenCE that you ask for** (the Issues dock lists each as info so a
build never carries one by accident). They live in profile schema 3 (`cull_distance`, `disabled`; schema 1 and 2 versions
load unchanged) and ride in the `.pl` rows (`tools/assets/convert_placements.py`):

| Choice | Profile | `.pl` | What the Dreamcast does |
|---|---|---|---|
| **Visible up to** (Inspector, metres; stored in wu) | `cull_distance` wu (0.1 steps, up to 6553.5) | bytes 30-31, u16 tenths of a wu, 0 = default | `src/level.c placement_reach`: the placement stops being drawn beyond that distance instead of the port's 15 wu (model) / 88 wu (card with a resident atlas). The cluster/portal and frustum tests stay (OpenCE visibility); the halo ring is never culled; cutscenes ignore it. The card/model switch still happens at 15 wu. |
| **In the game** off (Delete, *Remove from game*) | `disabled: true` | the row is left out of every `.pl` | The object does not exist in the build. Not allowed for machines and controls: the mission scripts address devices by name (validator error). Pickups: kind equipment/weapon rows disabled this way are never spawned (`src/level.c populate_pickups` reads the `.pl`). |

**Detail** (Inspector, under Show as): the per-instance level of detail, profile `lod` on actor, placement and spawn rows
(absent = Automatic; `high`, `low`), for **every model kind** that has two detail levels (people, props, vehicles, doors and
machines, weapons and pickups). One undo step per pick; every other edit keeps it, and a row that only sets a detail is kept.
The dropdown (it was a row of three buttons until 2026-10-22; the saved values did not change) lists, under a separator, the
model's own detail levels as grey information rows in fixed places: *Super low*, *Low*, *Medium*, *High*, *Super high*, each
"in this model" or "not in this model" (*in some of the selected models* for a mixed selection). A model with the Halo LOD
ladder (the Chief, `src/model_tier.h` HALO_LODS) has all five (lod1, lod0, Balanced, Fidelity, Xtreme); any other model has
*High* (its near version) and *Low* (its far one, when different). They cannot be picked per thing: the game's OBJECT DETAIL
setting chooses among them (a per-thing tier would need a new profile value, placement bits and runtime support).
It feeds `src/level.c placement_t.lod` (`draw_models` through `src/placement_lod.h`, a Dreamcast departure, docs/PERF_NOTES.md):

- **Automatic**: exactly the game's own rules (a non-hero person draws its low version past 12 wu, about 37 m, or while the
  frame is over 5000 character triangles; every model follows the size, budget and LOD-pressure rules).
- **Always high**: never lowered by those rules while the object list has room (when the frame's object share is spent the
  game still draws the low version, so the budget holds).
- **Always low**: always the low version, even up close.

Hero models (`HERO_MODELS`: Cortana, the captain, the Chief, the Halo ring) and cutscene movie stars (`object_beautify`) keep
their high version whatever the choice, so the control is greyed for them. The viewport draws the chosen geometry live (the
far version for *Always low*, labelled `LOW DETAIL`); *View > Detail preview* is *Automatic (the game's rules)* by default (#321: a character that is not a hero or movie star draws low past the **Character LOD distance** or while the view is over 5,000 triangles; the triangle part is an ESTIMATE, the game uses its last frame with a 30 frame hold), *As chosen per thing*, *always high* or
*always low* (a preview only). *View > Detail preview > Character LOD distance...* sets the ONE distance for the whole map (4 .. 255 wu, shown with metres, default 12 wu = 37 m; *Reset* goes back); it is a profile field and is baked into the map. The corner readout adds `Characters N  low M  saves T tris` and the Cameras table a *Low* column. Baked as:

| Item | Binary |
|---|---|
| cutscene actor `cs:` | `cinematics.bin` op 21 `LOD` after the actor's CREATE, aux 1 high / 2 low (`build_cinematics.py`, any actor kind; `src/cinematic.c` validates aux 1..2, CREATE resets to Auto) |
| level placement `pl:` | `.pl` byte 29 bits 2-3 (0 auto, 1 high, 2 low; bits 0-1 stay the representation), any kind. Campaign mode skips `.pl` biped and vehicle rows, so there it matters for scenery, machines, controls, weapons, equipment and lights |
| AI spawn `gp:spawn:` | campaign spawn `flags` bits 1-2 (`CAMPAIGN_SPAWN_LOD_SHIFT`; value 3 rejects the package). No DCAM version change: older packages hold zeros |

Old files hold zeros in those bits, which read as Automatic. A non-character choice reaches the game with the **next game build**
(the runtime rule changed; the files' format did not).

*Draws out to* in Details shows the effective reach in metres and world units (default, your choice, or `always` for the ring).
The Outliner notes column shows `Removed` and `up to <n> m`. Old `.pl` files hold zeros in bytes 30-31, so an older disc image
ignores both.

OpenCE trace: `source/render/render_objects.c render_object_list` draws every visible object as a mesh and
`object_get_level_of_detail_pixels` only picks a detail level per **model** (`detail_cutoff_pixels`); there is no per-placement
draw distance and nothing in the scenario disables a placement for one platform. Constraint: the PVR vertex-list budget
(`OBJECT_VERTEX_BUDGET`, `docs/archive/graphics/CULLING.md`); smallest adaptation: an optional override whose absence is exactly the old behaviour.

*Alive* is the actor's real lives, not first-to-last: `now (tick N); spans 1866-2175, 2296-2564 ...` or
`not now, next at tick M`; for several actors `2 of 4 now ...; most together at tick K`. Crewmen exist in bursts, so the old
`1305 - 3382` was mostly wrong.

Card states: **Ready**, **Needs card bake** (no static atlas), **Needs clip bake** (cutscene animated model: every clip of the
scene's graph must have an atlas), **Cannot be a card** (excluded by the bake rules), **Hero clips not baked** (captain,
cyborg: the scripted bake needs `--include-heroes`; the editor passes it when you ask to bake one).

## Viewport controls (Unreal Engine 5)

| Input | Action |
|---|---|
| **Right click** (no drag) | Menu for the thing under the cursor (it is selected first): remove from game, put back, show as, detail, select all of this model, focus |
| Hold **Right Mouse** | Fly: cursor hidden, mouse looks (drag right turns right, up looks up). Release ends, **Esc** cancels. A press and release without moving the mouse, a key or the wheel is a right click instead |
| W / S / A / D (flying) | Forward / back / strafe |
| E or Space / Q or C (flying) | Up / down |
| Shift (flying) | Boost x4 |
| Wheel (flying) | Camera speed, levels 1 to 8 (also the toolbar Speed field, with a scalar) |
| Wheel | Dolly along the view direction: a fixed step per notch, 0.4 s of flight at the current speed level (so level 6 crosses a 100 wu hall in about 16 notches) |
| Middle Mouse drag | Pan, the scene follows the cursor |
| Left Mouse drag | Left/right turns, up/down moves forward and back |
| Alt + Left Mouse drag | Orbit about the pivot (selection centre, else what the screen centre looks at) |
| Alt + Right Mouse drag | Dolly toward / away from the pivot |
| Alt + Middle Mouse drag | Pan |
| Click | Select. Ctrl+click toggles, Shift+click adds, click on nothing deselects |
| Ctrl + A | Select all |
| Ctrl + Alt + Left Mouse drag | Marquee (Shift adds). **B** toggles a box-select tool where a plain drag marquees (an addition to UE) |
| Double-click | Focus the item |
| **F** / **Home** | Focus selection / frame everything |
| Ctrl+1..9 / 1..9 | Store / jump to a camera bookmark |
| **G** | Game view (hides grid, labels, overlays); **L** cycles labels |

The pivot (orbit, Alt+RMB, pan scale) is re-seeded from the depth under the screen centre whenever a fly ends, and again when
a pan, orbit or Alt+RMB starts with the pivot behind the camera; the wheel does not depend on it.

Viewport hotkeys (F, Home, G, L, B, 1..9, Ctrl+1..9) fire while the viewport **or the Outliner** has keyboard focus, never while
you type in a field. **G** (Game view), **L** (labels: off / selected / all) and **B** (box select) are mirrored in the View menu and
toolbar, which stay in sync with the keys. Window shortcuts all use
modifiers: Ctrl+Z undo, Ctrl+Y or Ctrl+Shift+Z redo, Ctrl+S save (the next game build uses it), Ctrl+O versions, Ctrl+B build
game, Ctrl+Shift+C / M / D show as flat picture / 3D model / Automatic, Delete remove from game (viewport and
Outliner; not while you type in a field), F5 reload assets, F1 controls.
Cutscene transport: **Alt+P** play/pause (real time, 30 ticks per second), **Alt+Left/Right** step one tick; *Pilot camera*
looks through the cinematic camera at the playhead (read only).

Selected items get an orange outline; hover highlights; the View mode `Representation` tints cards orange and models blue-grey.
The layout (docks, window size), last scene, per-scene camera, the show flags, the light mode and the texture choice are
remembered; *View > Reset layout* undoes the layout.

## What the viewport shows

| What | How it is drawn | Same as the Dreamcast? |
|---|---|---|
| BSP light | The baked vertex colour, unchanged. *View > BSP light*: **As the game (per view)** (default) is no lift in a cutscene and on the `a10_space` BSP and the 0.10 campaign floor for level placements (`src/level.c:224 flash_active`: the floor exists in campaign walk mode only); **Dreamcast, no lift**; **Campaign walk floor (0.10)**; **Editor assist (0.45)**, which brightens dark areas for editing and is not what the game shows. The status bar names the mode. | yes, except Editor assist |
| Textures | The Dreamcast textures (VQ, at most 128 px) from `bitmaps.pak`. *View > Full-resolution textures* switches to the `export/3d` PNGs when they exist. | yes, unless the switch is on |
| Model light | `0.45 + 0.55 n.sun`; in a cutscene on the `a10_space` BSP `(0.65 + 0.35 n.sun) * 1.3` (`src/level.c:1936`). | yes |
| Alpha-tested (kind 3) | Blended by the texture alpha, as the console does (no punch-through list, `level.c:2846`). | yes |
| Glass (kind 4) | The texture times the constant tint (models `0.65 0.78 0.90`, BSP `0.68 0.78 0.88`) at alpha 72 times the texture alpha (`level.c:1940`, `1033`). | yes |
| Multiply (kind 5) | Unlit texel times the frame (`DST_COLOR, ZERO`), as the PVR `DESTCOLOR, ZERO` header (`level.c multiply_header`). | yes |
| Unused rows | Level `.pl` biped and vehicle rows, which the campaign never loads, are drawn at 40 % brightness and badged *Not in campaign*. | marks, not game |
| Removed things | See-through ghosts labelled `[REMOVED]`, still clickable (to put them back). The game does not have them at all. | marks, not game |
| Detail | The geometry the detail choice draws: the far version for *Always low* (label `LOW DETAIL`), the near one otherwise (*Automatic* depends on distance and load in the game; the editor shows the near one). *View > Detail preview* is Automatic (the game's character rule) by default, or forces every model high or low. | yes for High / Low |
| Cutscene props | A cutscene also shows the BSP's static `.pl` rows (`level.c` keeps `static_placement_count` rows in cinematics and only hides a row whose model equals an actor's within 0.1 wu). They are scene dressing: no pick, no label, not in the Outliner, not counted; *View > Show > Cutscene scene props* switches them off. A placement override (Card/Model) applies to them like it does in the level view; a removed row is not drawn. | yes |
| Card of an animated actor | The static idle cel, labelled `[CARD, static idle view]`. The game draws the baked motion card of the clip frame, which the editor does not play back. | **no** (cel only) |
| Idle pose | The clip `src/anim.c anim_find_idle` picks (exact name or `<name>%N`, `%0` first; stand/alert pistol, rifle, unarmed). Baked cards of the grunt, elite and captain (three animation graphs) were made with the older exact-name pick and show a different pose until `bake_impostors.py` gets the same pick and is rerun. | yes (editor); cards pending |

## Versions, pin, dirty

Same semantics as before (details, project files and the build pin: `docs/archive/build/CUTSCENE_EDITOR.md`): every edit autosaves the
working copy (`working.json`); **Save** writes an immutable snapshot with an automatic name *and* pins it (the version the next
game build freezes, `build_map.py --map a10 --only profile-bake` -> `assets_build/cutscene-profile-build.json`); *Save as named version...*
does the same with your name; *Versions... > Load* copies one into the working copy, *Use for the game build* pins one;
*Reset to source defaults...* resets the working copy (neither touches saved versions). "Unsaved" means the working copy differs
from the pinned version (actors, placements **and spawns**). Load and Reset are undoable. Old schema-1 versions (including your `x10-alt`) load unchanged; actors saved as
`source` show as Default.

## OpenCE trace (AGENTS.md)

What is authoritative for what the editor shows. Confirmed in source (`<OpenCE checkout>`):

| Path / function | What it establishes |
|---|---|
| `source/math/matrix_math.c` `matrix4x3_rotation_from_angles`, `matrix4x3_transform_point`; `real_math.h` | Object orientation: matrix rows forward / left / up from (yaw, pitch, roll). The editor uses this, **not** `src/level.c rotation()` (they differ for pitch; see departures). |
| `source/objects/objects.c` `object_new_from_scenario`; `scenario_definitions.h` | Placements are rows keyed by (kind, block index) with `variant_number`, euler rotation and the placement flag bit 0 *not automatic* (script created). The editor's keys `pl:<kind>:<index>` and the "script created" row come from this. |
| `source/objects/objects.c` `object_choose_random_region_permutations` | Variant = desired permutation per region; the editor means exactly this, not part visibility. |
| `source/hs/hs_library_external.c` `hs_object_create`, `hs_object_create_anew` | A named object that exists is retained; `create_anew` destroys then recreates. Profile overrides keep that event order. |
| `source/camera/camera_scripting.c` `scripted_camera_set`; `real_math.c vectors3d_from_euler_angles3d` | Shot camera orientation (forward/up from the camera point's angles) used by *Pilot camera*. |
| `source/main/main.c` `set_window_camera_values`; `source/render/render_cameras.c` | OpenCE's vertical field of view is `2*atan(0.75*0.85*tan(fov/2))`. |
| `source/render/render_objects.c` `render_object_list`, `object_get_level_of_detail_pixels` | OpenCE draws **every visible object as a mesh** (movie stars at full detail). It has no impostor cards. |
| `source/scenario/scenario.c` `scenario_switch_structure_bsp` | The old BSP is unloaded before the next loads: cards/meshes are resident per BSP. |

## Dreamcast departures (AGENTS.md: platform constraint, smallest adaptation, remaining difference)

| Departure | Constraint | Smallest adaptation | Remaining difference |
|---|---|---|---|
| **Impostor cards** | 16 MB RAM, PVR VRAM, vertex-list and SH4 skinning cost | A per-actor / per-placement card that **you** choose (every kind, vehicles included, is a model unless you choose Card) | A card is a baked view, not the live skinned model; a request that cannot be met draws the model (closest to OpenCE). |
| A card shows an animated actor as one still cel | the editor has no card-sequence playback | the idle cel, labelled | the game plays the baked motion card (`level.c` placement_motion) |
| Editor assist light (optional) | the baked BSP light is very dark | off by default; a View choice | not what the console shows |
| Card residency per BSP, mixed card+model | VRAM caps 4096 KB cinematic / 2048 KB gameplay, 768 KB free reserve | Per-model residency, both atlas and textures kept for a mixed model | A mixed model costs both. |
| First permutation per region (variant 0 look) | no random permutation selection on the port | `src/level.c region_permutation` rule | OpenCE picks randomly among eligible permutations. The viewport shows the port's choice. |
| Camera interpolation | cheap Euler keys | linear Euler interpolation (`src/cinematic.c sample_camera`) | OpenCE interpolates forward/up. |
| Field of view | none in cutscenes since 2026-10-19: `src/level.c cutscene_focal` = 320 / (0.85 tan(fov/2)), OpenCE's adjusted tangent (`render_cameras.c:298`, `main.c:1170-1174`) | Pilot camera ('port') shows the horizontal angle 2 atan(0.85 tan(fov/2)) whatever the viewport aspect; 'opence' keeps OpenCE's vertical angle for the viewport aspect; equal at 4:3 | The player's own gameplay view keeps the port's 70 degree horizontal field (`BASE_HALF_FOV`), a . |
| `src/level.c rotation()` | existing runtime code | the editor shows the OpenCE rotation | The runtime rotation differs for pitch and roll (70 scenery, 6 vehicle, 2 weapon, 7 equipment, 5 machine placements and 10 of 274 cutscene events at 1e-6, see the runtime report); a tilted prop may look different in game. Not changed here. |
| `.pl` placements flag 'not automatic' | `.pl` has no spare field used by the runtime | a10: none (its campaign package handles them); Alpha maps: `convert_placements.py --skip-not-automatic` leaves the rows out | On a10, 256 placements are in the `.pl` files; the runtime keeps them absent until a script creates them (gameplay and, since 2026-10-19, the cutscenes), as OpenCE does; shown as *script created*. |
| **Per-placement draw distance** (`cull_distance`) | vertex budget per list, 16 MB RAM | `.pl` bytes 30-31 override `placement_reach`; 0 = unchanged | An object pops out at the chosen range; OpenCE draws it whenever visible. |
| **Disabled placement** (`disabled`) | same budget; the maintainer's call | row left out of the `.pl` | The object never exists on the Dreamcast; OpenCE creates it. Devices excepted. |
| **Hide in cutscene** (`cutscene_hidden`) | 8 MB PVR VRAM and fill rate in cutscenes, the maintainer's call | OP_HIDE / `.pl` byte 29 bit 4: not drawn, and a model with no drawn instance in that BSP loads no texture or card | OpenCE draws every object (`render_objects.c render_object_list`; Halo CE has no object hide script). The object still exists and is simulated. |
| **Hero shadow** (`hero`) | modifier-volume triangles per frame (`SV_FRAME_TRIS`), the maintainer's call | OP_HERO (cutscene actors): the hero list is forced on or off for that actor | OpenCE has one shadow rule for every object; the port draws volumes only for a short list and the box moves a person on or off it. |
| **Offset** (`offset`, `yaw_offset`) | an actor sits in a bad spot on the Dreamcast (collision / floor / scale of the port), the maintainer's call | OP_OFFSET (cutscene actors, drawn pose only) / added to the `.pl` row position and yaw (level objects) | OpenCE places an object where the scenario says: `objects.c object_new_from_scenario` (3946-3950) copies `scenario_object->position` and `rotation` with no offset field; cutscene actor poses come from that placement plus the cinematic script / recordings (not traced function by function here). A moved level object also moves its collision in the game; doors, switches and script-named objects are refused. |
| **Disabled AI spawn** (`spawns[].disabled`) | actor budget (`GP_MAX_ACTORS` 32 resident), the maintainer's call | `a10.dccp` spawn flag bit 0; the spawn is never activated | OpenCE `encounters.c` places the squad; scripts here see it as never placed. |
| **Per-instance detail for every model** (`lod`) | SH4 model vertex cost and the PVR vertex list (docs/PERF_NOTES.md); the maintainer's visual / performance control | `src/placement_lod.h` in `draw_models`: Always low = far mesh, Always high = no automatic lowering while the object share has room; Automatic unchanged | OpenCE picks the LOD by projected size only (`models.c:1059-1063`); heroes and cinematic movie stars keep OpenCE's highest LOD. |
| **Glow** (`halo`, FX > Glow) | the maintainer's visual choice; no platform constraint of its own | reuses the gallery viewer's own camera-facing feathered disc (`sh4der_bloom_disc_feather`, `src/level.c gallery_halo_draw`), drawn per placement (`placement_halo_draw`) from `draw_models`'s one shared render path, so it shows in campaign, FIREFIGHT and OUTPOST alike, not only the viewer; `.pl` bytes 32-47 (`PL_ROW_BYTES` 48; a brightness byte of 0 is "no glow", the same cost as an older 32-byte `.pl` file) | OpenCE has no per-object sprite glow (`render_objects.c render_object_list` draws every object as its mesh only); drawn through the same frustum/cluster/reach culling and shared vertex budget (`verts_left`) as everything else `draw_models` shows, so a glow on a culled or budget-starved object simply does not draw that frame. |

## Troubleshooting

- **"needs PySide6"**: `python -m pip install PySide6-Essentials PyOpenGL numpy pillow`, with the same Python that runs the editor
  (`dce-map-editor.bat` uses `py -3` or `python`). The MSYS2 Python has none of these.
- **The viewport says "Fallback 2D plan view"**: OpenGL 3.3 core could not start. The status line says why
  (`python -m tools.mapeditor --check`). Editing still works; update the graphics driver or remote-desktop out of a session
  without GPU.
- **Bake cannot start**: the dialog lists the missing prerequisite (retail map path in `config/config.local`, `models.pak`,
  `anims.pak`, numpy/Pillow). Fix it and press the button again; nothing was launched.
- **A model shows "Cannot be a card"**: it is on the bake exclusion list (sky, first-person rig, effects, Cortana, markers,
  nothing opaque to draw). Keep it as Model.
- **A version shows STALE**: the scenario assets were rebuilt and an actor/placement no longer matches. Load it, review the
  Issues, save a new version. Rebuilding cards never makes a version stale (the fingerprint covers only the scenario).
- **Changed models do not show**: *File > Reload assets* (F5) after a rebuild; bakes reload automatically.
- **Settings**: stored in the Windows registry under `dc-halo/map-editor`; `--reset-settings` clears them,
  or set `MAPEDITOR_SETTINGS_FILE=some.ini` for a portable file. `help/getting_started_seen` remembers that the Getting
  started panel was closed (`--reset-settings` shows it again).
- **Build game fails**: the build runs in the launcher now (its BUILD page log says why: KOS_BASE, Windows Python, profile bake prerequisites). It writes one new numbered image (`halo-dce-v<M.m.p>-b<N>.cdi`) per build.

## Files

```text
tools/mapeditor/   state.py (EditorState), bake.py, app.py (window), viewport.py + render/, catalog.py, gameplay.py (layers),
                   actors.py (export/import), timeline.py, camera.py, formats.py, paths.py, snapshot.py
assets_editable/dce-map-editor/    project.json, working.json, versions/<id>.json, defaults/<hash>.json   (git-ignored;
                                   an old assets_editable/cutscene-editor/ is moved here once on first open)
tests/test_mapeditor_*.py          core, camera, state, ui (offscreen), render; tests/test_custom_models.py (imported actors)
tests/test_placement_lod.py        the runtime detail rule (src/placement_lod.h, compiled on the host) and its draw_models wiring
```
