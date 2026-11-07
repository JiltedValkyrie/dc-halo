# Network code: start here

For the network developer taking over online play. Status 2026-11-03. Read this first. The general multiplayer build guide is [MULTIPLAYER_BUILD.md](../../MULTIPLAYER_BUILD.md), and the byte-level wire format is [NET_PROTOCOL.md](NET_PROTOCOL.md).

## Contributor branch integration

On `feature/pvp-modern`, continue from [PVP_MODERN_PLAN.md](PVP_MODERN_PLAN.md).
This branch layers its OpenCE crossplay spike, float-codec fixes, modem cadence
policy and actual-byte admission on upstream `63232b14`. `menu_net.c` owns the
single `mp_lobby` coordinator; protocol v3 adds a repeated ready/load barrier,
with explicit v1/v2 modes retained for compatibility probes. Guest slot is 1, host slot is 0.
Admission allows the 13 CE maps, Slayer/Team Slayer and the menu's score choices;
`net_pregame.h` exchanges verification readiness, host LOAD, loader completion
and RUN; its 24 B state reuses opening-request storage. The controller remains
676 B in native tests. Cooperative loading and the MP frame head now pump this
same controller through mp_net_poll; INPUT/SNAP callbacks are gated on RUN.
The online level entry now consumes a connection-bound ticket and waits after
asset loading for both peers, with cancellation and cleanup. START/main dispatch
stay disabled while player replication is wired; the online entry currently
stops explicitly after RUN instead of running an offline bot match. Audio
callbacks retain their own lifecycle; networking runs alongside.

The contributor branch also exposes `amove_human_step` and matching post-clip
helpers: the real player capsule/physics in a reserved existing actor slot,
with independent state and identity/reset checks. AI/idle gravity skip that
slot. No additional body allocation. Validated guest INPUT now drives the host
remote human movement consumer; its 2,500 B context reuses existing bot-nav work
storage. Sending and valid-gameplay acknowledgement require the current RUN
ticket. Persistent human weapon state now drives host-owned shots with real
ammo/reload/heat and validated inventory slots. Human melee/grenade/pickup and
sound/pose events remain unwired. Guest sampling and cadence now call the live
match sender: v3 INPUT carries nonce/match/life identity (40 B); explicit legacy
input remains 28 B. Desired selections survive delayed host state; outgoing
controls neutralize on pause/disconnect/death/end. The host now sends current
two-player SNAP at the modem/BBA cadence after frame simulation; the guest
validates the whole pair into an inbox before advancing its tick. The guest now
applies life, body, inventory and rules state before local controls, with a
presentation-only clock and guards against local combat/recharge/pickup rules.
v3 carries a repeated 200 B pose/authority
envelope with life identity, two-weapon inventory, scores, respawn and game-over
state. Its atomic receiver repairs missed death intervals and rejects stale
session/match/life data. Legacy v1/v2 remain 78 B; no implicit downgrade. Reliable
transient events and item presence remain pending. Guest position history now
supports correction against a host-accepted position while retaining later
movement. The host still leaves PREDICTED clear until bounded on-foot prediction
acceptance is implemented; current real packets use the direct tolerance
fallback. Remote interpolation and OpenCE's round-trip holdback for local
ammo/weapon choice remain open.
Player profile mapping and reliable postgame teardown/rematch also remain gates.
This remains host-tested preparation behind the post-RUN stop,
not a playable network gameplay loop. See the latest plan checkpoint for tests.

Upstream build/test reports below describe its earlier revision. This merged
branch still needs target build, campaign identity checks, memory qualification
and paired Flycast gameplay. Native discovery and transport tests are separate
from the required DCE/Flycast to OpenCE demonstration. DreamPi hardware and WAN
checks are also required; no compatibility acceptance is implied by a host test.

## In one paragraph

Multiplayer is its own executable (the "MP ELF", built with `-DDCE_MULTIPLAYER=1`, Disc 3), with an existing offline bot mode. On this contributor branch the online loader, host remote movement/weapons and host snapshot stream have native fixture coverage. Guest state application and presentation separation are coded; prediction/interpolation, reliable events and teardown, and remaining human combat still prevent a network match. Online launch stays disabled. The latest checkpoint above and PVP_MODERN_PLAN.md supersede the original upstream implementation-status and cost estimates below.

## 1. Branch and who commits

- Network work and multiplayer share one upstream branch, `feature/multiplayer`. Branch off it for your work.
- `main` only holds builds the owner has booted and approved. Only the project lead merges or commits there.
- Read `AGENTS.md` once. It holds the project rules; the ones that matter most for network code are repeated in section 8.

## 2. First fifteen minutes (no Dreamcast, no game data)

From the repo root, use Windows Python and the configured `MINGW_BIN` compiler.
The native test wrapper can use Clang as a fallback; record which compiler ran.
A Clang host pass is not a GCC or SH-4 pass.

Then:

```
python -m unittest tests.test_net            # protocol, link driver, input/snapshot codecs and legacy compatibility
python tools/net_pc/net_demo.py              # two processes, real UDP on localhost: join, 30 Hz input and snapshots, BYE
python tools/net_pc/net_demo.py --seconds 10 --loss 5     # the same with 5 % of every send dropped
```

The demo runs the same headers the Dreamcast runs (`net_play.h`, `net_proto.h`, `net_input.h`, `net_snap.h`), unchanged. Only the socket backend differs: `tools/net_pc/net_udp_pc.c` stands in for `src/net/net_kos.c`. Each side moves a point by its own input, not a level. The guest checks the host's copy of its own player against its own record at the tick the snapshot names. The printed "largest gap" is what prediction and correction (step 5c) will have to close; nothing corrects it yet. A passing run ends with `net_demo: PASS`.

The menu and engine tests: `python -m unittest tests.test_mp_engine tests.test_mp_makefile` (about 4 minutes).

Known environment error: `test_mpcamo_rows` errors with `KeyError: 'Weapon'` when `third_party/invader` is missing. That folder holds the Invader tag definitions: clone https://github.com/SnowyMouse/invader into `third_party/invader`. `setup-repos.bat` does not fetch it. The error has nothing to do with network code.

## 3. Build and boot the MP ELF

Follow [MULTIPLAYER_BUILD.md](../../MULTIPLAYER_BUILD.md) sections 2 to 5. The short version:

- `make mp-elf` builds `out/halo-dce-mp.elf`. Run it from an MSYS2 shell (or `tools/build-game.ps1`), never from Git Bash.
- `HALO2_XISO` must be set; it lives in `config/config.local`.
- `make mp-disc` builds a `-PARITYTEST` image after the maps are baked.
- Before packing a network image, generate a DPM1 manifest for each staged CE map
  as described in `PVP_MODERN_PLAN.md`; missing manifests refuse admission.
- For two consoles in Flycast, the plan is in [NETPLAY_TEST_PLAN.md](NETPLAY_TEST_PLAN.md): two Flycast instances over the emulated BBA on Midship, 1 on 1.
- Serial output: start Flycast with `-config Debug.SerialConsoleEnabled=yes`.
- Net rows in the serial log start with `NET A` (the host) and `NET B` (the guest).

## 4. File map

| File | What it is | Tests |
|---|---|---|
| `src/net.h` | The link API: one UDP socket over the BBA or the modem. States DOWN / STARTING / UP / FAILED / CLOSING, non-blocking send and receive, the clock. | through the mock |
| `src/net/net_kos.c` | The Dreamcast backend: KOS UDP, BBA driver, modem and libppp, bring-up and close on a worker thread. MP ELF only (`mk/mp.mk`). | boot only |
| `src/net_proto.h` | The session: 10-byte header (magic, kind, sequence, ack and 16 ack bits), HELLO / WELCOME / REJECT join with build check, PING / PONG, BYE, the 10 s join and 15 s drop timers. Pure functions, no socket. | `tests/net_proto_test.c` |
| `src/net_play.h` | The once-a-frame driver joining session and link: host / join / poll / send / end / leave, link quality with hysteresis, the player plates, one serial row per event and a 1 Hz traffic row when verbose. | `tests/net_play_test.c` |
| `src/net_input.h` | INPUT, 28 bytes, guest to host: OpenCE's player input with a 4-tick button history. The host side checks the slot and the action ranges, drops old ticks, merges missed ticks' buttons, idles a silent player and measures ping in ticks. | `tests/net_input_test.c` |
| `src/net_snap.h` | SNAP, host to guest: the game tick, then 37 bytes a player (position, velocity, facing, vitality, weapon, the buttons the host ran, flags). The guest takes only the newest tick and checks every entry. | `tests/net_snap_test.c` |
| `src/net/menu_net.c` | The HOST / JOIN / LEAVE pages' calls into `net_play.h`: address entry, the link-quality dot, the plates. MP ELF only. | `tests/mp_net_menu_test.c` |
| `tests/net_mock.h` | A fake `net.h` for the tests: two consoles in one process, a wire with latency, a dial delay, failures. | |
| `tools/net_pc/` | The PC demo: `net_udp_pc.c` (`net.h` over Winsock / BSD sockets), `net_demo.c` (host and guest), `net_demo.py` (one command). | `test_net.test_pc_demo_builds` |

Design background:
- [OPENCE_REPLICATION_MODEL.md](OPENCE_REPLICATION_MODEL.md): how OpenCE replicates, with source cites.
- [NETPLAY_SPIKE.md](NETPLAY_SPIKE.md): the BBA and UDP spike.
- [NETPLAY.md](NETPLAY.md): what KOS gives you.

### FIND MATCH (signed directory)

FIND MATCH JOIN is the signed list and HOST a listed match (`src/net/directory_*`, `src/net/menu_net.c`). Upstream's `find_hooks` and `xbox_probe` were left out when feature/multiplayer merged (feature/mp030-merge): their source stays in history at 42c8435a.

## 5. What works, and what does not

| Area | State |
|---|---|
| Link over BBA (DHCP or static) and modem (dial, PPP) | Coded and compiled for the Dreamcast, **not booted yet** on either path. Owed: the `NET link: up` row with its heap cost, then the end-of-load memory gates with the link up on both machines (tracker `F-NET-TRANSPORT`); the modem and DreamPi need real hardware (`F-NET-MODEM`). |
| HOST / JOIN pages, typed IPv4 address and port, link-quality dot, player plates, LEAVE | Coded and host tested, not booted (`F-NET-JOIN-UI`). |
| Join handshake, build and protocol check, rejoin by session nonce, ping, drop timer, BYE | Coded and host tested (`F-NET-TRANSPORT`). |
| INPUT and SNAP encoders, the host's input checks | Coded and host tested (`F-NET-SNAPSHOT`, steps 5a and 5b). Proven over real UDP by the PC demo. |
| Match loop over the network (the remote player's body, the guest drawing snapshots) | **Not wired.** Design agreed (section 6). |
| Prediction and correction of the guest's own player (5c) | **Not started.** |
| Reliable game events: kills, deaths, spawns, pickups, scores (5d) | **Not started.** |
| Friend list on the VMU (`F-NET-FRIENDS`) | **Not started.** Planned format below; the menu look waits for the designer's approval. |
| Scripted pad for two-instance tests (`F-NET-AUTOPLAY`) | **Not started.** Spec agreed with Parity. |

## 6. The match wiring: what was agreed

The model is OpenCE's port netcode, `port/linux/game/network_distributed.c` (under `OPENCE_SOURCE` in `config/config.local`). The host runs the match and owns damage, deaths, spawns, pickups and scores. The guest samples input every simulation tick and draws what the host sends; transmission uses the BBA/modem cadence below. Retail Halo CE ran input lockstep instead; this port departs from that because the Dreamcast build is not bit-deterministic and a modem cannot carry lockstep's stalls (tracker `F-NET-SNAPSHOT`).

**The guest's body on the host: choice A (agreed as the first step) or B.**
- **A.** The guest's player is a campaign actor driven down the same path as a bot (`mp_level_bot_act` in `level.c`), fed from the guest's input instead of the bot brain. It is cheap and keeps all changes multiplayer-only. The cost is that the guest gets what a bot body can do: turn, walk, the rifle, frag grenades. No pickups, no weapon swap, no jump, no crouch, no melee, and the guest's score reads 0 until 5d. This is a gameplay departure and needs a `DEPARTURE` tracker row listing exactly those gaps.
- **B.** A second full player in the game code. `gameplay.player` is one struct used throughout `gameplay.c` and `level.c`, and both are shared with the campaign, which must stay byte-identical. Estimated two to three weeks, with high risk to the campaign build.
- A middle road between A and B, adding the missing moves to the actor path one at a time: see "Closing the guest-body gaps (choice A)" below.

**Cost estimate for A (2026-11-03; nothing measured yet):**
- About 10 KB of code in the MP ELF: host side 3 KB, guest side 3 KB, glue 1.5 KB, the encoders inlined 2.8 KB.
- No new static memory (`net_play_t` is already a 636-byte static). About 300 bytes of heap inside `mp_run_t`, allocated once per match and freed at its end.
- Per frame: one `net_play_poll` (up to 16 receives, one or two sends), estimated under 0.2 ms on the BBA. Measure it with one serial row per match, never per frame.

**How A would plug in:**
- `level_multiplayer` gets a net role argument. `main.c`'s multiplayer block passes it when START comes from the HOST or JOIN page.
- Host: the guest is player slot 1. Its tick reads `net_input_host_action` instead of `mp_bot_out_t`. Each send tick fills a `net_snap_player_t` per player from `r->body` and the match players, then `net_snap_put` and `net_play_send(NET_K_SNAP)`.
- Guest: `level_multiplayer` runs as a puppet. No bot brain, no respawn decisions, no `mp_tick`, no local damage; the host's player is an actor placed from the snapshot. The guest's own player moves from its own pad, and its health, shield and alive state come from the snapshot.
- Locally the guest is slot 0. Swap the indices when reading the wire (the host is wire slot 0, the guest wire slot 1).

**Rules the code reviews will check (Parity's notes):**
- Call `net_input_guest_reset`, `net_input_host_reset` and `net_snap_guest_reset` at every match start. The ticks start over, and an old tick would make every new packet look stale.
- `predicted_time` means something only when `NET_SNAP_PREDICTED` is set (as in OpenCE).
- Loop `i` only up to the count `net_snap_take` returned, and skip an entry when `net_snap_get_player` returns 0. A bad entry is dropped; the rest of the snapshot is still used.
- Vitality on the wire is OpenCE's fraction (body 0 to 1, shield 0 to 3 with the overshield). The game keeps a percent, so pass `percent / 100`.
- The guest never runs its own shield recharge; vitality is the host's.
- Serial rows: one per event or per match, capped. No row per frame or per packet.
- Rates: BBA sends input and snapshots every tick (30 Hz). The modem sends input every second tick (15 Hz) and snapshots every third (10 Hz), documented as an adaptation for bandwidth.
- Bandwidth gate: payload plus the 10-byte session header, both directions, at most 5.2 KB/s. Today 3.8 KB/s on the BBA for two players.
- No bots in a network match (the menu says so).

**After A:**
- 5c: prediction and correction for the guest's own player. OpenCE's blend distances are host 0.25 / vehicle 0.5, remote 1.0 / vehicle 2.0 world units, tolerance 0.05 (`network_distributed.h:146-153`).
- 5d: reliable events (kill, death, spawn, pickup, score, game over). They ride the existing sequence and ack bits instead of OpenCE's TCP channel, an agreed departure because TCP stalls a modem link.
- Friend list (`F-NET-FRIENDS`): planned as 1 VMU block, `HALOFRND`. 16 friends of 20 bytes each (flags, an 8-character name, IPv4 address, port). Reuse the JOIN page's digit editor.

**Closing the guest-body gaps (choice A).** Senior's scoping note, 2026-11-03. Every number is an ESTIMATE; no code has been written.

- The frame is the host's multiplayer bot row: `mp_level_bot_act` drives the body, `actor_move_slot` moves it, `mp_fire_as_actor` fires, and `mp_body_weapon` sets its weapon and animation class.
- Rule: additions go only in the multiplayer block of `level.c`, or behind `#if DCE_MULTIPLAYER` (as `gameplay.c` already does). Prove the campaign objects are unchanged by comparing the preprocessed source before and after.
- Suggested order, cheapest and safest first:

| # | Gap | Estimated cost | OpenCE / where | Note |
|---|---|---|---|---|
| 1 | Weapon swap | +0.3-0.5 KB text, about 100 B per guest | `units.c:7696` | |
| 2 | Pickups | +0.6-1 KB text | `game_engine.c:8832` | |
| 3 | Melee | +0.4-0.8 KB text | `melee_try_strike`, `gameplay.c:2786` | Check that the `cyborg_mp` model has the melee animation. |
| 4 | Crouch | +0.5-1 KB text | | A separate multiplayer path, not a parameter on the shared one. |
| 5 | Jump | +1-2 KB text | the player mover's step, on the guest's body only | Read `docs/plans/PERF_PLAN.md` first. |

- Total: 3-5 KB of text, under 0.3 KB of static memory per guest, no heap, no VRAM or sound-chip memory.

## Review notes before wiring

Senior's code review passed the encoders (2026-11-03). These notes are for whoever wires them into the match:

- **Zoom (medium).** `net_input_valid` checks zoom exactly as OpenCE does (`player_queues_new.c:1075-1085`): -1 for none, otherwise 0 or more, with no upper bound, so a guest can send up to 127. OpenCE bounds it where it is used: `weapon_get_zoom_magnification` (`items/weapons.c:1226`) treats a level past the weapon's zoom level count as unzoomed. Do the same: bound it against the held weapon before it reaches any table. A test pins the current behaviour.
- **Player ids and packet size (medium).** A snapshot entry's player id must be below `NET_MAX_PLAYERS` (2 today), and one snapshot holds at most 5 entries (200-byte payload cap). A network match with bots needs either an id range for them or a second packet, plus a `NET_PROTO` bump. Decide that before network play and bots meet.
- **Pitch (low).** The input carries pitch from -pi to pi. On the host, clamp it to the unit's look limits before it drives a body.
- **Vitality range (low).** The wire can read up to 3.99 for both values. At use, clamp body to at most 1 and shield to at most 3.
- **Held buttons (low, confirmed as OpenCE).** On a host tick with no new input (the modem sends every second tick), the guest's last buttons are held, not cleared. OpenCE does the same: the update copies `queue->current_action`, whose `control_flags` are the latest message's, then ORs in the pending buttons (`player_queues_new.c:441-447`). A held fire button keeps firing for that tick, as in OpenCE. Only after 10 silent ticks are the buttons let go.
- **Forged far-future tick (low).** A guest that sends a huge tick number makes every later input of its own look old, so only its own player freezes. Nobody else is affected. Optional hardening: drop an input whose tick is more than `NET_INPUT_RTT_MAX_TICKS x 4` past the last one.

## 7. Wire format and budget

Everything on the wire is in [NET_PROTOCOL.md](NET_PROTOCOL.md): the header, every message with its bytes, which fields follow OpenCE exactly (C), which are a smaller form of the same meaning (ADAPT), and which depart (DEPARTURE), each with a source cite. Changing anything on the wire means changing that table in the same commit and bumping `NET_PROTO` in `src/net_proto.h`, so an older build refuses cleanly.

## 8. Rules that will bite

- **OpenCE is the model.** Before writing gameplay or network behaviour, find the OpenCE function that does it and cite the file and line in the code comment. Departures are allowed for Dreamcast limits (memory, CPU, a modem link), and each needs a row in `docs/plans/FEATURE_GAPS.md` with status `DEPARTURE` and the reason. That file is the only tracker; update your row in the same change.
- **Cost in numbers before code:** RAM, VRAM and sound-chip KB, plus per-frame CPU. Review gates: at least 2 MB heap free at the end of a match load, at least 448 KB VRAM free, no failed texture uploads.
- **Campaign stays byte-identical.** All network code sits behind `DCE_MULTIPLAYER`. After any change to a shared file (`level.c`, `main.c`, `menu.c`), compare the campaign object's `.text` before and after: extract it with `objcopy -O binary -j .text` and run `cmp`. `tests/test_net.py` already checks that no campaign source includes a net header outside a multiplayer block.
- **No per-frame serial printf.** Serial runs at 115200 baud; 1 KB takes 94 ms. Print once per event, scene or match.
- **Math:** use SH4ZAM (`third_party/sh4zam/include`) first.
- **Build flags:** the Dreamcast builds with `-ffast-math`, so the compiler may drop a float compare that would catch a NaN. Check received floats by their exponent bits (`net_finite_bits` / pointer-based `net_f32_or_zero` in `net_input.h`), never with `x == x`.
- **No local paths** (drive letters, user names) in committed text (`tests/test_no_local_paths.py`).
- **Never delete or overwrite** an image or anyone's scratch files.

## 9. Who to ask

The project lead routes questions to the owner. Follow the finish-review rule in `LEADAGENT.md`: one fresh Haiku reviewer checks both OpenCE fidelity and correctness/shared-tree conflicts. Formal review remains pending when that reviewer is unavailable; never substitute a pass claim. Send the lead the file list, tests and cost line.

## N players (feature/net-players, Build 13)

`NET_PROTOCOL.md` "Player limits" and "v5" supersede every 2-player line above. Who fits is `src/net_limits.h`; the host owns one session per guest in `src/net_play.h`; slots are `src/net_roster.h`; the match side is `mp_remote_t` in `src/level.c`. PC proof: `tests/test_net_players.py` runs several consoles over real UDP, direct and through the real relay.
