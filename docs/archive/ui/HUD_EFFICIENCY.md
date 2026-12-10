# How the Halo HUD stays cheap on the Dreamcast

Written for dc-mass (read only). Facts are from `src/hud.c`, `src/hud_game.c`, `src/font.c`, `src/glyph_pool.c`, `src/ta_guard.c`, `docs/PERF_NOTES.md` and hardware boot logs. MEASURED = from a serial log or PERF_NOTES. Everything else is read from code and marked.

## 1. Draw calls, submit, batching

- No retained mode. The PVR redraws the whole HUD every frame; nothing is cached as a picture. The cost is kept down by what is sent, not by skipping frames.
- One quad = one 4-vertex strip (top left, top right, bottom left, bottom right; the last vertex ends the strip). A polygon header is sent once per run of quads that share a texture, not per quad: `text_draw` sends the atlas header once per string and `hud_game.c quad()` once per sprite.
- Vertices go straight into the store queues: `pvr_dr_target()` + `pvr_dr_commit()` (KOS direct render), not `pvr_prim()` of a filled struct. Text (`hud.c` text_draw, "PERF #7") and the meter pips (`hud_game.c quad_verts`) both do it. All eight words of every vertex are written, `oargb` 0. Headers still go through `pvr_prim()` (one 32-byte header per run).
- Every header and vertex of the game passes `ta_guard.c __wrap_pvr_prim` (link flag `--wrap=pvr_prim`). It refuses a command that is not a header, a vertex or a tile clip (a header nobody compiled starts with type 0 = end of list, which stops a real TA while an emulator carries on) and copies a source that is not 8-byte aligned (KOS `sq_fast_cpy` reads 8 bytes). Cost about 4 cycles a call, 0.3 KB text, RAM 0 (ESTIMATE from its own header comment).
- Meters are discrete pips (about 1,260 pips of 4 vertices on a full bar), not a stretched quad. MEASURED (PERF_NOTES Boot B/C): a full shield and health read 3.8 ms through `pvr_prim`, 1.7 ms with the shield low. Moving the pips to the store queues did NOT change the total, so the cost sits elsewhere in the pip path; that is still an open question there, not a solved one.
- MEASURED total: HUD about 3.8 to 3.9 ms a frame in the PERF_NOTES boots (with the VERBOSE serial rows on, which are part of it). The HUD is the largest single item of the "FX" bucket (4 to 5.5 ms with the HUD up, 0.2 ms with it hidden).

## 2. Redraw only on change, text, caching

- NOT done: there is no redraw-only-on-change and no pre-rendered text. Every frame re-submits every glyph quad. What is cached is the glyph artwork in VRAM, not the layout.
- Text: one 4-bit atlas per font (large and small), 16 x 20 px cells, ASCII 32..126 plus the n-tilde, 256 x 128, 4 bits a texel through a palette bank (`HUD_PAL_BANK` 29, 16 entries): 16 KB an atlas, 32 KB for the two. The PT-BR / RU language atlas is 256 x 256, 32 KB more, only those languages. `pal_sync()` reads one register per text call and rewrites the 16 entries only after a palette-format change (the sun ramp and the scenes share that register).
- Japanese: a pool of 64 glyph slots (`glyph_pool.c`), 8,192 B of VRAM at most. A glyph is uploaded (128 B) only when a line needs one that is not in a slot; slots of the current line are never evicted, a line with more glyphs than slots drops the extra and counts it.
- Integer bar widths: not used (pips are drawn, see 1). Positions are floats scaled by `hud_scale`, `hud_scale_x`, `aspect`; no snapping.
- No per-frame `printf`. The message layer (MSGDIAG) prints on a change only, never per frame, and the Hitch rows are capped at 40 (a project rule, AGENTS.md). A serial byte costs 87 microseconds at 115200 baud (1 KB = 94 ms), so a per-frame row shows in the frame time (it did: CINE WATCH ran at 8 fps).

## 3. Which PVR list, sorting, store queue

- Translucent list (`PVR_LIST_TR_POLY`), always. Text headers are built with `pvr_poly_cxt_txr(..., PVR_LIST_TR_POLY, PAL4BPP | TWIDDLED, ..., PVR_FILTER_BILINEAR)`. Not the punch-through list.
- Sorting is by reciprocal depth (z), not submission order: HUD sprites start at z 1100 and rise 0.01 a quad (`next_z`), text sits at z 2000 so a label always lands over a rectangle at z 1000 (an opaque letterbox bar hid labels at the same depth once).
- Store queues: yes, `pvr_dr_*` as in section 1 (KOS direct render). It is the fastest KOS path for small quads; there is no DMA path for the HUD.

## 4. Quads and KB of textures

- MEASURED (a30 boot log, `level.c` row): `HUD textures: 43 wanted, 0 failed, 243 KB taken` of VRAM. That row counts the HUD's sprite sheets (meters, icons, reticles, counters) and is the real number; the font atlases (32 KB) and the glyph pool (8 KB) are separate.
- Quads a frame: text counts every glyph (`hud_text_counts`, MSGDIAG row), the pips are the 1,260 above at most. A typical gameplay frame is a few hundred quads (ESTIMATE; read it from the MSGDIAG row on your build, `frame_chars`).
- Vertex budget: the TR list takes 30,000 32-byte vertices a frame (the 2 MB buffer is 1 MB a list); the world's translucent pass keeps `FX_VERTEX_RESERVE` 1,800 vertices free for cards, projectiles, tracers and particles. The HUD is drawn after the world (ESTIMATE: read from the order of the render calls, not measured) and spends from what is left.

## 5. Pitfalls we hit

- A zero-area triangle (a quad collapsed to a line) draws as a LINE on a real PVR; an emulator draws nothing. Test sprite scales of 0 and clamp.
- A header that was never compiled (all zero) starts with command type 0 = end of list and stops a real TA mid-frame while the emulator carries on. That is why every submit goes through the guard.
- An unaligned source in `sq_fast_cpy` is an address error and a silent hard lock on a console. Never cast a disc buffer or a packed struct to a wider pointer.
- Palette format is one shared register (ARGB4444 in menus and scenes, ARGB8888 in a level with the sun ramp). A 4-bit text palette written in one format reads wrong in the other; resync it when the format changes (`pal_sync`).
- TA overflow: past the vertex buffer the PVR drops polygons without a message. Spend from a counted budget (`verts_left`), and keep a reserve for the things drawn last.
- Per-frame serial rows (see 2) and per-frame `powf` in the HUD paths (hud_sensor blips, hud_layout, aim) were the cheap wins found in the HUD; both are small next to the pips.
