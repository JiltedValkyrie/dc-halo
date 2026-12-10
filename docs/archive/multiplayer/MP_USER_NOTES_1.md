# MP user notes 1 (b3 PARITYTEST play, 2026-11-03) + Lead plan

Source: hardware notes after playing Disc 3 b3. Shots: images 106 (Blood Gulch lightmap blotches), 107 (MIDSHIP "COULD NOT LOAD LEVEL ... /cd/hangemhigh/bsp/midship.pl"). Copies: the Lead session's scratch images 106.png and 107.png (not in the repo).
Rule: OpenCE bible (cite path). Departure = tracker row (F15 sub-row) + reason. RAM/VRAM/AICA number before code. a10/F78/F82 frozen. Scope big: maintainers wants "as much as possible for OpenCE parity on 3 maps" (item 17). Sequence: P0 bugs first, then P1, then P2. Lead rules each slice, Parity PASS before commit.

Also: MULTIPLAYER row live in the REGULAR build (not only Disc 3). Lead ruling: use the planned arch_exec hop (MP_PORT_PLAN sec 12: campaign ELF execs MP.BIN, MP ELF has CAMPAIGN -> HALO.BIN). Campaign resident text +~1 KB, MP code never resident in campaign. Single image: MP.BIN + HALO.BIN in image. New image needs approval (build). Parity conditions in sec 12 apply.

| # | hardware note | Owner | Prio | Lead note |
|---|---|---|---|---|
| 1 | Hide video options with no effect in MP | MP + Cortana (rows) | P1 | list which rows do nothing in MP, hide, no repeat names in notes |
| 2 | MP draw distance 90 %, bump maps OFF | MP | P1 | fixed MP profile (video_firefight_profile pattern); GAME_GUIDE + CONTROLS + menu note same change |
| 3 | Lightmap blotches (red/black volumes) on Blood Gulch, probably other maps; "fixed for a30" | Senior + Cortana | P0 | find the a30 fix, apply the same ignore to MP bake path (BG, HEH, MIDSHIP) and check every map bake that has such volumes; a10 frozen, golden test first |
| 4 | Bots hold no weapon, run-forward anim while strafing | MP | P0 | animation state: weapon-holding graph + strafe/aim clips; OpenCE actor locomotion cite |
| 5 | Bots must roam, hunt players, unique personalities, vehicles maybe (Outpost AI) | MP + Scholar (research) | P1 | Scholar: how humans play Slayer (routes, weapon priority, camping, retreat) -> personality table (data). Senior: nav roam + target seek in mp_bot.h. Vehicles later, check Outpost AI |
| 6 | Carnage report reachable from menu, first option | MP | P1 | pause menu first row + post-match; OpenCE interface cite (Parity) |
| 7 | Pause must not pause the game in MP | MP | P0 | OpenCE multiplayer pause = overlay, no stop (player_control.c:611-626 / 655-659, already cited in CONTROLS) |
| 8 | No view limit on other players (see across map) | MP + Senior | P1 | campaign AI/object draw distance caps must not hide players; cost per far player; XFAR (item 11) |
| 9 | Red vs Blue: nobody is red or blue | MP | P0 | team colours missing in Team Slayer: OpenCE player color / team armour cite |
| 10 | Spartan customisation: shade, name (Outpost name entry), Male / Female | MP + Scholar + Cortana | P2 | OpenCE player colour (player_profile). Female Spartan model: source? Scholar + Cortana say what exists (CE has none; H2 library has assets); asset + VRAM cost before code. HALOCFG v43 334 B: session or save? say numbers |
| 11 | XFAR Spartan model for far players; zoom 2x / 10x scale the XFAR switch distance (or by on-screen pixels, whichever cheaper) | Cortana + Senior | P1 | Cortana makes the mesh (tris/VRAM number first); Senior picks pixel-size vs distance rule, SH4ZAM |
| 12 | MIDSHIP did not load: "Opening object placements /cd/hangemhigh/bsp/midship.pl" | MP | P0 | midship.pl not staged (assets_build/hangemhigh/bsp has midship.dcb/.dcc/.dcm/.dcn/.dco/.h2bm, no .pl): stage_h2_arena path omits placements. Fix + test + disc stage check. CODED 11-03 (F15.m): empty 8 B DCPL staged, verify 0b; boot 'MIDSHIP: placements 0, loads' |
| 13 | Pickups: all the real weapon pickups? no sniper / vehicles on Blood Gulch; rockets on HEH found | Scholar + Parity + MP | P0 check | Scholar: real CE item + vehicle list per map. Parity: OpenCE netgame equipment / vehicle spawn cites. MP: what mpgame.bin carries (35 / 43 / 21 weapon spots; vehicles not spawned?) |
| 14 | Active camo: enemy still sees you (maybe campaign too) | Senior + Parity | P0 | OpenCE cloak: AI perception of camo player (actor perception, camo scale); campaign check first, shared code = SH-4 hash recheck |
| 15 | Cannot switch back to assault rifle after pistol | MP | P0 | weapon switch bug (likely MP only: weapon slots / mp loadout); test |
| 16 | Announcer? | Scholar + MP | P2 | OpenCE announcer lines per game_engine (kill streak, lead, 1 minute); AICA budget numbers first |
| 17 | As much OpenCE parity as possible on the 3 maps | all | P2 | Parity writes the parity gap list (MP engine vs game_engine*.c); tracker rows |
| 18 | Chat between players: how OpenCE types; controller users via Outpost/Firefight | MP + Parity | P2 | OpenCE text chat cite; Outpost/Firefight controller text entry reuse |
| 19 | Bot chat: moods (trash_talk, friendly_fire, happy, stoked, annoyed, angry, rage_quitting, rude); personalities (theQuietType, theLoudOne, theNaturalLeader, takesTooSeriously, takesTooUnseriously, theJokester, theFlirtyGirlSpartan, ...) | Scholar (lines) + MP | P2 | Scholar: real CE / Halo chat lines by mood (data only, no code). Lines in RAM: say KB; chat share item 18 |

Order: P0 = 3, 4, 7, 9, 12, 13 (check), 14, 15. Then P1 = 1, 2, 5, 6, 8, 11. Then P2.
Build: nothing builds until she says; collect fixes, one batched bake + image on .
