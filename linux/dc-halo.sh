#!/usr/bin/env bash
# Build Halo: DCE on Linux, in a podman (or docker) container. See linux/README.md.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CONFIG="$ROOT/config/config.local"
KOS="$ROOT/third_party/KallistiOS"
TOOLCHAIN="$ROOT/tools/bin/sh-elf"
MKDCDISC="$ROOT/third_party/mkdcdisc"
IMAGE=dc-halo-build
LOG="$ROOT/build/linux-build.log"
DISCS_BUILT="$ROOT/build/linux-discs-built"   # the commit of the last complete three-disc build
BUILD_CONTAINER="dc-halo-build-$(printf %s "$ROOT" | cksum | cut -d" " -f1)"
ENGINE="${ENGINE:-$(command -v podman || command -v docker || true)}"
DISC_KEYS=(HALO_XISO HALO2_XISO HALO2_MMP_XISO)

die() { echo "dc-halo.sh: $*" >&2; exit 1; }

config_get() {
  [ -f "$CONFIG" ] || return 0
  sed -n "s/^$1=//p" "$CONFIG" | tail -n 1
}

config_set() {
  local kept=""
  [ -f "$CONFIG" ] && kept="$(grep -v "^$1=" "$CONFIG" || true)"
  { [ -z "$kept" ] || printf '%s\n' "$kept"; printf '%s=%s\n' "$1" "$2"; } > "$CONFIG.new"
  mv "$CONFIG.new" "$CONFIG"
}

# Run a command in the container: the repository at its own path, each disc read-only.
in_container() {
  local path="$TOOLCHAIN/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin"
  local args=(run --rm --init --security-opt label=disable -w "$ROOT"
              --mount "type=bind,src=$ROOT,dst=$ROOT"
              -e "PATH=$path" -e "DCE_PATH=$path" -e "TOOLCHAIN_PATH=$TOOLCHAIN"
              -e "KOS_BASE=$KOS" -e "KOS_CC_BASE=$TOOLCHAIN"
              -e "PYTHONPATH=$ROOT/linux/pylib")
  case "$(basename "$ENGINE")" in
    podman) args+=(--userns=keep-id) ;;
    *) args+=(--user "$(id -u):$(id -g)") ;;
  esac
  [ -t 0 ] && [ -t 1 ] && args+=(-it)
  local key value out
  for key in "${DISC_KEYS[@]}"; do
    value="$(config_get "$key")"
    [ -z "$value" ] || args+=(--mount "type=bind,src=$value,dst=$value,ro")
  done
  out="$(config_get DC_OUT)"
  case "$out" in
    ""|"$ROOT"|"$ROOT"/*) ;;
    *) mkdir -p "$out"; args+=(--mount "type=bind,src=$out,dst=$out") ;;
  esac
  [ -z "${CONTAINER_NAME:-}" ] || args+=(--name "$CONTAINER_NAME")
  [ -z "${JOBS:-}" ] || args+=(-e "MAKEFLAGS=-j$JOBS")
  "$ENGINE" "${args[@]}" "$IMAGE" "$@"
}

fetch() { in_container pwsh -NoProfile -File tools/setup-repos.ps1 -Only "$1"; }

cmd_tools() {
  "$ENGINE" build -t "$IMAGE" - < "$ROOT/linux/Containerfile"   # no build context: discs may be in linux/
  [ -d "$KOS" ] || fetch KallistiOS
  [ -d "$MKDCDISC" ] || fetch mkdcdisc
  [ -x "$TOOLCHAIN/bin/sh-elf-g++" ] || in_container bash tools/build-toolchain.sh
  [ -f "$KOS/lib/dreamcast/libkallisti.a" ] || in_container bash tools/build-kos.sh
  # The converters look for the Windows file name.
  ln -sf wav2adpcm "$KOS/utils/wav2adpcm/wav2adpcm.exe"
  if [ ! -x "$MKDCDISC/build/mkdcdisc" ]; then
    in_container bash -c 'cd "$1" && meson setup build && ninja -C build' _ "$MKDCDISC"
  fi
  ln -sf mkdcdisc "$MKDCDISC/build/mkdcdisc.exe"
  in_container python3 tools/fresh_deps.py --ensure --content both
  in_container python3 tools/setup_build_venv.py
  echo "Build tools ready."
}

cmd_discs() {
  [ $# -ge 2 ] || die "usage: dc-halo.sh discs HALO_CE HALO_2 [HALO_2_MAP_PACK]"
  local n=0 disc
  for disc in "$@"; do
    [ -e "$disc" ] || die "not found: $disc"
    config_set "${DISC_KEYS[$n]}" "$(realpath "$disc")"
    n=$((n + 1))
  done
  config_set KOS_BASE "$KOS"
  config_set KOS_CC_BASE "$TOOLCHAIN"
  [ -n "$(config_get PLAY_MODE)" ] || config_set PLAY_MODE build
  [ -n "$(config_get DC_OUT)" ] || config_set DC_OUT "$ROOT/out"
  echo "Saved in $CONFIG"
}

# The build's locks name process IDs, and those repeat from one container to the next, so a killed
# build's locks would look live. The container name is what keeps a second build out.
clear_stale_locks() {
  if "$ENGINE" container inspect "$BUILD_CONTAINER" >/dev/null 2>&1; then
    die "a build is already running (container $BUILD_CONTAINER)"
  fi
  rm -f "$ROOT/build/build.lock" "$ROOT"/build/chunk_slots/slot*
}

# Move the paths that exist into a new dated folder. Nothing is deleted.
put_aside() {   # FOLDER PATH...
  local dest path
  dest="$1/old-$(date +%F-%H%M%S)"
  while [ -e "$dest" ]; do dest="${dest}b"; done
  shift
  for path in "$@"; do
    [ -e "$path" ] || continue
    mkdir -p "$dest"
    mv "$path" "$dest/"
    echo "Moved $path to $dest/"
  done
}

out_dir() {
  local out
  out="$(config_get DC_OUT)"
  echo "${out:-$ROOT/out}"
}

# The build logs its images in docs/BUILDS.md and refuses a name that is already there, so a second
# build would stop. The rows made here move to builds.md beside the images; other edits stay.
keep_rows() {
  local git=(git -C "$ROOT") lines
  lines="$("${git[@]}" diff --no-ext-diff --no-color -U0 -- docs/BUILDS.md | sed '1,/^@@/d; /^@@/d; /^\\/d')"
  [ -n "$lines" ] || return 0
  if grep -qv '^+| ' <<< "$lines"; then
    echo "docs/BUILDS.md has other edits: left as it is"
    return 0
  fi
  mkdir -p "$(out_dir)"
  sed 's/^+//' <<< "$lines" >> "$(out_dir)/builds.md"
  "${git[@]}" checkout -q -- docs/BUILDS.md
}

# Make room for the next single image: its name depends only on the version. The launcher leaves
# -PARITYTEST out of some names, so both spellings are moved.
clear_for_image() {   # CONTENT
  local name plain
  keep_rows
  name="$(in_container python3 tools/build_number.py name --content "$1" | tr -d '\r')"
  name="${name%.cdi}"
  plain="${name%-PARITYTEST}"
  local paths=("$(out_dir)/$name.cdi" "$(out_dir)/$name.sort.txt")
  [ "$plain" = "$name" ] || paths+=("$(out_dir)/$plain.cdi" "$(out_dir)/$plain.sort.txt")
  put_aside "$(out_dir)" "${paths[@]}"
}

run_launcher() {
  clear_stale_locks
  mkdir -p "$ROOT/build"
  local result=0
  CONTAINER_NAME="$BUILD_CONTAINER" in_container python3 -u launcher/launcher.py build 2>&1 | tee "$LOG" || result=$?
  keep_rows
  return "$result"
}

# On a first build some maps are converted before the files they read from another map exist, and the
# final check refuses them. A second run converts those maps again.
build_with_retry() {   # COMMAND to run before each try
  "$@"
  run_launcher && return
  grep -q "REFUSING TO BUILD" "$LOG" || die "the build stopped; the log is $LOG"
  echo "Some maps are out of date after the first pass. Building again."
  "$@"
  run_launcher || die "the build stopped; the log is $LOG"
}

check_ready() {
  [ -n "$(config_get HALO2_XISO)" ] || die "no discs set: run 'dc-halo.sh discs' first"
  [ -x "$MKDCDISC/build/mkdcdisc" ] || die "build tools missing: run 'dc-halo.sh tools' first"
  local reserve
  reserve="$(config_get BAKE_RESERVE_THREADS)"
  JOBS="${JOBS:-$(( $(nproc) > ${reserve:-2} ? $(nproc) - ${reserve:-2} : 1 ))}"
}

clear_for_single() {
  local content
  content="$(config_get BUILD_CONTENT)"
  clear_for_image "${content:-campaign}"
  put_aside "$ROOT/build" "$ROOT/assets_build/disc_mp"
}

# One image.
cmd_build() {
  case "${1:-}" in
    "") ;;
    campaign|multiplayer|both) config_set BUILD_CONTENT "$1" ;;
    *) die "usage: dc-halo.sh build [campaign|multiplayer|both]" ;;
  esac
  check_ready
  [ "$(config_get PLAY_MODE)" != gdrom ] || config_set PLAY_MODE build
  rm -f "$DISCS_BUILT"
  build_with_retry clear_for_single
}

# What the three-disc build does not overwrite, and the multiplayer maps a single image of both left in
# the campaign's folder.
clear_for_discs() {
  local file maps=()
  clear_for_image campaign   # the launcher makes this image before it splits the campaign
  for file in "$ROOT"/assets_build/disc/*/mpgame.bin; do maps+=("$(dirname "$file")"); done
  put_aside "$ROOT/build" "$ROOT/assets_build/discs" "${maps[@]}"
  put_aside "$(out_dir)" "$(out_dir)"/halo-dce-disc[123]*
}

# Three CD-R images: the campaign on discs 1 and 2, multiplayer on disc 3.
cmd_cdi() {
  check_ready
  if [ ! -f "$ROOT/assets_build/disc/a10/map.bin" ]; then   # the launcher splits a campaign that is already built
    cmd_build campaign
  fi
  config_set PLAY_MODE gdrom
  config_set BUILD_CONTENT both
  rm -f "$DISCS_BUILT"
  build_with_retry clear_for_discs
  git -C "$ROOT" rev-parse HEAD > "$DISCS_BUILT"
  echo "Ready to burn:"
  ls "$(out_dir)"/halo-dce-disc[123]*.cdi
}

# Two GDI images, packed from the three-disc build: the whole campaign, and multiplayer.
cmd_gdi() {
  local out
  check_ready
  out="$(out_dir)"
  if [ "$(cat "$DISCS_BUILT" 2>/dev/null)" != "$(git -C "$ROOT" rev-parse HEAD)" ] ||
     [ ! -d "$ROOT/assets_build/discs/disc3" ]; then
    cmd_cdi
  fi
  put_aside "$out" "$out/halo-dce-gdi-campaign" "$out/halo-dce-gdi-multiplayer"
  config_set PLAY_MODE gdrom
  clear_stale_locks
  CONTAINER_NAME="$BUILD_CONTAINER" in_container bash linux/make-gdi.sh "$out"
}

[ -n "$ENGINE" ] || die "podman or docker is needed"
command="${1:-}"
[ $# -eq 0 ] || shift
case "$command" in
  tools) cmd_tools ;;
  discs) cmd_discs "$@" ;;
  build) cmd_build "$@" ;;
  cdi) cmd_cdi ;;
  gdi) cmd_gdi ;;
  shell) in_container "${@:-bash}" ;;
  *) echo "usage: dc-halo.sh tools | discs HALO_CE HALO_2 [MAP_PACK] | build [campaign|multiplayer|both] | cdi | gdi | shell [COMMAND...]" >&2
     exit 2 ;;
esac
