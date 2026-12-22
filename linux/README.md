# Build on Linux

Needs podman (or docker), about 10 GB of disk for the tools, and your own Xbox Halo CE and Halo 2
discs (XISO files or extracted folders). No Wine, no root.

```sh
linux/dc-halo.sh tools                                  # once; compiles the Dreamcast GCC
linux/dc-halo.sh discs linux/iso/halo-ce.iso linux/iso/halo-2.iso   # once; a third path is the Map Pack
linux/dc-halo.sh build                                  # campaign; or: build multiplayer, build both
```

`linux/iso/` is git-ignored; discs elsewhere work too.

The image is `out/halo-dce-v<0.PP>-b<N>.cdi`. Set `DC_OUT` in `config/config.local` for another folder.

- `tools` skips what is already built, so run it again after a failure.
- `build` runs the project's own launcher (`launcher/launcher.py build`) in the container, with the
  same steps and checks as on Windows. The container replaces only MSYS2 and Windows PowerShell.
- A build needs a clean git tree under `src`, `mk`, `tools` and `import`, as on Windows.
- `JOBS=8 linux/dc-halo.sh build` limits the compile jobs. `BAKE_RESERVE_THREADS` in
  `config/config.local` sets how many threads the asset conversion leaves free.
- For three burnable CD-Rs instead of one image, set `PLAY_MODE=gdrom` in `config/config.local`.
  Before each three-disc build, move `out/halo-dce-disc*` and `assets_build/discs` away: nothing is
  overwritten. After a single image of both, also move the multiplayer map folders out of
  `assets_build/disc`.
- `linux/dc-halo.sh gdi` packs the last three-disc build as two GDI images: the whole campaign, and
  multiplayer. One GD-ROM is too small for both. Move old `out/halo-dce-gdi-*` folders away first.
- If the first build of both stops with "REFUSING TO BUILD", run it again: some maps bake before the
  files they read from a10 exist.
- `linux/dc-halo.sh shell` opens a shell in the container.
