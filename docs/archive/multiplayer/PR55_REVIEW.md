# PR #55 review: Halo DCE multiplayer, online play, services and PC crossplay (Builds 13-15)

PR https://github.com/JiltedValkyrie/dc-halo/pull/55, author lamb2k, head `feature/build15` 3a46e2b0 into `feature/multiplayer` (merge base 42c8435a). 686 files, +72,698 -1,407, 544 commits. Reviewed 2026-11-07.

How it was reviewed:
- Nine read-only review areas: net core, OpenCE crossplay, tunnel/TLS/crypto, server kit, supply chain and secrets, `level.c`, other engine code, SH4ZAM, cost and project rules.
- Every finding was then checked by one or two independent verifiers who tried to refute it, and a final pass looked for anything the nine areas missed.
- The ELFs were built and measured from clean copies of base and head. The PR's changed host tests were run on Windows (MinGW) and on Linux (WSL Debian, gcc 12 with ASan/UBSan).
- No change was made to the PR tree.

## Verdict: REQUEST CHANGES

The work is large and mostly careful:
- The untrusted parsers are bounded.
- Directory replies are signature-checked before parsing.
- The tunnel AEAD and replay checks are sound.
- TLS is pinned and verified.
- CI actions are pinned by SHA.
- No secrets are committed.
- The campaign ELF is unchanged.

But one new memory-corruption bug runs on every multiplayer match start and exit (S1-1), and eleven S2 items need a fix or an owner decision before merge.

**Must fix before merge:**
1. **S1-1:** guard `devices_clear_area` at `src/level.c:35693`, and make the offset test count every call site (S3-6).
2. **S2-6:** stop the `net_link_recv` drain break on DCEDIR1 datagrams.
3. **S2-1:** cap the KCP receive window on BBA, or measure and document the real peak.
4. **S2-2, S2-3:** make the MP build find the pinned OpenCE source (`build-game.ps1` export plus a documented fetch). Fix the CI fixture (S3-33).
5. **S2-7, S2-8:** gateway lease cap and the enrollment route that skips revocation.
6. **S2-4, S2-5:** headshot asymmetry and online guest pickups. Parity rules on these; fix or log them as DEPARTUREs.
7. **S2-9, S2-10:** licence items. These need the owner's decisions (below).
8. **S2-11:** retry enrollment after a failed first try in the Flycast tester.

## The 5 things she must decide

1. **Should the OpenCE bible move from 8102e711 to 899219cc?**
   - The PR's crossplay layer is written and cited against 899219cc (2026-11-01). That revision is 616 commits newer than our shared clone (981 files differ, 173 under `source/`).
   - The build inputs it extracts (mbedTLS, Monocypher, `p2p_crypto.c`) are byte-identical at 8102e711. The wire and behaviour cites are not: `network_distributed.c` +927/-73, `network_damage.c` +645/-35, and `master_list.c` is new.
   - **If it moves:** about 9,876 of our 10,253 OpenCE `file.c:line` cites land on shifted or edited lines. Most are cutscene docs citing `hs.c` (5,851) and `units.c` (1,042). See "OpenCE drift" below.
   - **If it does not move:** the PR's pins stay a second, separate revision. Every crossplay cite would then need the revision named.
2. **Is the licensing acceptable for this MIT repo?**
   - `docs/multiplayer/CROSSPLAY_LICENCES.md` lists OpenCE as AGPL-3.0 and ChupathingyCE as GPL-3.0, and says `src/net/opence_*` is "possibly derived".
   - The browser test tool serves a GPL Flycast/RetroArch core that links a prebuilt `flycast_stubs.o` with no source (S2-10).
   - MP discs have carried mbedTLS (Apache-2.0) without its notice since Build 14 (S2-9).
3. **Which online gameplay departures ship?** Parity to rule each one, and each needs a DEPARTURE tracker row.
   - Guests cannot pick up health packs, overshield or camo online.
   - Headshot instant kill does not apply to the host's own player.
   - Crossplay is Slayer-only, 2 players, stock maps, no vehicles.
   - Fall damage is now on in MP, and horizontal knock clears grounded.
   - Match clouds are held still, the King hill is drawn as rails, and guest projectiles are drawn as streaks.
4. **What belongs in this repo?**
   - The four `chupathingy-*.yml` spike workflows. Two of them self-commit and push.
   - The `.patch.gz` design checkpoint.
   - The browser test utility and VPS kit, including committed production hostnames (`halodce.retronetplay.com`, `directory.retronetplay.com`) and an R2 bucket name.
   - The second roadmap file (`docs/plans/MP_ROADMAP.md`) and the BUILDS rows the PR adds itself.
5. **What memory gate applies to crossplay ON images and to the offset design?**
   - The default MP image is measured: all 16 maps keep heap at 6,409 KB or more after load with the BBA link up.
   - MP_OPENCE / MP_CHUPATHINGY images have no end-of-load number. That covers KCP, the tunnel, TLS and the public list.
   - Decide whether a LOADRAM row on an ON image is required before merge, or whether those images stay PARKED.
   - Also decide whether F-MP-OFFSET keeps its 16 B `devices` stand-in, which is guarded per call site across a 43,000-line file and has already missed one site, or allocates the real block.

## Measured cost (built here, sh-elf, base 42c8435a vs head 3a46e2b0)

| ELF | text | data | bss | total | Note |
|---|---|---|---|---|---|
| Campaign base | 2,108,592 | 15,516 | 1,747,540 | 3,871,648 | |
| Campaign head | 2,108,592 | 15,516 | 1,747,540 | 3,871,648 | `.text` and `.data` byte-identical. `.rodata` differs only in the build-number string ("Build 10" vs "Build 14"). |
| MP base | 2,323,060 | 16,884 | 1,753,896 | 4,093,840 | |
| MP head (default flags) | 2,581,384 | 16,896 | 1,096,660 | 3,694,940 | text +258,324 B, bss -657,236 B, total -398,900 B |

- **Where the MP offset comes from.** F-MP-OFFSET and F-B14-OFFSET take the campaign-only state out of the match image:
  - `checkpoint`: -276,456 B
  - `devices`: -189,200 B
  - dialogue `channels`: -131,152 B
  - `env_probes`: -65,664 B (it becomes 16 pointers, with 4 KB of heap per probe slot on first use)
- **Biggest text growth:** `level_view_match` +53.5 KB, `mp_lobby_poll` +13.8 KB, `level_multiplayer_run` +12.2 KB, the snapshot, guest and input senders (+4.6 to 6.7 KB each), and the mbedTLS SHA/TLS code. The PR's own figure (MP_MEMORY.md, release flags) is text +259,760 B, which matches.
- **Runtime heap, from the review areas:**
  - BBA link bring-up: about 167 KB, kept across matches.
  - Worker stacks: 16-32 KB each.
  - Online match state: about 2.6 KB per remote human.
  - Tunnel (POC images only): 14.6 KB, plus KCP buffers. On BBA those can reach about 159-318 KB (S2-1).
- **VRAM:** no new allocations. The match vertex bank shrinks from 2,048 KB to 1,856 KB, giving +192 KB of texture RAM.
- **AICA:** no change found.
- **Dependency:** the MP ELF now builds only with `OPENCE_SOURCE` pointing at a checkout that holds 899219cc. `mk/directory.mk:21` extracts mbedTLS and Monocypher from it. Our shared clone fails that step (S2-2, S2-3).

## Host tests

The PR changes or adds 149 test modules. The tests were run from a `git archive` copy of the head, with the setup-cloned libraries (sh4zam, invader definitions) added.

| Run | Result |
|---|---|
| Windows (MinGW gcc 16, Python 3.12) | Passes for every module that can run on Windows. The rest fail only for host reasons: no `-lasan`/`-lubsan`, no `arpa/inet.h` or `poll.h`, `aligned_alloc`, a DLL lock at temp cleanup. Note: `test_opence_lobby` crashes (0xC0000005) and gives FAIL 81 on Windows only, and is clean under Linux ASan (nit-24). |
| Linux (WSL Debian, gcc 12, ASan/UBSan) | 1,375 tests, 349 skips. All parser and lobby sanitizer tests pass, including `test_opence_lobby` 7/7. |
| Union | 147 of 149 modules pass on at least one host. The 2 makefile modules fail under the PR's own CI fixture. |
| `test_chupathingy_makefile`, `test_mp_makefile` | FAIL with the CI fixture from `chupathingy-poc.yml:53-54`, because `mk/mp.mk:212` now also needs `kernel/arch/dreamcast/hardware/cdrom.c`. With that file added to the fixture: 13/13 OK. **This is a PR defect (S3-33).** |
| `test_mp_guest`, `test_mp_remote_weapon` | Need git history (`git show 42c8435a` / `1cb674c2`); run with read-only `GIT_DIR`: OK. |
| `test_menu_buffers` | OK under `discover -s tests` (it imports a sibling module). |
| `test_directory_runtime`, `test_opence_motion` | OK on Linux with `cryptography`/`numpy` in a venv. |
| Not from this PR | `mp_king_test` KOTH warnings (4 checks) fail on Linux on **both** base and head. Windows skips this test. It is an old bug, not from this PR. |

The OpenCE oracle tests pin 899219cc, so they were run against a separate scratch clone at that revision. Several pinned tests error instead of skipping when that revision is missing (S3-5).

## Security summary

**Checked and sound:**
- **DC netcode packet parsers:** lengths, counts and indexes are bounded before any state write: `net_pkt_kind` 10..410 into a 411 B buffer, roster, snapshot, authority, rules, vehicles, input, damage window and STUN.
- **HTTP/1.1 and chunked parsers:** strict, with header, line and body caps.
- **JSON validator:** depth 12, strict UTF-8, no heap.
- **Directory replies:** Ed25519 over the exact body is checked before parsing; freshness is ±300 s.
- **TLS:** mbedTLS 3.6.7, TLS 1.2, one ECDHE-ECDSA-AES128-GCM suite, VERIFY_REQUIRED with a pinned anchor and hostname check, no renegotiation and no tickets.
- **Tunnel:** ChaCha20-Poly1305 with the tag checked in constant time before decrypt, a 64-packet replay window, an invite-hash host binding, and all-zero X25519 refused.
- **KCP:** upstream b1a7a210 (the same copy OpenCE pins) plus 2 local edits; conv checked per segment.
- **gateway.c:** bounded, with RLIMIT_AS/NOFILE caps.
- **server.py:** `hmac.compare_digest`, 32 B urlsafe tokens, no shell.
- **Worker:** HttpOnly/SameSite=Strict cookies, strict CSP, origin checks.
- **relay.py:** per-guest rate buckets.
- **Secrets:** no private keys, tokens or local paths committed. The only PEM is the public ISRG Root X2; the Ed25519 key is the RFC 8032 test vector.

**Open:**
- **DoS:**
  - S2-6, the drain break.
  - S3: attacker-driven join/leave serial rows; global enrollment tables filled by attacker-chosen keys.
  - S3: Python per-byte WebSocket unmasking stalls the event loop.
  - S3: no rate limit on sign-in.
- **Auth:** S2-8, the enrollment route skips revocation and caps.
- **Replay:** S3, the console signed-time bootstrap falls back to a reply with no nonce (`DIRECTORY_NONCE_FALLBACK`, `DIRECTORY_CONSOLE_SETUP` only).
- **Privilege:** S3, the internet-facing gateway and relay run as the same user that owns the directory master key.
- **Trust model, by design:** the DC trusts the PC host fully for kills, damage, score and position corrections over 3 wu. A malicious host can kill, teleport or end the match. The DC client never grants trusted damage.

**Decisions listed by the review areas:**
- The VMU identity key (HALONETK) is stored unencrypted, so a copied VMU clones the host identity.
- The official crossplay invite token is compiled into the disc, so a token rotation breaks old discs.
- Console-setup entropy is credited at 1/2 bit per controller event.

## Networking summary

- **Modem budget, calculated from the structs:**
  - 2 players plus vehicles: host to guest about 2.6 KB/s worst case.
  - 4 players, no vehicles: about 1.55 KB/s.
  - Guest to host: about 1.6 KB/s.
  - All under the about 3.3 KB/s of 33,600 bps. A modem host is limited to 1 guest.
- **Sequencing:** u16 sequence numbers with an int16 newer-compare (wraps about every 36 min at 30 packets/s). Ticks are u32 with signed-difference compares.
- **Session binding:** PREGAME and ROSTER are bound by session nonce plus match seed, which the PR documents as not authentication. There is no host migration (by design).
- **Rejoin and rematch** reset the slots, the lock and the seed.
- **Held seats:** a held-slot claim by name and colour lets another console take a dropped seat even with JOIN IN PROGRESS off (S3).
- **Crossplay with OpenCE 899219cc** matches on message ids, sizes, field order, version 41/2, settings 13,136 B and the distributed header. Strict handling breaks matches, though:
  - An unknown host distributed kind tears down the match, where OpenCE drops the entry (S3).
  - A countdown during settings kills the session (S3).
  - In-progress host flag 0x02 is refused as PROTOCOL (S3).
  - The advert port must equal the dialled port, which breaks NAT port-forward hosts (S3).
  - `OPENCE_DIST_FIRE_ORIGINS` is 12, but OpenCE's fire-origin kind is 93 (S3).

## SH4ZAM

New MP and net math mostly already uses SH4ZAM (`shz_vec3_*`, `shz_sincosf`, `shz_inv_sqrtf`, `shz_floorf`); there are no new libm trig, sqrt or fmod calls.
- **Hand-rolled math with a SH4ZAM equivalent:** listed as S3/nit findings with file:line and the replacement. Hot ones: `mp_net_vehicles.c:24/135/171` (per vehicle per tick). The rest are cold or per-frame diag.
- **Keep by hand, for determinism with the PC host:**
  - the fire-origin reach test (`opence_distributed.c:633`, must match OpenCE `distributed_fire_origin_within_reach` bit for bit)
  - wire quantisation (`net_input_pin`, `net_snap_round`, the pack clamps)
  - the native tick split
  - the angle dequant
- **Parity call:** `opence_distributed.c:300` uses one Newton step to normalise object axes, where OpenCE uses an exact normalise.

## OpenCE drift (her morning question: which of our pins and docs change if the bible moves)

- **The base repo pins no OpenCE revision anywhere.** Its tests read the live `OPENCE_SOURCE` through `tests/opence_path.py`:
  - `tests/oracle/opence_oracle.py`, `test_start_scan.py`, `tools/assets/cinematic_table.py`, `probe_actor_kinds.py`.
  - They extract whole functions or regex blocks, so line shifts do not break them.
  - `collisions.c` changes +11/-4 (a bounds-cache reorder in `collision_get_features_in_sphere` / `collision_test_vector`). The extracted text changes, but the oracle behaves the same.
- **Line cites that would go stale:** 9,876 of the base's 10,253 unqualified `file.c:line` cites into the 88 changed OpenCE files.

| OpenCE file | Stale cites |
|---|---|
| `hs.c` (mostly `docs/cutscenes/*.md`: a10_x10 820, c10_x50 694, d40_x70 537, c40_insertion 522) | 5,851 |
| `units.c` | 1,042 |
| `game_engine.c` | 351 |
| `bipeds.c` | 276 |
| `damage.c` | 247 |
| `objects.c` | 241 |
| `players.c` | 186 |
| `weapons.c` | 177 |
| `projectiles.c` | 122 |
| `render_objects.c` | 112 |

  - Network cites in MP docs and in `net_proto.h`, `net_snap.h`, `menu.h` and `level.c` would also shift: `network_server_manager.c` 26, `network_client_manager.c` 24 of 25, `network_distributed.c` 16, `network_distributed.h` 10 of 11, `game_time.c` 10, `game_engine_ctf.c` 7, `game_engine_king.c` 4.
- **Cites that stay valid:** `network_game_protocol.h`, `render.h`, `player_profile.c`, `geometry.c`, `game.h`, `network_game_manager.h`, `ui_widget_game_data_input_functions.c`, and every file outside the 981-file diff.
- **The PR's own pins** (all 899219cc):
  - `tools/net/prepare_directory_tls.py:10`, `prepare_directory_crypto.py:15`, `opence_content.py:20`, `opence_discovery.py:19`
  - `tests/test_opence_{distributed,hit,prediction,tick}.py` REVISION, `tests/test_opence_transport.py:28`, `tests/fixtures/opence_discovery_v41.json:2`
  - the source comments in `src/net/opence_*`, `src/mp_motion.h:136` and `src/net_manifest.h:4`.

## Notes for Parity (gameplay vs OpenCE)

- **Departures with no row yet:**
  - Guests get no vitality pickups (S2-5).
  - The host's own player is immune to headshot instant kills (S2-4).
  - `mp_type_variant` turns vehicle set 2 (Warthog-only) into Default (F-NET-VEH-ALL; OpenCE `game_engine.c:6058/6094`).
- **Behaviour changes:**
  - `human_damage_knock` uses the damage direction plus 0.45 up, x0.5 when alive. The campaign path keeps pos - source.
  - A remote human's melee can backstab the local player (matches `damage.c` unit_unsuspecting).
  - Remote humans' out-of-world grenades are not culled.
  - Fall damage is on in MP (matches `bipeds.c:804-850`).
  - MP knock clears grounded even for a horizontal-only knock (not checked against OpenCE).
- **Crossplay rules:**
  - Roster max 2, and a 3rd player ends the match.
  - Slayer only, stock maps, no vehicles.
  - Static damage targets are not applied (Rat Race field generator).
  - Fallback kill after 15 local ticks.
  - Melee is mapped to the use_equipment bit.
  - The DC is never the host and never joins a game in progress.

## Findings index

| ID | Area | Location | Finding | Check |
|---|---|---|---|---|
| S1-1 | critic | `src/level.c:35693` | Unguarded devices_clear_area(&devices) in level_set_map_folder writes about 74 KB past the 16 B devices_none stand-in ... | CONFIRMED |
| S2-1 | cost-rules | `src/net/xp_tunnel.c:645` | KCP receive window stays 128 segments on BBA; heap can reach ~159-318 KB, not the documented 52 KB peak | CONFIRMED/CONFIRMED |
| S2-2 | cost-rules | `tools/build-game.ps1:29` | build-game.ps1 never exports OPENCE_SOURCE, so its MP and full-image builds stop at directory TLS | CONFIRMED/CONFIRMED |
| S2-3 | cost-rules | `tools/net/prepare_directory_tls.py:10` | MP ELF build needs OpenCE commit 899219cc; shared clone is 8102e711, yet the files it extracts are byte-identical there | CONFIRMED/CONFIRMED |
| S2-4 | engine-rest | `src/gameplay.c:1143` | Headshot instant kill hits remote humans but never the host's own human | CONFIRMED/CONFIRMED |
| S2-5 | engine-rest | `src/gameplay.c:4968` | Online guests never pick up health packs, overshield or active camo | CONFIRMED/CONFIRMED |
| S2-6 | net-core | `src/net/net_kos.c:636` | Any 121 B DCEDIR1 datagram makes net_link_recv return 0, so the frame's receive drain stops | CONFIRMED/CONFIRMED |
| S2-7 | server | `tools/browser-test/gateway/server.py:564` | 16-connection cap counts live WebSockets; kit sets MAX_LEASES=16, so a full room cannot renew and every lease dies at ... | CONFIRMED/CONFIRMED |
| S2-8 | server | `tools/browser-test/gateway/server.py:694` | Browser enrollment route skips revoked list and public sign-up caps | CONFIRMED/CONFIRMED |
| S2-9 | supply | `docs/multiplayer/CROSSPLAY_LICENCES.md:60` | Doc says crossplay disc carries LICENSES.TXT, but no committed code makes it and AGPL text missing | CONFIRMED/CONFIRMED |
| S2-10 | supply | `tools/browser-test/core-patches/README.md:71` | Web tool serves GPL Flycast core that links prebuilt flycast_stubs.o with no source, and page has no licence/source ... | CONFIRMED/CONFIRMED |
| S2-11 | supply | `tools/flycast-kit/tester.py:243` | Identity is written to the VMU before enrollment; a failed enrollment is never retried | CONFIRMED/CONFIRMED |
| S3-1 | cost-rules | `docs/multiplayer/CROSSPLAY_LICENCES.md:1` | Detail docs outside archive, a second roadmap, unindexed archive notes, orphan .patch.gz | CONFIRMED |
| S3-2 | cost-rules | `docs/multiplayer/INDEX.md:48` | Multiplayer INDEX table broken by blank lines; duplicate MP-07 row | CONFIRMED |
| S3-3 | cost-rules | `docs/plans/FEATURE_GAPS.md:833` | F-XP-SCOPE-B15 row has no valid status word | CONFIRMED |
| S3-4 | cost-rules | `src/menu_draw.c:1670` | Player text promises ('yet', 'pending') and shows build flags and engine names | CONFIRMED |
| S3-5 | cost-rules | `tests/test_opence_tick.py:42` | Pinned-OpenCE tests ignore config.local and error, not skip, when 899219cc is missing | CONFIRMED |
| S3-6 | critic | `tests/test_mp_offset.py:64` | Offset guard test passes while a devices_clear_area call stays unguarded | CONFIRMED |
| S3-7 | engine-level | `src/level.c:2328` | cc_copy_texture reads fail_free as VRAM bytes while it holds ms timestamp | CONFIRMED |
| S3-8 | engine-rest | `src/discio.c:90` | MP tail guard sends the whole read, not just the tail, through KOS's per-sector cache | CONFIRMED |
| S3-9 | engine-rest | `src/gameplay.c:3898` | POC build: projectile with damage_scale 0 now gets full stun | CONFIRMED |
| S3-10 | engine-rest | `src/menu.c:614` | Campaign ELF sanitize overwrites a saved LEADERBOARD VMU choice | CONFIRMED |
| S3-11 | engine-rest | `src/menu.c:1326` | B in CHANGE GAME does not undo the VEHICLES flip or the GAME OPTIONS reset | CONFIRMED |
| S3-12 | engine-rest | `src/menu.h:773` | Old FIND MATCH PC CROSSPLAY save bit locks bots and Halo 2 maps; no row left to clear it | CONFIRMED/CONFIRMED |
| S3-13 | engine-rest | `src/menu_draw.c:1670` | Player text uses 'yet' (promise wording) in the public-list reasons | CONFIRMED |
| S3-14 | net-core | `src/net/net_kos.c:32` | Link heap/text growth is resident during net matches; the file itself says no offset and no live 2 MB fit | SPLIT: |
| S3-15 | net-core | `src/net_play.h:158` | Held-slot claim by name and colour lets a different console take a dropped player's seat, even with late join off | CONFIRMED |
| S3-16 | net-core | `src/net_play.h:173` | Join and leave serial rows are not rate-capped and a stranger can trigger them | CONFIRMED |
| S3-17 | opence-xplay | `src/net/opence_distributed.c:159` | Unknown/unsupported host distributed kind tears down whole match | PLAUSIBLE/PLAUSIBLE |
| S3-18 | opence-xplay | `src/net/opence_distributed.h:31` | OPENCE_DIST_FIRE_ORIGINS = 12 but OpenCE fire_origins = 93 (12 = vehicle_prediction) | CONFIRMED |
| S3-19 | opence-xplay | `src/net/opence_session.c:162` | Rejection after accept (late refuse) hits STATE, reason lost | CONFIRMED |
| S3-20 | opence-xplay | `src/net/opence_session.c:172` | Countdown (kind 7) while still ADMITTED/receiving settings kills session with STATE | CONFIRMED/CONFIRMED |
| S3-21 | opence-xplay | `src/net/opence_transport.c:81` | Advert port must equal dialled port; NAT port-forward host refused | CONFIRMED |
| S3-22 | opence-xplay | `src/net/opence_transport.c:83` | In-progress host flag 0x02 rejected as PROTOCOL; IN_GAME (-2) path unreachable | CONFIRMED |
| S3-23 | server | `tools/browser-test/gateway/server.py:498` | Per-byte Python WebSocket unmask lets one client stall the shared event loop | PLAUSIBLE |
| S3-24 | server | `tools/browser-test/worker.mjs:120` | No rate limit on POST /signin or Basic auth password guesses | CONFIRMED |
| S3-25 | server | `tools/net-relay/kit/halo-gateway.service:6` | Internet-facing gateway/libslirp and relay run as same user that owns the directory master signing key | CONFIRMED/CONFIRMED |
| S3-26 | server | `tools/net-relay/public_enroll.py:109` | Attacker-chosen keys fill global 64-session / 32-pending tables in EnrollmentRelay, blocking all public sign-up | CONFIRMED |
| S3-27 | sh4zam | `src/net/mp_net_vehicles.c:24` | mp_nv_ease_axis: hand lerp + normalise, 2x per vehicle per tick | CONFIRMED/CONFIRMED |
| S3-28 | sh4zam | `src/net/mp_net_vehicles.c:135` | mp_nv_smooth: hand distance-sqr + lerp loops per vehicle per tick | CONFIRMED/CONFIRMED |
| S3-29 | sh4zam | `src/net/mp_net_vehicles.c:171` | mp_nv_own_correct: hand distance-sqr and velocity lerp | CONFIRMED |
| S3-30 | sh4zam | `src/net/opence_distributed.c:300` | Object axes: hand mag-sqr + one Newton 1/sqrt, not OpenCE normalise | CONFIRMED |
| S3-31 | tunnel-tls | `mk/mp.mk:183` | xp_tunnel.o / xp_route_kos.o miss prerequisite that creates monocypher.h | CONFIRMED |
| S3-32 | tunnel-tls | `src/net/directory_console_kos.c:153` | Signed-time bootstrap falls back to a no-nonce (replayable) reply on HTTP 400 | CONFIRMED |
| nit-1 | cost-rules | `docs/archive/multiplayer/MP_MEMORY.md:3` | MP memory gate record has no AICA/SFX line and no ON-image or non-match-mode end-of-load number | CONFIRMED |
| nit-2 | cost-rules | `mk/chupathingy.mk:14` | mk/chupathingy.mk is never included: DCE_CHUPATHINGY and chupathingy_flow.o never reach a DC ELF | CONFIRMED |
| nit-3 | engine-level | `src/level.c:42536` | mp_level_veh_rows prints 'ev' row with no cap on every state change | PLAUSIBLE |
| nit-4 | net-core | `src/mp_authority.h:2` | Size comments disagree with the code and NET_PROTOCOL.md (25 B compact entry) | CONFIRMED |
| nit-5 | sh4zam | `src/actor_mover.c:633` | libm fabsf in teleport test (re-wrapped base line) | CONFIRMED |
| nit-6 | sh4zam | `src/level.c:22872` | Sky part scale: shz_invf(shz_sqrtf(r2)) | CONFIRMED |
| nit-7 | sh4zam | `src/level.c:30332` | populate_pickups peer loop: hand dx*dx+dy*dy next to shz call | CONFIRMED |
| nit-8 | sh4zam | `src/level.c:39661` | Guest shot fx end point: hand vec3 lerp | CONFIRMED |
| nit-9 | sh4zam | `src/level.c:40016` | Hill rail draw: hand midpoint + 2D dot per frame per hull edge | CONFIRMED |
| nit-10 | sh4zam | `src/level.c:41694` | Crouch eye-height lerp by hand | CONFIRMED |
| nit-11 | sh4zam | `src/level.c:41797` | Passenger fire: hand length + divide-by-sqrt normalise | CONFIRMED |
| nit-12 | sh4zam | `src/level.c:41837` | Seat offer speed2 hand mag-sqr | CONFIRMED |
| nit-13 | sh4zam | `src/level.c:42557` | 1 Hz NET diag rows: hand dist-sqr, dot, distance | CONFIRMED |
| nit-14 | sh4zam | `src/mp_motion.h:92` | Direction from sincos built by hand (8 sites) | CONFIRMED |
| nit-15 | sh4zam | `src/mp_net_vehicles.h:30` | Heat pack float clamp by ternary | CONFIRMED |
| nit-16 | sh4zam | `src/mp_prediction.h:91` | RTT smoothing lerp by hand (2 sites) | CONFIRMED |
| nit-17 | sh4zam | `src/net/opence_level_tick.inc:218` | Native local yaw never wrapped | CONFIRMED |
| nit-18 | sh4zam | `src/net/opence_prediction.c:69` | Prediction error: hand mag-sqr, inconsistent with line 77 | CONFIRMED |
| nit-19 | supply | `.github/workflows/chupathingy-runtime-recover.yml:10` | Spike-only workflows that self-commit and push get merged into feature/multiplayer as dead CI | CONFIRMED |
| nit-20 | supply | `tools/browser-test/public/browser-ethernet.mjs:1` | GPL-2.0-or-later production adapter sits outside the GPL folder with no SPDX line | CONFIRMED |
| nit-21 | supply | `tools/kos-patches/cdrom-dma-done.patch:29` | Patch comment says the counters show on the crash screen; nothing in this repo reads them | CONFIRMED |
| nit-22 | tunnel-tls | `docs/multiplayer/CROSSPLAY_LICENCES.md:47` | KCP said to be 'copied unchanged' but has two local edits | CONFIRMED |
| nit-23 | tunnel-tls | `mk/chupathingy.mk:1` | mk/chupathingy.mk is never included | CONFIRMED |
| S3-33 | tests | `.github/workflows/chupathingy-poc.yml:53` | CI make fixture lacks cdrom.c; both makefile test modules fail in the PR's CI step | REPRODUCED |
| nit-24 | tests | `tests/test_opence_lobby.py:140` | Native lobby harness crashes on a Windows host (clean on Linux ASan) | REPRODUCED |

## S1 blockers

### S1-1 `src/level.c:35693` Unguarded devices_clear_area(&devices) in level_set_map_folder writes about 74 KB past the 16 B devices_none stand-in on every match and FIREFIGHT entry and exit

- **Area:** critic / memory-safety. **Check:** CONFIRMED (re-checked by hand: code path, plus symbol layout of the built PR MP ELF).
- **What:** F-MP-OFFSET (new in this PR, commit 9c3884bc) turns `devices` into `(*devices_at)`. When no campaign is resident, devices_at points at `static uint32_t devices_none[4]` (level.c:448-450), which is only the 16 B head. devices.c:189-192 devices_clear_area sets count, then loops `for i < DEVICE_NAMES(640)` and writes `d->dev[i].bound = 0; d->dev[i].absent = 0`. device_t is 116 B, so this makes 1,280 one-byte zero writes at offsets 98..74,341 past the start of devices_none, into whatever statics the linker places after it. The PR guards the call at level.c:9848 with `if (DEVICES_RESIDENT)`, but not the one in level_set_map_folder (35693). The paths that reach it with devices_at == devices_none: level_multiplayer_run calls level_set_map_folder(map) at 43345 before its loop's campaign_resident_give (so on any match started with no campaign resident, e.g. the first match after boot), then level_set_map(entry_map) at 43521 after the give, on every match exit. FIREFIGHT does the same at 39043 / 39184 (give at 39061). Every one of these changes the map, so map_select_folder returns 1 and the clear runs (map.c:83). The F-MP-OFFSET tracker row and the comment at level.c:445-447 claim that a match never reaches past the head. That claim is false here.
- **Reproduce:** MP ELF: boot, MULTIPLAYER, start any offline or online match (Blood Gulch), then quit to the menu. Exit path: level.c:43521 level_set_map(entry_map) -> 35683 level_set_map_folder -> 35693 devices_clear_area(&devices) with devices_at == (devices_t*)devices_none (campaign_resident_give ran at 43398) -> devices.c:191 writes dev[0..639].bound/absent. Grep: `grep -n "devices_clear_area" src/level.c` shows 9850 guarded (9848 `if (DEVICES_RESIDENT)`) and 35693 unguarded.
- **Fix:** Guard the call like the other one: at level.c:35693 put `#if DCE_MULTIPLAYER\n if (DEVICES_RESIDENT)\n#endif` before `devices_clear_area(&devices);`. A safer option: give devices_clear_area (and the other DEVICE_NAMES walkers in devices.c) an early return when the table is the stand-in, or skip the dev[] loop when d->count == 0 and no device is valid.
- **Measured in the built head MP ELF (sh-elf-nm, default flags):** `devices_none` is at 0x8c345758. It is followed by `gameplay` (45,176 B), `campaign` (26,476 B), `verts_left`, `water_data`, `water_shots_fx`, `water_shots`, `slip_diag`, `water_set` and `pfog_skin`. With SH-4 offsets (`sizeof(device_t)` 116, `bound` +82, `absent` +85, `dev` at +16), the 1,280 zero bytes land as follows:
  - 778 in `gameplay_t`
  - 456 in `campaign_t`
  - 44 in `pfog_skin`
  - 1 in `verts_left` (byte 2)
  - 1 in the `water_data` heap pointer (byte 1)
  So on match exit, a live water buffer pointer can be corrupted before `unload_bsp` frees it, and the `gameplay_t`/`campaign_t` state is overwritten on every match entry and exit. The entry path (`level.c:43345`, before the loop's first `campaign_resident_give`) hits it too, because `devices_at` starts as the stand-in at boot.

## S2 major

### S2-1 `src/net/xp_tunnel.c:645` KCP receive window stays 128 segments on BBA; heap can reach ~159-318 KB, not the documented 52 KB peak

- **Area:** cost-rules / ram-budget. **Check:** CONFIRMED/CONFIRMED.
- **What:** xp_open_tcp calls ikcp_wndsize(32,32), but vendored ikcp.c:1375 raises rcv_wnd to max(rcvwnd, IKCP_WND_RCV=128). Line 645 overrides it only when stream_window is set, and xp_route_kos.c:146 sets that only on a modem. On BBA, xp_step (xp_tunnel.c:596-607) drains KCP only into the 8,192 B stream ring and stops when the ring is full. The route worker keeps stepping every 10 ms (xp_route_kos.c:149-154) even while the game thread is busy, for example during a map load or a slow lobby. The host can then fill rcv_queue up to 128 segments of 60 B IKCPSEG + 1,176 B data, about 159 KB, plus up to 128 out-of-order rcv_buf segments, about 318 KB worst case. CROSSPLAY_TUNNEL_BUDGET.md promises 'window 32, stream 8 KB: under 52 KB peak, about 12 KB idle'. Map end-of-load heap on an ON image is unmeasured (same doc), so the 2 MB gate has no number against this peak. Scope: MP_CHUPATHINGY=1 images only.
- **Reproduce:** BBA link, MP_CHUPATHINGY=1 image, invite join; host sends the 13,136 B settings plus the ~66 KB join burst (doc, measured) while the game thread is not calling t_recv. KCP accepts up to 128 x 1,176 B (rcv_wnd - nrcv_que is advertised), all malloc'd via ikcp_segment_new.
- **Fix:** xp_tunnel.c:645: `t->kcp->rcv_wnd = t->stream_window ? t->stream_window : KCP_WINDOW;` (32 segments: rcv_queue max about 32 x 1.4 KB = 46 KB, plus rcv_buf bounded same, about 92 KB hard worst; fine for fragment count since modem window 3 already joined OK per doc line 162, so host messages fit). Update comment line 644. Fix budget doc row line 18 with segment size up to 1,375 B (MAX_INNER 1400, not KCP_MTU) and add ON-image LOADRAM / heap-after-load row before PASS.
- **Verifier evidence:** Defect real. Checked code path: - xp_tunnel.c:643 `ikcp_wndsize(t->kcp, KCP_WINDOW, KCP_WINDOW);` with KCP_WINDOW = 32 (xp_tunnel.c:13). Vendored third_party/kcp/ikcp.c:1375 `kcp->rcv_wnd = _imax_(rcvwnd, IKCP_WND_RCV);`, IKCP_WND_RCV = 128 (ikcp.c:36). So rcv_wnd ends at 128. - xp_tunnel.c:644 comment says author knows this. xp_tunnel.c:645 `if (t->stream_window) t->kcp->rcv_wnd = t->stream_window;`. Only setter is xp_route_kos.c:146 `else if (net_link_type() == NET_LINK_MODEM) r->tunnel.stream_window = XP_MODEM_RECEIVE_WINDOW;` (3). On BBA stream_window = 0 (calloc), so rcv_wnd stays 128. - Drain: xp_step xp_tunnel.c:596-607 moves KCP data only into 8,192 B ring (XP_STREAM_RING, ...

### S2-2 `tools/build-game.ps1:29` build-game.ps1 never exports OPENCE_SOURCE, so its MP and full-image builds stop at directory TLS

- **Area:** cost-rules / build. **Check:** CONFIRMED/CONFIRMED.
- **What:** mk/directory.mk:21/24 reads $(OPENCE_SOURCE) as a make or environment variable and exits 'Set OPENCE_SOURCE to pinned native checkout'. build-game.ps1:27-30 reads config\config.local but exports only KOS_BASE|KOS_CC_BASE|DC_OUT|CDI_OUT|MSYS2_ROOT. The project keeps OPENCE_SOURCE in config.local (AGENTS.md). So `build-game.ps1 -Content multiplayer` (mp-disc) and the both-halves image (`disc` -> $(MP_TARGET)) now fail unless the user also sets an OS environment variable. Neither MULTIPLAYER_BUILD.md step 5 nor BUILD.md mentions the new requirement. Only docs/archive/multiplayer/DIRECTORY_RUNTIME.md:48 does.
- **Reproduce:** Put OPENCE_SOURCE=... only in config/config.local, leave the environment clean, run tools/build-game.ps1 -Content multiplayer disc -> make mp-disc -> build/mp/libdirectory-tls.a -> 'Set OPENCE_SOURCE to pinned native checkout for directory TLS', exit 1.
- **Fix:** tools/build-game.ps1:29, add the key to the regex: `'^(KOS_BASE|KOS_CC_BASE|DC_OUT|CDI_OUT|MSYS2_ROOT|OPENCE_SOURCE)=(.+)$'`. make reads env vars as make variables, so directory.mk:21/24 then pass. The value goes to the Windows python as given, so no cygpath step is needed. build-game.sh only cygpaths the vars it uses itself. Also change config/paths.example.cfg:32: drop "Optional" and say the MULTIPLAYER ELF / both-halves image need it (directory TLS). Add one line to docs/MULTIPLAYER_BUILD.md build step: MP ELF needs OPENCE_SOURCE (pinned 899219cc).
- **Verifier evidence:** Bug real. Read build-game.ps1 1-60 + 160-266, build-game.sh full, mk/directory.mk full, mk/mp.mk key lines (grep), Makefile disc rule, config/paths.example.cfg, DIRECTORY_RUNTIME.md 44-52, MULTIPLAYER_BUILD.md (grep only). Chain: 1. build-game.ps1:29 exports only `'^(KOS_BASE|KOS_CC_BASE|DC_OUT|CDI_OUT|MSYS2_ROOT)=(.+)$'` to env. OPENCE_SOURCE goes only into $cfgValues (line 28). No later line reads $cfgValues["OPENCE_SOURCE"]. No line adds `OPENCE_SOURCE=` to $MakeArgs (grep of env:/MakeArgs, lines 140-254). 2. build-game.sh:7-17 sets KOS_BASE/DC_OUT/PYTHON/CDI_OUT, sources environ.sh, runs `make`. Never reads config.local. No grep hit for OPENCE in it. 3. Makefile and mk/*.mk never ...

### S2-3 `tools/net/prepare_directory_tls.py:10` MP ELF build needs OpenCE commit 899219cc; shared clone is 8102e711, yet the files it extracts are byte-identical there

- **Area:** cost-rules / build. **Check:** CONFIRMED/CONFIRMED.
- **What:** Every MP link now depends on build/mp/libdirectory-tls.a and directory_native_crypto.c (mk/mp.mk:228, mk/directory.mk:20-25). These come from `git archive 899219cc port/third_party/mbedtls/` (prepare_directory_tls.py:10,24) and `git show 899219cc:port/linux/src/p2p_crypto.c` / monocypher (prepare_directory_crypto.py:15,40). The project's shared OpenCE clone is at 8102e711. If it lacks commit 899219cc, mp-elf fails. So does `make disc` for the full single image, because mk/mp.mk:84-87 makes `disc` depend on $(MP_TARGET) whenever the disc folder holds mpgame.bin. The pinned inputs are identical at 8102e711: mbedtls tree bd90e688, monocypher tree 36a30a81, p2p_crypto.c blob 3ddcc2af at both revisions. The base MP ELF needed no OpenCE checkout at all.
- **Reproduce:** git -C <shared OpenCE clone at 8102e711, no 899219cc object> archive 899219cc port/third_party/mbedtls/ -> 'fatal: not a valid object name'; make mp-elf stops at $(DIRECTORY_TLS)/provenance.json. Check equality: git -C <OpenCE 899219cc clone> rev-parse 8102e711:port/third_party/mbedtls 899219cc:port/third_party/mbedtls -> both bd90e6880f55...
- **Fix:** Smallest fix, two parts. (1) tools/build-game.ps1:29 add OPENCE_SOURCE to the exported key list (`^(KOS_BASE|KOS_CC_BASE|DC_OUT|CDI_OUT|MSYS2_ROOT|OPENCE_SOURCE)=`) and convert it with cygpath in tools/build-game.sh like DC_OUT, so make sees it. (2) Pin stays commit 899219cc (provenance and AGPL notice in docs/multiplayer/CROSSPLAY_LICENCES.md name it). Before merge, Lead runs `git -C <OPENCE_SOURCE> fetch origin 899219cc0a14b03bc12f0517a1e9ee4c37158af8` (a fetch only, no checkout) and adds one line to docs/MULTIPLAYER_BUILD.md: MP ELF needs OPENCE_SOURCE holding object 899219cc, the fetch command, and `make directory-deps` as check. Optional hardening in both prepare scripts: run `git ...
- **Verifier evidence:** Code path real, checked in code. - tools/net/prepare_directory_tls.py:10 `REVISION='899219cc0a14b03bc12f0517a1e9ee4c37158af8'`, :22-23 `git ... archive REVISION PREFIX` with check=True. tools/net/prepare_directory_crypto.py:15 same pin, :39-41 `git show f'{OPENCE_REVISION}:{path}'` for p2p_crypto.c, LICENSE, 6 monocypher files, check=True. - mk/directory.mk:20-25: rules for $(DIRECTORY_TLS)/provenance.json and $(DIRECTORY_NATIVE)/directory_native_crypto.c run those scripts with --source "$(OPENCE_SOURCE)". :10 `MP_LIBS += build/mp/libdirectory-tls.a`; :9 adds directory_*.o to MP_ONLY_OBJS; :32 every directory_%.o depends on both outputs. - mk/mp.mk link rule: `$(MP_TARGET): $(MP_OBJS) ...

### S2-4 `src/gameplay.c:1143` Headshot instant kill hits remote humans but never the host's own human

- **Area:** engine-rest / gameplay-parity. **Check:** CONFIRMED/CONFIRMED.
- **What:** The headshot rule is gated `a && ...`, so it only fires for actor slots. This PR makes guest humans actor slots (GP_AI_REMOTE_HUMAN). A pistol or sniper headshot now kills a guest outright, but the same shot on the host's local player (body < 0) only does body damage. OpenCE OPENCE_SOURCE/source/objects/damage.c:1240-1259 kills any biped on a _damage_can_cause_headshots hit when game_engine_running(), players included, and doubles damage for _damage_can_cause_multiplayer_headshots (WPN_DAMAGE_CAN_CAUSE_MULTIPLAYER_HEADSHOTS, weapon.h:126, not used here). The PR added the matching local-player exception for backstab (player_backstab, gameplay.c:1123) but not for headshots.
- **Reproduce:** Online, host plus 1 guest, both unshielded. The guest headshots the host with the pistol: the host takes normal body damage. The host headshots the guest: the guest dies at once (killed_instantly). grep -n 'WPN_DAMAGE_CAN_CAUSE_HEADSHOTS' src/gameplay.c
- **Fix:** src/gameplay.c:1143. Match OpenCE game_engine_running() with mp_match, which is NULL in campaign: ``` if ((a || mp_match) && damage_amount > 0.0f && head && def) { if (def->flags & WPN_DAMAGE_CAN_CAUSE_HEADSHOTS) killed_instantly = 1; else if (mp_match && (def->flags & WPN_DAMAGE_CAN_CAUSE_MULTIPLAYER_HEADSHOTS)) actual *= 2.0f; } ``` Put it before the `body_loss = actual` line, so x2 lands in body_loss. Existing `#if DCE_MULTIPLAYER if (killed_instantly) pl->health = 0` (~:1196) already handles the player kill. Update the :1141 comment. Parity confirm vs damage.c ~1240-1267. Cost: 0 B RAM, 0 VRAM, few instructions.
- **Verifier evidence:** Bug real. Path checked in default MP build. - src/gameplay.c:1143 `if (a && damage_amount > 0.0f && head && def && (def->flags & WPN_DAMAGE_CAN_CAUSE_HEADSHOTS)) killed_instantly = 1;`. Comment at :1141-1142 says rule skips player unit ("the campaign"). No mp_match branch. Base has same line (:1069) but no remote humans then. - head work for local player too. :1057-1066 `index = a ? body_test(...) : -1; ... wpn_body_band_material(bt, a ? ... : WPN_VIEW_FRONT, z_fraction)`, then `head = (m->flags & WPN_MATERIAL_HEAD) != 0`. So host player can get head=1. Only the `a &&` gate stop the kill. - Kill path for player is there but nothing feed it. :1123 `if (!a && mp_match && d->player_backstab) ...

### S2-5 `src/gameplay.c:4968` Online guests never pick up health packs, overshield or active camo

- **Area:** engine-rest / gameplay-parity. **Check:** CONFIRMED/CONFIRMED.
- **What:** gameplay_mp_human_collect_inventory, through collect_inventory with a peer, skips every kind below GP_PICKUP_GRENADE or at/after GP_PICKUP_SUPPLY. That covers GP_PICKUP_HEALTH, GP_PICKUP_SHIELD and GP_PICKUP_CAMO. level.c mp_level_remote_pickup (level.c:41654) is the only remote-human pickup path, and no other path gives a guest a powerup. So in an online match the host's human can take health, overshield and camo, but guest humans walk over them. This makes the match asymmetric (host advantage) and departs from OpenCE players.c player_examine_nearby_objects:4595 -> player_handle_powerup_equipment:4499, which runs for every player. The tracker row F-NET-GUEST-ITEMS (FEATURE_GAPS.md:542) does not list this. Only F-MP-GUEST-NAMES mentions camo ('a guest cannot take the powerup yet').
- **Reproduce:** Online Slayer on Blood Gulch, host plus 1 guest. The guest takes damage, then walks onto a health pack or the overshield: nothing is taken and the item stays. The host does the same and gets it. Code: gameplay.c:4968 `if (peer && (p->kind < GP_PICKUP_GRENADE || p->kind >= GP_PICKUP_SUPPLY)) continue;`
- **Fix:** Smallest fix: drop HEALTH/SHIELD/CAMO from the peer skip at gameplay.c:4968. Pass the owner actor (or a peer vitality struct: health*, shield*, over_charging*, shield_stun*, camo_ticks*) in pickup_inventory_peer_t. In the HEALTH/SHIELD/CAMO branches (gameplay.c:4970-4977 reach centre uses g->player.crouched; 5006-5033 write g->player.*), write to the peer's state when peer != NULL, the same way the grenade branch swaps `count` at 5022-5024. Then in mp_level_remote_pickup (level.c:41669) add an else branch for c.kind HEALTH/SHIELD/CAMO, and carry the camo timer and over-charge in SNAP. Keep the gate the same: health below 100, shield at 100 or less. Until coded, add HEALTH and OVERSHIELD ...
- **Verifier evidence:** Confirmed. Real defect. Guest never get health, overshield, camo in online match. No path give it. Chain: 1. Guest local path off. level.c:34460-34463 `#if DCE_MULTIPLAYER if (!mp_level_guest()) #endif if(campaign_armed && player_vehicle<0 && gameplay_collect_inventory(...))`. mp_level_guest (level.c:39439) = mp_mode==2 && role==NET_ROLE_GUEST. So DC guest never collect locally. 2. Host side for guest: mp_level_remote_tick (level.c:41888) -> mp_level_remote_weapon (41895) -> mp_level_remote_pickup (41747) -> gameplay_mp_human_collect_inventory (level.c:41668, gameplay.c:5064) -> collect_inventory with peer non-NULL (gameplay.c:5071). 3. gameplay.c:4968 `if (peer && (p->kind < ...

### S2-6 `src/net/net_kos.c:636` Any 121 B DCEDIR1 datagram makes net_link_recv return 0, so the frame's receive drain stops

- **Area:** net-core / dos. **Check:** CONFIRMED/CONFIRMED.
- **What:** net_link_recv hands every datagram to directory_publish_intercept. That function (directory_publish.c:262-276) returns 1 for ANY 121-byte packet that starts with "DCEDIR1\0", from any source, even when no publisher is running. net_link_recv then returns 0. net_play_poll (net_play.h:470-471) reads 0 as 'queue empty' and breaks out of its drain loop. So one junk datagram ends the drain for that whole frame. If someone sends more of these than the frame rate (more than 60/s, about 7 KB/s), they pile up in the socket queue ahead of real INPUT/HELLO/PING traffic. Game packets then wait behind them with no bound, guests hit the 15 s NET_DROP_MS timer and get dropped. A listed FIND MATCH host is an easy target: its ip:port is public in the directory row.
- **Reproduce:** Host a FIND MATCH lobby with one guest. From any PC, send UDP datagrams to host_ip:5150, 121 bytes each, starting with the 8 bytes 'D','C','E','D','I','R','1',0, at 120 per second. Each host frame drains at most the packets ahead of one junk datagram, so the backlog grows by about 60-90 datagrams per second. The guest's INPUT/PING arrive later and later, and after 15 s net_session_tick marks the guest NET_S_LOST. grep: `grep -n 'if (n <= 0) break' src/net_play.h` and `grep -n 'return 0;}' src/net/net_kos.c`.
- **Fix:** Smallest: in net_link_recv (src/net/net_kos.c:626-638) skip intercepted datagram and read next instead of returning 0, with bound so frame never spins: ```c for (unsigned k = 0; k < 8; k++) { socklen_t al = sizeof a; const ssize_t n = recvfrom(net.sock, buf, cap, 0, (struct sockaddr *)&a, &al); if (n < 0) return (errno == EAGAIN || errno == EWOULDBLOCK) ? 0 : -1; *ip = ntohl(a.sin_addr.s_addr); *port = ntohs(a.sin_port); if (!(directory_publish_intercept && directory_publish_intercept(buf, (unsigned)n, *ip, *port))) return (int)n; } return 0; ``` Better alt: return distinct -2 for intercepted, and net_play.h:471 do `if (n == -2) continue; if (n <= 0) break;` (still counts toward ...
- **Verifier evidence:** Code path real, compiled in MP build (mk/mp.mk:87 include mk/directory.mk; mk/directory.mk:9 adds build/mp/directory_publish.o to MP_ONLY_OBJS, so weak symbol resolves non-NULL). Chain: - src/net/net_kos.c:636 `if(directory_publish_intercept&&directory_publish_intercept(buf,(unsigned)n,*ip,*port))return 0;` - src/net/directory_publish.c:262-263 `if(size!=121||memcmp(data,"DCEDIR1\0",8))return 0;` then line 276 `return 1;` unconditional. Publisher state (p, p->stop, p->done, data[8]==2) and source ip/port only gate the copy, not the return value. So any 121 B "DCEDIR1\0" datagram from anyone, publisher running or not, returns 1. - src/net_play.h:468-471 `for (unsigned i = 0; i < ...

### S2-7 `tools/browser-test/gateway/server.py:564` 16-connection cap counts live WebSockets; kit sets MAX_LEASES=16, so a full room cannot renew and every lease dies at 600 s

- **Area:** server / resource-limit. **Check:** CONFIRMED/CONFIRMED.
- **What:** handle() bumps self.connections and keeps it held for the whole websocket() call (line 654 runs inside the try, decrement only in finally at 667). The kit unit sets HALO_GATEWAY_MAX_LEASES=16 (tools/net-relay/kit/halo-gateway.service:12). With 16 leases open, connections==16, so every new HTTP request gets writer.close() and no reply: renew POST, create, DELETE. Leases are MAX_LEASE_SECONDS=600 and only live on via renew POST (guest-network.mjs:19-37). So all players drop at lease expiry. At 15 sockets only one slot is left for all control traffic. A new player gets a bare close, which the Worker reports as 503 'Guest gateway unavailable', not 'room_full'.
- **Reproduce:** Kit config: open 16 leases plus WebSockets (8 clients x 2). After ~300 s each browser POSTs /api/guest-network/<lease> to renew. server.py:564 closes each one, renewState goes 'failed', retries every 15 s also refused, and the socket ends at expiresAt (<=600 s). grep: `grep -n 'connections>=16' tools/browser-test/gateway/server.py` and `grep -n MAX_LEASES tools/net-relay/kit/halo-gateway.service`.
- **Fix:** Smallest change: stop counting the upgraded socket against the HTTP cap. Live sockets are already bounded by MAX_LEASES through lease.consumed (:463/:466). In handle(), add `counted=True` after `self.connections+=1` (:567). Change :653-654 to: elif method=='GET' and headers.get('upgrade','').lower()=='websocket': self.connections-=1; counted=False await self.websocket(reader,writer,lease,headers) In the finally at :667, use `if counted: self.connections-=1`. Another option: cap HTTP at a separate constant (e.g. 16) and keep sockets limited only by MAX_LEASES. Add a test: open MAX_LEASES=16 sockets, then a renew POST must return 200.
- **Verifier evidence:** Code path checked at PR head. Bug real. 1. Cap: server.py:564-567 `if self.connections>=16: writer.close(); return` then `self.connections+=1`. Decrement only in `finally` at :667. When the cap is hit the socket is closed with no HTTP reply. 2. WebSocket holds a slot for its whole life: server.py:653-654 `elif method=='GET' and headers.get('upgrade','').lower()=='websocket': await self.websocket(reader,writer,lease,headers)` runs inside the try. websocket() (:453-546) only returns when the from_browser/to_browser/heartbeat tasks end (:537). There is no decrement anywhere in websocket(). grep shows `connections` only at :172, :564, :567, :667. 3. One socket per lease: :463 refuses an upgrade ...

### S2-8 `tools/browser-test/gateway/server.py:694` Browser enrollment route skips revoked list and public sign-up caps

- **Area:** server / auth. **Check:** CONFIRMED/CONFIRMED.
- **What:** gateway-env.sh always writes HALO_ENROLLMENT_URL/TOKEN_FILE/MASTER_KEY (tools/net-relay/kit/gateway-env.sh:14-16). So the deployed gateway turns on /api/device-enrollment with EnrollmentRelay class 'public' (server.py:694), reachable via Worker -> origin.DOMAIN/api/* -> 18116. That path calls the operator API directly. It never reads revoked.txt, and it has none of public_enroll.py's limits: 3 new identities per IPv4 per day, 12 per IPv6 /48, 100 total per day. revoke_key.py:4 says the refused list stops public sign-up from re-adding a key, and only public_enroll.py:104 checks it. halo-directory.service passes the directory no revoked list. So a revoked key re-registers through the browser page, and anyone can mint public keys past the daily caps. Under PUBLIC_ACCESS=1 a session is free from GET / (20 per minute per IP).
- **Reproduce:** 1) revoke_key.py <id> (removes from approved.json, appends revoked.txt). 2) In the browser page (session cookie), POST /api/device-enrollment/challenge {publicKey: same key}, sign, POST /register. Path: server.py:591-625 -> enrollment.py handle -> operator_request with class public. No revoked check, so the key is approved again. grep: `grep -rn revoked tools/browser-test/gateway` returns nothing.
- **Fix:** Smallest fix: build one shared policy object and use it on both paths. Move PublicEnrollment's checks (is_revoked plus the daily/IP-group caps) so that EnrollmentRelay.handle, or a wrapper around it, applies them when enrollment_class=='public'. In server.py main(), wrap the relay in a PublicEnrollment-style policy keyed on the Worker's client tag (x-halo-client, an HMAC of the IP group from worker.mjs:153-156), with HALO_PUBLIC_ENROLL_REVOKED=/var/lib/halo/private/revoked.txt and the shared state file. Simpler alternative: stop gateway-env.sh writing the three HALO_ENROLLMENT_* lines (or default HALO_ENROLLMENT_CLASS to unset, so the 503 enrollment_unavailable path runs). Then browsers use ...
- **Verifier evidence:** Checked in PR head code. Path is real and compiled/deployed by default. 1) tools/net-relay/kit/gateway-env.sh:14-16 always write HALO_ENROLLMENT_URL=http://127.0.0.1:18118, HALO_ENROLLMENT_TOKEN_FILE, HALO_ENROLLMENT_MASTER_KEY. halo-gateway.service loads that file through EnvironmentFile=/var/lib/halo/private/gateway.env. The cutover/later-stages.sh:17-18 'gateway' stage runs gateway-env.sh and then install.sh gateway. 2) server.py:688-694: `if any(enrollment_fields): ... enrollment=EnrollmentRelay(url,token,master,enrollment_class=os.environ.get('HALO_ENROLLMENT_CLASS','public'))`. So class is 'public' by default. 3) Reachable: Caddyfile origin.DOMAIN `handle /api/* { reverse_proxy ...

### S2-9 `docs/multiplayer/CROSSPLAY_LICENCES.md:60` Doc says crossplay disc carries LICENSES.TXT, but no committed code makes it and AGPL text missing

- **Area:** supply / licence-compliance. **Check:** CONFIRMED/CONFIRMED.
- **What:** Lines 60, 80 and 81 say the Build 15 crossplay disc and web image stage carry LICENSES.TXT (Mbed TLS, Monocypher, KCP, GPL-3.0, AGPL-3.0 texts plus source offer). No tracked file outside docs names LICENSES.TXT: no mk rule, stage script or disc tool writes it. No AGPL-3.0 text is in the tree at all; the only GPL-3.0 text is tools/browser-test/core-patches/LICENSE-EJS-GPL-3.0.txt. So an MP_CHUPATHINGY=1 image built from this commit ships GPL/AGPL-derived code (SPDX AGPL-3.0/GPL-3.0 on 42 src/net files) with no licence text and no source offer. Line 42 also still says 'Open: no image carries them yet', which contradicts line 60. Compliance is claimed, not reproducible from the commit.
- **Reproduce:** git -C <PR tree> grep -n 'LICENSES.TXT' -- . ':!docs' -> no hits. git ls-files | grep -iE 'agpl|gpl-3|LICENSES' -> only core-patches/LICENSE-EJS-GPL-3.0.txt and the two third_party/licenses files.
- **Fix:** Smallest fix, option 1: make doc honest. Change lines 60, 80, 81 to OPEN, matching line 42. No image carries LICENSES.TXT yet. Option 2: make claim true. - Commit third_party/licenses/GPL-3.0.txt and AGPL-3.0.txt. - Add one stage step that writes LICENSES.TXT on every MP disc/web stage: the mp-disc rule in mk/mp.mk, or tools/stage_discs.py plus the browser-test stage. - Always include: mbedtls-LICENSE.txt and monocypher-LICENCE.md. - When MP_CHUPATHINGY=1, also include: third_party/kcp/LICENSE, GPL-3.0 and AGPL-3.0 texts, and a source offer naming the commit hash. - Add one host test that checks the staged file exists and holds each text. - Then fix line 42 so it agrees.
- **Verifier evidence:** Defect real: doc claims something no code does. Severity lower: S3, not S2. Doc at PR head: - line 60: "**Done for Build 15:** the crossplay disc carries `LICENSES.TXT` with these texts and the source offer." - line 80: "The Build 15 crossplay disc carries `LICENSES.TXT`: the Mbed TLS, Monocypher and KCP texts, the GPL-3.0 and AGPL-3.0 texts, and a source offer naming the commit." - line 81: "The Build 15 web image stage carries `LICENSES.TXT`; earlier images are unchanged." - line 42 (Mbed TLS/Monocypher row): "**Open:** the notices are in the repository but no image carries them yet". This says the opposite of 60/81. What code shows: - `git grep -nI -i ...

### S2-10 `tools/browser-test/core-patches/README.md:71` Web tool serves GPL Flycast core that links prebuilt flycast_stubs.o with no source, and page has no licence/source offer

- **Area:** supply / licence-compliance. **Check:** CONFIRMED/CONFIRMED.
- **What:** The core links an upstream prebuilt object (build-network.sh:36-37 checks only its sha256, then line 100 links "$STUBS"). README line 71 admits 'its source is absent upstream'. The resulting GPL binary (runtime-config.mjs pins flycast_libretro-vmu.js/.wasm) is served to visitors from R2 by worker.mjs. GPL-2.0/3.0 make anyone who distributes the object code supply complete corresponding source; a linked object with no source breaks that. Also tools/browser-test/public/index.html and the other public/*.html/app.mjs carry no licence notice, no source link and no written offer. CROSSPLAY_LICENCES.md:43 itself says 'its corresponding source must stay available to visitors'.
- **Reproduce:** grep -n -i 'licen\|source\|gpl\|github' tools/browser-test/public/index.html tools/browser-test/public/*.html tools/browser-test/public/app.mjs -> no output. grep -n STUBS tools/browser-test/core-patches/build-network.sh -> lines 31,37,100.
- **Fix:** (1) Commit a source for the stubs (e.g. core-patches/flycast_stubs.c that defines the same symbols; check against `emnm flycast_stubs.o`), build it in build-network.sh with emcc -c, and remove the prebuiltSha256 path at :35-37. If that cannot be done, do not serve the core built with the object. (2) Add a short footer to public/index.html (and signin.html) that links to the repo's tools/browser-test/core-patches at the deployed commit, the pinned upstream commits in pins.json (flycast 2c48c01, the nasomers/flycast-wasm pin, the EJS-RetroArch pin) and the GPL-2.0/GPL-3.0 texts. Serve LICENSE-GPL-2.0.txt and LICENSE-EJS-GPL-3.0.txt as static assets under public/. Coverage: read in full: ...
- **Verifier evidence:** Finding is real, but line wrong: it is README.md:61, not :71 (line 71 is in the VMU section). The defect path works every time the tool is deployed: 1. Unsourced object linked into the GPL core. build-network.sh:31 `STUBS="${STUBS:-$(pwd)/build/flycast_stubs.o}"`, :35 comment "Upstream ships this object prebuilt, with no source", :36-37 checks only sha256 against pins.json:67 `"flycast_stubs.o": "35cac15b..."`, :100 `"$STUBS" \` goes into the emcc link of flycast_libretro.js/.wasm. README.md:61 says "its source is absent upstream and remains an explicit provenance limitation". NOTICE.md says Flycast is GPL-2.0+ and the EJS frontend is GPL-3.0. So the linked binary's complete corresponding ...

### S2-11 `tools/flycast-kit/tester.py:243` Identity is written to the VMU before enrollment; a failed enrollment is never retried

- **Area:** supply / correctness. **Check:** CONFIRMED/CONFIRMED.
- **What:** prepare_vmu() makes a new seed and writes HALONETK to the kit VMU (write_atomic, line 247) before main() enrolls (lines 263-267). If enroll()/register() then raises (network down, 4xx, 'Enrollment was refused', bad JSON), the identity is already on disk. On the next launch identity_of() finds it, created=False, and enrollment is skipped for good. The tester then has a key the directory never approved, and nothing tells them. Manual mode has the same problem: the public key prints only on the first run. test_tester.py has no test for this.
- **Reproduce:** Run python tester.py --config kit.json with enrollment.url unreachable: KitError, exit 1. Run it again with the URL fixed: no enroll/register request is sent (created is False) and Flycast starts with an unregistered key.
- **Fix:** Make enrollment state durable and separate from identity creation. In main(), after register() succeeds in endpoint mode, write a marker with write_atomic(data/'enrolled', _public(seed).hex().encode()). Do the same in manual mode, or keep printing the key until an operator confirms. Replace the gate at :264 with: `marker = data/'enrolled'` `if not marker.exists() or marker.read_text().strip() != _public(seed).hex():` then call enroll/register, and write the marker only when register returns without raising. In manual mode, print the key on every run while the marker is missing. Also wrap the urllib/json errors in enroll/register as KitError, so the user sees a plain message and not a ...
- **Verifier evidence:** The defect is real. I traced the path in the PR head. prepare_vmu() at tester.py:241-248 does `seed = identity_of(data)`, then `created = seed is None`, and when created it calls `put_file(data, 'HALONETK', identity_vms(seed))`. Then `write_atomic(path, bytes(data))` at :247 commits the new identity to data/vmu_save_A1.bin with fsync+os.replace. Only after that does main() enroll, at :263-267: `seed, created = prepare_vmu(...)` / `if created: reply = enroll(...); if reply: register(..., seed)`. Every way enroll/register can fail leaves the identity on disk: - KitError 'Enrollment reply did not match' (:184) - KitError 'Enrollment was refused' (:202) - urllib URLError/HTTPError from opener ...

## S3 minor

### S3-1 `docs/multiplayer/CROSSPLAY_LICENCES.md:1` Detail docs outside archive, a second roadmap, unindexed archive notes, orphan .patch.gz

- **Area:** cost-rules / docs-lean. **Check:** CONFIRMED.
- **What:** The lean rule is one INDEX.md per category with detail in docs/archive/<category>/. CROSSPLAY_LICENCES.md is the only non-INDEX file in any category folder. docs/plans/MP_ROADMAP.md is a second item-state list ('Built', 'In progress') beside the one tracker. These archive notes are in no INDEX.md: CHUPATHINGY_POC_CHECKPOINT.md (linked from nowhere), CHUPATHINGY_HARDWARE_TEST.md, CONSOLE_IDENTITY.md, CROSSPLAY_TUNNEL_BUDGET.md, DIRECTORY_FETCH_DIAGNOSTICS.md. docs/archive/multiplayer/checkpoints/public-catalog-design-handover.patch.gz (13,972 B, 323-line docs patch) is linked from nowhere, and test_no_local_paths cannot scan inside it (decompressed by hand: no local path found).
- **Reproduce:** for b in CHUPATHINGY_POC_CHECKPOINT CONSOLE_IDENTITY CROSSPLAY_TUNNEL_BUDGET DIRECTORY_FETCH_DIAGNOSTICS CHUPATHINGY_HARDWARE_TEST public-catalog-design-handover; do grep -l $b docs/*/INDEX.md; done -> none
- **Fix:** 1. Run `git mv docs/multiplayer/CROSSPLAY_LICENCES.md docs/archive/multiplayer/CROSSPLAY_LICENCES.md`. Change the INDEX.md:52 link to `../archive/multiplayer/CROSSPLAY_LICENCES.md` and give it its own index row. 2. Move docs/plans/MP_ROADMAP.md to docs/archive/multiplayer/ and point the INDEX.md:9 row at it. Better: fold its item states into the FEATURE_GAPS.md rows and keep MP_ROADMAP only as a short pointer. 3. Add rows in docs/multiplayer/INDEX.md for CHUPATHINGY_POC_CHECKPOINT, CHUPATHINGY_HARDWARE_TEST, CONSOLE_IDENTITY, CROSSPLAY_TUNNEL_BUDGET and DIRECTORY_FETCH_DIAGNOSTICS. 4. Remove the blank lines at INDEX.md 48/51/53/55/57 so the table stays in one piece, and delete the duplicate ...
- **Verifier evidence:** Checked at PR head (<PR tree>). Finding true. One part needs correction: the .patch.gz does have one reader. 1. `ls docs/multiplayer/` gives only CROSSPLAY_LICENCES.md and INDEX.md. No other category folder (audio, bug, build, campaign, feature, firefight, graphics) holds a non-INDEX file. CROSSPLAY_LICENCES.md:1 is "# Crossplay licence list", a "Working list for the owner's licence decision", so it is a detail note sitting outside docs/archive/multiplayer/. INDEX.md:52 (MP-DIRECTORY-SERVICE) links it as `[the licence list](CROSSPLAY_LICENCES.md)`. 2. docs/plans/MP_ROADMAP.md is new (+56 lines). It has an `| Item | State |` table with "Built ...", "In progress" and ...

### S3-2 `docs/multiplayer/INDEX.md:48` Multiplayer INDEX table broken by blank lines; duplicate MP-07 row

- **Area:** cost-rules / docs-lean. **Check:** CONFIRMED.
- **What:** The PR adds rows after blank lines 48, 51, 53, 55 and 57. In Markdown a blank line ends the table, so the rows MP-READ, F-NET-TRANSPORT, MP-DIRECTORY-SERVICE, MP-DIRECTORY-CLIENT, MP-DIR-DIAG and F-PVP-CHUPATHINGY show as loose text, not table rows. MP-07 is now listed twice (lines 19 and 22). docs/BUILDS.md has the same blank-line split at lines 62 and 67.
- **Reproduce:** grep -n '^$' docs/multiplayer/INDEX.md -> 2,4,48,51,53,55,57; grep -n 'MP-07' docs/multiplayer/INDEX.md -> 19 and 22
- **Fix:** docs/multiplayer/INDEX.md: delete the empty lines 48, 51, 53, 55, 57, then delete one of the two MP-07 rows. Line 19, added by the PR, is the smallest diff to drop (line 22 is the old one already in base; line 19 sits in ID order, so keeping 19 and dropping 22 also works). docs/BUILDS.md: delete empty lines 62 and 67. Move the HTML comment at line 68 above the table, or delete it, so rows 63-74 stay in one table.
- **Verifier evidence:** Checked at PR head <PR tree>, plus diff against origin/feature/multiplayer. Finding true. docs/multiplayer/INDEX.md: header at line 5, delimiter row at line 6, rows 7-47 continuous. Lines 48, 51, 53, 55 and 57 are empty, and the PR adds all of them (diff hunk @@ -37,3 +43,16 @@ shows "+" blank lines between the "+| MP-READ |", "+| F-NET-TRANSPORT |", "+| MP-DIRECTORY-SERVICE |", "+| MP-DIRECTORY-CLIENT |", "+| MP-DIR-DIAG |" and "+| F-PVP-CHUPATHINGY |" rows). In GFM a blank line ends a table, and a pipe line with no header plus delimiter row after it is a plain paragraph. So line 49 (MP-READ), 50 (F-NET-TRANSPORT), 52 (MP-DIRECTORY-SERVICE), 54 (MP-DIRECTORY-CLIENT), ...

### S3-3 `docs/plans/FEATURE_GAPS.md:833` F-XP-SCOPE-B15 row has no valid status word

- **Area:** cost-rules / tracker. **Check:** CONFIRMED.
- **What:** Its status cell starts 'Modem crossplay isn't in this build...'. It has none of DONE / CODED / PARTLY / OPEN / DEPARTURE / PARKED. Every other row the PR adds passes this check.
- **Reproduce:** git diff -U0 origin/feature/multiplayer...HEAD -- docs/plans/FEATURE_GAPS.md | grep '^+|' | awk -F'|' '{print $2,$4}' | grep -v -E ' (DONE|CODED|PARTLY|OPEN|DEPARTURE|PARKED)'
- **Fix:** Put a status word at the start of the status cell at FEATURE_GAPS.md:833. For example: "PARKED 2026-11-07 (owner: ship without the host throttle). Modem crossplay isn't in this build: ..." This fits because modem crossplay was decided not now, with the reason given. Or, if the row is meant to track broadband crossplay: "PARTLY 2026-11-07, Flycast only, console owed. Modem crossplay isn't in this build: ...". Leave the rest of the text as it is.
- **Verifier evidence:** Confirmed. At PR head, docs/plans/FEATURE_GAPS.md:833 reads "| F-XP-SCOPE-B15 | Crossplay scope of this build (owner 2026-11-07: ship without the host throttle) | Modem crossplay isn't in this build: a modem Dreamcast stays on DCE netcode, sees the official and public rows, joins none. Broadband crossplay is tested on Flycast only, not proven ... |". The status cell (column 3) has none of DONE / CODED / PARTLY / OPEN / DEPARTURE / PARKED anywhere in it. I ran the repro on the PR diff and it flags only the table header and this row. So every other row the PR adds passes, and the claim is accurate. The tracker's own rule at the top of the same file (FEATURE_GAPS.md "How to update this file ...

### S3-4 `src/menu_draw.c:1670` Player text promises ('yet', 'pending') and shows build flags and engine names

- **Area:** cost-rules / player-text. **Check:** CONFIRMED.
- **What:** The 'No promises in text' rule bans 'yet' in menu notes: menu_draw.c:1670 'Dedicated servers cannot be joined yet.', 'Mode not supported yet.', and :1671 'Joining public games is not ready yet.'. Player docs show build flags and 'pending' work: GAME_GUIDE.md:463 and CONTROLS.md:15 ('built with `MP_OPENCE=1`', 'native OpenCE'), CONTROLS.md:13 and :18 ('remain pending', 'still pending'), GAME_GUIDE.md:547 and CONTROLS.md:425 ('Native OpenCE score display is pending its statistics integration'). GAME_GUIDE.md:461 (public list, join) and :463 ('cannot start a match') describe two eras of the same feature. The 'Multiplayer VMU leaderboard' block is pasted into both GAME_GUIDE.md:540 and CONTROLS.md:418.
- **Reproduce:** grep -n 'yet\.\|pending\|MP_OPENCE=1' src/menu_draw.c docs/GAME_GUIDE.md docs/CONTROLS.md
- **Fix:** menu_draw.c:1670-1671: "Dedicated servers cannot be joined.", "Mode not supported.", "Public games cannot be joined in this build." (or "Public games cannot be joined."). GAME_GUIDE.md:463 and CONTROLS.md:13-20: drop MP_OPENCE=1 test-image paragraph and "pending" lines from player docs, move to dev/build doc (e.g. docs MULTIPLAYER_BUILD.md). GAME_GUIDE.md:547 / CONTROLS.md:425: cut "Native OpenCE score display is pending its statistics integration." Keep one leaderboard block in GAME_GUIDE.md, cut duplicate from CONTROLS.md (or keep only controls line there). Coverage: read src/menu_draw.c 1655-1680 + grep whole file; mk/mp.mk 20-45 full; GAME_GUIDE.md 455-470, 535-550; CONTROLS.md 8-22, ...
- **Verifier evidence:** Finding real, all lines PR-added (shown as + in git diff origin/feature/multiplayer...HEAD). Rule text = user rule feedback_no_promises_in_text ("No coming, later, yet, soon, will ... state only what is in this build"). It not in AGENTS.md, but AGENTS.md menu-note rule ban engine name. menu_draw.c:1670 `"Dedicated servers cannot be joined yet.", ... "Mode not supported yet.",`. :1671 `"Joining public games is not ready yet."`. Both in reasons[] of public_browser_card (:1667), called :1733. Reachability caveat lower menu part: block sit inside `#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC` (:1664). mk/mp.mk:23 `MP_CHUPATHINGY ?= 0`, :36 add -DDCE_CHUPATHINGY_POC=1 ONLY when ...

### S3-5 `tests/test_opence_tick.py:42` Pinned-OpenCE tests ignore config.local and error, not skip, when 899219cc is missing

- **Area:** cost-rules / tests. **Check:** CONFIRMED.
- **What:** test_opence_tick.py:42-48, test_opence_prediction.py:42-47, test_opence_distributed.py:274-290 and test_opence_hit.py:21,87 read os.environ['OPENCE_SOURCE'] only. They skip tests/opence_path.py, which also reads config/config.local (the project's place for it). On the project machine these oracles skip silently. When the environment is set but the clone is at 8102e711 without the 899219cc object, `git show 899219cc:...` with check=True raises CalledProcessError, so the 10-shard suite ERRORs instead of skipping.
- **Reproduce:** OPENCE_SOURCE=<clone at 8102e711> python -m unittest tests.test_opence_tick -> CalledProcessError on 'git show 899219cc:source/game/game_time.c'
- **Fix:** Add a shared helper to tests/opence_path.py: `def pinned_opence_repo(rev): p = opence_source(); if p is None: return None; p = p.parent if p.name == 'source' else p; ok = subprocess.run(['git','-C',str(p),'cat-file','-e',rev+'^{commit}'],capture_output=True).returncode == 0; return p if ok else None`. In each oracle test (tick:34, prediction:42, distributed:274, hit:87, clock:133, content:156/206, control:37, lobby:101, reports:43), replace the os.environ read with `source = pinned_opence_repo(REVISION)` and `if source is None: self.skipTest('pinned OpenCE ' + REVISION[:8] + ' unavailable (OPENCE_SOURCE env or config/config.local)')`.
- **Verifier evidence:** Real defect. Line wrong: tick check is at test_opence_tick.py:34-39, not 42. Code read at PR head <PR tree>: - tests/test_opence_tick.py:34 `if not CC or not os.environ.get("OPENCE_SOURCE"): self.skipTest(...)`, :36 `source = Path(os.environ["OPENCE_SOURCE"])`, :39 `subprocess.run(["git","-C",str(source),"show",REVISION+":source/game/game_time.c"], capture_output=True, check=True, timeout=30)`. - tests/test_opence_prediction.py:42-47: same env-only gate, git show with check=True. - tests/test_opence_distributed.py:274-276 `source = os.environ.get("OPENCE_SOURCE")` then skip; loop at ~:288 git show with `check=True`. - tests/test_opence_hit.py:87-88 env-only gate; :21 ...

### S3-6 `tests/test_mp_offset.py:64` Offset guard test passes while a devices_clear_area call stays unguarded

- **Area:** critic / test-coverage. **Check:** CONFIRMED (re-checked by hand).
- **What:** LevelGuards.test_writes_of_the_table_are_guarded uses assertRegex(LEVEL, GUARD + re.escape("devices_clear_area(&devices);")). That succeeds when ANY ONE call site is guarded (level.c:9848-9850), so the unguarded call at level.c:35693 still passes. tests/mp_offset_test.c (lines 21-31) checks devices_trace*, devices_box_open_passable and devices_pop_sound on the 16 B head. It never calls devices_clear_area, so the out-of-bounds write is not caught on the host either.
- **Reproduce:** `grep -n "devices_clear_area(&devices);" src/level.c` gives 2 hits (9850 guarded, 35693 not). The regex in test_mp_offset.py:57/64 matches the first, and the test passes.
- **Fix:** Count the occurrences instead: assert `len(re.findall(re.escape(call), LEVEL)) == len(re.findall(GUARD + re.escape(call), LEVEL))` for each call. In mp_offset_test.c, call devices_clear_area(d) on the head inside a guard-page or canary buffer and assert the canary is unchanged.

### S3-7 `src/level.c:2328` cc_copy_texture reads fail_free as VRAM bytes while it holds ms timestamp

- **Area:** engine-level / correctness. **Check:** CONFIRMED.
- **What:** F-MP-TEX-READ reuse fail_free: line 2280 store timer_ms_gettime64()+TEX_READ_RETRY_MS when read_fails set. texture_for_scope (2211-2213) branch on read_fails, ok. cc_copy_texture line 2328 not branch: compare vram_free_now() <= fail_free. After uptime ms > free VRAM bytes (about 1-2 MB free = 17-35 min uptime, earlier when VRAM tight) tinted copy return NULL forever for that entry, never retried, base map shown. Line 2293 log print fail_free/1024 as 'KB VRAM free' after 2280 overwrite, so row show ms/1024, wrong number. MP ELF only (read_fails path under DCE_MULTIPLAYER), campaign untouched.
- **Reproduce:** MP online match, long uptime (>~30 min), colour-copy texture read fail once (disc read error, read_fails=1). cc_copy_texture for that entry: vram_free_now() (e.g. 1,200,000) <= fail_free (e.g. 1,800,500 ms) -> NULL for whole map; serial TEX row show 'KB VRAM free' about 1758 instead of real free.
- **Fix:** Line 2328 wrap MP guard (field MP-only): `if (textures[e].tried && !textures[e].mem` + `#if DCE_MULTIPLAYER` `&& !textures[e].read_fails` `#endif` + `&& vram_free_now() <= textures[e].fail_free) return NULL;` - read-fail entry fall through to texture_for_scope, its 2211-2213 timer retry decide. (Alt: drop 2328 check, 2215 already do same VRAM gate.) Line 2293: capture `size_t free_now = vram_free_now();` before 2278 overwrite and print free_now/1024, or print "retry at %lu ms" when read_fails set.
- **Verifier evidence:** Read src/level.c 660-672, 1878-1884, 2180-2332, 2383-2392, 6385-6393, 13590-13608 at PR head. Struct 667: `uint8_t read_fails; /* ... while set fail_free is the ms of the next try */` under #if DCE_MULTIPLAYER. 2269 `t->fail_free = (uint32_t)vram_free_now();` then 2278-2280 on UPLOAD_NO_READ: `t->fail_free = (uint32_t)timer_ms_gettime64() + TEX_READ_RETRY_MS;`. texture_for_scope 2211-2213 branch on read_fails, ok. cc_copy_texture 2327-2328: `if (!textures[e].mem) { if (textures[e].tried && !textures[e].mem && vram_free_now() <= textures[e].fail_free) return NULL;` - no read_fails branch, compare bytes vs ms. Reach: CHANGE_COLOUR_MAPS 1 (1962), called from model draw 13602 for every ...

### S3-8 `src/discio.c:90` MP tail guard sends the whole read, not just the tail, through KOS's per-sector cache

- **Area:** engine-rest / perf. **Check:** CONFIRMED.
- **What:** When a read's end (or the file end) falls in the last 31 B of a sector, F-MP-DISC-TAIL moves the entire remaining read, in 16 KiB pieces, to the misaligned bounce+1 buffer. That goes sector by sector through the iso9660 cache with no DMA stream. Only the final partial sector needs to avoid the stream. A large single read (a whole pak or blob) that ends in the last 31 B of a sector loses streaming for all of its megabytes, which slows the load. About 1.5 % of read ends fall in that window. MP ELF only.
- **Reproduce:** In the MP ELF, disc_fread a 2 MB blob from a file whose size % 2048 is in 2017..2047: every 16383 B piece goes through bounce+1 (disc_stats.bounced rises by about 128) instead of one aligned stream read.
- **Fix:** Inside the line-90 branch, before the bounce+1 loop: `size_t cur = (size_t)pos + done, cut = end - end % DISC_SECTOR; size_t bulk = cut > cur ? cut - cur : 0; if (bulk > n - done) bulk = n - done;`. Run the existing aligned/bounce loop (lines 103-117 logic) on only `bulk` bytes. The loop needs a limit of done < done0 + bulk. Then run the bounce+1 loop for the remaining n - done bytes, which is at most one sector plus any bytes past EOF. The stream request then always ends on a sector boundary, and only the final partial sector goes through the cache. Simplest form: factor lines 103-117 into a helper that takes a byte limit, call it for bulk, then run the bounce+1 loop.
- **Verifier evidence:** Code at PR head confirms the claim. DISC_UNBUFFERED defaults to 1 (src/discio.h:14-15), and the guard is compiled only under DCE_MULTIPLAYER && _arch_dreamcast (discio.c:84). The guard therefore exists only in the MP ELF. The campaign ELF is not affected. Path: reads of n >= 2048 skip the small-read branch (discio.c:71). The head is read up to the sector boundary (82). Then `end` = pos+n, clamped to st_size (88-89). Then `if (pos >= 0 && end % DISC_SECTOR > DISC_SECTOR - 32u)` (90) loops `while (done < n)` over ALL remaining bytes. Each piece is `want = DISC_BOUNCE - 1u` (16383 B, line 93), read through `fread(bounce + 1, 1, want, f)` (94), and the loop then does `goto out` (100). The ...

### S3-9 `src/gameplay.c:3898` POC build: projectile with damage_scale 0 now gets full stun

- **Area:** engine-rest / correctness. **Check:** CONFIRMED.
- **What:** In the DCE_CHUPATHINGY_POC branch, collide() passes `.scale = damage_scale` raw at both sites (3898, 3916). The baseline uses `damage_scale > 0 ? damage_scale : 1e-6f`, because the stun block reads scale 0 as 1 (`d->scale > 0 ? d->scale : 1`, gameplay.c:1173). In a POC image (MP_CHUPATHINGY=1), a projectile impact at zero damage scale applies full stun and maximum stun instead of almost none. The default MP and campaign ELFs are not affected.
- **Reproduce:** Build with MP_CHUPATHINGY=1. A projectile hit where damage_scale evaluates to 0.0 (outside its damage range) on the player: body_stun rises by def->stun x 1 instead of x 1e-6.
- **Fix:** In POC branch at src/gameplay.c:3898 and :3916, use same guard as baseline: `.scale = damage_scale > 0.0f ? damage_scale : 1.0e-6f };`. Simplest: drop POC/BASELINE split for these two lines (both arms then same). Optional extra guard: at host report rebuild (src/gameplay.c:4677) map `r->scale <= 0` to 1.0e-6f, so peer report with scale 0 also no full stun.
- **Verifier evidence:** Bug real. Try refute, fail. Code check (PR head <PR tree>): - src/gameplay.c:3887 `if (d->vf != d->v0) damage_scale = fminf(fmaxf((speed - d->vf) / (d->v0 - d->vf), 0.0f), 1.0f);`, so damage_scale = 0 when speed <= final velocity. Normal for slowing projectile at end of range. - POC branch, src/gameplay.c:3897-3898 `#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC` -> `.scale = damage_scale };`. Same at 3915-3916 (body hit). BASELINE 3900/3918 keep `damage_scale > 0.0f ? damage_scale : 1.0e-6f`. Base origin/feature/multiplayer has guard at 3604/3618, so POC branch drop it. - Stun block src/gameplay.c:1173 `const float scale = d->scale > 0.0f ? d->scale : 1.0f;` ...

### S3-10 `src/menu.c:614` Campaign ELF sanitize overwrites a saved LEADERBOARD VMU choice

- **Area:** engine-rest / correctness. **Check:** CONFIRMED.
- **What:** VMU_SCREEN_LEADERBOARD (7) exists only in the MP ELF enum (menu.h:197). The campaign ELF's VMU_SCREEN_COUNT is 7, so menu_sanitize turns a saved 7 into vmu_defaults[i] (LOADOUT). That breaks the menu.h promise 'A saved screen that is not offered stays in the save'. After an F15.exec hop to the campaign ELF, the next settings save writes LOADOUT. Back in the MP ELF, vmu_screens_migrate does not restore it, because spare is already VMU_SPARE_CHOSEN. The player's LEADERBOARD choice is lost for good.
- **Reproduce:** MP ELF: SETTINGS > VMU SCREENS > VMU 1 = LEADERBOARD, saved. Hop to the campaign ELF and change any setting (save). Hop back to MP: VMU 1 shows LOADOUT in a match.
- **Fix:** menu.c:614: bound by the save nibble, not this ELF's enum: `if (m->vmu_screen[i] < 0 || m->vmu_screen[i] > 15) m->vmu_screen[i] = vmu_defaults[i];`. The load already masks with `& 15`, so this line becomes a guard for in-memory damage. Update the comment at menu.c:613 too: a newer build's id stays in the save, and vmu_screen_effective shows the default.
- **Verifier evidence:** Checked every link in the chain. (1) Campaign SH-4 ELF (__sh__ defined, no DCE_MULTIPLAYER) takes the else branch at menu.h:199, so VMU_SCREEN_COUNT = 7 and there is no LEADERBOARD. MP ELF (mk/mp.mk:21 MP_FLAGS = -DDCE_MULTIPLAYER=1) takes menu.h:197: LEADERBOARD = 7, COUNT = 8. Campaign vmu_defaults (menu.c:78) = { LOADOUT, CORTANA }. (2) Both ELFs use one save: settings.c:687 `#define FILE_NAME "HALOCFG"`, no #ifdef. The hop is real: exec_hop.c:65 `arch_exec(buf, (uint32_t)size)`, main.c:755 action 19, menu.c:1986. (3) Load: settings.c:432 `m->vmu_screen[i] = (data[VIDEO_MORE_AT + 9] >> (4 * i)) & 15;`, then migrate (settings.c:434), then menu_sanitize (settings.c:583). Sanitize at ...

### S3-11 `src/menu.c:1326` B in CHANGE GAME does not undo the VEHICLES flip or the GAME OPTIONS reset

- **Area:** engine-rest / correctness. **Check:** CONFIRMED.
- **What:** The round-edit BACK path puts back type, map, bots, score and late from mp_round_keep and says 'nothing changed'. But MP_ROW_VEHICLES (menu.c:1861) writes the global menu_mp_opt_store through mpo_vehicles_flip, and a GAME TYPE step (menu.c:1853) calls mpo_restore_all(), which wipes custom GAME OPTIONS. Neither is saved or put back. After B the room keeps its old rules, but the local option store has changed. The next DONE (menu_net_round_rules -> menu_net_match_vehicles) or the next offline match uses the changed vehicle set or the lost options.
- **Reproduce:** Room back from a match: CHANGE GAME > VEHICLES ON->OFF > B. Then CHANGE GAME > DONE without touching VEHICLES: the next round runs with vehicles OFF. Or set a custom GAME OPTION, CHANGE GAME, step GAME TYPE, B: the custom options are gone.
- **Fix:** Add `uint8_t mp_round_opt_keep[MP_SET_COUNT];` to menu_t (menu.h). Cost: 36 B more RAM, MP build only. At menu.c:1905 (CHANGE GAME), add `memcpy(m->mp_round_opt_keep, menu_mp_opt_store, MP_SET_COUNT);`. At menu.c:1327 (B with mp_round_edit set), add `memcpy(menu_mp_opt_store, m->mp_round_opt_keep, MP_SET_COUNT);`. Smaller version: keep only one byte, menu_mp_opt_store[MP_SET_VEHICLE_SET], in mp_round_keep[5]. That covers the online desync but not the offline GAME OPTIONS loss. Full memcpy is better. Coverage: read src/menu.c 1310-1339 and 1840-1919, src/menu_mp_opt.h 100-164, src/net/menu_net.c 365-384 and 580-606, and the menu_mp_opt_apply call sites in src/level.c (39842, 43409). Skipped ...
- **Verifier evidence:** Real bug, found in code. Code is MP only (DCE_MULTIPLAYER), so campaign build not hit. S3 is right severity. Snapshot. CHANGE GAME at menu.c:1905 saves only 5 fields: `m->mp_round_keep[0] = m->mp_type; ...[1] = m->mp_map; ...[2] = m->mp_bots; ...[3] = m->mp_score; ...[4] = m->mp_late;`. Nothing from menu_mp_opt_store is saved. B path. menu.c:1326-1329 puts back only those same 5 fields, then goes to PAGE_MP_HOST. Comment says "nothing changed". Writes B does not undo, all on the same PAGE_MP while mp_round_edit is set: - menu.c:1861 `case MP_ROW_VEHICLES: mpo_vehicles_flip(m->mp_type);`. This writes global `menu_mp_opt_store[MP_SET_VEHICLE_SET]` (menu_mp_opt.h:139). The row shows on any map ...

### S3-12 `src/menu.h:773` Old FIND MATCH PC CROSSPLAY save bit locks bots and Halo 2 maps; no row left to clear it

- **Area:** engine-rest / correctness. **Check:** CONFIRMED/CONFIRMED.
- **What:** The baseline (non-POC) menu_mp_crossplay still reads saved bit MENU_XPLAY_FIND (0x10, HALOCFG byte 327, kept by settings.c:350 and written back by settings.c:273) for MP_KIND_FIND. This PR removed the FIND toggle (menu.c no longer runs `mp_crossplay ^= MENU_XPLAY_FIND`), and menu_mp_kind_first hides the FIND CROSSPLAY row outside an MP_OPENCE image. A save where the base build turned FIND PC CROSSPLAY ON therefore keeps menu_mp_bots_locked (menu.h:782) true for good on FIND MATCH: BOTS and BOT SKILL go faint ('No bots during crossplay.'), Midship, Lockout and Cyclotron get map_off and START does nothing, and menu_net.c host_open sends bots_wanted = 0. The player has no way to turn it off.
- **Reproduce:** With a feature/multiplayer (base) build: MULTIPLAYER > FIND MATCH > PC CROSSPLAY ON, then save (byte 327 bit 4 set). Boot the PR MP ELF without MP_OPENCE: FIND MATCH shows no CROSSPLAY row. HOST > SET UP MATCH: BOTS faint with 'No bots during crossplay.', and START on MIDSHIP is silent. grep -n 'MENU_XPLAY_FIND' src/menu.h src/settings.c
- **Fix:** menu.h:773 (baseline branch) ignore the FIND bit, since FIND CROSSPLAY is now session-only (mp_native): `static inline int menu_mp_crossplay(const menu_t *m) { return m->mp_kind == MP_KIND_LAN ? (m->mp_crossplay & MENU_XPLAY_LAN) : 0; }`. Keep the bit in the save so the save layout stays the same. Another option is to mask it at load: settings.c:350 `... data[327] & (MENU_XPLAY_SAVED & ~MENU_XPLAY_FIND)`. That way the next save also clears byte 327 bit 4. RAM/VRAM/AICA cost: 0.
- **Verifier evidence:** Bug real. Code path is compiled in the default MP build. Severity drop to S3: only hits players with a save where a feature/multiplayer build turned FIND PC CROSSPLAY ON. Base FIND had bots locked always anyway (base menu.h: `bots_locked = m->mp_kind == MP_KIND_FIND || ...`), so the visible regression is a lock that sticks with no way off, not a new crash or desync. Reachability chain: - mk/mp.mk:23 `MP_CHUPATHINGY ?= 0`, and `-DDCE_CHUPATHINGY_POC=1` only goes in under `ifeq ($(MP_CHUPATHINGY),1)` (mk/mp.mk:36). Same for `MP_OPENCE ?= 0` (mk/mp.mk:38,49). So a default MP ELF compiles the BASELINE branch at menu.h:773: `return m->mp_crossplay & (m->mp_kind == MP_KIND_FIND ? MENU_XPLAY_FIND ...

### S3-13 `src/menu_draw.c:1670` Player text uses 'yet' (promise wording) in the public-list reasons

- **Area:** engine-rest / menu-text. **Check:** CONFIRMED.
- **What:** Reason strings 'Dedicated servers cannot be joined yet.', 'Mode not supported yet.' (1670) and 'Joining public games is not ready yet.' (1671) promise later work, which the no-promise player-text rule forbids (no coming/later/yet/soon). They are POC-only (DCE_CHUPATHINGY_POC), but they ship in any POC image. Nearby, menu_draw.c:995 (the MULTIPLAYER main-row note) is 75 characters, over the ~60 target.
- **Reproduce:** grep -n 'yet\.' src/menu_draw.c
- **Fix:** src/menu_draw.c:1670-1671: "Dedicated servers cannot be joined yet." -> "Dedicated servers cannot be joined."; "Mode not supported yet." -> "Mode not supported."; "Joining public games is not ready yet." -> "Public games cannot be joined." (Designer + Scholar own final words). Optional nit, 995: cut 74-char note toward ~60, e.g. "Seven game types, up to 7 bots."
- **Verifier evidence:** CONFIRMED. Strings real, reachable, rule real. - src/menu_draw.c:1670 `"Dedicated servers cannot be joined yet.", ..., "Mode not supported yet.",` and :1671 `"Joining public games is not ready yet."` sit in reasons[] of public_browser_card(). Array is indexed by enum crossplay_reason (src/net/crossplay_catalog.h:19-32): index 3 = CP_REASON_DEDICATED, 5 = CP_REASON_MODE, 12 = CP_REASON_ROUTE. - Code that sets them: src/net/crossplay_catalog.c:38 `if (c->dedicated && !l->allow_dedicated) return CP_REASON_DEDICATED;`, :40 `return CP_REASON_MODE;`, :45 `return c->route_available ? CP_REASON_CANDIDATE : CP_REASON_ROUTE;`, src/net/crossplay_provider.c:116 sets ROUTE too. The note shows through ...

### S3-14 `src/net/net_kos.c:32` Link heap/text growth is resident during net matches; the file itself says no offset and no live 2 MB fit

- **Area:** net-core / budget. **Check:** SPLIT: one verifier refuted (MP_MEMORY.md logs a 16-map fit with the BBA link up), one confirmed; kept as a doc/comment contradiction.
- **What:** The header says the BBA bring-up holds 167,040 B of known buffers and stacks, plus allocator/socket/DHCP metadata. The open preflight is NET_OPEN_MIN_FREE 192 KiB (line 80). The ELF grows by 9,324 B. Its own words at lines 34-35: 'No offset or live fit established ... Prove end-load >=2 MB free without reducing gameplay reserves.' The link stays open across net matches (lines 22-26), so this memory is held during gameplay map load. The review gate says: resident growth with no offset, or no proven end-of-load >= 2 MB free, means not PASS. No LOADRAM / HEAP-after-load evidence for a BBA or modem network match is cited in this lane.
- **Reproduce:** `sed -n 28,35p src/net/net_kos.c` and `grep -n NET_OPEN_MIN_FREE src/net/net_kos.c`. Both state that the live fit is unproven.
- **Fix:** No code change force. Before PASS: Lead build PARITYTEST image, run BBA net match (and modem if possible) on heaviest MP map, attach serial with "NET link: up ... heap KB used" row + LOADRAM + HEAP after load >= 2048 KB free with link up, UPFAIL 0. If below 2 MB: name offset (e.g. shrink BBA RX ring / work-queue stack only when mp_mode==2, or drop RX worker stack to 16 KB via thd attr) and log offset in FEATURE_GAPS F-NET-TRANSPORT row. Optional hardening: after MP map load, if link up and net_free_ram() < 2 MB, print one once-guarded warn row so test images catch it.
- **Verifier evidence:** Tried refute, fail. Code + tracker both admit gate not met. - src/net/net_kos.c:32-35: "BBA registration audit 2026-11-04: old heap estimate above omitted the BBA RX worker's default 32 KB stack. Known bring-up buffers/stacks total 167,040 B before allocator/thread/socket/DHCP metadata ... actual end-of-image growth 9,324 B including alignment. No offset or live fit established. User authorized implementation with budget risk raised in final PR. Prove end-load >=2 MB free without reducing gameplay reserves." - src/net/net_kos.c:22: "opened at HOST / JOIN, kept across net matches". So heap held while gameplay map load. Map load come AFTER open, no later recheck. - src/net/net_kos.c:80 ...

### S3-15 `src/net_play.h:158` Held-slot claim by name and colour lets a different console take a dropped player's seat, even with late join off

- **Area:** net-core / logic. **Check:** CONFIRMED.
- **What:** net_play_hold_claim falls back to matching a HELD slot by callsign plus colour byte when the HELLO's last nonce does not match. In net_play_admit (line 401), `may = running && (claim >= 0 || p->late)`. So a console that only copies a dropped player's name and colour gets into a running match when JOIN IN PROGRESS is OFF. It also takes over that player's numbers, because the slot is not 'fresh'. menu_net.c:134 says 'a stranger who tries it is refused FULL by the host', which is not true for this path.
- **Reproduce:** 4-console match with late join off. Guest B (name 'ACE', colour 0x05) pulls its cable, so its slot is HELD. Console X, never in the match, sends a HELLO with name 'ACE', colour 0x05, last_nonce 0. Result: claim >= 0, may = 1, X is admitted, the slot goes BACK, and after LOADED X sits with B's score.
- **Fix:** Reviewer fix `if (!last) return -1;` is wrong: it breaks the documented reclaim by a reset console (net_play.h:150). Smallest correct change: keep the fallback, but only after the slot's hold window, or mark the claim weak (return a flag) and let a later HELLO with a matching nonce (slot[k].nonce == last) take back a slot in NET_SLOT_BACK from a weak claimer: close that peer, re-point the slot. Also fix the src/net/menu_net.c:134 comment: say that a console with the same name and colour can take a held seat. Or, if the policy should be stricter, apply the name/colour fallback only when p->late is set.
- **Verifier evidence:** Path checked at PR head, reachable in every MP build. src/net_play.h:430-435: once the match is locked, a HELLO from an unknown ip/port goes to net_play_admit. :398 `claim = p->running ? net_play_hold_claim(...) : -1`. In net_play_hold_claim: :156 tries the nonce match only `last && ...`, so last_nonce 0 skips it. :157 refuses only an empty name or "SPARTAN". :158 `if (p->slot[k].state == NET_SLOT_HELD && p->slot[k].colour == b[6] && !strcmp(p->slot[k].name, name)) return (int)k;`, so a name plus colour byte copied from the HELLO is enough. :401 `may = !p->locked || (p->running && (claim >= 0 || p->late))`, so claim>=0 lets the console in with late join off. :403 uses total_now for a claim, ...

### S3-16 `src/net_play.h:173` Join and leave serial rows are not rate-capped and a stranger can trigger them

- **Area:** net-core / serial-budget. **Check:** CONFIRMED.
- **What:** net_play_session_row prints 'NET A join: in session ...' (about 95 B) and 'NET A ended ...' (about 40 B) on every state change of every host peer. The per-peer loop at line 489 calls it every frame, and nothing gates it on verbose. A HELLO from anyone with the right build value (the same for every copy of the image, and published in the listing) gets a free peer in net_play_admit (line 393). A BYE frees the peer again on the next frame. So an outside sender can cycle the 3 guest slots and force up to about 3 rows per frame, about 285 B, which at 115200 baud is roughly 27 ms of blocking serial output per frame. This also happens in a running match while JOIN IN PROGRESS is on (the default). It breaks the rule 'no per-frame printf without once-guard or cap'.
- **Reproduce:** Script: from N source ports, send HELLO (proto 7, link 1, the image's build u32, colour, name, nonce) to host:5150. When the WELCOME comes back, send BYE (kind 6) with seq+1. Repeat. Watch the host serial: one join/ended row per admitted peer per cycle, at the attacker's rate (capped only by 3 slots per frame).
- **Fix:** In net_play_session_row (src/net_play.h:167), add a rate cap. Add `uint8_t ev_rows; uint16_t ev_drop;` to net_play_t. Before the printf switch: `if (p->ev_rows >= 4u) { p->ev_drop++; return; } p->ev_rows++;`. Keep the `*last = s->state` update ahead of the cap, so state tracking stays right. The function needs a non-const p for this. In net_play_window, after the 1 Hz gate, add `if (p->ev_drop) printf("NET %c %u session rows suppressed\n", p->tag, (unsigned)p->ev_drop); p->ev_rows = 0; p->ev_drop = 0;`. Cost: 3 B RAM, no VRAM, no AICA. Worst case: 4 rows plus 1 summary per second, under about 500 B/s.
- **Verifier evidence:** Bug real. Path checked, all links hold in PR head (<PR tree>). 1) Row once-guard is per state change only, not per time. net_play.h:167-169 `if (s->state == *last) return; *last = s->state;`. Then 173 prints JOINED row (~90 B), 180 prints CLOSED 'ended' row (~45 B). No verbose gate. Verbose gates only the 1 Hz traffic row (229). 2) Stranger gets a slot. net_play_host_rx:428-436: unknown sender + HELLO goes to net_play_admit. admit:393-421 needs a free IDLE peer plus room (net_limit_admit, lobby not locked, or running + p->late). Then net_host_join_request (net_proto.h:240-269) checks only proto (246-247), build u32 (248), length (249), open (250). No password, no token. ...

### S3-17 `src/net/opence_distributed.c:159` Unknown/unsupported host distributed kind tears down whole match

- **Area:** opence-xplay / crossplay-robustness. **Check:** PLAUSIBLE/PLAUSIBLE.
- **What:** shape() returns OPENCE_DIST_UNSUPPORTED for any kind outside route list and presentation whitelist (157-159), and RULES only at size 1412 (191). opence_world.c:247-248 turns opence_dist_init failure into OPENCE_WORLD_INVALID; opence_lobby.c:170-173 sets OPENCE_LOBBY_DATA -> match ends. One bad sub-entry inside UDP batch (kind 16) kills whole datagram incl. unit states. OpenCE drops unknown/short kinds and continues (OPENCE_SOURCE/port/linux/game/network_distributed.c:4790-4830 size drop, dispatch 4860-5110; port/linux/game/network_map_vote.c:1-21 'A build without them drops them as kinds it does not know').
- **Reproduce:** PC host (newer OpenCE or with map vote 94/95, AI kinds 64/73, or rules record not 1412 B) sends that kind to DC client -> DC world INVALID -> disconnect mid-match.
- **Fix:** Follow OpenCE's drop-unknown contract for host-to-client traffic only. Keep fail-closed for framing errors and for RULES, because a non-Slayer state cannot be played 1:1. (1) opence_distributed.c:159: change to `default: return direction == OPENCE_DIST_FROM_HOST && kind != 0 ? OPENCE_DIST_OK : OPENCE_DIST_UNSUPPORTED;`. Framing is already bounded at opence_dist_next:220-221. (2) opence_world.c, in take_view just before `if (w->ops.record)` (about line 149): skip kinds the codec does not know, so they never reach opence_authority_take. Add something like `if (!opence_dist_known(v->kind)) return 0;`, with a small exported opence_dist_known() that mirrors the shape() case list, or extend the ...
- **Verifier evidence:** The code path is real. The trigger is not proven against the pinned host in the Slayer PvP mode DC supports. Confirmed chain, all compiled in the MP build: mk/mp.mk:57 builds opence_world.o and opence_distributed.o, mk/mp.mk:44 sets -DDCE_OPENCE_WORLD_PROBE=1, mk/mp.mk:36 sets DCE_CHUPATHINGY_POC=1, so the first lobby branch is live. - opence_distributed.c:159 `default: return OPENCE_DIST_UNSUPPORTED;` - opence_distributed.c:226-227: shape() is called for each batch sub-entry, and any result other than OK sets `it->failed = 1`. - opence_distributed.c:265-266: opence_dist_init pre-scans the whole frame and returns the first failure, so one bad entry rejects the whole datagram, unit states ...

### S3-18 `src/net/opence_distributed.h:31` OPENCE_DIST_FIRE_ORIGINS = 12 but OpenCE fire_origins = 93 (12 = vehicle_prediction)

- **Area:** opence-xplay / wire-mismatch. **Check:** CONFIRMED.
- **What:** OpenCE enum: 12 = _distributed_message_vehicle_prediction, fire_origins = 93 (OPENCE_SOURCE/port/linux/game/network_distributed.h ~151). DC sends 16 B datagram kind 12 every 8 ticks (opence_level_reports.inc:120-126). Host vehicle_prediction entry 44 B (OPENCE_SOURCE/port/linux/game/network_objects.c:668-677), so 8 B payload < entry size -> host drops (network_distributed.c ~4826). Fire origin never reaches host handle_fire_origins (OPENCE_SOURCE/port/linux/game/network_damage.c:2795). Dead feature; ~60 B/s wasted uplink (matters on modem). If a future build had 8 B vehicle entry it would be misparsed.
- **Reproduce:** Join PC host, fire any weapon; host log shows no fire origin for DC player; packet capture shows distributed kind 12 count 1 size 16 from DC.
- **Fix:** src/net/opence_distributed.h:31 set `OPENCE_DIST_FIRE_ORIGINS = 93` (move it next to CLIENT_BUILD = 92). Keep the route at opence_distributed.c:145 as it is (UDP, from client, stride 8 match OpenCE). Change the test pin tests/opence_distributed_test.c:635 `view.kind==12` to `view.kind==93`. Optional, smaller uplink: since the offset is always zero (camera origin, the OpenCE default), drop the send at opence_level_reports.inc:120-127. That gives the same host result for 0 B/s, but it departs from the OpenCE send cadence, so it needs a tracker row.
- **Verifier evidence:** CONFIRMED in code. Defect real, reachable in MP build. 1. DC enum: src/net/opence_distributed.h:31 `OPENCE_DIST_FIRE_ORIGINS = 12`. Route in src/net/opence_distributed.c:145 `case OPENCE_DIST_FIRE_ORIGINS: from_client = 1; reliable = 0; stride = 8;`. Test pins wrong value: tests/opence_distributed_test.c:635 `view.kind==12`. 2. OpenCE pin 899219cc: OPENCE_SOURCE/port/linux/game/network_distributed.h:24-47 enum count up from `_distributed_message_player_prediction = 1`, no explicit value between, so 12 = `_distributed_message_vehicle_prediction` (h:47). `_distributed_message_fire_origins = 93` (h:151). OPENCE_SOURCE/port/linux/network_format.txt:82 `fire_origins 93`, :105 `vehicle_prediction ...

### S3-19 `src/net/opence_session.c:162` Rejection after accept (late refuse) hits STATE, reason lost

- **Area:** opence-xplay / crossplay-sequencing. **Check:** CONFIRMED.
- **What:** case 5 requires phase == OPENCE_JOINING. OpenCE can refuse an accepted late joiner (OPENCE_SOURCE/source/networking/network_server_manager.c ~5305-5315). DC in ADMITTED/LOBBY gets rejection -> fail STATE, not rejection code (game full/closed).
- **Reproduce:** Host starts game while DC still loading settings; host sends rejection -> DC shows state error not 'game started'.
- **Fix:** src/net/opence_session.c:163, match OpenCE's joining-or-pregame acceptance: `if ((s->phase != OPENCE_JOINING && s->phase != OPENCE_ADMITTED && s->phase != OPENCE_LOBBY) || n != 2) return fail(s, OPENCE_ERROR_STATE);` Keep lines 164-165 as they are, so rejection_reason is set, phase becomes REJECTED and the token is cleared. opence_lobby.c:176/327 then surfaces the reason as MENU_NATIVE_REJECTED. Optionally fix the stale header comment at opence_session.c:4-5, which says the file is not in mk/mp.mk.
- **Verifier evidence:** Bug real. Code is built: mk/mp.mk:55 has build/mp/opence_session.o in MP_ONLY_OBJS. The comment at opence_session.c:4-5 that says it is "not added to mk/mp.mk" is stale. DC side: - opence_session.c:162-163 has `case 5: if (s->phase != OPENCE_JOINING || n != 2) return fail(s, OPENCE_ERROR_STATE);`. Kind 5 = _message_server_machine_rejected (OPENCE_SOURCE/source/networking/network_messages.h:19-26, enum index 5). Payload is one word (reason), so n==2 is right. - After case 4 (line 160) phase = ADMITTED. After the settings commit (line 145) phase = LOBBY. So a rejection that comes after accept hits fail(STATE). rejection_reason is never set and OPENCE_EVENT_REJECTED never fires. - ...

### S3-20 `src/net/opence_session.c:172` Countdown (kind 7) while still ADMITTED/receiving settings kills session with STATE

- **Area:** opence-xplay / crossplay-sequencing. **Check:** CONFIRMED/CONFIRMED.
- **What:** process() case 7 fails the session unless phase == OPENCE_LOBBY. OpenCE host marks machine joined at accept (OPENCE_SOURCE/source/networking/network_server_manager.c:2244-2372) and sends countdown to every joined machine once per second (network_server_manager.c:5320-5390, send_to_all_machines network_server_message_handler.c:972-1010). DC still pulling ~14.4 KB settings (13136 B in 3584 B fragments) = several polls broadband, ~5 s modem. Native client ignores countdown outside pregame and returns TRUE (OPENCE_SOURCE/source/networking/network_client_message_handler.c:1051-1093).
- **Reproduce:** PC host lobby already counting down (or host starts countdown during DC settings transfer, esp. modem). Kind 7 frame arrives before last settings fragment -> fail(s, OPENCE_ERROR_STATE) -> DC drops join.
- **Fix:** opence_session.c:172-174: keep the size check, and ignore the countdown when the session is not in the lobby yet. This matches OPENCE_SOURCE/source/networking/network_client_message_handler.c:1063-1090. case 7: if (n != 2) return fail(s, OPENCE_ERROR_FRAME); if (s->phase != OPENCE_LOBBY) break; /* native client ignores outside pregame, returns TRUE */ s->countdown = (int16_t)be16(p); e->kind = OPENCE_EVENT_COUNTDOWN; break; When ignored, the event stays OPENCE_EVENT_PACKET with packet_kind 7, so callers see a plain packet and no countdown.
- **Verifier evidence:** Defect real. Mechanism in finding wrong, which is why severity drops. Code is reachable. mk/mp.mk:48-55 links build/mp/opence_session.o whenever MP_OPENCE=1 (explicit native-PC test image; CROSSPLAY runtime still starts OFF). Campaign and normal MP builds are not affected. opence_session.c:172-173 says `case 7: if (s->phase != OPENCE_LOBBY || n != 2) return fail(s, OPENCE_ERROR_STATE);`. Phase moves ADMITTED -> LOBBY only at :145, after the last settings fragment. A failure is fatal: opence_transport.c:198-199 `if (result < 0 ...) return failed(t, OPENCE_TRANSPORT_SESSION);`, so the DC drops the join. Host side (OPENCE_SOURCE, pin 899219cc): - The machine is marked joined at accept: ...

### S3-21 `src/net/opence_transport.c:81` Advert port must equal dialled port; NAT port-forward host refused

- **Area:** opence-xplay / crossplay-handshake. **Check:** CONFIRMED.
- **What:** OpenCE always advertises NETWORK_GAME_SERVER_PORT 5150/0x141E (OPENCE_SOURCE/source/networking/network_server_message_handler.c:1784), not external port. DC dialling host on forwarded port (e.g. 25150 -> 5150) gets le16(a+52) != server_port -> PROTOCOL.
- **Reproduce:** Host behind router forwards external 25150 to internal 5150; DC entry with port 25150 -> probe answer port 5150 -> rejected.
- **Fix:** Smallest change, opence_transport.c:81: replace `le16(a + 52) != t->server_port` with `le16(a + 52) != 0x141Eu` (OpenCE NETWORK_GAME_SERVER_PORT, network_game_protocol.h:15). The advert carries the host's internal port, and TCP at :151 keeps using the dialled t->server_port. Copy the same change into tools/net/opence_session.py:184 and tools/net/chupathingy_admission.py:72 so the mirrors match, and add one transport test: dial port 25150, advert says 5150, expect CONNECT, not PROTOCOL. Also fine: drop the port check altogether. Cost: 0 B RAM, 0 VRAM, 0 AICA.
- **Verifier evidence:** Defect real, code path live in MP build. Severity S3 right. Path: 1. User types port in JOIN field. src/menu.c:408 menu_mp_join_port takes any value 1..65535 (popup at src/menu.c:413 only refuses 0). 2. src/net/menu_net.c:616 `const uint16_t port = menu_mp_join_port(m);` then :628 `opence_lobby_begin(native, me.name, ip, port, generation)`. 3. src/net/opence_lobby.c:358 (and :20 in POC) `l->host_port = port;` then :315/:582 `opence_transport_start(&l->transport, l->host_ip, l->host_port, ...)`. 4. src/net/opence_transport.c:66 `t->server_port = port;`. :68 UDP opens to ip:port, :151 TCP opens to server_ip:server_port, so the dialled external port is used for the socket. 5. ...

### S3-22 `src/net/opence_transport.c:83` In-progress host flag 0x02 rejected as PROTOCOL; IN_GAME (-2) path unreachable

- **Area:** opence-xplay / crossplay-handshake. **Check:** CONFIRMED.
- **What:** advertisement() rejects any a[92] bit except 0x01|0x04, so IN_PROGRESS 0x02 (set OPENCE_SOURCE/source/networking/network_server_message_handler.c:1813-1816) gives -1 PROTOCOL. In-game test at line 88 reads le16(a+56) which is advertisement.platform, always 0 (network_server_message_handler.c:1786), so -2 never fires. Player sees generic protocol error, not 'game in progress'.
- **Reproduce:** PC host already in match answers probe with reserved[2]=0x03 -> DC reports PROTOCOL instead of IN_GAME.
- **Fix:** In advertisement(), after the n/header/nonce/port/version(54)/network-version(90)/(a[92]&1) checks and before the open-flag and roster checks, add `if (a[92] & 2u) return -2;`. Change line 83 mask to `(a[92] & ~7u)`. Move the platform test into the -1 group (`le16(a + 56) != 0 ||`) or drop it, and remove line 88's platform -> -2 mapping. Update tests/opence_transport_test.c:134 to set `f.advertisement[3 + 92] |= 2` (and clear open bit at 3+258 for a second case), expecting OPENCE_TRANSPORT_IN_GAME.
- **Verifier evidence:** Code path reachable. Every SEARCH datagram goes through advertisement() (opence_transport.c:147). -1 maps to failed(PROTOCOL) at :149, -2 maps to IN_GAME at :148. menu_net.c:457 shows GAME_RUNNING only when transport_error == OPENCE_TRANSPORT_IN_GAME, else MENU_NATIVE_CONNECTION. Layout check (OPENCE_SOURCE/source/networking/network_server_message_handler.c:418-436, XNKID 8 / XNKEY 16 / XNADDR 12 in port/include/xdk/xdk_pdb.h:794-807, -fshort-wchar, name length 16). Offsets: a+52 port, a+54 version, a+56 platform, a+58 game_name (32 B), a+90 reserved[0..1] (version 41), a+92 reserved[2] (flags). PR offsets match. OPENCE_SOURCE/port/linux/include/halo_port_limits.h:78-84 has DISTRIBUTED ...

### S3-23 `tools/browser-test/gateway/server.py:498` Per-byte Python WebSocket unmask lets one client stall the shared event loop

- **Area:** server / dos. **Check:** PLAUSIBLE.
- **What:** payload=bytes(v^mask[i%4] for i,v in enumerate(raw)) runs a Python generator over every byte. The cap is 1000 frames/s per lease at up to 1514 B, so ~1.5M iterations/s per lease, very roughly 0.15-0.3 s of CPU per second. Each client may hold 2 leases (LEASES_PER_CLIENT). A few clients (IPv4s or IPv6 /64s; open sessions under PUBLIC_ACCESS) can saturate the single asyncio loop. Then every lease's 1 s drain/readexactly timeouts fire, giving send_timeout/protocol_error closes for all players.
- **Reproduce:** With a valid lease, send masked binary WS frames of 1514 B (valid Ethernet type 0x0800) at 1000/s on 2 leases from each of 3 addresses. Watch other leases close with send_timeout.
- **Fix:** Line 498, unmask in C speed, one step: `k=(mask*(n//4+1))[:n]; payload=(int.from_bytes(raw,'big')^int.from_bytes(k,'big')).to_bytes(n,'big')` (n>=0; for n==0, payload=b''). Cost drops from O(n) Python ops to a few big-int ops (a few us per frame). Optional: add a per-WS byte budget next to the 1000 frames/s count (e.g. raise rate_limit when bytes in 1 s window > 256 KB), and fix the repro to say MAX_LEASES=16 (halo-gateway.service:12), not the default 4.
- **Verifier evidence:** Code real, line right. server.py:498 `payload=bytes(v^mask[i%4] for i,v in enumerate(raw))` inside from_browser() (483-525). Runs on EVERY client frame, any opcode, before rate check. Guards before it: 490 `n>MAX_FRAME` (1514) and `opcode==2 and n<14`, so 1514 B binary frame allowed. Rate cap at 500-504 is `count>1000` per 1 s window, per WS. Ethertype check (516-517) comes AFTER unmask, so even bad frames cost full unmask until first bad one closes. Reachable: handle() (558+) needs bridge key + session from upstream Worker; README.md:15 says PUBLIC_ACCESS=1 hands every browser a session, 20 sessions/min per IPv4 or IPv6 /64; client_allowed() (298-314) caps 2 leases per client ...

### S3-24 `tools/browser-test/worker.mjs:120` No rate limit on POST /signin or Basic auth password guesses

- **Area:** server / auth. **Check:** CONFIRMED.
- **What:** The SESSION_LIMIT limiter only guards issuing new sessions in open mode (line 196). POST /signin (line 120) and the Basic Authorization check (line 141) accept unlimited guesses. The only defence is the password being at least 16 characters.
- **Reproduce:** Loop POST /signin {username,password} with Origin set to the page origin. Every attempt is checked and answered 401, with no 429 ever.
- **Fix:** 1. Add a separate binding to wrangler.jsonc ratelimits, e.g. `{ "name": "SIGNIN_LIMIT", "namespace_id": "1002", "simple": { "limit": 10, "period": 60 } }`. Generalise sessionAllowed to take the binding: `limited(request, binding)` with its own fallback Map. 2. In /signin, after the body check at line 124 and before line 125: `if (!await limited(request, env.SIGNIN_LIMIT)) return reply("Too many sign-in attempts", 429, { "Retry-After": "60" });` 3. At line 141, count only real Basic guesses (supplied !== ""), so normal unauthenticated page loads that redirect to /signin are not throttled. Run the same limiter before credentialMatches when supplied is non-empty, and return 429 when it trips. ...
- **Verifier evidence:** Finding real. Nothing refutes it. 1. POST /signin, worker.mjs:120-127, has no limiter. The guards are only: Origin === url.origin (121, attacker sets this header from a script with no trouble), a body under 1 KB, username <= 64 and password <= 256 (123-124). Then line 125 calls `credentialMatches(...)` and line 126 returns `reply("Sign-in failed", 401)`. No call to sessionAllowed and no 429 anywhere on this path. The path runs in both modes, PUBLIC_ACCESS 0 and 1; line 118 redirects only GET/HEAD. 2. Basic auth, worker.mjs:136-144. Line 141 `if (!open && !await credentialMatches(supplied, ...) && !await sessionValid(...))` returns 401 with WWW-Authenticate (144). No limiter here either. 3. ...

### S3-25 `tools/net-relay/kit/halo-gateway.service:6` Internet-facing gateway/libslirp and relay run as same user that owns the directory master signing key

- **Area:** server / secrets-hardening. **Check:** CONFIRMED/CONFIRMED.
- **What:** halo-gateway, halo-relay, halo-enroll, halo-ingress and halo-directory all run User=halo. Gateway, relay and enroll also have ReadWritePaths=/var/lib/halo. install.sh:25,53 makes /var/lib/halo/private 700 halo-owned and chmod 600 on master.key, relay.key, ingress.key and enrollment.token, so every one of these services can read the directory master key. The gateway feeds attacker-supplied Ethernet frames into libslirp (gateway.c:473/307), and libslirp has a CVE history. relay.py parses raw internet UDP. One bug in either leaks master.key, which can then forge signed catalogs and enrollments for every console. Units also lack PrivateDevices, RestrictAddressFamilies, ProtectKernel*, SystemCallFilter, CapabilityBoundingSet.
- **Reproduce:** `grep -n 'User=\|ReadWritePaths' tools/net-relay/kit/*.service` shows all User=halo. install.sh:53 `chmod 600 "$private"/*` with owner halo. Code exec in the gateway helper (child of server.py, uid halo) can do `cat /var/lib/halo/private/master.key`.
- **Fix:** Smallest fix: block what each unit does not need, per file. Do not block the whole private dir: server.py reads enrollment.token at runtime (HALO_ENROLLMENT_TOKEN_FILE, gateway-env.sh), relay.py reads relay.key, ingress reads ingress.key and enroll reads private/revoked.txt. 1. Add this line to halo-gateway.service, halo-relay.service, halo-enroll.service and halo-ingress.service: `InaccessiblePaths=-/var/lib/halo/private/master.key -/var/lib/halo/private/approved.json -/var/lib/halo/private/dce-nonces.db -/var/lib/halo/private/dce-nonces.db.dce-identity -/var/lib/halo/private/bridge.key`. Leave out bridge.key for the gateway, since it gets bridge.key through EnvironmentFile and PID 1 reads ...
- **Verifier evidence:** Config fact checks out. Real gap, but defense-in-depth only. No exploit in PR code itself, so drop S2 to S3. Same uid everywhere: halo-gateway.service:6, halo-relay.service:6, halo-enroll.service:6, halo-ingress.service:6 and halo-directory.service:6 all say `User=halo`. Gateway, relay, enroll and directory also have `ReadWritePaths=/var/lib/halo` (gateway :21, relay :16, enroll :17, directory :14). So gateway, relay and enroll can WRITE master.key and approved.json, not only read them. Ingress has ProtectSystem=strict but no InaccessiblePaths, so it can still read them. Key file perms: install.sh:25 `install -d -o halo -g halo -m 700 /var/lib/halo "$private"`. install.sh:52-53 `chown -R ...

### S3-26 `tools/net-relay/public_enroll.py:109` Attacker-chosen keys fill global 64-session / 32-pending tables in EnrollmentRelay, blocking all public sign-up

- **Area:** server / dos. **Check:** CONFIRMED.
- **What:** public_enroll derives the relay 'session' from the submitted publicKey, so each fresh random key is a new session. EnrollmentRelay.rate() refuses every caller with 429 once 64 sessions were seen in the last 60 s (enrollment.py:244), and challenge() refuses once 32 are pending (enrollment.py:280, kept up to 60 s). public_enroll allows 10 requests/min per IPv4 and 40/min per IPv6 /48. So 4 IPv4s, or one /48 using 4 of its /64s, sending 'challenge' with new keys keep the pending table full for everyone. The same tables also back the browser route.
- **Reproduce:** Loop: every 1.5 s POST /v1/public-enrollment/challenge {publicKey: 'ed25519:'+random 32 B hex} from 4 source /64s in one /48. After ~32 requests, any other user's challenge gets 429 enrollment_refused.
- **Fix:** Keying the relay session by group tag alone is a bad fix: users behind CGNAT share a tag and would share one pending slot, and the public-key binding at enrollment.py:176 would break for the second key. Smallest working fix is in public_enroll.py: (1) Before relay.handle on action=='challenge', count outstanding challenges per group tag and refuse past a small cap. Keep a dict tag -> deque of challenge timestamps, drop entries older than 60 s, and 429 if a /64 or IPv4 already has 2 live challenges or a /48 has 6. Do this inside limit()/handle() after line 107. Memory stays bounded by the existing ADDRESSES=4096 cap. (2) Raise the relay's global caps for the public instance so a handful of ...
- **Verifier evidence:** Checked code path, holds. - public_enroll.py:109 `session = hashlib.sha256(self.session_salt+body['publicKey'].encode()).hexdigest()`. Session comes from key only, so every fresh random key gets a new relay session. Address group (tag) not part of it. - Only limit before relay: public_enroll.py:101 limit(): 10/min per IPv4 or per /64 (PER_MINUTE=10, line 29), 40/min per /48 (PER_48_MINUTE=40, line 30). Daily caps (line 107) count only `register` with created=True (lines 111-114). Challenges spend no daily budget. - Relay is deployed (stage.sh:11 copies tools/browser-test/gateway/enrollment.py into payload/gateway; halo-enroll.service runs public_enroll.py). Caddy route install.sh:82-86 is a ...

### S3-27 `src/net/mp_net_vehicles.c:24` mp_nv_ease_axis: hand lerp + normalise, 2x per vehicle per tick

- **Area:** sh4zam / sh4zam. **Check:** CONFIRMED/CONFIRMED.
- **What:** `for i: v[i] += (to[i]-v[i])*k;` then magnitude_sqr + shz_inv_sqrtf + manual scale loop (24-28). Called twice per vehicle per tick from mp_nv_smooth (138) and from mp_nv_own_correct (176). Hand lerp and hand scale where SH4ZAM has vector forms.
- **Reproduce:** sed -n 23,29p src/net/mp_net_vehicles.c
- **Fix:** Optional style fix only, no rush. In mp_nv_ease_axis: `shz_vec3_t r = shz_vec3_lerp(shz_vec3_init(v[0],v[1],v[2]), shz_vec3_init(to[0],to[1],to[2]), k); const float m = shz_vec3_magnitude_sqr(r); if (m < 0.01f) { memcpy(v, to, 12); return; } r = shz_vec3_scale(r, shz_inv_sqrtf(m)); v[0]=r.x; v[1]=r.y; v[2]=r.z;` (same result). Use the same shz_vec3_lerp swap for com at line 137 and vel at line 178. Use shz_vec3_magnitude_sqr(shz_vec3_sub(...)) for d2 at lines 135 and 171. Otherwise add a one-line comment that says the scalar loop matches SH4ZAM's scalar lerp/scale. Downgrade S2 to nit; it does not block the merge.
- **Verifier evidence:** Code real, S2 wrong. Hand loops there: line 24 `for (unsigned i = 0; i < 3; i++) v[i] += (to[i] - v[i]) * k;` and line 28 `for (unsigned i = 0; i < 3; i++) v[i] *= s;`. Lines 25 and 27 already use SH4ZAM (shz_vec3_magnitude_sqr = FIPR, shz_inv_sqrtf = FSRRA). Equivalents exist (main repo third_party/sh4zam/include, v0.10.0; not checked into the PR worktree): shz_vector.inl.h:404 `shz_vec3_lerp` = `shz_vec2_vec3(shz_vec2_lerp(a.xy,b.xy,t), shz_lerpf(a.z,b.z,t))`, i.e. three scalar shz_lerpf, and :152 `shz_vec3_scale` = three scalar multiplies. Neither one is SIMD, so the swap compiles to about the same FPU ops: 0 ms, 0 KB RAM/VRAM/AICA. No perf win and no behaviour bug, so only the AGENTS.md ...

### S3-28 `src/net/mp_net_vehicles.c:135` mp_nv_smooth: hand distance-sqr + lerp loops per vehicle per tick

- **Area:** sh4zam / sh4zam. **Check:** CONFIRMED/CONFIRMED.
- **What:** mp_nv_smooth runs for every created non-own vehicle each guest frame (level.c:42363), per catch-up tick. Line 135 `for k: d = t->com[k]-com[k]; d2 += d*d` is hand distance squared; line 137 `com[k] += (t->com[k]-com[k]) * MP_NV_BLEND` is hand lerp. DCE-to-DCE smoothing, no PC bit-identity.
- **Reproduce:** sed -n 130,140p src/net/mp_net_vehicles.c; caller grep -n mp_nv_smooth src/level.c -> 42363 inside vehicle loop
- **Fix:** In mp_nv_smooth, change lines 134-137 to: ```c shz_vec3_t c = shz_vec3_init(com[0], com[1], com[2]); const shz_vec3_t tc = shz_vec3_init(t->com[0], t->com[1], t->com[2]); const float d2 = shz_vec3_distance_sqr(tc, c); if (d2 > MP_NV_SNAP_WU * MP_NV_SNAP_WU) { ...unchanged... } c = shz_vec3_lerp(c, tc, MP_NV_BLEND); com[0] = c.x; com[1] = c.y; com[2] = c.z; ``` (Or memcpy(com, c.e, 12) if shz_vec3_t has the .e array.) Same change in mp_nv_ease_axis line 24: ```c shz_vec3_t w = shz_vec3_lerp(shz_vec3_init(v[0], v[1], v[2]), shz_vec3_init(to[0], to[1], to[2]), k); ``` Then reuse w for the magnitude_sqr at line 25, so the second shz_vec3_init goes away. RAM / VRAM / AICA delta 0 KB.
- **Verifier evidence:** Hand math real, reachable. Severity too high: rule break only, no bug, no measurable cost. Code at PR head: - src/net/mp_net_vehicles.c:135 `for (unsigned k = 0; k < 3; k++) { const float d = t->com[k] - com[k]; d2 += d*d; }` = hand distance squared. - :137 `for (unsigned k = 0; k < 3; k++) com[k] += (t->com[k] - com[k]) * MP_NV_BLEND;` = hand lerp. - Same pattern also at :24 inside mp_nv_ease_axis (`v[i] += (to[i] - v[i]) * k;`). Finding missed this one; it runs twice per tick (forward, up). Reachable: - Caller src/level.c:42363 `if (v->created && vi != own) (void)mp_nv_smooth(&r->online.nv_track[vi], ...)` sits in a VEHICLE_MAX loop. src/vehicle.h:17 sets VEHICLE_MAX = 36. - Compiled only ...

### S3-29 `src/net/mp_net_vehicles.c:171` mp_nv_own_correct: hand distance-sqr and velocity lerp

- **Area:** sh4zam / sh4zam. **Check:** CONFIRMED.
- **What:** Line 171 `o->err[k] = e->com[k]-ref[k]; d2 += o->err[k]*o->err[k]` hand dist-sqr; line 178 `vel[k] += (e->vel[k]-vel[k]) * 0.1f` hand lerp. Once per own-vehicle SNAP. Line 155 `m2 = ti*ti + tj*tj` hand 2D mag-sqr (per driven vehicle per tick).
- **Reproduce:** sed -n 150,180p src/net/mp_net_vehicles.c
- **Fix:** 171: `const shz_vec3_t ev = shz_vec3_init(e->com[0], e->com[1], e->com[2]), rv = shz_vec3_init(ref[0], ref[1], ref[2]); const shz_vec3_t err = shz_vec3_sub(ev, rv); o->err[0] = err.x; o->err[1] = err.y; o->err[2] = err.z; float d2 = shz_vec3_magnitude_sqr(err);` (or shz_vec3_distance_sqr(ev, rv) for d2). 178: `const shz_vec3_t nv = shz_vec3_lerp(shz_vec3_init(vel[0], vel[1], vel[2]), shz_vec3_init(e->vel[0], e->vel[1], e->vel[2]), 0.1f); vel[0] = nv.x; vel[1] = nv.y; vel[2] = nv.z;` 155: `const float m2 = shz_vec2_magnitude_sqr(shz_vec2_init(c->throttle_i, c->throttle_j));` Also 135: `d2 = shz_vec3_distance_sqr(shz_vec3_init(t->com[0], t->com[1], t->com[2]), shz_vec3_init(com[0], com[1], ...
- **Verifier evidence:** Finding real. Could not refute. Code at PR head, src/net/mp_net_vehicles.c: - 171: `for (unsigned k = 0; k < 3; k++) { o->err[k] = e->com[k] - ref[k]; d2 += o->err[k] * o->err[k]; }` hand distance-squared. - 178: `for (unsigned k = 0; k < 3; k++) vel[k] += (e->vel[k] - vel[k]) * 0.1f;` hand lerp. - 155: `const float m2 = c->throttle_i * c->throttle_i + c->throttle_j * c->throttle_j;` hand 2D magnitude-squared. - Same pattern, missed by reviewer: 135 `for (...) { const float d = t->com[k] - com[k]; d2 += d*d; }` and 137 `com[k] += (t->com[k] - com[k]) * MP_NV_BLEND;` in the remote-vehicle tick loop. This one is hotter: it runs per remote vehicle, per tick. Reachable: mk/mp.mk:53 MP_ONLY_OBJS ...

### S3-30 `src/net/opence_distributed.c:300` Object axes: hand mag-sqr + one Newton 1/sqrt, not OpenCE normalise

- **Area:** sh4zam / opence-parity. **Check:** CONFIRMED.
- **What:** opence_dist_object: `m = x*x+y*y+z*z` then `s = (3.0f - m)*0.5f`, accept m in 0.5..1.5. OpenCE network_distributed.c:892-916 distributed_axes_make_valid tests LENGTH in 0.5..1.5 and divides by exact length (also orthogonalises up). One Newton step is exact only near m=1: m=0.5 gives length 0.884, m=1.5 gives 0.919, so accepted axes stay up to 12% short; band differs too (length 0.707..1.22 vs OpenCE 0.5..1.5). Result is DC-local (not re-hashed with PC), so no bit-identity reason for the hand form. Real PC senders send unit vectors, so impact low.
- **Reproduce:** Object change with forward = (0.7071,0,0) (m=0.5): DC accepts, stores (0.884,0,0); OpenCE stores (1,0,0). Forward (0.6,0,0): OpenCE accepts, DC rejects (m=0.36).
- **Fix:** Port distributed_axes_make_valid exactly and call it on forward and up together. Keep the all-zero delete case. Make a static helper from opence_prediction.c:17-31 axes(), without the /32767 scaling: fl=shz_sqrtf(shz_vec3_dot(f,f)), ul=likewise for up; if !(fl>.5f&&fl<1.5f&&ul>.5f&&ul<1.5f) return INVALID; f=scale(f,shz_divf(1,fl)); dot=shz_divf(dot(f,up),ul); if !(dot>-.1f&&dot<.1f) return INVALID; up=sub(up,scale(f,dot*ul)); up=scale(up,shz_divf(1,shz_sqrtf(dot(up,up)))). In opence_dist_object, replace the loop at :299-307 with: if both vectors are all zero, leave them; else if the helper fails, return OPENCE_DIST_INVALID. Cite OPENCE_SOURCE/port/linux/game/network_distributed.c:892 and ...
- **Verifier evidence:** Defect real. Code is reachable in MP only (mk/mp.mk:57 builds opence_distributed.o into MP_ONLY_OBJS, so campaign is not affected). DC head src/net/opence_distributed.c:299-307: for forward and up, `m = x*x+y*y+z*z` (:300); if m != 0, `s = (3.0f - m) * 0.5f` (:303), `if (m < 0.5f || m > 1.5f) return OPENCE_DIST_INVALID` (:304), then each part is multiplied by s. This is one Newton step of 1/sqrt from 1. It accepts LENGTH 0.707..1.225. Length after scaling: m=0.5 gives 0.884, m=1.5 gives 0.919. Nothing makes up square to forward and nothing checks the dot product. Path: opence_world.c:108 calls opence_dist_object, then change(), then level.c mp_native_change/create. level.c:42923-42930 ...

### S3-31 `mk/mp.mk:183` xp_tunnel.o / xp_route_kos.o miss prerequisite that creates monocypher.h

- **Area:** tunnel-tls / build. **Check:** CONFIRMED.
- **What:** build/mp/xp_tunnel.o (mk/mp.mk:183) and build/mp/xp_route_kos.o (:186) compile with -I$(DIRECTORY_NATIVE) and #include "monocypher.h" (src/net/xp_tunnel.c:5, src/net/xp_route_kos.c:21). Their only generated prerequisite is $(DIRECTORY_TLS)/provenance.json, which extracts mbedtls. monocypher.h is written by the $(DIRECTORY_NATIVE)/directory_native_crypto.c rule (mk/directory.mk:23-25, prepare_directory_crypto.py). The xp objects sit in MP_ONLY_OBJS before the directory_*.o objects (those are added later by `include mk/directory.mk` at mk/mp.mk:87). So on a clean tree, serial make reaches xp_tunnel.o before anything has prepared the native dir. The SH4 smoke CI (.github/workflows/chupathingy-sh4-smoke.yml:55) never builds xp_tunnel.o and runs with -k -j2, so CI does not catch this.
- **Reproduce:** Fresh clone, no build/directory-deps: `make chupathingy-poc-elf OPENCE_SOURCE=...`. Make builds TLS provenance, then compiles xp_tunnel.c and stops with `fatal error: monocypher.h: No such file or directory`. Running `make directory-deps` first (or any host test that prepares it) hides the problem.
- **Fix:** In mk/mp.mk add $(DIRECTORY_NATIVE)/directory_native_crypto.c as a prerequisite of both rules: :177 `build/mp/xp_tunnel.o: src/net/xp_tunnel.c src/net/xp_tunnel.h $(DIRECTORY_TLS)/provenance.json $(DIRECTORY_NATIVE)/directory_native_crypto.c` :180 `build/mp/xp_route_kos.o: src/net/xp_route_kos.c src/net/xp_route.h src/net/xp_tunnel.h $(DIRECTORY_TLS)/provenance.json $(DIRECTORY_NATIVE)/directory_native_crypto.c` DIRECTORY_NATIVE is set at mp.mk:87 (include), before these rules at :177, so the variable expands correctly. Optional: add build/mp/xp_tunnel.o and build/mp/xp_route_kos.o to the smoke workflow TARGETS so CI catches this.
- **Verifier evidence:** Bug real. Line wrong: rules sit at mk/mp.mk:177 and :180, not 183/186. - mk/mp.mk:177 `build/mp/xp_tunnel.o: src/net/xp_tunnel.c src/net/xp_tunnel.h $(DIRECTORY_TLS)/provenance.json`, recipe :179 uses `-I$(DIRECTORY_NATIVE)`. - mk/mp.mk:180 `build/mp/xp_route_kos.o: src/net/xp_route_kos.c src/net/xp_route.h src/net/xp_tunnel.h $(DIRECTORY_TLS)/provenance.json`, recipe :182 uses `-I$(DIRECTORY_NATIVE)`. - Both sources include it: src/net/xp_tunnel.c:5 `#include "monocypher.h"`, src/net/xp_route_kos.c:8 `#include "monocypher.h"`. Finding said :21 for xp_route_kos.c, wrong; real line is :8. - PR tree has no vendored monocypher.h. third_party/ holds JBrooksBSI, kcp, licenses, saira, ...

### S3-32 `src/net/directory_console_kos.c:153` Signed-time bootstrap falls back to a no-nonce (replayable) reply on HTTP 400

- **Area:** tunnel-tls / security-downgrade. **Check:** CONFIRMED.
- **What:** DIRECTORY_NONCE_FALLBACK defaults to 1 (line 125-127). If the nonce request gets status 400, signed_time() asks again without a nonce and sets trust.nonce=NULL. directory_dce_read then accepts any validly signed old list. trust.now is the unsigned Signature-Time header (line 165-168), so the ±300 s master check only compares master.time with itself. That accepted time then becomes the console clock (set_clock) and the HALONETR trust window. The same request runs with clock_unknown=1, so certificate expiry is also ignored (directory_fetch.c:194-196, 254). The source comment admits it (F-DIR-SIGNED-TIME). Only built with DIRECTORY_CONSOLE_SETUP=1, which is off by default.
- **Reproduce:** With DIRECTORY_CONSOLE_SETUP=1, an endpoint holding a certificate for the directory host (expired is enough, because cert time is ignored on this path) answers GET /v1/dce/servers?limit=1&nonce=... with `HTTP/1.1 400`. It then answers the retry with a captured old signed list. The console takes the old master.time as its clock and seed window.
- **Fix:** Change src/net/directory_console_kos.c:126 to `#define DIRECTORY_NONCE_FALLBACK 0` once the directory server signs nonces (needs the server update named in F-DIR-SIGNED-TIME). If fallback must stay for now: on the no-nonce path (asked==0), accept master_time only when it agrees with rtc_unix_secs() within a bound (e.g. |master_time - rtc| <= 86400), and otherwise return DB_ERR_VERIFY. Update FEATURE_GAPS F-DIR-SIGNED-TIME to match.
- **Verifier evidence:** Bug real. Code path reachable when DIRECTORY_CONSOLE_SETUP=1. Each link checked: 1) Build gate: mk/directory.mk:12-15 `DIRECTORY_CONSOLE_SETUP ?= 0` ... `MP_ONLY_OBJS += build/mp/directory_console.o build/mp/directory_console_kos.o`. Off by default, but BUILDS.md:73 b13 PARITYTEST image shipped with it =1. File new in PR (not on origin/feature/multiplayer). 2) Fallback on by default: directory_console_kos.c:125-127 `#define DIRECTORY_NONCE_FALLBACK 1`. 3) 400 status reaches the check: directory_fetch.c:285 `reply->http_status=f->http.status;` set at `done:` on error path. kos.c:153 `if(error&&reply.http_status==400&&!j->cancel)` then retries with ...

## Nits

### nit-1 `docs/archive/multiplayer/MP_MEMORY.md:3` MP memory gate record has no AICA/SFX line and no ON-image or non-match-mode end-of-load number

- **Area:** cost-rules / budget-record. **Check:** CONFIRMED.
- **What:** The review gate requires RAM, VRAM and audio-chip cost in numbers, and 'No memory line = not PASS'. MP_MEMORY.md (table, lines 5-22) and F-MP-MEMORY (FEATURE_GAPS.md:494) give heap and VRAM only: no AICA pool, no 'SFX block ... NOT loaded' check. Both also say: not measured for the MP_OPENCE / crossplay image (public list rows 256 x 166 B = 42,496 B heap, 32 KB xplist stack, TLS 16 KB in-buffer, tunnel 14.6 KB, KCP) or for campaign / FIREFIGHT / OUTPOST on the MP ELF. In those modes the BSS-to-heap offset does not apply, so the +259,760 B text growth has no offset.
- **Reproduce:** grep -n -i 'aica\|sfx' docs/archive/multiplayer/MP_MEMORY.md -> no match; FEATURE_GAPS.md:494 'Not measured: crossplay image (MP_OPENCE on), publisher TLS during a match, modem link; campaign, FIREFIGHT, OUTPOST on the MP ELF'
- **Fix:** Add one line under the table in MP_MEMORY.md (and the same words in FEATURE_GAPS.md:494): "AICA: 0 B added (no sound-RAM allocation in the diff); SFX blocks NOT loaded: <count from the same 16 serial logs>, all maps". Keep line 32 and the PARTLY status as they are until the MP_OPENCE Blood Gulch load and the campaign/FIREFIGHT boot on the MP ELF are logged, or Lead marks them PARKED.
- **Verifier evidence:** Doc gap is real but small. Defect real, harm low. 1) No AICA line, confirmed. MP_MEMORY.md:3 gate says "heap after load >= 2,048 KB, VRAM free >= 448 KB, UPFAIL 0". No audio-chip term there. Table header at :5 has columns heap host/guest, VRAM end of load, VRAM low, UPFAIL, Gate. No AICA column, no "SFX block ... NOT loaded" count. grep -n -i 'aica\|sfx' on the file finds nothing. FEATURE_GAPS.md:494 (F-MP-MEMORY) also has no AICA number. AGENTS.md gate: "Every review say RAM, VRAM, audio-chip cost in numbers ... No memory line = not PASS". 2) Real AICA cost is 0, which lowers severity. git diff origin/feature/multiplayer...HEAD -- src has no new snd_mem_malloc, snd_sfx_load, ...

### nit-2 `mk/chupathingy.mk:14` mk/chupathingy.mk is never included: DCE_CHUPATHINGY and chupathingy_flow.o never reach a DC ELF

- **Area:** cost-rules / build. **Check:** CONFIRMED.
- **What:** Makefile:240 includes only mk/mp.mk, and mp.mk includes only mk/directory.mk (mp.mk:93). Only tests/test_chupathingy_flow.py:38 includes chupathingy.mk. So opence_session_init_version (the v32 layout, opence_session.c:46-53, opence_session.h:74-96) and chupathingy_flow.o are never in any SH-4 build. mp.mk's own MP_CHUPATHINGY=1 path defines a different macro, DCE_CHUPATHINGY_POC. Two flags on one switch: a reader cannot tell which is live.
- **Reproduce:** git grep -n 'chupathingy.mk' -- Makefile mk -> only mk/chupathingy.mk itself; make -n mp-elf MP_CHUPATHINGY=1 MP_OPENCE=1 MP_OPENCE_WORLD_PROBE=1 | grep -c DCE_CHUPATHINGY=1 -> 0
- **Fix:** Preferred fix: change the header of mk/chupathingy.mk to say "host-test-only (tests/test_chupathingy_flow.py); not included by mk/mp.mk, so no DC ELF has DCE_CHUPATHINGY". Add the same note to tracker row F-PVP-CHUPATHINGY. Do not just add `include mk/chupathingy.mk` to mp.mk. No game code calls chupa_flow_* or opence_session_init_version, so including it would only add dead text to the POC ELF. It would also run MP_CHUPATHINGY validation and the stamp rule twice (mp.mk:142 already writes an option stamp). If the v32 path is meant for the DC later, change the gates in opence_session.c:46 and opence_session.h:74/82/91 to DCE_CHUPATHINGY_POC and add build/mp/chupathingy_flow.o inside mp.mk's ...
- **Verifier evidence:** Finding is real. Code checked: - Makefile:239-240 include only `-include tools/sh4zam_lib.mk` and `-include mk/mp.mk`. - mk/mp.mk:87 `include mk/directory.mk` is mp.mk's only include. `git grep 'chupathingy.mk'` over the whole repo finds only tests/test_chupathingy_flow.py:38 (`'include '+str(ROOT/'mk/chupathingy.mk')`), so no SH-4 make path includes the file. - mk/mp.mk:27-36: MP_CHUPATHINGY=1 adds `MP_FLAGS += -DDCE_CHUPATHINGY_POC=1`. mk/chupathingy.mk:14 adds `-DDCE_CHUPATHINGY=1`. These are two different macros on the same switch. mp.mk:60-65 adds opence_tick/xp_tunnel/crossplay_* objects but never chupathingy_flow.o, which appears only at chupathingy.mk:15. - ...

### nit-3 `src/level.c:42536` mp_level_veh_rows prints 'ev' row with no cap on every state change

- **Area:** engine-level / serial-perf. **Check:** PLAUSIBLE.
- **What:** Called every frame from mp_level_net_row (42547). Row printed whenever 5-byte state change; state include flip bit (v->up[2] < 0.0f) and seat/others bits. Vehicle rocking near up[2]=0, or seat bits toggling, give one ~250 B printf per frame per vehicle, no once-guard, no cap. AGENTS.md: no per-frame printf without once-guard or cap. 250 B x 30 fps = ~0.7 s serial per s, stall game thread.
- **Reproduce:** Online MP, flip Warthog onto side so up[2] hover around 0 (or vehicle bounce on slope): serial floods 'NET A veh ev' each frame, frame time climb.
- **Fix:** Smallest fix: hysteresis on flip bit in now[3] at 42531. Keep last flip bit: set when v->up[2] < -0.1f, clear when > 0.1f, else keep (last[vi][3] & 2u). Or skip 'ev' print when previous 'ev' for same vi was under 250 ms ago (static uint32_t ev_ms[VEHICLE_MAX]), still update last[]. Low priority, PARITYTEST-only.
- **Verifier evidence:** Uncapped event row real, but only built in debug images, so not S3. (1) Compile gate: mp_level_veh_rows and mp_level_net_row sit inside `#if SERIAL_VERBOSE` (src/level.c:42514). Only call site also gated: src/level.c:42679-42681 `#if SERIAL_VERBOSE / mp_level_net_row(); / #endif`. Value comes from image name. Makefile:111 `SERIAL_VERBOSE ?= $(if $(findstring PARITYTEST,$(CDI_OUT)),1,0)`, mk/mp.mk:94/99 `MP_SERIAL_VERBOSE ... findstring PARITYTEST ...`, mk/mp.mk:123 passes `-DSERIAL_VERBOSE=$(MP_SERIAL_VERBOSE)` to build/mp/level.o. serial_tier.h:8-9 defaults it to 0. Release and tester images compile zero code here. No runtime DEBUG SERIAL LOG switch reaches it, gate is #if. Header comment ...

### nit-4 `src/mp_authority.h:2` Size comments disagree with the code and NET_PROTOCOL.md (25 B compact entry)

- **Area:** net-core / docs. **Check:** CONFIRMED.
- **What:** mp_authority.h:2 says '24 for each other player. 2 players 109 B, 4 157 B, 8 253 B', but NET_SNAP_COMPACT_BYTES is 25 and the static assert at line 27 is 261. net_snap.h:25 says '24 B compact entry'. net_proto.h:35 says '8-player SNAP 253 B + vehicle trailer 116 B', but the trailer is 11 + 3x36 = 119 B. NET_PROTOCOL.md:119 has the right numbers (111/161/261).
- **Reproduce:** `grep -n '24 B\|253' src/net_snap.h src/mp_authority.h src/net_proto.h` and compare with `#define NET_SNAP_COMPACT_BYTES 25u` and MP_NV_BYTES.
- **Fix:** Comments only. mp_authority.h:1-2: say NET_PROTO 6, "head 12 + own block 37 + own full pose 37 + 25 for each other player. 2 players 111 B, 4 161 B, 8 261 B". net_snap.h:25: "25 B compact entry" (NET_PROTO 6). net_proto.h:35: "8-player SNAP 261 B + vehicle trailer 119 B (mp_net_vehicles.h) = 380 B". Coverage: read in full src/mp_authority.h lines 1-40 and src/mp_net_vehicles.h lines 13-25. Read only partly: src/net_snap.h (lines 22-63 plus grep hits) and src/net_proto.h (lines 18-36 plus grep hits), and in docs/archive/multiplayer/NET_PROTOCOL.md only the grep hits at lines 34 and 119. Skipped everything else.
- **Verifier evidence:** Comment only, no runtime effect, compiles either way. Code checked in PR head: - src/mp_authority.h:2 says "head 12 + this guest's own block 36 + its own full pose 37 + 24 for each other player. 2 players 109 B, 4 157 B, 8 253 B". - Code: mp_authority.h:16 `MP_AUTH_HEAD_BYTES 12u`, :17 `MP_AUTH_OWN_BYTES 37u` (comment says 36: second stale number, reviewer missed it), :18 `MP_AUTH_SNAP_BYTES(n) = 12 + 37 + NET_SNAP_PLAYER_BYTES + (n-1)*NET_SNAP_COMPACT_BYTES`, net_snap.h:38 `NET_SNAP_PLAYER_BYTES 37u`, net_snap.h:47 `NET_SNAP_COMPACT_BYTES 25u /* ... NET_PROTO 6 */`. Result 86 + 25(n-1) = 111 / 161 / 261. mp_authority.h:27 static assert `== 261` agrees with the code, not the comment. - ...

### nit-5 `src/actor_mover.c:633` libm fabsf in teleport test (re-wrapped base line)

- **Area:** sh4zam / sh4zam. **Check:** CONFIRMED.
- **What:** `fabsf(b->last[k]-origin[k]) > 1e-3f` x3. Line was moved/re-wrapped from base actor_mover.c:573, now also in MP human path per human per tick.
- **Reproduce:** git show origin/feature/multiplayer:src/actor_mover.c | grep -n "fabsf(b->last" -> 573
- **Fix:** Optional consistency nit only, no perf or behaviour change: at src/actor_mover.c:633 swap the three `fabsf(` calls for `shz_fabsf(` (same as src/mp_prediction.h:36). To stay consistent, do :257 and :289 too, or leave all of them, since this is pre-existing base code. Drop the shz_vec3_abs suggestion: it compares a vector to a scalar.
- **Verifier evidence:** Code real. Head src/actor_mover.c:633: `|| fabsf(b->last[0] - origin[0]) > 1.0e-3f || fabsf(b->last[1] - origin[1]) > 1.0e-3f || fabsf(b->last[2] - origin[2]) > 1.0e-3f) {`. Sits inside player_step_body (head :609, the DCE_MULTIPLAYER build) / amove_player_step_aim (:611, campaign build), so both builds compile it. Base origin/feature/multiplayer:src/actor_mover.c:573 has same three fabsf calls on one line. PR diff only splits line to add `|| b->id != id || b->kind_gp != kind` under #if DCE_MULTIPLAYER (diff -line 125 / +line 130), so fabsf is PRE-EXISTING, PR re-wrap only. Repo already uses shz_fabsf (src/mp_prediction.h:36, src/body_motion.h:237), so SH4ZAM-first rule technically applies ...

### nit-6 `src/level.c:22872` Sky part scale: shz_invf(shz_sqrtf(r2))

- **Area:** sh4zam / sh4zam. **Check:** CONFIRMED.
- **What:** Load-time MP sky normalise uses invf(sqrt) where shz_inv_sqrtf fits; 22871 shz_vec3_dot(q,q) is shz_vec3_magnitude_sqr(q).
- **Reproduce:** sed -n 22871,22872p src/level.c
- **Fix:** 22871: `const float d = shz_vec3_magnitude_sqr(q);` and 22872: `const float part_inv = shz_inv_sqrtf(r2);` (shz_inv_sqrtf already gives 0 for r2==0; keeping the `r2 > 0.0f ?` guard is fine too).
- **Verifier evidence:** Real, nit only. PR head src/level.c:22872 `const float part_inv = r2 > 0.0f ? shz_invf(shz_sqrtf(r2)) : 0.0f;`, and 22871 does max of `shz_vec3_dot(q, q)`. Both lines are new in the PR (diff +809). They are reachable only under `#if DCE_MULTIPLAYER` + `if (mp_mode)` (22864-22865), once per sky load. Campaign build has none of this code, so no campaign risk and no per-frame cost. SH4ZAM (shz_scalar.inl.h:318-334): shz_sqrtf = fsrra(x)*x, then shz_invf does a second reciprocal, so two approximation steps where one does the job. shz_inv_sqrtf(x) is one fsrra and already returns 0 for x==0. shz_vec3_magnitude_sqr exists (shz_vector.inl.h:169) and gives the same value as dot(q,q). Only cost is a ...

### nit-7 `src/level.c:30332` populate_pickups peer loop: hand dx*dx+dy*dy next to shz call

- **Area:** sh4zam / sh4zam. **Check:** CONFIRMED.
- **What:** `if (shz_vec2_distance_sqr(item, peer[q]) < dx*dx+dy*dy)` mixes SH4ZAM and a hand 2D mag-sqr, recomputed per placement per peer every 8 ticks.
- **Reproduce:** sed -n 30327,30335p src/level.c
- **Fix:** Keep one squared distance in the MP block. `shz_vec2_t it=shz_vec2_init(p->pos[0],p->pos[1]); float best2=shz_vec2_magnitude_sqr(shz_vec2_init(dx,dy)); for(q...) { const float d2=shz_vec2_distance_sqr(it,shz_vec2_init(peer[q][0],peer[q][1])); if(d2<best2){ best2=d2; dx=p->pos[0]-peer[q][0]; dy=p->pos[1]-peer[q][1]; } }`. This also stops recomputing the right side every time round the loop. Optional: reuse best2 in the reach tests at 30338/30340. That needs `float best2` declared outside the #if (set to dx*dx+dy*dy, or shz mag-sqr, when MP is off), so the campaign path stays byte-identical. Nit only, no gameplay effect.
- **Verifier evidence:** Code is real and new in this PR. The diff hunk adds src/level.c:30328-30335 inside `#if DCE_MULTIPLAYER`. The call starts at 30331 and the hand-written right side is on 30332: `for(unsigned q=0;q<peers;q++) if(shz_vec2_distance_sqr(shz_vec2_init(p->pos[0],p->pos[1]),` / `shz_vec2_init(peer[q][0],peer[q][1])) < dx*dx+dy*dy) { dx=p->pos[0]-peer[q][0]; dy=p->pos[1]-peer[q][1]; }`. So it uses SH4ZAM on one side and a hand mag-sqr on the other, and this breaks the SH4ZAM-first rule. When it runs: only in MP host builds. mp_level_pickup_peers (level.c:40188) returns 0 unless `mp_mode==2 && mp_run && role==NET_ROLE_HOST`, and the block is compiled only with DCE_MULTIPLAYER. The campaign build does ...

### nit-8 `src/level.c:39661` Guest shot fx end point: hand vec3 lerp

- **Area:** sh4zam / sh4zam. **Check:** CONFIRMED.
- **What:** `for k: end[k] = eye[k] + (far[k]-eye[k]) * f;` once per guest shot fx event.
- **Reproduce:** sed -n 39657,39662p src/level.c
- **Fix:** Swap the loop for SH4ZAM: `const shz_vec3_t e = shz_vec3_lerp(shz_vec3_init(eye[0], eye[1], eye[2]), shz_vec3_init(far[0], far[1], far[2]), f); end[0] = e.x; end[1] = e.y; end[2] = e.z;` (or memcpy(end, &e, 12)). Simpler option, same result: end = eye + dir * (range * f), done with shz_vec3_add/shz_vec3_scale. Lines 39655 and 39658 can move to shz_vec3_add / shz_vec3_scale the same way. Nit, no blocker.
- **Verifier evidence:** Finding real, nit is right severity. src/level.c:39661 at PR head, inside mp_fx_guest (39635): `for (int k = 0; k < 3; k++) end[k] = eye[k] + (far[k] - eye[k]) * f;`. PR adds this line (diff hunk shows `+` line). Reachable: guest fx path, called from level.c:40879 (remote players) and level.c:40910 (local player) when online guest, gated `if (t && shots)` (39651), runs at most once per fx event, shots capped at 2 (39647). Hand loop is a plain vec3 lerp. SH4ZAM has the same thing: `shz_vec3_lerp(shz_vec3_t a, shz_vec3_t b, float t)` (sh4zam/inline/shz_vector.inl.h:404, decl shz_vector.h:745), built from shz_lerpf, and same file already uses SH4ZAM (shz_sincosf at 39645). That breaks the ...

### nit-9 `src/level.c:40016` Hill rail draw: hand midpoint + 2D dot per frame per hull edge

- **Area:** sh4zam / sh4zam. **Check:** CONFIRMED.
- **What:** `mx = (a[0]+b[0])*0.5f - cam[0], my = ...; if (mx*fwd_axis[0] + my*fwd_axis[1] < -30.0f)` (40015-40016), per frame, per KOTH hull edge (few edges).
- **Reproduce:** sed -n 40013,40017p src/level.c
- **Fix:** Keep the midpoint and swap only the dot to SH4ZAM, with no lerp: `const shz_vec2_t m = shz_vec2_sub(shz_vec2_scale(shz_vec2_add(shz_vec2_init(a[0], a[1]), shz_vec2_init(b[0], b[1])), 0.5f), shz_vec2_init(cam[0], cam[1])); if (shz_vec2_dot(m, shz_vec2_init(fwd_axis[0], fwd_axis[1])) < -30.0f) continue;`. Smaller option: keep mx/my as they are and write `if (shz_vec2_dot(shz_vec2_init(mx, my), shz_vec2_init(fwd_axis[0], fwd_axis[1])) < -30.0f) continue;`. Either way the generated code is identical, so this is style only. Coverage: read src/level.c 39960-40060 fully, mp_king.h hull fields, and the SH4ZAM shz_vector.inl.h dot/lerp. Skipped the rest of the PR.
- **Verifier evidence:** Code real, path reachable. mp_hill_draw (src/level.c:40001) is called each frame from src/level.c:24249. It runs only when mp_mode is set, mp_run exists, mode == MP_MODE_KING and the match is not over (40002). It loops k->hull_count edges, and the hull holds at most MP_KING_MAX_POINTS = 12 points (src/mp_king.h:17,41). Lines 40015-40016: `const float mx = (a[0] + b[0]) * 0.5f - cam[0], my = (a[1] + b[1]) * 0.5f - cam[1]; if (mx * fwd_axis[0] + my * fwd_axis[1] < -30.0f) continue;` is a hand-written 2D midpoint and dot product. The neighbouring mp_cloth_draw in the same PR uses shz_vec3_dot (about line 39976), so the hand math here is inconsistent. A SH4ZAM equivalent exists: shz_vec2_dot in ...

### nit-10 `src/level.c:41694` Crouch eye-height lerp by hand

- **Area:** sh4zam / sh4zam. **Check:** CONFIRMED.
- **What:** `standing + crouch*(crouching - standing)` at level.c:41694 (per remote human per tick) and opence_level_tick.inc:92-93 (per throw).
- **Reproduce:** sed -n 41694p src/level.c; sed -n 92,93p src/net/opence_level_tick.inc
- **Fix:** level.c:41694 -> `const float height = shz_lerpf(kind.standing_camera_height, kind.crouching_camera_height, o->motion.crouch);`. Same change at opence_level_tick.inc:63 and :92-93 (`position[2] + shz_lerpf(kind->standing_camera_height, kind->crouching_camera_height, motion->crouch)`) and at opence_level_reports.inc:105. Better still, add one helper, e.g. `static inline float mp_eye_height(const bipmove_kind_t *k, float crouch) { return shz_lerpf(k->standing_camera_height, k->crouching_camera_height, crouch); }`, and call it at all 4 sites.
- **Verifier evidence:** Hand lerp is real and new in this PR. src/level.c:41694 (blame 63a10b158, not in merge base 42c8435a): `const float height = kind.standing_camera_height + o->motion.crouch * (kind.crouching_camera_height - kind.standing_camera_height);`. It sits in mp_level_remote_weapon, which runs per remote human per tick, and it builds in the MP build (DCE_MULTIPLAYER). level.c:156 already includes <sh4zam/shz_sh4zam.h>, and shz_lerpf(float a, float b, float t) is declared in sh4zam/shz_scalar.h:249. The repo already uses that same eye-height lerp: src/collision.c:514 `shz_lerpf(COLL_EYE_STAND, COLL_EYE_CROUCH, crouch)`. So the 'SH4ZAM first' rule is broken, but the result is numerically the same, which ...

### nit-11 `src/level.c:41797` Passenger fire: hand length + divide-by-sqrt normalise

- **Area:** sh4zam / sh4zam. **Check:** CONFIRMED.
- **What:** mp_level_remote_passenger_fire: `l2 = dir[0]*dir[0]+dir[1]*dir[1]+dir[2]*dir[2]; k = 1.0f / shz_sqrtf(l2); for i dir[i]*=k;` (41796-41800). Full fdiv + fsqrt where fsrra fits. Runs per seated guest per tick. DCE host only, no PC determinism.
- **Reproduce:** sed -n 41793,41801p src/level.c
- **Fix:** Smallest change at level.c:41799: `const float k = shz_inv_sqrtf(l2);` (keep the l2 < 1e-6f guard and the loop). Optional, same file: level.c:31265 `const float k = shz_inv_sqrtf(m2);`. No vec3 rewrite needed.
- **Verifier evidence:** Code real at PR head, added by PR (diff line 3372, commit 2cfce3d4). src/level.c:41796-41800: `const float l2 = dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]; if (l2 < 1.0e-6f) return; const float k = 1.0f / shz_sqrtf(l2); for (int i = 0; i < 3; i++) dir[i] *= k;`. Reachable: called at src/level.c:41827 from mp_level_remote_seat for each GP_AI_SEATED guest every tick (MP path, function MP_NV_SMALL = noinline,cold, level.c:1148). Already has zero-length guard (41798), so no NaN/div-zero bug. Already uses SH4ZAM (shz_sqrtf, shz_sincosf), so the "SH4ZAM first" rule is met, only not the best primitive. shz_inv_sqrtf exists and is used in same file (level.c:4647, 14453) and ...

### nit-12 `src/level.c:41837` Seat offer speed2 hand mag-sqr

- **Area:** sh4zam / sh4zam. **Check:** CONFIRMED.
- **What:** `speed2 = a->vel[0]*a->vel[0] + a->vel[1]*a->vel[1] + a->vel[2]*a->vel[2]` only on action press.
- **Reproduce:** sed -n 41837p src/level.c
- **Fix:** src/level.c:41837 -> `const float speed2 = shz_vec3_magnitude_sqr(shz_vec3_init(a->vel[0], a->vel[1], a->vel[2]));` (same form as level.c:30685).
- **Verifier evidence:** PR head src/level.c:41837 says `const float speed2 = a->vel[0]*a->vel[0] + a->vel[1]*a->vel[1] + a->vel[2]*a->vel[2];`. This line is new in the PR: the diff shows it as a `+` line (diff offset 3410). It runs only after `if (!(pressed & NET_INPUT_ACTION)) return 0;` at :41835, so it fires once per action press, not every frame. The result goes into vehicle_examine_player_for(..., speed2, ...) at :41844. The same file already uses the SH4ZAM form for the same job at :30685: `speed2 = shz_vec3_magnitude_sqr(shz_vec3_init(d[0], d[1], d[2])) / (ticks * ticks);`. The base branch has it too at :30171. So the API exists and is already linked in level.c. In this PR head level.c calls ...

### nit-13 `src/level.c:42557` 1 Hz NET diag rows: hand dist-sqr, dot, distance

- **Area:** sh4zam / sh4zam. **Check:** CONFIRMED.
- **What:** 42557 `d2 = vx*vx+vy*vy+vz*vz, dot = vx*fwd[0]+...` and 42577 `shz_sqrtf(x*x+y*y+z*z)`. Cold (once per second), but rule says SH4ZAM first.
- **Reproduce:** sed -n 42557p src/level.c; sed -n 42577p src/level.c
- **Fix:** 42557: `const shz_vec3_t dv = shz_vec3_sub(shz_vec3_init(ba->pos[0], ba->pos[1], ba->pos[2]), shz_vec3_init(cam[0], cam[1], cam[2])); const float d2 = shz_vec3_magnitude_sqr(dv), dot = shz_vec3_dot(dv, shz_vec3_init(fwd_axis[0], fwd_axis[1], fwd_axis[2]));` and keep the `ahead = ...` test as it is. 42577: `dpos = shz_vec3_distance(shz_vec3_init(mine[0], mine[1], mine[2]), shz_vec3_init(claim[0], claim[1], claim[2]));`. Optional, since this is diag code that runs once a second.
- **Verifier evidence:** Both lines are new in this PR (git diff origin/feature/multiplayer...HEAD -- src/level.c shows them as '+' lines, diff lines 3913 and 3933). Both sit in mp_level_net_row(), which returns early unless `mp_mode == 2 && r && r->ready` and then again unless `now - mp_row_ms >= 1000u`, so they run once a second, only in online MP. The finding's 'cold, 1 Hz' claim holds. Line 42557 (inside the per-human loop `for q = 1..humans`): `d2 = vx * vx + vy * vy + vz * vz, dot = vx * fwd_axis[0] + vy * fwd_axis[1] + vz * fwd_axis[2]` is a hand-written dist-sqr and dot. Line 42577: `const float x = mine[0]-claim[0], ...; dpos = shz_sqrtf(x*x + y*y + z*z);` is a hand-written magnitude, with only the sqrt ...

### nit-14 `src/mp_motion.h:92` Direction from sincos built by hand (8 sites)

- **Area:** sh4zam / sh4zam. **Check:** CONFIRMED.
- **What:** `{pitch.cos*yaw.cos, pitch.cos*yaw.sin, pitch.sin}` hand-rolls shz_vec3_from_sincos(azimuth, elevation) (same math, inl.h:495). Also level.c:39644, 41697, 41794 (x30 offset), 41866, 42325; mp_net_vehicles.c:159; opence_level_tick.inc:95.
- **Reproduce:** grep -n "cos \* y.cos\|cos\*y.cos\|cos \* yaw_sc.cos\|pitch.cos \* yaw.cos" src/level.c src/mp_motion.h src/net/mp_net_vehicles.c src/net/opence_level_tick.inc
- **Fix:** mp_motion.h:92: `const shz_vec3_t aim_v = shz_vec3_from_sincos(yaw, pitch);` then pass `aim_v.e` where `aim` goes (lines 96/99), or memcpy into float[3]. Same swap at the other sites (azimuth = yaw sincos, elevation = pitch sincos). level.c:41794: `const shz_vec3_t d = shz_vec3_from_sincos(y, q); float aim[3]; memcpy(aim, shz_vec3_add(shz_vec3_init(seat.muzzle[0],seat.muzzle[1],seat.muzzle[2]), shz_vec3_scale(d, 30.0f)).e, sizeof aim);`. Optional: sweep base sites (26637, 29077, 29087, 32468, 35189, 35268) in a separate cleanup. Output identical, so a10 golden unaffected.
- **Verifier evidence:** Real, nit only. src/mp_motion.h:92 (file new in PR, +144) `const float aim[3] = {pitch.cos * yaw.cos, pitch.cos * yaw.sin, pitch.sin};` where yaw/pitch are already shz_sincos_t (lines 80-81). SH4ZAM v0.10.0 has same math: sh4zam/inline/shz_vector.inl.h:495 `shz_vec3_from_sincos(shz_sincos_t azimuth, shz_sincos_t elevation) { return shz_vec3_init(azimuth.cos * elevation.cos, azimuth.sin * elevation.cos, elevation.sin); }`, and shz_vec3_t has `float e[3]` (shz_vector.h:62). PR worktree has no third_party/sh4zam checkout (untracked; Makefile:13 SH4ZAM ?= third_party/sh4zam), so I read the header from sibling copy pr55_elf_base/third_party/sh4zam. All cited extra sites present and PR-added (git ...

### nit-15 `src/mp_net_vehicles.h:30` Heat pack float clamp by ternary

- **Area:** sh4zam / sh4zam. **Check:** CONFIRMED.
- **What:** `h = heat < 0 ? 0 : heat > 1 ? 1 : heat` hand clamp. Wire quant DCE-to-DCE; shz_clampf is exact min/max, so swap is bit-safe.
- **Reproduce:** sed -n 30p src/mp_net_vehicles.h
- **Fix:** src/mp_net_vehicles.h:30 -> `const float h = shz_clampf(heat, 0.0f, 1.0f);` (shz already included through mp_authority.h -> mp_snapshot.h -> net_snap.h; for a self-contained header, optional `#include "sh4zam/shz_sh4zam.h"` next to line 11).
- **Verifier evidence:** Line is real and new in PR (header +121, all new). src/mp_net_vehicles.h:30 `const float h = heat < 0.0f ? 0.0f : heat > 1.0f ? 1.0f : heat;` is a hand clamp inside mp_nv_heat_pack. Code reached: only caller is src/level.c:40716 `d->charge_ticks = mp_nv_heat_pack(w->heat, w->overheated);` (guest-at-gun SNAP section). SH4ZAM already in scope at line 30, no new include needed: mp_net_vehicles.h:10 includes mp_authority.h -> :13 mp_snapshot.h -> :9 net_snap.h -> :33 "sh4zam/shz_sh4zam.h" (mp_authority.h:256 re-include of mp_net_vehicles.h is guarded, so it is skipped). The host test (tests/test_mp_net_vehicles.py:19 passes -I{SH4ZAM}/include) gets it too, and the same TU already calls ...

### nit-16 `src/mp_prediction.h:91` RTT smoothing lerp by hand (2 sites)

- **Area:** sh4zam / sh4zam. **Check:** CONFIRMED.
- **What:** `p->round_trip += ((float)age - p->round_trip) * 0.125f` (mp_prediction.h:91) and `s->round_trip + (age - s->round_trip)/8.0f` (opence_prediction.c:65, also a divide).
- **Reproduce:** sed -n 91p src/mp_prediction.h; sed -n 65p src/net/opence_prediction.c
- **Fix:** At src/mp_prediction.h:91, use `else p->round_trip = shz_lerpf(p->round_trip, (float)age, 0.125f);`. At src/net/opence_prediction.c:65, use `s->round_trip = s->round_trip <= 0 ? age : shz_lerpf(s->round_trip, age, 0.125f);`. Memory cost is 0 KB RAM, 0 KB VRAM and 0 KB AICA. Keep these changes out of the campaign path: they touch only the MP-only objects and the level.c MP block.
- **Verifier evidence:** Both sites are in the PR head and both get compiled. src/mp_prediction.h:91 reads `else p->round_trip += ((float)age - p->round_trip) * 0.125f;`. That header already uses SH4ZAM nearby (shz_vec3_dot at line 82, shz_fabsf at line 83, shz_vec3_sub at line 86), and src/level.c:1057 includes it. src/net/opence_prediction.c:65 reads `s->round_trip=s->round_trip<=0 ? age : s->round_trip+(age-s->round_trip)/8.0f;`. That file includes <sh4zam/shz_sh4zam.h> (line 4) and is built for MP (mk/mp.mk:61, build/mp/opence_prediction.o). shz_lerpf already exists and is used in the repo (src/actor_tint.h:53-56, 104). docs/archive/build/SH4ZAM_REVIEW.md:9 says it expands to `t * (b - a) + a`, so both lines ...

### nit-17 `src/net/opence_level_tick.inc:218` Native local yaw never wrapped

- **Area:** sh4zam / sh4zam. **Check:** CONFIRMED.
- **What:** `yaw += ...` with no wrap (pitch is clamped at 222). Campaign has same pre-existing pattern (level.c:31218, 34080). Unbounded float yaw slowly loses precision; shz_sincosf converts radians to fixed angle.
- **Reproduce:** sed -n 218,222p src/net/opence_level_tick.inc
- **Fix:** After line 222 in src/net/opence_level_tick.inc, add a wrap that matches OpenCE's [0,2pi) range (player_control.c:1043-1045): `yaw=shz_wrapf(yaw,0.0f,6.28318530718f);` (shz_wrapf is already used at src/gallery_ui.h:479). This changes the f32 yaw sent at opence_distributed.c:653, but the angle is equivalent, and the host check at player_queues_new.c:1085 is finite-only, so it still passes. Do not say "wire stays same".
- **Verifier evidence:** Confirmed. Real code but very small impact. Finding's fix text has wrong facts. - opence_level_tick.inc:218-222: `yaw+=aim_look_rate(...)...-controls.mouse_look[0]*MOUSE_RADIANS_PER_PIXEL*...;` then only `pitch=shz_clampf(pitch,-1.4922565f,1.4922565f);`. No wrap on yaw. - Nothing downstream wraps it either. Line 247 passes `.yaw=yaw` into opence_control_sample. opence_control.c:32 checks only finite_value, and :58 does `a->yaw=v->yaw`. The value comes back through opence_control_action, mp_native_action (:7) and mp_native_move (:58 `yaw=action->yaw`), so the global yaw keeps growing for the whole match. - Wire path: opence_distributed.c:646 checks only finite32(v->yaw), and :653 sends ...

### nit-18 `src/net/opence_prediction.c:69` Prediction error: hand mag-sqr, inconsistent with line 77

- **Area:** sh4zam / sh4zam. **Check:** CONFIRMED.
- **What:** 68 `e0*e0+e1*e1 <= 9.0f` and 69 `e0*e0+e1*e1+e2*e2 > 9.0f` hand; line 77 same test via shz_vec3_dot. Also 22/26 `shz_divf(1, shz_sqrtf(x))` normalise.
- **Reproduce:** sed -n 66,77p src/net/opence_prediction.c
- **Fix:** Smallest change. Line 66: `shz_vec3_t err=shz_vec3_sub(shz_vec3_init(u->position[0],u->position[1],u->position[2]),shz_vec3_init(e->position[0],e->position[1],e->position[2]));`. Line 68: use `shz_vec2_magnitude_sqr(err.xy)<=9.0f`, and when the elevator test passes set err.z=0. Line 69: use `shz_vec3_magnitude_sqr(err)`. Line 70: build pose.position from current+err. Line 77: shz_vec3_magnitude_sqr(error) instead of dot(error,error), for consistency. Line 22: `f=shz_vec3_scale(f,shz_inv_sqrtf(shz_vec3_dot(f,f)))`, or keep shz_divf(1,fl) because fl is needed for the range check. Line 26: `up=shz_vec3_normalize(up);`. Another option: drop line 69, because line 77 already gives the same result ...
- **Verifier evidence:** Finding is real. It is style/consistency only, no behaviour bug. File compiles only in the MP build (mk/mp.mk:61 `MP_ONLY_OBJS += ... build/mp/opence_prediction.o`), and the file includes <sh4zam/shz_sh4zam.h> (line 4). Hand math in the PR head file: line 66 `float error[3];for(...)error[i]=u->position[i]-e->position[i];`, line 68 `error[0]*error[0]+error[1]*error[1]<=9.0f`, line 69 `if(!(error[0]*error[0]+error[1]*error[1]+error[2]*error[2]>9.0f))return 0;`. The same test at line 77 uses SH4ZAM: `if(!(shz_vec3_dot(error,error)>9.0f))return 0;`. Normalise by hand: line 22 `f=shz_vec3_scale(f,shz_divf(1,fl));` and line 26 `up=shz_vec3_scale(up,shz_divf(1,shz_sqrtf(shz_vec3_dot(up,up))));`. ...

### nit-19 `.github/workflows/chupathingy-runtime-recover.yml:10` Spike-only workflows that self-commit and push get merged into feature/multiplayer as dead CI

- **Area:** supply / ci-hygiene. **Check:** CONFIRMED.
- **What:** Four workflows trigger only on feature/chupathingy-crossplay-spike. Two of them write to the repo. runtime-recover sets permissions: contents: write for the whole workflow (line 10), keeps the default persisted checkout credentials, runs repo Python with --apply (line 42) and host tests, then git push. docs-handover runs on a job with contents: write and pushes, applying docs/archive/multiplayer/checkpoints/public-catalog-design-handover.patch.gz. After this merge they never fire on the target branches; they only add a bot-commit path, and the .gz blob they need is skipped by test_no_local_paths (binary). Its content is clean. Actions are SHA-pinned and the triggers are push/workflow_dispatch only, with no pull_request_target, so nothing is exploitable now. runtime-recover also has no github.repository guard (docs-handover has one).
- **Reproduce:** grep -n 'branches:\|contents: write\|git push' .github/workflows/chupathingy-*.yml
- **Fix:** Before merge, drop .github/workflows/chupathingy-runtime-recover.yml, .github/workflows/chupathingy-docs-handover.yml and docs/archive/multiplayer/checkpoints/public-catalog-design-handover.patch.gz. The one-shot jobs are done and the receipt already makes recover a no-op. If they stay: move `contents: write` to job level in runtime-recover, add `github.repository == 'lamb2k/dc-halo' &&` to line 17, and put `persist-credentials: false` on checkouts that do not push. poc and sh4-smoke are read-only with persist-credentials: false and can stay.
- **Verifier evidence:** Defect real, verified in code. All four workflows are new; base origin/feature/multiplayer has 0 files under .github. runtime-recover.yml:4 `branches: [feature/chupathingy-crossplay-spike]`. :10-11 `permissions:` / `contents: write` set for whole workflow. :17 job guard only `if: github.ref == 'refs/heads/feature/chupathingy-crossplay-spike'`, no github.repository check. :21-23 checkout has no `persist-credentials: false`, so default token stays in config. :42 `recover_chupathingy_runtime.py --apply`, :64 `git push origin HEAD:refs/heads/feature/chupathingy-crossplay-spike`. docs-handover.yml:12-13 workflow `contents: read`, :21 guard `github.repository == 'lamb2k/dc-halo' && github.ref == ...

### nit-20 `tools/browser-test/public/browser-ethernet.mjs:1` GPL-2.0-or-later production adapter sits outside the GPL folder with no SPDX line

- **Area:** supply / licence-labelling. **Check:** CONFIRMED.
- **What:** core-patches/NOTICE.md says public/browser-ethernet.mjs is the production copy of the adapter, under GPL-2.0-or-later. It also says core-patches/LICENSE governs only that folder. The public/ file has no licence header, so under the repository root it reads as MIT.
- **Reproduce:** head -1 tools/browser-test/public/browser-ethernet.mjs -> '// Bounded guest Ethernet transport...'
- **Fix:** 1. Put `// SPDX-License-Identifier: GPL-2.0-or-later` above the current first line of tools/browser-test/public/browser-ethernet.mjs (that also adds one to the copy in core-patches/adapter/). 2. At docs/multiplayer/CROSSPLAY_LICENCES.md:43, add `tools/browser-test/public/browser-ethernet.mjs` to the "Browser core patches" row, or give it its own row. Coverage: - Read fully: core-patches/NOTICE.md, the head of public/browser-ethernet.mjs, and the body diff against the adapter copy. - Read partly: CROSSPLAY_LICENCES.md (licence grep), README.md:78-86, root LICENSE head. - Skipped: the rest of tools/browser-test.
- **Verifier evidence:** Confirmed by reading the files. The PR adds this file new (+74 lines). Line 1 is `// Bounded guest Ethernet transport. Connectivity is not game admission.`. No SPDX line or licence header, and `grep -rln SPDX tools/browser-test` finds nothing. 1. tools/browser-test/core-patches/NOTICE.md:8 says the adapter is GPL-2.0-or-later and that `tools/browser-test/public/browser-ethernet.mjs` is the production copy under the same terms. 2. NOTICE.md:9 says `LICENSE` in this folder governs this folder, and that the repository's MIT licence does not apply to these files. That covers only core-patches/. The public/ file sits outside it. 3. Root LICENSE line 1 is `MIT License`. 4. README.md:78: "The ...

### nit-21 `tools/kos-patches/cdrom-dma-done.patch:29` Patch comment says the counters show on the crash screen; nothing in this repo reads them

- **Area:** supply / docs. **Check:** CONFIRMED.
- **What:** re4dc_cdrom_stale_done and re4dc_cdrom_early_done are said to be 'shown on the crash screen'. That is true in the RE4 port the patch came from, not here: no src file references them, so the evidence the comment promises is not available.
- **Reproduce:** grep -rn 're4dc_cdrom_stale_done\|re4dc_cdrom_early_done' src -> no hits
- **Fix:** Smallest change: in patch line 29, replace "Both counters are shown on the crash screen." with "Both counters are read only with a debugger (not shown in this port)." Alternative if the counters are wanted as evidence: add `extern unsigned re4dc_cdrom_stale_done, re4dc_cdrom_early_done;` in the MP disc-error path and print both once in its existing one-shot error row, under #ifdef DCE_MULTIPLAYER, with no per-frame output.
- **Verifier evidence:** Finding holds. Patch line 29: "+ re4dc_cdrom_early_done). Both counters are shown on the crash screen. */". Line 30 defines them: "+unsigned re4dc_cdrom_stale_done, re4dc_cdrom_early_done;". Lines 35 and 46 bump them. `git grep -n "re4dc_cdrom\|stale_done\|early_done" HEAD` over the whole PR head hits only three things: the patch itself (lines 27, 29, 30, 35, 46), and tools/kos-patches/qa_dma_row.py:11. That qa_dma_row.py line only re-declares the counters if they are missing. It never prints them: its QADMA printf prints the qadbg_* counters, not re4dc_*. The file also says "EVIDENCE ONLY, never linked into a shipped image" (line 1). Nothing in src/, mk/ or tests declares `extern unsigned ...

### nit-22 `docs/multiplayer/CROSSPLAY_LICENCES.md:47` KCP said to be 'copied unchanged' but has two local edits

- **Area:** tunnel-tls / docs-provenance. **Check:** CONFIRMED.
- **What:** Vendored third_party/kcp matches OpenCE pin port/third_party/kcp (upstream skywind3000/kcp b1a7a2101dcb, after 2.1.1) except for two edits. ikcp.c:559-562 adds an RTT clamp (`if (rtt > IKCP_RTO_MAX) rtt = IKCP_RTO_MAX;`). ikcp.h:154 IOFFSETOF now uses offsetof. The licence list says 'copied unchanged', and there is no README in third_party/kcp. The clamp itself is a sound hardening.
- **Reproduce:** git -C <OpenCE 899219cc clone> show 899219cc:port/third_party/kcp/ikcp.c | diff --strip-trailing-cr - third_party/kcp/ikcp.c -> one hunk at 558a559,562; same for ikcp.h -> line 154
- **Fix:** At CROSSPLAY_LICENCES.md:47, change the text to: "KCP from ChupathingyCE `a693af69` (same as OpenCE `port/third_party/kcp`), two local changes: RTT clamp to IKCP_RTO_MAX in ikcp.c (ACK echo time is peer-set), IOFFSETOF via offsetof in ikcp.h". Optionally add a short third_party/kcp/README naming the upstream and listing the two edits.
- **Verifier evidence:** Finding CONFIRMED. CROSSPLAY_LICENCES.md:47 says: "| `third_party/kcp/` | KCP copied unchanged from ChupathingyCE `a693af69` | MIT notice kept in `third_party/kcp/LICENSE` | Keep the notice |". Diff against OpenCE pin (`git -C <OpenCE 899219cc clone> show 899219cc:port/third_party/kcp/ikcp.c | diff --strip-trailing-cr - third_party/kcp/ikcp.c`) gives exactly two hunks. (1) ikcp.c `558a559,562` adds a comment block that starts "(port: the time an ACK echoes is the peer's to set..." and then `if (rtt > IKCP_RTO_MAX) rtt = IKCP_RTO_MAX;` at ikcp.c:562. (2) ikcp.h:154 changes `((size_t) &((TYPE *)0)->MEMBER)` to `#define IOFFSETOF(TYPE, MEMBER) offsetof(TYPE, MEMBER)`. Commit a693af69 is not in <OpenCE 899219cc clone>, ...

### nit-23 `mk/chupathingy.mk:1` mk/chupathingy.mk is never included

- **Area:** tunnel-tls / build. **Check:** CONFIRMED.
- **What:** No Makefile or mk/*.mk includes mk/chupathingy.mk (grep finds only the file itself). Its chupathingy_flow.o rule and its second MP_CHUPATHINGY validation and stamp are dead. chupathingy_flow.c is built only by tests and tools/net/build_chupathingy_poc.py. The live option checks are in mk/mp.mk:23-37.
- **Reproduce:** grep -rn "chupathingy.mk" Makefile mk/ -> no hits
- **Fix:** Pick one. (a) Delete mk/chupathingy.mk and drop the synthetic-include tests in tests/test_chupathingy_flow.py (lines ~33-50) in the same change. (b) Keep it as host-POC-only and put one comment at line 1 saying it is not included by mk/mp.mk and is only exercised by tests/test_chupathingy_flow.py. If the MP_CHUPATHINGY option stamp was wanted, move the CHUPA_OPTION_STAMP rule (lines 22-28) into mk/mp.mk so that flipping MP_CHUPATHINGY rebuilds the build/mp objects.
- **Verifier evidence:** Real build never include mk/chupathingy.mk. Only include lines in build files at HEAD: Makefile:239 `-include tools/sh4zam_lib.mk`, Makefile:240 `-include mk/mp.mk`, mk/mp.mk:87 `include mk/directory.mk`, and .d includes (Makefile:232, mk/mp.mk:256, mk/directory.mk:50). `git grep "chupathingy\.mk" HEAD` give only one other hit: tests/test_chupathingy_flow.py:38, which write a synthetic makefile `'include '+str(ROOT/'mk/chupathingy.mk')` to dry-run that file alone. So finding text "grep finds only the file itself" is a bit wrong (test also include it), but the defect holds: in `make mp-elf`, mk/chupathingy.mk:10-20 (MP_FLAGS += -DDCE_CHUPATHINGY=1, MP_ONLY_OBJS += ...

## Additional findings from the test runs (reproduced)

### S3-33 `.github/workflows/chupathingy-poc.yml:53` CI make fixture lacks `cdrom.c`, so both makefile test modules fail in the PR's own CI step

- **Area:** tests / CI. **Check:** reproduced (Linux, WSL Debian).
- **What:** The step creates `$RUNNER_TEMP/kos-make-fixture/kernel/net/net_tcp.c` only. `mk/mp.mk:212` now also copies `$(KOS_BASE)/kernel/arch/dreamcast/hardware/cdrom.c` to build `build/mp/kos_cdrom.c` (F-MP-DMA-STUCK). So `make -n -B ... mp-elf` stops with "No rule to make target .../kernel/arch/dreamcast/hardware/cdrom.c", and every test in `tests.test_chupathingy_makefile` and `tests.test_mp_makefile` that dry-runs the MP link fails.
- **Reproduce:** Run the workflow's fixture lines, then `KOS_BASE=<fixture> python -m unittest tests.test_chupathingy_makefile tests.test_mp_makefile`. 9 FAIL with that make error. Add `mkdir -p <fixture>/kernel/arch/dreamcast/hardware && touch <fixture>/kernel/arch/dreamcast/hardware/cdrom.c`. Result: `Ran 13 tests ... OK`.
- **Fix:** Add the `cdrom.c` stub line to the fixture step in `chupathingy-poc.yml` (and to any doc that describes the fixture). Or have the tests build the fixture themselves, so CI and local runs agree.

### nit-24 `tests/test_opence_lobby.py:140` native lobby harness crashes on a Windows host

- **Area:** tests portability. **Check:** reproduced.
- **What:** With MinGW gcc 16 on Windows, `test_private_probe_*` exits 0xC0000005 in strict and fast modes, and `test_actual_menu_lifecycle_and_no_game_readiness` reports `FAIL 81: r>=0 && used` (plus 171-173). The same module is 7/7 OK on Linux under ASan/UBSan, so this is a host portability issue (likely `long`/ABI or socket shims), not a parser bug. The project's own test host is Windows.
- **Fix:** Skip these on `os.name == "nt"` with a reason, or fix the shim, so a Windows run is not red for host reasons.

## Refuted on verification (not counted)

| Area | Location | Claim | Why refuted |
|---|---|---|---|
| supply | `tools/kos-patches/cdrom-dma-done.patch:75` | Timeout path releases the G1 ATA semaphore before cdrom_abort_cmd, so another thread can take it in ... | Patch line 75 does release _g1_ata_sem before cdrom_abort_cmd(1000, true), so a window exists in principle. In this build nothing can use it. Checked against the KOS tree that mk/mp.mk:212-216 patches (KOS_BASE from config.local, ... |
| engine-level | `src/level.c:43560` | Verbose MP diag hooks installed for good, never removed; every MP image carry them | Finding REFUTED. Main premise false: hooks not in every MP image, only SERIAL_VERBOSE=1 test images. Gating: - src/level.c:43559 `#if SERIAL_VERBOSE` wraps all four hooks (43560 irq_set_handler DMTE0, 43562-43564 heartbeat thd_create_ex, ... |
| engine-level | `src/level.c:39449` | mp_dmte0_diag handler on DMTE0 may steal KOS PVR/g2 DMA completion | Finding say KOS maybe own DMTE0 handler. KOS on disk say no. KOS source used (config.local KOS_BASE = third_party/KallistiOS; PR not touch KOS, diff --stat no KallistiOS path). KOS include/arch/dmac.h:51 `DMA_CHANNEL_0, /**< Channel #0: On ... |
| sh4zam | `src/gameplay.c:4766` | libm fmaxf in per-tick per-actor loop (guest + native tick) | The six calls are there in the head: 4720 `g->player.damage_flash=fmaxf(0.0f,g->player.damage_flash-GP_STEP);`, 4725/4726 (gameplay_update_native_tick), 4761/4766/4767 (gameplay_update_guest). The S2 claim still fails on three points. (1) ... |
| sh4zam | `src/mp_prediction_host.h:65` | Host prediction bound: shz_sqrtf(a*a+b*b) and sqrt(mag_sqr) by hand | Code already SH4ZAM. Fix change nothing in output. SH4ZAM v0.10 (Makefile:237 "SH4ZAM v0.10.0"; local third_party/sh4zam include/sh4zam/shz_version.h MINOR 10): - shz_vector.inl.h:181 `float shz_vec3_magnitude(shz_vec3_t vec) { return ... |
| sh4zam | `src/level.c:43099` | Native player apply: pitch from hand 2D magnitude | Code is real but there is no defect. pr55 src/level.c:43099 (POC branch, fresh pose), 43107 (#else baseline branch) and 43129 (POC remote actor) all have ... |
| sh4zam | `src/net/opence_hit.c:120` | Hit ray unit check: hand mag-sqr | Hand mag-sqr real at src/net/opence_hit.c:120-122 (`const float d2=v->direction[0]*v->direction[0]+...; if (d2<0.99f // d2>1.01f) return GP_HIT_NATIVE_DROPPED;`), inside opence_hit_observe (line 80). But "DC local, per hit report" claim ... |
