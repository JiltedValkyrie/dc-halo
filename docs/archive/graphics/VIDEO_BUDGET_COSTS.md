# F-VIDEO-BUDGET: measured cost table (Junior, 2026-11-02)

Numbers for the tracker row F-VIDEO-BUDGET (video options gated by RAM / VRAM). Every cell says where it comes from: **LOG** (her serial log, measured), **CODE** (constant read from `src/`, exact), **BAKE** (summed from the baked `assets_build/<map>/bitmaps.json`, upper bound of what a switch can save), **EST** (estimate, marked), **BOOT** (cell that needs a new boot log from her). Nothing here was booted by us.

Logs used: `dc-halo-logs` 20261031 b11, b12, b14, b15, b17 (640x480 AA 2X) and 20261101 b3-2350 (640x480 AA off, SHADERS_TEST image). No log line prints the QUALITY preset name. b3's gameplay shows AA off with DYNAMIC draw distance running (DYNSTEP rows), which no preset has (Performance is a fixed 30 % and AA off; Balanced has DYNAMIC and AA 2X), so b3 mix was CUSTOM (Balanced with AA off), not a preset. b11 to b17 boots were AA 2X, so Balanced / Fidelity (not told apart by the logs). Extraction script: scratch `proof/cost_extract.py` (reads `LOADRAM`, `VRAM LEDGER`, `HEAP after load`, `PVR:` lines).

## Settings rule (Lead, 2026-11-02)

Every measured cell (LOG, BOOT-filled) MUST carry its settings: **resolution, AA, quality preset or CUSTOM, draw mode, image (bN), map, tool (Flycast vs hardware)**. A cell without them is marked **[settings?]** and is not comparable until a log names them. CODE and BAKE cells are build constants, no settings needed.

Old cells (before b5, no `VIDEO preset=` row): resolution, AA, image, map known from the log. **Preset / CUSTOM, draw mode (except where DYNSTEP rows show it), tool = not recorded** -> all old LOG cells in sections 1 and 2 are **[settings?]** for those three fields. Do not mix them with b5 cells.

Settings label used below, b5 run (Parity): `b30a, 320x240, CUSTOM, AA=2X, draw=DYNAMIC, b5, Flycast`.

## 1. Fixed cost of the video mode (CODE + LOG)

Texture RAM free right after `pvr_init` (`level_pvr_start`, level.c): the pool every texture, card, text sheet and extra draws from.

| Mode | Texture RAM free after init | Source |
|---|---|---|
| 640x480, AA off | 1,831 KB | LOG b3 (`PVR: 640x480, 2048 KB vertex buffer x2, 1831 KB`) |
| 640x480, AA 2X | 1,817 KB (-14 KB) | LOG b11 to b17 |
| 768x480 WIDE (AA is never on) | 1,832 KB in the code comment for 640x480; the wide number in a level is not in any log | BOOT |
| 320x240, AA 2X | 3,418 KB without a list (3,348 KB with the 70 KB shadow-volume bin on) | LOG b2-2306 (a30_b, `PVR: 320x240 AA 2X ... 3348 KB`; +70 KB bin) |
| 320x240, AA off | no log; formula gives 35 KB bin, init about 3,4xx KB (BOOT) | BOOT (XTREME recommends this mode) |
| 640x480, AA off, shadow volumes on | 1,700 KB (1,831 - 131 KB bin) | LOG b2-2306 |
| 640x480, AA 2X, GRASS PT on | 1,555 KB (1,817 - 262 KB bin) | LOG b2-2158 |

Bin costs added on top of that pool when a modifier / punch-through list is opened (CODE, level.c `level_pvr_start` comment, same formula for both lists): bin bytes x tiles x (1 + overflow) x 2.

| Mode | Tiles | One extra list (OP_MOD shadow volumes, or PT for GRASS PT-SHARP) |
|---|---|---|
| 640x480 | 300 | 131 KB |
| 640x480 AA 2X | 600 | 262 KB |
| 768x480 | 360 | about 157 KB |
| 320x240 AA 2X | 160 | 70 KB |
| 320x240 AA off | 80 | 35 KB (formula 80 x 32 B x 7 x 2 = 35,840 B; the same formula gave 131 / 262 / 70 KB, all three LOG-measured in b2; the 320x240 AA off value itself is not in a log) |

Both lists open together (shadow volumes + GRASS PT) = two bins (EST sum, not logged).

## 2. End-of-load VRAM and RAM per map (LOG, 640x480)

`VRAM LEDGER: end of load` free vs the lazy reserve (448 KB); `fit levels` = mip levels the fit pass dropped to get there, `saved` = KB it saved. Heap = `HEAP after load` (stock 16 MB console; arena about 10.8 MB).

| Map (bsp) | Build, mode | VRAM free at end of load | Reserve | Fit levels / saved | Heap free / largest hole | UPFAIL |
|---|---|---|---|---|---|---|
| a30_a | b17, AA 2X | 453 KB | 448 | 41 / 656 KB | 1,951 / 1,708 KB | 0 |
| a30_a | b12, AA 2X | 460 KB | 448 | 32 / 512 KB | 1,937 / 1,696 KB | 5 (b12 only) |
| a30_a | b15, AA 2X | 453 KB | 448 | 41 / 656 KB | 1,768 / 1,540 KB | 1 then 0 |
| a30_b | b14 / b15, AA 2X | 448 KB | 448 | 32 / 512 KB | 1,312 / 1,080 KB (b14), 1,350 / 1,116 (b15) | 0 |
| a30_b | b3, AA off | 462 KB | 448 | 32 / 512 KB | 1,901 / 1,628 KB | 0 |
| a50_exterior | b15, AA 2X | 463 KB | 448 | 10 / 160 KB | 3,176 / 2,864 KB | 0 |
| a10a | b11, AA 2X | 579 KB | 448 | 0 / 0 | 1,614 / 1,396 KB | 0 |
| a10a | b3, AA off | 650 KB | 448 | 0 / 0 | 2,694 / 1,692 KB | 0 |
| a10b | b11, AA 2X | 453 KB | 448 | 7 / 160 KB | 1,081 / 824 KB | 0 |
| a10b | b3, AA off | 462 KB | 448 | 22 / 400 KB | 2,130 / 1,616 KB | 0 |
| a10e | b3, AA off | 455 KB | 448 | 11 / 176 KB | 2,204 / 1,616 KB | 0 |
| b30a | b12, AA 2X | 448 KB | 448 | 29 / 464 KB | 1,144 / 904 KB | 6 (b12 only) |
| b30a | b3, AA off | 451 KB | 448 | 55 / 700 KB | 2,050 / 1,692 KB | 0 |
| b30a | **b5, 320x240, CUSTOM, AA 2X, draw DYNAMIC, Flycast** (Parity, LOG) | 1,407 KB | 448 | not given | 2,117 / not given | 0 |

Rows above the b5 row: resolution/AA/image/map known; preset, draw mode, tool **[settings?]**. The b5 row is the only fully labelled cell; it is 320x240, so it is not comparable with the 640x480 rows (VRAM +956 KB over the 451 KB of b30a b3). AICA for the b5 run: 1,742 / 1,787 KB used (LOG, Parity); no older log row for AICA in this file. Default Balanced 640x480 cells: see section 2b.

### 2b. Default settings, fully labelled (Parity boots, LOG, Lead 2026-11-02)

Settings for every row: **BALANCED, 640x480, AA=2X, draw=DYNAMIC, fresh VMU, Flycast**. Builds b4 and b5 gave identical numbers unless the row says otherwise. Reserve 448 KB. Arena and largest hole only where given.

| Map | Build | Heap free after load | VRAM free | Fit levels / saved | Text sheet rows (VRAM free at that point) | AICA used / 1787 KB | SFX blocks not loaded |
|---|---|---|---|---|---|---|---|
| c40 | b4 = b5 | 3,755 KB (arena 479, largest 3,272) | 463 KB | 27 / 432 KB | 128 (463 KB) | 1,739 | elite, grunt, jackal_c |
| b30a | b5 (b4: heap 2,118) | 2,117 KB | 449 KB | 58 / 712 KB | 128 + 64 (44 KB) | 1,742 | bisenti, fitzgerald, elite_c, grunt_c, jackal_c (5) |
| a30_b | b4 = b5 | 1,962 KB (arena 290, largest 1,688) | 448 KB | 32 / 512 KB | 128 + 64 (33 KB) | 1,733 | aussie, crewman, elite, fitzgerald, grunt, jackal, mendoza (7 chatter) |
| a10 | b5 | 2,726 KB | 635 KB | 0 / 0 | not given | 1,428 | not given |

Later loads in one session (b4, load 2 and up, after a skip): a30_b 2nd load heap **1,848 KB** (114 KB under the first load); c40 later loads **3,614 / 3,598 / 3,588 KB** (141 / 157 / 167 KB under the first load). Heap does not return to the first-load figure after a level change.

Reading: Balanced 640x480 b30a has 1 KB over the reserve (449 vs 448), a30_b 0 KB; same tight margin as the old logs. UPFAIL (Parity, LOG): **0** (no "Texture upload failed" row) for b30a, a30_b and c40 on both b4 and b5; a10 b5 has no line, blank.

Reading: the fit pass already squeezes every gameplay map to the reserve (453 to 463 KB against 448 KB), so the margin on a30, b30 and a50 is **3 to 15 KB**. Any extra of more than that margin is paid for by dropping texture mips, or refused. The a10 cutscene maps have room (579 to 650 KB on a10a). No log of c10, c20, c40, d20, d40 gameplay exists, so those rows are **BOOT** (c40 snow refused at 640x480: 418 KB free against the 440 KB floor, tracker row, 2026-11-01).

AA 2X vs off on the same map (a30_b): 462 KB (off, b3) against 448 KB (2X, b14). The 14 KB of init difference is the whole gap, the fit pass absorbs the rest.

## 3. Extras (CODE for sizes, LOG for what happened)

Floor for the SHADERS extras: 440 KB free (`SHADERS: picture N refused, 319 KB VRAM free, floor 440 KB`, b3 a30_b, 640x480 AA off: pictures 0 and 3 refused because 319 < 440).

| Extra | VRAM | RAM | Note |
|---|---|---|---|
| GRASS SOFT | 2.5 KB | 3,216 B | CODE (Cortana, near_ground.h) |
| GRASS PT-SHARP | the bin in section 1: 131 KB (640x480), 262 KB (AA 2X), about 157 KB (768 wide), 70 KB (320x240 AA 2X); a30 only | 3,216 B | CODE; on a30 the 3 to 15 KB margin means PT-SHARP does not fit at 640x480 unless the fit pass drops about 120 to 250 KB of mips (EST) |
| SNOW LOW | 2 KB | 1,536 B | CODE (Cortana) |
| SNOW HIGH | 4 KB | 1,536 B | CODE |
| Water ripples | small table, not measured | not measured | BOOT |
| Text sheet | sheet size not in a log; the `loading_release_text_sheet()` call frees it before the fit pass, so it is not a gameplay cost | n/a | CODE (level.c) |
| Shadow volumes (OBJECT SHADOWS 16 CAST / 16 VOLUME) | the bin in section 1 | none | CODE |
| Pictures (SHADERS) | per picture bytes not logged; refused at 319 KB < 440 KB floor | not logged | BOOT |

## 4. Preset differences that move VRAM (BAKE upper bounds)

The presets change resolution and AA (section 1) and these loads. Per-map sums of the baked bitmap sizes (`bitmaps.json` bytes, whole map, **not** all resident at once; an upper bound for a switch):

| Map | Detail maps | Bump / height maps | Light maps (not option-driven) |
|---|---|---|---|
| a10 | 50 KB | 184 KB | 2,893 KB |
| a30 | 94 KB | 112 KB | 770 KB |
| a50 | 76 KB | 104 KB | 1,651 KB |
| b30 | 111 KB | 120 KB | 848 KB |
| b40 | 94 KB | 160 KB | 3,125 KB |
| c10 | 94 KB | 112 KB | 2,725 KB |
| c20 | 27 KB | 120 KB | 4,803 KB |
| c40 | 80 KB | 160 KB | 3,040 KB |
| d20 | 54 KB | 112 KB | 1,923 KB |
| d40 | 80 KB | 216 KB | 3,618 KB |

Performance (bump off, detail 9 m, texcap 128 px actors + landscape, wall shine off, armour detail off) can save at most the bump column plus whatever texcap and shine drop; the ledger above already shows the fit pass reaching the reserve at Balanced, so the saving shows up as **fewer dropped mips** (`fit levels`), not as extra free VRAM. Xtreme (detail 73 m, bump 73 m, shine real) can only be afforded at 320x240 (the preset recommends it); the 640x480 XTREME mix is BOOT. Real per-preset ledger rows (free VRAM, fit levels saved, heap) at 320x240 and 768x480 need hardware boot logs: **BOOT**.

## 5. Console RAM 16 vs 32 MB

All heap numbers above are a stock 16 MB console. The 32 MB mod only raises caps (`src/ram32.h`, `HW_MEMSIZE`); VRAM is the same 8 MB either way, so every VRAM figure holds on both. No 32 MB log exists: heap on 32 MB is **BOOT** (expected: +16 MB arena, same fragmentation holes).

## 6. What the menu can block with a FIXED limit (proposal numbers)

Tightest measured margin: **a30 (453 to 463 KB free against 448 KB reserve; 3 to 15 KB)**, **b30a 451 KB (3 KB)**. For a fixed per-console limit this means, at 640x480: SNOW LOW / HIGH (2 / 4 KB VRAM) and GRASS SOFT (2.5 KB) fit only by 1 to 2 fit-pass mips; GRASS PT-SHARP (131 KB, or 262 KB with AA 2X) does not fit on a30 without fit-pass drops; shadow volumes add the same bin. Max VRAM extras at 640x480 AA off on a30: SNOW HIGH 4 KB + GRASS SOFT 2.5 KB = 6.5 KB VRAM + 4,752 B RAM, within the 3 to 15 KB margin only on a30_b; with AA 2X it is 14 KB tighter before any extra. These are the numbers for the hard blocks.

## 7. Cells that need hardware boot logs (BOOT list)

All cells below: **BOOT, hardware log**. No more work on them until a log arrives. Items 2-4 Parity may fill from the b5 boot (the `VIDEO preset=` row is already in b5 code, 169 B).

1. QUALITY preset name printed in the serial log (add a one-line `VIDEO preset=` row at level load; then every row above can name its preset).
2. 320x240 AA off / 2X and 768x480: `PVR:` line, end-of-load ledger, heap, on a30_a, a30_b, b30a, c40, a10a. **b30a 320x240 AA 2X CUSTOM DYNAMIC: filled** (b5, Flycast, section 2; `PVR:` line not given, still BOOT). Rest open. Every new cell needs the full settings label (rule at top).
3. c10, c20, c40, d20, d40, b40 gameplay ledger (no log has them).
3a. **Filled (section 2b, Balanced 640x480 b4/b5):** c40, b30a, a30_b, a10 gameplay ledger. Still open: c10, c20, d20, d40, b40.
4. Performance / Fidelity / Xtreme at 640x480 on a30_a, b30a, c40: free VRAM at end of load, fit levels saved, heap free and largest hole. (**Balanced filled**: b30a, c40, section 2b; a30_a still open.)
5. Water ripples VRAM / RAM, picture sizes, text sheet size.
6. 32 MB console heap.

Snow / grass frame ms (OFF / LOW / HIGH, c40 and b40, 640x480 and 320x240): not in any log. The b3 log has no c40 or b40 gameplay and no per-extra timing rows; needs a boot with `show_stats 2` and SERIAL LOG FULL on those maps (BOOT).
