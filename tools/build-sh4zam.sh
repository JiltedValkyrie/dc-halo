#!/usr/bin/env bash
# Build the SH4ZAM static lib (build/sh4zam/libsh4zam.a) from the source/ of SH4DER-PVR's SH4ZAM submodule (third_party/SH4DER-PVR/third_party/sh4zam). Run in MSYS2 MINGW64 (MSYSTEM=MINGW64: cc1 needs its DLLs). Env: KOS_BASE.
# This is the ONLY place the lib is built: the Makefile includes the same rules (tools/sh4zam_lib.mk), so `make` rebuilds a stale lib by itself.
# The upstream CMake files are not used here; tools/sh4zam_lib.mk lists the pinned commit's sources and uses the project's own flags.
set -eu
KOS_BASE="$(cygpath -u "$KOS_BASE")"
set +u; . "$KOS_BASE/environ.sh"; set -u
cd "$(dirname "$0")/.."
make -f tools/sh4zam_lib.mk
ls -la build/sh4zam/libsh4zam.a
