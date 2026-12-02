# Real hardware rounds: test matrix + crash photo protocol (Junior, 2026-12-02)

Release 2026-12-22. Graphics frozen. Living: round sheets go in the issues, not here. Per-map story beats (Scholar): [HW_STORY_BEATS_PER_MAP.md](HW_STORY_BEATS_PER_MAP.md).
Sources: src/crash_screen.h (page rows), docs/archive/build/BOOT_CHECKLIST_NEEDS_BOOT.md (existing boot lines), assets_build/disc and disc_mp (map lists, read 2026-12-02).
Every "pass" below is a person on a real Dreamcast. Host tests never close a row. Release image only for memory numbers (a PARITYTEST image is judged apart).

## 1 Round setup (every round)
- Image name and build number on the title footer, photographed first (proves which build).
- Release image, GDemu or CD-R as the round says (PLAY_MODE gdrom cuts differ from gdemu: write which).
- Fresh VMU save for round A; the old save for round B (save compat).
- One person writes the result in the round sheet (section 6) as they go: map, PASS / FAIL / HANG / CRASH, photo file names.

## 2 Campaign map by map (10 maps on disc: a10 a30 a50 b30 b40 c10 c20 c40 d20 d40)
Per map, ONE sitting each: load, play to the end beat, next map by the game's own flow. Same checks every map:
| # | Check | Pass |
|---|---|---|
| 1 | Load | no COULD NOT LOAD LEVEL, load bar finishes, under 90 s (write the seconds) |
| 2 | First 60 s | movement, shoot, flashlight, melee, throw grenade, vehicle if the map has one |
| 3 | Chunk or zone change | no crash, flashlight stays on (#300), vehicles stay (#286) |
| 4 | Every cutscene | plays to its end, subtitles, voice, skip works once |
| 5 | Pause / resume | pause menu opens, resume continues, no audio loss |
| 6 | Checkpoint die + reload | respawn at checkpoint, no crash on second load |
| 7 | End of map | next map loads (no memory read on a release image on hardware: memory numbers come from a Flycast serial log of the same release image, see plan; hardware only proves it loads) |
| 8 | 20 min soak | no hitch spike over 1 s, no audio dropout, no slow growth |
Map specials (from the existing boot lines, then Scholar adds story beats): a10 command layers and nav wall screens FROZEN: only look, never judge. a30 energy bridge panel. c40 Banshee zone change, CINE WATCH. d20 hangar load (#289). a10 DCAI conversation (the #491 crash: talk to a marine early, then leave and return).
Order of risk (do first): a10 (#491), c40 (heaviest, serial lock history), d20, a30, then the rest in story order.

## 3 Multiplayer (13 folders baked in assets_build/disc_mp, the folder hangemhigh hosts the 3 Halo 2 maps: beavercreek bloodgulch boardingaction carousel chillout damnation hangemhigh longest prisoner putput ratrace sidewinder wizard; Midship, Lockout, Ivory Tower)
Two to four consoles, BBA or LAN. Same image build on every console (version footer must match; a mismatch must be REFUSED, write what the screen says).
| # | Row | Steps | Pass |
|---|---|---|---|
| M1 | Host | HOST page, pick map, start | host listed, no crash |
| M2 | Join | second console JOIN, pick the host | joins, same map, same mode |
| M3 | Crossplay | host on one build type (disc / emulator), join from the other | per Chupathingy Delta rules: joins or refuses with a readable reason, never hangs |
| M4 | Slayer / CTF | 5 min match with bots on the host | scores equal on both screens, no client scores locally |
| M5 | Drop | pull the cable on the client mid-match | host continues, client returns to menu, no hang |
| M6 | Late join | join after start | spawns, no stale pickups |
| M7 | Version mismatch | build N vs N+1 | refused with text |
| M8 | Split of maps | each baked MP map once (count from the disc_mp folder list of the image under test) as a 2 player load only (load + 60 s) | loads, spawns, no crash. Heavy: boardingaction (#227 bots at barricades), hangemhigh (3 H2 maps) |
| M9 | Firefight | solo and 2 player host | wave starts, enemies do not stand still over 2 s (#256), end of round |
| M10 | Outpost | solo and 2 player | story beat plays, enemies move, end theme plays |
| M11 | Memory | after 5 map changes in one session | no crash, no crash; free memory not shrinking map to map (judged on the Flycast serial log of the release image: HEAP after load, VRAM LEDGER end of load; emulator numbers, not hardware) |
Networking truth source: Chupathingy only (AGENTS.md 2026-11-23), not OpenCE.

## 4 CRASH PHOTO PROTOCOL (the GDemu has no serial: the page IS the report; src/crash_screen.h)
When the console freezes or shows the crash page (title HANG or an exception, 8 s of no page flip triggers the HANG page):
1. DO NOT press reset, DO NOT power off. The page is redrawn every vblank and stays.
2. Photograph the WHOLE screen, straight on, no glare, text readable (flash off; steady hands; 2 photos: wide, then close on the top half). Name them `<build>_<map>_<what you were doing>_1.jpg` and `_2.jpg`.
3. What must be readable in the photo: title (HANG or exception name / EXPEVT), PC, PR, TEA, SP, SR, R0-RF, the return-address candidates, the scene / event row (cutscenes), the CRUMB row (last step, RAM / VRAM free), the load stage and asset, the AUD line (audio state, #492), the last 7 console rows.
4. If the AUD line or the bottom rows are cut off or blurred: take a third photo of just those rows.
5. Write in the sheet (one line): what you did in the last 10 s, which map, solo or MP, host or client, which controller buttons, build number from the title footer.
6. Then power off. Only after the photos are saved.
7. If the console froze with a BLACK or frozen picture and NO page after 15 s: write "silent hang", photograph the picture, note any sound still playing or looping (an audio loop = the CPU still runs), and whether the GDemu LED is active (disc read still going).
8. If the game runs but wrong (flicker, missing model, no sound): not a crash: photograph or phone-video 5 s, write the map and the spot (door, room name).
Triage on our side (Junior): EXPEVT 0x0E0 = address error on a data READ (the #491 crash screen was 0xE0), 0x100 = address error on a WRITE (Lead 2026-12-02). addr2line on the build's ELF (same build number, same image) for PC / PR / stack words; TEA not a multiple of the access width (2 / 4 / 8 B, 32 B for the store queue) = alignment (#491 class); CRUMB names the step; AUD row shows the audio chip state. A page without its build number is not usable: always photograph the footer first.
Bug report: Lead files the GitHub issue (S1-S3, area, lvl, owner), photos attached, commit hash of the build.

## 4b Extra photos and A/B boots (added 2026-12-02, per Lead)
1. Disc read worst case (ring dry, #492): on a10, c10 and d40, photograph the IO numbers `read_worst_us` per source (files, sfx, music, dialogue, save) after a full zone change plus 4 voice lines. A worst read over 371 ms (371,000 us) = a stream ring that can run dry (smallest ring half, 44.1 kHz). GAP: HEAD has NO on-screen IO view. io_prof.h prints the serial row `IOPROF map ...` (show_stats >= 2) and the Hitch row adds `io N ms`; a GDemu has no serial and the crash page keeps only the last 7 console rows. Decision 2026-12-02 (Parity review): this photo is NOT part of the release-candidate round; it needs a PARITYTEST image and an IO row that does not exist yet, so it is a separate PARITYTEST round if wanted.
2. Sparkle or hard lock: if a round shows sparkle, missing polygons or a hard lock (no page), write the map, the spot and the build in the sheet and ask for ONE A/B boot of the same image family with FAST CACHE WRITES OFF (the 6 partial movca sites use a prefetch instead: level.c define 5969, xform loop 5991, model xsp / xap 13643-13644, xf_scr / xf_argb 15166-15167, bsp_xform.h:112; line numbers of 2026-12-02, HEAD af709e07). Since af709e07 it is a runtime toggle: last row of DEBUG > INFO, PARITYTEST image only (a release image compiles the constant, so the RC cannot do this A/B). Same map, same spot, same save. A fix with OFF and a fail with ON = the movca class (#438 / #436). Needs a PARITYTEST image (Lead builds it), judged apart from release numbers.

## 5 Order of rounds (suggested; Lead decides)
- R1 (day 1): a10, c40, d20 + M1-M4 on two consoles. These find the most.
- R2: all other campaign maps, M5-M7, M9, M10.
- R3: M8 over every baked MP map, M11 soak, a full campaign run start to end on a fresh save (the release candidate).
- Every round: results into the sheet the same day; every FAIL gets an issue before the next image build.

## 6 Round sheet (copy per round)
| Build | Date | Tester | Console / drive | Row | Map | Result | Seconds (load) | Photos | Issue # |

## 7 What this matrix does NOT cover (honest)
- Analog stick wear, controller variants, VGA vs composite output, region differences.
- Real CD-R read speed vs GDemu (gdrom cuts only apply to PLAY_MODE gdrom; test that disc once at the end).
- Long soak beyond 20 min; battery (VMU) save corruption by power loss.
