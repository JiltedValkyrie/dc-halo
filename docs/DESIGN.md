# Halo: Dreamcast Evolved (Halo: DCE) - Design

## Decomp choice
- halo-re/halo: only real Xbox Halo CE decomp. ~7% code / ~37% data matched (decomp.dev, per
  third-party report; verify). Dormant since Oct 2023. Reference only (formats, logic, scripts).
- halo-ce-universal forks: x86 32-bit, OpenGL, SDL3, patch-into-original-binary style. Not SH4-usable.
- OpenSauce/OpenCE style = PC Custom Edition modding, not source decomp.
- Decision: DC-native engine + converter. Re-check at Phase 0 gate.

## Hardware budget
16MB RAM, 8MB VRAM, 2MB sound RAM, SH4 200MHz, PowerVR2 (no real shaders, tile-based, VQ textures).

## Sacrifices (planned)
Textures 64-128px VQ; mesh decimation; baked/no dynamic lighting; short draw distance + fog;
30 (or 20) fps; mono ADPCM audio streamed from CD; reduced AI/enemy counts; hsc script subset;
cutscenes as in-engine reduced or stripped-down.

## Layout
launcher/ (paths, build, run) | config/ | src/ (KOS engine) | tools/ (disc+map converter) |
docs/ | third_party/halo-re (optional reference, git-ignored)

## Phases
See plan: 0 recon, 1 scaffold, 2 asset pipeline, 3 engine, 4 controls, 5 game flow,
6 settings, 7 test on Demul then real hardware.
