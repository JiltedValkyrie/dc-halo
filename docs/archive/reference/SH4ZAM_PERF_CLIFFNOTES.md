# Halo: DCE perf cliff notes for SH4ZAM

For Falco Girgis (SH4ZAM). Short version of docs/PERF_NOTES.md: where the frame goes, what SH4ZAM already does for us, and where a new routine would pay. Numbers are from serial-log boots of October 2026 builds (sections of PERF_NOTES.md named below); later builds moved some of them, so read them as the shape of the cost, not the current frame.

## The one-line picture

The Dreamcast has no vertex shader, so every world and character vertex runs through the SH-4. The game is CPU bound on vertices; the PVR sits mostly idle. On Xbox, Halo did that work on the NV2A and its own CPU maths is plain scalar x87 (OpenCE: no SSE intrinsics, no inline asm, `math/real_math.c` only sets the x87 control word).

## Where the frame goes

| Cost | Size | Source (PERF_NOTES.md) |
|---|---|---|
| Character / model vertices | 2.0-3.2 µs a vertex; 24-actor bridge cutscene 42-50 ms of an 80 ms frame | "Boot C results", "Boot D results" |
| ...of which the per-vertex loop | 75% of model time, about 1.8 µs a vertex: skin, two-node blend, lighting, outcode, projection, colour pack in one body, no single hotspot | "Boot E" |
| World (BSP) vertices | about 1.0-1.7 µs a vertex; a50's exterior submits up to about 13,000 | "DYNAMIC draw distance: per-map ceiling" |
| Collision + physics | 23.9 ms (29% of the frame) on a50 at 12 fps; split not yet measured (walk, AI probes, sight traces, projectiles) | "a50 Collision + physics 24 ms" |
| First-person arms + gun | 4.2-4.4 ms for 1,956 vertices | "Boot C results" |
| HUD meter pips | 0.8-3.8 ms, scales with lit pips | "Boot D results" |
| AI, actors | 0.3 ms each in a firefight | re-rank after Boot B |

Vertex count is the budget. Anything that makes one vertex cheaper pays on every map.

## What SH4ZAM already does here

- About 4,700 source lines in src/ use SH4ZAM (`shz_`, rough count, 2026-11-12). Hand-written maths only where SH4ZAM has no routine, and each such place says so in a comment.
- Skinning: part vertices are pre-sorted by (node 0, node 1), node 0 stays in XMTRX (`shz_xmtrx_load_3x4`, `shz_xmtrx_transform_point3`), node 1 is taken with three `shz_vec4_dot`, then blended by weight (src/level.c `part_vertices`, `draw_part`).
- BSP: prefetch and `shz_dcache_alloc_line` on the vertex records were part of a 35% cut in BSP cost a vertex (about 1.7 µs to 0.86-1.5).
- Collision mover: a port of OpenCE's on `shz_inv_sqrtf` roots; agrees with the Xbox x87 maths to about 1e-6.

## Where a new routine would pay, most first (Senior and Parity agree, 2026-11-12)

1. **One batch routine for skinned character vertices** (the hottest loop, src/level.c `part_vertices`, the body around lines 12204-12263). Input: a run of vertices that share node 0 (they are pre-sorted, so XMTRX stays loaded). Per vertex: 3x4 transform, an optional blend with a second 3x4 (node 1, by weight), outcode, 1/z by FSRRA, screen scale and offset, ARGB pack; out: 32 B records written with movca. Today these are separate steps per vertex with frustum constants spilled to the stack (Boot E disassembly). The two-node blend alone is a small share (it runs only when weight < 0.999 and node 1 differs from node 0): the win is the whole loop as one batch.
2. **The same batch for world (BSP) vertices**: transform + outcode + project, no skin. 1.0-1.7 µs a vertex, up to about 13,000 a frame on a50's exterior.
3. **Batched skeleton build**: quaternion + translation + uniform scale per node -> 3x4, composed with the parent, for a whole skeleton (20-60 nodes) in one call, per actor. Halo's matrices are 4x3 with one uniform scale (13 floats), not 4x4. Smaller: per node, not per vertex.
4. **Collision helpers**: segment-segment closest distance (src/gameplay.c), ray-triangle (src/body_mesh.h, Moller-Trumbore on shz crosses). The collision phase is 24 ms on a50, but which part of it dominates is not measured yet: worth asking only after a split boot (PHYSDIAG). Fewer traces may beat faster maths there.
5. **Low: int16 -> float dequantise** (src/bsp_vpack.h `bsp_unpack`, hand loop). It already prefetches and allocates cache lines; it is memory bound, little for maths to win.

6. **Packed RGB565 helpers (new, #308, Cortana):** SH4ZAM has no packed RGB565 operation (its vectors and matrices are float), so the one place Halo needs one is a hand loop: src/pvr_fx.c `smooth_grid`, a 3 x 3 tent (1 2 1 / 2 4 2 / 1 2 1, over 16) over the 80 x 60 RGB565 grid that feeds the bloom map. It averages two pixels per 32-bit word with `(a & b) + (((a ^ b) & 0xF7DEF7DE) >> 1)` (floor, no channel bleeds into the next), the tent being average(average(left, right), centre) across, then down; the word type is SH4ZAM's `shz_alias_uint32_t`. About 2,400 words a pass, about 20 operations a word, an ESTIMATE of 0.3-0.6 ms a frame (not run on hardware yet); RAM 0, VRAM 0. A routine that took a pointer, a width and a height and did the RGB565 average or the tent in place would let Halo drop the loop; the SH-4 has no integer SIMD, so the gain is the shared, tested code rather than speed. Low priority.

Not worth his time for speed: cheap 4x3 inverse, plane transform, billboards (a few hundred calls a frame at most), and the SH4DER frame read (1.44 ms, 2026-11-12): that is uncached video-memory latency, not maths.

No per-vertex boot numbers newer than October 2026 exist in PERF_NOTES.md; the figures above are those.

## Place to start

src/level.c `part_vertices` (around line 12184; the forced-inline skinned loop of `draw_part`) with docs/PERF_NOTES.md "Model vertex loop and BSP facing chunks (2026-10-19)" and "Boot E". One routine that takes a run of vertices sharing node 0 and writes projected, packed PVR vertices would hit the 75% share directly, and the same routine without the skin covers the world.
