#!/usr/bin/env bash
# Run on the build machine (Ubuntu 24.04 userland): bash stage.sh <helper> <directory-binary> <helper-lib-dir> <out-dir>
# Packs code only: never keys, approvals or VMUs.
set -euo pipefail
helper=${1:?} directory=${2:?} libs=${3:?} out=${4:?}
root=$(cd "$(dirname "$0")/../../.." && pwd)
mkdir "$out"
cp "$root"/tools/net-relay/kit/*.service "$root"/tools/net-relay/kit/*.sh "$root"/tools/net-relay/kit/nftables.conf "$root"/tools/net-relay/kit/Caddyfile "$out"/
mkdir -p "$out"/payload/gateway "$out"/payload/relay "$out"/payload/lib
cp "$root"/tools/browser-test/gateway/{server.py,directory_catalog.py,enrollment.py,directory_proxy.py} "$out"/payload/gateway/
cp "$root"/tools/net-relay/relay.py "$out"/payload/relay/
cp "$directory" "$out"/payload/dce-directory
cp "$helper" "$out"/payload/gateway/gateway
cp -L "$libs"/libglib-2.0.so.0 "$out"/payload/lib/
patchelf --set-rpath '$ORIGIN/../lib' "$out"/payload/gateway/gateway
sha256sum "$out"/payload/dce-directory "$out"/payload/gateway/gateway > "$out"/hashes.txt
