# Halo DCE relay and server kit

Online matches go through one permanent relay. No host needs a public address or router setup. Status: local tests only; no server exists yet. No wire packets between players change.

## How it works

1. **Host.** PUT to the directory, signed by its approved key, as today. The signed reply now names the relay `{host, port, token}`. The host sends `DCERLY1\0` + token (24 B) from its game socket to that address every 10 s, which opens its NAT.
2. **Proof.** The directory lists `relay IP:allocation port`. Its challenge goes through the relay to the host's game socket, and the ack must return from the allocation port. A listing still proves the real socket answered.
3. **Guest.** Signed `PUT /v1/dce/servers/<id>/join` returns a 30-second single-use token. The guest sends `DCERLY2\0` + token from its game socket to the allocation port, then plays normally.

One host and up to 7 guests per allocation (the game takes 3 today, `NET_MAX_HUMANS`). Every guest reaches the host from one relay tuple, so the relay stamps the guest's channel (1 to 255, not reused soon) into the game header's flags byte on the way in, and reads and clears it on the way out. Channel 0 from the host reaches the only guest, or nobody. Limits and the reflection guard are per guest.

## Limits

| Limit | Value |
|---|---|
| Who can allocate | Directory only, loopback plus key, for signed approved keys |
| Packets | `DN` magic, at most 256 B; anything else is dropped with no reply |
| Rate | 256 packets/s and 64 KB/s per direction |
| Total | 2 GiB per allocation |
| Silence | Guest 20 s, host 60 s |
| Reflection | Host-to-guest bytes capped at 2x guest bytes + 512 B until the guest echoes a host sequence |
| Capacity | 64 allocations, 4 per key |

Counters use the gateway row format; read with `tools/net/gateway_report.py`.

## Install (after the user approves the move)

Build machine: `bash kit/stage.sh <helper> <dce-directory> <out>`. `<dce-directory>` is `go build ./cmd/dce-directory` from the separate directory server repository (AGPL-3.0; publish its exact source when you run it for others). Copy `<out>` to the server. Then, as root, one stage at a time; each stage works without the later ones:

```sh
bash install.sh base <domain>
bash install.sh directory <domain>
bash install.sh gateway <domain>
bash install.sh relay <domain>
```

Firewall: ufw opens 22, 80, 443 TCP and 5400-5464 UDP. Server target: Ubuntu 26.10.

DNS records, all A records to the server, DNS only (no proxy), TTL 300: `directory`, `origin`, `relay`. `relay` must not be proxied: it carries UDP.

## Secrets

| Item | Action |
|---|---|
| Directory master key | **Moves.** The image pins it, so a new key needs a new image. Copy once over SSH |
| `approved.json` | Moves. Public keys only. Clear old `candidate_ip` rows: they override the relay address only when the protocol is below 5 |
| Nonce database + identity marker | Move together, directory stopped |
| Bridge, ingress, relay, enrollment tokens | **Regenerated** by `install.sh`; set the first two as Worker secrets |
| `gateway.env` | Written on the server, in `/var/lib/halo/gateway` (one user per service: kit/MIGRATE-USERS.md): `HALO_BRIDGE_SECRET`, directory host, IPv4 and verify key, enrollment settings |
| Tester login, Worker secrets, R2 image | Stay on Cloudflare |

Nothing moves until the user approves.

## Rollback

The PC's services and Worker version stay intact until one full test passes. Restore the earlier Worker version with `wrangler rollback`, and restart the PC's directory and gateway if stopped. Listings rebuild on their own. Stop the server's services first so two directories are not live with one key.
