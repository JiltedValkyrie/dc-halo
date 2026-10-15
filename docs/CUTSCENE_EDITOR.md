# Cutscene editor

## Run

On Windows, run:

```text
python tools/cutscene_editor.py
```

Needs converted assets under `assets_build/a10`, Python 3.10+ with Tkinter,
NumPy and Pillow, and the workspace's build dependencies. From the workspace
root, export the Dreamcast model and texture previews, then bake card preview
PNGs and start the editor:

```text
python -m pip install numpy pillow
python tools/assets/export_3d.py
python tools/assets/bake_impostors.py --preview
python tools/cutscene_editor.py
```

The editor draws UV-mapped base textures from the converted Dreamcast OBJ/MTL
export and Dreamcast card atlases. Artist OBJ replacements in `import/3d` take
precedence. `Show BSP` draws a sampled level OBJ. Viewport controls follow the
UE-style fly pattern: hold right mouse and move to look, then press WASD to fly;
Q/E move down/up and Shift moves faster. Middle mouse pans, wheel zooms, click
selects, and F focuses the selected actor. Timeline scrub/play evaluates actor
events at 30 ticks per second.

The viewport uses Windows WGL/OpenGL. It compiles OBJ geometry once and sends
cached meshes and textures to the graphics driver each frame. The status bar
shows the active OpenGL renderer. Meshes stay in bind pose; the viewer does
not skin animation clips or follow the source cinematic camera. This editor
changes actor model, source variant, and rendering choice. It does not edit
camera keys, actor transforms, or event timing yet.

## Version settings

- **Save as version** writes a new complete snapshot. Saved versions stay
  immutable; edits go to the working copy.
- **Load version** copies a saved snapshot into the working copy.
- **Defaults** resets the working copy to the source baseline. It does not
  change saved versions or the baseline backup.
- **Build with this version** pins one saved version for builds. The build
  snapshots that immutable version when cinematic conversion starts and writes
  its name, ID, source fingerprint, profile fingerprint, and actor overrides to
  the cinematic report and `a10/index.json`.
- Editing the working copy does not change the build pin. Save as a new version
  and pin that version to change what the next build uses.

Project files live under `assets_editable/cutscene-editor/`:

```text
defaults/<source-hash>.json       # retained source-baseline snapshots
versions/<uuid>.json              # immutable settings versions
working.json                      # current editable copy
project.json                      # version list and build-version pin
```

When source assets change, the editor creates a new hash-named baseline and
keeps the old backup. Normal saves never overwrite either backup. Profiles
store actor keys by scene and scenario object index/name, plus optional model
tag, source variant, and representation (`source`, `mesh`, or `card`). Numeric
tags are checked against tag paths and current asset lists before building.

`make disc` runs the pinned cinematic and scripted-card bake before staging.
`python tools/assets/build_a10.py` also uses the pin. PowerShell game builds
default to `out/halo-dce-dev.cdi`; promote that image only after the user says it
looks good.

## Build behavior and limits

`tools/assets/build_cinematics.py` applies compatible model and variant choices
to CREATE events. The model dependency and requested custom animation bake use
the chosen model. A different skeleton or parent hierarchy fails conversion.
Object class stays compatible with the source actor. Build validation rejects
missing model/card tags, incompatible model families, and a mesh override for a
vehicle, which needs its Dreamcast card path.

Static card choice uses the existing model atlas, whose bake currently includes
the first region permutation. A nonzero variant changes mesh output, but the
card still shows that first permutation. Animated card actors use source clip
atlases when available. Explicit actor cards load only at cinematic BSP
boundaries; missing atlases or insufficient Dreamcast VRAM fail scene loading
instead of silently switching representation. OpenCE movie stars normally stay
full-detail meshes, so explicitly choosing a card is a user-requested Dreamcast
performance/residency adaptation. Default rendering preserves the existing
source-aligned mesh/card policy.

## OpenCE source trace

- `source/hs/hs_library_external.c` `hs_object_create` retains an existing
  named object. `hs_object_create_anew` destroys then recreates it. Profile
  overrides preserve the compiler's event order and this lifecycle difference.
- `source/objects/objects.c` `object_new_from_scenario` copies placement
  `variant_number`. `object_choose_random_region_permutations` chooses a
  matching eligible permutation per region, falling back to variant 0 when a
  region has no match. Editor variant means this source behavior, not arbitrary
  part visibility.
- `source/render/render_objects.c` `object_get_level_of_detail_pixels` gives
  movie-star objects full detail; `render_object_list` passes permutations and
  animated node matrices to `render_model`. OpenCE has no impostor cards.
- `source/scenario/scenario.c` `scenario_switch_structure_bsp` unloads the old
  BSP before loading the next. Profile-selected cards keep the port's existing
  per-BSP residency boundary.

Remaining editor work: animated skeletal preview, transform gizmos, timeline
event editing, camera-key editing, and variant-specific card atlases.
