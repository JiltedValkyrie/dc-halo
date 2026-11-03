# MP disc split (Junior, 2026-11-03; MP_PHASE2 sec 1). Numbers only: tools/stage_discs.py functions read-only on assets_build/disc, no stage, no copy.

## Finding: Disc 3 is NOT full. "17.3 % free" is mkdcdisc padding, not data.
stage_discs.disc_sectors pads every small disc UP to CD_74MIN_SECTORS (333,000) ("estimate_padding_sectors"), so --sizes prints about 334,9xx sectors / 17.3 % free for every disc whatever it holds. Real sectors (both sessions + data + ISO structures, no pad), the staged disc in wt-mp (BG + HEH only), CD-R 800 MB class = 405,000 sectors, release limit 392,850 (3 % free):

| disc | files | data MiB | real sectors | MiB | free to release limit |
|---|---|---|---|---|---|
| 1 | 20 | 171.0 | 107,236 | 209.4 | 285,614 sectors (558 MiB) |
| 2 | 26 | 370.2 | 209,266 | 408.7 | 183,584 (359 MiB) |
| 3 (BG + HEH + Midship) | 110 | 168.6 | 106,102 | 207.2 | 286,748 (560 MiB) |

On a 700 MB / 80-minute CD-R (360,000 sectors, 3 % margin 349,200) disc 3 still has 243,098 free.

## Disc 3 content: shared root files + maps
- Root files every disc takes (music, fonts, art, ... 18 files): 133.4 MiB. Fixed cost of a Disc 3.
- Staged map folder (disc_sort filtered, vs raw assets_build/<map>): BG 17.53 MiB (raw 26.05), HEH incl. Midship 17.63 MiB (raw 25.4). Ratio staged/raw 0.673-0.693; the 11 new maps use the mean 0.683 (ESTIMATE, +-3 %: not staged, per the order).

| map | raw MiB | est staged MiB | nav nodes | vehicles |
|---|---|---|---|---|
| chillout | 24.1 | 16.5 | 37 | - |
| wizard | 24.0 | 16.4 | 72 | - |
| longest | 23.8 | 16.2 | 32 | - |
| ratrace | 24.9 | 17.0 | 112 | - |
| prisoner | 24.5 | 16.7 | 55 | - |
| carousel (Derelict) | 24.2 | 16.5 | 159 | - |
| putput (Chiron) | 24.8 | 17.0 | 7 | - |
| beavercreek | 24.7 | 16.9 | 77 | - |
| damnation | 26.6 | 18.2 | 75 | - |
| boardingaction | 26.1 | 17.8 | 143 | - |
| sidewinder | 27.0 | 18.5 | 411 (4.0 wu) | 2 hog, 4 ghost, 2 scorpion |
| (bloodgulch, in disc 3 now) | 26.05 | 17.53 | 334 | 2 hog, 4 ghost, 2 scorpion |
| (hangemhigh + midship, now) | 25.4 | 17.63 | 173 / 38 | - |
| + lockout, cyclotron in HEH | - | +4.2 (bsp/ 1.39 + 2.79 + mpgame/mpnav 12 KB) | 15 / 88 | - |

## All 13 CE + 3 H2 on ONE Disc 3
Data about 360.5 MiB, about 204,400 sectors = 399 MiB (ESTIMATE). Free to the 392,850 release limit: about 188,000 sectors (368 MiB). On an 80-minute CD-R: about 145,000 sectors free. VERDICT: ONE CD-R Disc 3 holds all 16 MP maps; no Disc 4 needed on either CD-R class. Order is free then; keep BG + Sidewinder (vehicle maps) and the small maps by menu order, not by disc.
Margin check owed: a real stage (Lead) with `stage_discs.py --sizes` replaces the estimate; if a mapping is over by more than 10 %, still 150,000+ sectors spare.

## Single image / GDemu
Single image (disc 0) = all of src: about 634.8 MiB data with all 16 MP maps added to the current staged disc (campaign 442.9 MiB now, +191.9 est). GDemu / emulator: no limit.

## Not in these numbers
MP ELF (MP.BIN / 1ST_READ 2 MiB used as boot estimate), PARITYTEST names, map.c rows, shared-pak changes, any new audio. Per-map VRAM / heap are not measured here (host-side bake only): Midship <= 165 KB VRAM, +5.6 KB heap; Lockout h2bm 148 KB, Ivory 272 KB (texture data, boot owed).
