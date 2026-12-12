# Work queue (Lead, 2026-12-03)

**NO BUILD until everything in this queue is done and she says go (2026-12-03: "Don't build anything until everything is done"). Batches below are review/commit batches; the image build 1.4 waits.** Commits on staging continue as each item passes Parity.

One ordered queue. Lead owns it. Sessions work ONLY the item they own, in order. New report = GitHub issue + a row at the bottom + one line to her; no dispatch unless S1 or it blocks the current batch. Release 2026-12-22, freeze 15 Dec, RC hardware 16-20 Dec.

## Batch 1: MP image b33 (MP-only, PARITYTEST). Her top priority.

| # | Owner | Item | State | Gate |
|---|---|---|---|---|
| 1.1 | Senior | MP_CRUMB no-op in opence_level_tick.inc, Parity notes (menu_room_copy bound, comments, room-name failed state), size lines on the final tree, test_opence_level_tick | BACK, fixing | Parity PASS |
| 1.2 | Junior | D1/D4/ADVERT: POC timeout test, mk/mp.mk pin, XPROUTE casts, counter test; RESTORE the held L8 lang rows + 7 translations + 3 notes from the scratch hold folder (no patch left out; b33 does the full MP rebake); L8 row to the tree; measure Cortana's hunks alone (campaign gate) | fixing | Parity PASS |
| 1.3 | Cortana | #496 calm + rows, #497 z + azimuth, BEST 3 gone, b40 dot3 azimuth: shares level.c with 1.1, so Parity reviews it in the same batch | Parity workflow running | Parity PASS, campaign net <= 0 |
| 1.4 | Lead | commit by file list (Senior list + join_reasons.h, menu_room.h, tests), targeted tests, HALO_BUILD 33, recycle assets_build/disc_mp, build MP-only b33-mp0.77-PARITYTEST, BUILDS row, push to staging only on design rule | waits 1.1-1.3 | all PASS |
| 1.5 | her | boot b33 on console + Flycast (two Flycasts: DCNet ON in both, LOCAL (LAN) host and join), send logs | owed | |

## Batch 2: MP lobby round: DONE and committed bf72ca1e (Parity PASS). Left: Delta rows beyond L1/L2/L9 (Delta Peer post-release)

2.1 Senior: C7 GAME STARTS IN n countdown (clear on BEGIN); C10/L7 no auto START SOONER, none on dedicated; details-pane tag line; D1 menu_net callers; L8 rejection status (code only).
2.2 Senior: #494 fix 3 (reset ceiling/prof statics at match start, FRAMESUM underflow prof_gp_tick_last), fix 4 (once-per-event rows), hang diagnosis from b33 logs.
2.3 Junior: C8 scripted dedicated lobby test, remaining lane items, #496 log checks.
2.4 Parity: review each, in order. Lead: build b34 MP-only.
2.5 Rest of the Delta rows (plan in the net489 scratch folder); Delta Peer after release (needs Chupathingy answers: platform number, joins_locked/ping fields: her action).

## Batch 3: graphics fixes (one campaign image, after batch 2 is in or in parallel by other sessions only if Parity has no MP review waiting)

3.1 Senior: #498 The Library floor torch-light layer (opaque + normal map only, min piece size = a50/b40, +campaign net <= 0). Waiting on his answer about how a50/b40 were treated.
3.2 Cortana: look check of the lit floor, #496/#497 follow-up from her logs.
3.3 Boot checks owed to her: b31/b32 items in BUILDS rows.

## Batch 4: releases

4.1 MP tester release: `-Content both -Tester` (campaign rebakes once).
4.2 RC images 16-20 Dec, final 21 Dec. Full suite before each.

## Parked
C3 variant name, Delta Peer, Gouache/Cortana design checks (skipped for MP fixes), per-map lang digest for bake_reuse. A7 pings before joining (Lead 2026-12-03: post-release; 3 d, +2.5 KB text, +512 B heap, anchors host unverified, a ping column is a new look that needs her say before the 15 Dec freeze).

## Her open items
A 21 KB stray file named null in the dev root (outside the repo): recycle yes/no. Flycast DCNet off + LAN IP test.

## Added after the queue was made

- 3.4 (#496 related, S2): The Library campaign freeze 30-60 s with ONE Flycast open (her report 2026-12-03). Cause unknown; ruled out: two Flycast copies, game-loop frame (no Hitch row). Evidence comes with the image (t N ms column, hang watch). Owner Cortana, Senior reviews the blocking-disc-read side.
- 3.5 (S3, Midship): energy bridge to the top of the chandelier looks missing (hardware report 2026-12-03). Scholar found it (#499): plain Midship staged, platform crate + mid_pillar missing, crate collision skipped; fix = stage --objects variant + multi-node collision, +~156 KB MP resident (needs Parity number + ). Senior, after batch 2.
- Parked (her item): New Mombasa map LOD / perf / removal work. She will bring the list herself later; nothing to do until then. Read docs/plans/PERF_PLAN.md first when it starts.
- 3.6 (#499, 2026-12-03: "We cannot have invisible/unsounded lifts"): Midship gravity lifts need a visible effect AND a sound. Scholar researches canon + the cheapest resident reuse (read-only, now); Senior codes after batch 2 with numbers (KB RAM/VRAM/audio chip; reuse a resident asset, no new load), Parity reviews. Folds into 3.5 (platform crate / pillars).
- 3.6 PLAN (Scholar research 2026-12-03, Lead call): look = blue-white pad glow + 2-3 stacked additive halos on the beam column (shield-charge rings + soft flares, draw_lift_halos pattern, level.c:~23472); sound = resident plasma_projectile loop (13,153 B, 0 new) pitched down ~0.6-0.7, volume by distance, entry cue teleporter_activate (7,536 B). No new load. Senior codes after batch 2 with fill/ms numbers, Parity reviews. The staged --objects route (new mesh + shaders) stays the alternative for the platform crate (3.5) only.
- 3.7 Goal cues (Scholar research 2026-12-03, all sprites/sounds already resident on hangemhigh + bloodgulch, 0 KB new): waypoints per OpenCE (hud_waypoints sprite, ONE blue colour, size 0.5-1.5 by distance within 15 wu, distance text on screen only, per-mode visibility: CTF flag to the other team, ball to all but holder, crown to players off the hill, race next flag), radar blips (custom blue pulsing 1.0-1.67 over 2 s), kill announcer (double/triple/killtacular/killing_spree/running_riot sounds resident, ~34.7 KB). Owner: next free coder (Junior after the Midship crate, then Senior); each with numbers + Parity. Conflict to resolve first (Parity, now): MP_MODE_ASSETS.md says red/blue nav icons, OpenCE draws only blue: check level.c:~52848 and decide departure or fix.
  3.7 decision (Lead): match OpenCE, blue sprite, no departure; owner Senior (F15.mode9 draw) after #498; Junior takes radar blips + announcer after the Midship crate.
- 3.7 status (2026-12-03): goal waypoints coded (Cortana), Parity CONDITION (release-build bytes by Junior, LOS ADAPT wording, sprite residency at boot). Radar goal blips: skipped, OPEN in F15.mode9 (OpenCE draws them only with a motion tracker; MP has no tracker panel; retail never shows them). Announcer kill sounds: queued with Junior.
- 4.1a (Parity audit, tester release path BACK): Junior fixes build-game.ps1 (TEMP/TMP, CDI_OUT guard, clean-tree gate, build-number row check, direct make disc / env switch refusal) and preflight (profile_problems wired, torch_bump.py stale input, real torch check, MP preflight, campaign half presence). Gate for 4.1.
- 4.1b (Parity audit, batches ff0b5307/bf72ca1e): Lead fixed the scratch path in EXECUTIVEACTIONS.md; AGENTS.md test-scope line is her instruction (2026-12-03: "Do not run the full suite anymore unless we have to - new rule"). Senior: C14 source + alignment/KOS line, missing review lines in rows, departure rows (BEST 3, DF_BACKOFF/LOAD_GRACE, C7 timing), F-MP-LOBBY-ROOM scope.
- 3.8 Kill announcer (Junior numbers 2026-12-03): OpenCE announces in ALL MP types (game_engine.c:5298-5330, queue game_engine_multiplayer_sounds.c:174-266). Lead call: NO plan change, NO extra pin (+33.9 KB AICA for no certain gain: rows 14-18 already load late in every non-Slayer type and stay silent only if AICA has no room; every map has >= 270 KB free by plan). Boot check for verification: kill streak lines heard in CTF / King / Oddball / Race, no "SFX block ... NOT loaded" for rows 14-18. Gaps found, one Senior row after #498, all sounds already resident: (1) Slayer start (rows 21/35) and game over (row 1) have no play site outside King/CTF/Oddball (OpenCE game_engine_slayer.c:246-253, game_engine.c:5855), (2) MP_SOUND_SPOKEN misses 26/28/30/42 so timer/hill calls can cut a queued line, (3) queue entry length uses the first permutation, OpenCE the longest. Do not copy the OpenCE short-overflow quirk (last_kill_time after ~18 min).
- Boot checklist for verification (everything owed, by image type): [QUEUE_BOOT_CHECKLIST.md](QUEUE_BOOT_CHECKLIST.md). Release-path audit 4.1a/TC-1/PF-7/PF-3 committed (Parity PASS); PF-14 and PF-8 stay review-only.
- 4.3 Release scope for multiplayer (Senior's list 2026-12-03, Lead call): everything join / list / lobby / leave / start / game over is CODED (need hardware boot) or DONE. Two OPEN items wait for hardware logs, no code before: D4 (v44 route stays REACHING, fix after the XPROUTE counters from a boot) and C8/L4 (lone console on a dedicated v41 server; fallback ship the C7 countdown display only). Post-release, told to her: DC hosts PC players through Delta (#488, 60-100 h), modem 4-player host notice, A1 HTTPS list, C13 stay for next game, E3 mods/badge/chat, A8 DC announce; A4 joins_locked accepted as is (L8 refusal text explains it). DMTE0 ISR cost needs hardware: first serial log from her.
- 3.9 (hardware report 2026-12-04, S3, #505): the Jump Pack HEARTBEAT RUMBLE (F-RUMBLE-HEARTBEAT, level.c:2026) runs in the first a10 cutscene (a10x10) because Chief has no shields there; no heartbeat outside gameplay. Owner Senior after #504, Parity checks the OpenCE gate (cutscene / control), bytes ~0. Lands in the next campaign image if before the freeze.
- 3.10 (2026-12-04, #506, EXP feature): the fishing rod must work from ANY port when FISHING ROD (EXP) is ON. Today the first controller on A-D wins (controls_dc.c:108, level.c:44370), so a rod on B behind a pad on A is never read. Owner Senior (scan all ports for a rod by name when rod_on, menus too), Parity reviews (OFF byte-identical, alignment/KOS lines, rows), boot owed with her rod. Lands before the 15 Dec freeze or waits.
- 3.11 (2026-12-04, SCOPE only): Firefight over the network the way DC non-crossplay MP hosting works (DCE-only, host + joins, no Delta/OpenCE). Scope: Junior's ff_net_scope.md (scratch, not in the repo; agent-speed estimates, hardware boots and builds counted apart).: no disc swap to play online; solo Firefight / OUTPOST stay on discs 1 and 2 (they are one mode, OUTPOST contract levels are about 530 MB and cannot move); network Firefight goes on disc 3 (MP ELF) with its own host-map copy (about +60 MB). Open for verification: which arenas online v1 (free-play hosts c40/d40/b30 only, not the 27 contracts), the eight game-rule questions in section 6. Cheapest first step: S0 measurement image (Firefight inside the MP ELF, test image only, heap >= 2 MB / UPFAIL 0 / VRAM). After the current fixes; nothing before .
- 3.12 (2026-12-04, #431 / #418 / #420): DONE: the Japanese and Greek garbling is resolved, and both are on in every image since 2026-12-11 (F-LANG-OFF). It was: Unicode text showed garbled, the non-Unicode versions showed nothing in the game. Step 1 Scholar (read-only research and history, what garbles and why); step 2 Senior / Junior fix plan with bytes and a font pak check; Parity reviews; hardware boot on Flycast and hardware. Before the 15 Dec freeze only if the plan is small.
