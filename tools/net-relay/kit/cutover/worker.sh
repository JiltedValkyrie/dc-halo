#!/usr/bin/env bash
# USER RUNS THIS from Git Bash on the PC. Points the Cloudflare Worker at the server.
#   worker.sh <domain> <ssh target> <ssh key> <wrangler config>
# Each secret is piped from the server to wrangler and never printed. Note the rollback version first:
#   npx wrangler@4.131.1 versions list --config "<config>"
# Rollback: npx wrangler@4.131.1 rollback <version> --config "<config>"
set -euo pipefail
domain=${1:?} target=${2:?} key=${3:?} config=${4:?}
put() { npx wrangler@4.131.1 secret put "$1" --config "$config"; }
printf 'https://origin.%s' "$domain" | put GUEST_GATEWAY_URL
printf 'https://origin.%s' "$domain" | put DIRECTORY_UPSTREAM_URL
ssh -i "$key" "$target" 'tr -d "\n" < /var/lib/halo/gateway/bridge.key' | put GUEST_GATEWAY_KEY
ssh -i "$key" "$target" 'tr -d "\n" < /var/lib/halo/ingress/ingress.key' | put DIRECTORY_UPSTREAM_KEY
