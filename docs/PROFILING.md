# On-screen profiling (level viewer)

Stats box top-left (fly mode: hold right trigger + D-pad left toggles it). Seven-segment digits, no labels.
Rows, top to bottom:

| Row | Left | Right |
|---|---|---|
| 1 | fps | red square = walk off / green = walk |
| 2 | triangles submitted this frame | |
| 3 | clusters drawn | brightness x10 |
| bar | AICA RAM used by sfx | |
| 4 | CPU submit ms (scene_begin to last list end) | GPU wait ms (`pvr_wait_ready`); red block = a list ran out of vertex budget at least once (geometry dropped); yellow block = LOD pressure on (non-hero objects forced to far LOD, `LOD_PRESSURE_*` in level.c) |
| 5 | free VRAM in KB (`pvr_mem_available`) | |
| 6 | chunks drawn this frame | worst frame ms in the last 0.5 s |
| bar | peak triangles since level load (full bar = 60k) | |
| 7 | textures uploaded so far (total) | failed uploads (red if > 0); upload ms spent this frame (a stall) |
| 8 (small) | world pos x | y, z (camera position in world units, one decimal; minus = bar) |

Read: submit ms high = CPU bound (culling, transform in `draw_chunk`). Wait ms high = GPU bound. Failed uploads > 0 =
VRAM full; textures stay missing until reload (no eviction yet). Upload ms > 0 while walking = streaming hitch.

Use: a10a, a10f, a10g (biggest levels). Note numbers for start spot, a long corridor, and the biggest room.
