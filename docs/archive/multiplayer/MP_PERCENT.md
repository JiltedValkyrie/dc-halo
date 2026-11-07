# MP percent log

The MULTIPLAYER version (`HALO_MP_VERSION_*` in `src/version.h`, docs/VERSIONING.md "MULTIPLAYER version") is MP percent as the two-digit percent: `0.15` = 15 %. Like the
campaign log ([CAMPAIGN_PERCENT.md](../campaign/CAMPAIGN_PERCENT.md)), Lead asks Scholar and Parity for the MP percent at a commit that moves it and takes the
AVERAGE of the two (her order 2026-11-05, was the lower; rounded to a whole percent, never lowers); only booted and proven counts, CODED-not-booted counts 0 (basis: [MP_PERCENT_BASIS.md](MP_PERCENT_BASIS.md)). Only Lead changes `src/version.h`. It is a
label in the image names and the title text, never a build counter.

| Date | Commit | Scholar % | Parity % | Lead call | MP version |
|---|---|---|---|---|---|
| 2026-11-03 | - | 15 % (one PARITYTEST boot, b3: BG + HEH load, Slayer FFA runs to a score, bots spawn and shoot, menu starts it; every 11-03 fix CODED, not booted) | 20 % (booted only, range 15-20, sent to Lead 2026-11-03) | 15 (lower of 15 and 20) | 0.15 |
| 2026-11-03 | aa6299a1 (image commit) | 15 % (only her b3 PARITYTEST play proven; every 11-03 fix coded, not booted = 0) | 20 % (booted only: her b3 Slayer + Team Slayer vs bots on BG + HEH; net is out of the denominator) | 15 (lower of 15 and 20, never lowers) | 0.15 |
| 2026-11-04 | e9cd4fe9 (feature/mp-night, single image b6) | 25 % (her b5 play proves Slayer / Team Slayer on 7 maps with bots + menu start; modes, announcer, colours, vehicles unproven) | 20 % (booted only: b5 adds map loads, menus, AICA/VRAM ledger; modes coded not booted = 0) | 20 (lower of 25 and 20, never lowers) | 0.20 |
| 2026-11-05 | 18c7e856 + (feature/mp-night, image b7: by-type MULTIPLAYER pages, carnage, names + chevrons, female voices, flag cloth, XFAR, H2 ambience) | 30 % (b5 base 26 + Parity's b6 boot: maps load clean half credit +4, carnage report seen +2; announcer, vehicles, new modes, colours / female, hop, network 0) | 30 % (rescored from 21 after reading per row: 15 of 16 maps run 120 s, all five modes START with right rule lines on 4 maps, bot kill, carnage, pause; no mode PLAYED, no input in a match, no audio heard; 33 by arithmetic, 30 taken) | 30 (average of 30 and 30, never lowers; her order: average, not lower) | 0.30 |
| 2026-11-05 | 788e8323 (feature/campaign, image b3, MP code unchanged) | 30 % (nothing MP booted since b7; Slayer and Team Slayer on 7 maps only proven) | 30 % (Parity figure carried from handover, MP unchanged by this image) | 30 (average of 30 and 30, never lowers) | 0.30 |
| 2026-11-06 | ed922a71 (feature/campaign, image b1 PARITYTEST, MP: Oddball carrier melee + damage traits to CE coded, unbooted) | 30 % (nothing MP booted since b7) | 30 % (same) | 30 (average of 30 and 30, never lowers) | 0.30 |
| 2026-11-07 | staging (campaign ff6b0ea6 + multiplayer ad94cb4f merged, image b11) | 30 % (boot-proven basis; nothing MP booted since b7, merged MP code and #40 stay 0 until booted) | 35 % (one MP map booted clean, boardingaction b6_mp; online, bots across maps, carnage report and crossplay unproven) | 32 (average of 30 and 35, rounded down, never lowers; replaces the earlier unbooted Lead call of 45) | 0.32 |
