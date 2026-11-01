# b30 F142: what the AICA loss actually drops, ranked (Scholar, 2026-11-01)

Data: assets_build/b30/sfx/play_blocks.json, play_blocks_aivox.json, sfx_areas.json (budget 1,830,656 B; runtime b30a total 1,904,682 = over by 74 KB, b30b 1,469,407 fits), audio_manifest.json, docs/archive/audio/AUDIO.md (dialog.bin = stream from CD, class 19 unit vox resident), F142 row (b30a ambl1 135 KB NOT loaded, v_bisenti / v_fitzgerald, ambd0, chatter not loaded; b30b 1737 of 1787 KB).

## Key fact
Scripted conversations (jeep_delivery, shaftA_known_locked with Keyes, Bravo 022 mayday, Waller, extraction) STREAM from dialog.bin: NOT in the AICA pool, NOT lost by F142. Every story line survives. The loss is resident clips only: ambience beds and marine combat vocals.

## Lost blocks (b30a unless noted)

| block | KB | content (tags) | where heard | story weight |
| --- | ---: | --- | --- | --- |
| ambl1 (loop, b30a + b30b) | 136 | 5 loops: b30_tube, a30_broom_devices, 01synthamb, 05ventroom, museum = Forerunner interior hum beds (shaft A/B, substation, Cartographer) | every interior room on the island, both BSPs | HIGH: interiors dead silent between music cues; "It's Quiet" chapter loses its hum |
| ambd0 (detail, b30a) | 40 | medwave, lightgusts = beach wave + wind one-shots | beach, LZ, crash site | MED: beach keeps b30waves loop (tag 136 loop, separate block) so only detail layer gone |
| v_bisenti + v_bisenti_c | 41 + ~20 | 9 + 5 marine (Bisenti voice) combat vox: sighted, pain, death, idle | marines on beach and in Warthog | LOW-MED: chatter already partly silent (M5); losing it = marines mute in combat |
| v_fitzgerald + _c | 35 + ~20 | same, Fitzgerald voice | same | LOW-MED |
| "chatter" (idle vox groups) | - | idle lines | - | LOW |

Blocks that DID load and matter: ambl0 (b30a, 90 KB, 3 beach/outdoor loops), b30waves loop, weapon / footstep / vehicle sfx, Elite / Grunt / Jackal / Hunter vox (v_elite_c etc. shared both BSPs).

## Ranking for Senior (her rule: beds over chatter, cut bed quality first, voices top)
1. KEEP ambl1 (interior bed): first to restore. Option: drop its rate 11025 -> 8000 (~ -37 KB, 136 -> ~99 KB) or keep 3 of 5 loops (b30_tube + 01synthamb + museum cover shaft, substation, map room; cut a30_broom_devices + 05ventroom, -64 KB). Cheapest: cut 2 loops = 74 KB over-budget gone exactly.
2. ambd0 beach details: second. 40 KB; or keep lightgusts only (22 KB).
3. Marine vox v_bisenti / v_fitzgerald: last. 2 of each voice's 9 clips (sighted + death) would keep the marines alive by ear for ~18 KB.
What to yield instead if she wants all beds: perm cuts on heavy weapon fire already done (F135); sfx_areas report shows "yield" 483 KB on b30a = unpinned play clips that can go lazy.

## Boot check
Serial: `SFX block ambl1 NOT loaded`, `SFX block v_bisenti NOT loaded` rows at b30a load; inside shaft A: hum present? Beach: gusts? Marines: shout on contact?
