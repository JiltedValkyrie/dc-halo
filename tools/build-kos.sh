#!/usr/bin/env bash
# Build KallistiOS using the toolchain. Run in MSYS2 MINGW64 (tools/build-kos.ps1 does it).
# Env in: KOS_BASE, KOS_CC_BASE (windows or msys paths)
set -euo pipefail
: "${KOS_BASE:?}" "${KOS_CC_BASE:?}"
KOS_BASE="$(cygpath -u "$KOS_BASE")"
KOS_CC_BASE="$(cygpath -u "$KOS_CC_BASE")"
cd "$KOS_BASE"
if [ ! -f environ.sh ]; then
  sed -e "s|^export KOS_BASE=.*|export KOS_BASE=\"$KOS_BASE\"|" \
      -e "s|^export KOS_CC_BASE=.*|export KOS_CC_BASE=\"$KOS_CC_BASE\"|" \
      -e 's|^#export KOS_CFLAGS="${KOS_CFLAGS} -DNDEBUG|export KOS_CFLAGS="${KOS_CFLAGS} -DNDEBUG|' \
      doc/environ.sh.sample > environ.sh
fi
set +u
. ./environ.sh
set -u
make -j"$(nproc)"
echo "KOS BUILD DONE"
