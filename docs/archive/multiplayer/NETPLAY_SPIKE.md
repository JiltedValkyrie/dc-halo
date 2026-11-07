# NETPLAY SPIKE: provisional LAN, two Flycast, 1-on-1 (Junior, 2026-11-03)

Feasibility only. No game code. Plan: MP_PHASE2.md sec 3. Paths below use placeholders: `$FLYCAST_SRC` (Flycast source tree), `$SCRATCH` (scratch root), `<OPENCE_SOURCE>` (config key). Nothing booted. Every claim is either READ (source line cited), MEASURED (built here), or HYPOTHESIS (unproven, needs a boot). Parity: confirm the OpenCE cites in sec 4.

## 0. Verdict (one block)

- **Use BBA, not serial.** Flycast emulates the BBA (RTL8139C) with a userland picoTCP NAT: no TAP, no PCAP, no admin, no driver. Two instances talk over plain UDP on 127.0.0.1.
- **Serial loses.** UART = 87 us a byte blocking (src/serial_tier.h note), ceiling 11,520 B/s, and a net pipe on the SCIF kills the serial LOG of that instance (sec 1.3). Budget below needs about 3 KB/s = 26 % of the ceiling AND 26 % of the CPU blocked in scif_write.
- **Cost in MP ELF only:** +77,716 B resident (MEASURED, sec 3). VRAM 0, AICA 0. Campaign ELF untouched (INIT_NET only in the MP main).
- **Message budget:** client to host about 14 B payload a tick, host to client about 76 B avg (200 B cap), 30 Hz. About 5 KB/s on the wire for both. Sec 2.
- **Design:** host-authoritative snapshots (Lead's pick). OpenCE does input replication, not snapshots: that is a DEPARTURE row (sec 4).
- **Blockers to prove with one Parity boot:** loopback UDP between two Flycasts really delivers (HYPOTHESIS H1), and the KOS DHCP + gateway come up (H2).

## 1. Flycast side (a)

### 1.1 Two instances, separate config and data, command line only

- Windows build: config dir = the folder of the exe, data dir = that folder + `data\` (READ `core/windows/winmain.cpp` setupPath, `set_user_config_dir(fn)`, `set_user_data_dir(fn + "data\\")`). **No command-line switch moves them** (READ `core/cfg/cl.cpp`: only `-config`, `-help`, a content path).
- So "separate dirs" = **one folder per instance, each holding its own copy of flycast.exe** (21 MB each) plus `data\dc_boot.bin` (2 MB, real copy, no junction). Her emu.cfg sits in her Flycast folder and is never read or written by a copy that lives elsewhere.
- Settings go on the command line, transient (READ cl.cpp usage: "Transient config values won't be saved to emu.cfg"). The copy still creates its OWN emu.cfg in its scratch folder at first run: that folder is the "config left behind" and goes to the Recycle Bin when the test is done (standing yes for scratch, ask Lead if in doubt).
- Per instance (one `-config` per option, the loop in cl.cpp accepts repeats):
  - `-config network:EmulateBBA=yes` (RTL8139C + GAPS visible to the guest, READ `core/hw/holly/sb_mem.cpp` lines 105/137/218/256)
  - `-config network:DCNet=no` **mandatory.** Default is yes (READ `core/cfg/option.cpp` `UseDCNet("DCNet", true, "network")`); with yes, `netservice.cpp start()` builds `DCNetService` and every BBA frame is tunnelled over TCP to the internet DCNet server (READ `dcnet.cpp` `DCNetThread::connect`, `hostname = "dcnet.flyca.st"`, `TAP_PORT`). With no, `PicoTcpService` runs (picoppp.cpp), which is local.
  - `-config network:EnableUPnP=no` (default yes; keeps Flycast from talking to her router).
  - serial console on for the log: option `Debug.SerialConsoleEnabled` (READ option.cpp:132). Parity already has the working `-config` form from the serial log runs; reuse it, not re-derived here.
  - content path (the PARITYTEST .cdi) last.
- No single-instance lock found (grep `CreateMutex|FindWindow` in core: only the Naomi multiboard code). HYPOTHESIS H3 until two windows actually open.
- Two windows share one GPU and the physical pad: both instances read the same controller. PARITY_AUTOPLAY scripts (plan sec 3) avoid that; manual play only in one window.
- Provenance: her Flycast folder holds `flycast.exe` and a `flycast-serial-*.exe`, same size (21,008,896 B), different hash. Which build the second one is: not examined. Use a copy of the exe Parity already trusts.

### 1.2 BBA network: which virtual network on Windows

- **None needed.** `core/network/picoppp.cpp` runs picoTCP inside Flycast: gateway 192.168.169.1/24, a DHCP server that hands the DC **192.168.169.2** (pool of one) with router and DNS (READ picoppp.cpp 1383-1405; `pico_dhcp_server.c` sends the router option, line 278). No TAP-Windows, no Npcap (grep of `core/` for pcap/tap/AF_PACKET: only ifaddrs.c and DCNet's remote `TAP_PORT`).
- Outbound DC UDP is NAT-ed to a **real host UDP socket** (READ `UdpSink::picoCallback` -> `findSocket(src_port)` -> `UdpSocket::sendto(..., dst ip, dst port)`). A socket is bound on the host on the DC's source port, or on a random port if that one is taken (READ picoppp.cpp 836-858, "address in use, using random port instead").
- Inbound: a host datagram reaching that socket is handed to the DC (READ `UdpSocket::readAsync` -> `pico_socket_sendto_extended`), with the real sender as source IP:port.
- **Both DCs are 192.168.169.2 in their own NAT.** So the game never discovers addresses: host = `127.0.0.1:P1`, client = `127.0.0.1:P2`, each sends to the other. The DC sees 127.0.0.1 as off-subnet and goes through the gateway (router option in DHCP, H2).
- **Rule that bites (READ `findSocket` is lazy):** the host socket for a DC port exists only after the DC has SENT from that port once. The first datagram aimed at a DC that never sent is dropped. So both sides send a 1 Hz hello from boot until the peer's first packet arrives (symmetric hello). H1.
- Ports: use two distinct ports (P1 host 7001, P2 client 7002, constants in the MP code). Same port on both also works (second instance gets a random host port, replies still route) but depends on start order. Pick distinct.
- Not used: GGPO (rollback, needs its own save-state loop, wrong model), Battle Cable (sec 1.3), DCNet (internet).

### 1.3 Serial: what Flycast really supports

- **Battle Cable** (`network:BattleCable=yes`): the SCIF is wired to a UDP socket, one **2-byte datagram per serial byte** `{'D', byte}`, break = `{'B'}` (READ `core/network/null_modem.h`). Peer from `network:server=ip:port`, own port `network:LocalPort` (READ option.cpp 174/186, null_modem.h createSocket). So 3,000 B/s of game data = 3,000 datagrams/s each way: fine on loopback.
- It runs at the **emulated baud** (READ `serial.cpp` `updateBaudRate`, `rxSched` scheduled by `frameSize * cyclesPerBit`): the guest sees the same 87 us a byte as hardware. No cheating the ceiling in the emulator.
- **It takes the SCIF away from the serial log.** `setupPtyPipe` only installs the console pipe if `getPipe() == nullptr` (READ serial.cpp 529-541). With Battle Cable the pipe is the net one, so the PARITYTEST serial log of that instance is gone or interleaved with game bytes. HYPOTHESIS H4 (order of installation not traced). Parity's whole workflow reads that log. This alone rules serial out for the test rig.
- Plain Flycast `Serial Console` is the stdout dump of the SCIF (READ ui/settings.cpp:78). It is one way (guest TX to host). No pipe-to-pipe between two instances without Battle Cable.

## 2. Message budget (c): 2 players, 30 Hz

30 Hz = OpenCE `TICKS_PER_SECOND` (READ `cseries/cseries.h:34`). One datagram each way per tick. All numbers are payload bytes before UDP (8) + IP (20) + Ethernet (14) = **42 B** header on the wire.

Client to host (input), 14 B:

| field | B |
|---|---|
| seq u16, ack u16 (last host tick applied) | 4 |
| buttons u16 (fire, jump, crouch, reload, melee, grenade, flashlight, action, zoom, switch) | 2 |
| move x, y s8 | 2 |
| look yaw, pitch delta s16 | 4 |
| weapon / grenade select u8, pad | 2 |

56 B on the wire x 30 = **1.7 KB/s**. Add the previous tick's input in each datagram (28 B payload) to ride over a lost packet: 2.5 KB/s, still tiny.

Host to client (snapshot), per player 32 B, header 8 B:

| per player | B |
|---|---|
| position 3 x f32 | 12 |
| velocity 3 x s16 | 6 |
| yaw u16, pitch u16 | 4 |
| anim state u8, flags u8 (fire, crouch, zoom, light, melee, alive) | 2 |
| weapon u8, ammo u8, grenades u8 | 3 |
| health u8, shield u8 | 2 |
| team/score/respawn u8 | 1 |
| pad | 2 |

2 players = 64 + 8 header = **72 B**. Events appended and resent until acked: shot (projectile spawn: type, pos, vel = 25 B), hit/damage 6 B, kill 6 B, pickup 4 B, score 4 B. Assume one event per 6 ticks average = 4 B a tick, 4 events burst = 80 B. **Budget: 76 B avg, 160 B peak, cap 200 B.** Wire avg 118 B x 30 = **3.5 KB/s**, so both directions about **5.2 KB/s = 42 kbit/s** (real BBA is 10/100, Flycast unlimited).

Serial comparison (payload plus 4 B framing, no UDP header): 18 B + 80 B a tick x 30 = 2.9 KB/s = **26 % of 11,520 B/s**, and 2.9 KB/s x 87 us = **250 ms of every second in scif_write** (busy wait, `scif.c` scif_write polls `SCFSR2 & 0x20`, KOS `scif_write`). That is 25 % of the frame budget gone before the log. Rejected.

Vehicles (later): +20 B per vehicle (pos, yaw, speed, seat flags); a 1-on-1 small map without vehicles does not need them.

One DMA note (HYPOTHESIS H5): KOS BBA uses G2 DMA for received frames above 128 B (`broadband_adapter.c` `DMA_THRESHOLD 128`). A snapshot frame is 42 + 76 = 118 B avg (PIO), 202 B on a burst (DMA). G2 DMA shares the G2 bus with the AICA: a burst could stall audio register writes. Unmeasured. Keep the average under 128 B on the wire (it is) and read AICA underruns in the first boot.

## 3. KOS side (b) and resident cost (e)

READ in `third_party/KallistiOS`:
- BBA = RTL8139C driver `kernel/arch/dreamcast/hardware/network/broadband_adapter.c` (the HIT-0400). Its RX 16 KB + TX 4 x 2 KB ring lives in the **adapter's own 32 KB**, not in main RAM (`RX_BUFFER_LEN 0x4000`, `TX_BUFFER_LEN 0x800`, `RTL_MEM`). Driver .o: text 5,140 B, bss 215 B.
- Stack: `kernel/net/` (ARP, IPv4, IPv6, ICMP, UDP, TCP, DHCP, ...). `net_init()` starts all of it, one network workqueue thread, `fs_socket_init()` (READ `net_core.c` 152-216). Enabled by `KOS_INIT_FLAGS(INIT_DEFAULT | INIT_NET)`; the repo main uses `INIT_DEFAULT` only (`src/main.c:44`), so the campaign ELF carries none of it.
- **MEASURED:** two tiny programs built with the repo's own kos-cc, `-O2`, one with `INIT_DEFAULT`, one with `INIT_DEFAULT | INIT_NET` plus `socket / bind / sendto / recvfrom / close` on a UDP socket:

| | text | data | bss | total |
|---|---|---|---|---|
| without net | 171,344 | 5,788 | 18,552 | 195,684 |
| with net + UDP socket | 242,612 | 6,620 | 24,168 | 273,400 |
| **delta** | **+71,268** | **+832** | **+5,616** | **+77,716 B (75.9 KiB)** |

- Where it goes (text of the .o files): net_tcp 15.8 KB, net_udp 6.3 KB, bba 5.1 KB, dhcp 4.2 KB, icmp6 3.7 KB, rest of net_* (arp, ipv4, frag, ipv6, ndp, icmp, multicast, input, core, crc) 12.7 KB = 47.8 KB. The other 23 KB of the 71 KB delta is the socket layer (`fs_socket`), workqueue and the libc pieces they pull; not itemised. TCP and IPv6 come along because `net_init` calls their init unconditionally. Dropping them needs a KOS patch: not proposed.
- **Heap at run time (HYPOTHESIS H6, unmeasured):** the network workqueue thread gets a default stack of `THD_STACK_SIZE 32768` (READ `arch/stack.h:47`, assuming workqueue uses the default). So about 32 KB heap more, plus per-socket queued packets (we drain every tick, depth 1-3 of at most 1.5 KB). Estimate 36-40 KB heap. First boot logs HEAP before and after `net_init`.
- **Our own net code (HYPOTHESIS H7):** message pack/unpack, snapshot apply, hello, ack: 4-8 KB text, 1-2 KB bss. Senior measures on the real SH-4 compile.
- Raw Ethernet frames would be about 7 KB instead of 78 KB, but Flycast's picoppp only forwards IP/UDP/TCP, so a non-IP frame never reaches the other instance. IP/UDP stays.
- DHCP at boot is a blocking request (`net_dhcp_request(0)` in `net_init`). Flycast answers instantly (H2). On a real LAN with no DHCP server the boot would wait; static IP needs `net_init(ip)`.
- VRAM: 0. AICA: 0 (H5 aside). Save: 0.

**MP ELF total (before our code): +78 KB resident +36-40 KB heap = about 115 KB.** Gameplay gate (end-load heap at least 2 MB free) must be re-read per MP map with the net in; no number until an MP build exists. Lead: the veto stands, this is a number to hold against it.

Serial KOS side, for the record: `scif.c` 1,725 B text + 1,044 B bss; `scif_write` busy-waits on the FIFO bit with an 800,000 loop timeout and **disables the port on timeout** (READ scif.c 308-334), so a missing peer silently turns the link off.

## 4. Design (d) and OpenCE (reference)

### 4.1 OpenCE replication (READ, Parity to confirm and extend)

`<OPENCE_SOURCE>/networking/network_server_manager.c`:
- Client sends `message_client_game_update { update_number, player_count, struct player_action actions[] }` (line 633). `struct player_action` is **0x20 B** (`game/players.h:64`).
- Server broadcasts `message_server_game_update { update_number, random_seed, game_time, player_count, player_updates[N * PLAYER_UPDATE_SIZE 0x20] }` every tick (lines 641-649, `PLAYER_UPDATE_SIZE = 0x20` at 505; `network_client_manager.c:680` asserts size `0x10 + MAXIMUM_NUMBER_OF_PLAYERS * 0x20`). The sequence number mask comment at line 507: "the top bit was the lockstep netcode's out of sync, which clients no longer set".
- Model: **input replication, server-ordered, every machine simulates the whole world** (random_seed in the update). Not state snapshots.
- OpenCE 2 players: client 8 + 32 = 40 B, server 16 + 64 = 80 B per tick. Close to the budget above (14 / 76).

### 4.2 Simplest design for the spike (Lead's pick)

- **Host = player 1** runs the whole match as today. **Client = player 2** sends input (14 B), receives snapshots, draws them, no world simulation. One authority, no determinism needed, no desync possible.
- Why not OpenCE's input replication first: needs both instances to simulate bit-identically (AI, RNG, frame-time dt, physics order). The port is not built for that (HYPOTHESIS H8; the sim is dt-driven on a free-running clock). Two Flycasts do not run at exactly the same speed either. Snapshots shrug that off.
- Client latency: input to host (one frame), snapshot back (one frame) = 2 frames = about 66 ms at 30 Hz on loopback plus render. No prediction in v1. Add local prediction of the client's own movement later if it feels bad.
- Interpolation: hold the last two snapshots, draw the remote player between them (one tick behind).
- Reliability: UDP, sequence + ack, events resent until acked, hello until first packet (sec 1.2).
- **Departure from OpenCE:** state snapshots instead of input replication = tracker row (DEPARTURE + reason: determinism not available on the port, 2 players, LAN only). Lead rules (plan sec 3 last bullet).

## 5. Unknowns, all HYPOTHESIS until Parity boots one PARITYTEST image

| id | what | how it dies |
|---|---|---|
| H1 | loopback UDP delivers between two Flycast copies, hello-first rule holds | two copies, one KOS test ELF sending 5 datagrams each way |
| H2 | pico DHCP gives the KOS BBA an IP and the router, so 127.0.0.1 routes | same ELF: print `net_default_dev->ip_addr` and gateway |
| H3 | two Flycast windows open side by side, no lock, separate emu.cfg | open both |
| H4 | Battle Cable pipe vs serial-console pipe order (serial log kept or lost) | only if serial is ever reconsidered |
| H5 | G2 DMA on received bursts stalls AICA | watch AICA under a 200 B burst |
| H6 | heap after `net_init` (32 KB thread stack) | HEAP row before and after |
| H7 | our net code size | Senior real SH-4 compile |
| H8 | sim determinism (only if input replication is ever wanted) | not needed for snapshots |

Smallest proof (no game code): a 30-line KOS test ELF in the existing PARITYTEST route that does DHCP, hello, echo, and prints the numbers above. It also gives H1, H2, H5, H6 in one boot.

## 6. Next steps (for Lead's ruling)

1. Rule: BBA + UDP + host-authoritative snapshots (departure row).
2. Parity: the one proof boot above (two Flycast copies, flags in sec 1.1).
3. Senior: NET module in the MP ELF only, behind `INIT_NET` in the MP main; Junior measures the real SH-4 delta after.
4. Autoplay hook (plan sec 3, Parity spec) so both instances are driven by script, not by hand.
