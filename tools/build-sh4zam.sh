#!/usr/bin/env bash
# Build SH4ZAM static lib (third_party/sh4zam). Run in MSYS2 MINGW64. Env: KOS_BASE
set -eu
KOS_BASE="$(cygpath -u "$KOS_BASE")"
set +u; . "$KOS_BASE/environ.sh"; set -u
export CMAKE_GENERATOR="Unix Makefiles"
rm -rf "$(dirname "$0")/../third_party/sh4zam/build"
cd "$(dirname "$0")/../third_party/sh4zam"
kos-cmake -S . -B build -DSHZ_ENABLE_TESTS=off -DSHZ_BACKEND=SH4
make -C build sh4zam
ls -la build/libsh4zam.a
