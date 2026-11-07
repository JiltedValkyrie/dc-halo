# Invite tunnel budget (step 1)

Native invite route for a Dreamcast joining a listed public game. No tunnel code is written yet. Upstream read at ChupathingyCE `a693af69` (p2p sources unchanged at `396e6958`).

Labels: **MEASURED SH-4 BUILD** = sh-elf GCC 15.2 objects. **FLYCAST** = run on Flycast's SH-4 at 200 MHz. **MEASURED HOST** = this network, no modem call. **READ** = from source. **MODELLED** = arithmetic. No real Dreamcast number exists here.

## Flycast clock caveat

Calibration: 500,000 `dmulu.l` loops took 15.0 ms (6 cycles a loop, about 4 instructions); 32,768 reads at a 32-byte stride over 256 KB took 0.98 ms (6 cycles each). Flycast charged no visible multiply latency or cache misses, so its numbers are a floor. Crypto is multiply heavy. Use x3 as a MODELLED console margin until a console runs this bench.

## Memory

| Item | Upstream joiner, as is | DCE target |
|---|---|---|
| New text | 49.4 KB: p2p 24.0, signal 11.8, crypto 7.4, KCP 6.2 (MEASURED SH-4 BUILD, `-Os`). p2p_probe 3.0 not needed | about 25 KB MODELLED. X25519, Ed25519, SHA-256 already linked (READ from ELF); AEAD functions add 2.7 KB |
| Static | 130 KB: p2p 71.0 (`.data`), signal 46.5, probe 9.8, other 3.5, at one peer (MEASURED SH-4 BUILD) | about 3 KB resident MODELLED |
| Signalling, freed once the tunnel is up | in static above; 4 KOS TCP sockets at 2 x 65,535 B each connect = 524 KB peak (READ) | 2 brokers, `SO_RCVBUF`/`SO_SNDBUF` set before connect: about 32 KB MODELLED |
| KCP heap | 110 KB peak on a 128 x 1 KB burst; 32 KB on 1,000 x 200 B (FLYCAST) | window 32 both ways (receive window set directly, PR #55 S2-1 #64; ikcp_wndsize alone left it 128), stream 8 KB: hard worst rcv_queue + rcv_buf 2 x 32 x (1,375 B + 60 B segment head) = about 92 KB, plus the 8 KB ring; under 52 KB peak, about 12 KB idle MODELLED. ON-image LOADRAM / heap after load: not measured, owed before PASS |
| Worker stack | deepest crypto call 1,668 B `-Os`, 1,996 B `-O2` (FLYCAST); AEAD 508 B | 16 KB; X25519 needs 800 B or less |
| VRAM, AICA | 0 | 0 |

**Resident in a match:** the tunnel carries the game, so it cannot drain at match load. Only signalling, STUN and TCP drain. About 15 KB idle, 55 KB peak (MODELLED). Upstream as is would cost about 180 KB, which does not fit the no-growth review.

**Simpler than upstream:** `opence_transport_io_t` is already a socket seam. KCP and sealed datagrams can sit under it, so stand-in sockets, listeners, port tables and virtual addresses go away. Those take much of p2p.c.

**Not measured:** free heap at match load on an ON image; the run logs carry no LOADRAM row. Step 2 must show it stays at or above 2 MiB.

## CPU (FLYCAST, `-Os` / `-O2`)

| Work | Time |
|---|---|
| X25519, once per run and once per session | 13.1 / 13.2 ms each |
| Ed25519 key pair | 5.7 / 5.6 ms |
| Ed25519 sign, verify (64 B) | 6.1 / 6.0, 18.9 / 18.9 ms |
| SHA-256, 64 B | 58 / 55 us |
| AEAD seal, 64 B | 82 / 63 us |
| AEAD seal, 1,200 B | 490 / 392 us |
| KCP plus seal and open, one 1 KB message | 929 / 749 us |
| One idle KCP stream, 1 s of 10 ms updates | 0.26 / 0.28 ms |

Bench seconds of a match use modelled traffic through real crypto and KCP, 30 packets a second each way. The figure includes sealing the host's packets, so it runs high.

| Match, down bytes a packet | CPU `-Os` / `-O2` | With x3 margin, `-O2` (MODELLED) |
|---|---|---|
| 2 players, 100 B | 0.88 / 0.69 % | about 2 % |
| 8 players, 300 B | 1.13 / 0.90 % | about 3 % |
| 16 players, 1,000 B | 2.12 / 1.69 % | about 5 % |

Build crypto and KCP at `-O2`. Handshake crypto is about 32 ms total on Flycast, on the worker. KOS socket time is not included.

## Line use (MODELLED)

Overhead a packet: datagram 64 B (IP and UDP 28, tunnel header 15, tag 16, type 1, ports 4); stream 85 B (adds KCP 24). PPP adds about 8, Ethernet about 18. VJ compression only applies to TCP, and DreamPi sets `noccp` (READ), so nothing shrinks tunnel packets.

Payload rates come from `OPENCE_REPLICATION_MODEL.md` (2 players) and scaling; native traffic has not been captured on a wire.

| Match | Down B/s | Up B/s | 33,600 modem, about 3,360 B/s |
|---|---|---|---|
| 2 players | 5,000 to 5,800 | 3,200 | Over down, at the limit up |
| 8 players | about 11,200 | about 3,400 | Far over |
| 16 players | about 20,200 | about 3,400 | Far over |

BBA carries all of these. Joining: JOIN is about 96 B sealed, about 300 B/s with 2 brokers. The 13,136 B settings record takes about 5 s on a modem against the 10 s admission limit.

## Reach of the 73 recorded rows (game list, 2026-11-06)

| Filter | Rows |
|---|---|
| Invite is 64 hex, tunnel can try it (16 B key hash, 16 B token, READ) | 73 |
| Open | 72 |
| Open, v41 | 57 |
| Open, v41, one of 13 Xbox map names | 31 (28 dedicated) |
| Open, v41, Xbox map, at most 16 slots, not full | 11 |
| Open, v41, player-hosted | 6 |
| Open, v41, player-hosted, at most 16 slots | 3 |
| Open, v41, Blood Gulch, any host | 5, none two-slot |
| **Today's gameplay: v41, two slots, player-hosted, Blood Gulch** | **0** |

Rows are not filtered by game mode, so these counts run high. Whether each host answers is not tested. Other versions: 32 (5), 22 (4), 39 (3), 17960 (2), 26 (1).

So the route alone reaches no listed row in play today. Testers can host a qualifying two-slot game. Reaching the public list means the dedicated profile below. Delta rows (20) need nothing extra: Delta falls back silently when a client does not answer on 5160 (READ, `docs/delta.md`).

## What dedicated servers need

They make up 61 of the 72 open rows. The tunnel is the same and often easier, since upstream notes they forward their own port. The game side differs:

- The host machine has no player, so the roster and authority cannot assume host plus one.
- The settings record has 127 or 128 slots. Fold it to DCE's limit, and leave cleanly on any used slot past it, as upstream's console build does.
- Fold Slayer and other game type states by slot.
- Join in progress: games are already running when a client arrives.
- Object indices can pass what DCE holds. Upstream's console measures these and refuses, it does not translate.
- Down traffic grows with players (table above).

## KOS and DreamPi

| Need | Finding | Basis |
|---|---|---|
| One UDP socket talking to many addresses | Yes: unconnected `sendto`, `recvfrom` gives the source | READ |
| Stable source port | Yes, for the socket's life. Auto ports start at 1024, so bind our own | READ |
| Non-blocking | Yes: `O_NONBLOCK`, `poll` | READ |
| TCP to brokers | Yes, non-blocking connect; shrink buffers first | READ |
| DNS | `getaddrinfo` blocks: worker only | READ |
| UDP receive queue | Uncapped: must drain, and must close on overload | READ |
| Fragments | Not needed: largest packet 1,231 B plus 28, MTU 1500 | READ |
| DreamPi NAT | None: `proxyarp`, `ip_forward` 1, empty NAT table, outside a call. The console keeps a LAN address, so its port reaches the router unchanged | MEASURED HOST |
| Home router | Same mapped port to 3 STUN servers, 9 of 9 from PC and 9 of 9 from the Pi; port preserved | MEASURED HOST |
| DNS on a call | Pi's dnsmasq resolved brokers and STUN | MEASURED HOST |
| Brokers on TCP 1883 | All 4 connect from PC and Pi; one took 9 s once | MEASURED HOST |
| Flycast BBA NAT and port behaviour | Not checked | Step 3 |
| Real modem call | Not run | Open |

## Built (steps 2 and 3, 2026-11-06)

The joiner is `src/net/xp_tunnel.c` under the transport's io shape, written new rather than ported. `src/net/xp_route_kos.c` owns its worker on the console.

| Item | Measured | Basis |
|---|---|---|
| New text, linked | 23.6 KB: tunnel 12.8, route 3.5, KCP 7.3 | SH-4 objects |
| Static | 2.5 KB | SH-4 objects |
| Whole ELF text, compared with `on-69e3217f` | +37.7 KB, includes the browser lane | SH-4 link |
| Tunnel state | 14.6 KB on the heap while routed, plus signalling and KCP | `sizeof` on the 64-bit host, not SH-4 |
| Signalling, freed once the host is reached | about 4 KB heap, 2 sockets at 2 KB and 1 KB buffers | READ |

Heap at match load on this image is still not measured.

**Against a real host:** a private, unlisted OpenCE build-337 v41 host on this PC, joined by its real invite over public brokers. The joiner ran on Linux with real sockets, not on SH-4.

- Host answered in 188 ms and the tunnel connected at 219 ms.
- Real native admission over the tunnel: JOINING, ADMITTED, LOBBY in 360 ms, version 41, 29,172 B of stream. The host logged the player connecting and leaving.
- The probe then closed at 15 s with a session state error, probably because it sends no player or load replies. That cause is not confirmed.

Both machines sat behind one router, so this does not prove punching across two NATs.

**SH-4 on Flycast with BBA (a1c90f31, test image with auto-join):** tunnel up in 446 ms after signalling started, the host logged a connected player and `SPC joined`, and it counted down. The private host was on the same PC and router.

- Heap with the route up, tunnel connected: 9,537,496 B free. This is at the menu, not at match load.
- The Dreamcast then shows UNSUPPORTED MATCH and stops before loading: the host's default rules fail `opence_content_profile` (BAD_RULES), and that profile also wants exactly 2 players. **Heap at match load is still not measured.**

Three faults fixed to get here:

- KOS `getpeername` refuses a buffer of exactly `sockaddr_in`, so every broker connection closed at once. Readiness now comes from `poll`.
- `getaddrinfo` gave each name the previous name's address on Flycast, losing a broker and a STUN server. The route now sends its own query and checks id and name.
- Flycast ended with 0xC0000409 when the guest closed those sockets. This is an emulator fault, patched on a local branch only.

The close at 15 s was the host's rule, not the tunnel: a machine that adds no player is refused with reason 5, game closed. The session reports that as a state error, since it only accepts a rejection while joining. The Dreamcast adds its player and stayed in.

One STUN server resolved in the last run, cloudflare did not; the cause is not known.

**Not run:** any match, a real console, two different routers.

## Modem light crossplay (2026-11-06)

**Verdict: no-go for a 2-player on-foot match at 33.6k on an unmodified host (CALCULATED). The lobby fits (MEASURED ON FLYCAST).** No match has run on this line and no modem call was made.

**A client cannot ask for less.** OpenCE has no rate, class or budget field. The host chooses each client's send period itself (`port/linux/game/network_distributed.c`, around line 3188). The only thing the host obeys is the tunnel stream's receive window, and that covers reliable data only.

| Lobby, per-run private host, Flycast BBA | Result |
|---|---|
| No line limit: join burst | 66 KB in 2 s, then about 250 B/s each way, with repeats of 16 to 32 KB |
| 3,360 B/s, 100 ms each way, 8 KB queue, default window | 93 KB offered in one second, 90 KB dropped, session lost in about 2 s |
| Same line, window of 3 segments, join timeouts x4 | Player joined, 0 drops, queue at most 3.5 KB, about 3 KB/s for about 20 s, then 250 B/s |

The line is a test patch in Flycast's BBA, counted at PPP size.

| Match down, CALCULATED | B/tick | B/s at 30 Hz |
|---|---|---|
| Game payload, other player near (`OPENCE_REPLICATION_MODEL.md`) | 92 | 2,760 |
| Game payload, other player far, every 4th tick | about 65 | about 1,950 |
| Tunnel 64 + PPP 8 per datagram | 72 | 2,160 |
| **Total** | | **4,110 to 4,920** |
| Over 3,360 B/s | | **750 to 1,560 (22% to 46%)** |

Up, CALCULATED: input about 28 B + 72 = 100 B x 30 = 3,000 B/s, which leaves little room. Input every 3rd tick is about 1,000 B/s; the input carries 4 ticks of buttons and the host stands a player still after 10 silent ticks.

| Our side | Saving | Basis |
|---|---|---|
| Stream window on a modem | Lobby goes from failing to joining | Measured, landed |
| Join timeouts x4 on a modem | Needed for the same join | Measured, landed |
| No voice | Voice never starts | Read, not traced on our client |
| Input every 3rd tick | About 2,000 B/s up | Calculated, not built |
| Tunnel overhead | None: the host's format is fixed, and DreamPi sets `noccp` | Read |
| Down in a match | None available from the client | Read |

**Smallest honest alternative:** our own server sending modem clients every 3rd tick: (92 + 72) x 10 = 1,640 B/s, a 51% margin (CALCULATED). OpenCE has no setting for this, so it is a small host code change. A faster call may also fit; the speed has to be measured on a real line.

The limits are in `src/net/crossplay_modem_limits.h`, placeholders until a match is measured on this line.

## How the modem case fails

- **Reaching the host should work at this house**, on the checks above; unproven on a call.
- **Hard NAT or CGNAT with an unforwarded host fails.** There is no relay. It ends at the 30 s punch or 90 s join limit, with a stated reason.
- **Play is the expected failure.** The host sets the rate and a client cannot lower it. Down traffic passes the line, the Pi's queue grows, delay climbs, KCP resends, and the session dies at the tunnel's 20 s timeout or the transport's idle limit. It must end in a clean leave, never a hang.
- **A Link is only a fallback once a real line measures this.** Halo 64's Link is a whole headless game on a PC. A hosted one needs Xbox data on a server, which is not cleared.

Plan: BBA first. Offer the modem as a labelled option only after a real call measures it.
