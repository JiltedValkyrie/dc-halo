#!/usr/bin/env bash
# Run as root on a fresh Ubuntu 24.04 VPS, from the unpacked kit, one stage at a time:
#   bash install.sh base <domain>        packages, user, firewall, keys, TLS for directory.<domain> and origin.<domain>
#   bash install.sh directory <domain>   directory + ingress (needs moved private files; serves without the relay)
#   bash install.sh gateway <domain>     browser gateway (needs private gateway.env)
#   bash install.sh relay <domain>       relay, and turns relay grants on in the directory
# No IP is typed anywhere: addresses come from DNS. Each stage is safe to rerun.
set -euo pipefail
stage=${1:?stage required} domain=${2:?domain required}
[[ $domain =~ ^[a-z0-9-]+(\.[a-z0-9-]+)+$ ]] || { echo 'lowercase domain required' >&2; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
private=/var/lib/halo/private
resolve() { getent ahostsv4 "$1" | awk 'NR==1{print $1}'; }
need() { for name in "$@"; do [ -s "$private/$name" ] || { echo "missing private file: $name" >&2; exit 2; }; done; }
units() { sed "s/RELAY_ADDRESS/$(resolve "relay.$domain")/g; s/DOMAIN/$domain/g" "$here/$1.service" > "/etc/systemd/system/$1.service"; systemctl daemon-reload; }
case $stage in
base)
  [ -n "$(resolve "directory.$domain")" ] || { echo "DNS not ready: directory.$domain" >&2; exit 2; }
  apt-get update -qq
  apt-get install -y -qq python3 python3-cryptography caddy ufw libglib2.0-0t64
  id halo >/dev/null 2>&1 || useradd --system --home /var/lib/halo --shell /usr/sbin/nologin halo
  install -d -m 755 /opt/halo
  cp -r "$here"/payload/. /opt/halo/
  chown -R root:root /opt/halo
  install -d -o halo -g halo -m 700 /var/lib/halo "$private"
  umask 077
  # Generated here, so they never move.
  for name in relay.key bridge.key ingress.key enrollment.token; do
    [ -e "$private/$name" ] || head -c 32 /dev/urandom | od -An -tx1 | tr -d ' \n' > "$private/$name"
  done
  [ -e "$private/directory.flags" ] || echo 'RELAY_FLAGS=' > "$private/directory.flags"
  chown -R halo:halo /var/lib/halo
  printf 'HALO_INGRESS_KEY=%s\n' "$(cat "$private/ingress.key")" > /etc/caddy/halo.env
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
  HALO_INGRESS_KEY=$(cat "$private/ingress.key") caddy validate --adapter caddyfile --config /etc/caddy/Caddyfile
  systemctl daemon-reload
  systemctl restart caddy
  ;;
directory)
  need master.key approved.json dce-nonces.db dce-nonces.db.dce-identity
  chown -R halo:halo /var/lib/halo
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
  need gateway.env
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
  need gateway.env enrollment.token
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
*) echo 'stage: base|directory|gateway|relay|enrollment' >&2; exit 2 ;;
esac
systemctl --no-pager --lines=0 status caddy 'halo-*' 2>/dev/null | grep -E '^. |Active:' || true
