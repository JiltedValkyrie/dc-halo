# Cutscene editor (now dce-map-editor)

The Tk cutscene editor was replaced by the PySide6 **dce-map-editor**, which edits cutscene actors and level placements
together. Everything about running it, the controls, the Details/Outliner behaviour, baking cards, the OpenCE trace and the
Dreamcast departures is in [docs/archive/build/DCE_MAP_EDITOR.md](DCE_MAP_EDITOR.md). Start it with `dce-map-editor.bat`;
`python tools/cutscene_editor.py` still works and starts it too.

This page keeps what still applies unchanged: how versions and the build pin behave, and what the build does with them.

## Version settings

- **Save as version** writes a new complete snapshot. Saved versions stay immutable; edits go to the working copy
  (autosaved on every change).
- **Load version** copies a saved snapshot into the working copy (undoable).
- **Reset to source defaults** resets the working copy to the source baseline (undoable). It does not change saved versions
  or the baseline backup.
- **Save** (Ctrl+S) and **Save as named version** pin the version they write for builds; **Use this version for the game
  build** (File menu) pins a version you loaded. The build snapshots that immutable version when cinematic
  conversion starts and writes its name, ID, source fingerprint, profile fingerprint and overrides to the cinematic report
  (`assets_build/a10/campaign/cinematics_report.json`) and `assets_build/disc_report/a10_index.json` (both PC only).
- Editing the working copy does not change the build pin. Press Save (it pins the new version) to change what the next
  build uses. The editor's chip says whether the working copy equals the pin.
- A model-swap bake from the editor rebuilds `cinematics.bin` from the **working** profile (the swap exists only there).
  A normal build (`make disc`, `tools/build-game.ps1`) bakes it again from the pin; `-SkipProfileBake` or `PROFILE_BAKED=1` ships
  the file as it is, so Save first. The bake dialog says this when it applies.

Project files live under `assets_editable/dce-map-editor/` (git-ignored; an older `assets_editable/cutscene-editor/`
folder is moved there once, by the editor or the build, the first time either opens the project):

```text
defaults/<source-hash>.json       # retained source-baseline snapshots
versions/<uuid>.json              # immutable settings versions
working.json                      # current editable copy
project.json                      # version list and build-version pin
```

Profile schema 3 holds `actors` (cutscene overrides: scene, object index, optional model tag, variant, representation, and the optional `hero` key, 'on' / 'off': the Hero shadow, baked as OP_HERO 36, docs/archive/build/DCE_MAP_EDITOR.md) and
`placements` (level overrides: kind, block index, model tag and position as staleness checks, representation,
`cull_distance` in world units, `disabled`) and `spawns` (AI spawn rows of `campaign/a10.dccp`: `disabled`, optional model
tag; see docs/archive/build/DCE_MAP_EDITOR.md, Gameplay layers). Schema-1 and schema-2 files load unchanged (a missing list means none; `source` means
Default) and are never rewritten on open. The source fingerprint hashes
only the scenario identity (`campaign/inventory.json`, `campaign/scripts.json`), so baking a card or reconverting a model
never makes a saved version stale. A version is **stale** only when an actor/placement no longer matches the scenario
(renamed object, moved placement); only stale versions block a build.

`make disc` runs the pinned bake (placements into `.pl` byte 29, cinematics, scripted card clips) before staging, as does
`python tools/assets/build_map.py --map a10` (`--only profile-bake` runs just that). PowerShell game builds default to
`out/halo-dce-dev.cdi`; promote that image only after the user says it looks good.

## Build behavior and limits

`tools/assets/build_cinematics.py` applies model and variant choices to CREATE events and emits a `REPRESENTATION` event
only when the choice differs from the model's default: the default is the model for every kind, vehicles included (OpenCE
`render_objects.c render_object_list`; Halo-64 draws vehicles as models too), so only Card emits one (aux 2) and Model emits
nothing. An `LOD` event (op 21,
aux 1 high / 2 low) follows the CREATE of an actor whose row sets `lod` (docs/archive/build/DCE_MAP_EDITOR.md, LOD). A model swap that changes the
skeleton or parent hierarchy fails conversion. Build validation rejects missing model/card tags; a Card on a model without a
usable card (vehicles included) is a warning, because the runtime then draws the model.
`tools/assets/convert_placements.py` writes the level choice into `.pl` byte 29 (bits 0-1 representation, bits 2-3 LOD), the
draw distance into bytes 30-31, leaves
disabled rows out, and refuses a placement whose position or model tag no longer matches the scenario.

Static card choice uses the existing model atlas, whose bake includes the first region permutation: a nonzero variant
changes the mesh but the card still shows that first permutation. Animated card actors need every clip of the scene's graph
baked. OpenCE draws movie stars as full-detail meshes, so choosing a card is a user-requested Dreamcast performance and
residency adaptation (see docs/archive/build/DCE_MAP_EDITOR.md, Dreamcast departures).
