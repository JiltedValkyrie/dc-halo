# Release-candidate hardware rounds 16-20 Dec (Junior, 2026-12-02, paper only, from docs/archive/build/HW_TEST_MATRIX.md; Parity review folded in)

Release 2026-12-22. 21 Dec = buffer. Nothing here is booted. Hours below are ESTIMATE, not measured.

## Question for verification (answer decides days 2-4)
Is there a SECOND PERSON with a second console for the MP rows (M1-M8, M9 / M10 2P)? If no: MP rows run as far as one console allows (M8 2P load needs two); Lead picks the drop order below.

## Rules for all days
- Images: the GO image = the LAST image made, named on the sheet. Every campaign map and M1-M7 run on it, or the maps / rows a fix touched are re-tested on it (list in the sheet). M7 also needs one OLDER build: "RC + older build for M7 only".
- Release image only. Fixes small; graphics frozen. Every fix = new image.
- Memory is NOT read on hardware (VRAM ledger, HEAP line and crumb row are dev-only or crash-page-only, not on a release image). Release memory numbers (Lead's call) come from a Flycast serial log of the release image: release QUIET keeps HEAP after load and VRAM LEDGER end of load (LOADRAM is dropped). The memory table is EMULATOR numbers, not hardware. Hardware only proves: loads, plays, no crash.
- IO photo (matrix 4b.1) is NOT in the RC: needs a PARITYTEST image and an IO row that does not exist. Separate PARITYTEST round if wanted.
- A/B boot (matrix 4b.2): FAST CACHE WRITES OFF is a PARITYTEST-only toggle (DEBUG > INFO, last row, af709e07), so the RC cannot do it. If a sparkle / hard lock shows: PARITYTEST image, same map, same spot, same save.
- GDemu for days 1-4, shipped-disc boot on day 5 (see GO). Image name + build number photographed first, every session.
- Every FAIL: crash photo protocol (matrix section 4), issue by Lead the same day, before the next image. Round sheet (matrix section 6) same day. Risk order inside a day.

## Plan
| Day | Campaign (matrix section 2, 8 checks per map) | MP (matrix section 3) | She photographs |
|---|---|---|---|
| 16 Dec | a10 (#491 DCAI marine: talk early, leave, return; frozen displays: look only), c40 (Banshee zone change, CINE WATCH), d20 (hangar load #289) | M1 host, M2 join, M3 crossplay, M4 5 min match, 2 consoles | per map: footer; load bar end + seconds; one shot per cutscene end; pause menu; end-of-map screen. MP: both screens at match end (scores must match), refusal text if any |
| 17 Dec | a30 (energy bridge panel), a50, b30 (vehicles stay #286), b40 | M5 cable pull, M6 late join, M7 version mismatch (RC + older build) | same as 16; M5: client menu after the drop; M7: the refusal text |
| 18 Dec | c10, c20, d40 | M8 every baked MP map once, 2 player load + 60 s (count from disc_mp of the image; boardingaction + hangemhigh first) | MP: per map one shot spawned in game, footer; any hang = crash protocol |
| 19 Dec | full campaign flow on a FRESH save, first half (a10 -> b40 by the game's own flow; about 5 h ESTIMATE) + 20 min soak on the longest map | M11 5 map changes in one session | any hitch over 1 s: photo + map + spot; a crash = protocol |
| 20 Dec | full campaign second half (c10 -> d40, about 4 h ESTIMATE) + re-test of day 1-4 FAILs on the GO image + old save from a previous build loaded (save compat) | M9 Firefight solo + 2P, M10 Outpost solo + 2P | M9: enemies idle over 2 s = photo; shipped-disc boot photo (footer + title) |
| 21 Dec | buffer; shipped disc boot (CD-R or GDemu as the release decision says, gdrom cuts differ: matrix 7); no new image unless S1 | | checksum of the shipped CDI in the sheet (Lead) |
Options for Lead (day 19-20 is the squeeze): (a) as above, run split 19 / 20; (b) keep 19 = soak + M11 only, run full flow on 20 and drop M9 / M10 solo-only; (c) more days if maintainers have them.

## Load (ESTIMATE)
Campaign map: load + 8 checks about 45-60 min each (10 maps about 9 h = 3 maps a day is the ceiling). MP rows need a second console person. If the tester is alone: MP rows slip behind the campaign; Lead picks. Drop order (first to go): M3 crossplay detail, M11 length, M8 maps unchanged since the last round, M9 / M10 2P.

## Go / no-go (Lead's call, my proposal, Parity added a-e)
- All 10 maps load and finish on the GO image; a10 and c40 no crash; M1-M7 pass; no open S1.
- a) Memory (Flycast serial log of the same release image, emulator numbers): HEAP free at least 2048 KB on each map (2 MB gate), VRAM free at least the ledger's own reserve on each map, UPFAIL 0.
- b) M8: every baked MP map passes, or the dropped maps are named.
- c) The disc that ships boots, named (CD-R or GDemu, as the release decision says; gdrom cuts differ).
- d) Alignment: any EXPEVT 0x0E0 / 0x100 with no fix = S1 until triaged.
- e) Open S2: each is in the release notes with a sourced line (verified-notes rule) or fixed; a line with no source is left out. S3 ignored.

## Needs from others BEFORE 16 Dec
- Lead: GO image plan (last image named), older build for M7, MP map list of disc_mp, the Flycast serial run of the release image for the memory table.
- Scholar: story beats file is in (HW_STORY_BEATS_PER_MAP.md); c20 c40 d20 d40 thin: add sourced ones or those maps check generic bugs only.
- Me (Junior): addr2line on the ELF of each image, same day as the photos (keep every ELF). Triage: TEA against the access width (2 / 4 / 8 B, 32 B store queue); not a multiple = alignment class.
