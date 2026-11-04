#!/usr/bin/env bash
# Refuses to start without the moved identity files.
set -euo pipefail
for name in master.key approved.json dce-nonces.db dce-nonces.db.dce-identity; do
  [ -s "/var/lib/halo/private/$name" ] || { echo "missing private file: $name" >&2; exit 2; }
done
chown -R halo:halo /var/lib/halo
chmod 600 /var/lib/halo/private/*
systemctl restart halo-relay halo-directory halo-gateway halo-ingress caddy
sleep 2
systemctl --no-pager --lines=0 status halo-relay halo-directory halo-gateway halo-ingress caddy | grep -E '^. |Active:'
