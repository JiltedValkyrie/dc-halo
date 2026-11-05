#!/usr/bin/env bash
# USER RUNS THIS after directory.sh cutover. Same private env file, inside WSL as root, except `worker`.
#   later-stages.sh relay        relay on, directory grants on. Direct listings end here.
#   later-stages.sh relay-off    relay stopped, grants off
#   later-stages.sh gateway      write server gateway.env from server-side keys, start browser gateway
#   later-stages.sh enrollment   public sign-up route (its own stage, optional)
#   later-stages.sh enrollment-off
# Keys are generated on the server and stay there.
set -euo pipefail
action=${1:?stage}
. "${CUTOVER_ENV:?set CUTOVER_ENV}"
key=$(mktemp -p /dev/shm); chmod 600 "$key"; cat "$SSH_KEY" > "$key"; trap 'rm -f "$key"' EXIT
R() { ssh -i "$key" -o BatchMode=yes "$SSH_TARGET" "$@"; }
case $action in
relay) R "cd /root/halo-kit && bash install.sh relay $DOMAIN" ;;
relay-off) R "systemctl disable --now halo-relay; echo RELAY_FLAGS= > /var/lib/halo/private/directory.flags; chown halo:halo /var/lib/halo/private/directory.flags; systemctl restart halo-directory" ;;
gateway)
  R "cd /root/halo-kit && bash gateway-env.sh $DOMAIN ${MASTER_PUBLIC:?} && bash install.sh gateway $DOMAIN" ;;
enrollment) R "cd /root/halo-kit && bash gateway-env.sh $DOMAIN ${MASTER_PUBLIC:?} && bash install.sh enrollment $DOMAIN" ;;
enrollment-off) R "systemctl disable --now halo-enroll; rm -f /etc/caddy/halo-enroll.caddy; systemctl reload caddy" ;;
*) echo 'relay relay-off gateway enrollment enrollment-off' >&2; exit 2 ;;
esac
