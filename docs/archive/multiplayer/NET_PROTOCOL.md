# NET PROTOCOL: the MULTIPLAYER wire format (F-NET-TRANSPORT, 2026-11-03)

Source of truth: `src/net_proto.h` (pure C: no socket, no clock; host tested by `tests/test_net.py`). The link (socket, BBA / modem bring-up) is `src/net.h`. Change the code and this table in the same change; any wire change bumps `NET_PROTO` (now 2: HELLO 6 -> 23 B and WELCOME 12 -> 27 B, 2026-11-03, Senior). The host checks proto and build on the first 6 bytes of any HELLO (`NET_HELLO_MIN`) before its length, so an older guest is told DIFFERENT VERSION, never silence.

## Topology and transport

- One host, one guest in v1 (star: the guest talks only to the host). Player count is one constant, `NET_MAX_PLAYERS` (2): nothing on the wire assumes 2 (WELCOME carries the guest's slot and the host's count), so a host for more players (OpenCE allows more machines; LAN with several players is the goal) keeps one session per guest. One UDP socket each side, non-blocking, drained once per frame. Host port 5150, guest port 5151: OpenCE's own (`NETWORK_GAME_SERVER_PORT` 0x141E, `NETWORK_GAME_CLIENT_PORT` 0x141F, `networking/network_game_protocol.h:15-16`); editable on the JOIN / HOST page.
- Same packets over the BBA (Ethernet, DHCP or static) and the modem (PPP through DreamPi). A host behind a router or DreamPi needs UDP 5150 forwarded to the console.
- Unreliable datagrams. Every packet carries a sequence number and acks the last 16 it got, so the game can see loss and resend what must arrive (events, later).
- Why not OpenCE's TCP + UDP pair (`network_connection.c:240-268`): a lost TCP segment stalls everything behind it, which a 33.6k modem cannot hide (F-NET-SNAPSHOT row, DEPARTURE).

## Header (every packet, 10 B, little-endian)

| Offset | Size | Field | Meaning |
|---|---|---|---|
| 0 | 2 | magic | `0x4E44` ("DN"); anything else on the port is dropped |
| 2 | 1 | kind | message kind, table below |
| 3 | 1 | flags | 0 in v1, ignored on receive |
| 4 | 2 | seq | sender's packet number, +1 per packet, wraps at 65536 |
| 6 | 2 | ack | newest seq received from the other side (0 before it has received any) |
| 8 | 2 | ack bits | bit n set = seq `ack - 1 - n` also received (16 seqs behind `ack`) |

Payload after the header: at most 200 B (`NET_MAX_PAYLOAD`), so a packet is at most 210 B (under the 576 B IPv4 minimum MTU). A datagram shorter than 10 B, longer than 210 B, with a wrong magic or a kind outside 1-8 is dropped without a trace.

Receive window: the first accepted packet starts it; a newer seq slides it (skipped seqs count as lost, a late arrival inside the 16 gives one back); a repeat is a dup and is dropped; a seq more than 16 behind is late and dropped. A jump of more than 16 clears all ack bits. The window only moves for a kind the receiver accepts in its state (table below), so a stray packet never shifts the acks.

## Messages

| Kind | Name | Dir | Payload | When |
|---|---|---|---|---|
| 1 | HELLO | guest -> host | proto u8, link u8 (BBA / modem), build hash u32, colour u8, callsign 12 B, session nonce u32 (23 B) | every 500 ms until WELCOME / REJECT; give up after 10 s. A host accepts it from a stranger (join) and from the joined guest (WELCOME was lost) |
| 2 | WELCOME | host -> guest | slot u8, map u8, game type u8, score u8, seed u32, map crc u32, players u8 (the host's `NET_MAX_PLAYERS`), host link u8, host colour u8, host callsign 12 B (27 B) | answer to a good HELLO (again if HELLO repeats); a guest takes it only while joining |
| 3 | REJECT | host -> guest | reason u8 (1 B) | proto old / new, build differs, host full or quit. Sent to the sender of the HELLO, also to a stranger while a guest is joined (it does not disturb that guest); a guest takes it only while joining |
| 4 | PING | both | sender ms u32 (4 B) | once a second when joined (also the keep-alive) |
| 5 | PONG | both | the PING's ms echoed (4 B) | answer to PING; rtt = now - echoed ms, smoothed 1/8; a sample over 15 s or from the future is dropped |
| 6 | BYE | both | reason u8 (1 B; none = quit) | leaving (quit, map data differs). The sender sends it 3 times (BYE is not acked; the copies drop as dups), only while joined or joining |
| 7 | INPUT | guest -> host | player u8, weapon s8, grenade s8, zoom s8, tick u32, host_time u32, buttons u16 x 4 (newest first), yaw u16, pitch u16, throttle i / j s8, trigger u8, pad u8 (28 B; see INPUT below) | BBA every tick (30 Hz), modem every 2nd tick (15 Hz); the host takes it once joined |
| 8 | SNAP | host -> guest | game tick u32, then 37 B a player (see SNAP below; 2 players 78 B) | BBA 30 Hz, modem 10 Hz; the guest takes it once joined, never while joining |

Callsign: the player's profile name, at most 11 characters in a 12 byte field, zero padded, the last byte always 0 (OpenCE's network player name, players.c:1255-1256, max 0xB; Parity 2026-11-03); empty is sent as SPARTAN (CE has no default player name; SPARTAN is the human default of MP_BOT_NAMES.md, Lead 2026-11-03); a byte outside ' '..'~' reads as '?' (the menu font has no glyph for it). Colour: a HUE 0-255 now (outpost_profile.h opp_colour_argb): the team's in team games (RED 0, BLUE 170; OpenCE `game_engine.c:7320`), else the profile's; the sender picks it. The CUSTOMISE slice changes its meaning to an armour index 0-17 (OpenCE profile_color_table) + gender in bit 7: a wire change, so from the first shipped image it bumps `NET_PROTO`, and the receiver then clamps the index to 17 (Parity 2026-11-03). The JOIN page shows the host's game type, map and score limit from WELCOME, before START (a query before joining is a later item).

Reasons: 1 old proto, 2 new proto, 3 build differs, 4 full, 5 closed, 6 map data differs, 7 game type, 8 quit (0 = none). Sent today: 1-4 in REJECT, 6 and 8 in BYE; 5 and 7 are reserved (a host that quit answers 4).

The guest compares WELCOME's map crc with its own disc's map data and leaves with BYE 6 on a mismatch. A peer silent for 15 s is dropped (OpenCE `network_client_manager.c:412-415`, `network_server_manager.c:531-536`); the join itself must finish in 10 s.

## Timers and host states

| Timer | Value | Where |
|---|---|---|
| HELLO repeat | 500 ms | guest, while joining |
| Join limit | 10 s | guest, then state TIMEOUT |
| PING | 1 s | both, once joined |
| Drop | 15 s without an accepted packet | both, once joined, then state LOST |

A host takes a new guest while waiting, and again after LOST (guest silent) or after the guest's BYE. It answers REJECT 4 (full) while a guest is joined, and after it sent its own BYE.

- Rejoin: a guest whose line dropped and came back inside the host's 15 s drop timer starts a new session: a restarted seq and a new nonce (from its ms clock, never 0). The host takes a HELLO from its joined guest with a nonce other than the one it joined with as a new join (build check again, window restarts), at any seq distance: a seq-only rule (more than 16 behind) missed a guest that dropped after a handful of packets (haiku review 2026-11-03). The same nonce is a repeat (WELCOME lost) or a late packet. Known limit (haiku review 2026-11-03, accepted): a copy of the old session's HELLO delayed past the new session's WELCOME (a redial inside the drop timer, then a very late datagram) resets the host to the old nonce; the guest is dropped at 15 s and joins again.

## Link lifetime (src/net.h, src/net/net_kos.c)

- Opened at HOST / JOIN (DHCP on the BBA, or dial + PPP on the modem, on a work thread; the frame never waits). Kept across net matches, across HOST <-> JOIN and across B on those pages (Lead ruling 2026-11-03): only the socket moves to the other role's port (`net_link_set_port`, no second dial). On dial-up the phone line stays busy while the player is on the MULTIPLAYER page.
- Closed when the player leaves MULTIPLAYER, starts an offline (bots) match, or on an error (also a dropped modem line). One open per player action, never a redial loop.
- The close also runs on a thread (the modem hang-up alone sleeps up to 7 s): state `NET_L_CLOSING`, then `NET_L_DOWN` when a later `net_link_state()` sees it done. Send and recv refuse from `CLOSING` on; a new open waits for `DOWN`. Asked during the bring-up (a dial waits up to 60 s) the close starts once the bring-up is done.
- The keep-alive is the session's PING (1 s), so it exists only while a session exists (joined, between matches too). In the lobby, or a host waiting for a guest, nothing is sent: a DreamPi has no idle timer, a real ISP may hang up after some minutes idle (the line drop shows as `NET_E_LINK_LOST`).
- Every open sends one 1-byte datagram to the gateway's UDP port 9 (discard) from the game port, so Flycast's NAT opens the PC-side socket before the first HELLO; a real LAN or ISP drops it.
- Modem sends go through our own PPP device: KOS's loops forever on a dropped line (`ppp_modem.c:42`). A send runs on the game thread, so ours never waits: one write into the modem's 1 KB ring, a packet that does not fit (or no carrier) is dropped at once. Drops are counted and shown in the `NET link: closed` serial row. The sender keeps the modem rate under the ring: SNAP 10 Hz, INPUT 15 Hz.
- Open refuses with `NET_E_NOMEM` under about 132 KB heap free (BBA 116 KB + the work thread's 16 KB). A close whose thread cannot start stays `CLOSING` and tries again each frame; the hang-up never runs on the game thread.
- KOS libppp never joins its thread on shutdown (`ppp.c:686-715`): the link finds that thread, ends it (PPP dead phase) and joins it, so its 32 KB stack comes back. If it is not found, 32 KB stays per dial (the `NET link: up` serial row says which). The work thread and the PPP thread run one priority below the game thread, so their busy waits (dial, PPP poll) take the frame's idle time, not the frame.

## What the menu reads (src/net_play.h)

The MULTIPLAYER pages reach it through src/net/menu_net.c (MP ELF only): one net_play_t, polled once a frame into `menu_t.mp_net`.

| Call | Gives |
|---|---|
| `net_play_poll` | once a frame: `NET_PLAY_*` (CONNECTING, LINK_FAILED, WAITING, JOINING, JOINED, PEER_QUIET, REFUSED, NO_ANSWER, LOST, ENDED, CLOSING) |
| `net_play_indicator` | the dot: `NET_IND_*` (NONE, CONNECTING, WAITING, JOINING, ONLINE, LOST, LEAVING), quality, ping ms |
| `net_play_slots` | the plates, `NET_MAX_PLAYERS` of them: present, host, you, link, colour, quality, ping, callsign; slot 0 the host |
| `net_play_take_lost` | CONNECTION LOST, once: the link failed or dropped in a session, or the guest lost the host |
| `net_play_link_busy`, `net_play_joined` | the LEAVE MULTIPLAYER confirm (a link to close; the other player is dropped too) |
| `net_play_end` / `net_play_leave` | B on HOST / JOIN (BYE, the link stays) / leaving MULTIPLAYER or an offline match (BYE, then the link closes) |

- After `NET_PLAY_LINK_FAILED` the menu calls `net_play_leave()` before HOST / JOIN again (Senior): host / join refuse a failed link, so a dead line never redials in a loop.
- Status map (Lead ruling 2026-11-03): link failed / lost = CONNECTION LOST, back to the lobby (no auto retry); joining = waiting up to 10 s for the host; the peer silent over 5 s while joined (`NET_PLAY_PEER_QUIET`) = waiting for the other player, until the 15 s drop.
- Serial rows: one per session event, plus `NET <r> link lost: error <n>, in session yes|no` once when the link fails after the session started (a dead PPP shows in the log); the 1 Hz traffic row (verbose only) `NET <r> ms=<link clock> rtt=<srtt> q=<quality> txB/s rxB/s pkts lost late dup drop` (`ms=` is the link clock; the test plan's `t=` is the game tick).

## Link quality (menu indicator, Lead ruling 2026-11-03)

- Computed once a second (the 1 Hz traffic window), read by the menu as one byte a frame. Inputs: srtt, loss in the window (lost / (rx + lost)), ms since the last packet, modem sends dropped.
- The colour means "good for this link"; the real ping in ms is always shown next to the dot (the number is the truth).

| Link | GOOD (green) | OKAY (yellow) | BAD (red) |
|---|---|---|---|
| BBA | srtt <= 80 ms, loss < 2 %, last packet < 1.5 s, 0 drops | srtt <= 200 ms, loss < 10 %, last packet < 5 s | anything worse |
| DIAL-UP | srtt <= 250 ms, loss < 2 %, last packet < 1.5 s, 0 drops | srtt <= 450 ms, loss < 10 %, last packet < 5 s | anything worse |

- Mixed (one end on each): both ends use the DIAL-UP table. Drops two windows running cap it at OKAY. Worse shows at once, better only after 2 s steady. A host with no guest yet reads GOOD (nothing to measure).

## INPUT (step 5a, src/net_input.h)

OpenCE `struct distributed_player_input` (port/linux/game/network_distributed.c:330-348) with the action in `distributed_relayed_action`'s smaller form (:354-369): 28 B in place of 52 B (Parity PASS 2026-11-03).

| Field | Bytes | OpenCE | Note |
|---|---|---|---|
| player | 1 | C | the guest's own slot; the host drops any other (distributed_machine_has_player :2428) |
| weapon, grenade, zoom | 3 | ADAPT | s8, -1 none (player_action shorts) |
| tick | 4 | C | the guest's game tick |
| host_time | 4 | C | newest host tick the guest has had a SNAP of, 0xFFFFFFFF none: the host's rtt in ticks (avg 1/8, dev 1/4, clamp 0..60, :2455-2476) |
| buttons x 4 | 8 | C | control_flags of this tick and the 3 before, newest first (DISTRIBUTED_INPUT_HISTORY 4) |
| yaw, pitch | 4 | ADAPT | turns x 65536 (distributed_angle_pack :850) |
| throttle i / j, trigger | 3 | ADAPT | s8 of 127, u8 of 255, floor(x * scale + 0.5); the host PINs -1..1 / 0..1 |
| pad | 1 | | 0 |
| structure_bsp_index | 0 | DEPARTURE | co-op only; MP has one BSP |

The host (player_queues_new.c:1096-1145, 441-463): a tick not newer than the last is dropped whole; else the buttons of every tick since the last (at most 4, the first message its own tick only) are ORed into pending and the action is the newest, held for a tick with no message (so the modem's 15 Hz is OpenCE's own rule). An action out of range (weapon not -1 / 0..3, grenade not -1 / 0..1, zoom below -1) is ignored whole. No input for 10 ticks: the player stands still, buttons and trigger let go, facing kept.

## SNAP (step 5b, src/net_snap.h)

OpenCE `struct distributed_unit_state` (port/linux/game/network_distributed.c:295-326, filled at :1355-1420), one entry a player after the game tick; the count is the payload length (5 entries fit at most). Parity PASS 2026-11-03.

| Field | Bytes | OpenCE | Note |
|---|---|---|---|
| player, flags, killer, unit flags | 4 | C | flags in OpenCE's bit order (:207-224: alive, placed, friendly fire, killed by vehicle, shield depleted / charging / over charging, predicted); killer 0xFF none; unit flags camouflaged, super camouflaged |
| position | 12 | C | f32 x 3; the guest skips an entry not finite or past 32768 wu (distributed_point_valid) |
| velocity | 6 | C | s16 x 3 of 1/1024 wu a tick, clamp +-32767 |
| yaw, pitch | 4 | ADAPT | turns x 65536 in place of forward (+ up) vectors: bipeds; vehicles keep the vectors when they go on the net |
| body, shield | 4 | C | u16 FRACTION x 16384 (body 0..1, shield 0..3 overshield); ours is a percent, sent as percent / 100 |
| weapon | 1 | ADAPT | s8 held weapon -1 / 0..3, in place of _distributed_message_inventories |
| buttons | 2 | ADAPT | the control_flags the host ran, in place of _distributed_message_relayed_actions: others' jump / crouch / melee / grenade / flashlight / fire (Lead 2026-11-03) |
| predicted_time | 2 | C | low 16 bits of the guest tick (step 5c) |
| camouflage | 1 | C | of 255, floor(x * 255 + 0.5) |
| pad | 1 | | 0 |
| current / recent body / shield damage | 0 | DEPARTURE | visual only (shield flare, HUD flash); 8 B a player to restore. The guest never runs its own shield recharge |

The guest takes the newest host tick only (an older or repeated SNAP is dropped whole) and skips an entry whose player, killer or weapon is out of range.

## Budget (2 players)

| Link | Host -> guest | Guest -> host |
|---|---|---|
| BBA, 30 Hz | SNAP 78 B + 10 B header + 42 B Ethernet / IP / UDP = 3.9 KB/s | INPUT 28 B + 10 B + 42 B = 2.4 KB/s |
| Modem, SNAP 10 Hz / INPUT 15 Hz | 78 B + 10 B + 36 B PPP / IP / UDP = 1.2 KB/s | 28 B + 10 B + 36 B = 1.1 KB/s |

Gate (NETPLAY_TEST_PLAN sec 5, Parity 2026-11-03): payload + session header, both ways, 5.2 KB/s at most. BBA: (28 + 10) x 30 + (78 + 10) x 30 = 3.8 KB/s. The NET rows' txB/s count the same. OpenCE sends both every tick; the modem rates are an ADAPT for bandwidth (F-NET-SNAPSHOT).

A 33.6k modem carries about 3 KB/s each way.
