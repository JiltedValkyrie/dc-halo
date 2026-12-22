#!/usr/bin/env bash
# Pack the staged discs as two GDI images. Run by "dc-halo.sh gdi", in the container.
set -euo pipefail

OUT="$1"
PY=tools/bin/build-venv/bin/python
MKDCDISC=third_party/mkdcdisc/build/mkdcdisc
DISCS=assets_build/discs
STAGE=build/gdi/campaign
ELFS="$PWD/build/gdi/elf"

pack() {   # NAME ELF TITLE FOLDER [MKDCDISC OPTIONS...]
  local dir="$OUT/halo-dce-gdi-$1" elf="$2" title="$3" folder="$4"
  shift 4
  mkdir "$dir"
  "$MKDCDISC" -F gdi -e "$elf" -D "$folder" -n "$title" -s HALODCE001 -o "$dir/disc.gdi" "$@"
}

# Runs a command with the environment launcher.py gives its build steps.
WITH_LAUNCHER_ENV='
import subprocess, sys
sys.path.insert(0, "launcher")
import launcher
sys.exit(subprocess.call(sys.argv[1:], env=launcher.kos_env(launcher.load())))'

compile() {   # CONTENT TARGET MAKE_VARIABLE...
  local content="$1" list="" arg
  shift
  for arg in "$@" "DC_OUT=$ELFS" DISC_GATE=1; do list="$list,'$arg'"; done
  python3 -c "$WITH_LAUNCHER_ENV" pwsh -NoProfile -Command "& tools/build-game.ps1 -SkipProfileBake -Content $content -MakeArgs @(${list#,}); exit \$LASTEXITCODE"
}

# The two programs, with the switches of the three-disc set (the image name decides them).
mkdir -p "$ELFS"
compile campaign "$ELFS/halo-dce.elf" "CDI_OUT=$OUT/halo-dce-disc1.cdi"
compile multiplayer mp-elf "MP_CDI_OUT=$OUT/halo-dce-disc3-PARITYTEST.cdi"
for elf in halo-dce halo-dce-mp; do
  "$PY" tools/scrub_build_identity.py "$ELFS/$elf.elf"
done

# The campaign: every map in one folder, with release disc 1's marker. It says "one of a set", so
# MULTIPLAYER asks for the other disc; a map that is here is never asked for.
rm -rf "$STAGE"
mkdir -p "$STAGE" build/gdi/exec
cp -a --reflink=auto assets_build/disc/. "$STAGE/"
cp "$DISCS/disc1/image.bin" "$DISCS/disc1/devmode.bin" "$STAGE/"
"$PY" tools/stage_discs.py --sizes "$STAGE" | sed -n '1,2p'
"$PY" tools/verify_build_inputs.py "$STAGE"
"$PY" tools/disc_sort.py "$STAGE" build/gdi/sort.txt
"$PY" tools/mp_exec_image.py --disc "$STAGE" build/gdi/exec \
  --campaign-elf "$ELFS/halo-dce.elf" --mp-elf "$ELFS/halo-dce-mp.elf" > build/gdi/files.txt
grep -q HALO.BIN build/gdi/files.txt
if grep -q MP.BIN build/gdi/files.txt; then
  echo "make-gdi: assets_build/disc also holds multiplayer maps; build with PLAY_MODE=gdrom" >&2
  exit 1
fi
# shellcheck disable=SC2046
pack campaign "$ELFS/halo-dce.elf" "HALO DCE" "$STAGE" -S build/gdi/sort.txt $(cat build/gdi/files.txt)

# Multiplayer: release disc 3 as it was staged, with the extra files its CDI was given.
grep -q MP.BIN build/mp/exec_files.txt
"$PY" tools/verify_build_inputs.py "$DISCS/disc3"
"$PY" tools/mp_exec_image.py --disc "$DISCS/disc3" build/mp/exec --mp-elf "$ELFS/halo-dce-mp.elf"
# shellcheck disable=SC2046
pack multiplayer "$ELFS/halo-dce-mp.elf" "HALO DCE MP" "$DISCS/disc3" $(cat build/mp/exec_files.txt)
echo "GDI images written."
