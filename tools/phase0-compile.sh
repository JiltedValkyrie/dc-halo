#!/usr/bin/env bash
# Phase 0 compile survey. Run in MSYS2 MINGW64. Env: KOS_BASE, HALO_DECOMP
set -eu
KOS_BASE="$(cygpath -u "$KOS_BASE")"
HALO_DECOMP="$(cygpath -m "$HALO_DECOMP")"; export HALO_DECOMP
set +u; . "$KOS_BASE/environ.sh"; set -u
cd "$(dirname "$0")/.."
export SH4ZAM_INC="$(cygpath -m "$PWD")/third_party/SH4DER-PVR/third_party/sh4zam/include"
export KOS_CC KOS_CFLAGS
python tools/phase0_compile.py
