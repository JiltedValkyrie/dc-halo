# OpenCE replication model (reference for netplay spike, MP_PHASE2 section 3 (d))

Docs only, 0 B code. For Junior NETPLAY_SPIKE.md and Lead lockstep vs host-auth call.
Paths: `source/...` = under OPENCE_SOURCE (config\config.local). `port/linux/...` = sibling of OPENCE_SOURCE (same OpenCE root).
Tag: **C** = read in source, line given. **H** = hypothesis / inference. Never guess line.
Split: **RETAIL** = Xbox system link model (source/ code with Xbox asserts, symbol table, port comments that say "Xbox"). **PORT** = OpenCE native-build additions ("port:" comments, port/linux/*, "distributed netcode").

Key fact first (C, port/linux/NETCODE.md:3-13): RETAIL = deterministic **lockstep** (input relay, every machine simulates all). PORT = host-authoritative **distributed** model with client prediction (Halo 2/3 "Ares" style). OpenCE source tree today runs only PORT; RETAIL survives as structs, message ids, queue code, symbol sizes.

---

## 1. Topology

| # | Claim | Tag | Cite |
|---|---|---|---|
| 1.1 | game_connection modes: local 0, network_client 1, network_server 2, film_playback 3 | C | source/game/game.h:17-24 |
| 1.2 | Host machine runs server AND own client: frame calls network_game_client_start_frame then network_game_server_start_frame when connection==server | C | source/main/main.c:3610-3623 |
| 1.3 | Pure client: only network_game_client_start_frame; fail = "the game host went down", abort | C | source/main/main.c:3601-3608 |
| 1.4 | RETAIL limits: 16 players, max 4 machines (4 split-screen each). PORT: 128 players, 128 machines | C | port/linux/include/halo_port_limits.h:7-9, 21-22 |
| 1.5 | RETAIL server accepts 4 client connections (= split-screen count = machine count), host own included | C | source/networking/network_connection.c:219-223 |
| 1.6 | Tick 30 Hz (TICKS_PER_SECOND = 30) | C | source/cseries/cseries.h:34 |
| 1.7 | Transport: TCP "reliable endpoint" + UDP "unreliable endpoint" per connection | C | source/networking/network_connection.c:240-241, 264-267, 1161 |
| 1.8 | Ports: server 0x141E (5150), client 0x141F (5151) | C | source/networking/network_game_protocol.h:13-17 |
| 1.9 | RETAIL sim = lockstep: client sends input to host, host sends every machine every player's input per tick, every machine simulates whole game, waits for each tick's update; own move a round trip late; last-bit diff = out of sync | C (doc) | port/linux/NETCODE.md:3-8 |
| 1.10 | RETAIL client tick gated by received updates: update_client_dequeue returns FALSE when update for next tick not received (retail path) | C | source/game/player_queues_new.c:750-759 |
| 1.11 | game_time_update ticks only up to update_client_get_maximum_possible_server_time (count of contiguous received updates) for non-client modes; PORT client branch ticks own clock | C | source/game/game_time.c:495-501; source/game/player_queues_new.c:819-839 |
| 1.12 | RETAIL determinism support: shared random seed (host seeds at create, sends in machine_accepted, used in game_options), local-only code (rumble, first-person weapons) fenced by lock_global_random_seed, real_math_reset_precision at game start | C | source/networking/network_game_globals.c:783-788; source/networking/network_client_manager.c:1911; source/networking/network_game_manager.c:774-779; source/game/game.c:379-382, 655-658 |
| 1.13 | RETAIL out-of-sync detection existed: symbol _network_game_client_game_out_of_sync, global allow_out_of_sync, top bit 0x80000000 of client update number = OOS flag | C | source/networking/network_client_manager.c:32, 812; source/networking/network_server_manager.c:515-517; source/networking/network_game_globals.c:616-618 |
| 1.14 | PORT: every machine own clock, own player predicted, AI only on host, host authoritative | C (doc) | port/linux/NETCODE.md:15-30, 87-89 |
| 1.15 | PORT clock: network modes tick on own clock up to 30 ticks/frame cap; host waits for nobody | C | source/game/game_time.c:427-432 |
| 1.16 | RETAIL frame cap for network modes (value before port edit) unknown | H | source/game/game_time.c:427-439 (port comment only) |

## 2. Authoritative vs replicated

### 2a. RETAIL (lockstep): nothing replicated but input
| # | Claim | Tag | Cite |
|---|---|---|---|
| 2.1 | Input unit = struct player_action, 0x20 B: control_flags u32, desired_facing yaw/pitch (2 real), throttle i/j (2 real), primary_trigger real, desired_weapon_index s16, desired_grenade_index s16, desired_zoom_level s16, pad s16 | C | source/game/players.h:52-69 |
| 2.2 | Wire codec of action: longs 6, shorts 3, pad 2 | C | source/networking/network_game_globals.c:214-220 |
| 2.3 | Built per local player each frame in player_control_update from input_blob (throttle, trigger, facing_delta, accept/back, unit_control_flags, player_control_flags = 0x20 B) then update_client_queue | C | source/game/player_control.c:294-304, 795-836 |
| 2.4 | unit_control bits: crouch, jump, user_anim1/2, integrated_light, exact_facing, action, use_equipment, look_dont_turn, force_alert, reload, primary_trigger, secondary_trigger, throw_grenade, swap_weapons (15 bits, 0-14) | C | source/units/units.h:105-119 |
| 2.5 | Client -> host: message_client_game_update {update_number u32, unknown s16, player_count s16, actions[4]} = 0x88 B max | C | source/networking/network_server_manager.c:638-644; source/networking/network_messages.c:316 |
| 2.6 | Host -> all: message_server_game_update {update_number, random_seed, game_time, u16, player_count, actions[players]} = 0x10 + players*0x20; RETAIL 16 players = 0x210 B | C (size from formula + 1.4) | source/networking/network_server_manager.c:646-654; source/networking/network_client_manager.c:571-579, 664-665; source/networking/network_messages.c:310-311 |
| 2.7 | Server update codec: longs 3, pad 2, array[count]{longs 6, shorts 3, pad 2} -> count-prefixed array, so only player_count actions on wire | C (layout) / H (exact encoded bytes) | source/networking/network_messages.c:463-473 |
| 2.8 | Host builds one update per tick from each player's queue current_action, OR pending buttons; stores ring of 32 updates; per-machine next_update_number cursor | C | source/game/player_queues_new.c:398-470, 472-516, 127 |
| 2.9 | Client stores ring of 128 updates; gap -> action_count NONE (hole, tick waits) | C | source/game/player_queues_new.c:128, 928-946 |
| 2.10 | RETAIL ring sizes proven: symbol sizes _update_server_globals 0x410C = 0xC+32*(8+16*0x20), _update_client_globals 0x10494 = 0x94+128*0x208 | C | source/game/player_queues_new.c:99-102, 221-226 |
| 2.11 | Each tick: players_update_before_game dequeues actions, feeds every player's unit | C | source/game/players.c:4859-4884 |
| 2.12 | Latched one-shot buttons (light, action, equipment, reload) fire once until released | C | source/game/player_queues_new.c:135-142, 791-792 |
| 2.13 | Per-object state replication in RETAIL: none. vehicle_build_update / vehicle_parse_update are 0x10-byte stubs returning TRUE; no unit_/object_/weapon_build_update symbol found in source/ | C | source/units/vehicles.c:17-22, 357-369 |
| 2.14 | So RETAIL damage, spawns, scores, item/vehicle respawn = computed identically on every machine from same inputs + seed; no owner | H (follows from 1.9, 2.13) | port/linux/NETCODE.md:3-8 |
| 2.15 | Player quit scheduled at future tick: reason = game_time + NETWORK_GAME_PLAYER_QUIT_DELAY (33 ticks), all machines apply same tick | C | source/networking/network_server_manager.c:503, 1886-1890; source/networking/network_client_manager.c:1836-1847 |

### 2b. PORT (distributed): host owns, clients apply
| # | Claim | Tag | Cite |
|---|---|---|---|
| 2.16 | Host alone decides damage, deaths, spawns, pickups, scores, objects | C (doc) | port/linux/NETCODE.md:87-89, 446-448 |
| 2.17 | Client guard `network_game_distributed_client()` = game_connection()==network_client | C | source/networking/network_game_globals.c:296-301 |
| 2.18 | Client: no AI update, no actor spawn | C | source/game/game.c:359-363; source/ai/actors.c:2227-2228, 2689-2690 |
| 2.19 | Client: no pickups decided; no shield update except for static targets (objects_update_shields(object_index) is `!distributed_client \|\| network_damage_static_target(object_index)` at OpenCE 899219cc; before it was `!distributed_client`) | C | source/game/players.c:310-313; source/objects/damage.c:157-160 |
| 2.20 | Client: no player spawn (takes host's unit), shows respawn countdown only | C | source/game/players.c:4932-4946 |
| 2.21 | Messages kinds (all in game "data" message type): player_prediction, unit_states, player_statistics, inventories, object_changes (rel), object_states, game_state (rel), objects_synchronized (rel), client_ready (rel), damage_events, hit_reports (rel), vehicle_prediction, pickups (rel), player_inputs, relayed_actions, batch, notice, client_identity, pings; co-op/voice/map-share 64+ | C | port/linux/game/network_distributed.h:21-127 |
| 2.22 | Header 8 B: message_header u16, type u8, count u8, game_time s32 (sender tick) | C | port/linux/game/network_distributed.h:166-187 |
| 2.23 | Vectors 16 bit/part (unit 1/32767, velocity 1/1024 wu/tick); vitality 16 bit (scale 16384, 0-4) | C | port/linux/game/network_distributed.h:174-181; port/linux/game/network_distributed.c:290-291 |
| 2.24 | Unit state fields: player idx, flags, killer, unit idx, vehicle idx + seat, camo, position, velocity, forward, up, predicted_time (client tick low 16), body/shield vitality, 4 damage words, powerup durations | C | port/linux/game/network_distributed.c:295-326 |
| 2.25 | Unit state wire max 64 B, min 3 B; defaults omitted -> 35 B player on foot | C | port/linux/network_format.txt:7-8; port/linux/NETCODE.md:673-679 |
| 2.26 | Client input msg: player idx, bsp idx, client tick, latest host tick heard (RTT), player_action, buttons of 3 previous ticks (u16 x4 history) = 12+0x20+8 B in memory; 14-20 B on wire | C | port/linux/game/network_distributed.c:330-348; source/game/player_queues_new.h:69; port/linux/NETCODE.md:679-681 |
| 2.27 | Relayed action (host -> clients, other players): weapon/grenade/zoom s8, buttons u16 x4, yaw/pitch s16, throttle s8 x2, trigger u8 | C | port/linux/game/network_distributed.c:354-368 |
| 2.28 | Object identity: host's units/vehicles/weapons/equipment same datum index all machines; create/delete reliable; client-local objects (projectiles, effects) use upper half of object array | C (doc) | port/linux/NETCODE.md:476-489 |
| 2.29 | Inventories 10/s; ammo to owner at once; weapon/grenade change to all at once | C (doc) | port/linux/NETCODE.md:490-501 |
| 2.30 | Hits: client reports own players' hits reliably with host tick heard; host validates (weapon, reach, rate, 1 s target history, 13 s shooter history, 3 s age limit) then deals damage | C (doc) | port/linux/NETCODE.md:132-136, 544-601, 710-719 |
| 2.31 | Damage events back to clients for flinch/shake/HUD; killing blow to all, also resent reliably | C (doc) | port/linux/NETCODE.md:602-623 |
| 2.32 | Game type state: game_engine_write_network_state / read (postgame state + per-engine: slayer, ctf, oddball, king, race) | C | source/game/game_engine.c:9754-9807; source/game/game_engine_slayer.c:747-775 |

### 2c. Priority / culling (PORT only)
| # | Claim | Tag | Cite |
|---|---|---|---|
| 2.33 | Other players' unit+input rate by distance to client's players: every tick <25 wu, every 2nd <60, 3rd <120, 4th beyond, 6th if PVS-hidden or dead | C | port/linux/game/network_distributed.c:270-288; port/linux/NETCODE.md:688-698 |
| 2.34 | Aimed-at within 35 deg >= every 2nd tick; scoped within 20 deg every tick; death/spawn/seat/button change sent at once | C | port/linux/game/network_distributed.c:283-284; port/linux/NETCODE.md:699-706 |
| 2.35 | Moving objects same distance bands; at-rest objects round-robin 4/tick; rest sent 3x over 0.5 s | C (doc) | port/linux/NETCODE.md:506-512, 682-684 |
| 2.36 | Client's own units every tick to it; its input never echoed | C (doc) | port/linux/NETCODE.md:708-709 |

## 3. Prediction / reconciliation (client)

| # | Claim | Tag | Cite |
|---|---|---|---|
| 3.1 | RETAIL: no prediction. Client runs only ticks host sent (lockstep), own move round trip late | C (doc) | port/linux/NETCODE.md:3-8; source/game/player_queues_new.c:750-759 |
| 3.2 | RETAIL "update" tick number = update_number (host count) in both directions; client dequeues next_update_number_to_dequeue in order | C | source/game/player_queues_new.c:161-165, 198-207, 750-812 |
| 3.3 | RETAIL loading fill: update_queues_reset_and_fill_with_lies fills empty updates up to current game_time | C | source/game/player_queues_new.c:988-1043 |
| 3.4 | PORT: client dequeue = own local input now, remote players = latest relayed action held + pending buttons | C | source/game/player_queues_new.c:685-735, 748-749 |
| 3.5 | PORT: host side, client player silent >10 ticks -> stands still, buttons/trigger released | C | source/game/player_queues_new.c:130-133, 448-464 |
| 3.6 | PORT tolerances: host accepts client position within 3.5 wu, client self-correct past 3.0 wu, max 2 wu/tick | C | port/linux/game/network_distributed.c:252-268 |
| 3.7 | PORT reconcile: host echoes client tick it has player at; client compares to own history at that tick, shifts by diff, keeps moves since | C (doc) | port/linux/NETCODE.md:90-101 |
| 3.8 | PORT blend: small error half way per tick, large snap drawn gliding; host blend 0.25 wu (vehicle 0.5), remote blend 1.0 (vehicle 2.0), remote snap 0.05 | C | port/linux/game/network_distributed.h:141-153; port/linux/NETCODE.md:90-95 |
| 3.9 | PORT anti-cheat speed/height bounds on client-reported player and vehicle positions | C (doc) | port/linux/NETCODE.md:101-131, 520-543 |
| 3.10 | PORT render interpolation between ticks (render_interpolation.c) | C (doc) | port/linux/NETCODE.md:518-520; source/game/game_time.c:404-411 |
| 3.11 | Late datagram older than newest of same kind dropped | C (doc) | port/linux/NETCODE.md:666-670 |

## 4. Bandwidth and limits

| # | Constant | Value | Tag | Cite |
|---|---|---|---|---|
| 4.1 | message_header | u16: 2 flag bits, 2 type bits, 12 size bits (max 0xFFF incl header) | C | source/bungie_net/common/message_header.h:28-41; port/linux/include/halo_port_limits.h:81-83 |
| 4.2 | Game message types | 35, packet classes 0-7 (search/adv 0-1, pregame 2-3, ingame 4-5, postgame 6-7) | C | source/networking/network_messages.c:565-605; source/networking/network_client_message_handler.c:242-248 |
| 4.3 | DATAGRAM_MAXIMUM_SIZE | PORT 1200 (Ethernet + tunnel); RETAIL value not found | C / H | source/networking/network_connection.h:15-18 |
| 4.4 | Unreliable incoming queue | RETAIL 0x640 B (held one datagram); PORT 0x20000 | C | source/networking/network_connection.c:1162-1166 |
| 4.5 | Reliable queue | PORT 0x40000 | C | source/networking/network_connection.c:1160-1161 |
| 4.6 | Connection stale | >5 s since keep-alive; timeout per caller | C | source/networking/network_connection.c:1685-1706 |
| 4.7 | Server update ring / client ring | 32 / 128 updates | C | source/game/player_queues_new.c:127-128 |
| 4.8 | RETAIL host->client | 1 reliable server_game_update per tick per client: 0x10 + n*0x20 B; 2 players about 80 B raw/tick = 2.4 KB/s | C (struct) / H (rate math) | source/networking/network_server_manager.c:646-654; port/linux/NETCODE.md:654-655 |
| 4.9 | RETAIL client->host | client_game_update about 60/s ("ten times a second instead of sixty") | C (doc) | port/linux/NETCODE.md:656-658 |
| 4.10 | PORT client update | every 100 ms, unreliable (presence only) | C | source/networking/network_game_globals.c:603-648 |
| 4.11 | PORT server_game_update | no actions; every tick for first 1 s, then 1/s (clock + count only) | C | source/networking/network_server_manager.c:2745-2786, 2273-2275 |
| 4.12 | PORT input | every tick, unreliable, 4 ticks buttons -> press lost only with 4 datagrams lost | C (doc) | port/linux/NETCODE.md:648-655 |
| 4.13 | PORT batching | all unreliable msgs of tick to 1 machine in _distributed_message_batch | C (doc) | port/linux/NETCODE.md:660-665 |
| 4.14 | Message budget per frame | PORT 50 ms total, 10 ms per machine | C | source/networking/network_server_manager.c:537-544 |
| 4.15 | Settings resend | 250 ms interval | C | source/networking/network_server_message_handler.c:1073, 1111-1135 |
| 4.16 | RETAIL settings record | network_game 0x434 B (16 players, 4 machines), sent whole; PORT fragments 0xE00 | C | port/linux/include/halo_port_limits.h:33-38, 89-92 |

## 5. Game engine on clients

| # | Claim | Tag | Cite |
|---|---|---|---|
| 5.1 | RETAIL: no client early-returns needed; every machine runs full game_engine_update (lockstep) | H (from 1.9; all guards below carry port comments) | port/linux/NETCODE.md:3-8 |
| 5.2 | PORT early-return/skip on client: game_engine_update_purge (item removal), game_engine_update_vehicle_respawn, end-game check in game_engine_update, auto team balance in game_engine_player_killed, game_engine_player_damaged_player, game_engine_update_item_spawn | C | source/game/game_engine.c:3737/3643, 4722/4729, 4814/4852, 4978/5056, 5694/5703, 8832/8841 |
| 5.3 | PORT per type: slayer score/targets/end 480, 650, 667; ctf 582, 656, 685, 830; king hill time 472-474, hill move 786; oddball score 777, 815, ball 854, 930, carrier kills 1065-1075; race laps 1384, end 1466 | C | source/game/game_engine_{slayer,ctf,king,oddball,race}.c (lines listed) |
| 5.4 | PORT sync: game state reliable on change, polled 5/s, max 2.5/s; stats twice/s + every kill (unreliable); client announces events it has not had | C (doc) | port/linux/NETCODE.md:460-475, 685-687 |
| 5.5 | PORT kill on client: host killer applied even before quit tick reached | C | source/game/game_engine.c:5115-5120 |
| 5.6 | Scoreboard knows network mode (ping column) | C | source/game/game_engine.c:2074-2075 |

## 6. Join, lobby, start, sync, disconnect, time

| # | Step | Tag | Cite |
|---|---|---|---|
| 6.1 | Message ids (35): client_broadcast_game_search, client_ping, server_game_advertise, server_pong, server_machine_accepted, server_machine_rejected, server_game_settings_update, server_pregame_countdown, server_begin_game, server_graceful_game_exit_pregame, server_pregame_keep_alive, server_postgame_keep_alive, client_join_game_request, client_add/remove_player_request_pregame, client_settings_request, client_player_settings_request, client_game_start_request, client_graceful_game_exit_pregame, client_map_is_precached_pregame, server_game_update, server_add/remove_player_ingame, server_game_over, client_loaded, client_game_update, client_add/remove_player_request_ingame, client_host_crashed_cry_for_help, client_join_new_host, server_switch_to_pregame, server_graceful_game_exit_postgame, client_remove_player_request_postgame, client_switch_to_pregame, client_graceful_game_exit_postgame | C | source/networking/network_messages.h:19-57 |
| 6.2 | Sizes (B): search 0x0C, ping 0x08, advertise 0x114, pong 4, accepted 8, rejected 2, countdown 2, begin 4, keepalive 2, join 0x70 (PORT; incl 0x20 hwid -> RETAIL 0x50 H), add/remove/player settings 0x20, settings_request 0x44, start_request 2, precached 0x100, add_player_ingame 0x20, remove_player_ingame 0x24, game_over 4, loaded 4, client_game_update 0x88 | C | source/networking/network_messages.c:283-325 |
| 6.3 | Discovery: client broadcast search + ping (datagram); server answers advertise/pong | C | source/networking/network_server_message_handler.c:1479-1581 |
| 6.4 | Join: join_game_request -> machine_accepted {random_seed, machine_index} -> client settings_request (machine name) | C | source/networking/network_client_manager.c:1888-1934 |
| 6.5 | Reject codes: version old/new, bad token, bad password, full, closed, blacklisted | C | source/networking/network_game_protocol.h:19-46 |
| 6.6 | Lobby: host pushes network_game record (name, map{version, name[0x80]}, game_variant, min/max players, teams, difficulty, machines, players, random_seed, games played) on change | C | source/networking/network_game_manager.h:33-84; source/networking/network_server_message_handler.c:1133-1165 |
| 6.7 | Player add: host picks team (PORT: smaller team), unique name/colour, slot = datum on every machine | C | source/networking/network_server_manager.c:2651-2719 |
| 6.8 | Countdown 30999 ms (split 10999), adjust 5000, min 999; pregame_countdown msgs | C | source/networking/network_server_manager.c:518-521, 4925-4945 |
| 6.9 | Start: settings to all, then server_begin_game once; next_update_number = 0 | C | source/networking/network_server_manager.c:1935-2008 |
| 6.10 | Client on begin: network_game_create_game_objects (load map, seed, variant, spawn players by slot), send client_loaded reliably, state ingame, game_time_start | C | source/networking/network_client_manager.c:1702-1781; source/networking/network_game_manager.c:759-843 |
| 6.11 | Host: all machines loaded -> state ingame; others get 60 s to load after first; 5 s pregame keep-alive meanwhile | C | source/networking/network_server_manager.c:2449-2535, 500-503, 4965-4989 |
| 6.12 | In-game add/remove: server_add_player_ingame / server_remove_player_ingame (quit tick = now + 33) | C | source/networking/network_server_manager.c:2010-2050, 2599-2650 |
| 6.13 | Game over: server_game_over to all -> postgame; then switch_to_pregame | C | source/networking/network_server_manager.c:2052-2082 |
| 6.14 | RETAIL closed to late join (every machine must sim from tick 0); PORT allows | C (doc) | port/linux/NETCODE.md:309-321 |
| 6.15 | Host migration msgs (cry_for_help, join_new_host) defined, no handler in server switch | C (defined) / H (retail behaviour) | source/networking/network_messages.c:319-320; source/networking/network_server_message_handler.c:1206-1368 |
| 6.16 | Disconnect: client link down 15 s -> game ends; host drops silent machine 15 s, join must finish 10 s, late joiner 120 s (PORT values) | C | source/networking/network_client_manager.c:412-415; source/networking/network_server_manager.c:531-536; port/linux/NETCODE.md:333-336 |
| 6.17 | Time sync PORT: client clock waits for first server_game_update, takes host game_time; jumps forward if host >1 s ahead, never back | C | source/game/game_time.c:332-344; source/networking/network_client_manager.c:1640-1677 |
| 6.18 | Time sync RETAIL: implicit, client tick count = received update count (lockstep) | H (from 1.10-1.11) | source/game/player_queues_new.c:819-839 |
| 6.19 | PORT datagram filter: client accepts only advertise, pong, data kinds by datagram; game msgs only over stream | C | source/networking/network_client_message_handler.c:484-504 |

## 7. Minimal 2-player host-authoritative DC port (HYPOTHESIS / design suggestion, all H)

Scope: 1v1, Slayer, small map, host = P1 runs full match. Two choices; Lead rules (MP_PHASE2.md:22). Either = tracker row.

**Option L (RETAIL-faithful lockstep).** Closest to RETAIL Xbox. Reuse player_action 0x20 + update queues (player_queues_new.c) as is.
- Pro: tiny traffic, no per-object code, all game_engine/damage/AI paths unchanged (1:1 gameplay).
- Con: needs bit-exact sim on both Dreamcasts: same ELF, same map bake, same seed, no sim reading per-machine state (camera-based culling, LOD, frame-rate dependent code, AI cuts). Any DC perf departure touching sim = desync. Own input 1 round trip late. Stall on any lost update.
- Need OOS check: hash (positions, health, seed) every 30 ticks (RETAIL had OOS flag, 1.13).

**Option A (PORT-style host-auth).** Simpler failure mode, more code.

| Minimal msg | OpenCE piece | Dir | Rel | Bytes/tick (H) |
|---|---|---|---|---|
| INPUT | player_action (players.h:52) packed as distributed_player_input/relayed_action (network_distributed.c:330-368): tick 4, host tick heard 2, buttons u16 + 3 prev 6, yaw/pitch 4, throttle 2, trigger 1, weapon/grenade/zoom 3 | C->H | unrel, every tick | ~24 + hdr 8 = 32 |
| SNAPSHOT | distributed_unit_state (network_distributed.c:295-326) x2 units (host player, client own for correction) + relayed host action | H->C | unrel, every tick | 2x35 + 14 + hdr 8 = ~92 |
| OBJECTS | object_states (moving vehicles, items): 1-2 per tick round-robin | H->C | unrel | ~0-30 |
| EVENTS | damage_events / killing blow, spawn, pickup, game_state (score), game_over, add/remove player | H->C | reliable, rare | ~20-60 per event |
| HIT | hit_reports (if client predicts shots; else skip: host runs client's input, host-side hit only) | C->H | reliable | ~30 per shot |
| LOBBY | join/accepted/settings/begin/loaded = RETAIL msgs 6.1-6.10, map name + variant only | both | reliable | once |

Simplest DC cut (H): client NO prediction of others, host runs client input (like RETAIL host queue), client = render of snapshots + own-player prediction with 3.0 wu snap (3.6). Skip hit reports at first (host-side hits, client feels 1 RTT lag, OK on LAN/serial).

**Byte estimate at 30 Hz (H):**
- Option A: up 32 B x 30 = 0.96 KB/s; down ~92-120 B x 30 = 2.8-3.6 KB/s; events < 0.2 KB/s.
- Option L: up ~43 B x 30 = 1.3 KB/s; down 16 + 2x32 + 3 = ~83 B x 30 = 2.5 KB/s.
- UDP/IP over BBA adds 28 B/datagram = +0.84 KB/s each way at 30/s.
- Serial 115200 8N1 = 11.5 KB/s raw each way (project rule: 1 KB = 94 ms, so ~10.6 KB/s). Both options fit, ~35 % down-link worst; framing/CRC overhead not counted. Serial log sharing same SCIF = conflict (H: needs second port or log off).
- RAM (H, sizes from structs): RETAIL queues at 2 players with 16-slot structs = 0x410C + 0x10494 = ~83 KB; trim to 2 slots: 32*(8+2*0x20) + 128*(8+2*0x20) = ~11.5 KB. Option A adds history 32 ticks x 2 units x 64 B = 4 KB + buffers. Net stack (KOS lwIP/BBA) cost = Junior spike (b), not here.

**Departure note:** Option A follows OpenCE PORT model (in OpenCE tree) but departs RETAIL Xbox lockstep; Option L follows RETAIL but OpenCE tree no longer runs it. Parity decide which counts as "OpenCE" (AGENTS.md: OpenCE is bible). Log in EXECUTIVEACTIONS.md + FEATURE_GAPS row.

## Could NOT confirm
- RETAIL body of network_game_client_handle_game_update (symbol 0x190 B; OpenCE body is PORT rewrite, client_manager.c:1612-1651). How RETAIL client pushed actions into update ring: H (likely update_client_handle_server_update).
- RETAIL DATAGRAM_MAXIMUM_SIZE value; RETAIL network-mode tick cap in game_time_update.
- RETAIL reliability of client_game_update (OpenCE sends unreliable, network_game_globals.c:637; RETAIL handler sits in datagram path, server_message_handler.c:1546, H same).
- RETAIL encoded byte count of data_packet codec (only field layouts read; source/memory/data_packet_groups.c not read).
- RETAIL OOS check: what hashed, when compared (random_seed field in server update hints seed compare, H).
- Whether RETAIL handled host migration messages anywhere (no handler found in source/networking).
- Timeouts 10/15/120 s, countdown values: no "port:" tag on some; RETAIL vs PORT origin H except where NETCODE.md says port.
- port/linux/game/network_distributed.c send logic beyond structs (4316 lines, read 250-370 only); byte counts per tick taken from NETCODE.md, not measured.
