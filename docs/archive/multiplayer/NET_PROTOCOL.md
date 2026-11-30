# NET PROTOCOL: the MULTIPLAYER wire format (F-NET-TRANSPORT, 2026-11-03)

Source of truth: `src/net_proto.h` and `src/net_pregame.h` (pure C; host tests in `tests/test_net.py`). Protocol v3 is the default: it adds PREGAME without changing v2's HELLO/WELCOME layouts. Explicit v1 and v2 compatibility must be selected on both peers before the first packet; neither sends or accepts PREGAME. There is no automatic downgrade. All versions require matching executable fingerprints; selecting a legacy mode does not make arbitrary old builds compatible. v2/v3 HELLO is 23 B and WELCOME 27 B; v1 retains its 6 B HELLO and 12 B WELCOME. Source/host integration is not target or playable-match acceptance.

**Colour byte in HELLO, WELCOME and ROSTER (Build 13, 2026-11-05, no NET_PROTO step: Build 13 not shipped, layouts unchanged):** bits 0-4 CUSTOMISE armour row, bit 5 SEX female, bit 6 host resolved for a team game, bit 7 team asked is blue. Every older "colour" hue below is history. `src/net_roster.h`.

**NET_PROTO 8 (2026-11-30, F-LOBBY16, DCE-to-DCE wire only; Delta and OpenCE paths untouched, Delta has no READY): the READY toggle. PREGAME payload byte 3 bit 0 = the guest's "I am set" (host sends 0; host accepts it only from a guest in phase READY..before LOAD; bits 1-7 stay refused; payload stays 16 B). ROSTER entry byte 0 (14 B entry unchanged): bit 7 = ready, bits 0-1 = link, bits 5-6 reserved (host-measured link quality, b27); the parse masks the link (NET_ROSTER_LINK_MASK) so every reader still compares NET_LINK_*. The host counts as ready. START needs every joined guest checked AND set; NOT READY takes it back; cleared on guest join/leave, new session or rules, and ignored after the host's LOAD. A v7 console is refused at HELLO (NET_R_OLD / NET_R_NEW, shown as DIFFERENT VERSION). Cost 0 B wire growth, +0 B state (net_play_slot_t pad byte, net_pregame_t bitfields, still 24 B). Everything below is v7 and older.**

**NET_PROTO 7 (2026-11-05, Build 14: feature/b14-modes, feature/b14-modes2 and feature/b14-rejoin as one number; not shipped, so King and Race took no step, feature/build14) is the match wire: NET_PROTO 6 plus both "v7" parts below. Read them, "Player limits" and "v5". Every 2-player layout further down is history, kept for the older explicit modes and their reasoning.**

## v7, part 1: rejoin and late join (F-NET-REJOIN, src/net_play.h, src/mp_lobby.h)

Wire changes of this part, two only (part 2 has the other two):

- **HELLO** gains `last nonce` u32 at offset 23 (27 B): this console's last match session, 0 none. A host reads a 23 B HELLO as none.
- **ROSTER runs during RUN.** `version` is ordered, wrap safe: a guest refuses an older one. Each change is sent at once and repeats every 500 ms, 8 copies, then silence. A new SNAP and RULES size follows `humans + bots`; a guest drops the ones that do not fit its list until the list lands.

Host rules, from RUN on:

| Event | Result |
|---|---|
| Guest silent under 15 s (modem stall) | Nothing changes. It keeps its seat, its body stands. Host test: 12 s |
| Guest silent 15 s, or a known address with a new nonce | Slot **held 120 s** (`NET_HOLD_MS`): body out, off the scoreboard, numbers kept, nobody else sits. Counted to its next HELLO, since a redial takes up to 60 s |
| Guest said BYE | Slot free at once, as Build 13 |
| HELLO naming a held slot's nonce, or the same name and colour byte (a reset console; never the default name SPARTAN) | Back in that slot: name, colour, score, kills, deaths, team kept. Limits judged again |
| HELLO from anyone else, late joins on, room under the limits | Takes the lowest free human slot, else the first bot's slot (humans + 1, bots - 1, same size), else one more player (size + 1). Starts at 0, team of the bot it replaced, or the smaller side |
| Otherwise | REJECT 4 full, or 5 closed. Existing pop-up |
| Match decided | Rejoin and join close, listing stops |

A console not yet seated runs its own barrier: WELCOME, READY, LOAD (with the list as it will read), LOADED, then the host seats it, bumps the version, says RUN. The bot in its slot plays until then. The others are never paused and see nothing of it but the new list. 150 s to load (`NET_LATE_LOAD_MS`), then it is dropped and a claimed slot is held again. A host alone with a held slot plays on until the hold ends.

State arrives through existing messages: SNAP (clock, poses, own block), RULES (scores, in-game mask), ITEMS (shown spots), the vehicle trailer (live mask each second, resting vehicles a keyframe at a time). Spawn: the rules' own gate, within about 1 s. Dial-up: no bots are trimmed in a running match; a console whose join would pass the player limit is refused. A rejoin may not break it either.

**Listing** (`mp_lobby_publish_mode`). Same row, same relay allocation for the whole match. Lobby: PUT each 30 s as before. Map load: held, no TLS. RUN: PUT only while a slot is free or held; otherwise held, row ages out in 90 s, and a modem host with its guest puts no TLS on the line. `players` counts connected consoles and those loading, not held slots, so a held slot's owner can still pick the row; a stranger who tries gets REJECT 4. Worker below game priority in a match. The relay hello goes on throughout. **No relay or directory change needed**: admission, channels and row fields are unchanged; `network_version` stays 4 and the build value keeps old images out.

Cost: ROSTER at 4 consoles 70 + 46 = 116 B a frame, 8 copies = 928 B one time per seat, CALCULATED, on each guest. A loading console: PREGAME 4 Hz + ROSTER 4 Hz, 16 + 46 + 116 B x 4 = 712 B/s to it only. HELLO + 4 B. A seat that adds a player adds 25 B to each SNAP, the size the limits already allow.

## Player limits (src/net_limits.h, F-NET-PLAYERS)

| Limit | Value | Why |
|---|---|---|
| Players, wire slots | 8 (`NET_MAX_PLAYERS`) | the offline match's `MP_MAX_PLAYERS` |
| Consoles, broadband host | 4 (`NET_MAX_HUMANS`), host included | RAM and bytes allow more; host CPU with N remote bodies has no console number yet, so it does not rise before one |
| Bots | fill to 8, host only | guests see them through SNAP; 25 B a SNAP, as a remote console |
| Any modem in the match, vehicles off | 4 players, bots count | user rule 2026-11-05 |
| Any modem in the match, vehicles on | 2 players, bots count | user rule 2026-11-05 |
| Modem host (F-DC-HOST-BBA-LIST, 2026-11-23) | itself + 1 guest, **no bots** (roster flags bit 5 `NET_LIMIT_ONE_V_ONE`: total 2), the menu fixes SLAYER, score 10, no vehicles | two guests are over 33.6k both ways, below |
| Broadband host, ALLOW MODEM on | the dial-up limits from the first console (4 players, bots count, no vehicles: the menu forces them) | the host's choice, so nobody is cut by the mode later |
| Broadband host, ALLOW MODEM off (default) | a modem HELLO is refused FULL (REJECT reason 4) | the host judges, `net_limit_modem_ok` |

The rule is one pure function set: the host judges at every HELLO and at START, ROSTER and the listing's `capacity` and `flags` say the result, a modem client's listing hides what it could not join (the host still judges).

- Modem console, broadband lobby, room under the rule, host has ALLOW MODEM on: **the mode applies** (it applied from the first console). It joins, bots are trimmed so the total stays inside. The mode goes off when it leaves before START.
- Modem console and the humans already at the limit, or vehicles on and it would make more than 2: **refused**, REJECT reason 4 (the existing pop-up, no new words).
- Broadband console and the mode on: same limit.

Modem numbers, CALCULATED, one frame = payload + 46 (session head 10, UDP/IP 28, PPP about 8), never measured on a line:

| Players | SNAP frame | Host to one guest, 7.5 Hz SNAP + DAMAGE 515, ITEMS 66, RULES 178, PING+PONG 100, BLAST at its cap 114 | Margin of 3,360 (33.6k) | Of 2,640 (26.4k) |
|---|---|---|---|---|
| 2, two vehicles moving, any type (240 B frame with trailer) | 157 | 2,773 | 587 | 133 over only with blasts at the cap |
| 2, a full trailer: three vehicles moving, the third knocked (276 B frame) | 157 | 3,043 | 317 | 403 over with blasts at the cap, 289 over without |
| 2, no vehicles | 157 | 2,150 | 1,210 | fits |
| 4, no vehicles | 207 | 2,525 | 835 | fits |

MEASURED 2026-11-06 (F-NET-VEH-OFF), 4 Flycasts, modem rates, Blood Gulch, vehicles off, no real line, no kills: host to guest worst 2,200 B/s, guest to host worst 1,836 B/s, same count of 46 less the 10 B head already in the payload.

All CALCULATED. Above the rule, for reference: 5 players 232 B frame, 2,713; 8 players 307 B, 3,275, margin 85, not allowed by the rule.

Bots count: a bot costs a SNAP what a console costs. Guest to host is INPUT 106 x 15 + ACK 155 + PING+PONG 100 = 1,845 B/s at any size. A modem host with two guests sends 3,113 only with SNAP at 5 Hz and receives 3,690: not offered.

Broadband, MEASURED on a PC over real UDP (`tools/net_pc/net_match_sim.c`, session bytes without UDP/IP, 30 Hz SNAP, RULES 1 Hz, no DAMAGE): 2 players 3,706 B/s to each guest, 5 players 5,940, 8 players 8,173. With Ethernet + IP + UDP 42 B a frame add about 1,300 B/s. Host upload with 3 guests at 8 players is about 28 KB/s. Console CPU for the host and real BBA throughput remain unmeasured.

## v7, part 2: CTF, Oddball, King, Crazy King, Race (src/mp_net_modes.h, F-NET-MODES)

Host runs the rules. WELCOME's game type: 0 Slayer, 1 Team Slayer, 2 CTF, 3 King, 4 Crazy King, 5 Oddball, 6 Race (MP_TYPE_*), `net_game_valid`; others get the existing refusal. Score byte: kills, captures (1, 3, 5, 10, 15), minutes (1, 2, 5, 10, 15), laps (1, 3, 5, 10, 15, 25).

- SNAP: unit flags bit 4 `NET_SNAP_CARRIER`: this player holds the other team's flag, or the ball. No new byte.
- RULES, every type but Slayer, after the player rows:

| Field | Bytes | Meaning |
|---|---|---|
| events, lying | 1 | low 4 bits events (0..6), high 4 bits lying mask |
| away | 1 | bit i: flag i handled, or the ball is out. Lying must be inside away |
| position | 6 x lying bits | s16 x 3 at 1/32 wu |
| hill, on hill | 2, King and Crazy King only | place in the map's hill list u8; bit per wire slot on the hill |
| event | 6 x events | sequence u8, sound u8 (0xFF none), string u8 (0 none), a s8, b s16 |

Whole or dropped. Per guest: only its events, newest 6, under 3 s old, so each repeats in later RULES and a guest plays each sequence once. a is a wire slot, a score on the score lines, or a lap on Race lines; b a lap time in hundredths. Race sends no state: score is laps * 33 + flags this lap, and in order, so a guest rebuilds both. Slayer sends no trailer.

Measured, Flycast over a UDP relay, session bytes, RULES kind only: CTF 2 consoles 78 to 89 B/s, Oddball 2 consoles 226 B/s (a held ball changes the score each tick, so 4 RULES a second at the BBA cap), CTF with 2 bots 83 B/s, Oddball with 2 bots 239 B/s. King and Crazy King 2 consoles with someone on the hill 320 B/s at the BBA cap (a mean of 232 to 246 over a run), 84 B/s with the hill empty; Race with flags touched by test code twice a second 276 B/s, 82 B/s between touches, with 2 bots. Modem, CALCULATED: F-NET-MODEM-LIMITS.

## v5: what changed from v4 (src/net_proto.h, src/net_roster.h, src/mp_authority.h)

Old images are refused by the HELLO version check and by directory version (`NET_DIRECTORY_VERSION` 4: an old PUT is refused, an old row filtered, so image and directory must go together).

- **Header flags byte = relay channel.** 0 direct. A relay stamps the guest's channel on the way to the host and reads and clears it on the way out. A host keys a guest by (ip, port, channel). Channel 0 from a host reaches the allocation's only guest, or nobody.
- **`NET_MAX_PAYLOAD` 400** (was 200). A packet at most 410 B, under the IPv4 minimum of 576 B with its headers.
- **WELCOME** layout unchanged. `slot` is the lobby place, `players` the capacity for this console.
- **PREGAME** byte 2 is the ROSTER version: a guest takes LOAD only with that list.
- **Host with N guests.** One `net_session_t` per guest, one pregame per guest. START needs every guest READY and locks the roster. RUN needs the host and every guest still here LOADED; 60 s after the first machine finished, a late guest is dropped and the rest play; a late host, or nobody left and no bots, ends it.
- **After the lock** a new console gets REJECT reason 5 until RUN; from RUN, v7 above. No host migration.
- **A guest gone in a match** (BYE or 15 s silence): body removed, `in_game` 0, off the scoreboard, UNIT_GONE in the next SNAP. Host and bots play on. No guests, no bots and no held slot ends the match. Host gone ends it for all.

### New messages

| Kind | Name | Dir | Payload | When |
|---|---|---|---|---|
| 13 | ROSTER | host -> each guest | nonce u32, seed u32, version u8, you u8, humans u8, bots u8, capacity u8, flags u8, then per console link u8, colour u8, name 12 B (14 + 14 x humans B, 70 B at 4) | on change, 1 Hz in the lobby, 4 Hz from LOAD until RUN |
| 14 | RULES | host -> each guest | tag u32, tick u32, in-game mask u8, count u8, team score s32 x 2, per player score s32, kills, deaths, suicides, betrayals u16, team u8 (18 + 13 x n B, 122 B at 8) | on change at most every 200 ms (modem 500), 1 Hz repeat; whole state |

Slots: host wire 0, guests 1..H-1 by place, bots H..n-1. A guest's local 0 is itself: `mp_snapshot_slot(me, x)` swaps 0 and me and leaves the rest. Its own inverse; it is the old host/guest swap for any seat.

### SNAP, per guest (src/mp_authority.h)

| Part | Bytes | Fields |
|---|---|---|
| Head | 12 | tick u32, tag u32 (guest nonce xor seed), postgame ticks u16, over u8, count u8 |
| Own block | 36 | life u32, respawn s32, speed f32, two weapons x 7 B (kind + overheated, mag u16, reserve u16, heat u8, age u8), reload, cooldown, charge u16, team u8, grenades + plasma << 4, grenade type u8, zoom s8 |
| Own pose | 37 | the full entry below: prediction needs the precision |
| Each other player | 24 | player, flags, life low byte, unit flags, position s24 x 3 at 1/256 wu, velocity s8 x 3 at 1/128 wu a tick, yaw u16, pitch u8, body u8 x 255, shield u8 x 85, weapon kind u8 (0xFF none), buttons u8, camo u8 (dead: killer) |

Exact length 86 + 25 x (n - 1): 111 B at 2, 161 B at 4, 261 B at 8. Scores moved to RULES; a guest's own inventory stays in SNAP because it must commit with its own life. Every player appears exactly once; a malformed packet changes nothing.

Unit flags bit 3 `NET_SNAP_UNIT_GONE`: no body for that slot now. v7: it may come back with a new life.

### Memory

`mp_online_t` sits at the end of `mp_run_t` and is allocated only online; the bots' `mp_nav_work_t` (17,416 B) is appended only where bots run (offline, or a host with bots). A guest pays for neither remote rows it does not use (guest fields share a union with `remote[]`) nor the bots' A*. Sizes and the resident change are in the F-NET-PLAYERS row.

## Topology and transport

- Older text: one host and one guest in versions before 5 (star: the guest talks only to the host). v5 keeps the star with up to 3 guests. One UDP socket per side, non-blocking, drained once per frame. Host port 5150, guest port 5151: OpenCE's own (`NETWORK_GAME_SERVER_PORT` 0x141E, `NETWORK_GAME_CLIENT_PORT` 0x141F, `networking/network_game_protocol.h:15-16`); editable on the JOIN / HOST page.
- Same packets over the BBA (Ethernet, DHCP or static) and the modem (PPP through DreamPi). A host behind a router or DreamPi needs UDP 5150 forwarded to the console.
- Unreliable datagrams. Every packet carries a sequence number and acks the last 16 it got, so the game can see loss and resend what must arrive (events, later).
- Why not OpenCE's TCP + UDP pair (`network_connection.c:240-268`): a lost TCP segment stalls everything behind it, which a 33.6k modem cannot hide (F-NET-SNAPSHOT row, DEPARTURE).

## Header (every packet, 10 B, little-endian)

| Offset | Size | Field | Meaning |
|---|---|---|---|
| 0 | 2 | magic | `0x4E44` ("DN"); anything else on the port is dropped |
| 2 | 1 | kind | message kind, table below |
| 3 | 1 | flags | v5: relay channel, 0 direct (above). Older: 0, ignored on receive |
| 4 | 2 | seq | sender's packet number, +1 per packet, wraps at 65536 |
| 6 | 2 | ack | newest seq received from the other side (0 before it has received any) |
| 8 | 2 | ack bits | bit n set = seq `ack - 1 - n` also received (16 seqs behind `ack`) |

Payload after the header: at most 313 B (`NET_MAX_PAYLOAD`: 200 B match state + 113 B vehicle trailer, v5), so a packet is at most 323 B (under the 576 B IPv4 minimum MTU). A datagram shorter than 10 B, longer than 210 B, with a wrong magic or a kind outside 1-9 is dropped without a trace. Legacy sessions additionally reject kind 9 before moving the receive window.

Receive window: the first accepted packet starts it; a newer seq slides it (skipped seqs count as lost, a late arrival inside the 16 gives one back); a repeat is a dup and is dropped; a seq more than 16 behind is late and dropped. A jump of more than 16 clears all ack bits. The window only moves for a kind the receiver accepts in its state (table below), so a stray packet never shifts the acks.

## Messages

| Kind | Name | Dir | Payload | When |
|---|---|---|---|---|
| 1 | HELLO | guest -> host | proto u8, link u8 (BBA / modem), build hash u32, colour u8, callsign 12 B, session nonce u32 (23 B) | v2: every 500 ms until WELCOME / REJECT; give up after 10 s. A host accepts it from a stranger (join) and from the joined guest (WELCOME was lost) |
| 2 | WELCOME | host -> guest | slot u8, map u8, game type u8, score u8, seed u32, map crc u32, players u8, host link u8, host colour u8, host callsign 12 B (27 B) | v2: answer to a good HELLO (again if HELLO repeats); guest takes it only while joining |
| 3 | REJECT | host -> guest | reason u8 (1 B) | proto old / new, build differs, host full or quit. Sent to the sender of the HELLO, also to a stranger while a guest is joined (it does not disturb that guest); a guest takes it only while joining |
| 4 | PING | both | sender ms u32 (4 B) | once a second when joined (also the keep-alive) |
| 5 | PONG | both | the PING's ms echoed (4 B) | answer to PING; rtt = now - echoed ms, smoothed 1/8; a sample over 15 s or from the future is dropped |
| 6 | BYE | both | reason u8 (1 B; none = quit) | leaving (quit, map data differs). The sender sends it 3 times (BYE is not acked; the copies drop as dups), only while joined or joining |
| 7 | INPUT | guest -> host | player u8, weapon s8, grenade s8, zoom s8, tick u32, host_time u32, buttons u16 x 4, yaw u16, pitch u16, throttle i / j s8, trigger u8, pad u8 (v1/v2 28 B); v3 appends nonce, seed, life and optional on-foot position/velocity (60 B total) | BBA 30 Hz, modem/unknown 15 Hz; match callback requires RUN |
| 8 | SNAP | host -> guest | v1/v2: game tick u32 then 37 B per player (78 B); v3: same prefix plus schema-1 authority (200 B; below) | v2/v3: BBA 30 Hz, modem 10 Hz; gameplay inbox requires RUN |
| 9 | PREGAME | both | phase u8, format u8 (1), reserved u16 (0), guest nonce u32, match seed u32, map CRC u32 (16 B) | v3 only; repeat current state every 250 ms, immediately on a local transition |
| 10 | DAMAGE | host -> guest | nonce u32, seed u32, first event sequence u32, count u8, reserved 3 B; 1-3 reaction records of 48 B (64-160 B total) | v3 RUN only; bounded ordered delivery in `mp_damage.h`; gameplay producer/consumer not connected yet |
| 11 | DAMAGE_ACK | guest -> host | nonce u32, seed u32, last applied event sequence u32, guest application tick u32 (16 B) | v3 RUN only; acknowledges application or retirement of an obsolete life, never receipt alone |
| 12 | ITEMS | host -> guest | nonce u32, seed u32, tick u32, shown-spot mask u32 x 2 (20 B) | v4 RUN only; 1 Hz, on change at most 4 Hz; whole state, no ACK |

Protocol v6 (2026-11-05) is the N-player wire below plus an optional vehicle trailer after the match state in SNAP; no new kind. Layout: `mp_net_vehicles.h`. Both earlier v5 forms (N players; two-player trailer) were never released to testers as a pair and are refused.

| Trailer field | Bytes | Meaning |
|---|---|---|
| count | 1 | entries, 0..3 |
| echo | 2 | low 16 bits of this guest's newest input tick the host had |
| live | 8 | bit p: vehicles.bin placement p exists; a clear bit destroys it on the guest |
| entry | 36 x count | placement u8, flags u8 (1 moving, 2 dead, bits 2..6 seat 0..4 rider exiting, 128 its driver holds the horn), riders 2 x u8 (a nibble per seat 0..3: wire slot + 1, 0 empty; Warthog 3 seats, Ghost 1, Scorpion 5), body u8 /255, turn s8 rad x127 (Scorpion: right tread /circumference x127), wheel u8 /255 of circumference (Scorpion: left tread), speed s8 wu/tick x127, suspension u8 x 4, position s24 x 3 (1/1024 wu), velocity s16 x 3 (1/1024 wu/tick), forward and up u32 each (10-bit signed axes /511), seat 4 rider u8. A Scorpion's 8 suspension values travel as every second one, doubled on the guest (APPROXIMATED, visual) |

The whole trailer validates before the state commits; an invalid one drops the SNAP. A slot twice in one vehicle or a slot above 8 refuses it. Picked per guest: moving and just-changed vehicles travel in every SNAP (a change or stop repeats 4 times); one resting vehicle goes per keyframe. No trailer when nothing is due, except once a second for the live mask. No trailer at all when the ticket says no vehicles.

Vehicles in a match: ROSTER flag 2 (`NET_LIMIT_VEHICLES`), set by the host: the map has drawn vehicles (Blood Gulch, Sidewinder) and GAME OPTIONS VEHICLE SET is not NONE. Off: no placement stands on either side. ROSTER flags bits 2-4 carry the set (0 all, 2 Warthog, 3 Ghost, 4 Scorpion), so a guest loads the same models and places the same vehicles. A listing carries bits 0-1 only.

Presentation (F-NET-SHOT-FX, cosmetic): SNAP's per-player byte, 25th of a compact entry and 37th of the own block: 4-bit shots, 2-bit swings, 2-bit throws, each wrapping. The guest shows the change since the last SNAP it took (a lost SNAP loses nothing), at most 2 shots a SNAP per player. BLAST (kind 13, host to guest, 11 B, unreliable, not repeated): tag, position 3 x s16 at 1/8 wu, radius u8 /16; a modem guest gets at most 2 a second, more are dropped.

Guest driving: a guest's INPUT is the driver's control on the host, which simulates the vehicle. The guest also runs the solver on its own vehicle, compares the host's pose with its own at the echoed tick, works off the error 20 % a tick, eases orientation and velocity 10 % per entry, and jumps past 3 wu. CALCULATED feel only. Approximated: no rewind and replay; collisions with another player or a vehicle predict late. DEPARTURE from OpenCE network_objects.c:28-30 (host takes the client's word within bounds).

Protocol v4 (2026-11-04) is v3 plus ITEMS; "v3" below describes both. Directory catalog was network_version 3 until the N-player wire (4).

HELLO/WELCOME rows describe v2 and v3. INPUT/SNAP retain their v1/v2 layouts
only in those explicit modes; v3 uses the extensions below. Callsign in v2/v3:
at most 11 printable characters in a zero-padded
12 B field, final byte NUL; nonprintable bytes display as '?'. Empty names use
SPARTAN. Colour is the profile or team hue. WELCOME carries map and rules.

Reasons: 1 old proto, 2 new proto, 3 build differs, 4 full, 5 closed, 6 map data differs, 7 game type, 8 quit (0 = none). Sent today: 1-4 in REJECT; 5 for a loading barrier timeout, 6 for map data, 7 for unsupported rules and 8 for quit in BYE. A host that quit answers 4 to a new HELLO.

After WELCOME, admission requires a matching peer build ID, supported game rules, and successful asynchronous verification of the selected map's actual `mp_data` bytes. A map CRC mismatch can refuse early, but CRC or metadata alone does not admit the peer. Current host tests cover admission; target behavior is not accepted. A peer silent for 15 s is dropped (OpenCE `network_client_manager.c:411-414`, `network_server_manager.c:527-532`); join must finish in 10 s.

## Timers and host states

PREGAME phases: 1 CHECK, 2 READY, 3 LOAD, 4 LOADED, 5 RUN; OFF (0) is never
sent. READY is successful file verification, not a player READY button. Host may
order LOAD only when both are READY. Each loader consumes LOAD once and reports
LOADED only on success. Host enters RUN after both finish; guest enters RUN only
after loading and receiving host RUN. Lost messages repeat with fresh packet
sequence numbers. Old phase, malformed format/length, wrong nonce/seed/map and
out-of-order authority transitions cannot advance the barrier. A new peer nonce
resets it. This is accidental-stale-message protection, not authentication.

Host stops RUN repeats after guest RUN or a validated gameplay input; guest stops
after a validated host snapshot. The game loop calls `mp_net_playing` at that
point. Steady maximum is 216 B/s each way including
IPv4/UDP (16 + 10 + 28 B, four per second), plus keep-alives; phase transitions
send immediately. No retransmission burst after a stall. HOST START requires
both peers READY. The menu dispatches the current LOAD once; the level validates
loaded animation timing before sending LOADED, waits for RUN, then enters the
host-simulation / guest-application loop. A fresh B/Backspace press cancels the
loading wait. Failed data or a lost/replaced ticket cannot cross this barrier.
Native fixtures cover this routing; target and paired runtime acceptance remain
pending, including incomplete item and transient presentation replication.

OpenCE reference: `network_client_manager.c:2748-2788` sends map-precache status;
server `network_server_manager.c:5324-5345` gates begin on precached machines.
Client `:1702-1781` sends loaded after creating game objects; server
`:2449-2565,5412-5469` waits for loaded machines. Our two-player adaptation aborts
the match if either live peer remains unloaded 60 s after the first completion,
rather than dropping one and starting a solo match. Silence still uses 15 s.
No countdown or map download is implemented here. Late admission: v7.

| Timer | Value | Where |
|---|---|---|
| HELLO repeat | 500 ms | guest, while joining |
| Join limit | 10 s | guest, then state TIMEOUT |
| PING | 1 s | both, once joined |
| Drop | 15 s without an accepted packet | both, once joined, then state LOST |
| PREGAME repeat | 250 ms, immediate on phase change | v3, no catch-up bursts |
| Loading completion | 60 s after first machine finishes | host aborts incomplete two-player match |

A host takes a new guest while waiting, and again after LOST (guest silent) or after the guest's BYE. It answers REJECT 4 (full) while a guest is joined, and after it sent its own BYE.

- Rejoin: v2/v3 guests that return inside the 15 s peer timeout send a new nonce; the host rechecks the build and restarts its receive window. A matching nonce is a repeat (for a lost WELCOME) or a late packet. A very late old HELLO can reset the host to the old nonce; the guest then times out and joins again. Explicit v1 mode preserves old wire bytes and has no nonce fast-rejoin path. This is protocol test evidence, not DreamPi or target acceptance.

## Link lifetime (src/net.h, src/net/net_kos.c)

- Opened at HOST / JOIN (DHCP on the BBA, or dial + PPP on the modem, on a work thread; the frame never waits). Kept across net matches: on dial-up the phone line stays busy for the whole session.
- Closed when the player leaves MULTIPLAYER, starts an offline (bots) match, or on an error (also a dropped modem line). One open per player action, never a redial loop.
- The close also runs on a thread (the modem hang-up alone sleeps up to 7 s): state `NET_L_CLOSING`, then `NET_L_DOWN` when a later `net_link_state()` sees it done. Send and recv refuse from `CLOSING` on; a new open waits for `DOWN`. Asked during the bring-up (a dial waits up to 60 s) the close starts once the bring-up is done.
- The keep-alive is the session's PING (1 s), so it exists only while a session exists (joined, between matches too). In the lobby, or a host waiting for a guest, nothing is sent: a DreamPi has no idle timer, a real ISP may hang up after some minutes idle (the line drop shows as `NET_E_LINK_LOST`).
- Every open sends one 1-byte datagram to the gateway's UDP port 9 (discard) from the game port, so Flycast's NAT opens the PC-side socket before the first HELLO; a real LAN or ISP drops it.
- Modem sends go through our own PPP device: KOS's loops forever on a dropped line (`ppp_modem.c:42`). A send runs on the game thread, so ours never waits: one write into the modem's 1 KB ring, a packet that does not fit (or no carrier) is dropped at once. Drops are counted and shown in the `NET link: closed` serial row. The sender keeps the modem rate under the ring: SNAP 10 Hz, INPUT 15 Hz.
- Open refuses with `NET_E_NOMEM` below a provisional 192 KiB heap threshold. Known BBA bring-up buffers/stacks total 167,040 B before metadata; loaded-map fit remains unverified. BBA registration is lazy and retained across reconnect; failed detected-adapter startup returns `NET_E_STARTUP`. A close whose thread cannot start stays `CLOSING` and tries again each frame; the hang-up never runs on the game thread.
- KOS libppp never joins its thread on shutdown (`ppp.c:686-715`): the link finds that thread, ends it (PPP dead phase) and joins it, so its 32 KB stack comes back. If it is not found, 32 KB stays per dial (the `NET link: up` serial row says which). The work thread and the PPP thread run one priority below the game thread, so their busy waits (dial, PPP poll) take the frame's idle time, not the frame.

## Link quality (menu indicator, Lead ruling 2026-11-03)

- Computed once a second (the 1 Hz traffic window), read by the menu as one byte a frame. Inputs: srtt, loss in the window (lost / (rx + lost)), ms since the last packet, modem sends dropped.
- The colour means "good for this link"; the real ping in ms is always shown next to the dot (the number is the truth).

| Link | GOOD (green) | OKAY (yellow) | BAD (red) |
|---|---|---|---|
| BBA | srtt <= 80 ms, loss < 2 %, last packet < 1.5 s, 0 drops | srtt <= 200 ms, loss < 10 %, last packet < 5 s | anything worse |
| DIAL-UP | srtt <= 250 ms, loss < 2 %, last packet < 1.5 s, 0 drops | srtt <= 450 ms, loss < 10 %, last packet < 5 s | anything worse |

- Mixed (one end on each): both ends use the DIAL-UP table. Drops two windows running cap it at OKAY. Worse shows at once, better only after 2 s steady. A host with no guest yet reads GOOD (nothing to measure).

## Modem budget spike (2026-11-04, CALCULATED, never measured)

Frame = payload + 46 B (10 session, 28 IP/UDP, 8 PPP). Limit 3,360 B/s at 33.6k; a slower connect is lower (26.4k 2,640). PPP escaping excluded: ACCM is negotiated; a peer that keeps control bytes escaped adds far more on SNAP's zero bytes.

| Direction, RUN | B/s |
|---|---|
| Host to guest: SNAP 246 x 10 = 2,460; ITEMS 66; PING+PONG 100; DAMAGE 206 x 2.5 = 515 in fights | 3,141 (2,626 no damage) |
| Guest to host: INPUT 106 x 15 = 1,590; ACK 62 x 2.5 = 155; PING+PONG 100 | 1,845 |

Vehicles, 20 B each (old estimate), host to guest, in a fight. SNAP is at the 200 B ceiling, so a separate 10 Hz message costs 58 B frame + vehicles, or the ceiling is raised to piggyback:

| Model | Separate | Piggyback |
|---|---|---|
| All 2 Blood Gulch Slayer Warthogs, 10 Hz | 4,121 | 3,541 |
| All 8 placements (Default set), 10 Hz | 5,321 | 4,741 |
| Moving only: one driver / two | 3,921 / 4,121 | 3,341 / 3,541 |
| Driver 10 Hz, other 2.5 Hz | n/a | 3,391 |

Host to guest breaks first; guest to host keeps about 1,500 B/s spare. Compatibility mode (built, v5, modem link only): SNAP every 4 ticks (7.5 Hz), moving vehicles only plus a 2 s keyframe. Real sizes, CALCULATED: entry 34 B, not 20, trailer head 11 B: one driver 291 x 7.5 = 2,182 + 681 = 2,863 B/s, two drivers 325 x 7.5 = 2,437 + 681 = 3,118 B/s, against 3,360 at 33.6k; a keyframe adds about 17 B/s. A 26.4k connect (2,640) overflows in a fight with a driver. The earlier estimate at 20 B a vehicle was 2,826 B/s. Cost: remote players and vehicles update 33 ms later at worst; dial-up RTT unchanged. Measure with `NET A/B ms=` kt/kr, drop, lost, rtt on a DreamPi run.



OpenCE `struct distributed_player_input` (port/linux/game/network_distributed.c:330-348) with the action in `distributed_relayed_action`'s smaller form (:354-369): 28 B in place of 52 B (upstream review; this branch's adapted codec review remains pending).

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

v3 requires exactly **60 B** (`mp_input.h`): the 28 B prefix above, then u32
guest nonce at offset 28, agreed match seed at 32, and host-assigned life serial
at 36; position f32 x 3 at 40, velocity s16 x 3 at 52 (1/1024 wu per tick),
prediction-present u8 at 58 (0 or 1), and zero pad at 59. With no prediction,
all 20 added bytes must be zero. Nonfinite/out-of-world positions, unknown flags,
nonzero padding, mismatched nonce/seed/life and an unspawned life are rejected
before queue/RTT or pending-position changes. Only a successfully queued newer
input can replace its pending prediction. Respawning clears both host states.
Explicit v1/v2 retain the 28 B form. Earlier development v3 40 B packets are
rejected by exact length; same-build admission is required, no silent downgrade.

Positions piggyback on the existing input cadence, never on another packet.
The tick names the guest's actual completed endpoint; catch-up reports only
its final endpoint. This differs from OpenCE's separate before-step input and
after-step prediction timestamps and does not claim exact input replay. Host
movement runs before acceptance: on-foot tag/host-speed history, a one-second
anchor, elapsed-time/jitter bounds, a 3.5 wu radius, and jump/fall ceiling reject
impossible claims. Accepted positions alone earn the SNAP PREDICTED echo, for
fewer than three host ticks. Current supporting lifts keep host height; sticky
post-jump lift ownership and synchronized platform motion remain unqualified.
Sources: `network_distributed.c:1740-1748,1928-1976,2209-2606` and
`network_objects.c:848-910`. See PVP_MODERN_PLAN.md for remaining runtime gates.

The frame samples controls even with no completed tick, retaining presses until
a tick completes. Catch-up attaches those presses once to its newest tick and
sends only one current packet. Desired inventory/zoom choices survive delayed
host snapshots while still owned. Pause/disconnect/death/end clear pending
actions. Input history repairs up to four ticks, not an unlimited event stream.

The host (player_queues_new.c:1089-1138, 441-463): a tick not newer than the last is dropped whole; else the buttons of every tick since the last (at most 4, the first message its own tick only) are ORed into pending and the action is the newest, held for a tick with no message (so the modem's 15 Hz is OpenCE's own rule). An action out of range (weapon not -1 / 0..3, grenade not -1 / 0..1, zoom below -1) is ignored whole. No input for 10 ticks: the player stands still, buttons and trigger let go, facing kept.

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

The base codec takes the newest host tick only and can decode entries separately.
The two-player match caller (`mp_snapshot.h`) requires exactly two valid distinct
player IDs and commits the pair and clock together. An invalid second entry,
missing player or duplicate ID cannot poison the clock or partially replace
the previous frame. Host wire 0 / guest wire 1 are unchanged; the guest maps wire
1 to local human 0 and wire 0 to remote actor 1, including killer references.

The match captures and sends actual host body state after its frame's ticks;
the guest accepts a complete pair into its inbox. The v3 guest applies host life,
body, inventory and rules state before controls, without running local combat,
recharge or pickup rules. Guest position history/correction is wired: an echoed
accepted position corrects the matching local tick/life while retaining movement
since; missing history uses the direct 3.0 wu tolerance fallback. The host still
has no bounded prediction-acceptance path, so current real packets use that
fallback. Remote interpolation and round-trip inventory holdback remain pending.
The legacy 78 B payload has no unit/life generation, inventory
kinds/ammo, scores or item presence. v3 adds identity/inventory/rules below;
item presence and reliable transient events are still pending.
PREDICTED remains clear until genuine prediction reconciliation supplies its tick.

### v3 authority envelope (src/mp_authority.h)

Exact payload length **200 B**, never 78 B in v3. The old pose prefix remains
bytes 0..77, followed by a 26 B header and two 48 B player records in wire-ID
order (host 0, guest 1). All multibyte fields use the base codec's byte order.
The envelope is DCE-specific; it is not native OpenCE protocol compatibility.

In v3 only, pose `unit_flags` bit 2 (`MP_AUTH_THROWING`) reports a human's
grenade animation busy interval, through the loaded clip's recovery. It clears
when the clip finishes even if the throw button remains held. The guest clears
its cached desired zoom on a permitted throw request or this host feedback, so
a later input does not restore the old scope without another zoom press.
v1/v2 leave this bit clear. Packet lengths and rates are unchanged; matching
executable fingerprints are still required. Snapshot-loss and visual recovery
behavior need paired runtime qualification.

| Header offset (after pose) | Size | Meaning |
|---|---|---|
| 0 | 2 | Magic 0x534D |
| 2 | 1 | Schema 1 |
| 3 | 1 | Game over, 0/1 |
| 4 / 8 | 4 each | Guest session nonce / agreed match seed |
| 12 | 4 | Rules tick, i32 |
| 16 | 2 | Postgame elapsed ticks, zero while active |
| 18 / 22 | 4 each | Team scores, i32 |

| Player offset | Size | Meaning |
|---|---|---|
| 0 | 4 | Life serial, zero never spawned, increments after successful spawn, wraps to 1 |
| 4 / 8 | 4 each | Score / respawn ticks, i32 |
| 12 | 4 | Speed multiplier, finite f32 in (0,4] |
| 16 / 18 / 20 / 22 | 2 each | Kills / deaths / suicides / betrayals |
| 24 / 31 | 7 each | Two carried weapons: kind + overheated bit 7 (0xFF empty), magazine u16, reserve u16, heat u8, battery age u8 |
| 38 / 40 / 42 | 2 each | Active reload / cooldown / charge time, nearest 30 Hz tick, bounded u16 |
| 44 | 1 | Team 0/1 |
| 45 | 1 | Frag count low nibble, plasma count high nibble |
| 46 / 47 | 1 each | Grenade type 0/1 / zoom s8 (-1 none) |

Heat/age are fractions x255; these timers are presentation state, not exact
weapon replay. Empty weapons carry zero state, occupied kinds are distinct,
and the pose's selected slot must exist. Slots 2/3 remain empty in the DCE
two-carried-weapon model. Active ammo/heat/age come from the live weapon, not its
stale slot cache. Session nonce, seed, life and the whole pose/rules pair must
validate before any inbox or clock changes. Dead-to-alive requires a new life;
a newer life can repair an alive-to-alive interval with all death packets lost.
Life ordering and packet ordering use unsigned wrap-safe half-range comparison.
Stream tick is rules tick plus postgame ticks, allowing final-state refresh
after the rules clock freezes. Reliable kill/shot/pickup events remain separate.

## Budget (2 players)

Exact stream calculation, decimal bytes/s. Excludes control packets, reliable
match events, link framing and retransmission. No measured throughput claim.

| Profile | Host SNAP + session header | Guest INPUT + session header | Combined | Combined with IPv4/UDP (28 B per packet) |
|---|---|---|---|---|
| Known BBA/BBA, both 30 Hz | (78 + 10) x 30 = 2,640 B/s | (28 + 10) x 30 = 1,140 B/s | 3,780 B/s | 5,460 B/s |
| Either modem or unknown peer, SNAP 10 / INPUT 15 Hz | (78 + 10) x 10 = 880 B/s | (28 + 10) x 15 = 570 B/s | 1,450 B/s | 2,150 B/s |

The rows above describe legacy 78 B snapshots. With the v3 authority envelope:

| Profile | Host SNAP + session header | Guest INPUT + session header | Combined | Combined with IPv4/UDP |
|---|---|---|---|---|
| Known BBA/BBA, both 30 Hz | (200 + 10) x 30 = 6,300 B/s | (60 + 10) x 30 = 2,100 B/s | 8,400 B/s | 10,080 B/s |
| Either modem or unknown peer, SNAP 10 / INPUT 15 Hz | (200 + 10) x 10 = 2,100 B/s | (60 + 10) x 15 = 1,050 B/s | 3,150 B/s | 3,850 B/s |

v3 modem IPv4/UDP totals split into **2,380 B/s host-to-guest + 1,470 B/s
guest-to-host**, before PPP, control or reliable events. These are calculated
budgets; usable line throughput and jitter remain to be measured on DreamPi.

The legacy modem row's IPv4/UDP totals split into 1,160 B/s host-to-guest and 990 B/s
guest-to-host. PPP framing/escaping/compression and actual line quality require
measurement. The 5.2 KB/s session-byte gate is not an on-wire bandwidth result;
control and reliable-event traffic need budget before the match loop is accepted.

`net_rate.h` implements send intervals at a 30 Hz simulation tick; since v5 the modem SNAP is every 4th tick, not 3rd, for every protocol (the tables above and below quote 10 Hz). Both
links must be known BBA to use the fast profile; never infer that from RTT. Legacy
v1 WELCOME has no host-link field, so v1 stays on the conservative slow profile.
Reset the scheduler and codec states at each match. A late tick produces at most
one send, not a catch-up burst. The host SNAP scheduler and codecs are now called
by the match loop and exercised through a native mock transport. Guest INPUT
scheduling is now connected; actual emulator/modem/WAN measurements remain pending.

### Reliable damage reactions

`mp_damage.h` carries guest-human aftermath separately from health, shield and
score snapshots. A 48 B record is: life u32, host match tick u32, player-effect
source u32, source XYZ f32, additive impulse XYZ f32 (wu/s), resulting stun f32,
effect scale f32, remaining stun ticks u16 and flags u16. Flags are ownerless
(1) and killed (2); health/death/statistics are not changed by this transport.
Life must be nonzero; source stays within the snapshot world bound, impulse
components within +/-1024 wu/s, stun within 0..1, scale within 0..65536 and stun
duration at most 300 ticks. Raw float bits are checked before arithmetic.

The bounded queue retains 32 records. The receiver holds out-of-order entries,
rejects conflicting buffered duplicates and exposes only the next contiguous
record. The entire packet validates before any queue write. The caller must
apply a current-life reaction, retire an obsolete life, or wait for a future
life's snapshot before advancing. ACKs bind to nonce/seed and cannot acknowledge
unsent records. Duplicate/older ACKs cannot move the guest application-tick
fence. The live host rejects position predictions while reactions await ACK and
until their guest tick is newer than the application tick. Controls still run.
Full queues return failure without overwriting unacknowledged records.

Every retry uses a fresh outer packet sequence. Batches rotate through the
outstanding window so ACK loss does not stop later records. Lost ACKs are sent
again when the host repeats data. Capped rates: 5 batches/ACKs per second on the
modem profile, 10 on BBA, at most one per call with no catch-up burst. At maximum
batch size this adds at most 990 B/s downstream and 270 B/s upstream on the
modem, including IPv4/UDP and DCE headers, excluding PPP. Those are byte
calculations, not a DreamPi or WAN measurement. Existing INPUT/SNAP sizes and
cadences are unchanged. The role-alternative channel storage is 1,564 B; it
is embedded in the existing 17,416 B match work union (online context 4,244 B,
no added allocation). Host damage callbacks supply per-hit impulse/stun/effect;
guest application before controls retires old lives and waits for future lives.
A snapshot velocity correction suppresses covered impulses, while an older
snapshot cannot erase a newer applied hit. Health/death/score stay snapshot-owned.
Queue full or an invalid host record explicitly ends the match. Native fixtures
do not establish paired gameplay or sustained modem capacity under pellet fire
and loss; both remain acceptance gates.

### Branch compatibility and validation

Default v3 retains v2 HELLO/WELCOME layouts, adding the PREGAME barrier,
60 B match/life-bound INPUT with position reports and 200 B authoritative SNAP. Explicit v1/v2 modes
omit PREGAME/DAMAGE/DAMAGE_ACK and retain 28 B INPUT / 78 B SNAP. v1 retains its
previous wire bytes and conservative link-rate behavior; it does not include
the v2 session nonce or fast reconnect. Both peers select the same protocol
before the first packet; no automatic downgrade. Build IDs and supported rules
must match. Native tests cover legacy packet forms and the shared codecs.

Admission requires the actual executable build ID, supported protocol, selected rules and the map's actual bytes. The check is asynchronous and must finish before admission; CRC or metadata alone is not acceptance. The shared `menu_net` coordinator owns lobby admission and the async `mp_data` worker. The online loader consumes a current LOAD ticket and waits for RUN; host movement/weapons and snapshot delivery are wired behind the explicit post-RUN stop. Guest simulation and reliable state/events remain unfinished. B cancels the worker; menu ticks reap it without blocking page navigation, and the link stays up. LEAVE / DISCONNECT returns to the main page while cleanup continues. Offline START waits for worker and link cleanup. HOST START remains dim because network match play is unavailable.

The final unique host-test union ran 80 checks: 72 PASS and 8 SKIP (net 17; admission 38 = 30 PASS / 8 SKIP; OpenCE 19; menu text 6). There is no SH-4, Flycast gameplay or physical DreamPi acceptance.
Sanitize outbound non-finite values by integer reads from struct storage before
float arithmetic (Clang fast-math regression). Reject invalid raw position words
on receive. Clamp velocity/vitality before multiplying; use unsigned tick
subtraction for elapsed input age. Tests retain normal rounding, invalid sender
and action rejection, lost-button history, silence, duplicates, reorder, wrap,
rematch reset and v1 session leave/rejoin. SH-4/GCC and actual modem tests remain
pending; source citations and checkpoint results are in PVP_MODERN_PLAN.md.

## LOCAL (LAN) beacon (F-DC-HOST-BBA-LIST, 2026-11-23; src/net_lan_beacon.h, tests/lan_beacon_test.c)

Dreamcast only, outside Delta (Delta has consoles never host or announce) and outside OpenCE: our own format for the LAN beside the internet list. A BBA host in LOCAL (LAN) with its lobby open sends **one UDP datagram a second** (33 B + 28 B headers, 61 B/s) to 255.255.255.255:5152 from its own beacon socket (KOS sends it as an ethernet broadcast, KallistiOS kernel/net/net_ipv4.c:254); the LOCAL (LAN) JOIN page binds 5152 and shows what it hears, in the FIND MATCH list page. Stops when the match starts. A row not heard for 3.5 s goes.

| Offset | Bytes | Field |
|---|---|---|
| 0 | 4 | magic `HLB1` |
| 4 | 1 | version (1) |
| 5-10 | 6 | map, mode, score, players, capacity, flags (net_limits.h listing bits, bit 7: not joinable now) |
| 11 | 2 | host game port |
| 13 | 4 | build (the HELLO build: another build reads greyed before the walk) |
| 17 | 4 | map crc (same map data or greyed, as the internet list) |
| 21 | 12 | host callsign, zero padded |

A datagram of another size, magic, version, or with a zero port, a capacity outside 1..4 or players outside 1..capacity is dropped whole. The guest receives at most 8 datagrams a frame; the table keeps 8 hosts (the oldest replaced). The join is an ordinary HELLO to the beacon's address and port.
