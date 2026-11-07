#!/usr/bin/env bash
# Run on the build machine (Ubuntu 24.04 userland): bash stage.sh <helper> <directory-binary> <out-dir>
# Packs code only: never keys, approvals or VMUs.
# <directory-binary> comes from the separate directory server repository: go build ./cmd/dce-directory
set -euo pipefail
helper=${1:?} directory=${2:?} out=${3:?}
root=$(cd "$(dirname "$0")/../../.." && pwd)
mkdir "$out"
cp "$root"/tools/net-relay/kit/*.service "$root"/tools/net-relay/kit/*.sh "$root"/tools/net-relay/kit/MIGRATE-USERS.md "$root"/tools/net-relay/kit/cutover/*.sh "$root"/tools/net-relay/kit/Caddyfile "$out"/
mkdir -p "$out"/payload/gateway "$out"/payload/relay
cp "$root"/tools/browser-test/gateway/{server.py,directory_catalog.py,enrollment.py,enrollment_policy.py,directory_proxy.py} "$out"/payload/gateway/
cp "$root"/tools/net-relay/relay.py "$root"/tools/net-relay/public_enroll.py "$root"/tools/net-relay/revoke_key.py "$out"/payload/relay/
cp "$directory" "$out"/payload/dce-directory
cp "$helper" "$out"/payload/gateway/gateway
sha256sum "$out"/payload/dce-directory "$out"/payload/gateway/gateway > "$out"/hashes.txt
