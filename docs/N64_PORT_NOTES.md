# halo-64 (N64 port) notes

Source: https://github.com/JackTulli/halo-64 (CC0 code, needs own Xbox maps).
Local clone: `D:\Workspace-Claude\game-decomps\n64\halo-64` (sibling of `oot/`).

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
1. Port `decimate.py` into `tools/assets/convert_models.py` as optional LOD pass.
2. Port lightmap vertex bake + split into `tools/assets/convert_bsp.py`.
3. Cluster-based frustum culling in `src/level.c`.
4. Verify: build, run tests (collision, weapon, menu). User boots Demul.
