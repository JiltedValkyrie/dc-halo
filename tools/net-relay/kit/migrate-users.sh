#!/usr/bin/env bash
# S3-25: move a running server from one service user to one user per service. Run as root on the server, from the unpacked NEW kit.
#   bash migrate-users.sh check     read only: what exists, what would move
#   bash migrate-users.sh apply     back up, stop, move files, install units, start, check
#   bash migrate-users.sh rollback <backup dir>
# Prints no key values. Same result as a fresh install.sh of this kit. See MIGRATE-USERS.md.
set -euo pipefail
action=${1:?check, apply or rollback}
here=$(cd "$(dirname "$0")" && pwd)
root=/var/lib/halo private=$root/private
services='halo-gateway halo-relay halo-enroll halo-ingress halo-directory'

moves() {  # old new owner:group mode
  cat <<ROW
$private/bridge.key $root/gateway/bridge.key halo-gateway:halo-gateway 600
$private/gateway.env $root/gateway/gateway.env halo-gateway:halo-gateway 600
$root/gateway-counters.jsonl $root/gateway/gateway-counters.jsonl halo-gateway:halo-gateway 640
$root/relay-counters.jsonl $root/relay/relay-counters.jsonl halo-relay:halo-relay 640
$private/ingress.key $root/ingress/ingress.key halo-ingress:halo-ingress 600
$private/revoked.txt $root/signup/revoked.txt root:halo-signup 640
$root/public-enroll.json $root/signup/public-enroll.json root:halo-signup 660
ROW
}

case $action in
check)
  systemctl --no-pager is-active $services || true
  moves | while read -r old new owner mode; do
    if [ -e "$old" ]; then echo "move  $old -> $new ($owner $mode)"; elif [ -e "$new" ]; then echo "done  $new"; else echo "none  $old"; fi
  done
  ;;
apply)
  [ -f "$here/halo-gateway.service" ] && [ -f "$here/install.sh" ] || { echo 'run from the unpacked new kit' >&2; exit 2; }
  [ -d /opt/halo/gateway ] && [ -s "$private/master.key" ] || { echo 'no running server here' >&2; exit 2; }
  domain=$(sed -n 's/^HALO_DIRECTORY_HOST=directory\.//p' "$private/gateway.env" "$root/gateway/gateway.env" 2>/dev/null | head -1)
  [ -n "$domain" ] || { echo 'cannot read the domain from gateway.env' >&2; exit 2; }
  backup=/root/halo-backup-users-$(date -u +%Y%m%dT%H%M%SZ)
  mkdir -m 700 "$backup"
  tar -C / -cpf "$backup/var-lib-halo.tar" var/lib/halo
  cp -a /etc/systemd/system/halo-*.service "$backup"/
  [ ! -e /etc/caddy/halo.env ] || cp -a /etc/caddy/halo.env "$backup"/
  echo "backup: $backup"
  systemctl stop $services
  bash "$here/install.sh" layout
  moves | while read -r old new owner mode; do
    [ -e "$old" ] && mv -f "$old" "$new"
    [ -e "$new" ] && { chown "$owner" "$new"; chmod "$mode" "$new"; }
    true
  done
  # Per-service copies. The directory keeps its own in private/, so its unit and flags do not change.
  [ ! -s "$private/relay.key" ] || install -o halo-relay -g halo-relay -m 600 "$private/relay.key" "$root/relay/relay.key"
  install -o halo-gateway -g halo-gateway -m 600 "$private/enrollment.token" "$root/gateway/enrollment.token"
  install -o halo-enroll -g halo-enroll -m 600 "$private/enrollment.token" "$root/enroll/enrollment.token"
  sed -i "s#^HALO_ENROLLMENT_TOKEN_FILE=.*#HALO_ENROLLMENT_TOKEN_FILE=$root/gateway/enrollment.token#" "$root/gateway/gateway.env"
  grep -E '^HALO_ENROLLMENT_(URL|MASTER_KEY)=' "$root/gateway/gateway.env" > "$root/enroll/enroll.env"
  echo "HALO_ENROLLMENT_TOKEN_FILE=$root/enroll/enrollment.token" >> "$root/enroll/enroll.env"
  chown halo-enroll:halo-enroll "$root/enroll/enroll.env"; chmod 600 "$root/enroll/enroll.env"
  chown -R halo:halo "$private"
  chmod 700 "$private"
  bash "$here/install.sh" units "$domain"
  systemctl daemon-reload
  # Order as install.sh: directory first; relay and sign-up only where they ran before.
  systemctl start halo-directory halo-ingress
  for unit in halo-gateway halo-relay halo-enroll; do
    if systemctl is-enabled --quiet "$unit"; then systemctl start "$unit"; fi
  done
  sleep 3
  systemctl --no-pager is-active halo-directory halo-ingress
  # Each network service must be unable to read the master key.
  for user in halo-gateway halo-relay halo-enroll halo-ingress; do
    if setpriv --reuid="$user" --regid="$user" --clear-groups cat "$private/master.key" >/dev/null 2>&1; then
      echo "FAIL: $user can read master.key" >&2; exit 1
    fi
  done
  echo "migrated. Rollback: bash migrate-users.sh rollback $backup"
  ;;
rollback)
  backup=${2:?backup dir}
  [ -f "$backup/var-lib-halo.tar" ] || { echo 'no backup there' >&2; exit 2; }
  systemctl stop $services
  rm -rf "${root:?}"
  tar -C / -xpf "$backup/var-lib-halo.tar"
  cp -a "$backup"/halo-*.service /etc/systemd/system/
  systemctl daemon-reload
  systemctl start halo-directory halo-ingress
  for unit in halo-gateway halo-relay halo-enroll; do
    if systemctl is-enabled --quiet "$unit"; then systemctl start "$unit"; fi
  done
  systemctl --no-pager is-active halo-directory halo-ingress
  ;;
*) echo 'check, apply or rollback' >&2; exit 2 ;;
esac
