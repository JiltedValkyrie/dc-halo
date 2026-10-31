# halo-64 (N64 port) notes

Source: https://github.com/JackTulli/halo-64 (CC0 code, needs own Xbox maps).
Local clone: `<Halo 64 checkout>` (sibling of `oot/`).

## Verdict
Geometry is NOT hand-made low-poly. BSP triangles kept as-is (Wizard: 2,972 tris,
~3.6-5k after lightmap splits). Halo MP maps already small. Real value is the
model simplifier and the vertex-light bake.

## Useful bits
- `tools/n64/decimate.py` (233 lines): quadric edge-collapse for skinned models
  (first-person models are 1,000-2,300 tris). Locks open edges, node seams,
  UV seams; refuses >60 deg folds; `max_deviation` keeps shape; optional `cross_nodes`
  (breaks fingers on FP hands - do not use there).
- `tools/n64/level.py`: BSP -> batches by material then BSP cluster (cluster frustum
  culling), batch <= 64 verts, dedupe verts, strips, vertex colour baked from
  lightmap (texel+half average, skip fill padding), lightmap-driven triangle
  splitting (shared midpoints, no cracks), level textures doubled for half-intensity
  lightmaps.
- Textures: CI4, 64px max, mips; team colour by splitting 16-colour palette
  (0-7 fixed, 8-15 swapped); weapon 512x512 atlas cut to 64x64 windows.
- Memory: LRU stream models (256 KB) and textures (192 KB) from media on first draw.
- Perf: no particles/contrails/widgets, skip updates for parked vehicles, plants, far AI.
- `tools/n64/models.py`, `bitmaps.py`, `walk.py`, `xboxmap.py`: Xbox map readers.

## Plan for DC Halo
halo-64 informs optimisation only; OpenCE stays authoritative for behaviour ([../AGENTS.md](../../../AGENTS.md)).
1. Done: `tools/assets/decimate.py`, used by `convert_models.py --decimate RATIO [--max-deviation D]` (optional).
2. Done: `tools/assets/convert_bsp.py` bakes the lightmap to vertex colour, builds halo-64 style strips and ports the lightmap-driven
   triangle split (`LightSplitter`: edge > 4 texels whose lightmap middle differs from its ends' average by > 0.1, depth 2, per-edge
   decisions so no cracks; padding texels skipped when deciding). `--split-depth N` (0 = off). Costs triangles: open ground grows little
   (a10g 57.5k -> 67.2k, a50_exterior 17.1k -> 18.1k, d20_exterior 21.3k -> 21.8k), lit interiors 40-70% (x10hangar 17.2k -> 25.8k,
   a50_muster 41.8k -> 71.8k, d20_hangar 49.8k -> 76.7k, c10_interiord 31.3k -> 49.4k; `split a->b` in convert_bsp's output, all maps
   run 2026-10-16). PVR frame cost not profiled yet: if the hitch log ([docs/archive/build/PROFILING.md](../build/PROFILING.md)) blames an interior, add a per-BSP
   depth table beside `BSP_RATIO` (depth 1 there) rather than lowering the default. Vertex colours themselves still use the
   bilinear bake, not halo-64's padding-skipping sampler. Tooling only, no runtime change (DCBS stays version 4).
3. Done: cluster culling in `src/level.c` (BSP PVS, chunk cluster homes, portal rectangles; see [docs/archive/graphics/CULLING.md](../graphics/CULLING.md)).
