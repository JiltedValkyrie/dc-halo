#!/usr/bin/env bash
# Build Halo: DCE inside MSYS2 MINGW64 with KOS env. Args passed to make (default: disc).
# Env in: KOS_BASE (+ optional DC_OUT, CDI_OUT, PYTHON, PROFILE_BAKED, OPENCE_SOURCE: the MP ELF needs it). CDI_OUT defaults to $DC_OUT/halo-dce-v<NN>-b<N>.cdi (the next numbered name).
# PYTHON must be a WINDOWS python (numpy + Pillow) for the pinned-profile bake; MSYS2's python has neither.
# build-game.ps1 bakes first and sets PROFILE_BAKED=1; run directly, make bakes with $PYTHON itself.
set -eu
export VERIFY_KOS_BASE="$KOS_BASE"   # the Windows spelling the bake saw (bake_reuse hashes it): the recipes' verify_build_inputs step gets it back, else the gate sees the MSYS spelling and calls every map stale
KOS_BASE="$(cygpath -u "$KOS_BASE")"
[ -n "${DC_OUT:-}" ] && DC_OUT="$(cygpath -u "$DC_OUT")" && export DC_OUT
[ -n "${PYTHON:-}" ] && PYTHON="$(cygpath -u "$PYTHON")" && export PYTHON
[ -n "${VERIFY_PYTHON:-}" ] && VERIFY_PYTHON="$(cygpath -u "$VERIFY_PYTHON")" && export VERIFY_PYTHON   # PF-3: the gate's Windows Python (numpy), for the recipes' verify_build_inputs step only
# Mixed form (C:/...): read by a Windows python and by git, and safe in make's double quotes.
[ -n "${OPENCE_SOURCE:-}" ] && OPENCE_SOURCE="$(cygpath -m "$OPENCE_SOURCE")" && export OPENCE_SOURCE
# Default output is the next numbered image next to the ELF (DC_OUT): halo-dce-v<NN>-b<N>.cdi, the name tools/build_number.py prints.
if [ -n "${CDI_OUT:-}" ]; then CDI_OUT="$(cygpath -u "$CDI_OUT")"; else CDI_OUT="${DC_OUT:-out}/$("${PYTHON:-python}" "$(dirname "$0")/build_number.py" name)"; fi
export CDI_OUT
set +u
. "$KOS_BASE/environ.sh"
set -u
cd "$(dirname "$0")/.."
make "${@:-disc}"
