#!/usr/bin/env bash
# Run as root on a fresh Ubuntu 24.04 VPS, from the unpacked kit, one stage at a time:
#   bash install.sh base <domain>        packages, user, firewall, keys, TLS for directory.<domain> and origin.<domain>
#   bash install.sh directory <domain>   directory + ingress (needs moved private files; serves without the relay)
#   bash install.sh gateway <domain>     browser gateway (needs private gateway.env)
#   bash install.sh relay <domain>       relay, and turns relay grants on in the directory
#   bash install.sh layout               users and folders only (also used by migrate-users.sh)
#   bash install.sh units <domain>       unit files only (also used by migrate-users.sh)
# No IP is typed anywhere: addresses come from DNS. Each stage is safe to rerun.
set -euo pipefail
stage=${1:?stage required} domain=${2:-}
[ "$stage" = layout ] || [ -n "$domain" ] || { echo 'domain required' >&2; exit 2; }
[ "$stage" = layout ] || [[ $domain =~ ^[a-z0-9-]+(\.[a-z0-9-]+)+$ ]] || { echo 'lowercase domain required' >&2; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
private=/var/lib/halo/private
resolve() { getent ahostsv4 "$1" | awk 'NR==1{print $1}'; }
need() { for name in "$@"; do [ -s "$private/$name" ] || { echo "missing private file: $name" >&2; exit 2; }; done; }
# One user per service, none of them able to read private/ but the directory's (MIGRATE-USERS.md).
layout() {
  getent group halo-signup >/dev/null || groupadd --system halo-signup
  for name in halo halo-gateway halo-relay halo-enroll halo-ingress; do
    id "$name" >/dev/null 2>&1 || useradd --system --home /var/lib/halo --shell /usr/sbin/nologin "$name"
  done
  usermod -aG halo-signup halo-gateway
  usermod -aG halo-signup halo-enroll
  install -d -o root -g root -m 755 /var/lib/halo
  install -d -o halo -g halo -m 700 "$private"
  install -d -o halo-gateway -g halo-gateway -m 700 /var/lib/halo/gateway
  install -d -o halo-relay -g halo-relay -m 700 /var/lib/halo/relay
  install -d -o halo-ingress -g halo-ingress -m 700 /var/lib/halo/ingress
  install -d -o halo-enroll -g halo-enroll -m 700 /var/lib/halo/enroll
  install -d -o root -g halo-signup -m 2770 /var/lib/halo/signup
  [ -e /var/lib/halo/signup/revoked.txt ] || install -o root -g halo-signup -m 640 /dev/null /var/lib/halo/signup/revoked.txt
  [ -e /var/lib/halo/signup/public-enroll.json.lock ] || install -o root -g halo-signup -m 660 /dev/null /var/lib/halo/signup/public-enroll.json.lock
}
newkey() {  # path owner:group mode
  [ -e "$1" ] || head -c 32 /dev/urandom | od -An -tx1 | tr -d ' \n' > "$1"
  chown "$2" "$1"; chmod "$3" "$1"
}
# Each service holds its own copy of a shared secret, mode 600 (the gateway and directory refuse a looser file).
copykey() {  # source path owner:group
  install -o "${3%:*}" -g "${3#*:}" -m 600 "$1" "$2"
}
units() { sed "s/RELAY_ADDRESS/$(resolve "relay.$domain")/g; s/DOMAIN/$domain/g" "$here/$1.service" > "/etc/systemd/system/$1.service"; systemctl daemon-reload; }
case $stage in
base)
  [ -n "$(resolve "directory.$domain")" ] || { echo "DNS not ready: directory.$domain" >&2; exit 2; }
  apt-get update -qq
  apt-get install -y -qq python3 python3-cryptography caddy ufw libglib2.0-0t64
  install -d -m 755 /opt/halo
  cp -r "$here"/payload/. /opt/halo/
  chown -R root:root /opt/halo
  layout
  umask 077
  # Generated here, so they never move.
  newkey "$private/relay.key" halo:halo 600
  newkey "$private/enrollment.token" halo:halo 600
  newkey /var/lib/halo/gateway/bridge.key halo-gateway:halo-gateway 600
  newkey /var/lib/halo/ingress/ingress.key halo-ingress:halo-ingress 600
  copykey "$private/relay.key" /var/lib/halo/relay/relay.key halo-relay:halo-relay
  copykey "$private/enrollment.token" /var/lib/halo/gateway/enrollment.token halo-gateway:halo-gateway
  copykey "$private/enrollment.token" /var/lib/halo/enroll/enrollment.token halo-enroll:halo-enroll
  [ -e "$private/directory.flags" ] || echo 'RELAY_FLAGS=' > "$private/directory.flags"
  chown -R halo:halo "$private"
  printf 'HALO_INGRESS_KEY=%s\n' "$(cat /var/lib/halo/ingress/ingress.key)" > /etc/caddy/halo.env
  chown root:caddy /etc/caddy/halo.env
  chmod 640 /etc/caddy/halo.env
  install -d /etc/systemd/system/caddy.service.d
  printf '[Service]\nEnvironmentFile=/etc/caddy/halo.env\n' > /etc/systemd/system/caddy.service.d/halo.conf
  umask 022
  # Exact ports. ufw stays the only firewall: 22 already allowed, directory UDP 5399 stays closed.
  ufw allow 22/tcp
  ufw allow 80/tcp
  ufw allow 443/tcp
  ufw allow 5400:5464/udp
  ufw --force enable
  sed "s/DOMAIN/$domain/g" "$here"/Caddyfile > /etc/caddy/Caddyfile
  HALO_INGRESS_KEY=$(cat /var/lib/halo/ingress/ingress.key) caddy validate --adapter caddyfile --config /etc/caddy/Caddyfile
  systemctl daemon-reload
  systemctl restart caddy
  ;;
directory)
  need master.key approved.json dce-nonces.db dce-nonces.db.dce-identity
  chown -R halo:halo "$private"
  chmod 600 "$private"/*
  sed "s/DOMAIN/$domain/g" "$here"/Caddyfile > /etc/caddy/Caddyfile
  caddy validate --adapter caddyfile --config /etc/caddy/Caddyfile
  systemctl reload caddy
  units halo-directory
  units halo-ingress
  systemctl enable halo-directory halo-ingress
  systemctl restart halo-directory halo-ingress
  ;;
gateway)
  [ -s /var/lib/halo/gateway/gateway.env ] || { echo 'missing gateway.env' >&2; exit 2; }
  units halo-gateway
  systemctl enable halo-gateway
  systemctl restart halo-gateway
  ;;
relay)
  address=$(resolve "relay.$domain")
  [ -n "$address" ] || { echo "DNS not ready: relay.$domain" >&2; exit 2; }
  sed "s/RELAY_ADDRESS/$address/g; s/DOMAIN/$domain/g" "$here/halo-relay.service" > /etc/systemd/system/halo-relay.service
  printf 'RELAY_FLAGS=--relay-control http://127.0.0.1:18130 --relay-key-file %s/relay.key --relay-public-ip %s\n' "$private" "$address" > "$private/directory.flags"
  chown halo:halo "$private/directory.flags"
  systemctl daemon-reload
  systemctl enable halo-relay
  systemctl restart halo-relay halo-directory
  ;;
enrollment)
  [ -s /var/lib/halo/enroll/enroll.env ] && [ -s /var/lib/halo/enroll/enrollment.token ] || { echo 'missing sign-up settings' >&2; exit 2; }
  units halo-enroll
  cat > /etc/caddy/halo-enroll.caddy <<'CADDY'
handle /v1/public-enrollment/* {
	reverse_proxy 127.0.0.1:18120 {
		header_up X-Halo-Client-IP {remote_host}
	}
}
CADDY
  sed "s/DOMAIN/$domain/g" "$here"/Caddyfile > /etc/caddy/Caddyfile
  caddy validate --adapter caddyfile --config /etc/caddy/Caddyfile
  systemctl enable halo-enroll
  systemctl restart halo-enroll
  systemctl reload caddy
  ;;
layout) layout; exit 0 ;;
units)
  for name in halo-directory halo-ingress halo-gateway halo-enroll; do units "$name"; done
  [ -z "$(resolve "relay.$domain")" ] || units halo-relay
  exit 0
  ;;
*) echo 'stage: base|directory|gateway|relay|enrollment|layout|units' >&2; exit 2 ;;
esac
systemctl --no-pager --lines=0 status caddy 'halo-*' 2>/dev/null | grep -E '^. |Active:' || true
