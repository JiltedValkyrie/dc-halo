# NETPLAY: Firefight co-op over the Dreamcast modem (design reference)

This is the earlier Firefight co-op feasibility design, not a description of the
current disc 3 Slayer baseline. The current network lobby targets two humans, no bots; network match play is not available yet.
Protocol v3 is default with explicit v1/v2 compatibility. Runtime integration,
OpenCE crossplay and the required DreamPi hardware gate are not yet accepted; see
`PVP_MODERN_PLAN.md` and `NET_PROTOCOL.md`. Source and host-test integration do not
establish SH-4, Flycast or physical-hardware behavior.

The ask: join a host by IP address, peer to peer, for Firefight co-op first (PLAYERS up to 4 humans). It must work over the Dreamcast modem (56k on the box, 33.6k in fact). The BBA should work too if it is cheap. The emulators she tests on should work.

This is a departure: OpenCE's netgame is system link / Xbox Live, and Firefight is ours. It is made like PSO: a host with authority, small packets, and tolerant of 200-400 ms.

Sources are cited inline:
- `KOS/` = `third_party/KallistiOS/`
- `OCE/` = `<OpenCE checkout>/`
- `src/` = this repo

## 0. Verdict

- **Feasible, as an authoritative host with snapshots (not lockstep).**
  - Two players over two modems fits with room to spare: about 1.4 KB/s from host to client, about 0.7 KB/s back.
  - Four players needs the host on a BBA (or Flycast / PC bandwidth). Over a modem host's upload, the three clients share about 3 KB/s. That means about 1 KB/s each, so enemies update about 3 times a second instead of 10.
- **KOS has everything below the game:** modem driver, PPP addon, UDP sockets, BBA driver, keyboard. The game is missing three things:
  - the net layer (snapshot / input / event channels);
  - the join-by-IP UI;
  - a split between "simulate" and "present" for remote players and enemies.
- **The first milestone:** two Dreamcasts (or two Flycasts) in one PURGATORY arena, positions and facing only. That is about 8-10 days of work, counted from the plan in section 5.

## 1. What KOS gives us

### Stack

- KOS's own IPv4 / UDP / TCP stack, not lwIP: `KOS/kernel/net/` (net_core.c, net_ipv4.c, net_udp.c, net_tcp.c, net_dhcp.c, net_arp.c).
- BSD sockets through the VFS: `KOS/kernel/fs/fs_socket.c` (`socket()` :250). Headers: `kos/net.h`, `sys/socket.h`, `netinet/in.h`, `netdb.h`.
- Non-blocking UDP works two ways:
  - `fcntl(fd, F_SETFL, O_NONBLOCK)` (`net_udp.c:1066-1078`);
  - `MSG_DONTWAIT` per call (`net_udp.c:337`).
  - Otherwise `recvfrom` blocks in `genwait_wait` (:346). The game must never block, so the socket goes non-blocking and is polled once per frame.

### Drivers

- **BBA:** `KOS/kernel/arch/dreamcast/hardware/network/broadband_adapter.c`.
  - Interrupt driven (`asic_evt_set_handler(ASIC_EVT_EXP_PCI)` :368), with a `bba-rx-worker` thread at priority 1 (:911-927).
  - RAM: a 64 KB + 3,200 B RX buffer (:428-456) and a 2,048-entry packet array (:451). That is about 70-90 KB of main RAM.
- **Modem:** `KOS/kernel/arch/dreamcast/hardware/modem/` (modem.c, mdata.c, mintr.c).
  - Interrupt driven (`mintr.c:597`), with two 1 KB chain buffers (`mdata.c:34-35`).
  - V.34 at most: 2,400-33,600 bps (`modem.c:93`, `:513`; `mconst.h:65`). No V.90 / 56k. `MODEM_SPEED_V8_AUTO` negotiates the rate (`modem.h:145`), and `modem_get_connection_rate()` reads it back.
- **PPP:** `KOS/addons/libppp/` (`-lppp`), header `addons/include/ppp/ppp.h`. PAP only, IPv4 only, MTU 1496 (ppp.c:43).
  - One thread that POLLS the modem and `thd_pass()`es (ppp.c:396, `thd_create` :563). That is constant CPU while the link is up. Lower its priority or add a sleep (a KOS patch, ours).
  - Writes loop until done, and there is a FIXME about looping forever if writes keep failing (`ppp_modem.c:42`): a hang risk on a dropped line.

### Dial and open a UDP socket

Taken from `KOS/examples/dreamcast/modem/ppp/ppp.c`, a DreamPi example:
1. `modem_init()`
2. `ppp_init()`
3. `ppp_modem_init(number, blind, &rate)` (ppp_modem.c:82)
   - It waits up to 5 s for a dial tone; `blind` skips that wait.
   - It then dials and waits up to 60 s, yielding.
   - Errors are -1 to -4.
4. `ppp_set_login(user, pass)`
5. `ppp_connect()` (ppp.c:540): starts the thread, `net_set_default`, blocks until IPCP finishes.
6. `socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)`, `bind`, `sendto` / `recvfrom` (UDP pattern: `KOS/examples/dreamcast/network/ntp/ntp.c:71`).

The number and login come from the console's saved ISP settings: `flashrom_get_ispcfg()` (`dc/flashrom.h:324`, example `examples/dreamcast/network/isp-settings`). DreamPi answers any number ("555" in the example).

### Start-up

- `src/main.c:26` is `KOS_INIT_FLAGS(INIT_DEFAULT)`: networking is OFF today.
- `INIT_NET` (`kos/init.h:154`) runs `net_init` at boot (`kernel/arch/dreamcast/kernel/init.c:83`). With no Ethernet adapter, `net_init` returns -1 at once (`net_core.c:160`), BEFORE it registers UDP / TCP or the socket layer. So on a modem-only console `socket()` fails.
- Plan (from reading the code, to be proven on the first test):
  - Keep `INIT_NET` off.
  - On the NETWORK page: if a BBA is present, call `net_init(0)` (DHCP).
  - Otherwise dial, `ppp_connect()`, and then `net_init(0)`. `ppp_if` is then registered and already holds the IPCP address, so DHCP is skipped.
  - Never touch the network in campaign or the menus before this page (RAM and CPU stay as they are).

### Cost

- **RAM:**
  - Modem path: PPP 1.5 KB + 1 KB buffers, two thread stacks (PPP, work queue: KOS default), sockets (malloc each). About 40-60 KB with the stacks.
  - BBA path: about 70-90 KB more.
  - Firefight's headroom decides it. It has no BSP, so it is the roomiest mode, and campaign is never touched.
- **CPU:** the PPP poll thread is the cost to watch; measure it on the first boot (frame time with the link up and idle). The modem's IRQ cost is small at 3-4 KB/s.

### Text entry

- Keyboard: `dc/maple/keyboard.h` (`kbd_queue_pop(dev, true)` :714 returns ASCII). `src/controls_dc.c` already reads a keyboard.
- KOS has no on-screen keyboard. Join-by-IP needs our own pad entry: four octets of 0-255, UP / DOWN per digit (like the HUD's numeric rows), and a port of 5 digits. A keyboard types it directly.

### What the line gives

| Link | Real rate each way | RTT added | Notes |
|---|---|---|---|
| Modem via DreamPi | 28.8-33.6 kbps line = about 3.0-3.5 KB/s payload after PPP / IP / UDP (28 B IP + UDP header, about 8 B PPP framing per packet; VJ compression helps TCP only) | about 100-200 ms per modem leg; client to client through the host is two legs + internet = 250-400 ms | jitter of tens of ms; losses come in bursts (retrain), a dropped call ends the session |
| BBA | 10 Mbps (more than we need) | under 1 ms LAN + internet | the host of a 4-player game should be on one |

### Emulators

- **Flycast:** emulates the modem with PPP built in (no IP setup needed: libretro core post, https://www.libretro.com/?p=46685) and the BBA. DCNet is flyinghead's DreamPi-style VPN for Flycast (https://emulation.gametechwiki.com/index.php/DCNet). Flycast to real hardware works through DCNet, with a desync warning for some games.
- **Demul:** the same libretro post (dated) says the BBA needs a TAP / OpenVPN setup and the modem was not implemented. Not verified for verification version.
- **Requirement:** the requested real Dreamcast compatibility demonstration requires DreamPi (Raspberry Pi + USB modem + line voltage inducer: https://dreamcastlive.net/dreampi-tutorial/). Emulator PPP tests do not replace that gate.

## 2. The game's simulation

### What runs

- `gameplay_update` (`src/gameplay.c:3375`) runs fixed 30 Hz ticks from an accumulator.
- At most `GP_MAX_STEPS` 2 ticks a frame; the rest are DROPPED (`gameplay.h:33`, a Dreamcast departure: slow motion under 15 fps).
- One xorshift stream for the whole sim (`gameplay.c:98`, `g->rng`).
- Firefight's arena is a pure function of a seed (`src/firefight.h`: cells hashed from (seed, cell)), so it costs no bytes: the host sends the seed and the arena index once.

### Why not lockstep

Lockstep is what OpenCE / Xbox did (section 3). It cannot work here:
- (a) Dropped ticks make game time differ per machine unless every machine stalls for the slowest.
- (b) Floats with `-ffast-math` (`Makefile` MATHFLAGS) and SH4ZAM approximations are not bit-stable across code paths, and the PC (Flycast is the same SH4, but host tests are not).
- (c) Per-machine detail ladders (LOD, residency, 60 fps mode) feed the sim in places: `gameplay_update_pickup_residency`, actor mover declines on RAM.
- (d) It needs every input every tick: OCE's own figures give about 4 KB/s at 4 players before headers, over the modem.
- (e) One late packet stalls everyone: on a modem that is constant hitching.

### Model: authoritative host

- The host runs the real game (AI, damage, waves, pickups, projectiles) exactly as solo Firefight does now. Clients send inputs; the host sends snapshots and events.
- Clients run:
  - their own player, predicted;
  - remote players and enemies as interpolated puppets (pose from state + animation id + frame);
  - cosmetic projectiles / effects spawned from events.
- Clients do NOT run AI or damage. This is PSO's shape, minus its trust in clients (PSO let clients report hits; enemy HP desync in v1 is the known cost: community server projects, e.g. newserv, https://git.circlewithadot.net/incentive/psopeeps-newserv).

### Entities and bytes

Quantised. The arena is at most ±18 wu (`FF_RADIUS`).

| Entity | Count | Fields | Bytes |
|---|---|---|---|
| Header | 1 | snapshot seq 2, ack of client input tick 2, host tick (low 16) 2, flags 1 | 7 |
| Remote player | up to 3 | x, y 16 bits each (1/1820 wu = 1.7 mm), z 12 bits, yaw 8 bits, pitch 6 bits, state 4 bits (stand / crouch / airborne / downed / dead), weapon 4 bits, anim id 8 bits, shield 4 bits, health 4 bits | 9 |
| Enemy | up to 12 (MAYHEM 16) | slot 5 bits, x, y 12 bits each (1/113 wu = 2.7 cm, interpolated), z 8 bits, yaw 6 bits, anim id 8 bits, frame 6 bits, flags 3 bits (alive, firing, stunned) | 7 |
| Ally bot | per bot | as an enemy | 7 |
| Events (reliable, sent until acked) | — | spawn (kind, slot, pos), death (slot, damage kind, style), fire (unit, weapon, aim: the client spawns its own tracer / projectile), grenade (thrower, start, velocity), pickup taken / respawned, wave state (wave, phase, timer), score / CARNAGE deltas, chat line id | 4-10 each, about 10-20 B per snapshot on average |

Projectiles are NOT replicated as entities. A fire / grenade event with start + velocity lets the client simulate a cosmetic copy (the same ballistic code). The host alone decides hits.

### Rates and budget per client

Overhead per packet is IP + UDP 28 B + PPP about 8 B = 36 B.

**Two players, host to client:**

| Item | Bytes |
|---|---|
| Header | 7 |
| 1 player | 9 |
| 12 enemies | 84 |
| 1 bot (if any) | 7 |
| Events | about 15 |
| Payload | about 122 |
| Overhead | 36 |
| Packet | about 158 |

At 10 Hz that is 1.6 KB/s, inside 3 KB/s. MAYHEM's 16 enemies: +28 B, which is 1.9 KB/s.

**Four players on a modem host:** the host's upload has about 3 KB/s for 3 clients, about 1 KB/s each.
- At 10 Hz: 100 B a packet, 64 B payload = header 7 + 3 players 27 + events 15 + 2 enemies 14.
- Rotate the enemies by priority, the OCE port's distance tiers adapted:
  - nearest to that client, or changed state (fired, hit, anim change), first;
  - every enemy at least once a second.
- That is about 2-4 updates a second per enemy, with interpolation over a longer buffer.
- With a BBA host: the full 2-player snapshot to every client.

**Client to host (input):**
- An input is 8 B: buttons 12 bits, move x / y 8 bits each, yaw 16 bits, pitch 12 bits, weapon / grenade / zoom 4 bits, tick low 8 bits. That is OpenCE's `player_action` (0x20 B, `OCE/source/game/players.h:52-62`) quantised.
- Packets at 15 Hz, each with the last 4 ticks (redundancy: one lost packet loses nothing): 7 + 32 + 36 = 75 B. That is 1.1 KB/s up per client.
- The host downloads 3 × 1.1 = 3.4 KB/s at 4 players: at the modem's limit. So at 4 players drop to 10 Hz × 3 ticks: 3 × 0.6 = 1.8 KB/s.

**Rules:**
- Snapshots are not deltas against acked baselines in v1. They are small enough to send whole, and whole snapshots survive loss with no state.
- A baseline delta is the v2 saving if 4-player modem needs it (enemies standing still cost 1 bit).

### Client presentation

- **Remote entities:** interpolate between the two snapshots around (now - buffer). Buffer = 2 snapshot intervals (200 ms at 10 Hz; 300-400 ms on the rotated 4-player stream).
  - Animation plays locally from anim id + frame, re-synced on each snapshot.
  - Extrapolate at most 250 ms on a gap, then hold.
- **Own player:** predicted. The client runs the real bipmove / aim on its own inputs each tick and keeps a ring of (tick, input, resulting position).
  - On each snapshot it compares the host's position at the acked tick: under 0.05 wu, nothing; under 1 wu, smooth the error out over 100-200 ms; else snap.
  - This is what the OCE port does: `distributed_correct_own_unit` (`OCE/port/linux/game/network_distributed.c:1662`), `distributed_take_prediction` / `_apply_predictions` (:2056, :2136), the visible jump faded by `render_interpolation.c`.
- **Shooting feel:**
  - The client shows its own muzzle flash, tracer and sound at once (cosmetic).
  - The host decides hits at its own time, optionally rewound by the client's RTT (the OCE port keeps 32 ticks of history for that: `OCE/port/linux/NETCODE.md:710-719`).
  - v1: no rewind (the CE-PC "lead your shots" feel); v2: rewind up to 300 ms for hitscan only.

### Host cost

- **CPU:** the sim is what solo Firefight runs now (enemies and bots already simulated). Bots are replaced one for one by humans (the player cap stays 4).
- **Packing:**
  - 3 snapshots of about 120 B at 10 Hz: microseconds.
  - Input handling: about 1 ms a second at most.
  - The PPP poll thread, to be measured.
- **RAM:**
  - input rings, 3 × 32 ticks × 8 B: under 1 KB;
  - event queues with resend, 3 × 64 × 16 B: 3 KB;
  - the 32-tick hit history if rewind is done: 32 × (16 units × 16 B) = 8 KB;
  - plus the net stack above.

### 60 fps and the START overlay

- The net layer runs on game ticks (30 Hz), not frames.
- 60 fps mode (FRAME RATE row) only changes presentation: interpolation already decouples it, and a client may run 60 while the host runs 30.
- Dropped ticks on the host (under 15 fps) slow the host's game time, and the clients follow the host's tick numbers. A client that drops ticks catches up by snapping to snapshots.
- The START overlay was built for this: it never pauses (`src/firefight_overlay.h`, OpenCE's multiplayer pause, `ui_widget.c:3805-3806`, `player_control.c:611-626`). The player's input is zeroed while it is open, which is exactly the input the client sends.
- QUIT RUN on a client = leave; on the host = end the session for all.

## 3. OpenCE: how Halo CE did it, and what we reuse

**Halo CE on Xbox was deterministic input lockstep with the host as relay.**
- Clients send `player_action`s; every 30 Hz tick the host sends every machine every player's input (`message_server_game_update`, `OCE/source/networking/network_client_manager.c:570`; client side `message_client_game_update`, `network_server_manager.c:638`; message list `network_messages.h:19-55`). There are no object or position messages at all.
- The host builds the update in `update_server_build_server_update` (`OCE/source/game/player_queues_new.c:472`).
- The host ran at most 128 ticks ahead of the slowest client and stalled for it.
- The only out-of-sync check was the global random seed compared per update ("out of sync: client/server random seed mismatch", pre-removal `network_client_manager.c:1678-1743`; seed shared at join, `network_game_globals.c:327`).
- Encoding: `OCE/source/memory/data_packets.c` / `data_packet_groups.c`, byte-granular fields, no quantisation, no deltas, no relevancy, no bandwidth throttle.
- The original had no prediction: a client saw its own input a round trip late.

**OpenCE's maintainers removed the lockstep netcode** (commit `a3ed50c5`; the original is in `git show a3ed50c5^:<file>`). They replaced it with their own host-authoritative "distributed" netcode for the Linux port: `OCE/port/linux/game/network_distributed.c`, `network_objects.c`, `network_actors.c`, `network_coop.c`, `render_interpolation.c`; design in `OCE/port/linux/NETCODE.md`, wire format in `network_format.txt`. That is port code, not Bungie's, so it is a reference, not "OpenCE behaviour" in the holy-bible sense.

**What we take:**

| Kind | Source | What |
|---|---|---|
| Bungie behaviour | — | 30 Hz ticks; `player_action` as the input record (quantised); host authority over game state; the multiplayer pause that pauses nothing (already in the overlay) |
| Port reference (ideas, rewritten for 3 KB/s) | `distributed_vector_pack` / `_angle_pack` / `_vitality_pack` (`network_distributed.c:787-850`), scales `network_distributed.h:261-263` | the quantisers |
| | `distributed_batch_*` (:870-980) | message batching |
| | NETCODE.md:688-706 | the distance tiers (every tick within 25 wu, every 2nd within 60, ...) → our priority rotation |
| | NETCODE.md:673-687 | default-omitting unit state, 64 → 35 B |
| | above | own-player prediction and correction |
| | `network_actors.c` | sends host AI unit control: the model for enemy puppets |
| Not taken | — | lockstep; TCP reliable streams (UDP + our ack bits instead: TCP's retransmit stalls everything behind one lost segment on a modem); full-float positions |

## 4. Connection

- **Topology:** one host and one guest in the current DC baseline, using UDP host port 5150 and guest port 5151 in a star. There is no relay, rendezvous service or host migration; if the host leaves, the session ends. The protocol document records v2 as the default and the explicit legacy-v1 mode.
- **Join by IP:**
  - The HOST page shows the console address and port.
  - On PPP, the shown address is the console address assigned by IPCP. Behind DreamPi it is the Dreamcast-side address, not the Pi management address or the public IP.
  - For a WAN host, the owner must arrange and verify UDP 5150 forwarding through the router / DreamPi path to the Dreamcast. DreamPi's [forwarding code](https://github.com/Kazade/dreampi/blob/master/port_forwarding.py) targets the Dreamcast address; do not assume that the game's port is forwarded automatically. No router settings have been changed.
  - A BBA host on a LAN behind a router needs the same forward. Two consoles on one LAN (BBA, or two Flycasts) need nothing: the first test.
- **State machine:**
  - **Host:** OFFLINE → LINK (BBA DHCP, or dial + PPP) → HOSTING (listen; shows IP:port; lobby of up to 3) → host presses START → IN GAME (snapshots) → END (CARNAGE REPORT to all) → HOSTING or OFFLINE.
  - **Client:** OFFLINE → LINK → JOINING (send HELLO {version, build hash, name, colour} every 500 ms for 10 s) → LOBBY (host's WELCOME {slot, seed, arena, players, rules}) → READY → IN GAME → END.
  - **Version check:** build hash equal or refuse ("different build").
- **Reconnect:** the default v2 session carries a nonce so a rejoin inside the peer timeout can restart its receive window. Compatibility v1 keeps its original wire bytes and does not use the nonce fast-rejoin path. Both peers must choose v1 before the first packet; there is no automatic protocol fallback. Build identity, map data and rules still need to match.
- **Pause:** none (the overlay). The host's QUIT ends it for all.

## 5. Plan, sizes, risks, tests

| Stage | Days | Content |
|---|---|---|
| N0 | 1 | KOS link proof (no game): a test ELF that brings up BBA or modem + PPP, `net_init` after `ppp_connect`, a UDP echo to a PC; frame-time cost of the PPP poll thread; the forever-loop FIXME guarded |
| N1 | 2 | `src/net.c` / `net.h`, portable (host build on Winsock / BSD for tests): non-blocking UDP, packets with seq / ack bits, a reliable event channel, the bit packer and quantisers, a host-side loopback simulator with injected latency / jitter / loss / duplicates / reorder (tests/net_test.c) |
| N2 | 2 | NETWORK page (FIREFIGHT): HOST / JOIN, pad IP entry + keyboard, link status, the lobby list; HELLO / WELCOME / version check |
| N3 | 2-3 | **Milestone 1:** two consoles in PURGATORY, positions and facing only. The host sends players; the client predicts its own walk and interpolates the host's Spartan. No enemies (waves off on a NETWORK test arena) |
| N4 | 4-5 | Enemies and bots as puppets (anim id + frame), wave state, deaths, pickups, CARNAGE; fire / grenade events with cosmetic projectiles; the host decides damage from client inputs |
| N5 | 2-3 | 4 players: priority rotation for modem hosts, rate control from measured loss / RTT, drop-out to bot, join at wave break |
| N6 | 2 | Hitscan rewind (optional), chat lines over the net (FIREFIGHT chat ids), polish and docs |

Total about 15-18 days to full 4-player co-op; about 8-10 days to milestone 1 (N0-N3).

**Risks:**
- **(1)** The PPP poll thread's CPU on a game already at its frame budget. Mitigation: priority / sleep patch in libppp, measured in N0.
- **(2)** `net_init` on a modem-only console (the order above is a reading of the code, not yet run).
- **(3)** DreamPi / router port forwarding at her end: the reason join-by-IP is hard for players; out of our hands.
- **(4)** Animation puppets: the level's animator is driven by gameplay state. Clients need a path that sets anim id + frame without AI. The biggest code risk in N4.
- **(5)** RAM: Firefight's headroom absorbs 50-150 KB, but MAYHEM + 4 players + effects should be measured (PEAK RAM row).
- **(6)** Modem line drops: reconnect behavior depends on the explicitly selected protocol mode; WAN / DreamPi reconnect acceptance remains unverified.
- **(7)** Flycast to real hardware desync warnings (DCNet) are about lockstep games, not ours, but test both.

**Tests:**
- PC loopback simulator in N1, running two in-process endpoints, ported to the host:
  - 150 ms ± 50 ms jitter, 2% loss, 5% loss in bursts of 3, duplicates, reorder;
  - asserts: prediction error stays under 0.05 wu at rest, under 0.3 wu while turning, and every reliable event arrives once and in order within 1 s at 5% loss.
- Byte-budget test: the largest snapshot of every mode stays under the per-client budget (as `test_transient_allocations_fit` does for RAM).
- Emulator: two Flycast instances (BBA on one PC LAN), then Flycast modem through DCNet.
- Real hardware: one Dreamcast + DreamPi to one BBA Dreamcast.
- Boot rows: NET RTT / loss / KB/s per client in VERBOSE.

## 6. Questions for verification (each with a default)

1. **Four players over a modem host:** accept slower enemy updates (2-4 a second per enemy, smoothed), or require a BBA host for 3-4 players? **Default:** allow it, with the rotation, and show "BBA HOST RECOMMENDED" on the lobby when a modem host has more than 1 client.
2. **Hit feel:** host decides with no rewind in v1 (lead your shots, as Halo PC), rewind later? **Default:** no rewind in v1, hitscan rewind in N6.
3. **Drop-in mid-match:** lobby only in v1, or join at the next wave break? **Default:** lobby only in v1; wave-break join in N5.
4. **A dropped player:** DECIDED: they just drop, no bot takes the slot.
5. **Port:** default 5150 (OpenCE), shown and editable on the HOST and JOIN pages (decided; src/net_proto.h NET_PORT_DEFAULT).
6. **Emulator target for testing:** Flycast (modem + BBA + DCNet), not Demul? **Default:** Flycast.
