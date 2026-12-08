#!/usr/bin/env bash
# kos_cc_check.sh OUTDIR name...   compile-check src/<name>.c with the image flags (kos-cc -O2, sh-elf), objects into OUTDIR (never build/); prints warnings + sh-elf-size.
# Run inside MSYS2 MINGW64 bash (Git-bash gcc lacks the MinGW DLLs): from PowerShell
#   $env:MSYSTEM="MINGW64"; $env:CHERE_INVOKING="1"; $env:LANG="C"; & C:\msys64\usr\bin\bash.exe -lc "bash tools/kos_cc_check.sh <outdir, forward slashes> hud lang </dev/null 2>&1"
# PATH order: MinGW bin first, then KOS_CC_BASE/bin (sh-elf), then KOS environ.sh (KOS_BASE / KOS_CC_BASE from config/config.local), then /usr/bin (make, sed).
# Flags = the Makefile's base line (-O2 -Wall -Wextra, SH4ZAM / SH4DOW / SH4DER includes, -ffast-math -mfsrra -mfsca); per-object extras (level.o stamps) are not added.
set +u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT" || exit 1
OUT="$1"; shift
[ -n "$OUT" ] && [ $# -gt 0 ] || { echo "usage: kos_cc_check.sh OUTDIR name..." >&2; exit 2; }
mkdir -p "$OUT"
cfg() { grep "^$1=" config/config.local | head -1 | cut -d= -f2-; }
export KOS_BASE="$(cygpath -u "$(cfg KOS_BASE)")"
export KOS_CC_BASE="$(cfg KOS_CC_BASE)"
export PATH="/mingw64/bin:$(cygpath -u "$KOS_CC_BASE")/bin:$PATH"
. "$KOS_BASE/environ.sh" >/dev/null 2>&1
export PATH="$PATH:/usr/bin:/bin"
FLAGS="-O2 -Wall -Wextra -Ithird_party/SH4DER-PVR/third_party/sh4zam/include -Ithird_party/SH4DER-PVR/third_party/kosmaths/include -ffast-math -ffp-contract=fast -mfsrra -mfsca -fno-math-errno -DSH4DOW_COLUMN_MAX=16 -Ithird_party/SH4DER-PVR/include -DDCE_PVR_FX=2 -DSHADERS_TEST=0"
for o in "$@"; do
  echo "== $o"
  nice kos-cc $FLAGS -c "src/$o.c" -o "$OUT/$o.o" > "$OUT/$o.log" 2>&1
  echo "rc=$? warnings: $(grep -c warning "$OUT/$o.log")"
  grep -E "error" "$OUT/$o.log" | head -5
  sh-elf-size "$OUT/$o.o" 2>&1 | tail -1
done
