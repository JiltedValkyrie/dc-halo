# Story static audit, 2026-11-02 (Parity, from decoded scripts; NOT booted)

Method: baked scripts.json decoded, win chain + hard gates + loss paths + missing cutscene statements per map. Audit-text claims not all checked against src (allegiance claim retracted: port has the counter, gameplay.c:144-225). Junior tools/story_walk.py: all 10 maps 0 unwoken, 0 dangling, 0 uncalled (waits not checked).

| Map | Win chain | Hard gates (no timeout) | Risks for hardware boot |
|---|---|---|---|
| a50 | serial volumes -> control_migration -> prison -> captain rescued -> control revisited -> extraction switch -> hangar -> cutscene -> game_won | control_covenant living 0 twice, prison_cell_d_covenant 0, extraction device 0x41 pressable, Keyes alive (loss if dead after rescue) | Hunter fixes, kill-ability of all control units |
| b30 | beach -> shaftB switch -> shaftA map switch -> shaftA entrance -> extraction Pelican hover -> board p-riderlf/rf -> exit cutscene | 2 switch presses, boarding hovering Pelican | boarding at hover height, Hunters, shaftA entrance after teleport |
| b40 | serial volumes -> control doors a, c, d by switch; control_door_d > 0.3 = win (kills not needed) | door switches, bridge devices | vehicle encounters, control-door switch reach, b40 voices missing (AICA full), Wraith bombard K>0 |
| c10 | swamp -> interior (x50 skippable) -> lifts F16/F17 -> swamp_b gauntlet -> extraction | Normal+: swamp_b sentinels dead or last_wave <2 (uncapped) | Flood stragglers, lifts, AI budget |
| c20 | sections -> enc7_10 finale volume (whole body) -> extraction | TIMED door counters >120 (40 s in trigger, 120 s outside) x2 | spawner waves until finale, counters correct |
| c40 | sections -> e62_a trigger -> pulse_3_trigger -> extraction | door device presses, volume order | vehicle sections, pulse damage not lethal (F31) |
| d20 | sections -> enc7 volumes -> board hovering ending Banshee b-driver -> outro | boarding hovering Banshee | Elites bail-out OMITTED (Scholar: code it, cheap version on foot), dropship specops |
| d40 | see D40_TRENCH_PELICAN.md: nothing gates on the trench Pelican; recipe in Parity dump | timeout 1360 ticks or volume enc6_7_1 | presentation only; countdown boot-only |
| a10, a30 | not re-traced here | | a30 route walk stops (walker gap: Warthog/Banshee/sniper states) |

Walk stops on a30, c40, d40 are walker gaps, no script loss. begin_random 75 sites run children in order (a50 46, b40 24, d40 5): variety only, PARKED with the rebake window (needs a track-local mask, ~1.5 KB on a50 + rebake).
Missing cutscene statements now: screen filters (DEPARTURE, cost), a few vehicle_hover/wake. Old F33 counts (108, 30, 38) are stale.
