# Third party: John Brooks (JBrooksBSI), World Series 2K2 renderer

This folder holds two source files exactly as they were sent over, unmodified (the files keep their original line endings; `.gitattributes` marks them `-text`):

- `WorldSeries2K2/Render.c` (106,007 bytes): "Render.c - Transform, light, & render 3D objects and worlds", created 3/5/00 by JBrooks.
- `WorldSeries2K2/Render.s.c` (61,428 bytes): the SH4 assembly variant of the same renderer.

Both files carry their own header: `Copyright (c) 2000 Blue Shift, Inc., All Rights Reserved`. That notice stays on the files and is not ours to change.

**Provenance and permission.** The files came from John Brooks (X: @JBrooksBSI), a senior Dreamcast developer. The project owner states that we have permission to use these exact files, and to publish them in this repository (confirmed by the project owner on 2026-10-22). How they reached the project: the project owner states (2026-10-22) that John Brooks gave the files to Falco Girgis (X: @falco_girgis), to pass on to the project owner, with Brooks's permission. The scope of that permission, in writing from Brooks and covering the Blue Shift, Inc. copyright, is not recorded in this repository: keep Brooks's written permission with the project records.

**Why it is here.** The Dreamcast port's OBJECT SHADOWS value "WORLD SERIES" (`src/shadow_mesh.c`, `src/shadow_mesh.h`) uses the technique of this renderer: a posed mesh's lit-facing triangles become PVR modifier volumes. The port's own code (`src/`) is separate; anything copied or closely derived from these two files is marked in its header and named in docs/PERF_NOTES.md.

**Not part of the Halo port's licence.** These files are not covered by the repository's licence and are kept in `third_party/` so they stand out as additional material. They are not built into the game by themselves: the port's shadow code is compiled from `src/`.

Credit: John Brooks (X@JBrooksBSI), listed under Special Thank You in the credits roll (`src/credits_text.c`).
