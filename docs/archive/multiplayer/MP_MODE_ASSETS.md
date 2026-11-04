# MP_MODE_ASSETS (F15.mode15) - flag, ball, hill: Xbox tag data, what OpenCE draws, HUD/radar/nav

Parity, 2026-11-04, docs only. For Cortana (DC assets in scratch), Junior (MP-only bake step), Senior (wiring). Source = OPENCE_SOURCE (config key); Xbox tag numbers MEASURED from the Xbox bloodgulch.map tags (11-04), more detail in MP_MODE_CTF.md S14, MP_MODE_ODDBALL.md S10, MP_MODE_KING.md S10. C = read/measured, H = hypothesis, ADAPT = port choice (Lead gate, tracker DEPARTURE row each).

## 1. Tag data (matg `multiplayer_information[0]`: flag, ball, hill_shader)
| asset | tag path | model LODs (tris / verts) | nodes / regions | textures (Xbox, mips) | notes |
|---|---|---|---|---|---|
| flag | `weapons\flag\flag` (weap, world `mode`) | high 1915 / 1009, med 1352 / 682, low 796 / 404 | 1 node, 1 region | pole: `flag` 256x256 dxt1 42.7 KB + `flag multipurpose` 256x256 dxt1 42.7 KB (3 soso passes); cloth: `flags_blue`, `flag_red` 256x128 dxt3 42.7 KB each (2 sotr); cubemap mirror 64x64 dxt1 2.7 KB | cloth = `pphy` physics tag (no DC physics: static or vertex wave). Team colour = which cloth (blue t=1, red t=0). |
| ball | `weapons\ball\ball` (weap) | high 1308 / 637, low 712 / 358 | 1 node, 1 region | `gameball` diffuse 512x512 dxt1 170.7 KB, multipurpose 256x256 dxt1 42.7 KB, detail 128x128 dxt1 10.7 KB (shader `weapons\ball\shaders\bone`, soso) | a sphere; colour is not team tinted (one ball). |
| hill | `scenery\hilltop\shaders\hilltop` (sotr), no model | boundary quads built at runtime | - | `hilltop` 256x256 dxt3 87.4 KB, `holo readout` 64x64 dxt1 2.8 KB | quads 0.8 wu tall on the hull edges, u tiled per wu (game_engine_king.c:238-321). |
| flag base | `scenery\flag_base\flag_base` | already in BG tag index | - | - | map scenery, nothing to add. |
Node/marker names, scale: the flag and ball weapons carry the usual weapon markers; the world mode has ONE node (no animation needed), scale 1.0 wu = 10 ft as every Halo mesh. H: exact marker names (`primary trigger`, `body`) not needed for a static prop; Junior reads them from the tag if the export wants them.
DC budget per match (only the ACTIVE mode's asset is loaded): flag RAM 6-18 KB, VRAM 66-88 KB; ball RAM 5-16 KB, VRAM ~44 KB; hill VRAM 11-44 KB, RAM <2 KB dynamic. Targets for Cortana: flag <= 250 tris, pole 128x128 RGB565, cloth 128x64 ARGB4444 (one cloth + team tint is 66 KB total); ball <= 200 tris, 128x128 RGB565 diffuse, no detail/multipurpose; hill 64x64 ARGB4444 tileable. No look change without Gouache.

## 2. What OpenCE draws and does (C)
### Flag (CTF)
- Standing: object at its netgame flag position, `owner_team_index` = t. Always the same model, cloth colour by team.
- Carried: the flag IS the carrier's current weapon (first person: view model with the cloth; third person: held in hand). Cannot fire (H whether melee/grenade block: tag flags `prevents_*`, owed). ADAPT: DC has no first-person weapon models in MP (ledger DEPARTURE): draw the flag world model on the carrier's back/upright behind the shoulder in third person, and nothing in first person except the HUD line (carrier icon). Active camo drops to 0.5 power (C, game_engine.c:3698).
- Dropped: on death the weapon falls with physics where he died; free for 17 s (510 ticks) then returns home (C). ADAPT: no rigid-body toss; place on the floor by a down ray from the death position (collision ray), stand it upright. Same 17 s rule (the logic already does this).
- At home: standing at base, cloth idle (static).
### Ball (Oddball)
- Type 0 (Oddball, Team Oddball): world model at a ball spawn flag (usage = ball index) appears at 15 s x (i+1); carried as the current weapon (HUD seconds as magazine count); dropped on death (physics), resets home after 40 s untouched (1200 ticks), reset sound `hill_move`. ADAPT: same as flag (no view model; draw the sphere floating at chest/behind-hand height in third person; floor drop by ray).
- Types 1 / 2 (Reverse Tag, Accumulation, Juggernaut, Stalker): NO object; "it" is a token. The holder has no model; ADAPT: nothing drawn (OpenCE draws none either, C); nav point + HUD line only.
### Hill (King)
- Quads along the hull edges with `hilltop`, 0.8 wu tall. ADAPT: translucent additive quads (Gouache/Cortana choose), same geometry. Hill moves every 60 s only in Crazy King (moving_hill).

## 3. HUD / radar / nav (C ids; ADAPT = port text rule, no engine words)
| thing | OpenCE | port |
|---|---|---|
| Nav points | `game_engine_set_goal_position`: CTF flag t at its position for the OTHER team except the carrier (name `flag_blue`); the carrier sees `default` capture icon at his own base +0.5 y; Oddball `ball_blue` at the ball for all but holder; King crown at hill centre for players not on it | mp_ctf_nav_flag / mp_ctf_nav_capture / mp_oddball_nav exist (pure), draw = Senior (F15.mode9) |
| Radar | variant `goal_radar` motion tracker / nav point / none: all retail objective modes use nav point (CTF, Oddball, King, Race); motion sensor on | existing MP radar + nav icon |
| Score line | CTF string 140 "red a blue b"; Oddball/King time string `m:ss`, header 158 "Time"; Race lap line | mp_hud strings (CTF 140-154 text owed from the ISO ustr, Scholar/Junior) |
| State line | Oddball "you have the ball" place + seconds (155), "you are it" (0x9F); King on-hill place + seconds | mp_oddball_state_t, mp_king state |
| Messages | CTF 141-153 ids in MP_MODE_CTF.md S8, who sees each | mp_ctf_msg_t.to masks |
| Race | lap counter | S4 |

## 4. Race HUD (on foot, bots walk flags)
Per tick line "LAP n / total" + place (strings 0xB1 "<place> lap n of total", 0xB0 all laps complete, 0xAF "<place> n flags" for rally). Flag touch: sound 26 immediate; lap: sound 42 immediate + "lap n in x seconds" (0xAA), new best 0xAD. Nav: the NEXT track flag as the goal icon (normal: lowest untouched index, first flag after all; rally: rally_flag), name `flag_blue`. Bots walk to the next flag with mp_nav (ADAPT: OpenCE has no bot race AI, C). No vehicle path in v1 except BG/Sidewinder (type-4 flags).

## 5. F15.fit - VRAM formula with these assets (gate: free >= 448 KB on every shipped MP map)
`free_after = free_map_ledger - mode_art - pause_saira(32,768 B = 32 KB)` and `free_after >= 448 KB`, where `free_map_ledger` is the map's VRAM LEDGER free line (serial, per map, after the video preset), `mode_art` = flag 66-88 KB (CTF only) | ball 44 KB (Oddball family type 0 only) | hill 11-44 KB (King family only) | 0 otherwise. Worst case per map: free_map_ledger >= 448 + 32 + 88 = 568 KB. Maps that read below that (BG, SW, BC, Damnation per Lead) get the fit-levels step first (drop the mode's art one step: one cloth + tint 66 KB, 64x64 hill, ball diffuse 64x64 ~11 KB), then decimate; a map below 448 KB with the mode off is a pre-existing defect, not the mode's. Each step is logged in the PARITYTEST row `MP FIT: mode art N KB step S free F`. Owner of the numbers: the VRAM LEDGER rows of the MP bake (Lead), Junior wires, Parity reviews.

## 6. Order of work
1. Cortana: flag, ball (and hill tile) in scratch to the targets of S1; 2. Junior: MP-only bake step (`mp_flag.pak` / `mp_ball.pak` / hill tile, loaded per match); 3. Senior: carrier wiring + ray drop + nav draw; 4. Parity: review each with RAM/VRAM numbers and the S5 line; no bake window opens without Lead's word.
