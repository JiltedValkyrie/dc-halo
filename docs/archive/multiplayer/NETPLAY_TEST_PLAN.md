# NETPLAY TEST PLAN: 1-on-1 on Midship, two Flycast instances (Parity, 2026-11-03, docs only, nothing built or booted)

Ready for the day she gives the go for (a) the net code in the MP ELF, (b) the PARITYTEST image, (c) the script hook. Inputs: NETPLAY_SPIKE.md (Junior: BBA over loopback UDP, host-authoritative snapshots, ~5 KB/s), OPENCE_REPLICATION_MODEL.md (cites), AUTOPLAY_HOOK_SPEC_v2.md (Parity's scratch folder, pad shim + VMU script). Rules: PARITYTEST image only, command line only, her emu.cfg and flycast\data untouched (hashed before/after), report to Lead. C = confirmed by source, H = hypothesis, proven by a row below.

## 1. Roles and setup
- Host = instance A (player 1, runs the whole match: bots 0, one human on each side, damage, spawns, pickups, scores; OpenCE port model, host decides: replication model 2.x, `network_game_distributed_client()` guards). Guest = instance B (predicts own player, receives snapshots). Parity drives A, a second session drives B. Each author reads only own log.
- Map Midship (hosted in hangemhigh), Slayer, score 15, no bots, FFA or Team (1 vs 1 = 2 teams of 1; run both once). Item respawn on. Same image, same map bake, same seed from the host.
- Instances: `flycast_A\` and `flycast_B\` real copies, each own `data\`, console exe, `-config network:EmulateBBA=yes -config network:DCNet=no -config network:EnableUPnP=no -config Debug.SerialConsoleEnabled=yes` (NETPLAY_SPIKE 1.1). Ports host 7001, guest 7002. Both log to own file `parity-A-<UTC>.log`, `parity-B-<UTC>.log`. Date check `date -u` before each boot (my 12 h window ends ~14:26Z 11-03; after that ask her).
- Scripts: VMU file per instance (`tools/vmu_put.py`), `role host|guest` first line.

## 2. Rows the test needs (proposed names, one line, capped; Senior codes with the net code; none exist yet)
All rows carry the prefix `NET A|B`. Printed once per second at most; the standing 1 KB = 94 ms serial rule holds; no per-frame printf.
```
NET <r> link: up after <ms> ms, hello rtt <ms>, host <ip:port> guest <ip:port>        # once
NET <r> t=<link ms> (net_play.h traffic row; game tick comes with the pos/rem rows) htick=<last host tick heard> drift=<own-htick> rtt=<ms> txB/s <n> rxB/s <n> pkts <n> lost <n> late <n>   # 1 Hz
NET <r> pos t=<tick> own <x y z> yaw <deg>       # own player's truth at that game tick (host: authoritative; guest: predicted)
NET <r> rem t=<tick> <x y z> yaw <deg>           # where this machine DRAWS the other player at that tick
NET <r> corr n=<count> max=<wu> snaps=<n>       # prediction corrections in the last second (guest), snaps = errors past 3.0 wu
NET <r> hitch worst <ms> (cap 40) fps <f>        # existing rows kept, with the net on
NET <r> ev t=<tick> kill <killer> <victim> | dmg <dealer> <target> <amount> | pick <item> | spawn <player> <start> | score <a> <b>   # event rows, uncapped but rare
NET <r> end: heap <KB> free, VRAM <KB>, UPFAIL <n>, net bytes sent <n> recv <n>
```
`pos`/`rem` are the key pair: `rem` on B at tick t vs `pos` on A at tick t is the replication error; both ways. They print every 15 ticks (2 rows a second, ~140 B, cap).

## 3. Offline join of the logs (PC side, my script)
`tools/net_compare.py` (stdlib, not in the image): reads logA, logB; joins `pos` of one with `rem` of the other by tick; prints per second: mean and max position error (wu), yaw error (deg), tick drift min/max, rows lost; checks every `ev` pair (same kill, same score, same item pick on both, order). Runs on my machine, no game code. Not written yet (needs the row format fixed).

## 4. Test steps (each is a script pair; ticks are game ticks, 30 Hz)
| # | Name | A (host) does | B (guest) does | Proves |
|---|---|---|---|---|
| T0 | Link | boot, menu to MP, host a Midship match | menu to MP, join | `link: up`, hello rtt, both reach the match, same seed, same start rows |
| T1 | Idle sync | stand 60 s | stand 60 s | `drift` stays within 1-2 ticks, `lost`/`late` 0, bandwidth baseline, Hitch <= 40 ms |
| T2 | Walk replication | walk a square 20 wu a side, 3 laps | stand | B's `rem` follows A's `pos`: error mean/max |
| T3 | Reverse | stand | walk the square | A's `rem` follows B's `pos`; B's `corr` (prediction) counts |
| T4 | Both move | circle left | circle right, crossing | simultaneous; error stays in tolerance |
| T5 | Turn + aim | spin 360 deg in 2 s, aim at B | stand | yaw error, aim vector replicated (aim is the damage truth) |
| T6 | Shoot | fire 3 s at B on a clear line | stand in the line | host `ev dmg`/`kill` equals B's `ev`; shield/health match; B dies once, respawns once; score 1-0 both |
| T7 | Shoot back + trade | fire | fire | both die/respawn, scores match, no double kill, kill order the same on both |
| T8 | Pickup | walks to a weapon spawn, picks it up | walks to the same spawn 1 s later | the host awards one pickup, B's copy disappears, respawn timer same on both (game_engine.c:9058-9138 item spawn is a host rule) |
| T9 | Camo + cloak | takes camo, fires | watches | camo state replicated (engine: game_engine.c:5512-5553 ding), B draws A faded |
| T10 | Soak | scripted loop 10 min | scripted loop 10 min | tick drift does not grow, heap flat, no net buffer growth, Hitch cap holds, `lost` low |
| T11 | Loss | no change | no change | optional: drop 5 % at the Flycast side if possible, or bounce the link: recovery without desync; H: Flycast gives no loss control, so we only note natural loss |

Time per step: T0 5 min, T1-T9 about 3 min each, T10 12 min. A full pass about 1 hour wall on two instances, plus 2-5 minutes per script edit (VMU write, no image build).

## 5. Pass gates (numbers are targets; thresholds derived from the OpenCE port model, then measured)
| Gate | Number | Source of the number |
|---|---|---|
| Position error, remote player (after interpolation) | mean <= 0.5 wu, max <= 1.0 wu at rest; <= 3.0 wu moving at full speed | OpenCE port tolerances: host accepts 3.5 wu, client self-corrects past 3.0 wu, remote blend 1.0 wu (OPENCE_REPLICATION_MODEL 3.6, 3.8; port/linux/game/network_distributed.c:252-268, network_distributed.h:141-153). Within 3.0 = no snap. |
| Snaps (errors past 3.0 wu) | 0 in T1-T5, <= 1 a minute in T10 | same |
| Tick drift | <= 2 ticks (66 ms); no growth over T10 | one datagram a tick, 30 Hz |
| Update rate (distance rated, Lead's target) | every tick under 25 wu, every 2nd under 60 wu, every 3rd under 120 wu, 4th beyond | OpenCE port, replication 2.33 (network_distributed.c:270-288); Midship is small, expect all under 60 wu |
| Bandwidth | <= 5.2 KB/s combined session bytes (payload + 10 B header); link framing is extra. Actual codec: INPUT 28 B, SNAP 4 + 37 B per player. Two humans: BBA/BBA at 30 Hz = 3,780 B/s session / 5,460 B/s with IPv4+UDP; modem or unknown peer at INPUT 15 Hz, SNAP 10 Hz = 1,450 / 2,150 B/s. Control, events, retries and PPP framing need extra budget; these are calculations | NET_PROTOCOL.md exact stream table; src/net_rate.h, net_input.h, net_snap.h |
| Hitch | worst <= 40 ms (cap) with the net on; fps not below the MP baseline minus 2 | standing rule; the net cost +77,716 B resident (MP ELF only, MEASURED by Junior) is a heap hit to re-prove below |
| Events | every kill/damage/pickup/score `ev` row on A has the same tick (+-2) row on B; scores equal at the end; zero duplicate kills | host-authoritative |
| Heap | end-load heap >= 2 MB on both with the net resident, UPFAIL 0, VRAM >= 448 KB | review gate; +77.7 KB net text is code, heap cost of queues about 11.5 KB trimmed (replication 4.x) |
| Soak | T10 heap constant, `lost` < 1 %, no stall > 3 ticks | |

BACK conditions: any snap in T1-T5, an event mismatch, drift growth over T10, heap under 2 MB, a stall, or any save write (the hook never writes the VMU).

## 6. Risks / unknowns to prove with the first boot (H until then)
- H1 loopback UDP between two Flycasts delivers (NETPLAY_SPIKE H1); H2 KOS DHCP + gateway come up; H3 two Flycast windows open at once (no mutex found).
- The BBA socket only exists after the DC has SENT from a port once (NETPLAY_SPIKE 1.2): the 1 Hz hello from boot is part of T0.
- An unfocused Flycast may pause (AUTOPLAY v2 sec 4): the log tick counter must climb with the window in the background. If B pauses, the test fails by setup, not by code.
- The same physical pad is read by both windows: scripts replace it (pad shim); no manual input in either window during a run.
- Determinism: this is host-authoritative, NOT lockstep, so a DC floating-point difference between machines is not a desync (the OpenCE port model, LEAD ruling 11-03, ADAPT from retail lockstep); the cost is the replication error row above.
- Time source: tick counters start at match begin on each machine; the join of the logs uses the host tick echoed in `htick`. Wall-clock timestamps in the logs are only for ordering.
- CPU: two Flycast instances plus the logs; if one instance runs below real time its ticks go slower, which shows as drift.

## 7. Gate for the build (mine, restated)
No bake, no image, no net code run without approval (new code, new image). Review before the image: (1) campaign ELF has no net symbol and its objects are byte-identical; (2) the net code is MP ELF only (+77.7 KB there); (3) the rows above exist with the caps; (4) no per-frame printf; (5) no save call reachable while a script runs; (6) departures labelled (host-authoritative snapshots vs retail lockstep: ADAPT, EXECUTIVEACTIONS entry by Lead; bots remain a DEPARTURE); (7) PARITYTEST name only.
