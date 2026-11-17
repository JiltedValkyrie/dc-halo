# Cross-play PR batch: state and our rebase plan (Senior, 2026-11-16)

Source: lamb2k guide `docs/archive/multiplayer/CROSSPLAY_PR_GUIDE_20261113.md` on fork branch `docs/xp-pr-guide-20261113` (read from the fetched ref; the web page 404s). Fork fetched read-only into `refs/remotes/lamb2k/*` (no worktree, no commit, no push). Tree: `feature/multiplayer` 6c68c984, 423 commits past the guide's base `e3dfccde`.

## What lamb2k did

- Fork pushed 2026-11-13 six branches A-F (below) plus the guide (11-14). **Nothing opened as a PR.** No newer commit on the fork. mp-release-2 tag (70df4dae, 11-07) is old: build 15 web, before all of this.
- PRs on our repo: #160, #161, #162, #220, #221 MERGED (11-13). **#222-#226 still OPEN, not updated** (head tips unchanged since 11-09: fb72283a, 26e22af4, 83f76ccb, 2b7cd788, c295c14c; stacked, #226 = 6 commits over our tree; none in our HEAD). Review issues exist: #242 (#222), #243 (#223-225), #244 (#226).
- So "did not update pending PRs": true. He rebuilt a new set A-F on `e3dfccde` instead, from his 11-10 branches.

## A-F (each stacked as the guide says: e3dfccde -> A -> C -> B -> F; D, E alone)

| PR | Tip | What | Files (main) | Merge vs our HEAD (hunks) |
|---|---|---|---|---|
| A v41/8-player fixes | 8216f627 (5 commits) | joiner-after-load freeze; in-place rule check (kills 588 B stack frame); modem 2+1 limit (038d8a4a, changes her test that pinned 8+1); per-frame placement room 60 | level.c, opence_content.c(+test), FEATURE_GAPS | 2 |
| C Team Slayer + lobby | 3023cccc (3) | broadband Team Slayer, host teams, team-only ticket rebind (DEPARTURE: team_index outside ticket CRC); 2-column roster | menu.h, menu_draw.c, menu_net.c, level.c, opence_content.c, new menu_xp_lobby.h | 5 |
| B match fixes | 7bc267f3 (14; first = #222 fb72283a) | packets 21/22 keep match; joiner drawn/shot; DC drop-in; host names; XPFAIL serial row | opence_lobby.c, opence_session.*, opence_player_state.*, level.c, menu_net.c | 6 |
| F vehicles (XP_VEHICLES=1, off = identical) | 34d3e360 (20) | see/ride vehicles, host drives; QA autopilot (test images) | opence_vehicles.*, xp_autopilot.*, level.c, mk/mp.mk, menu_net.c | 7 |
| D pin join error | 1e2c623c (1) | pinned official rows joinable past 90 s; "Could not join this game. Try REFRESH." | menu_draw.c, menu_net.c | 1 |
| E DNS retry | cad72517 (2) | up to 4 tries, 1.75 s max, worker threads | crossplay_fetch.c | 1 |

Conflict is only textual (git merge-tree vs HEAD). None of A-F touches lang.c, hud.c, menu.c, subtitles.c. Conflicts sit in level.c, menu_draw.c, menu_net.c, menu.h, opence_content.c, FEATURE_GAPS.md, crossplay_fetch.c (ff788f55 touched it), mk/mp.mk (F).

## Our language work

- D: all strings ALREADY in `src/lang_en.json` (lines 807, 2281). No new rows.
- C / B / F: new player text `"RED TEAM"`, `"BLUE TEAM"` (menu_draw.c) not in lang_en.json. Need rows + 6 translations (pt, ru, fr, it, de, ja, el per table) and a `tools/lang_strings.py` bake pass. Language lock: check mission/lobby sinks.
- XPFAIL / XPQA rows are serial only: no lang.
- Lobby 2-column roster: wider text in ja/el/ru: check `fit` in menu_widgets.c.

## Cost (his numbers, SH-4 sh-elf-size; ours still owed)

| PR | text | rodata | BSS |
|---|---|---|---|
| A | -92 B | 0 | 0 (removes 588 B stack, 562 B copy per lobby frame) |
| C | +1,884 | +36 | +116 |
| B | +1,582 | +444 | +5 |
| F off | 0 | 0 | 0 |
| F on | +4,320 | +236 | 0 |
| D | +104 | 0 | 0 |
| E | +192 | +12 | 0 |

Total A-E about +3.7 KB text, +0.5 KB rodata, +0.12 KB BSS. Heap: mp_native_t +113 B, opence_lobby_t +114 B (in loan), session +4 B. VRAM 0, AICA 0. **LOADRAM / HEAP after load not measured on hardware; his claim, not ours.** Must remeasure on rebased tree (RAM gate: gameplay map end load >= 2 MB free).

## Review lines (his claims, unverified by us)

- SH4ZAM: scan passes on all; F had one hand sqrt, fixed 34d3e360 (`shz_vec2_magnitude`). Re-run `tools/sh4zam_scan.py --check` after rebase.
- KOS path: no render/PVR/DMA code in A-F (net, lobby text, vehicle state). Menu text via existing sink. Nothing >100 verts added. Say so per PR in report.
- OpenCE: C ticket rebind cites OpenCE 899219c `network_server_manager.c:5265` (DEPARTURE, needs Lead + Parity yes). B ADD_PLAYER_INGAME decode: Parity checks packet 21/22 vs OpenCE session code. A modem 2+1 vs his own 8+1 test: user/Lead call. Crossplay state must equal web build: no MP state departure (memory rule).

## Order (we rebase onto feature/multiplayer, one at a time, host tests + SH-4 compile via tools/kos_cc_check.sh)

1. E (1 hunk, worker threads only), then D (1 hunk, strings already translated).
2. A (modem limit call first; touches level.c mp_native_wait_loaded: re-pin test_nw_native_placements.py).
3. #222 fb72283a is B's first commit: B carries it; fix #242 findings (116 KB link held) separately. Then C, then B.
4. #223-#226: stale, 28-hunk #226 (issue #244). Not in A-F. Decide later: skip, or rebase after B.
5. F last, default off, byte-identical off build proven by section-size compare. Test images only for autopilot.
- Each: tracker row (his rows travel with commits), LOADRAM/HEAP after load on a PARITYTEST image, then staging only after verified image.

## Needs Parity

C ticket rebind DEPARTURE; B packet 21/22 / drop-in vs OpenCE; A modem limit; D unlisted-pin "claims no game" (Calls item 4); every gameplay-state change (F vehicles host-driven).

## Issue

Umbrella none found for A-F (existing: #242, #243, #244, #240, #241, #239). Lead files: "lamb2k A-F rebase (xp-20261113)".
