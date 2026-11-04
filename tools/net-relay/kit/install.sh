#!/usr/bin/env bash
# Run once as root on a fresh Ubuntu 24.04 VPS, from the unpacked kit: bash install.sh <public-ipv4>
# Installs services stopped. Nothing starts until the private files exist and start.sh runs.
set -euo pipefail
ip=${1:?public IPv4 required}
[[ $ip =~ ^[0-9]+(\.[0-9]+){3}$ ]] || { echo 'literal IPv4 required' >&2; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
apt-get update -qq
apt-get install -y -qq python3 python3-cryptography caddy nftables
id halo >/dev/null 2>&1 || useradd --system --home /var/lib/halo --shell /usr/sbin/nologin halo
install -d -o root -g root -m 755 /opt/halo
cp -r "$here"/payload/. /opt/halo/
chown -R root:root /opt/halo
install -d -o halo -g halo -m 700 /var/lib/halo /var/lib/halo/private
install -m 644 "$here"/nftables.conf /etc/nftables.conf
sed "s/PUBLIC_IP/$ip/g" "$here"/Caddyfile > /etc/caddy/Caddyfile
for unit in halo-directory halo-relay halo-gateway halo-ingress; do
  sed "s/PUBLIC_IP/$ip/g" "$here/$unit.service" > "/etc/systemd/system/$unit.service"
done
# Keys generated here never need moving.
umask 077
for name in relay.key bridge.key ingress.key enrollment.token; do
  [ -e "/var/lib/halo/private/$name" ] || head -c 32 /dev/urandom | od -An -tx1 | tr -d ' \n' > "/var/lib/halo/private/$name"
done
chown -R halo:halo /var/lib/halo
systemctl daemon-reload
systemctl enable --now nftables
systemctl enable caddy halo-directory halo-relay halo-gateway halo-ingress
echo "Installed. Next: copy master.key, approved.json, nonce database and marker into /var/lib/halo/private, then bash start.sh"
