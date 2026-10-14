#!/usr/bin/env bash
# Build Halo: DCE inside MSYS2 MINGW64 with KOS env. Args passed to make (default: disc).
# Env in: KOS_BASE (+ optional DC_OUT)
set -eu
KOS_BASE="$(cygpath -u "$KOS_BASE")"
[ -n "${DC_OUT:-}" ] && DC_OUT="$(cygpath -u "$DC_OUT")" && export DC_OUT
set +u
. "$KOS_BASE/environ.sh"
set -u
cd "$(dirname "$0")/.."
make "${@:-disc}"
