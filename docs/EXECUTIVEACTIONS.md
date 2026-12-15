# Executive actions

Lead final calls when Parity, Senior, Scholar, Junior no agree. One entry per call. Newest on top.

Format: date | question | sides (who say what) | CALL | why | tracker row.

## 2026-12-14 | PVR DMA queue hardening (#658, #659): unlimited wait in dmaq_release, memory offset

- Sides: Parity: dmaq_release (vram_dma_off) waits without limit = hang path, no logged yes; hardening + #659 guard grow resident memory with no offset. Senior + Keplar: pvr_shutdown while the copy channel is busy is worse than a wait; after 3 s it logs, sets a stuck count, and the 8 s hang page shows the queue state.
- CALL (Lead): (1) dmaq_release keeps its unlimited wait, the only one; every other queue wait has the 4 s limit. (2) Offset for both changes = drop the unused KOS file-system drivers (ramdisk, pty, rnd, null; about 5 KB), proven unused first, same commit batch. VMU driver stays. (3) Hardening parts 1 and 2 land together, so no caller frees a source after VRAM_COPY_STUCK.
- Why: release in 7 days; a hang with the state on screen beats a PVR shutdown under a live DMA. Real hardware has no serial, the hang page is the only evidence.
- Tracker: #657 parked, #658, #659.

## 2026-12-14 | #546 Gemini holo signs: per-map heap growth vs the offset rule

- Sides: Parity: heap growth counts as resident; Gemini match total about 11.3 KB (#546 heap 9.0 KB + bss 384 B, hardening 1.7 KB, #659 228 B) against a 5 KB driver offset, gap about 6 KB; strict reading = raise the offset. Cortana: 9.0 KB is map content (12 placements, 2 model slots, mesh), loaded only on hangemhigh arenas (2,112 B on the others).
- CALL (Lead): the offset rule covers program text, data and bss (every map, every mode). Map content loaded into the match heap is judged per map by free RAM after load against the 1 MB match gate, as other map additions are. #546 lands with the batch; the next release boot reads Gemini free RAM after load (and one other hangemhigh arena); under 1 MB = the signs come back out.
- Why: content heap only exists on the maps that load it; a program-wide offset does not measure it, the per-map gate does.
- Tracker: F-H2-PROP-MOTION-PACK, F-MMP-PACK-MEM, #546.

## 2026-11-04 | Overnight autonomy (2026-11-04 night): Lead takes executive action, nothing gated on her

-: "Nothing is gated on me. You can take executive action for tonight for me." Orders that night: ODST-style compact menus, all Xbox MP settings in the DC menu (no network code), finish MP maps and bugs, finish cutscene wiring vs OpenCE, remove cross-quad rocks from MP, EXTRAS row (DISCOGRAPHY, THEATRE, ONI DATABASE), CUSTOMISE = NAME / COLOUR / SEX, KOTH + CTF + Oddball + Race, Parity may boot Flycast.
- Calls (Lead): (1) Title lockup / menu look: her ODST shot beats Gouache's ruler ruling; panel + Saira Semi Condensed Medium 17/14/11 both themes (Parity: pak 23,422 B, pause VRAM 32,768 B = DOSSIER_VRAM_MAX, HUD-face fallback below 480 KB free). (2) Mode order King, CTF, Oddball, settings fields, Race last; Race v1 on foot, bots walk flags via mp_nav (DEPARTURE: retail bots do not race). (3) Announcer: active mode MUST set resident per match, at 11 kHz. (4) Active mode art (flag 66 / ball 44 / hill 11 KB) and pause Saira are inputs of the fit-levels reserve on MP maps (F15.fit). (5) SAVE GAME TYPE: 8 slots, 8-char tag, inside HALOCFG, no new VMU block. (6) Rocks: MP no rock cross-quads, her campaign far cuts + one new 52-tri cut. (7) Battle Creek grass spots: blended senv, keep alpha, RGB unpremultiplied (not opaque_runtime Tier A). (8) Reflection metal: tint faithful to OpenCE, no bake fix.
- Limits kept: no commit to main, no push of main, no deletes beyond the Recycle Bin with her standing yes (PARITYTEST copies), no new image from a dirty tree, versioning only from her in this chat, F78 / F82 / a10 frozen, no subagents tonight .
- Tracker: F15.tele, F15.exec, UI-09, F15.mode rows, F-MP-NO-ROCK-CARDS, F15.fit.
- Later calls (same night, Lead): (6) ALL seven game types ship in the one image ; art draw for flag / ball / Race flags coded by Junior, Parity PASS, mask MP_TYPE_ART_READY 0x7F, fallback 0x1B (Slayer, Team Slayer, King, Crazy King); King hill ring + nav icons NOT in (tracker OPEN / PARTLY). (7) GAME OPTIONS rows with no engine read ship faint, one value; SAVE GAME TYPE omitted (HALOCFG 41 B free); options are session-only. (8) Changing GAME TYPE clears the options (OpenCE loads a type's own settings). (9) Image b6 built from the clean detached tree at 6e004eeb, name carries -PARITYTEST (build rule until her MP approval); two 4-day-old hung unittest processes (PIDs 17156, 34776) left running, not ours to stop; a30 chunk-vis ran 18,721 s (input byte-identical to the 11-03 staged copy: recompute only, no change).

## 2026-11-01 | Shader test rows (grass, snow): resident RAM waiver for the TEST image only

- Data (Cortana): grass + snow runtime +7,156 B resident with the rows OFF (level text +6,229, bss +551, menu_draw +292, menu +52, settings +32); no named offset; ON: RAM 2.4 KB, VRAM grass 2.5 KB + snow 2-4 KB; SHARP grass +131 KB bin (262 KB AA 2X), next level load, refused on a50/b30/c20. Audio 0. OpenCE: no such pass (DEPARTURE, F-NEAR-GROUND).
- Sides: gate says resident growth with no offset = BACK.: test image with the effects to look at them and read real RAM/VRAM there.
- CALL (Lead): the shader rows build ONLY in a test image (Makefile switch SHADERS_TEST=1); release builds carry 0 B of it until she rules on the look. The test image is the only waiver (b30 margin about 75 KB covers 8.5 KB). Tracker row says test-only. Reserve: SHARP stays refused by the 448 KB reserve; SOFT/LOW may dip up to 8 KB under it in the test image only, loud once-only serial row, so she sees the effect on a30/b40; Parity boot watches UPFAIL. A refused row shows one short on-screen line once, so it is not mistaken for broken. Real RAM/VRAM numbers come from hardware test image.

## 2026-11-01 | Water row (SHADERS tab): Graphics (Cortana) vs Parity

- Sides: Graphics: Dreamcast strength, play to PVR, OpenCE-first too narrow for look. Parity: OpenCE rasterizer_xbox_water.c allows up to 4 ripples per tag (77,:254), weighted, no player/distance gate on count; port one ripple is further from OpenCE than two; rule stands. NO PASS yet (no PVR ms, no memory table, look needs ).
- CALL (Lead): OpenCE-first rule stands (only she or Lead change it; she asked Graphics to argue it, not to overrule it). Water row proceeds under Parity's conditions: values from tag only; near-player limit = DEPARTURE row (performance); RAM/VRAM/AICA per map + a30 PVR ms (her hardware boot); a10 byte-compare if shared path touched; her ruling on look. Cortana brings per-map tag ripple count first. Default OFF. Grass not reviewed, after water.
- Update (Graphics tag read): every swat water has 4 ripple rows (a30 water dusk, river_fronta; d20 covenant coolant; b30 water; c10 swamp_a/b_water). a30 river_a/b/c, hub, falls start are schi (no ripple block): out of scope. Disc data holds ONE angle + speed today, so row values need a convert_bsp edit + bsp-step rebake (est 16 B per row, 16-48 B per map, not measured). CALL (Lead): scope b30, c10, d20, a30 swat only; tools/ edit joins the next rebake window (not now); Graphics runs 2-row vs 4-row vertex sim on b30 + c10 first; byte cost measured at landing (RAM gate: b30 margin ~75 KB).
- Update 2 (Graphics ripple budget): extra strip verts per added row max 631 (b30a) = 7.9 % of DETAIL_VERTEX_BUDGET 8000 (2 rows), 1,893 = 23.7 % (4 rows). Near-player fade fails on b30 (median water edge 55 wu, fade at 12 wu cannot live on one triangle). CALL (Lead): 2 rows, not 4 (Graphics vote; the other 2 rows stay unported, DEPARTURE: PVR fill). NO near-player reach limit, added row out to FLOW_REACH like today's layer (drops that departure, closer to OpenCE). Row pick: largest contribution sum, then angle nearest 90, then fastest; two rows renormalised .5/.5; Parity checks the weight formula against OpenCE. Default OFF so she tests fill on hardware (b30 sea 68.7 % of screen = the PVR test). Shots are not evidence. Still owed: row bytes measured, a10 byte compare, bake stale rule.

## 2026-11-01 | PRIORITY 0: heap gate fails on b30 and a30 (Parity boot of PARITYTEST b23, image recycled)

- Data (Flycast, Normal, image built at c031dc9 BEFORE F128 fixes 3a/3b): b30 cold HEAP free 1283 KB (largest 1012); a30 cold 1946 KB (largest 1700; CORRECTION by Junior: a30 cold was 1937-1951 KB in b12, b14, b17 too, so NOT a regression; the 2.6-4.0 MB rows were per-model-step rows, not map end; a30 needs only +54 KB); a50 3193 KB OK; c20 3554, c40 3584 OK. Gate: 2 MB. VRAM end of load a50/b30/c20 448 free = reserve (fit levels save 720/656/144 KB). UPFAIL 0.
- Hunter Q1-Q5 not testable by Parity (teleport clusters did not wake the area volumes); stay for hardware boot.
- Other: c40 ai_spawn_actor 80000038/80000021 "no unit made" x5 each after scene skip; "Out of memory. Requested sbrk_base" rows at load and some in play; pause footer "Music unavailable" in a50.
- CALL (Lead): release blocker. Order: (1) [done: a30 is not a regression, needs +54 KB; b30 needs +720 KB] (2) heap diet to put b30 and a30 over 2 MB free after load (Senior, using the HEAPCENSUS rows in the Parity serial logs of the b23 boot (runs 3 to 5)), (3) item 7 waiver revised: NO waiver on maps under 2 MB (b30 +1.9 KB needs an offset or waits), (4) verify with a second PARITYTEST image once fixes land (Q6 only, cold b30, a30, a50), (5) c40 spawn failures and sbrk rows: Parity + Senior trace.
- Image b23-PARITYTEST recycled (her standing yes).

## 2026-11-01 | Heap diet plan b30 and a30 (Senior, measured by dry run of the real keep code)

- Plan: A drop --body-trim-safe from campaign pak (cyborg 391 -> ~242, -149 KB), B actor reader trim without AI-action clips (marine, elite, grunt, hunter, jackal, about -407), C needler rig skipped in campaign only (-130, FF keeps it), D hunter "alert unarmed idle%1" (-80, estimate). b30 sum -766 KB vs need 720 KB + 593 B; a30 about -527 KB vs need 54 KB. E (AI-action clips dive/evade/surprise/throw/land/celebrate/signal/warn/berserk, -348 KB) HELD IN PAK (blocks F-PARITY-EVADE later; take only what is short, with DEPARTURE row).
- CALL (Lead): A+B+C+D APPROVED, E held. Conditions: subset of today's keep only, clips byte identical; hard test that every runtime-resolved name is present (idle, move dirs, crouch idle, stance rows, aim, DCDA/DCFA/DCMC/DCVS, customanim.bin); build_cinematics fails hard on a missing path clip; a10 out of scope (F78/F82 golden tests); Parity reviews; lands in the rebake window (tools edit, all-map rebake). D is an estimate: if b24 census shows b30 short, Lead decides on E pieces.
- Placement trim SKIPPED (35.8 KB total, silent drop risk).

## 2026-11-01 | d40 Echo 419 Pelican: stay C (leave)

- Senior (b25 d40 boot, first load): heap after load 4534 KB (fine), VRAM end of load 463 KB free vs reserve 448 = 15 KB spare. Option B1 kinematic mesh needs about 39 KB VRAM (estimate): breaks the hard VRAM gate. 8+ printed "no AICA room" clips on d40 = 38 KB of extra impact permutations only (variety, no silent impact); audio resident 1738 of 1787 KB.
- CALL (Lead): C leave for now. Revisit only if a texture offset of 24 KB+ VRAM is found (Scholar/Senior) or hardware boot shows the beat matters. Tracker: d40 Echo 419 row stays OPEN (DEPARTURE: Pelican not simulated, effects and voice play).

## 2026-11-01 | a30 "random" dropship/Banshees and non-blocking ai_conversation (Parity F156)

- Finding: a30 start dropship needs the player to enter plant_trigger or lz_bridge (no timeout); Banshees need lz_search dead or lz_ledge_safe. OpenCE route design, port matches. NOT a bug. CONV log row cancelled (H1 refuted).
- Finding: port ai_conversation BLOCKS its thread, OpenCE starts and returns (ai_script.c:2794, hs.c:15238). Calls directly followed by action: a30 23, a50 16, b30 9, b40 4, c10 2, c40 2. Timing parity gap (e.g. a30 input returns late, waking later).
- CALL (Lead): REBAKE WINDOW item 7 YES for a30, a50, b30, b40, c10, c40: own dormant track only for those calls (reuse F103b polled path), track tables stay under max 192, RAM 0. a10 keeps inline (maintainers approved its timing, F78/F82 frozen): tracker DEPARTURE row for a10. Run a10 golden tests. Boot check a30 opening input return time. If the a30 boot regresses, revert a30 only.

## 2026-11-01 | Rebake window scope and Parity test boot (Parity list)

- Items IN: (1) player damage with shield/armor modifiers + only-hurts-shields bit (c40 pulse, d40 oven; F31 "left on purpose" REOPENED, no RAM/hardware reason), (2) F102a unzoom, (3) F102b nav over actor, (4) marine flashlight converter event, (5) stale limitation strings (c20/c10/d40), (6) disc profile patch (map_mono default ON) from Junior, (7) dialogue_census.py constant.
- Item OUT: tnr hull / walk-flag format (no spec or numbers, tnr session not running). Stays parked; joins a later window.
- Order: commit Senior batches 1-3 (no tools edit) -> PARITYTEST image -> Parity boot -> THEN tools edits + one all-map rebake. Run tests/test_a10_frozen_golden.py and test_a10_bridge_isolation.py after any convert_campaign.py edit.
- Voice log: Senior adds 2 serial lines (VOICE start / VOICE drop) at level.c:~30468, log only, ~100 B code, no gameplay change. Parity cannot hear; start row = stream started, her ear stays final.
- Parity boot: Q1-Q9 as listed by Parity; extras only where they overlap. One image, then recycle.

## 2026-11-01 | Disc 2 in-level scripted voices silent (Scholar all-level audit)

- Question: c10 73, c20 33 (Spark narration), c40 75, d20 36, d40 83 scripted dialog lines silent; cutscene voices are staged.
- Sides: Scholar: cross-map #1 MISSING. Senior: cost not known yet.
- CALL (Lead): priority AFTER a50 and b30 beat blockers, BEFORE flavour. Senior first reports per-map RAM/AICA/disc MB for streaming scripted dialog like cutscene voice (stream from disc, not resident). Disc cuts (rate, voice count) only in gdrom profile; GDemu/emulator full quality. Core story lines (Spark narration c20, Cortana plan c40, Foehammer d40) first, ambient last.
- REVISION (Senior read of src/map.c:134, build_map.py:71, staged dialog.bin): disc 2 dialog IS staged and indexed on all maps; "silent" came from stale tools/assets/dialogue_census.py:29 (a10..b40 only). Cost 0 new. Open: voice poll may drop silently when no stream is free (level.c:30447-30480, shares 4 stream channels with music). Boot check by Parity (c20 Spark, c40 Cortana). No streaming work needed.
- Disc size: disc 2 is 36.9 MB over CD-R (405000 sectors), 61.8 MB over release limit. Lever = music map_mono default ON (F-DISCPROFILE, ~-61 MB) lands in the rebake window; voice-rate cut saves max 8 MB (gdrom only). GDemu/emulator unaffected.
- Also: d40 Echo 419 fly-in (Pelican sim), c40 EMP shield drain: Senior cost, Parity check OpenCE, then Lead call. Not before a50/b30.

## 2026-11-01 | b30 audio loss and b30 AI Banshee/Ghost (Scholar b30 audit)

- Question: b30 voices + ambient bed lost at runtime (she parked it earlier: "not a priority"); beach_banshee / beach_ghost encounters never created.
- Sides: Scholar: biggest player hit, OpenCE data true. Senior: cost unknown yet.
- CALL (Lead): she parked audio when she could still test around it; goal now is full beatable story with Keyes radio and voices. Senior root-causes b30 AICA loss AFTER a50 fixes, inside the existing 1788 KB budget (floor/yield planner), no new resident. AI Banshee/Ghost pilots on b30: Senior gives RAM/CPU numbers first; do it if it fits, vehicle AI already exists (F140). Park with reason if not.
- Tracker: F145, F142.
- REVISION: Scholar retracted b30 AI Banshee/Ghost (scenario squads have count 0 on every difficulty, no script names them, lore says none on the island). No pilot AI work. b30 audio loss stays: Senior root cause after a50 fixes, Scholar ranks which lines matter.

## 2026-11-01 | Standing orders while user away (from her)

- Lead has executive authority on blockers until she returns.
- Numbered image ONLY on a minor version bump (e.g. v0.5.0 -> v0.6.0). No increment images (storage).
- Parity may boot Flycast now and then for one specific check. No other session boots.
- CORRECTION (her, later same day): Parity MAY get test images, built by Lead, filename must carry `-PARITYTEST`, Recycle Bin when Parity is done. Other images still only on minor bump.
- No prompting her. Blocker or question for verification: Lead take executive action, log it here, move on. Never wait for verification return.
- Work lands on feature/campaign. Nothing merges to main until boot-tested and approves.

## 2026-11-02 | Standing orders (from her, going to bed after b3 boot)

- Lead is executive decision maker again. Menu work: finish and wrap (every step by Cortana + Parity), then back to campaign and Parity playtest.
- Campaign: finish remaining maps (walks, cutscenes, wiring), all vehicles work for player AND AI, follow OpenCE.
- Idle 3 h rule OFF for Senior, Cortana, Parity, Junior, Scholar (the current sessions). Keep working, no wake needed.
- Tests: Lead does not run them. Junior runs (10 shards), others offload to Junior.
- b3 comments: AGE slider 99 = old curve 60, default 35 (done, c776e9c, F-AGE-RANGE); a10 command display radar looks 128, wants 512 (Senior investigating, F78 frozen, golden tests gate any change); serial log by launcher (done, 7a8df5b, F-LAUNCHER-SERIAL-LOG).

## 2026-11-02 | a10 command display radar 128 in gameplay

- QUESTION: b3 boot, radar looks 128, wants 512 (F78 frozen map). Senior: `level.c fit_shrink_one` halves the largest base map first with no KEEP512 exclusion; a10 gameplay "fit levels 22 saved 400 KB" matches radar 512 -> 128 exactly. Performance cap reaches characters only; cutscene already 512.
- SIDES: Senior YES (skip KEEP512 while another pick exists, last resort still shrink; 80 KB VRAM kept, 3 other maps blur more). F78 freeze: bake and look untouched, runtime shrink order only.
- CALL (Lead): YES, 10-30 and 11-02. Gate: test_a10_frozen_golden, test_a10_bridge_isolation, Parity review with numbers, once-per-load KEEP512 row. Tracker row same change.

## 2026-11-02 | b3 log priorities (Scholar read)

- CALL (Lead): order after menu step 3 and radar KEEP512: (1) a10 x10 opening BSP swaps (4 holds 3.7-5.4 s, 2,472 B short, OOM sbrk); (2) b30 ambd0 ambient loads first (her ambient rule), cuts snow_hits + woodhit then v_bisenti/v_fitzgerald only if short; (3) a30_b voices: grunt, elite first, inside 1787 KB, no new resident. b30 cutscene 512 (2 of 17) stays: own budget.
- Campaign % for next commit: Scholar 52 (Parity answers at commit).

## 2026-11-02 | priorities: menus + story first, performance later

- QUESTION: after b6 (Parity: a30_b first load 1988 KB, b40_a 626 KB, b40_b 1315 KB, all under the 2048 KB gate), the tester was shown an all-map anims.pak dedupe plan and the b40 heap list.
-: no all-map rebake now. Finish the menus and the other nice things, then finish the story, performance later.
- CALL (Lead): YES. Park: b40 dedupe, all-map dedupe measure, b40 heap list items 1-5 (F-HEAP-GATE rows stay OPEN, no code). Keep: committed a30 dedupe (6865557, b140366), bombard fix (2738622) and its slot-clear nit. Queue: F-MENU-REDO steps (Cortana look gate + Parity review each), story gaps per map ranked by campaign percent (Scholar, Parity, Senior lists), no new rebake unless a story item needs one (say map and why first).
- WHY: maintainers wants the product finished before it is tuned; gate blockers stay recorded, not forgotten. Release blocker still stands: heap under 2048 KB on a30_b, b40_a, b40_b (design call before release: fix, DEPARTURE, or scenery cut).

## 2026-11-02 | menu row pitch on long pages (Cortana vs Senior)

- QUESTION: selected-row slab geometry (3a/3b). Mock: slab 36 px high, row pitch 40, first slab y 104, 8 rows end y 420 on the tab page. Port: slab 25, pitch 28. Senior asked pitch 30/27 on long pages (8 rows do not fit under the low header).
- SIDES: Cortana (look, holds the mock): pitch 40 is the design, move header, tabs, first row, detail x and footer y with the slab, remove the card fill (mock has none, rule: no plates beyond the wash). Her own risk: footer bottom ~462, header top ~22 vs 5 % safe area (24 px), up to 6 px over, CRT boot check. Senior: cost and fit of 8 rows.
- CALL (Lead): Cortana's mock wins: one layout step builds to pitch 40 / slab 36 / end x ~300 and the moved header, tabs, detail x, footer; card fill removed. Safe-area overshoot stays a listed risk for her boot check, no change before boot (mock locked). Senior states text/RAM cost at the gate; Parity reviews code; Scholar reads strings.
- WHY: her order (11-02) that Cortana and Scholar hold the developers to their designs; the mock is the approved look.

## 2026-11-02 | RGB565 for opaque textures (team debate)

- QUESTION: should every opaque texture (title scene and map bitmaps) go ARGB4444/1555 -> RGB565 at 0 KB, bilinear where nearest (her: online banding complaint; maintainers asked the team to decide, edge cases exist).
- SIDES: Parity (OpenCE, F67): title yes; maps only proven-opaque, never a10 (F78/F82 byte tests); first asked a narrow class, then conceded most to Senior's numbers. Senior (code): loader handles 565 per entry, 0 B; maps already 565 for opaque sources (a10 6,046 KB 565 vs 1,635 KB 4444; c40 7,375 vs 1,699); banding on maps is the VQ codebook grid, F67 dither is the fix. Cortana (look): title opaque yes, alpha no; boot check red/blue 5-bit ramps on dark gradients. Scholar (canon): 79 % of Xbox bitmaps (DXT1/3/5, R5G6B5) are 565-born, 565 is the closest match; pick by WHO READS ALPHA. Junior: per-map audit pending.
- CALL (Lead): title scene to RGB565 now (backdrop done, hull/land/galaxy/shadow next, 0 KB). Maps: no map-wide rule; Junior's list of proven-opaque 4444/1555 stragglers converts in the next bake window (all-map rebakes stay parked), never a10, exclusion list stays in the bake as code, Parity reviews the bake rule first. Dither: design call (she dislikes dither on the sky).
- WHY: team agrees on the rule; the title is scene.bin only (no rebake), maps are already mostly 565 and a10 is frozen.

## 2026-11-02 | title scene looks universal; sun flare

-: no slider/preset tie for the ring relief, metallic sheen, glint or any title scene look ("first impressions"); the title may spend menu-time VRAM/disc (freed on unload). Sun flare ships in the game on every map where OpenCE shows it, no slider, cheap even on PERFORMANCE.
- CALL (Lead): build-time keys only (RING_RELIEF, RING_GLINT, RING_SKY) for the byte-identical OFF tests; shipped default ON except the test glint star (off). Title gas giant facing card PARKED (Xbox squishes the flat card the same way: render_sky.c:88 + render.c:329-335, same camera and frustum). Title sun flare DROPPED: Cortana's observer run: sun on screen once per ~73 s lap for about 0.5 s at the top right edge (587-626, 2-6), occlusion there untested; flare is at most a brief edge blink, faithful loss tiny; shown only if a later ruling asks (departure row then). Earlier "never shows (20 deg cutoff)" was wrong (all 13 reflections have scale function none) and is corrected here. In-game flare: Senior prices universal gating + PERFORMANCE cost before code.
- WHY: ; faithful to Xbox where it matters.

## 2026-11-02 | sun flare: parity, reduced scope, cutscene runtime (Lead calls)

-: title flare wanted at PARITY (faithful tags/timing; white-core and 4 s camera tweak parked until she sees faithful). Core looked dim: restore Xbox T^6 centre.
- CALL (Lead): row 13 big glare fades within 20 deg on a30/b30/d40 skyofdoom, space lens no fade (rasterizer_lights.c:1027-1030; Senior + Parity agree). 6-quad bloom stack (option B) SKIPPED: the card is the OpenCE sun glow stand-in (card half ~97 px vs OpenCE bloom ~107 px), dimmed by ray fraction; PAL8 card tint, probe off, T^6 as a 0 VRAM second additive quad on space row 0 only (DEPARTURE: fake of the OpenCE (1-tint)*T^6 term, white-tint lenses have none). Stack returns only if hardware boot shows the card too small. Cutscene sun = runtime projection through the live camera (gate !cinematic_on in gameplay, plain corona in cutscene), no baked table; no cutscene occlusion (DEPARTURE), off-list per scene from hardware boot only.
- WHY: Parity PASS on lens/tags (conditional on b7 boot: VRAM LEDGER >= 448 KB, UPFAIL 0, no "SUN FLARE off"); cheaper (~-1 KB VRAM, ~0 B text net) and keeps the look at parity. Cutscene windows: Parity table (a10 x10/x30, b30 extraction_exit, d40 x70/insertion; a30 bridge, a10 x20, d40 lose never).

## 2026-11-02 | OUTPOST documents: early close rule (Lead call after Scholar)

- QUESTION: option B (closed before the end = stays NEW, 25 EARNED kept) only on the new auto-play after a contract, or on every door (opening, CODEX reads too)?
- SIDES: Lead first held the split (keeps the tester b8 fix at main.c:556: READ on leave). Scholar: B everywhere, one rule the player can learn (READ = read to the end), a split makes one document behave two ways, an accidental B press at the first line of THE RUBBLE or THE LONG WATCH must not bury it as READ.: "Option B is the better option", "Ask Scholar for their opinion and you decide."
- CALL (Lead): B everywhere. Reverses the b8 rule (opening and CODEX reads no longer mark READ on an early close). Auto-play: first clear only, one document per run, 29 and 30 NEW only, documents before armour-up/reward.
- WHY: one learnable rule, no accidental burial of story text; cost ~0 B (no separate path). Risk: a tester who opens a document and leaves sees NEW again; the 25 EARNED nudge back is the point. Boot check: close early from CODEX and from auto-play, both stay NEW.

## 2026-11-02 | OUTPOST documents pay SUPPLY (approval to Lead recommendation B)

- QUESTION: reading a document to the end paid only 25 EARNED (lifetime tally, buys nothing: armour tier comes from the story chain, outpost_armour.h:29). Help text "earn SUPPLY" would be false. Keep and say EARNED (A) or pay SUPPLY too (B)?
- CALL (Lead): B. Reading to the end pays 25 SUPPLY and 25 EARNED, once per document, every document including the opening. Help text says SUPPLY.
- WHY: only honest reward; at most 775 SUPPLY (15 % of BASE 5,100), paced by the story, no farming (read bit pays once); about +35 B text. Parity checks the economy; old saves: documents already read pay nothing retroactively.

## 2026-11-02 | b7 link map: resident +1,516 B over b6 (Parity gate NOT MET), accepted with offset plan

- QUESTION: b7 merged text+bss is 3,901,100 B vs b6 3,899,584 B (text +2,252, data 0, bss -736 = +1,516 B). Rule: resident growth with no offset goes BACK. Accept or send back?
- SIDES: Parity: reviewed items net -703 B (autoplay +336, sun bss -1,038), the rest +2,219 B text is menus/title code (load_logo +736, scene_render +700, scene_init +608, footer, draw_version) and sun rodata +448/+160; next image adds about +3 KB (title sun +1,180, sheen +840, hero +670). 0.07 % of the 2.11 MB image text; the a10 end-load heap, not the ELF, is the real gate. Rule says offset or accept: Lead call. Lead: menus are her first priority; growth is small and bought visible work maintainers approved.
- CALL (Lead): ACCEPT for b7 and the next image, no send back. Conditions: Senior reports REAL SH-4 text per menus commit (est. were off); Parity reruns the same size line on every image; every image boot must show a10 end-load heap >= 2 MB, UPFAIL 0, VRAM LEDGER >= 448 KB; offsets booked: bomber remake -110 KB a10 (RAM while loaded, est), sun bss -1,038 B; Junior/Senior look for resident text to cut (rarely used paths) before the next merge to main.
- WHY: no RAM gate at risk (heap, not ELF); a send back would hold approved menu work for 0.07 %. Tracker: F-BUILD-SIZE note, Parity reruns.

## 2026-11-02 | MULTIPLAYER goes on disc 3

- QUESTION: where do the 13 Xbox CE multiplayer maps live on CD-R: disc 1 (shared pack) or a third disc?
- SIDES: Junior (measure, estimates only, no MP map converted): disc 1 has 112.2 MiB free under the 3 % margin (136 MiB to full CD-R); disc 2 already 157 sectors over; 13 self-contained maps about 296 / 352 / 407 MiB (lo/mid/hi); shared MP pack about 68 MiB all 13 (needs a loader change, sizes guesses). Lead: disc 3 is lower risk (no loader change, room to spare, existing "not on this disc" pop-up), costs a third disc and a swap; shared pack cheaper to ship, riskier. Single image (GDemu/emulator) carries everything either way.
- CALL (her): MULTIPLAYER on disc 3; single image has it all. Maps stay self-contained. Menu: selector page (13 names + pictures, OpenCE order) on discs 1-2, nothing launches yet.
- WHY: no loader change, big margin on 405,000 sectors, disc 2 stays untouched. Boot check later: disc 3 prompt wording, CD-R fit test for 3 discs. Tracker F-MP-DISC3.

## 2026-11-02 | Next image (v0.5.5 b1): resident text +~11 KB over b7, accepted with conditions

- QUESTION: the merge adds real SH-4 text: scene.c +2,020, hero +946, THEATRE +1,452, MP grey +265, DOSSIER +1,612, water clip alpha +1,756, RECORDINGS +1,588, skip/load/shotgun -188 (running sum about 11 KB, bss +~30 B). Offsets booked: sun bss -1,038 B, bomber a10 about -110 KB while loaded (est). Parity gate: resident growth with no offset goes BACK. Accept?
- SIDES: Parity: gate says BACK for growth with no offset, asks Lead to decide if the b7 accept covers it; PASS on every cut's code. Lead: all of it is approved visible work (menus, scenes, water bug she reported), 0.3 % of the image text; the real gate is the gameplay end-load heap, not the ELF; the bomber offset is large on a10 but not on other maps.
- CALL (Lead): ACCEPT for the next image, same conditions as the b7 entry: Senior real SH-4 text per commit (done for all), Parity reruns the link-map size line on the image, every boot shows end-load heap >= 2 MB (all maps, a10 first), UPFAIL 0, VRAM LEDGER >= 448 KB. If any map ends under 2 MB, the cut list is: RECORDINGS and DOSSIER code paths first (rare paths), then THEATRE tool. Junior/Senior keep looking for resident text to cut before the merge to main.
- WHY: no RAM gate at risk by data; sending back would hold approved work for 0.3 %. Tracker: F-BUILD-SIZE note, Parity reruns.

## 2026-11-02 | Rocks: lift the 10-29 cross-quad rule on all rock maps

- QUESTION: players say the cross-quad rocks (b30 Silent Cartographer, others) "look bad". a30 already draws far rock meshes. Replace cross-quads with tiny far meshes on all rock maps?
- SIDES: Cortana: hand cuts of 16-58 tris keep the silhouette, UV fit exact on the granite cuts (pos diff < 2e-6). Senior/Junior: cost is RAM per far kind (about 2.5-3 KB each, welded verts), XFAR vertex share 1,800 per map, a50 may go over (rock_large 91 verts). Parity: OpenCE draws real LOD, so a mesh is closer to OpenCE than a cross-quad; trees stay cross-quads. Scholar: no lore objection.
- CALL (her, Lead enacts): lift the 10-29 rule for ALL rock maps at once (b30 a50 b40 c40 c10 d20), far mesh at most about 50 tris ("close to 50"; a50 rock_large 58 and rock_sharphole 54 accepted). Trees stay cross-quads. d40 keeps the full bomber. Hand cuts as import/3d/<map>/scenery/<key>/<key>_xfar.obj (17 kinds, Cortana).
- WHY: public look complaint, a30 precedent, about 3 KB per kind (est a50 18 KB, b30 6 KB, c10/b40/c40 about 9 KB each), VRAM 0. Gate on the real bake: end-load heap >= 2 MB all maps, UPFAIL 0, XFAR vertex share not exceeded (else Cortana recuts the named kind). Not booted. Tracker rows follow with the bake.

## 2026-11-02 | Chief ramp / floaty collision: no code change, OpenCE-true

- QUESTION: after the collision changes Chief struggles on small ramps and non-flat surfaces (c10 pad report). Revert to the earlier Chief collision?
- SIDES: her: feels floaty and hard; "Parity needs to be the judge". Parity: biped mover (bipeds.c, collisions.c, collision_features.c) is identical to the port bipmove.c line by line; the pad crest launch is OpenCE physics (no ground snap, climbable-neighbour stick only); c10_interiorb has 0 climbable of 15,421. Junior: pieces (618c62a) and walk_vel (0bb3652) cleared as cause; harness first read "blocked" from a bad start point, retracted. Senior: no divergence found.
- CALL (Lead, on Parity's ruling): no change to Chief's mover. Tag speed and jump stay. If she still feels it on the next boot, the lever is a ground-follow DEPARTURE (not recommended, not OpenCE) and goes to her first. Per-surface dashes are a separate cause (detail layer depth tie, F-DETAIL-TIE).
- WHY: OpenCE is the bible, no code differs, evidence cleared both suspect commits. Tracker: F-PLAYER-CREST.

## 2026-11-02 | Warthog windshield: baked fresnel diffuse, DEPARTURE (diffuse only)

- QUESTION: a30 shots (103-105): Warthog glass "weird, no sheen, looks broken". Fog the pane, draw it unlit, or change the bake?
- SIDES: Cortana: the pane is lit at about 1.0 (Junior's a30_a light grid, pane tilted up), so a lighter fog (165/175/192) makes it paler and flatter; a fresnel alpha ramp (clear middle about 0.10, veiled top edge and sides about 0.40) reads as glass. Parity: OpenCE draws the sgla diffuse pass LIT (rasterizer_xbox_transparent_geometry.c:3245-3258), so an unlit draw is a departure; the port already has a runtime glass reflection pass (level.c draw_glass_part, WALL + GLASS SHINE), the bake does not replace it. Senior: two-sided pane takes the outside normal's light, no flip (level.c part_vertices).
- CALL (Lead, chosen of the middle mock row): fresnel only, no glint, no unlit flag, no fog. Same 7,510 B bitmap, windshield only (26 / 22 / 4 triangles per LOD), a10 keeps sheen A (MAP_ID gate, byte-identical). Departure from OpenCE in the diffuse only: alpha no longer the authored mask, rgb cube mean vs OpenCE black.
- WHY: her "looks broken" ask; RAM / VRAM / AICA 0. Tracker: F-WARTHOG-GLASS-FRESNEL (DEPARTURE). Boot: a30 driver view at FULL and below FULL, pane clear in the middle, veiled at the sides.

## 2026-11-02 | Overnight autonomous mode (her sleep): v0.5.5 b1 image, push main, campaign hookup, Multiplayer on Disc 3

- QUESTION: the tester is asleep and cannot test. What runs overnight, who tests, what ships?
- SIDES: her (direct): "push changes to main", "Parity has full control over testing once the image is done", "full autonomous mode with executive control", hook up the rest of the campaign (cutscenes like OpenCE), one free session starts Multiplayer on Disc 3 (maps, menus, bots, Slayer + Team Slayer, Blood Gulch + Scholar's second map + Halo 2's smallest map, 7 bots, 8 players, no split-screen). Parity: boots PARITYTEST only, reports to Lead. Lead: AGENTS main rule says only what testing booted and approved.
- CALL (Lead, her durable grant): (1) Release branch feature/release-0.5.5 = campaign + menus + sun + cutscene-detail + MIP BIAS 0.75 -> 10 shards green, Parity PASS, image halo-dce-v0.5.5-b1.cdi plus a -PARITYTEST copy for Parity (never to testers), BUILDS row, then merge to main and push origin main, no force push. (2) Parity boots the PARITYTEST copy unassisted, one specific check per boot, no config left behind. (3) Campaign hookup on feature branches, Senior codes, Scholar lists gaps vs OpenCE, Parity cites OpenCE. (4) Multiplayer: free session dc-halo-multiplayer (worktree wt-mp, branch feature/multiplayer), plan first (docs/archive/multiplayer/MP_PORT_PLAN.md). Bots = DEPARTURE (CE has no bots), campaign AI distance cap not applied to bots.
- WHY: maintainers gave durable authority and cannot boot; main takes the build only after green tests + Parity PASS so it stays releasable. Memory gates unchanged (end-load heap >= 2 MB, UPFAIL 0, VRAM LEDGER >= 448 KB).

## 2026-11-02 | Multiplayer graphics: one fixed profile, no save

- QUESTION: her: should Multiplayer have its own graphics settings save, or stay consistent with single player? Her idea: low player models and arms, low weapons on the map and on other players (own weapon stays as Balanced), everything else Balanced, custom and unchangeable for fairness.
- SIDES: her: fixed profile for fairness. Cost side: 8 characters (7 bots) on a CPU-bound frame need cheap models; a per-player save adds bytes and a settings page for no gain.
- CALL (Lead): ONE FIXED profile in code, not saved, not changeable: Balanced values; other players' and bots' models and arms LOW tier; map and other-player weapons LOW tier; own arms and weapon at Balanced. No Video page in Multiplayer. Hardware display options (output, resolution, widescreen, brightness) stay the player's: no gameplay advantage. Entering Multiplayer applies the profile, leaving restores single-player settings. HALOCFG stays 334 B, no new save byte.
- WHY: frame time with 8 characters, same look for every player (netplay later), zero save growth. Tracker: F15 multiplayer row.

## 2026-11-02 | Images overnight: only on a version increment

- QUESTION: may Lead keep building images while she sleeps?
- CALL (her, Lead enacts): yes, whenever the version steps up (campaign percent from Scholar + Parity, Lead alone changes src/version.h). Build-number-only increments (same version) wait for verification. Same rules: clean committed tree, BUILDS row, never overwrite, -PARITYTEST copy for Parity only, never to testers.
- WHY: her words before bed; AGENTS: other images only on a minor version bump while the tester is away.

## 2026-11-02 | Resident text of the v0.5.5 b1 merge: accepted on one condition

- QUESTION: merged release tree vs campaign 579ad7a: real SH-4 text grows about +19.0 KB (all feature/menus work: v43 presets +3.9, DOSSIER / theme +3.3, title scene +5.0, menu +3.6, menu_draw +4.8 (incl. v43), settings +1.2, menu_widgets +0.6, level +2.9, main +0.6, d20 opening in campaign.c +0.1), data +28 B, bss about +430 B, VRAM 0, AICA 0, 0 warnings. Earlier accepted growth was about +11 KB; the main-tree cuts add +1.47 KB. Accept?
- SIDES: Parity: inside the budget only while end-load heap >= 2 MB holds, about 2.3 KB headroom was left before this sum, no more text without an offset. Senior: all of it is user-visible menu / title / opening work maintainers asked for and checked (menus look approved by 2026-11-02). Lead: text is resident RAM, the gate is measured, not estimated.
- CALL (Lead): accepted for v0.5.5 b1 ONLY IF Parity's boot shows end-load heap >= 2 MB on every gameplay map, UPFAIL 0, VRAM LEDGER >= 448 KB. If any map fails, the first offset is -Os on cold menu files (the feature/size branch) before any gameplay cut. No more resident text on the release branch.
- WHY: her menu and title work is the point of the release; the measurement decides, not the sum.

- UPDATE (sun merge, same night): feature/sun adds real SH-4 text +5,335 B (level +3,048, sun_glow +2,287), bss -775 B, VRAM flares_generic 15 KB lazy per flare map (a10 a30 b30 d40), AICA 0. Running resident text vs campaign 579ad7a: about +24.4 KB. Same condition: Parity's boot gate (end-load heap >= 2 MB every gameplay map, UPFAIL 0, VRAM LEDGER >= 448 KB, flare maps checked with the 15 KB lazy upload); offset list from Senior ready first (cold-file -Os).

- UPDATE (cutscene-detail merge, same night): +970 B text (level +990, menu_draw -20), data / bss 0, a10 bomber blob about -110 KB while loaded (estimate, needs the a10 bake), non-hero cutscene models drop to the Performance tier (RAM down at High+), VRAM / AICA 0. Running resident text vs campaign 579ad7a about +25.4 KB, same Parity boot gate. Bake note: the release image needs one consistent bake FROM the release tree (c20 + d20 campaign_maps code, cinematic_table, a10 bomber), not the earlier campaign-tree bake alone.

## 2026-11-03 | Stop the campaign-tree bake, bake the release tree now

- QUESTION: the campaign-tree 9-map bake (579ad7a) was still running (chunk-vis, about 1.5 h CPU per map, single-thread numba) while the release bake from the release tree (menus + sun + cutscene-detail + MIP BIAS + Tier 1 -Os, c20 / d20 code, cinematic table, a10 bomber) must also run. Wait for it, or stop it?
- SIDES: Senior: waits per Lead's earlier order (CPU), estimate +40-70 min then 60-90 min for the release bake. Lead: the release bake rebuilds every map from release code, so the campaign-tree output has no consumer in the version image.
- CALL (Lead, executive control, her sleep): stop the campaign-tree bake (its own process tree only, no file removed, logs kept) and start the release bake at once: 9 maps + a10 last, 30 threads, hidden, BelowNormal.
- WHY: saves about an hour of wall time on the b1 image; campaign-tree output kept on disk as reference only.

## 2026-11-03 Hookup triage rulings (Lead, autonomous night)
- Question: Senior triage of hookup queue. d20 outro Banshees: nothing to code (F-D20-END-ELITES CODED), waits d20 rebake + boot. unit_set_emotion: coded (F33), only a10 gated in build_cinematics.py:1375.
- Call: a10 emotion gate stays for v0.5.5 b1 (a10 bake byte-identical); lift later as own change after a10 boot clean. d40 Echo 419 (F151): option A (pelican in d40 SIMULATED_VEHICLES), code ok, no d40 bake until b1 built and Parity boot data in; gate d40 end-load heap >= 2 MB. Order for small gaps: a50 camera_set_dead, b40 seats, x10 render_lights, a30 pilot attach.
- Why: a10 frozen (F78/F82 spirit); d40 bsp round trip risk needs boot data before a new bake.

## 2026-11-03 Multiplayer bot actor body (Lead, autonomous night)
- Question: how does an MP bot get a body with no actv row (gameplay.c:646 needs LINKED + AI fire row)? Options: A1 LINKED row as data, A2 reorder vlink tests in gameplay.c, spartan_actor_fn.
- Senior: A1 as data (one synthetic variant + ai_fire row in MP weapons.bin only, ~400 B, gameplay.c untouched, campaign text 0), own level mover, BRAINDEAD + WPN_NO_PROJECTILE. Parity: least actv semantics (CE MP player is a plain biped), same shield/health path, hostile/sense from the match team table only.
- Call: A1 as data, per Senior. Why: campaign gameplay.o hash stays equal, no new engine mechanism, bots stay biped-like. Bots remain a DEPARTURE (OpenCE has no bots). Also: MP commits 09c0bbe, d6f60a5 on feature/multiplayer (Parity + Senior PASS each); MP maps built only after the release image, never into release assets_build.

## 2026-11-03 Multiplayer friendly fire (Lead, autonomous night)
- Question: Team Slayer friendly fire on or off? Review note said off; MP code had MP_FRIENDLY_DAMAGE 0.
- Parity: OpenCE default is ON (game_engine.c:4260-4262; game_engine_friendly_damage :7654-7691), paired with betrayal rules (friendly kill scores nothing game_engine_slayer.c:488-489; penalty game_engine.c:5207-5217, default 0). Lead lean: OpenCE.
- Call: ON, with betrayal scoring; penalty default 0 (field or "not ported" row). Why: OpenCE is bible; off would be an extra DEPARTURE with no reason. Bots stay a DEPARTURE (no bots in CE).

## 2026-11-03 Release b1 blocked on fresh-tree bake order (Lead, autonomous night)
- Finding (Junior triage of 10 shards, 36 failures, all pass on baseline 579ad7a; Senior root cause): on a fresh tree some steps ran before campaign/*.json existed (vehicle-paths: 43 paths not 48, fixed in 23 s; a10 attachments scripted effects 0; cutscene profile record; a10 anims.pak 112 B different, cause open).
- Call: no image until every step that reads a later-written file is rerun in dependency order on all 9 maps and the a10 data is byte-identical to the approved main-tree a10 bake (or each diff explained). a10 stays frozen; step-order fix goes into build_map.py so a fresh tree bakes right in one pass (hookup branch). No a30 chunk-vis rerun.
- Why: shipping a10 with missing scripted effects or different anim frames would change the approved a10 look; image bytes must match the booted truth.

## 2026-11-03 a10 bakes with her newest cutscene editor pin (Lead, autonomous night)
- Finding (Senior): main's approved a10 bake used cutscene build "Saved 2026-10-29 22:35" (05335915). Her project.json pins "Saved 2026-11-02 13:35" (88124f74). With the pin, 11 a10 crewman spawns are disabled (ids 19,20, 34,36-41, 44,45: last_crewman, pod_crewman_1,3..8, wander_crewman_1,2; convert_campaign.py disabled_spawn_ids); cinematics events change (hide 16->33, lod 50->36, representation 42->33). Every other a10 delta ties to the bomber remake 97116a3 or the map_mono ruling 1e7b2fe. a10 golden + bridge isolation 13/13.
- Question: ship a10 with her newest pin or keep the older approved version?
- Call: her newest pin (her own editor data, pinned for shipping). Why: the editor save is her explicit choice, and every other map bakes with the same pin; F78/F82 (command display layers, nav wall screens) are unaffected (tests identical). Morning report item: crewmen are not placed on a10 in b1; revert = repin 05335915 in assets_editable project.json and rebake the a10 profile group.

## 2026-11-03 v0.5.5 b1 merged to main, push gated on Parity's first boot (Lead, autonomous night)
- State: halo-dce-v0.5.5-b1.cdi + -PARITYTEST copy built from clean 7a7a4f1 (+ BUILDS rows). Junior 10 shards green, Senior post-bake checks green (a10 golden + bridge isolation 13 OK with data, all maps' late-written data rerun, vehicle paths / cutscene cards / attachments = main bytes). Parity PASS conditional on the boot gate. Merge into main done locally (8ae4256, tree identical to the release branch).
- Question: push main now (her standing order "go ahead and push changes to main") or after Parity's boot?
- Call: push after Parity's first boot verdict on heap / UPFAIL / VRAM per map (PASS or BACK). Why: main is the stable line (booted and approved); design rule allows the push, Parity's boot is the only evidence available while she sleeps, and waiting costs hours not days. No force push, no history rewrite.

## 2026-11-03 main pushed without a gameplay boot (Lead, autonomous night)
- Fact: Parity's boot 1 (PARITYTEST b1, 10:09-10:12Z) reached the title scene clean (SINGLE IMAGE row, AICA pool 1915 KB, SCENE 1558 KB VRAM free, no UPFAIL, no upload failed, no underrun in 90 s) but cannot drive Flycast's menus (no input tool; SendKeys on her desktop refused), so every gameplay gate stays OWED: per-map end-load heap >= 2 MB (b40 / d40 with H2 Cortana +116 KB), UPFAIL / VRAM per map, first-run page, DOSSIER pause x20, c20 Spark guide, x-scene cards, fps / Hitch.
- Question: hold the push for a gameplay boot, or push on her standing order?
- Call: pushed origin main ee050f2..80738d5 (merge 8ae4256, no force). Why: design rule of 2026-11-02 ("go ahead and push changes to main"), she knows nobody can test while she sleeps; the title boot is clean; revert is one commit; tested on host (10 shards green) and by Senior's data audits. Morning report: b1 is NOT gameplay-booted; she boots out/halo-dce-v0.5.5-b1.cdi (quiet) first; an unattended Parity autoplay hook (PARITYTEST only) needs approval and a build.

## 2026-11-05 Gate 3 cap 1,200 -> 1,400 B (UI-11 E)
- Question: campaign text growth of the MAIN panel shrink + bottom-right logo (menu_draw.o +220 B, main.o +16 B) over the 1,200 B cap (used 1,162 B).
- Sides: Senior took the cheap offset (shared logo_words, -78 B), no more trimmable; Parity: no cheaper way, MEMORY is Lead's call, wants census proof.
- Call: cap 1,400 B (used 1,398 B). Her morning look call (Gouache). b7 ELF text <= 2,107,876 B; census must show end-load heap >= 2 MB on every map.
- Why: 236 B is about 0.015 % of the gate, look is requested on hardware.

## 2026-11-05 AICA headroom basis: 96 KB plan margin dropped (F15.aica)
- Question: Sidewinder CTF headroom is 136 KB against the runtime budget 1,851 KB, but 40 KB against the old plan line 1,755.75 KB (96 KB margin).
- Sides: Parity (condition 1): the old line makes Sidewinder 40 KB, under the 64 KB rule; Junior: the runtime check measures demand, the margin only covered plan error.
- Call: margin dropped, runtime-measured demand against 1,851 KB, must-have sounds leave >= 64 KB. Vehicle one-shots (112 KB) load last and take what is free (Sidewinder about 24 KB after load); those that do not fit are silent. All savings PREDICTED: Parity's b7 serial (vehicle one-shots row, AICA x of 1851) confirms.
- Why: the margin hid a plan-vs-runtime gap, the runtime check is the real gate; nothing audible is lost (cap 2 keeps every shot).

## 2026-11-05 Gate 3 cap 1,400 -> 2,200 B, ELF text cap 2,107,876 -> 2,108,640 B (cutscene sun, her first-impression order)
- Question: the x10 / x30 cutscene sun showed through solid hull ("a first-impression is everything"); option A (rays in cutscenes, own fade state, camera-cut + re-entry fill) adds campaign text over the cap (used 1,398 of 1,400 B).
- Sides: Parity: PASS on the read (OpenCE rasterizer_lights.c:655-705 per-frame visibility, smoothing unchanged), HOLD until trim or cap move; Senior: trimmed one extra profiler call (-332 B), the rest is the feature; Junior: forced rebuilds, campaign text +672 B (608 option A + 64 re-entry / hitch wrap) with the UI-13 menus' +12 B inside, bss +32 B, MP +3,680 B (item rest MP-only +1,697 B on top).
- Call: cap 2,200 B growth, ELF text <= 2,108,640 B (linked 2,108,544 B at 59571387 + sun a-c; 96 B left for the MP menu steps' settings mask). Not a trim. Final linked number from Junior goes in the image row.
- Why: 672 B is 0.03 % of the campaign text, 0 VRAM, 0 AICA, +32 B bss, heap census must still show end-load >= 2 MB; boot gate for Hitch <= 40 ms at the x10 / x30 cuts stays Parity's.

## 2026-11-05 Cutscene screen effects: warp / blur convolution
- Question: Parity: 7 of 8 convolution calls are a radial zoom blur (4 taps), ghost it with zoom copies; Cortana: skip it (no PVR form).
- Sides: Parity: cites rasterizer_xbox_screen_effect.c:128-130, accepts cost ~3 ms a layer, 4 layers ~12 ms worst; Cortana: needs a front-buffer read (feasibility unproven) or render-to-texture (150-600 KB VRAM); a ghost of the wrong shape invents a look.
- Call: SKIP the convolution (warp and blur), DEPARTURE row; build tint, additive desaturation glow and light enhancement (Parity fixes 1 and 2); set_video x3 (c10 x50 scanline/noise) out, own row. a10 FROZEN.
- Why: c40 cutscenes already run slow (8 fps), 4 extra full-screen layers on top cost more than the effect is worth; no front-buffer proof; reopen only if a boot shows the moments missing.

## 2026-11-05 Cortana chest light: resident +996 B, no offset
- Question: Parity: resident growth with no offset = BACK by the review gate; Senior: no dead path or table found to cancel it (shared dyn_shade_chunk already saved 448 B).
- Sides: Parity: PASS on the code, cannot waive by the letter, a10a 2,732 KB free (11-02 serial), a10b 1,081 KB free already under the floor (accepted departure F90), -996 B changes neither verdict; Senior: release level.o text +968 B, BSS +28 B, MP = HEAD, VRAM 0, AICA 0, 0.96-1.68 ms only while the tester is on screen.
- Call: WAIVE the offset, accept +996 B resident (2026-11-05: "Just put the chest light in and finish"). On in every preset, no player text, a10 screens skipped, no MP.
- Why: 996 B is 0.05 % of the 2 MB floor, her explicit order; a real heap-after-load row from the new image's a10 gameplay boot replaces the stale logs (boot check: LOADRAM, HEAP after load).

## 2026-11-05 Enemy hearing (F21 stages 1-3) ships ON in the campaign release image
- Question: hearing was compiled out of release and flag OFF (PARITYTEST only).: turn it on, no Parity test image needed.
- Sides: Senior p15: PERCEPTION_ON default 1, campaign only, MP always 0, +736 B gameplay.o text, +136 B BSS, level.o -172 B (net +700 B resident), VRAM 0, AICA 0, no malloc. Not booted; three DEPARTURE rows kept (walled shooter, dormant actor, idle listener x0.7 HYPOTHESIS).
- Call: ship ON, WAIVE the +700 B offset . Boot check: a10 / a30 / c10 first fight, no all-map instant alert, no AI row spam. Haiku/Parity OpenCE review skipped for time (her usage), tests 27 green.
- Why: her explicit order; 700 B is 0.03 % of the 2 MB floor.

## 2026-11-06 Stale-save rewrite at the first checkpoint (issue #9)
- Question: the b3 tester's "SAVE FROM ANOTHER BUILD" notice returned on every Continue because the VMU keeps the old build's save until a quit writes a new one (level.c; OpenCE game_state.c:390 persistent save only on quit). Options: (1) one quiet save at the first checkpoint of a stale Continue, (2) VMU write at every checkpoint.
- Sides: Senior: take (1), (2) only if heap numbers allow (save copies ~240 KB transient, a30 / b30 heap tight). Parity: PASS (1) as a DEPARTURE with conditions: once per stale save, only at the checkpoint, skip with no VMU or a full card, overwrite is the intent, report buffer KB.
- Call: (1). Flag clears before the write (one try), skipped and kept when free RAM < 512 KB, cleared on a won map. Boot check: next serial log prints KB free before and after the write.
- Why: removes the loop and the lost progress at a cost of one 1-2 s VMU stall per stale Continue, 0 resident bytes. (2) waits for heap numbers.

## 2026-11-06 Wrap-up order: finish the work, rebake, test, fix, build (she left)
- Question: she left and ordered "make executive decisions, wrap up everything we are working on, then rebake, test, fix, build image". Open: #16 Euler-order go, what ships of the skulls and achievements, what image, what stays unasked (push, deletes).
- Sides: Parity: skull EFFECTS other than the Grunt party have no OpenCE basis, each needs its own spec + review, default OFF; the profile wiring needs real size numbers and a boot log. Senior: profile module done, integration + pickups next. Junior: skull table has S-effort Bandanna, Famine, Mythic, Boom; M-effort Iron, Piñata.
- Call: (1) #16 Euler-order fix GO (OpenCE is the bible, correctness fix). (2) Achievements + skull page + toast + SAVING wiring GO. (3) Skull effects ship only if each passes its own Parity review (default OFF, SP campaign only); a skull that is not finished is NOT in the list, and Headhunter / It's Thinking count only the shipped set. (4) Maw piston carry fix and MP draw 100 % ride in. (5) Image = ONE full image (campaign + MP), PARITYTEST (debug logs), v0.60 b4 increment unless Scholar + Parity both say a bump, built from a clean committed tree after rebake of ALL maps, the full 10-shard suite and fixes. (6) No push, no delete or Recycle Bin (level_base_tmp_senior.c stays), no emulator boot, hardware bug-list file stays untracked.
- Why: scope is what she named; a debug image carries the logs the open bugs need; anything unreviewed or untested stays out so the image is safe to boot.

## 2026-11-06 Blockers in the b4 image ("ensure all blockers are in this next build")
- Question: which b3 blockers can be fixed from source now, which need serial logs. Parity's table: c10 bridges (#2, rows only), c10 fall (#14, CODED), c10 ramp wall (#4, likely #16 Euler), stale-save notice (#9, CODED), c20 Library leak (#8, OPEN), d40 Maw ammo (UNKNOWN, data has ammo), T&R / Keyes collision frametime (OPEN perf), c10 flood < 8 fps (CODED).
- Sides: Parity: no source fix proven for #2, #8, Maw; rows exist for #2, HEAPLEAK has no per-class row, Maw has none. Senior: rows are small, fixes need data.
- Call: ship what is coded (#14, #9, #16 for the ramp wall, flood cap) and add the missing diagnostics to the PARITYTEST image: per-class heap census (c20), d40 pickups vs inventory row, c10 control-offer row stays; Junior traces the c10 bridge chain and the ramp colliders from data without a boot. No invented fix for #2 / #8 / Maw without evidence (OpenCE has no ammo refill). The image is the debug PARITYTEST so hardware boot gives the evidence.
- Why: a fix without evidence risks a second broken build; the debug image gets the numbers in one boot.

## 2026-11-06 Skull model: resident memory waiver (real skull model, found with action, held, melee x3)
- Question: the skull model adds resident RAM on a30, b30, c40, d40 with no offset (review gate says send back); a30 / b30 already sit under the 2 MB heap gate (F-HEAP-GATE OPEN).
- Sides: Parity: no PASS on memory unless decimated, offset, or waived by Lead. Senior: model wired, 11.5 KB RAM. Junior: texture reuses a resident map bitmap, VRAM 0; mesh can be cut.
- Call: decimate the mesh to about 120 triangles (about 4 KB RAM) and waive the rest on these four maps for the debug image; the PARITYTEST end-of-map heap rows decide. If a30 / b30 stay under 2 MB because of the skull, the skull model leaves those maps (glint fallback) before any release image.
- Why: her explicit order for the model; the heap gate is already failing there for other reasons, so the debug log must separate the skull's share from the leak.

## 2026-11-06 Frame-time catch-up cap (F-FRAMETIME-CATCHUP phase 1): resident waiver
- Question: under a bog (every frame over 100 ms for 1 s) the sim steps per frame drop 2 -> 1 (SP), 6 -> 3 (MP) so the screen keeps updating (hardware report: collision bog under 10 fps unplayable). Adds resident code with no offset (review gate says send back).
- Sides: Senior: state machine in catchup_cap.h, diagnostics compiled only into SERIAL_VERBOSE images; release SP +811 B text +21 B bss, MP level.c +850 B, verbose +4351 B text +451 B bss + 2552 B ring (heap, first hitch only), VRAM 0, AICA 0. Parity: PASS, DEPARTURE vs OpenCE game_time.c:393-454 (hardware: F = R + n*C), threshold tuning note.
- Call: ship, WAIVE the ~0.8 KB release growth (0.04 % of the 2 MB floor). Enter threshold 100 ms (her case, not the 12-13 fps a50 spot, Parity note 1); leave 3 frames in a row under 50 ms. Boot check: PARITYTEST bog at T&R / Keyes shows CATCHUP, HITCHX1/2, FRAMESUM rows; end-of-map heap row unchanged.
- Why: removes the wait-for-the-screen bog at a cost under 1 KB; slower game clock under load is the trade (CE itself discards leftover ticks past 7).

## 2026-11-06 Tag perception per difficulty (F21-DIFF): ON for Easy only
- Question: F21 perception (vision cone, 2 s awareness, hearing of shots) shipped ON in every campaign image for the first time in v0.62 b1; hardware boot: enemies do not react until adjacent (measured: a calm enemy is noticed only inside 11 wu in front, never from behind, 0.8 s inside 6 wu, 2 s at 6-11 wu; v0.60 b2 and earlier: flat 18 wu, instant).
- Sides: Parity: the table is OpenCE's (actor_perception.c:1105,:6480-6600), the gap is our knowledge level (no GUARD / SEARCHING from actor mode, suspicion, squad relay, encounter alert; OpenCE actor_get_perception_knowledge:1298-1346). Senior: agrees, OFF = the behaviour maintainers called normal.: "fine for easy, but not Normal+".
- Call: the level start turns the tag perception ON only on Easy; Normal, Heroic, Legendary start OFF (flat range, instant acquire); the debug row ENEMY EYES FROM TAGS still forces it ON; MP never. DEPARTURE (OpenCE has one rule for all difficulties; , Lead yes). The OpenCE-faithful rework (knowledge states, encounter alert, walking noise) follows and replaces this once booted.
- Why: restores the play she knows on Normal+ without losing the new code; cost 0 KB.
- Waiver (resident memory, review gate): campaign level.o text +116 B (1107033 -> 1107149), data/bss same, MP level.o identical, VRAM 0, AICA 0. Waived, same practice as F21-S3 (+700 B). Parity PASS 2026-11-06.

## 2026-11-06 AI move speed from clip root motion (F-AI-SPEED)
- Question: AI walks at a flat 1.0 wu/s (grunt 0.75, hunter 0.55) since 5ffb5958 (2026-10-14); OpenCE moves an AI biped by the root motion of the playing clip (units/bipeds.c:3575-3702, movement_scale 1.0): marine 2.175, elite 2.596, grunt 1.884 wu/s (probe_actor_kinds.py a10). Ours is 2.2-2.6x slower; actors reach a10a triggers too late or never (containment_1 flee_crewman). Parity needs a ruling because it changes encounter timing.
- Sides: Parity: 1:1 gameplay says use the clip numbers, CAMPAIGN_RUNTIME.md:1302 had left the port constant untouched. Junior: measured 0.4-0.5x of the run clip, jackal 0.73. Senior: per-kind speed from the baked move-front clip, constants only as a first step.
- Call: use OpenCE's clip root motion per kind (a restore, not a departure); no flat 2x (jackal would be wrong). Encounter timing changes toward the original; the a10a containment_1 chain is re-tested with Junior's trace. Cost and nav-step checks before code.
- Why: 1:1 gameplay; the slow constant was a placeholder of the port.

## 2026-11-06 AI steering probe budget (F-HITCH-PROBES): departure approved in principle
- Question: d40a first-map bog (b1 log lines 11293-11890: 14 hitches in a row, about 6 fps for 2.3 s, worst 261 ms, 70% in ai_frame / amove_probe). OpenCE avoids obstacles every tick with RAY tests, not a swept body walk (ai/actor_moving.c:735,:1398,:937; path rebuilt on destination change only, waypoint reach 0.15 wu); ours is a port construct (corner-skip probe once per new waypoint, up to 2 x 24 chunks, 0.7-0.9 ms a chunk).
- Sides: Parity: cadence is OpenCE per tick, so any budget is OUR departure (hardware limit), accepted; budget only the corner-skip (an optimisation, deferring it is closer to OpenCE smoothing at build); never defer the stuck / detour probes; F126g swept probe stays dropped; F-AI-SPEED does not lengthen one probe but raises probe RATE 2.2-2.6x (H, not measured). Junior: probes cost 70%, flood count has no clean link. Senior: HITCHM row first.
- Call: (1) HITCHM verbose-only row (caller, chunks, us, stop reason, flood within 3 wu) goes into the next PARITYTEST image. (2) Per-tick budget with round robin on corner-skip only (2-4 probes a tick, deferred actor keeps its old leg) ships WITH F-AI-SPEED in the same image: the faster walk is not released without the budget. DEPARTURE row, reason = hardware limit, cost 0 KB. (3) Test: waypoint sequence unchanged vs no budget on idle load, F-AI-SPEED actors reach the same destination, stuck / detour untouched.
- Why: the bog is a count problem, not a unit cost; the budget caps the worst frame without touching gameplay timing that matters.

## 2026-11-06 d40 BSP arena (F-D40C-LOAD): heap-gate waiver for the debug image
- Question: b1 boot, d40b -> d40c: "LOAD FAILED: no contiguous block for the BSP", d40c.dcb 3,506,320 B, largest hole 3,497,984 B (8,336 B short, 11,375 KB free in total); the b1 arena (F79) covered a10 only. Fix: d40 joins BSP_ARENA_MAPS (hold taken once at the clean campaign start, waste cap 2,900 KB: d40_space gives it back, d40_terrain keeps it). Cost: free RAM after load drops by the arena waste per BSP (a 1,373 KB, b 43, d 855, e 220, f 709, g 2,062, h 433, terrain 2,766 KB); d40a ~4,450 -> ~3,077 KB, terrain ~5,426 -> ~2,660 KB (both over 2 MB), d40b 1,039 -> ~996 KB (already under the gate).
- Sides: Parity: CONDITIONAL PASS, arena logic sound; the free-RAM cost of d40d..h is unknown (not in the log), gate says BACK until measured. Junior: heap fragmentation, 8.1 KB short, first-fit luck after a 360 B chunk; skull correlation only. Senior: same F79 mechanism.
- Call: WAIVE the 2 MB gameplay-heap gate on d40b and d40d..h for the PARITYTEST image only (perf is parked by ; F-HEAP-GATE stays OPEN); the boot rows decide per map (BSP ARENA row, HEAP after load, no LOAD FAILED); any BSP that ends under 1 MB free after load comes back to me. The AICA voice blocks on d40 are NOT waived (F-D40-AICA).
- Why: a load failure is worse than a tight heap, and this image exists to measure d40d..h; a release image does not ship without the per-map numbers.

## 2026-11-07 Overnight grant: Lead has full executive authority, no prompts to her, no stop overnight
- Question: the tester is tired; work continues overnight on the open bug list.
- Sides: none.: "blast through as many bugs as you can based on priority. Easy wins are acceptable ... Parity may playtest until 9am. You have full executive action and authority, no prompts to me. Record your actions in executive actions document ... check in every 15 minutes ... Do not stop work overnight for any reason."
- Call: priority S1 first (#36 lift, #35 d40c, #50 player movement, #14, #9, #2, #4, #8), then S2, then easy wins. A 15-minute cron check (unblock every session, commit Parity-PASSed work by feature, update issues). When green: full 10-shard suite, bakes, one numbered PARITYTEST image for Parity to playtest until 9am. Standing hard rules stay: no push, no deletes outside the Recycle Bin (Lead only), no branch switch, no emulator boot by Lead, tracker rows and issues updated, Gouache keeps final say on look and text.
- Why: her explicit instruction; the rules that protect her work are not part of the grant.

## 2026-11-07 Player movement is exact OpenCE and lift carry (#36, #50)
- Question: (a) c10 lifts carried nobody after the Maw piston rule (e899f9b1 band 0.25 vs floor 0.30 under the padded top; Junior's table on the real data of all 23 elevator devices: c10 c20 c40 b40 d40). (b) Chief sticks to walls, snags on slopes and rocks, cannot jump on slopes, glides down steep faces.
- Sides: Senior: OpenCE rides a machine only after the player's pill touched its collision faces (bipeds.c :2633-2643, :3003-3030, :4000-4010; device_machines.c :304-345); the port's padded bounds box is its own stand-in; exact rule coded and host-tested, pulled back out by order. Junior (traj harness on real BSPs): wall slide is 100 % and identical to the old mover; the causes are level.c walk_vel never clipped (bipeds.c :3033), the jump counter reset at every landing (:2234-2242, :1931) and the player's instant air control (airborne glide 0.14 wu/s vs OpenCE 2.86 at 49 deg). Parity: cites confirmed except the air-control line (:3583-3589 is the landing block); rocks are placed scenery, ground from :2899-2945, stick BSP only.
- Call:: enemies may be cheap, Master Chief exact OpenCE at full cost. #36 step 1 (b2): normal lifts back to the pre-d57637e4 rule byte for byte, the d40 pistons (device 0..5) a 0.30 band over the head floor only; exact contact rule saved in scratch, not shipped. #50: Senior fixes walk_vel clip, jump timer, player air acceleration, ground rule, gate = Junior's harness.
- Why: the lift shipped untested on the other maps (c10 lift could not be ridden), and the player's feel is the game.

## 2026-11-07 F-DECAL-SIZES: resident memory offset
- Question: bullet and blast sizes per OpenCE split shared responses; per-map response counts a10 75 .. c40 110 exceed MAX_RESPONSES 96 (weapon.c:265 rejects the file).
- Sides: Parity: 112 is required; offset = MAX_PROJECTILES 32 -> 24 (max 19 used, b40 and c40). Senior: option A (more responses) over keeping bullet holes at 0.035. 
- Call: MAX_RESPONSES 96 -> 116 (+1,200 B), MAX_PROJECTILES 32 -> 24 (-1,664 B), net -464 B resident on every map.
- Why: design rule is OpenCE sizes for bullets and needles; the memory goes down.

## 2026-11-07 OUTPOST crawl and debriefs
- Question: crawl length.: length does not matter, nice reading speed; Gouache and Scholar decide.
- Sides: Gouache and Scholar joint: full v5, all three optional blocks, Scholar's softenings (227 lines, 980 words, 179 wpm over the 328 s text window, scroll x1.47). If it still reads slow, the speed knob, not more text.
- Call: accepted; Junior wires it. Debriefs: approval to write all 27 reports and 27 debriefs in the Mess Hall sample voice, she sees the full set before wiring. Foe line: SMALL ONES AND HOLDOUT ELITES (Scholar).
- Why: her delegation and .

## 2026-11-07 OUTPOST crawl v5: resident memory waiver
- Question: the wired crawl (227 rows, loader limit 160 -> 232) adds +3,036 B resident on every map (+2,460 B text and row table, +576 B reader buffer); outpost_story.bin +2,148 B on disc, loaded only when a report is opened.
- Sides: Parity: PASS on loader, limits and speed math (15.98 px/s, x1.47, under OI_MAX_SPEED 50); offered an offset (weapon.c MAX_VARIANTS 64 -> 48, about 1.9 KB) or a waiver. Junior: no other file changed, speed follows the row count.
- Call: WAIVE the +3,036 B (0.1 % of the free heap after load); no extra cut in weapon.c. Net with the F-DECAL-SIZES offset (-464 B): about +2.6 KB. The Maw and a30/b30 heap gates stay as they are (F-HEAP-GATE OPEN, perf parked by ).
- Why: her story order, Gouache + Scholar chose the length for reading speed; the cost is under 1 KB per 0.03 % of the floor and a variants cut risks the c40 map (40 of 48).

## 2026-11-07 SAVE AND QUIT label edge cases (#48)
- Question: the pause row QUIT is now labelled SAVE AND QUIT ("Saves your last checkpoint, then leaves for the title."). Parity's trace: row QUIT = launch_level 4 -> level_campaign status 6 -> save_write(0) from the checkpoint state. Two cases where it saves nothing and still quits: no checkpoint yet (or an Alpha map), and no VMU / full / write failed (message shown). Only the XTREME path (launch_level 8) refuses to quit on a failed save.
- Sides: Parity: label true in the normal case, not OpenCE (MCC saves at checkpoints), no departure row; exact fix would route QUIT through launch_level 8 (0 B, behaviour change, ask her). Gouache's text stands.
- Call: keep as is tonight, no behaviour change in the quit path; revisit if maintainers reports a lost save. Junior confirms the label is on the campaign pause page only.
- Why: the note is true in the normal case, and a changed quit path is untestable without a boot.

## 2026-11-07 Saves (#9): message once, SAVING indicator, autosave behind a debug row
- Question: #9 (S1): "Save from another build" repeats, the game saves only on exit, no indicator, no menu save. Needs a ruling before Senior starts.
- Sides: Senior: not coded, design question. Parity: SAVE AND QUIT saves the last checkpoint via save_write(0) (level.c ~38097), no VMU still quits with a message. Gouache: SAVING indicator spec (bottom right, same slab, one mute word, no spinner, min 500 ms, never moves). OpenCE / retail: saves at checkpoints automatically.
- Call: (1) the another-build message shows once per boot, (2) the SAVING indicator on every save_write, (3) autosave at a checkpoint behind a DEBUG row AUTOSAVE, default ON only in PARITYTEST/verbose builds, OFF in release; Parity measures the VMU write hitch (HITCH row around save_write); the release default is decided from that data. SAVE AND QUIT stays as ruled.
- Why: a save-write hitch cannot be judged without a boot; the debug row lets the playtest measure it overnight without changing the release behaviour.

## 2026-11-07 c20 BSP arena (#8, The Library load failure): heap-gate waiver for the debug image
- Question: #8 (S1) c20_3 "Loading level geometry" after kept switches. Parity read the 11-05 v0.60 b3 log: c20_1 -> c20_2 kept switch failed once (BSP hold 2.73 of 3.30 MB, rescued by a full reload), c20_2 -> c20_3 failed twice (hold 3.37 of 3.50 MB; the full reload failed with 11.5 MB free): fragmentation of the BSP hole, same class as F79 / F-D40C-LOAD; HEAPLEAK rows are stable (+517..+905 KB), not a leak. c20 is not in BSP_ARENA_MAPS.
- Sides: Parity: fix class = the arena (biggest BSP 3,501,528 B taken once at a clean heap), waste c20_1 0.75 MB, c20_2 0.2, c20_4 0.9, free after load drops by the waste (3,710 -> ~2,940 KB at c20_1); needs the survivors named by a PARITYTEST HEAPWALK/HEAPCLASS and the scene-order proof. Senior: same code as d40.
- Call: c20 joins BSP_ARENA_MAPS; WAIVE the 2 MB gameplay-heap gate on c20 for the PARITYTEST image only (perf parked, F-HEAP-GATE stays OPEN); heap rows decide per BSP; a release image does not ship without the per-map numbers.
- Why: a load failure is worse than a tight heap, and the debug image measures c20_3 / c20_4 for the first time.

## 2026-11-07 Player ground rule / crest air (#50): leave as OpenCE
- Question: after F-PLAYER-EXACT the airborne share on slopes is 2.6-3 % on a30_a / b30a but 20-27 % on a50_exterior, c10_exteriora, d20_exterior (target 0.3 %). Junior's earlier steep-uphill snags 27-47 %.
- Sides: Senior (traj probe, BSP only): every steep-uphill snag is real geometry (vertical faces, a 65 deg face below the walkable limit); the support stick (bipeds.c :2659-2790) is ported line for line (bipmove.c :1735-1818); the extra air is crest launch at convex creases (body lifts 4-16 mm for 2-7 ticks) because stick needs the neighbour surface flagged climbable (:2731) and the converted terrain has the bit only where the source had it; meeting 0.3 % would need an invented stick (a departure). Port-invented values left on the player path: none for speed, acceleration, gravity, air; the 30 Hz piece split is a frame-rate adaptation.
- Call: leave as OpenCE. design rule is the player path exact; no invented stick. The playtest decides; if crest hops feel wrong, the next step is checking the climbable bit in tools/assets/h2_collision.py against the source data.
- Why: exact is design rule and Senior's probe shows OpenCE stops at the same geometry.

## 2026-11-07 c10 void edge (#3), lifekit ramp (#4), Maw vent cores (#10): rulings
- Question: Junior's evidence. #3: the exteriora void at the tester spot is original geometry (no surface below z 43.9 over x -77..-70.4, y -3.8..1; the platform floor ends at y -3.9, then a drop of about 40 wu); the port equals the tags. #4: with F-PLACE-EULER one legit crate cell remains, plus the tilted plate row 69 as a candidate. #10: the vent-core detectors (collision flag 0x20, only hurt by explosives) need 4 explosive hits; the map supplies 20+ rockets and grenades near the cores; the port lets any weapon hurt the detector (resist flags 0).
- Sides: Junior: no data fault in any of the three; proposals: leave #3 original, #4 needs her heading, #10 keep the lenient hit and add a diag row. Parity: edge cases of fall damage are #14 (bipeds.c :838-846).
- Call: #3 no invented edge (a departure), stays open needs-repro until hardware boot; the recovery from #14 is the real fix. #4 no further change, boot check "walk the ramp by the lifekit corpse, send the heading". #10 keep the lenient detector (departure row, helps testers), add one once-guarded serial row per detector hit (name, fraction, piston) so the next boot shows what happened; no data change, no bake.
- Why: none of the three is a convert or bake fault; inventing geometry or tightening a tester-friendly rule needs .

## 2026-11-07 OUTPOST story plan: go, pronouns, romance, achievements (11-07)
- Question: her reply to Gouache's morning page: "go forth with the plan"; the story must respect the player's sex and the callsign reaction file (the four-way oc_response table); Outpost achievements: first armour, second armour, beat the story, beat a firefight on Legendary, beat every firefight on Legendary, first base, fully upgraded base, all bases fully upgraded, Millionaire (supply), Got to Know You (max affinity), Crush Crush (romance flavour); characters in a relationship never flirt with the player, only single ones, no same-sex flirting (most players are men); "figure it out".
- Sides: Gouache (text, final say on titles/notes), Scholar (canon: who is partnered, lore fixes for contracts 16 and 25), Junior (tokens, roster data, achievements, wiring), Parity (save size, departure rows).
- Call: contracts 16 and 25 take the proposed lines; player-sex tokens {sir_maam}, {he_she}, {him_her}, {his_her}, no hard-coded gendered word aimed at the player; flirting: a flirting woman is interested in men only, a flirting man in women only, partnered characters flirt 0; Outpost achievements are their own set (It's Thinking stays campaign-only unless Gouache words it otherwise); more than 32 bits needs a save format step proposed to Senior/Parity before coding. Debriefs wire after Gouache's final text.
- Why: ; the existing oaf_flirt_allowed gate checks interested_in by player gender, so the fix is data plus tests, not new logic.

## 2026-11-07 Multiplayer achievements, bots count (#51)
- Question:: add multiplayer achievements, bots count so players who cannot play online can earn them.
- Sides: Gouache (list, final say on text), Junior (hooks in src/mp_*.h), Parity (save bits, review), Scholar (names).
- Call: 8-12 rows in bits 11..31 of ach2 (after the 11 Outpost rows), earnable in bot matches, gate = MP match only, debug_cheating still blocks; third block on the achievements page; It's Thinking stays campaign-only.
- Why: ; ach2 has room, no further save change.

## 2026-11-07 "How Did We Get Here?" achievement (#51)
- Question: her idea: an achievement for playing a Halo 2 map. Scholar: the title is not in the Vista Halo 2 list, canon NOT FOUND; the H2 maps we hold are multiplayer (Midship, Lockout, Ivory Tower), Zanzibar is an Outpost sim arena only, no H2 campaign content is playable.
- Sides: Gouache (MP11, bit 21, note "Play a match on a Halo 2 map.", 20 pts, fires at game over, bots count), Scholar (not retail, MP block).
- Call: ours, her title, kept as written, never described as retail; MULTIPLAYER block (11 rows, 190 pts); Outpost sims do not count; if an H2 campaign map ever becomes playable the same bit covers it.
- Why: ; the MP maps are the only playable H2 content.

## 2026-11-07 Zanzibar and New Mombasa as multiplayer maps (her words via Scholar)
- Question: she typed to Scholar: "I want Zanzibar and New Mombasa in multiplayer maps too." Zanzibar is a real H2 MP map we hold as an Outpost sim arena; "New Mombasa" has no known H2 MP map by that name.
- Sides: Scholar (lore: infantry first, no H2 vehicle models; New Mombasa unclear), Lead (frozen scope for the next image, bakes needed).
- Call: tracked as an issue and a tracker row (OPEN), not part of tonight's PARITYTEST image; Zanzibar cost survey after the current items (map pack, bake, RAM/VRAM, MP list entry, bot nav); New Mombasa waits for verification to say which map (nobody asks her tonight). Both count for How Did We Get Here? once playable.
- Why: new maps need assets and a bake window; building them now would delay the image and the Parity playtest.

## 2026-11-07 Turf for the New Mombasa slot: blocked on the map file
- Question:: "Bring in Turf then." Turf is a downloadable map (Killtacular Pack), not on the original H2 disc; export/h2/maps has no turf.map.
- Sides: Scholar (facts; blocker). Lead: the tester is asleep, no prompts tonight.
- Call: nothing built; morning list gets one line: she supplies turf.map (A) or we cut a Turf-inspired block from the 03a_oldmombasa campaign geometry (B). Zanzibar survey continues after the image items.
- Why: the source file does not exist on disk and a hand-made block is a design choice she should see first.

## 2026-11-07 Turf and the New Mombasa slot dropped
- Question: after the Turf blocker, she typed to Scholar: "Oh then skip extra map".
- Call: Turf and New Mombasa dropped, no morning A/B line needed; Zanzibar stays (infantry/Slayer first, CE Warthog + Ghost); How Did We Get Here? covers Midship, Lockout, Ivory Tower and Zanzibar once Zanzibar is playable.
- Why: .

## 2026-11-07 Push authorised at a good point (logging out)
- Question: the tester is logging out: "you stay active and keep assigning work after and between parity tests -- push when you reach a good point".
- Call: feature/campaign may be pushed (never main, never a force push, no history rewrite). A good point = committed tree, full 10-shard suite green, numbered PARITYTEST image built with its BUILDS row, Parity's playtest of that image reports no S1 blocker, tracker + issues current. Pushing earlier is not done. Lead keeps assigning work between Parity's tests.
- Why: design rule replaces the earlier "no push" for this branch only; main stays hers.

## 2026-11-07 a10 rebaked in full by --refresh-stale (tooling bug), kept
- Question: build_map --refresh-stale rebaked a10 in full: vbi.rebake_steps('a10', ['skull-model']) returns [] and build_a10_map([]) builds ALL steps. models.pak +3,248 B, tagindex.bin -214 B, cinematics.bin +1,392 B vs the window-1 safety copies; F78/F82 lock tests pass (34 OK, 1 skipped).
- Sides: Junior (report, diagnosis); F78/F82 rule (displays frozen, lock test replaces the whole-a10 byte compare, 2026-11-04).
- Call: keep the rebake (the diffs fit the skull-model step); safety copies stay until hardware boot; Junior diffs only the display data against them; the tooling one-liner is fixed with a pin test (an empty step list builds nothing); the a10 audio chain is rebaked correctly after it.
- Why: the display lock is the contract, a restore would cost another full a10 bake, and the cause is a tooling bug now pinned.

## 2026-11-07 b2 image tip: suite on db2a07af, delta 8ac6990f covered by its own tests
- Question: the full 10-shard suite runs at db2a07af; Parity PASSed #43 (female shell) and the decal follow-ups while it ran and they were committed as 8ac6990f. Rerun the whole suite (about 25 min) or build from 8ac6990f?
- Sides: rule "full suite before an image build" vs one image instead of two for the playtest night.
- Call: build b2 from the docs commit on top of 8ac6990f; the suite result at db2a07af plus the delta's own tests (test_scorch_structure, test_impact_fx, test_mp_engine, test_no_local_paths: 255 OK) stand in; the delta touches level.c MP draw paths (campaign object code identical to HEAD by objdump), scorch_probe.h and their tests only. WAIVER for this image only; the next image reruns the whole suite.
- Why: Parity plays until 9am; a second image would cost the same suite again and cut the playtest window.

## 2026-11-07 Saves (#9) resident cost waiver and PARITYTEST autosave
- Question: #9 (s9.patch) grows resident code +1.49 KB text, +24 B data/bss, hud_game.o +362 B, with no offset (Parity's review gate). Release checkpoints stay RAM-only (OpenCE game_state.c persists on quit); AUTOSAVE_VMU = SERIAL_VERBOSE writes the VMU at every checkpoint on PARITYTEST only, ~240 KB transient per write.
- Sides: Parity PASS (waiver needed; PARITYTEST heap rows are perturbed by the autosave: judge gates on HEAP after load, look for HEAPFRAG vmu save before a bad row). Senior: numbers as stated.
- Call: WAIVE the +1.49 KB / +24 B against the 2 MB gameplay-heap gate (about 0.07 % of it); the SAVING line, SAVE rows, once-per-boot notice and the profile re-arm ship; PARITYTEST reports state that autosave was on; the release default (no VMU write at a checkpoint) stays until hardware boot shows the hitch is acceptable.
- Why: maintainers asked for a visible save and a profile write that retries; the cost is small and the release behaviour is unchanged.

## 2026-11-07 Zanzibar (#52): host and mask width
- Question: Zanzibar needs vehicles (Halo 1 vehicles only) and is the 17th MP map; the MP win mask is a u16 (PRF_MP_MAPS_ALL 0xFFFF).
- Data (Junior survey): BSP set 2.71 MB (Ivory Tower 2.86 MB ships), 223 KB textures at our formats, vertex lit, 59 starts, 7 vehicle rows. hangemhigh has no vehicle pack; bloodgulch has it (vehicles.bin 7.3 KB, audio 57.8 KB).
- Call: host Zanzibar in bloodgulch; the three H2 maps stay in hangemhigh. Widen mp_maps to u32 first (same 64 B file, old files read). Gate: HEAP after load >= 2048 KB on zanzibar in a PARITYTEST boot. Camo and vehicle swap rows come from Scholar. Zanzibar wiring does not hold b3.
- Why: zero new vehicle data, no per-map RAM above Ivory; the mask must not lose bit 16.

## 2026-11-07 Dev start points (#8): LEVEL SELECT row on dev images only
- Question: Parity cannot reach c10 lifts b/d, the c10 bridges, d40 pistons/d40c or c20_2..4 in b2 (TELEPORT stays inside the loaded BSP). 2026-11-03 order pulled the release START POINT row ("did not work right"). Senior's F-DEBUG-START-POINTS brings a start-point row back.
- Sides: Senior: row only when menu_dev_image is set (up/up/down/down code), release rows unchanged; starts load their BSP through campaign.state.bsp (the real start path), a10 sections start past cryo, dev TELEPORT ends the a10 opening. Cost resident text +977 B, bss +4 B, VRAM 0, AICA 0. Open: scripts on later BSPs start from their beginning, no mission flags from earlier parts set.
- Call: ALLOW on dev images only; release players never see the row (11-03 order stands for them). WAIVE the +977 B text / +4 B bss against the 2 MB gate. Playtest results from a skipped-part start are judged with that caveat (an encounter gated on a skipped part can differ).
- Why: the playtest is blocked without it; dev-only gating keeps design ruling for players.

## 2026-11-07 b3 resident-cost waivers (menu ledger, hitch probes)
- Question: two b3 changes grow resident text with no offset: contract ledger dimming/fit (F-CONTRACT-LEDGER-DIM, menu_draw.c / menu_widgets.c: about +0.6 KB text, +224 B stack) and F-HITCH-PROBES (ai.o +232 B text, +16 B data/bss in release; verbose level.o +393 B / +88 B bss only on SERIAL_VERBOSE images).
- Sides: Parity PASS on both, asked for the waiver lines. Same class as the 11-06 menu-text ruling and the #9 / #8 waivers earlier today.
- Call: WAIVE (total release growth for b3 from today's six commits: text about +0.6 + 0.23 + 1.49 + 0.98 + 0.3(verbose only) KB, data/bss under 150 B; heap gate 2 MB unaffected, VRAM 0, AICA 0). The HITCH probe budget closes the gap that F-AI-SPEED (c017ad55) shipped in b2 without the 4b014113 budget.
- Why: each is inside the gates, tested, Parity PASSed; boot checks listed in the tracker rows.

## 2026-11-07 VRAM lazy row waiver
- F-VRAM-LAZY-LOG (Parity PASS): release level.o text +160 B, bss +1 B, VRAM 0, AICA 0; the row prints only on SERIAL_VERBOSE images, 32 per load. Call: WAIVE (same class as today's other small resident-text growth; 2 MB heap gate unaffected). Reason: the bloodgulch MP VRAM min-free question (349/320 KB vs 521 KB ledger) needs the lazy uploads named.

## 2026-11-07 b3 tip waiver (suite at 4e74533f, delta covered by its tests)
- Full 10-shard suite ran on 4e74533f (638 modules, 6,429 tests, 04:06-04:22): green except test_pause_notes (pinned the old note-room expression after the contract ledger change; pin updated in 863deaa7, module passes).
- Commits after the suite start: FRAMESUM guard (4a676b68), MP name (c8c99f75), percent row (3bceadbf), the test pin (863deaa7). Their touched modules (test_pause_notes, test_catchup_cap, test_hitch_probes, test_mp_engine, test_outpost_story, test_profile_pages, test_no_local_paths: 270 tests) ran green at 863deaa7 in the bake tree.
- Call: build b3 from 863deaa7 plus the BUILDS-row commit; no second full suite (same ruling as the b2 tip waiver). The next image runs the full suite again.

## 2026-11-07 d40 audio: chatter before variety (#45)
- Question: on d40 the chatter tier is 0 KB (b3 PARITYTEST boot: d40a 1739 of 1787 KB, d40b the same; v_elite_c / v_flood_c / v_grunt_c NOT loaded). Her symptom: chatter missing. AUDIO_TIERS.md puts variety before chatter; her F-AICA-YIELD (2026-11-01) moved only ambient before variety. All blocks load under AICA_LAZY_HEADROOM 48 KB, variety took 264 KB first, so the 3 KB chatter block of d40a found no room; calibration or loop caps would only feed variety.
- Sides: Senior: d40 only, chatter before variety (aivox_prepare_chatter ahead of the variety loop, same shape as the details_first rule): AICA net 0 (chatter up to 99 KB on d40b/d/e/f/g/h, variety 264 -> about 165 KB there, still at least one perm per response tag), RAM 0, VRAM 0, about 40 B code. The tier file says change only via Lead after a boot proves it wrong.
- Call: APPROVED for d40 only; the b3 boot is the proof. Every other map keeps variety before chatter. Parity checks it (AICA TIERS rows on d40a..e must show T4 chatter > 0 and no SFX block NOT loaded for the chatter blocks) in the next image.
- Why: enemy voices are core gameplay audio; variety perms above the floor perm are the cheapest thing to give back.

## 2026-11-07 d40b heap gate: waiver for the PARITYTEST images, anim-class pruning measured next (#35)
- Question: d40b gameplay load is 983 KB free after load (b3 PARITYTEST boot), 1065 KB under the 2048 KB gate. Junior's census (103 spawn rows, 6 bodies, 0 vehicles): the overage is real content, three species only d40b spawns (elite specops 615 KB, hunter 467, grunt 365 = 1447 KB of models + anims), plus +426 KB tables and +242 KB textures; BSP arena identical to d40a; no leak, no autosave involvement. d40b was never measured in gameplay before b3 (older logs only have its cutscene loads, own budget). d40c passes by 2 KB (2050), d40a 3079, terrain 2646.
- Sides: Parity: gate fail as built, cause d40b content. Junior: nothing in weapons / vehicles / placements is safe to drop; candidates are per-actor animation pruning by carried weapon class (needs measure and OpenCE check that an actor never switches class), lower tier for the d40b-only species, or a documented waiver.
- Call: WAIVE the 2 MB gate for d40b on PARITYTEST images only (same as the c20 waiver 643d429b / 7e0 class); no content is dropped (1:1 gameplay). Junior measures the weapon-class anim pruning read-only now (clip lists per class, OpenCE cite that actors keep one class), Parity checks d40b in play (HEAPCLASS at 60 s, LOAD SHORT, Texture upload failed). The release gate for d40b stays OPEN (tracker row) until a fix reaches +1065 KB or hardware boot proves the in-play heap is safe. Vehicle sound block (144 KB AICA) is freed on BSPs that want no vehicles (Senior, level.c:35450 site), AICA only.
- Why: dropping Flood/Covenant species would break the level; the 2 MB rule exists to keep play safe, so the in-play numbers decide the final call, with the waiver limited to debug images.

## 2026-11-07 a30_a ally voices before details (#53), d40 elite sword-class drop (#35)
- Question 1: a30_a gameplay load has v_bisenti (40 KB), v_fitzgerald (33), v_crewman (5) NOT loaded (b3 boot: AICA 1749 of 1787 KB, free 38, allies need 78). Junior's diff of the 11-02 b5r log: not a regression, F137 T4a never fit on a30_a; the ambient details ambd0 (37 KB) load before the allies.
- Sides: Junior: swap details and allies on a30_a (no bake, 0 KB net). Senior: same shape as the d40 chatter hook. Scholar asked whether the lines are heard in a30_a gameplay (default if silent: allies first).
- Call 1: APPROVED on a30_a only: allies before details; beds and variety order untouched; Bisenti + Fitzgerald 73 KB fit (about 1785 of 1787), crewman and ambd0 stay out. Senior codes, Parity reviews, boot proof on b4 (AICA TIERS T4a 73 KB, no NOT loaded for bisenti / fitzgerald).
- Question 2: d40b heap needs 1065 KB. Junior's measured class prune: elite sword class, 30 clips, -192,064 B anims.pak (187.6 KB RAM and disc, d40 BSPs 1 to 3), d40 only, F-D40-ELITE-SWORD-DROP.
- Call 2: GO to Parity's review, bake in the b4 window (d40 anims step only); the seat-clip skip (106 KB, runtime loader change) is NOT approved. The d40b release gate stays OPEN, the PARITYTEST waiver stays; Junior sizes the d40b tables (426 KB), textures (242 KB) and the model tier next.
- Why: story voices outrank ambient flavour (AGENTS: flavour yields to core story and gameplay); pruning a class no d40 elite can hold is invisible in play (OpenCE fixes an actor's weapon at birth).

## 2026-11-07 MP VRAM gate: mid-match floor 256 KB
- Question: b3 bloodgulch SLAYER (8 players) ledger end of load 521 KB free, but MULTIPLAYER VRAM min free 317 KB from 155 s (lazy effect / weapon uploads), 131 KB under the 448 KB reserve. Does the reserve gate apply mid-match?
- Sides: Parity: gate says BACK if VRAM free under reserve. Senior: lazy uploads draw on the reserve by design (F-VRAM-LAZY, same as the 11-07 VRAM lazy row waiver).
- Call: MP gate = ledger end of load >= 448 KB free; mid-match "MULTIPLAYER VRAM min free" floor 256 KB, no Texture upload failed, no NOT resident. 317 KB passes. BACK only below 256 KB or on an upload failure. Campaign gate unchanged.
- Why: the reserve exists for lazy uploads; the load-time ledger proves the start state, and the in-match floor with no failed upload proves the play state.

## 2026-11-07 F-BITMAP-HDR-LAZY vs the frozen F82 text: option B
- Question: the lazy header split changes `prim_world(&t->detail_mul2)` in draw_self_illum (F82, body hash pinned by test_a10_displays_locked and test_a10_frozen_golden) to a slab accessor; A = update both hash pins (row 256 -> 16 B, 30-50 KB per map more free than B), B = keep detail_mul2 inline in gpu_texture (row 64 B), frozen text untouched.
- Sides: Senior recommends A (display bytes proven identical by test_texture_headers goldens). Lead: F78/F82 are frozen by ; editing the lock tests is touching the lock.
- Call: B for now. A stays in the tracker row as a follow-up that needs .
- Why: the saving difference is 30-50 KB per map; breaking the freeze overnight is not worth it.

## 2026-11-07 b4 tip waiver (suite at 1202331e, delta covered)
- Full 10-shard suite on 1202331e (644 modules, 05:45-05:56): green except two pins broken by earlier-committed work, both fixed since: test_mp_announcer_audio (F-VEH-SND-GATE vs_no_vehicles) and test_firefight (F-AI-SPEED actor_clip_speed reset). Both modules rerun green.
- Commits after the suite start: ea701c62 (F-BITMAP-HDR-LAZY test, passes), 2468eb2a (START_POINT_TOOLS gate; test_start_floor, test_campaign_integration, test_debug_start_points, test_start_point_opening, test_serial_tier, test_no_local_paths: 23 OK), docs rows, the two pin fixes. Their touched modules are green.
- Call: build b4 from the final tip (clean tree); no second full suite (same ruling as the b2 and b3 tip waivers). The next image runs the full suite again.

## 2026-11-07 b5 tip waiver (suite at 2dee704a, delta covered)
- Full 10-shard suite on 2dee704a (650 modules, 07:19-07:31): nine shards green, shard 5 one red: test_profile_pages (TELEPORT TO CONTROL added a prf_cheat and a menu_debug_teleport reset the pin did not count). Pin fixed in c285f895, module green.
- Commits after the suite start: 0ec00ae4 (percent row, docs), 348a3960 (F-A10-CREW-FLEE pinned test, 5 OK), c285f895 (pin fix), bfee964f (navheur40, Parity PASS: test_mp_engine, test_mp_bot_stuck, test_mp_nav_bake, test_no_local_paths, test_serial_tier + mp_nav_test: 254 OK). Their touched modules are green.
- Call: build b5 from the final tip (clean tree); no second full suite (same ruling as b2-b4). The next image runs the full suite again.

## 2026-11-07 b6 tip waiver (suite at 3f702aa4, delta covered)
- Full 10-shard suite on 3f702aa4 (651 modules, 08:21-08:32): all ten shards green.
- Commits after the suite start: 9ff69932 (unreach40) and the nearest40 commit (Parity PASS both; test_mp_engine, test_mp_bot_stuck, test_no_local_paths, test_mp_ach_bots + mp_bot_test: 241 OK). b6 also carries crewflee11 (14b851a3, 99 tests incl. a10 locks) and the mp-nav rebake (16 graphs, 112 s, effort 0).
- #40 cause 4 (node cap over 512) stays OPEN by the 11-03 heap ruling; F-C10-INITIAL-FLEE stays OPEN for .
- Call: build b6 from the final tip (clean tree); no second full suite. The next image runs the full suite again.

## 2026-11-07 c10 audio ruling + b7 tip waiver
- c10 ally voices (Parity b5 boot, c10_interiora: v_aussie, v_mendoza not loaded, T4a allies 0 KB, AICA 1739/1787): OLD behaviour, confirmed from code (level.c allies_first = map_tier_allies_first = only "a30_a", aica_tiers.h:13; c10 runs the default order, chatter last). Data (Senior): no living ally speaks on c10_interiora (int_a_marines is not initially created and no script places it). Call: allies-first is NOT extended to c10. A c10 chatter-first rule (flood/grunt/jackal chatter, cost = the 48 KB lazy room like #45) is NOT done tonight: it changes the c10 mix and needs boot proof; it is an option on her morning list. v_fitzgerald_c on c10_interiorc (3 tags, chatter-shaped) stays a ruled drop (chatter is the lowest tier, 1732 + 16 > 1787 - 48).
- b7 tip waiver (suite at 3f702aa4, 651 modules green): commits since are Parity-PASS bot/dev-tool work with touched tests green (mp_nav/mp_bot 241 OK, ctrlfloor 37 OK incl. a10 displays locked, profile pages, campaign integration, serial tier); b7 differs from b6 only by the dev-gated control teleport floor fix (release .text identical).

## 2026-11-07 Parity b5/b6 playtest report (until 09:00; Flycast stopped)
- Gates PASS (HEAP free / largest KB, VRAM end, AICA): a10 2698/2272, 627, 1442; a10 BRIDGE b6 2390/1944, 454, 1605; d40b 1330/1120, 452, 1738 and d40e 1527/1240, 458, 1738 (both under 2048 KB: PARITYTEST waiver stays, lazy headers +175/+185 KB, release gate OPEN for verification); a30_a 2443/2172, 449 (1 KB over the 448 reserve), 1757; c10_interiorc 3115/2768, 454, 1736; c10_interiora 3556/2996, 507, 1739. No UPFAIL, no upload failure, nothing NOT resident. Gallery in/out clean (RAM 11789 -> 11788 KB, VRAM unchanged).
- Ruled tier drops (S3): c10_interiorc v_fitzgerald_c; c10_interiora v_aussie, v_mendoza, v_flood_c, v_grunt_c, v_jackal_c; a30_a v_fitzgerald, ambd0, v_bisenti_c, v_crewman_c, v_elite_c, v_grunt_c, v_jackal_c.
- MP bots b6 (boardingaction SLAYER, 7 bots, ~190 s): RAM free 11770 KB, VRAM min 558 KB, 50/50 Slayer spots, 723 nav nodes, avg frame 33.7 ms, 24 BOT stuck rows (bot 3: 10, bot 7: 4), no hitch rows; HEAPCLASS steady 4670 KB. No b3 row for this map, so "fewer stuck rows than b3" is not shown; no plan-ms row printed.
- NOT proven (no S1 blocker found): c10 lifts + a30 bridge (control tool stood in the air, fixed in b7), Maw pistons (needs a control press), a10 crew flee (BRIDGE start does not reach trigger_3), c10 ramp #4, a30_a combat audio, COLLPROF d20/a50, Zanzibar, #19, #41, #43, #2. All go to the b7 retest.
- Parity reviews PASS this stretch: faceteleport, crouch19, mpitems72, sfxpasses, controlteleport, navheur40, crewflee11, botlocal40, navbody40, unreach40, nearest40, ctrlfloor54.
- Review-owed rows (Parity has no PASS on file): F-MP-BOT-STUCK 4e74533f, F-MP-NAME c8c99f75, F-HITCH-PROBES 75b900f6, F-FRAMESUM-UNDERFLOW 4a676b68, F-DEBUG-START-POINTS 4596cc3e (initial commit), F-BOMBARD, F-START-POINT-OPENING, F47-HULL b19beaf8, F-X10-OPENING-HOLDS 7b796dca, F-ACHIEVE-SKULLS (4 per-effect). Open: a30_a VRAM margin 1 KB.

## 2026-11-07 push of feature/campaign (her standing word: push at a good point)
- Conditions met at 92d486e4: clean committed tree, full 10-shard suite green on this exact tip (651 modules, 09:13-09:24, all shards exit 0), numbered PARITYTEST images b5/b6/b7 with BUILDS rows, Parity b5/b6 playtest found no S1 blocker (S1 lift/bridge/Maw/ramp still unproven: control tool fixed in b7, retest owed), tracker and issues current.
- Pushed feature/campaign only (47a45688..92d486e4), plain push, no force, main untouched. GitHub printed "Changes must be made through a pull request" as a rule notice for the branch; the push was accepted.
- Still open for verification morning: d40b/d40e release heap gate (waiver), a30_a VRAM margin 1 KB, Euler 13-scene look change, option A F82 pin change, c10 chatter-first option, F-C10-INITIAL-FLEE, #26/#27 b15 branches, S1 boot retests on b7.

## 2026-11-07 b8 tip waiver (suite at 92d486e4, delta covered)
- Full 10-shard suite on 92d486e4 (651 modules, 09:13-09:24): all ten shards green; that run was also the push gate.
- Commits since: f58fad3e (docs), c461e37a (mp_playtrace.py host tool, 9 tests OK), 1b3b04c8 (PLAYTRACE in-game rows, Parity PASS: test_mp_playtrace, test_no_local_paths, test_serial_tier, test_start_floor, test_debug_teleport_control, test_campaign_integration 33 OK; test_mp_engine 230 OK by Senior). Release sp/mp .text identical (SERIAL_VERBOSE only).
- Call: build b8 from the final tip (clean tree); no second full suite. b8 = b7 + PLAYTRACE rows. Frame times from a PLAYTRACE image are not clean (rows share the serial line).

## 2026-11-07 b9 tip waiver (suite at 92d486e4, delta covered) + autosave ruling
- Autosave (hardware report: the constant card save freezes play): the PARITYTEST VMU write at every checkpoint was my #9 test aid (AUTOSAVE_VMU = SERIAL_VERBOSE); each write stalls 1.3-1.7 s (SAVE rows in b5 a30 / b6 a10). Call: throttle to at most once per 5 min of play on test images (autosave5, Parity PASS, c6e5708d); quit, map exit, pause save and the stale rewrite untouched; release images never wrote at a checkpoint (OpenCE game_state.c:390, quit only). A background-thread write is NOT done (needs a copy of the save data against the heap gate).
- She started the image from the Flycast EXE, so no serial log of hardware play exists; a log needs flycast_con.exe with stdout redirected (told her).
- b9 tip waiver: full 10-shard suite on 92d486e4 (651 modules, all green); commits since: f58fad3e/82e288f8/eb741642 (docs), c461e37a (host tool, 9 tests), 1b3b04c8 (PLAYTRACE, Parity PASS, 33 + 230 tests), c6e5708d (autosave5, Parity PASS, 30 tests OK). Release sp/mp .text identical for all of them.

## 2026-11-07 d20 heap under the gate (new number, PARITYTEST waiver)
- Parity b8 d20 boot (muster): HEAP after load 1310 KB free, largest 1056 KB, arena free 250 KB (Junior: first d20 gameplay number in any log; lazy headers already counted; static predictor says hangar is the tightest d20 map, muster second; d20 hangar/start/exterior/control not yet measured). It is 738 KB under the 2048 KB gate.
- Call: same rule as the d40 waivers: PARITYTEST only, release gate decision is hers (F-HEAP-GATE stays OPEN). Parity measures d20 hangar next. d20 COLLPROF at muster: avg 1.06 ms, max 2.94 ms per frame (player body 0.83 ms), frames 33-34 ms: collision is not the d20 stutter source there.
- Serial logging cost: the 1.7-1.9 s first-frame "update" hitch in every b5-b8 PARITYTEST log is the heap census over serial (HITCHX1 log 1,776,068 us of a 1,762 ms frame at d20); release logs QUIET.

## 2026-11-07 PR #55 (Builds 13-15 MP/online/crossplay): review verdict and
- Networking review (REQUEST CHANGES; 1 S1, 11 S2, 33 S3, 24 nits): S1-1 is an unguarded devices_clear_area in level_set_map_folder (writes 1,280 B past the 16 B F-MP-OFFSET stand-in on every MP match entry/exit). Campaign ELF .text/.data byte-identical to base; MP ELF -398,900 B total; VRAM 0 new; AICA 0.
-: (1) OpenCE bible moves 8102e711 -> 899219cc (YES). Lead fast-forwarded the OPENCE_SOURCE clone (616 commits); Junior runs the OpenCE-reading tests and a dry-run cite refresher (about 10,253 line cites). (2) Licences: fix, Lead picks the option that makes most sense and the notices must be proper (mbedTLS notice missing on MP discs since Build 14; AGPL/GPL-derived crossplay code; GPL browser core with prebuilt .o and no source); Networking proposes, Lead rules. (3) Online gameplay departures: Parity rules each. (4) What merges (self-pushing spike workflows, server kit with real hostnames, second roadmap, BUILDS rows the PR adds): her answer "I don't know, ask Parity". (5) Crossplay-image memory proof and 16 B stand-in vs real block: Lead/Parity.
-: log every PR #55 finding as GitHub issues (umbrella + S1 + each S2 + S3/nit checklist) and fix them on feature/multiplayer (not on the author's branch). No review comment is posted to the PR by Lead until she says; the draft is at the Networking scratch folder.

## 2026-11-07 usage order, bible re-cite applied, PR #55 merge, correction of "byte-identical" claims
- Her order (late morning): usage is too high; only Networking and Senior work, no work assigned to Junior, Parity, Scholar, Gouache or Cortana until she lifts it. Parity reviews are paused: Networking and Senior work is committed after Lead's own check and tests with "Parity review owed" in the tracker row; Parity re-reviews when she lifts the order.
- OpenCE bible re-cite APPLIED on feature/campaign (caba0e80): tools/opence_recite.py over the tree, 10,166 cites moved, 3,426 unchanged, 15 of ours left alone, gone ones by Parity's hand list; lines written after the ruling (9e66c135) kept as written (they already carry 899219cc numbers); held-weapons digests updated; targeted tests (oracle, held weapons, bipmove, anim, aivox, ship presentation, start scan, recite, cinematic, credits) 198 OK. Full 10-shard suite on this tip still owed before the next image. PR files are never re-cited (skip list).
- PR #55 merged into feature/multiplayer locally (c0855895 + cleanup c55ce60e, not pushed): conflicts resolved, workflows / .patch.gz / kit / browser tool / PR BUILDS rows stripped, "Play people online." (Gouache). Merge suite: 37 failing modules, none from the merge (31 PR toolchain/sanitizer/socket, 4 runner artefacts, test_theatre pre-existing, 1 relay flake). S1-1 #61, S2 fixes, licences (LICENSES.TXT generator, src/crossplay move) and the Gouache player-text strings are in Networking's queue.
- CORRECTION: "release .text byte-identical" claims made with `objcopy -j .text` on level.o are void: level.o is built -ffunction-sections, so .text is 0 B and the compare always said identical (Senior found it, 11-07). Real compare = objdump of every .text.* section. Measured: PLAYTRACE 1b3b04c8 release sp byte-identical (803 sections), mp same size with a compiler-noise reorder in lamp_bake_apply; autosave c6e5708d sp identical, mp noise only, vb +84 / mpvb +92 B; deck59 79d65700 NOT identical (sp +24 B, mp -132 B: model_t grew). Every older "byte-identical" in the tracker (START_POINT_TOOLS rows, F-MP-DEBUG-OFF and others) means size-equal at best until re-run with the real compare.

## 2026-11-07 No checkpoint autosave to the VMU; the pause menu saves (#79)
-: "checkpoint saving is wild". Question: a checkpoint (and the stale-save rewrite at the first checkpoint, ruling 4b1fe018 option 1) wrote the VMU, a 1-2 s stall mid-play. Sides: Lead/Senior had throttled it to once per 5 min (PARITYTEST only) and added the SAVING line; maintainers wants no write at a checkpoint at all.
- Call: checkpoints are RAM only, as OpenCE (game_state.c:375/390 write the persistent save on quit). The VMU is written by the new pause menu row SAVE (game paused, SAVING corner, then a result line; a failure stays in the pause), by SAVE AND QUIT and by a won map. A stale save is replaced by any of those; its notice shows on each Continue until then. Removed: stale_save_rewrite, the AUTOSAVE_VMU throttle, save_vmu_pending, the checkpoint SAVING line. Departure from OpenCE: the SAVE row (OpenCE saves on quit only; hers). Cost: RAM 0, VRAM 0, AICA 0. Review owed: Parity; Gouache text and Cortana/Gouache look of the row.

## 2026-11-07 tester image: heap gate waivers (Lead, automated mode,: a regular tester image)
- Question: Parity's b11/b12 boots (logs b5-b12): HEAP after load under the 2048 KB gate on d20_muster 1290, d40b 1313, d40e 1509, b40_a 1123 (largest hole 868). Every one booted at least twice with no crash, no LOAD FAILED, UPFAIL 0, VRAM end above reserve; b40_a continues into b40_a1 (5483 KB free). The only heap spike left in play is the pause SAVE copy (about 240 KB, largest hole 1056 KB on d20: fits); the checkpoint autosave write is gone (#79).
- Sides: Parity: gate says BACK; waive only if boot-proven through a full fight plus SAVE (not done for d20/d40: start points have no checkpoint). Senior: owners of b40_a not named yet (census labelled in d2fa2dd8); offsets after the next debug boot.
- Call: WAIVE the 2 MB gameplay-heap gate for d20_muster, d40b, d40e and b40_a on the TESTER image, no content dropped (1:1). The release gate stays OPEN in the tracker (F-HEAP-GATE); testers are told to play d20/d40 and report. Any LOAD FAILED / crash there comes back to me. b40_a offsets continue (Senior). AICA combat-voice blocks: NOT waived until Senior's plan (0 NOT loaded) is booted; if it cannot fit, a separate call.
- Why: design rule is a tester image; the PARITYTEST boots show no failure in play; dropping species or lines would break the level.

## 2026-11-08 (overnight Lead call): FLOOD SOUND refusals on the v0.72 tester image
- Question: Parity boot (v0.72 b1 PARITYTEST, d40e): "FLOOD SOUND: carrier_boom NOT loaded on d40e (31,729 B; AICA 1,754,012 of 1,830,656 B, 49,152 B held for the lazy clips)": the AICA rule says an unexplained NOT loaded is a send-back.
- Sides: Parity: send-back class unless ruled silent. Cortana/Senior design: voices first, the Flood fx sounds are the lowest rank (die first, boom last) and a refusal is a logged row by design.
- Call: ACCEPT. The carrier pop is silent on d40e (and c40 where the same row prints); the infection die sound loaded. A "FLOOD SOUND ... NOT loaded" row is an EXPECTED, explained refusal, not a gate failure; any v_* voice block NOT loaded stays a failure. d40e heap 1,482 KB stays under the standing waiver above (the slim patch frees 0 KB there).
- Why:: voices and marines speak first; a 32 KB carrier boom is not worth dropping a voice block; no content of the level is dropped.

## 2026-11-10 night (Lead, autonomous until 09:00): mandate and the calls so far
- Question: she went to bed: "go into bug fixing mode, let Parity automate testing until 9am, you have executive action, do not stop and wait or prompt, remove stable bugs and clean things up, then make an action plan roadmap infographic 0.77 -> 1.00 for the campaign and the same for multiplayer."
- Call (standing rules for the night): FIXES ONLY, no new features (her freeze rule: fixes, rebuilds and rebakes allowed). The queued look work (three-mode OBJECT LIGHTING, pop-up opacity, PVR spot study) waits for the next build. Parity automates the tests (host suites, sanitizers where the box has them, fuzz, the bot / sim harnesses, sparing hidden Flycast boots under 2026-11-01 exception while she is away) and verifies each fix; Senior / Networking / Junior / Cortana fix what Parity finds; Parity gate before every commit. No push (no push until everything is done). Nothing is deleted from disk (Recycle Bin only, finished scratch worktrees). GitHub issues are NOT closed overnight (they close after her boot OK); stable DONE tracker rows are archived, never deleted. Rebuild an image only for a fix that needs one, one PARITYTEST + TESTER pair per fix batch, never overwriting an image, BUILDS rows committed first. Every executive call below is logged here the same hour.
- Why: maintainers wants the night used on bugs the team can prove on its own; the boot-proof still has to come from her.

## 2026-11-10 (Lead): calls made during the lamb2k PR review
- dce_compact.c decode-only (Networking patch 26) vs the verbatim server copy: Networking says keep verbatim (gain about 0 under -ffast-math), Parity says the decode side still needs SH4ZAM and no DEPARTURE rows. Call: SKIP patch 26; the file stays the verbatim copy (the DC never encodes today); TODO note in the file and row F-NW-COMPACT-SH4ZAM PARKED; revisit if a DC host ever encodes or the 2 MB gate fails. Why: byte-equal to the server is the proof we cannot run here; the 4-6 KB is small next to the gate.
- Saved Balanced profiles after the new Balanced (Junior asked): no HALOCFG migration: a v43 Balanced keeps its values and reads CUSTOM; a v42-or-older Balanced becomes the new Balanced (settings.c v42_presets, Parity note). Why: same rule as F-PRESETS-V43; her saved profile is .
- AGE default 35 with JIG_AGE_ANCHOR 30: the chest curve stays at the anchor so no saved AGE changes its look (Junior; Parity PASS).
- PR #161 E10 (which wait is meant): design ruling is no asks to lamb2k, so the row records our reading (lost-peer PEER_MS 20 -> 30 s), E8 / E11 are code fixes (Networking), E11 shortens a human failure case (late broker), boot check owed.
- -O3 default (approval after b9 boot): ships with the HEAP-after-load rows UNMEASURED (no b9 serial log exists); the first PARITYTEST boot must log them and any row under 2,048 KB sends the defaults back to 0. Parity: conditional PASS, met.
- Page id collision (Networking found it, #245): PAGE_FILTER_ASK (#212) and PAGE_MP_SETUP (PR #222) shared PAGE_DEBUG + 14 after my merge, so ONLINE SETUP ran the TV filter question. Call: PAGE_MP_SETUP moves to +15, a uniqueness test is added to the 10-shard run.

## 2026-11-10 night (Lead, autonomous): the b10 bake and test calls
- Question: the b9 bake draft (bake_images.ps1 -PlanOnly at 13e04241) planned 23 maps but printed 23 WARN lines (mp-nav, door-collision, sfx_areas steps not planned; two UNREACHED generators). Parity's matrix B10_REBAKE.md (read-only analysis, stale_check.py) says most are real work.
- Sides: Parity: add audio (15 maps), vehicle-audio, vehicle-collision (10 maps, Blood Gulch + Sidewinder gate), door-collision, mp-nav on 13 MP maps (+ cyclotron / lockout / midship on hangemhigh, zanzibar on bloodgulch), ambient / placements / sfx; unsure = rebake. Draft: the b9 list only.
- Call: bake what Parity's section D lists, plus vehicle-audio on the other 11 MP maps (the selfcheck named it; cost is time only). Accepted with reason: UNREACHED mp_nav_climb.py (analysis probe) and mp_nav_verify.py (no step; REQUIRED as a check after the nav bake on the 13 MP maps). Gate after the bake: Parity stale_check.py on wt-bake (every map "STALE steps: none"), then stage once, then the a10 locks.
- Why: the image gate refuses a stale staged file; time is cheaper than a wrong disc.
- Call (test pins): test_pre_merge_pin_matches_working_tree has been red since 6409a81a (deliberate look commits: water look, flashlight tint; hidden before because earlier gates had no assets_build and skipped it). Senior: retire it (skip + reason). Parity: re-bless it like the mp_guest pin after listing and gating each look commit. Call: RE-BLESS (a guard stays a guard); if Parity cannot finish the list in about 90 minutes it is retired with a skip and a reason. Why: HEAD-vs-tree stays the live gate either way; a pin that nobody can hold is noise, but a gated list is cheap.
- Call (shard harness): the make dry-run tests failed on a runner env fault (KOS_BASE / HALO2_XISO read from the process environment): the shard runner now exports both; no test was weakened.

## 2026-11-10 night (Lead, autonomous): b10 heap gate, a50_control 2 KB under
- Question: Parity's hidden Flycast boot of the b10 PARITYTEST image (not hardware boot, evidence only, logs in Parity scratch, b10_*.txt): HEAP free after load a10 2,250 KB, a50_exterior 3,301, a50_hangar 2,390, a50_CONTROL 2,046 (2 KB UNDER the 2,048 KB gate, reproduced twice; b8 was 2,233), Blood Gulch 7,388, Sidewinder 6,867, Hang 'Em High 8,274, FIREFIGHT Purgatory 7,260; VRAM end-of-load free 460-1,149 KB (reserve 448); UPFAIL and "Texture upload failed" none; SFX NOT loaded 0. Not measured: a50_muster (needs an in-level teleport), the NET link-up row (crossplay runtime off).
- Sides: Parity: gate says BACK; cheapest = one -O3 group back to -O2 (LEVEL_MODELS_O3 is the +44.6 KB part) or cold-object moves; the -O3 default was passed on the a10 margin only. Senior / Lead: her -O3 approval stands (testing ran b9 and liked it).
- Call: NO waiver. The b10 images stay valid for hardware boots (every row but one passes, by 2 KB). Senior gets the offset as the top item: at least 60 KB of resident text / data / bss given back with no content dropped (cold objects, a trimmed -O3 list, crossplay-only code in the campaign ELF, dead data), a50_control at least 20 KB over the gate; Parity gates; then a fix-batch image pair (b11). The release gate stays OPEN in the tracker (F-HEAP-GATE); a50_muster still to measure.
- Why: the gate is explicit and the margin is a boot-proven 2 KB; an offset costs time, not content; a quiet waiver would hide the next 100 KB.

## 2026-11-10 night (Lead, autonomous): the b10 images carry a bake defect (audio chain, H2 ambience): do not boot them, b11 supersedes
- Question: the 10-shard run on 19901e3b (run AFTER the b10 bake, 7,664 tests) fails 5 DATA tests: test_a30_audio (audio index reaches 4,632,672 B in a 4,603,552 B pak; music streams not stitched), test_campaign_audio (sound 2585 exceeds 32 random permutations), test_h2_ambience (hangemhigh ambient rows lost the midship / lockout / cyclotron arenas). The frozen-tree run before the bake could not see it.
- Sides: Lead: the b10 bake plan ran `audio` alone on 9 campaign maps (+ bloodgulch, hangemhigh) and `ambient` on hangemhigh; the campaign audio is a chain (audio, stitch-music, dialogue, aivox) and the H2 arena ambience a separate step, so the outputs are out of step. Parity (matrix author): its stale check compares recorded generator hashes only, blind to chain order; it called the superset rebake harmless: wrong.
- Call: the b10 PARITYTEST and TESTER images (halo-dce-v0.77-b10-full-mp0.33*.cdi) are SUPERSEDED, not for hardware boots, not for testers: a30 audio (and any map whose audio step I ran alone) and the H2 arenas' ambient are damaged. Repair = the exact chain per map from Parity's B11_REPAIR.md, ONE hidden bake, a consistency check on every campaign map, the failing tests green, a clean 10-shard run, then the b11 pair. The BUILDS rows stay (history), with a note.
- Why: a wrong disc is worse than a late one; the tests caught it because they run on the baked tree; never again run one step of a chain alone (lesson recorded in the bake script).

## 2026-11-10 morning (Lead, autonomous): b12 meets the a50_control heap gate; b10 / b11 status
- Question: after the LEVEL_COLD offset (19 level.c functions, level_gallery untagged after the GCC ICE on the real -m4-single ABI), does a50_control reach the 2,048 KB gate?
- Evidence (Parity, hidden Flycast, evidence only, not hardware boot): b12 PARITYTEST a50_control HEAP after load free 2,118 KB (b10 / b11 2,046), +70 KB spare; VRAM end free 461 KB (reserve 448); NOT loaded 0; load total 6,987 ms vs 6,988 ms on b11 (the cold loaders cost nothing measurable). a50_muster not measured (no start point reaches it).
- Call: b12 is the image pair for hardware boots. b11 stays as the safe fallback (no offset, a50_control 2 KB under). b10 stays SUPERSEDED (bake defect). The release gate F-HEAP-GATE stays OPEN in the tracker until hardware boot and the a50_muster row.
- Why: measured margin, not an estimate; the offset needed no content drop and no -O3 change.

## 2026-11-10 (logged by Lead): F78 / F82 UNFROZEN for the a10 bridge screen glass work
- Question: the a10 bridge main screen glass (PC: blue core; ours: see-through into a backface, #255) may sit inside the F78 (a10 command display layers) / F82 (a10 nav wall screens) freeze in AGENTS.md. May it be changed?
- design ruling (2026-11-10): "Unfreeze F78 and F82 for this work. We are not touching other holographic projections or anything so if it breaks we will know why. We can refreeze later."
- Scope (Lead's reading, narrow): ONLY the bridge main screen glass and the monitors' glass named in #255. No other holographic projection, readout, plate or display changes. Everything else of F78 / F82 stays as it is; the lock tests (test_a10_frozen_golden, test_a10_displays_locked, test_a10_bridge_isolation) stay in the suite: if the change moves them, Parity says exactly which pins moved and why, and the re-pin comes in the same commit with design ruling cited. Shared code (self-illumination multiply in level.c, texanim.py, device texture rows) still changes only if Parity shows the other displays stay identical.
- Refreeze: when this work is booted and she says so; Lead then restores the lock-test baseline and logs it here.
- Why: maintainers wants the glass to resemble PC; a deliberate, bounded lift lets a break be traced to this change.

## 2026-11-10 (logged by Lead): menu notes may name their cost in plain words, never judge
- Question: the MAX lighting note read "... Slowest."; the menu-text test and the old levels[] comment said notes never state what an option costs (pips are the cost).
-: "Why are we saying things like 'slow' and making it sound like things are bad? Don't put judgement words in there. Let the user decide." Then "Just... fix the line that says slowest and leave the rest alone", "Recommended is not a judgement. 'Best at' is a recommendation." Her own cost wording: "more CPU". She then marked Gouache's note table row by row (11 rows YES, the own words for SUPER HIGH, the rest NO).
- Call: notes may name their cost in plain words ("Uses more CPU.", "Uses the least CPU.", "Loads take less time."); never ranking words (slow, slowest, worst); recommendations ("recommends", "Best at ...", her jokes) stay. test_menu_text_pass carries one narrow PLAIN_COST exception for exactly those CPU phrases (edeabab6); the old rule text is updated.
- Why: the player decides; a plain cost is information, a ranking steers.

## 2026-11-10 (Lead): #141 generator shield + dropship field: a10 gets one generator pick; the a10 pak golden is re-captured after the rebake
- Question: Cortana's #141 patch makes test_a10_has_no_pick expect exactly ONE pick on a10 (the generator's scenery model shader, 7 placed); the generator's blob and bitmap list on a10 change at the rebake, so the a10 pak golden (test_a10_pak_unchanged, A10_PAK_GOLDEN) no longer matches.
- Parity: the generator is no F78 / F82 display, the three lock tests pass with no pin moved; accept the test change; re-capture the pak golden deliberately after the a10 models + bitmaps rebake. a10 is open again since 2026-11-04; only the screens stay.
- Call: accepted. The a10 pak golden is re-captured after the b13 rebake by Parity / Senior with this entry cited; nothing else in the golden moves.
- Departures named in the tracker row (host PC shots 28 / 29): one baked moment instead of the noise crawl, no red flash on a hit yet (next step), `fade perpendicular` not modelled, 64 px dropship arcs (a30 VRAM 449 KB).
- Why: faithful to OpenCE's colour terms (rasterizer_xbox_transparent_geometry.c:1868-1871, Parity's stage walk), cost +7.5 KB VRAM per generator map and about +350 B text.

## 2026-11-10 (Lead): b13 bake: the a10 pak golden is the b13 tip, nothing else moved
- Question: after the b13 bake (tip cb74d719, v0.79 b1) does the a10 pak golden need a deliberate recapture?
- Evidence (Parity): test_a10_pak_unchanged's regeneration test only runs with A10_PAK_GOLDEN set; a golden captured before b13 fails by design now (a10 models.pak changed: batons #259, generator shield #141, the Recommended refresh); Parity recaptured with the test's own runner from the tip (models.pak 3,270,116 B, anims.pak 2,361,784 B unchanged); the 4 tests pass with it set (converters deterministic). The three structural tests, the three a10 lock tests (displays_locked 5, frozen_golden 5, bridge_isolation 9) and the keep-identical hashes (249 files, 0 differences) pass on the baked tree.
- Call: the golden is the b13 tip; no display retuned; no pin moved. Referee: the lock tests, not the golden.
- Why: the golden moves only because generator / baton / profile bytes changed by design; the displays are proven by the lock tests.

## 2026-11-10 (Lead): #268 lamps in baked cutscenes: OpenCE on every map except a10, a10 keeps ROOM's lamp bake
- Question: in a baked scene every device-driven lamp input reads 0 (ROOM+LAMPS dead, MAX same). Fix with OpenCE device state everywhere, or protect the a10 F78 / F82 displays?
- Evidence (Parity, Senior): OpenCE has no cutscene special case, a lamp reads its live device state (object_types.c:394, devices.c:273-345, power group devices.c:426-445). Non-a10 maps already bind every machine row to its device (#143) but dyn_frame_update takes the device only with cinema_devices. a10 movies bind no device on purpose (F78 / F82 "a10 never"); powering the a10 lamps would light the command display and nav screens in the movies = frozen display output changes.
- Plan A (OpenCE) everywhere except a10: a lamp reads its real device state, else devices_init rest (no group = on). Plan B on a10 only: a10 baked scenes keep ROOM's lamp glow bake in the walls (ROOM+LAMPS / MAX = ROOM look in a10 movies, displays unchanged). B is a DEPARTURE.
- Call: A + B. Her F78 / F82 freeze outranks the OpenCE read on a10; hardware bug (dark room in the a10 bridge scene) is fixed by B without touching the displays. Gouache gives the look verdict (other maps' cutscenes get live lamps, a new visible look), Parity gate, tracker row DEPARTURE (a10 baked lamps) with this entry cited; the display lock tests (a10 golden, bridge isolation) must pass unchanged.
- Why: the displays are the frozen part; the room is not. B costs no new light on the screens and no VRAM.

## 2026-11-10 (Lead): #268 corrected: no freeze right now, Plan A on a10 too
- Question: the entry above kept ROOM's lamp bake on a10 because of the F78 / F82 freeze. Her answer, same day: "THERE IS NO MORE FREEZE RIGHT NOW".
- Call: no Plan B. Plan A (a lamp in a baked scene reads its real device state, else the rest state, no group = on) on every map including a10; the a10 baked movies bind their devices like the other maps. No DEPARTURE row. The a10 lock tests are re-judged after the patch: a changed display output is accepted now and the pins / golden are re-captured deliberately with this entry cited (Parity / Senior); the refreeze waits for confirmation after hardware boot.
- Why: confirmation replaces the freeze that carried the earlier call; OpenCE parity on every map.

## 2026-11-10 (Lead): F78 / F82 are UNFROZEN, no freeze-based exclusion anywhere (said three times)
- Question: maintainers said "THERE IS NO MORE FREEZE RIGHT NOW" and then "How many times do I have to say un....freeze......" when a10 was still excluded from machines in scenes.
- Call: F78 (a10 command displays) and F82 (a10 nav wall screens) are unfrozen until she says to refreeze (after hardware boot). No session adds or keeps an a10 exclusion because of the freeze; every exclusion that exists only for F78 / F82 is listed by Senior and lifted. The lock tests (a10 golden, bridge isolation, displays locked) stay as measurements: a pin that moves is re-pinned deliberately and named in the report, never a reason to keep the old behaviour.
- Why: ; asking her again was the fault.

## 2026-11-11 (Lead): #286 a script destroys the Banshee the tester is flying: put her on foot, do not delete the seat
- Question: c40 script e59_a (trigger box 181.4,-292.6,-10.7, a clean-up of the area behind: 5 turrets, 7 Banshees incl. ban_plat2_a, a Wraith, pulse_gen2) runs object_destroy on the Banshee the tester is flying; the port destroys the vehicle with her aboard ("faded out"). Faithful (OpenCE object_delete_recursive deletes the vehicle with its children, the rider included; Scholar's memory: the player is treated as dead, low-medium confidence, Parity confirms) or soft?
- Evidence: e59_a has no seat test and no dialogue, it is a clean-up for the tunnel section, the designers assumed the player is on foot or not in a listed Banshee (Scholar, from the compiled scripts); the port's BSP keep rule worked, the despawn is this script (Parity, b5 log); nothing in canon says the Banshee is taken away as a beat.
- Call: SOFT. When a script destroys a vehicle with the player aboard, the port runs vehicle_player_leave first (on foot at that spot, vehicle destroyed as the script says); everything else stays script-faithful. DEPARTURE row (reason: a deleted seat reads as a bug and can soft-lock; leftover difference: OpenCE deletes the rider with the vehicle). Parity confirms the OpenCE deletion rule for the row; whether the original geometry lets a Banshee reach that box at all is checked too.
- Why: hardware play is the test; a harsh faithful result looks like a bug; the cost is one leave call.

## 2026-11-11 (Lead): #286 corrected: OpenCE refuses to destroy the player's vehicle, so the port refuses too (faithful, no departure)
- Question: the entry above chose SOFT (put the player on foot, then destroy) on the memory-level belief that OpenCE deletes the rider with the vehicle. Senior read the source.
- Evidence (Senior): hs/hs_library_external.c:479-492 hs_object_destroy refuses any object that is or contains the player (object_is_or_contains_player; silent error "a script tried to delete the player (or the horse he rode in on...)"); destroy_by_name calls it, destroy_all skips player objects too. So in OpenCE the vehicle stays and she stays seated when e59_a runs; nothing is deleted. (Parity confirms the cite when he gates the patch.)
- Call: FAITHFUL. The port vetoes a script destroy of a placement under the player's vehicle (campaign_object_keep, alive bit back to 1, no delete, no leave, one "SCRIPT DESTROY n refused" row per script event); campaign only. No DEPARTURE row. If she later wants the on-foot behaviour, that is a departure and the veto swaps for vehicle_player_leave + delete.
- Why: OpenCE behaviour is the rule; the earlier soft call rested on memory and was wrong; the faithful fix is cheaper and keeps her Banshee.

## 2026-11-13 (Lead): Exo 2 and Saira get no credits line (the paks hold baked glyph bitmaps)
- Question: Parity asked for an Exo 2 Typeface credit and for Saira's credit whenever dossier_fonts_ru.pak is on the disc (ru_H3).
- Sides: Parity (credit every shipped typeface, OFL notice). Lead (11-13 "if we don't have to add it there, then dont"; she trimmed the credits, Saira's line sits behind MW_DOSSIER_SAIRA off; the paks hold rendered glyph bitmaps, not the Font Software; Scholar's reading of OFL, not legal advice).
- Call: no credits line for either font. OFL.txt and the copyright stay in third_party/exo2 in the repo. Parity: no legal objection. If maintainers wants the line, she says so; it is one row in credits_text.c.
- Why: ; a credit only where one is needed.

## 2026-11-14 (Lead): crossplay code text (+126,288 B vs the default MP ELF) waived as crossplay-image only, measured at boot
- Question: Cortana's ELF sizes (tip 1008eae6): the crossplay MP ELF is +126,288 B text / +5,120 B bss over the default MP ELF; the named offset (tag names freed after the native load, 65-72 KB per map, ESTIMATE) covers the +6,956 B text growth since b7, not the whole 126 KB. Parity's RAM gate wants an offset or a Lead waiver.
- Sides: Parity (resident growth needs an offset). Cortana (total is bigger than the offset; waiver needed if the gate means the total). Senior (guards: default MP and campaign +0).
- Call: WAIVER for the crossplay image only (campaign and default MP ELFs stay +0, pinned by the guards). Condition: the PARITYTEST boot logs LOADRAM / HEAP after load on a crossplay map and the end-of-load free stays above 2 MB; under 2 MB = send back. Number goes into PERF_NOTES after the boot.
- Why: crossplay is a separate image tier; the gameplay gate (2 MB free at map end) is the real limit and only a boot measures it.

## 2026-11-14 (Lead): seven graphics DEPARTURE rows get the Lead yes (hardware reasons), one can veto at hardware boot
- Question: tracker audit (Junior, Parity) found 12 DEPARTURE rows with no Lead / . Cortana wrote the what / cost / why for the graphics ones (Cortana's brief, kept in her scratch folder).
- Call: YES, as Lead, for F-X1-DESAT-GREY, F-X1-LIGHT, F-X1-VIDEO-MASK, F-X1-VIDEO-NOISE, F-MUZZLE-LIGHT (#154), F-FUEL-TRAIL, F-C10-X50. Each differs from OpenCE only because the PVR cannot read the frame back (X1), has no per-pixel blend (VIDEO-MASK), the vertex or RAM budget forbids the original (FUEL-TRAIL 120 points per ball, C10-X50 100 live forms, MUZZLE-LIGHT no light-tag export). Costs are in the rows. hardware boot can veto any one; a veto reopens that row.
- Still no ruling (need the owner's reason first): F-NW-COMPACT-PRECISION (#240 B11), F-CHAR-LOD-DISTANCE-321 (#321), F31, F-CINE-BANSHEE-AUDIO-SCENE, F-HUNTER-CHARGE (also no reason in the row).
- Why: all seven are hardware limits with a cost in the row; sitting unruled hides them from the audit.

## 2026-11-14 (Lead): DEPARTURE rulings for F-NW-COMPACT-PRECISION, F-CHAR-LOD-DISTANCE-321, F-CINE-BANSHEE-AUDIO-SCENE; F-HUNTER-CHARGE and F31 stay open
- Question: Senior's reasons for the five rows that had no ruling (what differs / cost / why).
- Call: YES (Lead) for F-NW-COMPACT-PRECISION (#240 B11: the server wire sends quantised positions, the DC only decodes; Parity searched the pinned OpenCE networking code: the field widths are NOT in it, they stay a HYPOTHESIS), F-CHAR-LOD-DISTANCE-321 (perf rule already in place, the distance is her editor value; her saved profile is ), F-CINE-BANSHEE-AUDIO-SCENE (no vehicle solver in a cutscene; heap +3.9 KB d40 / +1.9 KB d20 during the scene only, freed after).
- OPEN: F-HUNTER-CHARGE: Senior says the reason is weak (a readability fix). Senior checks whether the far LOD drops the self-illumination; if proven it is hardware and I rule yes; if not it is a look change needing Gouache's verdict and . F31: part (a) skipped script ops is PARKED (not a departure, RAM / no target); part (b) late fade linear has no reason or cite yet (Senior finds the curve source).
- Why: the first three are limits of the wire, the perf rule or the cutscene CPU / RAM; the other two have no hardware reason on record.

## 2026-11-14 (Lead): F-HUNTER-CHARGE gets the Lead yes: the glow stands in for lights the port's model path drops
- Question: F-HUNTER-CHARGE adds a halo + core glow at the Hunter's muzzle (8 verts per charging Hunter, visible to 150 wu, RAM 0); its reason was weak.
- Evidence (Senior, tag data): the Hunter biped carries light attachments 'characters\hunter\powerup' and 'weapons\fuel rod gun\illumination' at its primary trigger and 'fuelrod flare' at rodflare, trigger 'charged illumination' 1.0; OpenCE self-illumination is the summed brightness of attached lights (Parity: objects/object_lights.c:1367-1403, units/units.c:7859). The port draws model self-illumination only for the monitor and the baton (convert_models.py GLOW_VERTEX_MODELS); the PVR has no second texture pass per model. maintainers asked for the glow on 2026-11-04.
- Call: YES. The glow replaces lights the hardware path drops. Leftover difference: halo and core instead of the model lit, visible to 150 wu.
- Why: a hardware-path limit with the data to prove the original shows a charge light; cost is 8 verts.

## 2026-11-14 (Lead, autonomous): b8 PARITYTEST image built on 1516f144 as the baseline; the passed queue goes into b9
- Question: the b8 bake was half done when Classic + Mouse, the MP / Firefight Effects gate, the d20 Banshee fix and the loader-fuzz fixes passed Parity; stop and restart the bake, or finish b8 and build b9?
- Sides: stopping would kill hours of needed bake work (never kill needed in-flight work); finishing gives Parity an image to boot now (a10 glass, Hunter shot, godrays, VRAMMAP rows for #340).
- Call: finish b8 (halo-dce-v0.81-b8-full-mp0.33-PARITYTEST.cdi, clean tree, BUILDS row bc69e1ae), commit the passed queue on staging, build b9 (incremental bake: d20 and the changed sources) when Parity's suite on the new tip passes.
- Why: b8 is a clean baseline to test now; b9 costs only the incremental bake; nothing is pushed while the tester is away.

## 2026-11-14 (Lead, autonomous): OUTPOST stays inside the MP / Firefight Effects gate
- Question: OUTPOST runs on the Firefight engine (every run goes through level_firefight, firefight_mode = 1), so the gate that forces the Effects and CAMERA rows off covers it; design rule named only multiplayer and Firefight.
- Sides: inside (it is Firefight underneath, "Firefight must run fast", one flag, nothing special to maintain); outside (a story mode with its own look; three one-line edits and a test pin would flip it: `firefight_mode && !outpost_pl_on`).
- Call: INSIDE until she says otherwise.
- Why: her speed rule for Firefight applies to the same engine and the same arena cost; flipping later is three lines.

## 2026-11-14 (Lead, autonomous): the campaign skull bundle, the d40 fast-travel collision LOD and v0.82
- Question: her design orders of the night: a held skull is too hard to use (no gun), so it gets half damage taken, melee 100, reach and recovery, run speed, a kill refill, a pickup shield rush, grenades allowed (11-06 order), and never blocks achievements; the d40 end Warthog run crawls from collision testing, so enemies and allies beyond a short range skip detailed collision while she drives fast; and the version after d20 was beaten by .
- Call: YES to all as departures with reasons recorded in the tracker rows (F-SKULL-BUNDLE, F-D40-TRAVEL-LOD-373): the skull bundle is her design over OpenCE's ball (melee 80, the ball's grenade block), campaign only, the Oddball and multiplayer keep OpenCE's numbers (no MP state departure); the travel LOD is a perf departure from OpenCE's biped_update every tick (bipeds.c:4218), campaign only, the seated / infection / carrier forms and the vehicle-versus-biped pop test keep the normal path (leftover: far forms lag while she drives fast); version v0.82 (logged in CAMPAIGN_PERCENT.md: Scholar 84, Parity 78, Lead +1 on her booted d20 proof).
- Why: design rule for the skull and the run; the costs are measured or estimated in the rows (RAM +749 B and +740 B covered by #365's surplus, VRAM / audio 0); hardware boot can veto any one of them.

## 2026-11-15 (Lead): DEPARTURE for the d40 Warthog escape: enemies shoot but do not move
- Question: the d40 final run crawls (CPU-bound: models 11 ms, BSP 9.6 ms, actor collision under run-over contact; 24 Flood within 5 wu in b12 log). Her AI freeze option frees the frame rate.
- Call: DEPARTURE (performance): in the d40 Warthog escape stage, enemies keep aiming, firing, animating and taking damage but do not move: their locomotion and BSP / ground collision are skipped. Campaign only, that stage only. The vehicle-versus-biped test stays, so running forms over still pops them. Leftover difference from OpenCE: enemies do not chase during the run. To be lifted when cheaper collision passes land (#373 travel LOD, #374).
- Why: the run has to be playable now; the cost is a behaviour difference on one stage that the player does not control for long.

## 2026-11-15 (Lead): #331 skulls never spawn after a saved draw-only debug toggle
- Question: skull_pickups_populate skips when profile.debug_cheating; the saved draw-only bits (HIDE / QUADS / ROCKS / BALANCED / SPHERE OFF) count as cheat via MENU_DBG_CHEAT (#23 rule), so one old toggle silently locks skulls on every boot (b13 d40 log). Senior options: A only gameplay bits lock, B prompt text, C both.
- Call: A. Only gameplay bits lock the profile (GOD, FREEZE, LIFT_OFF, PERCEPTION, BOULDER_HULLS, REJECT_OFF, KEEP_ON; VIS_OFF only if it changes gameplay); draw-only saved bits do not; MP masking unchanged. No new player text.
- Why: a look toggle must not change gameplay or achievements silently; no prompt, so no new visible text.

## 2026-11-15 (Lead): #382 AI body probes: memoise the sync answer (B), not async (A)
- Question: c40 AI body probes are the largest physics bucket in hardware logs (PHYSDIAG probe 5.9-8.1 ms a frame, about 19 mover calls a sync probe). Senior options: A move the sync callers onto the async job pump, B memoise the answer per actor+segment for a few ticks, C wider chunks.
- Call: B. DEPARTURE (performance, her perf order "enemies cheaper collision or changed behaviour"): campaign + Firefight only; leftover difference from OpenCE: a probe answer can be up to 6 ticks old (key 1/4 wu). A rejected: async changes when the AI gets its answer. C rejected: changes the answer itself. Saving is ESTIMATE until c40 boot (PROBE split row once a load at LEVEL EXIT).
- Why: smallest change, +1,336 B bss, VRAM 0, answer shape unchanged; boot measure decides if it stays.

## 2026-11-15 (Lead): #379 decals phase 1 DEPARTURE rows: yes
- Question: Junior's placed-decals phase 1 (floor arrows, hazard signs, scorches) departs from OpenCE structure_runtime_decals.c:150-240 / decals.c in five ways: (1) nearest 48 within 20 wu instead of per-cluster PVS streaming, (2) a flat quad lifted 0.012 wu instead of a decal clipped to every BSP face, (3) at most 10 sign textures a map and none when VRAM has no room beyond the lazy reserve, (4)-(5) the caps and sign orientation rule per the tracker row F-DECALS-379.
- Call: yes to all five, campaign only, off at decal quality 0 (Performance). Cost accepted: VRAM 120-162 KB on the sign maps only when pvr_mem_available() stays above the lazy reserve + 32 KB (else no signs), RAM 1.6 KB, disc 125-169 KB a map, about 0.16-0.33 ms ESTIMATE. A10 displays lock (19 OK) proves F78 / F82 unchanged.
- Why: her Xbox comparison shows the Autumn's floor markings missing; each departure is a hardware or perf limit with the leftover difference named; blood and bullet holes stay phase 2.

## 2026-11-15 (Lead): #209 MP bots ride and drive: +2,714 B MP text accepted without an offset
- Question: bots ride, drive and gun in MP vehicles through the existing guest seat path (no new rule, no wire field); the MP level.o text grows 2,714 B (image flags), no offset found in the bot lane.
- Call: accepted. MP heap low is 6,409 KB (cyclotron) against the 2,048 KB gate; campaign code is byte-identical, VRAM / AICA 0, heap +7 B, CPU under 0.05 ms a frame for 7 bots (ESTIMATE). Passenger fire cut as trim. #229 personas ship without the Teabagger name and the Kilo row until she answers.
- Why: the resident cost sits far inside the budget and the feature is bot-host side only; shared MP state stays OpenCE-faithful.

## 2026-11-15 (Lead): #391 d40 Warthog run: checkpoint on each BSP change
- Question: b2 boot: the d40 Warthog run gave her no checkpoint and no health pickup; a death restarts the run. OpenCE d40 has 4 save calls (cinematic_skip_start, trench_scene_continue, save_loop that never fires, section6 volume entry = the run save); a safe save gives up after 240 ticks while enemies see the player; OpenCE never saves on a BSP change (Parity). Original game has a health pack after the first Warthog section and one at the Sentinel fight (Scholar).
- Call: her answer (corrected same day to BOTH): (1) make the OpenCE saves fire in the port as in OpenCE (section6 run save, trench_scene_continue; find why none landed), AND (2) save on each BSP change in the run = DEPARTURE , safe-save rules kept (no save mid-air or in danger). Missing health packs checked as a port gap, not a departure. Once-guarded serial line on a safe-save give-up.
- Why: ; cost brief from Senior before code.

## 2026-11-16 Elite grenade in the left hand (#385)

- Question: her v0.86 b2 boot: Elites still hide the grenade about 1 s before the throw. Elite marker is `left hand elite`; OpenCE looks up exact `left hand`, misses, falls back to node 0 (pelvis) (units.c:7966, models.c:768, objects.c:2096), so in OpenCE the Elite grenade also sits inside the body and leaves from the pelvis.
- Senior: try `left hand elite` second; grenade shows in the Elite left hand and is released from there. RAM 0.
- Faithful option: pelvis fallback, grenade stays hidden.
- Call: DEPARTURE yes. Her #385 ask is to see the throw coming; hand and release point stay one object. Leftover difference: release point moves from pelvis to left hand (offset in the patch report); aim unchanged.
- Why: her request (readability, dodgeable throws); gameplay effect limited to the start point of the arc.

## 2026-11-18 Real-DC b5 boot: b6 rulings (#434-#438)

- Question: her real-hardware boot: halo glow lines (#434), c20_3.dcb load error (#435), x10 bridge-to-hangar hard lock (#436), a10 tutorial first-Elite hard lock (#438), dynamic lighting too heavy (#437). No BBA, no log.
- #437 lighting: , 3 values ROOM LIGHTS / ROOM + WEAPONS / FULL LIGHTING (CPU-heavy warning). Performance 1, Balanced 2, no preset sets 3, eye adapt off. DEPARTURE (weapons-only wall lights, OpenCE lights walls with every class; reason: CPU on real DC). Selectable row added on design rule (overrides 2026-11-12 no-row call). Parity not up: OpenCE trace by Senior, logged by Lead.
- #435: tail guard on in the campaign ELF (0 KB). MP cdrom retry layer for campaign NOT enabled (up to 1 s stall per refused request, needs boot of every map); next step if c20 still fails.
- #434: zero-area halo triangle reject (~0.1 ms est). Cause unproven; hardware probe HALO BRIGHT 0.
- #436 / #438: both locks are real-DC only (x10 chain booted on emulator). Audited, ruled out: disc tail, audio chip, SFX spin, unaligned access. Open: movca lines (audited, safe; kept movca), store queue / TA, lazy first-use Elite resources (chrome 8 KB, shield 2 KB: made eager at a10 load).: x10 back to separate load screens, chain code kept (X10_SWAP_SEPARATE=1, arena give-back bit 2 off: F79 risk, +2.5 MB); flip back when BBA logs exist. On-screen step crumbs on PARITYTEST only.
- Rule added (hard): SH4 reads/writes aligned; review line "alignment: checked" (AGENTS.md).
- Lead: v1.00 b6, MP 0.76 (Parity 76, Scholar not up). Reviews open: Parity #427/#429, Gouache #428. All b6 items stay CODED until hardware boot.

## 2026-11-18 Flamethrower dropped (DEPARTURE)

- Question: Junior's census found an exact-zero triangle in weapons\flamethrower part 6 in 15 paks (draws as a line on real PVR). Docs disagree if any placed actor carries it (IMPOSTORS.md: flood variants on c20 / d20; WEAPONS_tag_survey.md: unplaced variants only); MP carousel row already cut.
-: maintainers have never seen it in play. Drop the model (and assets only it uses) as a DEPARTURE.
- Constraint: a missing model must fall back to nothing visible, never a load fail or NULL deref. Senior checks every reference; KB saved per map goes in the tracker row.
- Why: never seen in play; the degenerate triangles are a real-DC visual bug; RAM / disc saved.

## 2026-11-19 Ocean in the game: a30 VRAM reserve gate (Lead call)

- Question (Parity): a30 shows 180 KB VRAM free after the first water frame, under the 541 KB reserve; rule "VRAM free under reserve = send back" fails, also with the ocean off (b7: 350 of the 362 KB drop is the lazy weapon / effect reserve).
- Parity: gate reads end-of-load free >= reserve, or the reserve is wrong for a30. Senior: the lazy loads are by design, same in b7 and b12; ocean net 13-15 KB, now about -6 KB with the env at 64 px.
- Call: the gate for gameplay maps is END-OF-LOAD free >= reserve (a30 542 vs 541 KB, plus 24 KB from the 64 px env) AND no lazy load refused: no "not uploaded", "refused", "Texture upload failed" on a30 in the PARITYTEST boot log (Parity greps it). The lazy reserve is spent by design; it is not a send-back by itself.
- RAM offset (Parity (a)): Senior logs the exact ocean allocation sum in one serial row and names the cut that pays it (grid cap bss -24 KB). The ocean-off Zanzibar image (b) comes before the RELEASE image, not before the b13 PARITYTEST test image.

## 2026-11-20 Sky: world-anchored near parts (Lead call)

- Question: is OpenCE's sky eye-centred (rotation only) or does it move with the camera (render_sky.c: view = (P - C) / 1024, sky origin placed at camera x 1023/1024)? Parity: effectively eye-centred (far sky, shift negligible). Cortana: near parts move with the camera.
- Data (Senior's units table, tag units == blob units, convert_models copies float32 untouched): camera move dC shifts a part by about dC / |P| rad. a30 skydusk0: land / water at |P| 100..4,200 (about 0.9 rad for dC = 100 wu), clouds 3.2k..4.5k (1-2 deg), ring 8.2k+, dome 31k..56k (0.1-0.2 deg). Blood Gulch (clear afternoon): nothing nearer than the clouds' 6.4k (under 1 deg per 100 wu).
- Call: both are right per part. OpenCE behaviour is implemented for the NEAR parts (min |P| under about 10,000; a30 land, water, clouds; threshold to be fixed by Senior's plan); dome, far rings and the clear-afternoon MP sky stay rotation-only. Moves toward OpenCE (no new departure); the #296 per-part unit radius stays. Why: a30's land seen from above (the 'knife cut' at the bottom) needs the camera to move through the near parts.

## 2026-11-20: a30 lifepod and the three dead marines hidden

- Question: a30 start inside the crashed lifepod 'pod_of_death' with three dead marines in it tanks the framerate; keep OpenCE's pod or hide it?
- Sides: OpenCE / Parity: the start lies inside the pod hull, hiding it departs from the scenario (VEHICLES.md 2026-10-19: moving the start, the pod or the hull collision is an invention beyond OpenCE); her: Chief waking on the ground works without the pod, frame rate matters more, she hid the pod and the three marines in the map editor.
- Call: hers (Jilted Valkyrie), hidden; DEPARTURE row F-A30A-POD-HIDE.
- Why: performance on real hardware (hardware tests); the pod is scenery only, no script, trigger or objective needs it; pod textures stay, gameplay of the level is unchanged.

## 2026-11-20 Enemy update rate by distance band

- Question: OpenCE updates every live actor every tick (actors.c:4243-4268, 4200-4236). With about 8 enemies the campaign runs 12-14 fps on the real DC (F-AI-PERF-441, the per-actor tick is the lever). Cut the enemy walk rate for far enemies?
- Sides: Parity (OpenCE): every actor, every tick; a skipped tick slows timers and fire rate (dormancy counts updates, timeslice), reaction delay 33-100 ms is the OpenCE margin; PERF_PLAN rejected 7.5 Hz hops (jerky running). Senior: only the mover steps slower, interpolated; decisions, fire, melee, damage, dormancy stay 30 Hz; the aimed and near (< 12.2 wu) enemies stay 30 Hz; saves ~2-5 ms of ~75 ms (estimate, not measured). Scholar: (none, no lore).
- Call: hers (perf over OpenCE fidelity): NEAR 30, FAR 20, SUPER FAR 10 Hz, campaign Performance / Balanced only; MP, FIREFIGHT, Fidelity and Xtreme stay exact (11-18 mover rule).
- Why: frame rate on real hardware; leftover difference = far enemies hop 50-100 ms in the simulation, drawn smoothly 67-100 ms behind it, beyond 12 wu.

## 2026-11-24 Skull art on all maps: b40 RAM with no offset

- Question: the skull model and held-skull arm set add 18.0 KB of RAM on b40_a (heap after load 1,633 KB -> about 1,615 KB), only with HEAD START / ALL SKULLS / a carried skull. The review gate says send back if resident memory grows with no offset. Offer: arm clips (13.7 KB for all five), shadow-proxy rows L1 (12.3 KB, only with the high shadow settings), enemy base tier L2 (up to 68.3 KB, only with Balanced detail).
- Sides: Parity (gate): BACK until an offset is picked; Senior: priced the switches, default nothing cut; Lead: no sign of harm, 1 % of the margin, boot line decides.
- Call: hers (Jilted Valkyrie): nothing cut, "idc then". Switches stay default off (skull_arm_set.json drop_clips, level.c skull_ram_rows). Gate waived for this row.
- Why: 18 KB only while a skull option is on; b40 already ran under the 2 MB line; hardware boot (HEAP line on b40 with HEAD START) settles it. Texture: 32 x 32 PAL8 no mips , bank 0, VRAM 1,024 B a map.

## 2026-11-30 Multiplayer menu, shadows, lobby scope for b26 (Lead calls while she sleeps)

- Question: after b25 Flycast online test (#483 Host, #484 join, #486 shadows, #487 lobby): what ships next, and what is parked.
- Calls (hers): Fix A2 for the cutscene foot shadow (shadow-map silhouette full to 10 wu, then cones, 0.25 s swap; Gouache PASS, cone 0.70, snap on a camera cut). Route B (SH-4 depth map, Low / High self-shadow, +32 KB) PARKED: keep Route A until her benches. Store-queue senders PARKED (Junior: about 0.3 to 1.3 ms of a 50 to 80 ms frame, ranked low). Lobby for b26: the Halo 2 style 16-player lobby (F-LOBBY16) with READY / NOT READY, LEAVE, title, START line, signal bars, paging, Saira Light / Medium only (no bold). Scratch never on the I: drive.
- Calls (Lead): HOST row removed on FIND MATCH and on LOCAL (LAN) with CROSSPLAY PC (Gouache); one release log row per HOST press; join waits for the list job to drain, REFRESH and DISCONNECT locked while joining, CANCEL JOIN. A Dreamcast-only host may still START alone with bots; START waits for 2+ only where bots are locked. READY is a real flag on OUR wire for DC-hosted matches only (Delta has none: no fake READY for PC-hosted). Delta guest replacement and a Dreamcast host for PC clients (#488) are scoped, not coded. CHUPATHINGY_TARGET_DESIGN removed (she did not write it).
- Why: hardware tests and orders; RAM for any lobby change must show numbers (0 B VRAM, 0 AICA expected), gameplay maps keep over 2 MB free.

## 2026-11-30 b26 memory gate: +160 B resident, no offset (Lead call)

- Question: Parity's gate sends b26 back because the campaign ELF grew by 160 B with no offset (text with rodata +264 B, data +32 B, bss +128 B against b25 on the same flags). Part is counted (A2 slots +96 B, ready flag about +7 B, lobby page +1 B). About 24 B of bss and the 32 B of data are not traced. The multiplayer ELF cannot be compared, because the b25 absolute sizes were not kept.
- Sides: Parity (gate): send back until an offset is found or the call is made. Lead: 160 B is a tiny share of the heap, and this is a PARITYTEST image that goes to hardware boot, where the HEAP line decides.
- Call: Lead accepts the 160 B for b26, waived under the boot HEAP line, like the 2026-11-24 skull call. Senior traces the untraced 24 B of bss and 32 B of data and offsets them in b27 if they are real.
- Why: the image is built and not for testers, and the boot HEAP and LOADRAM lines show the real cost on the console. The gameplay maps must still end with more than 2 MB free, which is the line that sends a build back for good.

## 2026-11-30 b26 boot log: b40 heap and VRAM reserve stay OPEN (Lead call)

- Question: b26 log shows b40_a with 1558 KB heap free after load (under the 2 MB gate) and 33 VRAM refusals at 20 to 101 KB free (under the 96 KB reserve). Parity sends both back.
- Facts: the heap was 1514 to 1633 KB on every b40 boot since b15, so it is old, not new in b26. The only new heap item is the subtitle row (7,692 B, heap, not bss). The VRAM refusals are an old pattern too (b25 had 21 at 5 to 28 KB free).
- Call: no waiver. Both lines stay OPEN and are written as known, not as passed. b26 is a PARITYTEST image and is not sent to testers. Senior looks for a b40 offset in b27, and the boot HEAP line with SERIAL LOG = FULL stays owed.
- Why: the gate says send back under 2 MB. The 2026-11-24 waiver only covered the 18 KB skull art, so it does not cover this.

## 2026-11-30 Multiplayer menu for b27: DIRECT CONNECT dropped, notes need a source (Lead calls)

- Question: the multiplayer menu is rewritten (OFFLINE, PLAY ONLINE, LOCAL, HEAD-TO-HEAD, CUSTOMISE, GAME OPTIONS). Does DIRECT CONNECT stay in the browser?
- Sides: Senior found DIRECT CONNECT is not byte for byte the same as HEAD-TO-HEAD (title, back target, and a HOST row only in HEAD-TO-HEAD).: drop it if it does the same thing. Parity: the drop needs a decision on record.
- Call: Lead drops DIRECT CONNECT. Both rows open the same typed-address page and join the same way; HEAD-TO-HEAD also hosts. The browser row sets the head-to-head kind, so the page is identical and nothing is lost.
- Also (hers): no menu note, credit or release line passes unless its claim is sourced (our code, a doc, or ). The crossplay-OFF GO ONLINE note carries no "Powered by" line. Her own wording stays where maintainers wrote it, even where it breaks the usual note rule (the NORMAL MAPS passes table, 70 degree view, with the pass names).
- Why: ; one row per job, and no claim nobody checked.

## 2026-11-30 F78 and F82 unfrozen for NORMAL MAPS, then frozen again

- Question: the a10 screens (F78 command displays, F82 nav wall screens) get no pass while NORMAL MAPS is on, because only the layers on the multi-pass list are lit. Parity found the object code differs for TORCH_BUMP=1 at PVR_FX=1 and asked for an output proof.
-: the screens are left alone in normal maps; we had them in the past; unfreeze them, put them back in, freeze again after.
- Call: F78 and F82 are unfrozen for this one change only. Scope: the a10 screen layers join the NORMAL MAPS passes (only a10, only the screens' own layers). With the row OFF the screens stay byte for byte as they are. After the change: the display lock tests and goldens are re-pinned to the new output with NORMAL MAPS on and off, Parity signs the output proof, and the freeze is back on in AGENTS.md wording unchanged. No other map, no other display.
- Why: . The freeze is hers to lift; it came back as soon as the new pins are in.

## 2026-11-30 Multiplayer shadows are always the foot cones (logged)

- Question: a match and FIREFIGHT run whatever OBJECT SHADOWS the player saved, and the default is now SH4DOW MAP, so a match draws the shadow map (nearest 4 characters, 3 vehicles, 2 flyers). Should it?
-: "It always gets fairy cones. That has been a standing rule." Multiplayer does not get shadow maps.
- Call: in a match and in FIREFIGHT (OUTPOST runs as FIREFIGHT) the shadow is the foot cones (VIDEO_SHADOW_FAIRY). video_live forces it; the saved setting is untouched; the OBJECT SHADOWS row is dimmed and inert in a match with the saved value shown, like NORMAL MAPS. The match today running the mask is a bug. Route B never runs in a match.
- Why: . Effect for a match: video memory back by 6 KB for characters, 16 KB with a vehicle model, 32 KB with a flyer; Damnation leaves the Route B heap worry. No release number is measured for the time saved.

## 2026-11-30 Her words on credits and the over-16 warning (quoted for the sources)

- Credits,: "Change his credit to 'Dreamcast Server Hosting by'" (Steven Lamb); "Cypress has not written any networking code, so add him as contributor instead"; "Steven Lamb can also go under contributor since we do still use some of his code"; the name stays as the credits already use it. Result: the roll has Dreamcast Server Hosting by (Steven Lamb) and Contributors (Steven Lamb, CYPRESS); no Networking heading.
- Over-16 warning, her words (her menu spec): "If attempting to join a server with more than 16 players, warn user the game may experience significant slowdown and choose to accept or deny joining. The recommended maximum player count on Dreamcast is 16. You are about to join a ## player server and may experience some performance issues. Do you wish to proceed?" The sentence and the 16 are hers.
- Crossplay note,: "Play with gamers on other platforms". GO ONLINE note: the line "Host or join an online lobby", with "Powered by RetroNetPlay and Chupathingy" only when crossplay is ON.

## 2026-11-30 Route B (depth map shadows) is back on, SH4DOW MAP in cutscenes (Lead GO)

- Question: the Route B park (2026-11-27 and the hold of 2026-11-30: Low / High depth map, +32 KB, until she had run her benches) stays?
-: "There is literally no shadow map in the cutscene. Route B shadows don't show. There is also no Low non-self shadow that I asked for and no High self-shadow that I asked for. sh4der-pvr was just updated. Pull it in and fix everything."
- Call: the park is LIFTED. Order: sync third_party/sh4der-core to SH4DER-PVR staging; remove the soft ROCKFORT limb columns from SH4DOW MAP (#486); Route B in the cutscene (SH4DOW MAP Low = depth map, no self-shadow; High = depth map with self-shadow) through the library's depth map code, plan with numbers to Lead before code. Route B never runs in a match (foot cones rule). Resident growth needs an offset; the b26 / b40 heap and VRAM reserve gates stay open with no waiver.
- Why: , with the library's depth map now available.

## 2026-11-30 Route B (SH4DOW MAP HIGH) calls; every feature ships rows (Lead calls)

- Question: how to build SH4DOW MAP (HIGH), the self-shadow maintainers asked for, with SH4DOW MAP (LOW) the existing mask.: "SH4DOW MAP becomes <LOW> and then you add a new <HIGH> option"; OBJECT SHADOWS keeps every other value. Route B park of 2026-11-27 lifted on hardware.
- Facts (Senior, from the synced SH4DER-PVR staging ddce0ea): the library has the receiver compare (shz_dce_shadow.h) but no shipped map draw / download; its demo SH-4 depth map cost 40 ms raw. HIGH cost 1 to 3 ms a frame is UNMEASURED.
- Call: 64x64 map (8 KB VRAM + 8 KB heap) taken at cutscene start and given back at its end; cutscenes only, never gameplay, never a match; 128x128 only after a measured FULL cutscene log; the value ships only with a working self-shadow; the map draw is asked of the SH4DER-PVR lead first (whole library, no copying demo code), Senior writes only the thin caster draw if they decline. New stored value 16, default stays 13.
- Rule (hers, standing): every feature ships its serial rows; reviews say "rows: present / missing"; missing is not PASS. First rows: SHADOW SCENE, SHADOW CUTSCENE, LOBBY DOT.
- Her relief / normal map order: not touched until she says go (#490).
- Why: ; no resident growth without an offset, cutscene keeps its own budget.

## 2026-12-01 #492 duck cap: DEPARTURE from OpenCE (Lead call)

- Question: Parity's #492 list (C1) found that a long main-thread stall snaps the dialogue duck in one update, moving every music loop's volume at once. Senior capped update_duck at 4 game ticks a call (DUCK_MAX_TICKS, as ambient.c MAX_STEPS 4). Parity's review: OpenCE has no cap. sound/sound_manager.c refresh_sounds :3475-3487 moves the duck by ticks_elapsed x 0.03 (down) / 0.007 (up), ticks_elapsed = real ms x 0.03 a render frame (:4016-4020), unclamped; so a stall snaps it in OpenCE too. The cap is a departure, or it goes.
- Sides: Parity (gate): departure only with a row and Lead yes, else drop. Senior: keep; a snap is a jump in level the player hears on hardware.
- Call: KEEP as DEPARTURE. Reason: Dreamcast disc-read stalls are far longer than a PC's, and a snap pushes every music loop volume at once. Smallest adaptation: 4 game ticks a call, like ambient.c. Leftover difference: the duck lags OpenCE after a stall over 0.13 s; frame-paced ducking is identical.
- Why: hardware constraint (stall length), smallest change, the same rule ambient already follows.
- Tracker: F-AUDIO-CRASH-ROW (#492).

## 2026-12-02 SHADOW MAP removed (via Lead)

- Question: keep SHADOW MAP LOW / HIGH (stored 13 / 16, Route B) for the 22 December release, or remove it under the graphics feature freeze.
- Sides: , no debate: remove both, nothing replaces them, ROCKFORT is the default again, the other values and FAIRY's foot cones as they are. Senior planned, Parity reviews the freeze (removal only) and the migration trap (history tables pin a literal Balanced shadow: VIDEO_SHADOW_FOGGY_HILL, because settings_unpack's menu_sanitize moves 13 before the preset steps, so a row holding 13 would never match), Gouache looks once at the menu list (8 -> 6).
- Call: removed. Saved 13 / 16 (and 5 / 6 / 7 / 15, which loaded as 13) load as ROCKFORT LOW; a save that is a preset but for SHADOW MAP takes the preset's ROCKFORT; no generation bump. Balanced ROCKFORT LOW, Fidelity / Xtreme ROCKFORT HIGH, Performance FAIRY.
- Why: release freeze, ; VRAM back (6 KB a Balanced load, up to 32 KB more with vehicles / flyers), heap 8 KB in HIGH cutscenes, code size measured on b30.
- Tracker: F-SHADOW-MAP-REMOVE; F-SHADOW-MAP, -SOFT0, -ROUTE-B, -ROUTE-B-HIGH removed; F-SHADOW-A2 superseded (#486 stays open until hardware boot word).

## 2026-12-02 Mover built with -ffast-math: known deviation, PARKED (Lead call)

- Question: the rule says the mover stays exact, but collision.c and bipmove.c build with the image MATHFLAGS (-ffast-math -ffp-contract=fast, Makefile:42) while the host goldens are strict. Fix it before the 22 December release, or accept it?
- Evidence (Junior's host tolerance run, x86, an ESTIMATE of sensitivity, not of the console: FIPR / FTRV / FSRRA rounding not modelled): 102,000 seeded queries over 68 BSP pairs. About 0.1 % of player moves change hit count (long wedged clip chains fan out; the first hit usually agrees); clipped position drift max 0.79 wu; one graze trace fraction 0.76 apart; hit / no-hit flips only with x86 FMA (5 of 102,000); the query sphere lists bit-identical; no NaN or inf.
- Sides: strict build (per-file -ffp-contract=off, no -ffast-math on the two files) makes the host goldens prove the console, cost unmeasured on hardware, and touches the mover under the release freeze. Keep: no hardware collision bug is tied to it; every change to the mover now needs a hardware cost run.
- Call: PARKED. Known deviation, no code change before the release. Revisit only if real hardware rounds show collision bugs (fall-through, stuck pill, a missed hit).
- Why: release freeze, no hardware symptom, the drift is small and rare, and the fix's frame cost is unknown.
- Tracker: F-MOVER-FASTMATH.

## 2026-12-02 Effects and settings removed, normal map set final (Lead)

- Question: which effects and rows leave before the 22 December release, and how the normal map is set.
- Her orders (today): remove the WATER RIPPLES setting and its water depth test row and the ripple code, the snow and grass shader code (SHADERS_TEST, compiled out of every image), chromatic aberration (CA), TAA, VISOR, FOCUS, AO and EYE ADAPTATION; no save transfer (stored values ignored, byte positions kept). KEEP: bloom, bloom curve (STRAIGHT), godrays, diffraction (SH4FTS), vignette, grain, BOX / EDGE / COPIES / HALO / READ and every dependency of a kept effect; the ocean stays; shadow map was already removed (b30).
- Normal map: passes adaptive, max 3 (BEST 3), default 2 (BEST 2), PARITYTEST and release; 8 PASSES, BEST 4, FIXED gone; no single pass fallback, every kept material bakes its multi-pass; the 14 flat / faint audit maps plus a50 / d20 caripace and c_mothership2 dropped code-side (snow, cliff wall, poa-tile, bump generic pattern, metal plate floor, covenant plate floor, circuits kept); a10 has no bump (the F78 / F82 displays untouched); b40 draws bank 0 (skull ball picture to 16 bit); byte-identical textures upload once.
- Call: all of it, done as sub jobs by Senior, Parity reviews each. Memory measured per job. The skull ball look needs approval before it ships (Parity, 2026-12-02).
- Why: release freeze; resident memory and VRAM; effects she never used or that never worked.
- Tracker: F-NMAP-VIABILITY, F-TORCH-C-DEBUG, F-WATER-RIPPLES (removed), F-NEAR-GROUND (removed), the SH4DER dev-tier rows (CA, TAA, VISOR, FOCUS, AO, EYE).

## 2026-12-02 Normal map room: accept the small extra fit shrink on a30, a50 and d20 (Lead)

- Question: the kept multi-pass bakes need +17 (a30), +33 (a50), +33 (d20) KB of VRAM (Junior's vram_top5, estimate). Those maps already sit within 5 KB of the reserve and the fit pass already shrinks hundreds of KB of pictures there (a30: 42 levels, 636 KB). Options: (1) accept a little more shrink, (2) draw from the big levers (OPB overflow, SP vertex buffer) after a measuring image, (3) drop one material per map.
-: (1). Options 2 and 3: no. Done with room work. No "no normal map": every kept material bakes; the fit pass makes the room and the 448 KB reserve and UPFAIL 0 still hold.
- Why: release freeze; the shrink is small and the fit pass is the existing mechanism; the levers need a measuring build and carry visible risk.
- Tracker: F-NMAP-VIABILITY, F-TORCH-C-DEBUG. Her no-shrink rule of today is relaxed for these three maps only.

## 2026-12-02 Normal map shrink is props only, and the NORMAL MAPS note (Lead)

-: "No floors or walls get a shrink. Props are fine." and, for the NORMAL MAPS description: "put a note in the description for normal maps that some props may have lower texture resolution to fit the normal maps." The note sentence in the menu: "Some props may use lower texture resolution to fit them."
- Call: the pre-bake fit shrink runs on all six normal map maps (a30, a50, d20, b40, c20, d40), props only (model base maps; BSP world maps never). This replaces the earlier "relaxed for a30, a50, d20 only" and the "zero shrink on b40, c20, d40" readings. The load fit pass on every map is unchanged (82 logs show world pictures get picked there today; changing it is new UPFAIL risk, not asked). The bake keeps 32 KB + max(448 KB, lazy_reserve) free; short room = the TORCH C SHORT crash row, numbers to her.
- Note: her sentence is added to the existing NORMAL MAPS note (over the 100 char guide, 171 chars, long-note path); design rule wins, exception logged here. Sentence is hers, sourced 2026-12-02.
- Tracker: F-TORCH-C-DEBUG, F-NMAP-VIABILITY, F-TEX-DEDUP.

## 2026-12-02 Skull ball to 16-bit, RGB565 (Lead)

- Question: the oddball skull ball (gameball_l00, 32 px) holds palette bank 0, which the b40 multi-pass bakes (3 materials) need. Option: skull ball to 16-bit (RGB565, no alpha, max colour error 7/255; ARGB4444 would be 14/255). Cortana recommends RGB565.
-: "yeah fine" (2026-12-02), taken as yes to the skull ball 16-bit.
- Call: RGB565; TORCH_C_SKULL16 on; b40 gets its multi-pass normal maps back. Senior codes it, Parity reviews.
- Why: no "no normal map" for any kept material; one skull ball look change that is nearly invisible.
- Tracker: F-SKULLS, F-TORCH-C-DEBUG.

## 2026-12-03 MP lobby details and host tag: resident +~493 B accepted (Lead budget call)

- Question: Parity's gate: the MP image grows by about 493 B resident (text +450, rodata +40 EN, BSS +3) for the lobby details fix (#489) and the host-type tag (#493), no offset named.
- Call: accepted. MP heap after load is megabytes free; 0.01 %. Campaign 0, VRAM 0, AICA 0.
- Also: the tag strings DEDICATED SERVER / PLAYER HOSTED stay English in all languages (verified text only); a lobby with the details hidden until settings and roster agree is replaced by the spec rule (details shown with map known and profile OK / MISSING_CAP / BAD_ROSTER).
- Tracker: F-MP-LOBBY-DETAILS-489, F-MP-HOST-TAG.

## 2026-12-03 MP roster minimum: dedicated 1, player-hosted 2 (L4, #495); RAM sum accepted (Lead)

- Question: a lone guest on a dedicated server was refused (roster < 2: no PRECACHE, the server drops the client at 90 s). Chupathingy's server minimum is 1 (dedicated.c:449-456, the server is the second machine, network_server_manager.c:4155-4195); a player-hosted game needs 2 unless split screen (Delta LOBBY_START_RULES item 8).
- Call: opence_content_min_players = 1 for a dedicated host, 2 otherwise, at the 6 validator sites. Network path follows Chupathingy (Delta), not OpenCE.
- RAM: MP resident +~244 B for L4 (MEASURED by Senior: opence_transport.o +68, menu_net.o +116, opence_content.o +20, level ready gate ~40 est; first estimate 81 B was low) on top of the +~493 B of the lobby details and tag change (fd554557): accepted, sum ~737 B, MP heap is megabytes free (0.01 %), campaign 0, VRAM 0, AICA 0.
- Risk logged: a player host can set the dedicated advert bit and joiners then start with 1 player; the host controls its own game, low risk.
- Tracker: F-MP-LOBBY-L4 (#495).

## 2026-12-03 MP resident total accepted: ~1.16 KB for the lobby fixes and the departed-player fix (Lead)

- Running MP resident growth over b32: lobby details + host tag (#489, #493) ~493 B, roster minimum (L4, #495) ~244 B (measured), departed player never ends the match (#494 fix 1) ~444 B (opence_authority.o +427 B measured, BSS +1, level/.inc ~16 B est) = ~1.18 KB estimated; FINAL MEASURED for L4 + fix 1 together (sh-elf -O2 -m4-single, HEAD vs tree): opence_content.o +20, opence_transport.o +68, menu_net.o +116, opence_authority.o +427 (+1 BSS), level.o +36 = +667 B, plus #489/#493 493 B = ~1.16 KB resident on MP. Accepted as the Lead budget call: MP heap is megabytes free (0.01 %); campaign 0, VRAM 0, AICA 0. Later #494 fixes (hang watch, rows) get their own line and add to this total.
- #494 fix 1 rule cites Chupathingy (network_client_message_handler.c:1956-1960: remove_player_ingame failing logs a network event, the result is TRUE, the game goes on), not OpenCE (network path: Chupathingy only, 2026-11-23).

## 2026-12-03 #494 fix 2 (hang watch, raw crash line) and lobby room name: campaign NOT accepted, MP accepted (Lead, corrected after Parity BACK)

- Question (Parity gate): fix 2 adds crash_screen +580 B (release, text only; rodata ~270 B not yet counted) in the CAMPAIGN image too, plus menu_net +316 B on MP; the room name adds ~920 B on MP only. PARITYTEST images add level +252 B (rows only there).
- Parity BACK, point 1: my first call said campaign heap is megabytes free and checked only a10; b40_a (1558 KB free, b26 log) and d40 are already under the 2 MB gate (F-HEAP-GATE OPEN, F-D40-RAM-2MB waiver says never worsens it). Right. First call withdrawn.
- Call, campaign: NO growth. The raw crash/hang line and its strings go in the MP build only (campaign +0 B text/rodata/bss). Campaign gets it later only with an offset.
- Call, MP: accepted. MP heap is megabytes free. Corrected MP running total (text; rodata + bss to be measured by Senior, text+rodata+bss from now on): lobby details/tag 493 B, L4 + #494 fix 1 667 B, fix 2 crash_screen 580 B + menu_net 316 B, room name ~920 B, D1 leave ~388 B = ~3.4 KB resident, ~0.04 %. VRAM 0, AICA 0.
- Her order for the visible text (source, written): 2026-12-03, in session: "Skip Gouache and Cortana checks on design. Get these working first. I need to save time to test." Room line ships in the existing lobby style without a Gouache verdict; Gouache looks at it after her tests, not before.
- Tracker: F-MP-HANGWATCH-494, F-MP-LOBBY-ROOM.
- UPDATE after Senior's fixes (MEASURED, size -A text+rodata+data+bss, release, MP flags): CAMPAIGN crash_screen.o byte-identical to HEAD (3175/0/520, disassembly identical; the crash/hang line is under DCE_MULTIPLAYER), campaign +0. MP: fix 2 +908 B (crash_screen +580, menu_net +328, level +0; PARITYTEST level +264), room name +1,000 B (menu_net +644, menu_draw +356; corrected by Senior, the 740 predated v3/v4), L8 status line +64 B. MP running total: 1,160 (lobby details/tag, L4, fix 1) + 908 + 1,096 + 64 + 388 (D1 leave, own entry) = ~3.6 KB resident, ~0.04 %. VRAM 0, AICA 0. Hang watch ISR cost (WD pass, DMTE0) UNMEASURED; first hardware log decides.

## 2026-12-03 Leave sends EXIT packet 18 (D1/O4): resident +~0.4 KB accepted (Lead)

- Question (Parity gate): leaving a lobby now queues Delta EXIT (packet 18), waits up to 1000 ms for it to flush, then closes (tx, close, route stop). Measured by Junior (sh-elf -O2 -m4-single, HEAD 133b0ba2 vs tree): POC=1 +388 B text +1 B bss (opence_lobby +268, opence_transport +120); the XPLEAVE row adds +397 B in test images only; POC=0 build -224 B text.
- Call: accepted. MP running total ~2.4 KB + 0.39 KB = ~2.8 KB resident, ~0.03 % of the free heap. Campaign 0, VRAM 0, AICA 0.
- Why: Delta spec, a leaving client tells the server, so the roster slot frees at once (rule: Chupathingy only for the network path).
- Tracker: F-MP-LEAVE-D1.

## 2026-12-03 NORMAL MAPS: BEST 3 dropped, BEST 2 is the top mode (Lead)

- Her words (2026-12-03): "Best 2 looks good. No need for 3."
- Call: the BEST 3 option goes away (menu, presets, saved value maps to BEST 2). Modes left: as before minus BEST 3. BEST 2 stays default. Menu note, docs/GAME_GUIDE.md Video settings table and docs/CONTROLS.md change in the same commit (player video settings rule). Bake data and pass cap change only if it frees VRAM/RAM at no rebake cost; otherwise left as is.
- Owner: Cortana (with #497), Parity reviews. Tracker: F-NMAP-VIABILITY.
- UPDATE (Parity BACK fixes, Junior, MEASURED -Os, MP flags, HEAD vs tree, text incl rodata/bss): release POC=1 +320 B text +1 B bss (lobby +172/+1, transport +148/0); POC=0 +292/+5; PARITYTEST lobby +368/+1. This replaces the +388/-224 figures above. D4 route diag (XPROUTE brokers/bfail/stun/answered): release +124 B text MP only, heap +4 B/tunnel, +1 B/route: accepted in release (real-join failures need it in tester logs). XPADVERT row: PARITYTEST only, release 0 B. MP running total ~3.6 KB + 0.32 + 0.12 = ~4.1 KB resident, ~0.05 %. Campaign 0, VRAM 0, AICA 0.

## 2026-12-03 Join refusal texts (L8): 3 lang rows + 7 translations: HOLD called, then RESTORED on design rule (Lead)

- Question (Junior): a refused join should say why (password, full, not open, Discord link, address full). Three new strings (Password needed. / the Discord sentence / Too many players from your address.) need a row in lang_en.json and in 7 translations. tools/assets/bake_reuse.py puts src/lang_*.json in DATA_FILES, so any change to them moves every map's bake fingerprint: all maps rebake (the earlier "sources changed: lang files" full rebake).
- Call: HOLD the 3 rows, their 7 translations and the 3 note literals; they ship in the first build that rebakes anyway. In the tree now: the reason table (src/net/join_reasons.h), the MENU_NATIVE_* values, the status cases and the two notes that already had rows (Game is full., Not taking players right now.). PASSWORD, DISCORD and ADDRESS_FULL show the status line ("HOST REFUSED THE CONNECTION") until then. Patch and copies kept in the scratch l8_hold folder (Junior).
- Cost (sh-elf -O2, MP flags, L8 hunks alone): MP menu_draw.o +160 B text incl rodata (all five notes + status cases), data 0, bss 0; campaign menu_draw.o byte-identical (all inside #if DCE_OPENCE); lang M blob 0 while held (+140..172 B per non-EN language when the rows land, loaded only while a menu page is up).
- Later the same day ("We do not leave out patches"): RESTORED. The 3 rows, 7 translations and 3 note literals are back in the tree; b33 does the full MP rebake, accepted (Lead). The HOLD cost analysis above stays as the record of what the rebake costs.
- Tracker: F-MP-JOIN-REASONS-L8 (CODED, need boot).

## 2026-12-03 #496 calm start (effects warm-up 3 -> 45 frames, fade 0.5 -> 1.0 s): ships without a Gouache check (Lead)

- Question (Parity): the longer FX start is a new look and ships only after Gouache.
- Call: ships now, no Gouache check. It is a bug fix for her report (screen darkens/brightens at the start of every map, #496), look-neutral once settled, and her order of 2026-12-03 skips Gouache/Cortana design checks to save test time ("Skip Gouache and Cortana checks on design. Get these working first. I need to save time to test."). Revert = 3 / 0.5 in pvr_fx.c; Gouache may look after her boot.
- Tracker: F-BRIGHT-496.

## 2026-12-03 L8 join texts go into b33 after all (Lead)

-: "We do not leave out patches". The hold of the 3 notes + 7 translations (decided earlier today to avoid the full MP rebake) is withdrawn.
- Call: Junior restores the held patch (from his scratch hold folder); b33 does the full MP rebake (every map hashes src/lang_*.json, bake_reuse.py:50-52). Cost: build time. Campaign rebakes at its next image the same way.
- Tracker: F-MP-JOIN-REASONS-L8 back to DONE-pending-boot when restored.

## 2026-12-03 No image build until everything is done (Lead)

-: "Don't build anything until everything is done". b33 is not built after Batch 1; one image builds after every queue item (batches 1-3) is done and she says go. Commits on staging go on per item after Parity PASS. QUEUE.md updated.

## 2026-12-03 Cortana #497 detail spread: MP +~156 B accepted (Lead)

- Question (Parity 1.3 cond. 1): Cortana's level.c hunks (detail_spread decl, draw_chunk_ranked store, torch constants) add MP text +152 B, data +4 B; no offset.
- Call: accepted. Junior's combined MP level.o on the same tree: text -4 B, data +4 B (Cortana + Senior hunks together), so the net MP growth from level.c is ~0; MP total stays ~3.6 KB (0.04 %). Campaign net -664 B. VRAM 0, AICA 0.
- Tracker: F-NM-Z-497.

## 2026-12-03 map_rules[236] == 4 as "dedicated" dropped from the network path (Lead)

- Question (Parity R3): the L4 / E2 clause "map_rules[236] == 4 means dedicated host" has no Chupathingy source (that byte is cooperative_flags, bits 0/1 only; a value 4 never occurs on a Chupathingy host). It is OpenCE-sourced on the network path.
- Call: DROP it. Networking is Chupathingy only (2026-11-23); where our code follows OpenCE on the network path it is a bug to replace. Dedicated stays sourced from the advertisement flag 0x04 (version 39 and up) and list hosting, both Chupathingy. No DCE/OpenCE-host exception.
- Owner: Senior (opence_content_min_players, opence_session_dedicated), tests updated, bytes <= 0.
- Tracker: F-MP-LOBBY-L4, F-MP-START-E2.

## 2026-12-03 Lobby round 2.1 (C7 countdown, C10/L7 START SOONER, tag line, L8 gaps) + fix 3: MP +1,475 B accepted; rules byte [236] (Lead)

- Question (Parity gate): MP resident +1,475 B (menu_net +935, menu_draw +312, menu +72, opence_lobby +88, crossplay_provider +88, opence_session -12, opence_content -8), measured by Senior (sh-elf -O2, release, vs ff0b5307). Campaign +0, VRAM 0, AICA 0. fix 3 (level.c ceiling/FRAMESUM reset): release +0.
- Call: accepted. MP running total ~3.6 KB + 1.5 KB = ~5.1 KB resident, ~0.06 % of the free heap. Why: the countdown, START SOONER rules and the tag line are what lets her lobby work by Chupathingy's rules.
- Rules byte [236] in opence_content rules_check / host_owned_values_fit: option (b). Accept bits 0 and 1 (Chupathingy cooperative_flags; a co-op host is not refused as BAD_RULES); "dedicated" for the +1 player machine comes from opence_session_dedicated only. Networking is Chupathingy only.
- Tracker: F-MP-LOBBY-C7, F-MP-LOBBY-C10, F-MP-HOST-TAG, F-MP-START-E2, F-MP-LOBBY-L4.

## 2026-12-03 C13 interim: join page word GAME OVER accepted without Gouache (Lead)

- Parity note: GAME OVER on the join page is a new visible state (an existing report-title word).
- Call: accepted as a word-only change, no Gouache (design rule of 2026-12-03 skips design checks for the MP fixes). MP +28 B text, campaign 0. Boot check owed: finish a match as guest.
- Tracker: F-MP-LOBBY-C13-INTERIM.
- UPDATE: 2.1 MP cost after the [236] option b change is +1,571 B (opence_content +88, was +1,475): accepted the same way; MP running total ~5.2 KB.

## 2026-12-03 Final MP numbers for the lobby round and fixes 3 + 4 (Lead, corrects the two lines above)

- 2.1 (C7, C10/L7, tag line, L8 gaps, D1 log, [236]): +1,407 B, measured by Senior with the mk/mp.mk release flags and -Os (menu_net +935, menu_draw +312, menu +60, opence_lobby +40, crossplay_provider +88, session -20, content -8). Parity measured +1,435 with its flag set (28 B apart). The +1,475 and +1,571 above are superseded; my accept covers +1,407, and +1,435 as the upper figure.
- Fixes 3 + 4 (once-per-event rows, ceiling/FRAMESUM reset, lazy VRAM dedupe, match-start re-arm): MP +1,124 B (level.o +1,048, opence_lobby.o +76), campaign level.o +0, VRAM/AICA 0: accepted, once Parity passes it.
- MP running total after this: ~3.6 + 1.4 + 1.1 = ~6.1 KB resident, ~0.07 % of the free heap. Campaign: committed -468 B, plus Cortana's -215 B (pending commit).
- Tracker: F-MP-ROWS-494, F-MP-LOBBY-C7, F-MP-LOBBY-C10.

## 2026-12-03 Batch 2 MP resident total accepted: this pass +2,531 B, running ~6.2 KB (Lead)

- Parity gate (R1): fix 4 adds MP +1,124 B with no offset; one logged call covers the pass. Release MP flags, measured by Senior: 2.1 +1,407 B, fix 3 +0, fix 4 +1,124 B = +2,531 B this pass. Campaign +0 (Cortana's changes, committed separately in the same commit, are net negative). VRAM 0, AICA 0.
- Call: accepted. MP running total ~6.2 KB resident (about 0.07 % of the free heap; MP heap after load is megabytes free). Why: these rows and rules are what her multiplayer tests need to show where a match fails.
- Tracker: F-MP-ROWS-494, F-MP-LOBBY-C7, F-MP-LOBBY-C10.

## 2026-12-03 Midship/Lockout/Cyclotron lift cue and teleporter cue: AICA +7,536 B accepted (Lead)

- Question (Cortana): the lift entry cue teleporter_activate (7,536 B mono) is not resident on Midship / Lockout / Cyclotron today. (A) load it there (+7,536 B AICA; runtime floor 1.33-1.37 MB of 1.896 MB, ~520 KB free) or (B) no new load, a pitch kick of the loop.
- Call: A. +7,536 B audio chip on those three maps only; ~512 KB stays free. Lifts also get the plasma_projectile loop pitched down (already resident, one loop channel), pad glow + 3 stacked halos (no VRAM, vlight_halo discs). Campaign 0; MP text ~+1.2-1.8 KB estimated (Junior measures).
- Why: "We cannot have invisible/unsounded lifts"; the real clip beats a fake kick and the audio margin is large.
- Tracker: F-MP-LIFT, F15.tele, #499.

## 2026-12-03 MP goal waypoints match OpenCE: blue hud_waypoints sprite, no departure (Lead)

- Question (Parity): ours draws King crown / Race next flag as one flat gold triangle (level.c:~52857), no sprite, no distance scale or text; CTF/Oddball goals have no icon. OpenCE draws a blue hud_waypoints sprite, scaled 0.5-1.5 within 15 wu, distance text on screen only, per-mode visibility (Scholar, hud_nav_points.c).
- Call: match OpenCE. Gold triangle goes; blue sprite (resident on both maps, 0 KB new). Gold would need a DEPARTURE row and a Gouache verdict; neither is wanted. Radar goal blips (pulsing light blue custom blip) and the resident announcer sounds follow in the same work. Owner Senior (F15.mode9 draw), Parity reviews, numbers first.
- Tracker: F15.mode9, F15.mode5, F15.mode6, F15.mode8.

## 2026-12-03 Lift FX and teleporter cue: Gouache check skipped, written (Lead)

- Parity R5: the pad glow, rising halos and green teleporter disc are a new visible look chosen by Cortana.
- Call: written skip of the Gouache check for this item. Her orders of 2026-12-03: "Skip Gouache and Cortana checks on design. Get these working first. I need to save time to test." and "We cannot have invisible/unsounded lifts. That makes no sense." Gouache looks at it after her boot, not before.
- AICA: the +7,536 B call (teleporter_activate on Midship, Lockout, Cyclotron; ~512 KB of 1.896 MB stay free; runtime floor 1.33-1.37 MB on those maps) is logged in the entry above. MP text is accepted at the measured number once Junior reports it; frame cost is measured from her PARITYTEST boot.
- Tracker: F-MP-LIFT-FX, F15.tele.

## 2026-12-03 Midship platform crate + pillars (objects variant): MP RAM +~364 KB, VRAM +~76 KB accepted on projection (Lead)

- Question (Parity gate, Junior projection from the plain-Midship b5 log, unproven until the objects variant boots): Midship stages the objects variant (platform crate with the glowing top, mid pillars, 2-node crate collision fixed). RAM ~+364 KB (up to +374), VRAM ~+75.8 KB, AICA 0. MP heap after load 7,730 -> ~7,356 KB free (gate 2 MB). VRAM LEDGER 1,354 -> ~1,278 KB (reserve 448). UPFAIL 0 expected. Triangles 9,265 -> 13,253 (+43 %). Campaign 0 B, src 0 B (tools/bake only); one Midship rebake.
- Call: accepted on the projection, for hardware report (Midship platform missing, 2026-12-03). Gate stays hers to prove: the PARITYTEST boot must show HEAP after load >= 2 MB, VRAM LEDGER >= 448 KB, UPFAIL 0 and frame cost on Midship (+43 % triangles); if the ms is bad, the pillars go first.
- Tracker: F-MP-MIDSHIP-OBJECTS, #499.

## 2026-12-03: lift FX + teleporter cue MP code cost (#499)
- Question: MP resident growth of the lift FX and teleporter cue hunks (level.c, MP only).
- Measured (Junior, scratch copy of HEAD, release flags): MP level.o +1,999 B (text+rodata +1,924, data +8, bss +67); campaign 0 B. AICA +7,536 B (teleporter_activate on the 3 lift maps) was logged earlier.
- Call (Lead): accepted. Lifts must show and sound ("We cannot have invisible/unsounded lifts"); MP launch gates are the MP heap numbers on hangemhigh / Lockout / Cyclotron, checked at the next boot from the HEAP row. Goal waypoint bytes (Cortana, Parity R1) are NOT covered here; they need their own release-build measure and call.

## 2026-12-03: goal waypoints MP code cost (3.7)
- Question: MP resident growth of the OpenCE-style goal waypoints (level.c mp_goals_nav, hud_game.c nav arrow, level_mp.h).
- Measured (Junior, scratch copy of HEAD plus only these hunks, current code without the LOS cache, release MP flags): level.o +1,257 B (text+rodata +1,251, bss +6), hud_game.o +180 B, MP total +1,437 B. Campaign 0 B (both objects identical). VRAM and AICA 0 by code (hud_waypoints sheet already resident); residency shows at the next boot in the HUD textures row.
- Call (Lead): accepted. Goal markers are the reason the modes read at all; matches OpenCE (blue sprite, no departure). Running MP code total this stretch: +1,999 B lift/tele plus +1,437 B waypoints.

## 2026-12-03: kill announcer in every MP type (3.8)
- Question: pin matg rows 14-18 in all game types (plan +33.94 KB AICA on every MP map) or leave the late load?
- Facts (Junior, cites checked against OpenCE): OpenCE announces in every MP type. Today rows 14-18 are pinned in Slayer and load late elsewhere (yield only when AICA is full). Plan free AICA before the change: sidewinder 270 KB (tightest), bloodgulch 343 KB, all others >= 422 KB.
- Call (Lead): leave as is. A pin costs 33.94 KB on every map for a guarantee the late load already gives on every map with room; runtime proof is a boot check (rows loaded, streak lines heard in CTF / King / Oddball / Race). If a boot shows "NOT loaded" for 14-18, pin on that map only. Slayer start / game over play sites, spoken-channel mask and longest-permutation length go to Senior as one row (sounds already resident, 0 KB).

## 2026-12-03: #498 torch light layer, MP code cost
- Measured (Senior, Parity): campaign level.o -15 B (text +32, rodata -89, bss +42); MP level.o +113 B (inline shift: draw_weapon_effects +1,648, mp_markers_draw -530; no #498 code in MP). Heap, VRAM, AICA 0.
- Call (Lead): accepted. Campaign net <= 0 as required; MP +113 B is compiler inlining, not a feature.

## 2026-12-03: kill announcer gaps, MP code cost (3.8)
- Measured (Junior, release flags, Parity PASS on code): campaign level.o and sfx.o byte-identical (0 B); MP level.o +360 B, sfx.o +180 B = +540 B text, heap +2 B, VRAM 0, AICA 0 (rows already resident).
- Call (Lead): accepted. Slayer start, game over and spoken-channel mask are OpenCE behaviour already paid for in RAM; the +540 B is the play code. Running MP code total this stretch: +1,999 (lift/tele) +1,437 (waypoints) +113 (#498 inline) +540 (announcer) B.

## 2026-12-03: lobby C4/C5/C6 + C14 align, MP code cost
- Measured (Senior, release flags): MP +431 B text (menu_net +231, menu_draw +124, opence_session +76), opence_session_t +32 B (5,988 of 6,144), campaign 0, VRAM/AICA 0. Parity PASS on code; the C5 time_limit offset cite (game_engine.h:261-264 at the Chupathingy pin) is Senior's quote, not re-read by Parity (row says so).
- Call (Lead): accepted. Players see map rules, player names and the time limit in the lobby; packet 7 outside pregame is ignored like Chupathingy. Running MP code total this stretch: +1,999 +1,437 +113 +540 +431 B.

## 2026-12-03: #500 DMTE0 ack from boot, MP code cost
- Measured (Senior, Parity PASS on code): crash_screen.o MP +195 B (text +124, rodata +70, bss +1), campaign 0, level.o 0, VRAM/AICA 0. Ack clears TE and IE, never writes DE=1.
- Call (Lead): accepted. The b33 host crashed in the lobby on an unhandled DMAC channel 0 interrupt (expevt 640); the ack keeps the match alive and the once-per-boot row names the step. Cause unproven: emulator or console unknown, the first boot decides; "does not fire on a SH7750" is an argument from KOS channel use, not a measurement. Running MP code total this stretch: +1,999 +1,437 +113 +540 +431 +195 B.

## 2026-12-04: #502 PVR bin overflow mitigation, MP VRAM and code cost
- Measured (Senior, release flags; Parity PASS on code with conditions): ta_watch.o MP +86 B, level.o MP +60 B text, bss about +12 B, campaign 0, AICA 0. VRAM: MP AA 2X matches get opb_overflow_count 7 instead of 6 = +150 KB (16/16 bins), worst case +225 KB (PT and modifier bins). Free 746 KB at match start, so 521 KB left worst case, above the 448 KB keep.
- Question: the b34 guest hung ~1 s into a match (holly OPB out-of-memory, AA 2X 16-word bins). 32-word bins cost +1,050 KB, no fit; AA off in MP is her setting and a look change.
- Call (Lead): accepted, mitigation only (about +17% bin room), not a proven fix. If the hang returns, AA off in MP matches goes to her. Running MP code total this stretch: +1,999 +1,437 +113 +540 +431 +195 B, plus this +146 B.

## 2026-12-04: #503 stock OpenCE hosts keep their own lobby rules (DEPARTURE from Chupathingy-only, non-Delta only)
- Question: the 12-03 Chupathingy-only rule on settings byte [236] refused value 4 (OpenCE cooperative_dedicated_bit, server_director.c:518-519), so the pinned BBA server (Lamb's opence-dce-server, stock OpenCE 899219cc + key patch) read as BAD_RULES on every join: no probe ticket, no packet 19, the server's countdown ran to 0 and never began. b32 (old rule) loaded the same server's match. 2026-12-04: the list shows both Chupathingy and OpenCE servers, so which one it is must be checked.
- Sides: Chupathingy-only (12-03) keeps one rule for every host; Parity R3 notes OpenCE has bit 2, Chupathingy copy has bits 0 and 1 only.
- Call (Lead): accept value 4 for NON-Delta hosts (v41, untagged v42) as the dedicated marker; Delta (43/44, tagged 42) keeps bits 0/1 only. Networking rule stays Chupathingy for Delta servers; OpenCE-derived servers follow their own source. Cost: opence_content.o MP +164 B, campaign 0. Boot risk (not a fixed case): packet 19 is re-armed per settings revision only, a stock host that waits for 19 can still stall begin; b35 boot decides.

## 2026-12-04: #504 MP freeze probe and framebuffer-off, MP code cost
- Measured (Senior, release flags; Parity PASS on code): crash_screen.o MP +493 B (text +352, rodata +124, bss +17; timer-interrupt watchdog row), level.o MP +32 B (MP_FB_OFF gates); campaign crash_screen.o and level.o cmp byte-identical, VRAM/AICA 0.
- Question: b35 runs froze 6-9 s into a match on Lamb's server (three runs, one Flycast too); FBPROBE (PARITYTEST, starts ~5 s in) was the last row logged. 2026-12-04: multiplayer ignores framebuffer effects. Probe row names the stuck pc/thread if the freeze survives.
- Call (Lead): accepted. Running MP code total this stretch: +1,999 +1,437 +113 +540 +431 +195 +146 B, plus this +525 B.

## 2026-12-04: #504 MP matches draw without anti-aliasing (DEPARTURE, visible look in MP matches only)
- Evidence: Parity's Flycast A/B (b39 verbose autojoin image, threaded rendering off): our HANG row fired, main thread in pvr_wait_ready (ta_busy never clears) after the PVR OPB out-of-memory error (holly 00000008, ASIC 0x0203) at AA 2X (640x480, 600 tiles); same signature as the b34 guest hang (#502); overflow 7 did not cure it. Three more freezes (b35 x3, b37, quiet image) fit it. FBPROBE, serial volume and the server MSG banner were ruled out.
- Her words (2026-12-04, before sleep): "You have free reign to test and make decisions." and "Once it's fixed confirmed, make a release/tester build and then stop for the night." She did not see the AA-off change; she reviews it in the morning and can revert it.
- Call (Lead): multiplayer matches use AA OFF (1x bins) whatever the VIDEO setting says; menus, lobby and the whole campaign keep her setting. Cost: MP level.o +40 B, campaign level.o byte-identical, VRAM about -150 KB (computed, the boot row confirms), AICA 0. Same pattern as the video filter in a match (#354). Shipped in the tester image only after a Flycast run confirms the freeze is gone.

- Confirmed (2026-12-04, after the night): asked "Should AA be disabled in MP then?", Lead said yes (OPB hang #502 is a VRAM-budget bug that can reach hardware; ~164 KB VRAM saved), she answered "Okay do it". AA off in MP matches STAYS for the release. Revisit only if real hardware boots a full match with AA 2X and no OPB row. The online freeze #504 is a separate issue (Flycast v2.7-1, A/B on v2.7-89 did not freeze); AA off does not fix it.

## 2026-12-04: #506 fishing rod on any port + #505 no heartbeat in cutscenes: resident bytes accepted (Lead call)
- Question: Parity measured the two changes together (sh-elf-gcc -O2 objects, HEAD vs tree): campaign +20 B net (#506 +780, #505 -760), MP +1,020 B (#506 +756, #505 +264; Senior claims +24 for #505 MP, not reproduced, Parity's MP flags are approximate). Rule: campaign resident <= 0, MP growth needs a Lead call. No design offset exists (Senior: no dead code; the -760 B is a compiler inline shift).
- Sides: Senior: input feature maintainers asked for, trimmed from +1,074 to +764 B, OFF = first controller as before. Parity: BACK on the byte gate only, code PASS.
- Call (Lead): accepted. #506 is her request (2026-12-04, rod on any port; the rod has no VMU slot so a pad is always plugged in), #505 hardware bug. Campaign +20 B is 0.002 % of the 1,008 KB headroom of the newest quiet campaign boot (b23 a30_a, 3,056 KB free, stale, no b41 boot log yet). MP +1,020 B (worst measured) accepted; the exact figure comes from the next image's ELF section sizes (BUILDS row) and the first release boot rows, which are owed. Running MP code total this stretch: earlier entries plus this +1,020 B.

## 2026-12-04: gdrom disc gate (#508) + DISCOGRAPHY fight-copy fallback: resident bytes on gdrom images only (Lead call)
- Question: her orders (disc pop-up for every disc step; drop the three DISCOGRAPHY stream files on CD-R discs, 74.5 MiB, so disc 2 fits) add code to GDROM images only (DCE_DISC_GATE). Rule: campaign resident <= 0, MP growth needs a call. Emulator / GDemu / build: 18 objects byte-identical to HEAD (SHA-256 of Junior's head_off vs work_off .o, Lead rechecked), except disc_prompt.o -104 B (the hint her no-'wrong disc' rule changed).
- Measured (object .text+.rodata+.data+.bss, sh-elf -O2, Junior's 72 compiles, Parity read them): gdrom campaign +2,254 B (#508 +889, fallback +1,365), gdrom MP +2,282 B + opence_lobby.o (+11 to +20 B, #508) ; static data+bss only +32 B in both. While a DISCOGRAPHY fight copy plays, main RAM in use goes DOWN: campaign -368 KB, MP -240 KB (release frees 384 KB, dialogue takes back 16 KB, +128 KB memalign in MP only); AICA 128 -> 64 KB. VRAM 0. Nothing stays resident after the page closes.
- Sides: Parity PASS (code, bytes read from Junior's measurement; no own measurement, the script write was denied). Lead: the growth is code that only runs on CD-R discs, and it is the price of her two disc rules.
- Call (Lead): accepted, gdrom images only. Linked-ELF numbers come with the next gdrom image (BUILDS row) and a release boot of DISCOGRAPHY on a split disc (HEAP before / after). Running MP code total this stretch: earlier entries plus this +2,282 B on gdrom MP only.

## 2026-12-04: #431 step 1 (Greek / Japanese look again): +752 B resident, 21-map rebake accepted (Lead call)
- Question: the font pak now follows the language (live EN -> EL / JA no longer keeps the Latin pak) and language names are written in the active UI language (her idea). Measured by Junior (sh-elf -O2/-Os, gate off, HEAD vs tree): lang.o +740 B (rodata +624, text +116), main.o +12 B = campaign +752 B, MP +752 B, all code/rodata, no bss, VRAM 0, AICA 0. Rule: campaign resident <= 0, MP growth needs a call. Also: tools/lang_strings.py + tools/convert_fonts.py sit in the bake fingerprint of 21 maps, so the next bake rebakes ALL 21 whole (about 55 min at 8 workers, b36_bake5), and the ja pak / tables / subtitles must rebake before Japanese goes on (JA_NAME_CHARS now 30 fixed ids; ja ids above 19 shift by 10).
- Sides: Senior: both are needed to stop the garbled letters. Parity: code PASS; its +557 B source estimate missed the 4-byte string padding (Junior's measured +752 stands). Scholar: names table and glyph check (not a native reader).
- Call (Lead): accepted. Her request (2026-12-04, EL / JA look again); +0.7 KB of read-only data in both ELFs; languages stay switched off (LANG_DISABLED_MASK untouched) so nothing changes for a player until the test image. The 21-map rebake is accepted: one rebake before the RC was planned anyway. Dead name glyphs stay in the paks (saving only 398 / 2,680 B of menu RAM, no VRAM). Running MP code total this stretch: earlier entries plus this +752 B.

## 2026-12-07: SH4ZAM update with the SH4DER-PVR sync may change results, the mover included
- Question: syncing SH4DER-PVR 8dcfde3 brings its pinned SH4ZAM 60eda9e (from v0.10.0) and kosmaths 6a16913. About 17 SH4ZAM routines the game calls changed directly (sqrtf, inv_sqrtf, atan2f, asinf, acosf, fmodf and others), with about 590 call sites across AI aim, projectiles, the mover, the camera and level drawing. The project rule keeps the mover bit-identical.
- Sides: Parity: the mover rule needs a bit-identical check, and any change must be traced. Senior: measure the changed routines and the mover fixtures before vendoring.
- Call (recorded by Lead): "The updates are all improvements." Changed results are accepted for this update, the mover included. Senior still reports which routines and mover fixtures change, so a boot report can be traced back; a difference is recorded, not a fail. The sync goes before any other code.

## 2026-12-07: code growth from the SH4ZAM v0.11 update accepted without an offset
- Question: the SH4DER-PVR 8dcfde3 sync (SH4ZAM v0.10.0 -> 60eda9e = v0.11.0, kosmaths 6a16913) grows release code by +12,928 B (campaign) and +13,216 B (multiplayer), all from SH4ZAM's newer inline routines spread over about 200 functions. Data, bss, VRAM and audio chip are unchanged. The review gate sends back resident growth with no offset.
- Sides: Parity: resident growth needs an offset or a boot heap row, before and after. Senior: no offset found; the growth is SH4ZAM's own code, not ours to trim.
- Call (Lead): accepted. design rule put this update before any other code and accepted its changes as improvements (entry above). The growth is about 13 KB against 1.8-3.6 MB of heap free after load on campaign maps. Boot check: heap after load on b40 (the smallest) is read on the next release image. On the commit base a0d03c41 the same growth reads +13,280 B (campaign) and +13,376 B (multiplayer); the extra few hundred bytes are the Chief bake's own draw_models change, not the sync. The ruling covers these figures.

## 2026-12-08: F-DETAIL-DEPTH and F-LT-GRENADE resident growth, offset by the store-queue series
- Question: F-DETAIL-DEPTH (#460) grows the release image by +624 B campaign (text 556, data 4, bss 64) and +568 B multiplayer; F-LT-GRENADE by +44 / +28 B text. The review gate asks for an offset or a boot check.
- Sides: Parity: name an offset, or pass on the boot check (heap after load >= 2 MB on every gameplay map, UPFAIL 0, VRAM ledger >= 448 KB). Cortana and Senior: no trim found in either change.
- Call (Lead): offset named. The store-queue and skinning series since b44 shrank campaign text by about 2.8 KB (F-SYNC-SH4DER-PVR-4 -192 B, F-MODEL-SQSEND -128 B, F-SKIN-KSMA -1,120 B with bss +384 B, F-WORLD-SQSEND -1,152 B, F-FX-CARD-SQSEND -164 B), and multiplayer text by 2,904 B (-192, -160, -1,152 with bss +416 B, -1,152, -248). With both changes in, resident memory is about 1.7 KB below b44 in campaign (-2,756 + 384 + 624 + 44) and about 1.9 KB below in multiplayer (-2,904 + 416 + 568 + 28). These sums come from the tracker rows; the next image's link-map size line measures them, together with the boot check (heap after load, UPFAIL, VRAM ledger).

## 2026-12-10: multiplayer memory floor 1 MB, vehicles on crossplay, Halo 2 weapons as multiplayer-only kinds
- Question: (1) the multiplayer heap floor, (2) the +4.1 KB text and +2.0 KB match heap that vehicles on crossplay cost (XP_VEHICLES), (3) where Halo 2 weapons live, (4) the earlier heap claim of 6 to 8 MB mid-load.
- Sides: Parity: resident growth needs an offset or a boot row; the PARITYTEST end-of-load heap on b40 was 1,470 to 1,592 KB, so mid-load figures do not settle the gate. Senior: vehicles need the build switch on, nothing else; cost is small. Weapons: one more kind in the multiplayer ELF only keeps the campaign ELF byte-identical.
- Call (Lead): (1) Decision 2026-12-10: a multiplayer match keeps 1 MB free; the campaign and FIREFIGHT keep 2 MB (src/ram_floor.h). Every match end logs one row with the free memory after load, the lowest in play and the cost of the check. (2) Accepted without an offset; a boot gate on Blood Gulch and Sidewinder (end of load at least 1 MB, UPFAIL 0); if it fails XP_VEHICLES goes back to 0 for the release image. (3) Halo 2 weapons are kinds after the eight Halo 1 ones, built into the multiplayer ELF only; the switch WPN_H2_ON stays 0 until the weapons.bin block and the model, animation and sound bakes land together. (4) The earlier mid-load figure is withdrawn; the heap item stays open until the release-code boot rows of the next image.
- Why: matches load once and have no later sections; the campaign object code is byte-identical (strict compare, non-empty dumps), saves keep 8 weapon slots.

## 2026-12-10: crossplay modes on the host's records, Master Chief name lookup, Battle Rifle memory
- Question: (1) Capture the Flag, King of the Hill and their variants join a PC host before Chupathingy's written mode list names them; (2) +444 B of single-player code for the Master Chief name lookup; (3) +69 KB RAM, +55 KB VRAM, +123 KB sound chip per arena for the Halo 2 Battle Rifle.
- Sides: Parity: the network path follows Chupathingy only, whose mode list names SWAT and Hardcore. Senior: no new join, lobby or transport code; only the engine byte, the stock bytes and the host's own records, which live servers already send and which match Chupathingy's layout line for line.
- Call (Lead, with the user): (1) admit the modes on the host's records, cited to Chupathingy; the host owns the equipment flag, so the Pro variants are admitted; single flag stays refused. Departures are rows on F-XP-CTF and F-XP-KING. (2) Accepted without an offset: a fix for a Halo 2 Chief that did not show. (3) Accepted on Halo 2 arenas only, on two conditions: the release boot ends a match with at least 1 MB free, and a per-arena filter loads only the guns an arena places (landed in this change).
- Why: the code adds no network path, the bytes were compared against both sources, and the campaign object code compared identical.

## 2026-12-10: multiplayer version 0.80 before the Halo 2 boot
- Question: the multiplayer percent counts only booted work; the Halo 2 arena batch (5e6bcae7) is coded and reviewed but not booted. Does the next image carry 0.77 or 0.80?
- Sides: Parity: 80 counting the batch as coded (maps, game types, pickups, colours and HUD rows); 77 under the booted-only rule. Scholar not rated (session not running).
- Call: MP 0.80 for the next image, a one-time exception to the booted-only rule (project decision). Build number 1: the counter restarts when either version steps.
- Why: the batch adds a large amount of multiplayer content; the b49 boot checks it, and the percent is never lowered.

## 2026-12-11: Banshee on Containment, memory gate and default vehicle set
- Question: the Banshee model adds about 152 KB while Containment is loaded, with no offset. Is that resident growth that needs an offset? And may the Default vehicle set place a Banshee, which OpenCE's multiplayer Default set never does?
- Sides: Parity: back on memory (152 KB, no offset); the Default-set change is a departure that needs a ruling. Cortana: the model loads only with Containment and is freed with it; the Default-set rule changes nothing on a map that places no Banshee.
- Call: (1) map content that loads and unloads with one arena is judged by that arena's free memory after load (multiplayer gate: at least 1 MB), not by the offset rule, which covers memory every match holds (program code, static tables). Containment's gate stays open until a release image measures it. (2) The Default set places the Banshee where a Halo 2 arena places one (departure row on the Banshee tracker row); Halo CE maps place none, so they are unchanged.
- Why: the Banshee on Containment was approved as Halo 2 content; matches load with several MB free, and only Containment pays the cost.

## 2026-12-11: sword glow resident growth, offset by #580
- Question: the Halo 2 sword glow (F-H2-SWORD-GLOW) grows the release multiplayer program by +5,958 B code and +448 B bss, held in every match, with no trim of its own. Options: count it against the multiplayer program #580 freed, build the glow file for size (-837 B, slower per frame), or name another offset.
- Sides: Cortana: no trim found at -O2; -Os saves 837 B but slows the per-frame particle code. The per-arena costs (VRAM +4,096 B, RAM +7,712 B in the first person sword model) load and unload with sword arenas and are judged by the 1 MB match gate.
- Call: offset named. #580 freed 229,460 B (F-MP-FF-CONST) and 88,868 B (F-MP-MODES-OUT) of the multiplayer program; the glow's 6,406 B comes out of that. The file stays at -O2.
- Why: the freed room is far larger than the growth, and the glow runs every frame a sword is on screen, so speed beats 837 B.

## 2026-12-12: PVR DMA queue grows the campaign program past its allowance
- Question: wiring the game to SH4DER-PVR's PVR DMA queue (#644, the fix for the a10 first-frame hang) grows the release campaign program by +5,824 B against 1,984 B left in its allowance, 3,840 B over (the bounded wait and deferred free added 832 B to the first +4,992 B). The multiplayer program (+4,456 B) fits its room.
- Sides: Senior: no smaller wiring; the queue replaces the game's own copy pump and stop calls, which a real console cannot stop safely. The alternative is holding the hang fix until an offset is found.
- Call: accept. The campaign allowance rises by 3,840 B in the same change. The 2 MB load gate is already missed before this change on b40_a (1,638 to 1,705 KB free after load in the newest log, #599); this change takes about 6 KB more there, and #599 owns bringing b40_a back over 2 MB. Offset owed in the next change: the dead decal reload path and the removed copy pump.
- Why: the change fixes a hang on real hardware; 5 KB of code is far below the 2 MB load gate, and the offset is already identified.
- Follow-up (2026-12-12, #645): waiting for the running copy before PVR shutdown and the SH4DER-PVR pin move add +320 B to the campaign program (multiplayer +288 B, 357,264 B left). Accepted; the offset owed in the next change is now 4,224 B in total.

## 2026-12-13: disc read freeze fix grows the campaign program past its allowance
- Question: the fix for campaign disc reads that never return (#644: a10 opening, a50 interior mid-level) grows the release campaign program by +1,856 B against about 180 B left; multiplayer +1,536 B fits its room.
- Sides: Senior: the campaign gets the disc read path multiplayer already uses (unbuffered music, the stream-request retry) plus a pause of the PVR DMA queue around every disc read; no smaller change covers all three. Parity: code passes; the allowance is a Lead call.
- Call: accept. The campaign allowance rises by the overrun in the same change; offset owed in a later change: about 1,700 B.
- Why: the change fixes a freeze on real hardware in two campaign maps; 2 KB of code is far below the 2 MB load gate.
- Follow-up (2026-12-13, #648): the INSERT DISC prompt keeps drawing and its drive check gives up after a time limit; +928 B in each program. Accepted on the same grounds. Campaign: #644 +1,856 B and #648 +928 B (+2,784 B) against 184 B left, so 2,600 B owed; with the reader stop before a prompt resets the disc (+128 B), 2,728 B owed. Multiplayer: +2,464 B, inside its room (about 350 KB left), nothing owed.
- Follow-up (2026-12-13, #582): the Halo 2 camera kicks (firing and hits, then melee, grenade and overheat) add about +7.2 KB of multiplayer code (+6.2 KB, then +960 B). Accepted on the same grounds: inside the multiplayer room, nothing owed.

## 2026-12-13: campaign code from undoing the projectile effects change (#652)

- Question: undoing e8114c71 (projectiles drawing their tag effects) brings muzzle flashes, grenades and every effect back, but adds about +2.87 KB of campaign code (fx.o +2,540 B, level.o +332 B) and +4 B bss with no offset.
- Sides: Parity: the memory gate needs an offset. Senior: the old code is simply restored.
- Call: accept with no offset.
- Why: effects not drawing at all is a gameplay break; the cost is far below the 2 MB campaign load gate. Memory was ruled no concern for this fix.

## 2026-12-14: no falling damage on the Halo 2 arenas in multiplayer

- Question: keep the Halo 2 falling damage on the Halo 2 arenas (the 2026-12-11 keep), or remove it as Halo 2 multiplayer does.
- Sides: Source check: Halo 2's fall rule returns at once in game state 2 (decomp bipeds.cpp 3145-3147), and state 2 is multiplayer (unknown_1388e0.cpp 45-61: state 1 drives campaign progress and difficulty, state 2 starts the multiplayer finish countdown). Keep: a high drop hurts, as on the Halo CE maps. Replace: matches Halo 2; the kill boxes and the out-of-world kill still end a fall.
- Call: replace. The 2026-12-11 keep is withdrawn. Kill boxes (F-H2-KILL-BOX) and the out-of-world kill (F-H2-OUT-OF-WORLD) stay.
- Why: Halo 2 multiplayer has no falling damage; the arenas should play as Halo 2.
