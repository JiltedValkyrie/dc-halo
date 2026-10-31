#!/usr/bin/env bash
# FIELD OPS hardware probe (docs/archive/feature/VMU_MINIGAME.md section 7, P0): builds ONE test image, unnumbered, for the user's own Dreamcast.
# Usage: build_fieldops_probe.sh <out dir> <name>   -> <out dir>/<name>.elf and <name>.cdi. An existing file is never overwritten.
# Needs KOS_BASE (KallistiOS checkout) and mkdcdisc; build_fieldops_probe.ps1 sets them from config\config.local.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
to_posix() { cygpath -u "$1" 2>/dev/null || printf '%s\n' "$1"; }
to_win() { cygpath -w "$1" 2>/dev/null || printf '%s\n' "$1"; }

outdir=$(to_posix "${1:?usage: build_fieldops_probe.sh OUT_DIR NAME}")
name=${2:-fieldops-test-1}
KOS_BASE=$(to_posix "${KOS_BASE:?KOS_BASE not set}")
MKDCDISC=$(to_posix "${MKDCDISC:-$root/third_party/mkdcdisc/build/mkdcdisc.exe}")
mkdir -p "$outdir"
elf="$outdir/$name.elf"
cdi="$outdir/$name.cdi"
tmp="$outdir/$name.tmp.cdi"
for f in "$elf" "$cdi" "$tmp"; do
    if [ -e "$f" ]; then echo "$f exists: name another image (an image is never overwritten)"; exit 1; fi
done
# a failed run leaves its partial tmp file: it is reported, never deleted by the script (AGENTS.md: nothing is permanently deleted)
trap 'rc=$?; if [ "$rc" -ne 0 ] && [ -e "$tmp" ]; then echo "build failed: $tmp is left behind; send it to the Recycle Bin by hand"; fi' EXIT

. "$KOS_BASE/environ.sh" >/dev/null 2>&1
# the login shell rebuilds PATH, so the MinGW bin (libwinpthread-1.dll for the SH-4 gcc) and the KOS wrappers are put first here
PATH="/mingw64/bin:$KOS_BASE/utils/build_wrappers:$PATH"
export PATH
# FIELDOPS_EXTRA_CFLAGS: the test-3 build adds -DFIELDOPS_HER_IDENT=1 (her identity from HALOPOST); unset = the test-1 probe
kos-cc -O2 -Wall -Wextra -I "$root/src" ${FIELDOPS_EXTRA_CFLAGS:-} -o "$elf" "$here/fieldops_probe.c"
"$MKDCDISC" -e "$(to_win "$elf")" -o "$(to_win "$tmp")" -n "FIELDOPS TEST" -s "HALOFOPS01"
mv -n "$tmp" "$cdi"
if [ -e "$tmp" ]; then echo "mv refused: $tmp left behind (the name was taken)"; exit 1; fi
echo "built $cdi"
sh-elf-size "$elf" 2>/dev/null || true
