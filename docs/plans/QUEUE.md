# Work queue (Lead, 2026-12-03)

**NO BUILD until everything in this queue is done and she says go (her order 2026-12-03: "Don't build anything until everything is done"). Batches below are review/commit batches; the image build 1.4 waits.** Commits on staging continue as each item passes Parity.

One ordered queue. Lead owns it. Sessions work ONLY the item they own, in order. New report = GitHub issue + a row at the bottom + one line to her; no dispatch unless S1 or it blocks the current batch. Release 2026-12-22, freeze 15 Dec, RC hardware 16-20 Dec.

## Batch 1: MP image b33 (MP-only, PARITYTEST). Her top priority.

| # | Owner | Item | State | Gate |
|---|---|---|---|---|
| 1.1 | Senior | MP_CRUMB no-op in opence_level_tick.inc, Parity notes (menu_room_copy bound, comments, room-name failed state), size lines on the final tree, test_opence_level_tick | BACK, fixing | Parity PASS |
| 1.2 | Junior | D1/D4/ADVERT: POC timeout test, mk/mp.mk pin, XPROUTE casts, counter test; RESTORE the held L8 lang rows + 7 translations + 3 notes from J:\dceuild\junior\l8_hold (her order: no patch left out; b33 does the full MP rebake); L8 row to the tree; measure Cortana's hunks alone (campaign gate) | fixing | Parity PASS |
| 1.3 | Cortana | #496 calm + rows, #497 z + azimuth, BEST 3 gone, b40 dot3 azimuth: shares level.c with 1.1, so Parity reviews it in the same batch | Parity workflow running | Parity PASS, campaign net <= 0 |
| 1.4 | Lead | commit by file list (Senior list + join_reasons.h, menu_room.h, tests), targeted tests, HALO_BUILD 33, recycle assets_build/disc_mp, build MP-only b33-mp0.77-PARITYTEST, BUILDS row, push to staging only on her order | waits 1.1-1.3 | all PASS |
| 1.5 | her | boot b33 on console + Flycast (DCNet off both, join by LAN IP:5150), send logs | owed | |

## Batch 2: MP lobby round (after b33 is built, before the Dec 15 freeze)

2.1 Senior: C7 GAME STARTS IN n countdown (clear on BEGIN); C10/L7 no auto START SOONER, none on dedicated; details-pane tag line; D1 menu_net callers; L8 rejection status (code only).
2.2 Senior: #494 fix 3 (reset ceiling/prof statics at match start, FRAMESUM underflow prof_gp_tick_last), fix 4 (once-per-event rows), hang diagnosis from her b33 logs.
2.3 Junior: C8 scripted dedicated lobby test, remaining lane items, #496 log checks.
2.4 Parity: review each, in order. Lead: build b34 MP-only.
2.5 Rest of the Delta rows (plan J:\dce\build\net489\PLAN_FOR_LEAD.md); Delta Peer after release (needs Chupathingy answers: platform number, joins_locked/ping fields: her action).

## Batch 3: graphics fixes (one campaign image, after batch 2 is in or in parallel by other sessions only if Parity has no MP review waiting)

3.1 Senior: #498 The Library floor torch-light layer (opaque + normal map only, min piece size = a50/b40, +campaign net <= 0). Waiting on his answer about how a50/b40 were treated.
3.2 Cortana: look check of the lit floor, #496/#497 follow-up from her logs.
3.3 Boot checks owed to her: b31/b32 items in BUILDS rows.

## Batch 4: releases

4.1 MP tester release: `-Content both -Tester` (campaign rebakes once).
4.2 RC images 16-20 Dec, final 21 Dec. Full suite before each.

## Parked
C3 variant name, Delta Peer, Gouache/Cortana design checks (her order: skipped for MP fixes), per-map lang digest for bake_reuse.

## Her open items
J:\dev\null (21 KB stray file outside the repo): recycle yes/no. Flycast DCNet off + LAN IP test.
