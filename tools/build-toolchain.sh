#!/usr/bin/env bash
# Build Dreamcast sh-elf toolchain with KallistiOS kos-chain. Run inside MSYS2 MINGW64 shell
# (tools/build-toolchain.ps1 does this for you).
# Env in:  KOS_BASE (msys path or windows path), TOOLCHAIN_PATH (optional, default /opt/toolchains/dc/sh-elf)
set -euo pipefail

: "${KOS_BASE:?KOS_BASE not set}"
KOS_BASE="$(cygpath -u "$KOS_BASE")"
TOOLCHAIN_PATH="${TOOLCHAIN_PATH:-/opt/toolchains/dc/sh-elf}"
CHAIN="$KOS_BASE/utils/kos-chain"

[ -d "$CHAIN" ] || { echo "kos-chain not found at $CHAIN"; exit 1; }

pacman -S --needed --noconfirm base-devel patch diffutils git python \
  mingw-w64-x86_64-toolchain mingw-w64-x86_64-autotools mingw-w64-x86_64-texinfo \
  mingw-w64-x86_64-libpng mingw-w64-x86_64-libjpeg-turbo mingw-w64-x86_64-libelf \
  mingw-w64-x86_64-freetype mingw-w64-x86_64-freeglut

cd "$CHAIN"
cp -n Makefile.dreamcast.cfg Makefile.cfg || true
# point install path at our variable
sed -i "s|^toolchain_path=.*|toolchain_path=${TOOLCHAIN_PATH}|" Makefile.cfg
mkdir -p "$TOOLCHAIN_PATH"

make -j"$(nproc)"

echo "DONE. KOS_CC_BASE = $(cygpath -w "$TOOLCHAIN_PATH")"
