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

## Install

The server kit (`kit/`), the enrollment service, `measure.py`, the NAT end-to-end test and the gateway it needs are not on this branch (PR #55 review, decision 4: no server kit or real hostnames in the game tree). Source: PR #55 head 3a46e2b0, paths `tools/net-relay/` and `tools/browser-test/`. This folder keeps the relay and its test.

## Secrets

| Item | Action |
|---|---|
| Directory master key | **Moves.** The image pins it, so a new key needs a new image. Copy once over SSH |
| `approved.json` | Moves. Public keys only. Clear old `candidate_ip` rows: they override the relay address only when the protocol is below 5 |
| Nonce database + identity marker | Move together, directory stopped |
| Bridge, ingress, relay, enrollment tokens | **Regenerated** by `install.sh`; set the first two as Worker secrets |
| `gateway.env` | Written on the server, in `/var/lib/halo/private`: `HALO_BRIDGE_SECRET`, directory host, IPv4 and verify key, enrollment settings |
| Tester login, Worker secrets, R2 image | Stay on Cloudflare |

Nothing moves until the user approves.

## Rollback

The PC's services and Worker version stay intact until one full test passes. Restore the earlier Worker version with `wrangler rollback`, and restart the PC's directory and gateway if stopped. Listings rebuild on their own. Stop the server's services first so two directories are not live with one key.
