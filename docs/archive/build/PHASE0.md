# Phase 0 result: can OpenCE game source compile for SH4?

Method: `tools/phase0-compile.sh` runs `sh-elf-gcc -fsyntax-only` (KOS flags, `-std=gnu89 -fms-extensions
-fshort-wchar`) on every OpenCE `source/**/*.c` named in OpenCE `port/linux/port.json`.
Needs `HALO_DECOMP` (OpenCE checkout) and `KOS_BASE`. Results go to `build/phase0/` (git-ignored).

## Result
435 game files. **429 pass the syntax check, 6 fail (25 errors).** Struct size/offset asserts pass in
429 files, so the 32-bit data layout of the game matches SH4. This is syntax only: no link, no run.

## What it took
`port/dreamcast/include/halo_dc_prefix.h` + `wchar.h` (our own, OpenCE untouched):
- MSVC keywords stubbed (`__int64`, `__cdecl`, `__declspec`, `__try`...).
- `__inline` mapped to GNU inline; COMDAT behaviour comes from OpenCE's generated
  `halo_msvc_semantics.h` (their `tools/linux_msvc_semantics.py`, run by the survey).
- `-D__STRICT_ANSI__` keeps newlib POSIX names from colliding with game names.
- newlib `wint_t` kept (not 16-bit) to avoid a type clash.

## Remaining (6 files)
| File | Problem |
| --- | --- |
| `memory/byte_swapping.c` | MSVC `ui64` literal suffix |
| `interface/ui_widget.c` | `#pragma weak` on `static` inline functions (GCC rejects) |
| `rasterizer/rasterizer_frame_statistics.c`, `cache/cache_files_decompress_windows.c` | size asserts (x86 double/int64 alignment) |
| `game/game_engine.c`, `ui_widget.c` | incomplete type (Winsock stand-in) |
| `bungie_net/.../transport_endpoint_set_winsock.c` | Winsock fd_set size |

## Next hurdles (not pursued)
The game is built as a DC-native engine in `src/` that follows OpenCE behaviour instead (see [docs/archive/reference/DESIGN.md](../reference/DESIGN.md));
this survey and the prefix headers stay as reference.

1. Platform layer: OpenCE `port/linux/src` (D3D8 on GL, DirectSound, XInput, files, threads, memory) must be
   replaced by a KOS layer (GLdc + AICA + Maple + CD). This is most of the work.
2. Link: game uses x86 inline asm / MSVC intrinsics in places not seen by syntax check.
3. RAM: 16 MB vs 64 MB Xbox. Tag cache, textures, models need heavy cuts.
4. Speed: SH4 200 MHz. SH4ZAM for math/memcpy.
5. Drop: networking, bink video, Custom Edition, editor, saved films.
