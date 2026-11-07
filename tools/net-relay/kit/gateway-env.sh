#!/usr/bin/env bash
# Runs on the server. Writes gateway.env from server-side files. Prints no values.
set -euo pipefail
domain=${1:?domain} master=${2:?master public key, ed25519:hex}
address=$(getent ahostsv4 "directory.$domain" | awk 'NR==1{print $1}')
[ -n "$address" ]
umask 077
{
  echo "HALO_BRIDGE_SECRET=$(cat /var/lib/halo/gateway/bridge.key)"
  echo "HALO_DIRECTORY_HOST=directory.$domain"
  echo "HALO_DIRECTORY_IPV4=$address"
  echo "HALO_DIRECTORY_VERIFY_KEY=${master#ed25519:}"
  echo "HALO_ENROLLMENT_URL=http://127.0.0.1:18118"
  echo "HALO_ENROLLMENT_TOKEN_FILE=/var/lib/halo/gateway/enrollment.token"
  echo "HALO_ENROLLMENT_MASTER_KEY=$master"
} > /var/lib/halo/gateway/gateway.env
chown halo-gateway:halo-gateway /var/lib/halo/gateway/gateway.env
# Sign-up needs only these three: no bridge secret.
{
  echo "HALO_ENROLLMENT_URL=http://127.0.0.1:18118"
  echo "HALO_ENROLLMENT_TOKEN_FILE=/var/lib/halo/enroll/enrollment.token"
  echo "HALO_ENROLLMENT_MASTER_KEY=$master"
} > /var/lib/halo/enroll/enroll.env
chown halo-enroll:halo-enroll /var/lib/halo/enroll/enroll.env
