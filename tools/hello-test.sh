#!/usr/bin/env bash
# Smoke test: compile+link src/main.c with KOS. Run in MSYS2 MINGW64. Env: KOS_BASE
set -eu
KOS_BASE="$(cygpath -u "$KOS_BASE")"
set +u
. "$KOS_BASE/environ.sh"
set -u
cd "$(dirname "$0")/.."
mkdir -p build out
kos-cc -c src/main.c -o build/main.o
kos-cc -o out/dc-halo.elf build/main.o
ls -la out/dc-halo.elf
