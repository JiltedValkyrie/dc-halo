#!/usr/bin/env bash
# Runs on the server. Writes gateway.env from server-side files. Prints no values.
set -euo pipefail
domain=${1:?domain} master=${2:?master public key, ed25519:hex}
private=/var/lib/halo/private
address=$(getent ahostsv4 "directory.$domain" | awk 'NR==1{print $1}')
[ -n "$address" ]
umask 077
{
  echo "HALO_BRIDGE_SECRET=$(cat "$private/bridge.key")"
  echo "HALO_DIRECTORY_HOST=directory.$domain"
  echo "HALO_DIRECTORY_IPV4=$address"
  echo "HALO_DIRECTORY_VERIFY_KEY=${master#ed25519:}"
  echo "HALO_ENROLLMENT_URL=http://127.0.0.1:18118"
  echo "HALO_ENROLLMENT_TOKEN_FILE=$private/enrollment.token"
  echo "HALO_ENROLLMENT_MASTER_KEY=$master"
} > "$private/gateway.env"
chown halo:halo "$private/gateway.env"
