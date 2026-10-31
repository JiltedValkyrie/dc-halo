# Halo: Dreamcast Evolved (Halo: DCE) - Design

## Decomp choice
- OpenCE (OpenCommunityEdition/OpenCE, Xbox Halo CE decomp, checkout path in `HALO_DECOMP`) is the authoritative
  reference for game behaviour, formats and scripts. Rules: [../AGENTS.md](../../../AGENTS.md).
- [docs/archive/build/PHASE0.md](../build/PHASE0.md) checked whether OpenCE source compiles for SH4 (syntax only). The game runs on a DC-native
  KallistiOS engine in `src/` that follows OpenCE function by function and records each Dreamcast departure in the docs.
- halo-re/halo and halo-ce-universal forks are not used. halo-64 may inform optimisation only ([docs/archive/reference/N64_PORT_NOTES.md](N64_PORT_NOTES.md)).

## Hardware budget
16MB RAM, 8MB VRAM, 2MB sound RAM, SH4 200MHz, PowerVR2 (no real shaders, tile-based, VQ textures).

## Sacrifices (planned)
Textures 64-128px VQ; mesh decimation; baked/no dynamic lighting; short draw distance + fog;
30 (or 20) fps; ADPCM audio streamed from CD; reduced AI/enemy counts; hsc script subset;
cutscenes as in-engine reduced or stripped-down.

## Layout
launcher/ (paths, build, run) | config/ | src/ (KOS engine) | tools/assets, tools/audio (disc+map converters) |
tools/mapeditor (dce-map-editor, PC only) | port/dreamcast (Phase 0 prefix headers) | tests/ | docs/ |
third_party/sh4zam (math)

## Phases
Status and milestones: [ROADMAP.md](../../ROADMAP.md).
