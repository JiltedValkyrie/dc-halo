#!/usr/bin/env bash
# Build the SH4ZAM static lib (third_party/sh4zam/build/libsh4zam.a) from the checkout's source/. Run in MSYS2 MINGW64 (MSYSTEM=MINGW64: cc1 needs its DLLs). Env: KOS_BASE.
# This is the ONLY place the lib is built: the Makefile includes the same rules (tools/sh4zam_lib.mk), so `make` rebuilds a stale lib by itself.
# The upstream CMake files are not part of the 0.10 checkout here; build_lib.mk lists the 0.10.0 sources and uses the project's own flags.
set -eu
KOS_BASE="$(cygpath -u "$KOS_BASE")"
set +u; . "$KOS_BASE/environ.sh"; set -u
cd "$(dirname "$0")/.."
make -f tools/sh4zam_lib.mk
ls -la third_party/sh4zam/build/libsh4zam.a
