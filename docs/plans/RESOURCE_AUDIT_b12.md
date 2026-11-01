# Resource audit b12 (gameplay only), junior, 2026-10-31

Evidence: serial logs b11 (a10 loads) and b12 (a30_a x3, b30_a); src/level.c; assets_build bitmaps.pak of all ten maps. Host only. XFAR cross-quads: KEEP. Guesses are marked.

## What UPFAIL counts (src/level.c, upfail_note, dev-only log)
Textures (upload_texture NULL: read fail or pvr_mem_malloc NULL; at load after fit_room), cards (VRAM < bytes + CARD_VRAM_RESERVE 768 KB, or CARD_VRAM_MAX), XFAR cross-quads (VRAM < bytes + 96 KB), XFAR meshes (RAM < mesh + 512 KB), render buffers (RAM), animation graphs (table full / RAM). b12 a30_a shows only: 5 texture failures (pelican_bay, c_dropship, lifepod_burn, cyborg hands 23 KB each, cubemap mirror 42 KB), 3 loading text sheets, 2 XFAR cross-quads skipped (tags 80 and 69: 44 KB free, 7 KB + 96 KB reserve asked).

## b12 a30_a VRAM, step by step (KB)
Pool 1817 -> HUD 242 -> world + model textures resident 1407, 35 free -> five uploads fail at 27-44 free (the pool is fragmented: 23 KB asked, 35 KB free total; KOS pvr_mem_available is the TOTAL free, not the largest hole, so fit_room(bytes) returns at once when the total is enough and the retry fails too) -> lazy reserve 448 held -> fit_shrink dropped 32 mip levels and freed 512 KB AFTER those failures -> end 460 free (= the reserve). b30_a the same (29 levels, 464 KB, 6 failures).
Reading: the 512 KB that fit_shrink frees at the end is about the F80 delta of the map (a30 +656 KB whole map); it is the same bytes the old 128 cap never uploaded. F80 did not add resident bytes after the fit; it made the load order fail: world textures fill the pool first, the hands and vehicles come later and find a fragmented 35 KB. (Hypothesis from two logs; no b11 a30 log to compare.)

## F80 delta per map (KB, whole map pak, 256 vs old 128; resident share per BSP NOT measured, guess 1/3 to 1/2)
a10 784, a30 656, a50 656, b30 512, b40 592, c10 784, c20 368, c40 592, d20 624, d40 752. All ten paks on disk already hold the 256 bake.

## RAM (main heap, free KB after load)
b11 a10b 1081; b12 a30_a 1937 / 1778 (reloads). No per-load leak: free is 7224/7384 at every menu, 'HEAP after load' 1081 three times (a10b), 1778 twice (a30_a); one 159 KB step between first and second a30_a load, then flat. Boot 12258 -> menu 7379 = 4879 KB is designed holds: campaign BSP arena 3894 KB + player-body hole 1024 KB (freed before the first-person rigs). No HEAPLEAK exit row exists in any log yet.
Largest gameplay RAM steps a10b: crewman 957, elite 852, cyborg body 803 (-204 slim), plasma rifle 453, grunt 453, plasma pistol 410, first-person set 435, BSP 3.67 MB of a 3.99 MB arena (311 KB unused), collision + mover + lights 938, bitmaps index/pvs/cones 485.

## AICA (a30_a, b12), budget 1728 KB
Resident 1532 KB before ambience: vehicle sounds 333 KB, footsteps 174 KB (77 sounds, 2 permutations), device/HUD sounds, pistol, rest. Refused: v_grunt 111, v_jackal 57, ambl0 124, ambl1 176, ambd0 37 = 505 KB against ~196 KB free by the log's own count; v_grunt (111 KB) should have fitted by that count, so the block check uses a different number (unexplained, needs a look at sfx.c sfx_preload_block). a10b: ambl5 31, ambl6 31, ambd0 30, vehl0 33, vehl1 3.

## Ranked cuts (gameplay only)
| # | cut | KB | player impact | cost | rebake |
|---|---|---|---|---|---|
| 1 | Retry the failed uploads after fit_shrink, and make fit_room test the LARGEST hole not the total (senior's test_vram_retry covers part) | 0 saved, fixes the 5-6 texture UPFAILs and lets the 2 XFAR cross-quads load | none (hands, vehicles drawn) | small, level.c | no |
| 2 | Load the first-person hands + vehicle textures BEFORE the world textures (they are small and core) | same as 1 | none | small | no |
| 3 | Voices (v_grunt, v_jackal) before ambience in the AICA order; one footstep permutation | footsteps ~87 KB AICA | enemy speech kept, footstep variety lower | small, senior doing | no |
| 4 | Trim ambience blocks that are inaudible in the map (ambl0/1, ambd0, ambl5/6) | up to 505 KB AICA | quieter ambience | small | no |
| 5 | BSP arena sized per map (a10b wastes 311 KB) | RAM 0.3 MB on a10b, others unmeasured | none | small | no |
| 6 | NPC models to the lowest gameplay tier at load (model_slim for crewman, elite, grunt, marine) | RAM est. 0.4-0.9 MB a10b (guess: the cyborg slice freed 62 %) | far-tier look on close NPCs, same as the Chief slice | medium, reuses the fixed model_slim | no |
| 7 | F80 256 -> 128 on tight maps through texcap (ladder 10) | VRAM up to 0.2-0.4 MB per BSP (guess) | softer world textures on those maps | small | no (cap is applied at upload) |
| 8 | Shadows to blob / none (ladder 6) | VRAM small, CPU | look | small | no |

Target check (guess): a30_a RAM is 1.8-1.9 MB and needs about +150 KB (cuts 5 + 6); a10b needs about +920 KB (cuts 6 + 5 + 3). UPFAIL 0 needs cuts 1 and 2 on every map; they cost no player-visible quality.

## CORRECTION 2026-10-31 (junior, after senior's check): the LOADRAM step table sent to the lead is SPANS, not per-item costs
LOADRAM prints the free heap BEFORE a step and a model-only load logs no row of its own, so a "step" in my a30_a table is the span up to the NEXT logged row (it holds every silent load in between). Example: "holo control 786 KB" is really 3 KB; the models.pak / bitmaps.pak "index" figures are spans too. Do NOT cut on that table; the RAM lever list waits for RAM STEP rows from a VERBOSE boot.
