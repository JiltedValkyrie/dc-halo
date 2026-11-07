# MP parity gaps: MP engine vs OpenCE game_engine*.c (Parity, 2026-11-03, docs only, no code, no build)

Source: OPENCE_SOURCE (config key). C = confirmed by reading source or port file now. H = hypothesis. ADAPT = port change, labelled. DEPARTURE = needs tracker row + reason.
Her note 17: as much OpenCE parity as possible on Blood Gulch, Hang 'Em High, Midship. Notes file: MP_USER_NOTES_1.md. RAM/VRAM/AICA numbers are estimates until a boot row proves them.

## A. P0 now

### A1. Netgame equipment + vehicle spawns (note 13)
What `export_netgame.py` carries (C, its docstring :1-19): player starts (pos, facing, team, bsp, type[4]), netgame flags (teleporters, ctf/hill flags), netgame equipment rows (type[4], team, spawn_time, flags, collection) and the item collections (permutation weights, tag paths). Counts: BG 16 slayer starts, 35 items; HEH 28 starts, 45 items (MP_PORT_PLAN sec 1 table); Midship 48 starts, 21 items.
What OpenCE spawns that it does NOT carry:

| Thing | OpenCE | In mpgame.bin | Port state |
|---|---|---|---|
| Weapons / powerups | scenario netgame_equipment, `game_engine.c:9058-9138 game_engine_update_item_spawn`, period spawn_time s else collection default else 30 s, `game_time % period == 0` | YES (items + collections) | placed (mp_items.h); sniper 2 on BG IS in the data (plan table), so "no sniper" is a placement or spawn_time problem, not missing data (H: check rows' type[4] filter: `match_game_type` on EQUIPMENT types, not only starts; export docstring says starts only, `slayer_start`) |
| Vehicles | NOT netgame rows. Scenario vehicle PLACEMENTS placed at map load: `objects/object_types.c:1180-1240` (vehicle block, two filters), filter 1 `custom_edition_vehicle_placement_allowed` (`port/linux/game/custom_edition_objects.c:113-120`: placement `multiplayer_spawn_flags` word at +0x5A, bit = this game type's "default" flag, only when vehicle_set != NONE), filter 2 `game_engine_vehicle_placement_allowed` (`game_engine.c:7819-7850`: default set = globals' multiplayer vehicles warthog / ghost / scorpion, `:7635-7636`; team side = nearest team starts `:7591-7615`) | NO (no vehicle rows at all) | MISSING. MP_PORT_PLAN G15 / S9 "BG Warthogs" is not done |
| Vehicle respawn (CORRECTED 11-03: Xbox default 0 = NEVER, `game_engine.h:254-255`, `game_variant_options_default` zeroes it `game_engine.c:4257-4273`; a PC option, so NOT owed for Xbox parity, only placement is) | `game_engine.c:4833-4923 game_engine_update_vehicle_respawn`: homes = vehicles there at first look, idle empty vehicle away from home for vehicle_respawn_time s (`game_engine.h:255`) is replaced; 0 = never | n/a | MISSING |
| Starting equipment | `game_engine.c:9286` postspawn, handle_custom_starting_equipment | no ("No starting equipment yet (S5 check)", export docstring :9) | check S5; plan says AR + pistol loadout |
| Equipment remap | `game_engine.c:3094 game_engine_remap_equipment` | no | owed, check per map |

Data owed to close vehicles (PC side, no run-time change): bake the vehicle placements of the three maps into mpgame.bin as a new section: per vehicle pos (3 f32), facing, palette tag path (text, shared with the item path table), team byte (+0x58), spawn flags word (+0x5A). BG has 8 (plan sec 1); HEH and Midship 0. Size: 8 x about 32 B = 0.25 KB heap on BG. Which of the 8 pass Slayer depends on the +0x5A bits, so I cannot say "2 Warthogs a side" until the bake prints them (H, Scholar's claim). Note Scholar's "no Scorpion / Ghost" contradicts OpenCE's default set: the default set allows them if their flag bits are set. Bake decides; do not hand-pick.
Run-time: vehicle objects use the existing FIREFIGHT Warthog path (`firefight_hog.h`); extra RAM = the vehicle models resident on BG (Warthog model + collision; Scorpion/Ghost would add more, cost unknown, H). VRAM/AICA: Warthog textures and engine sound exist in campaign; Scorpion/Ghost new. Each new kind needs a number from the bake before code.
Verdict: A1 BACK until vehicle rows exist or Lead rules vehicles out of v1 (then DEPARTURE row).

### A2. Team colour / armour (note 9)
OpenCE (C): `game_engine.c:7319-7346 game_engine_player_get_change_color`: teams on -> team 0 = global_real_rgb_red, else blue; teams off -> profile `primary_color_index` colour (`player_profile_get_rgb_color`; profile UI `ui_widget_game_data_input_functions.c:2222`, `:3729`). Applied at spawn `players.c:1470` as the unit's change colour (primary change-colour channel of the cyborg_mp biped).
Port (C by grep): mp_level.h has team arrays and hostility only; no colour code. Bot colour rows `FF_BOT_CC_ROW0` exist for FIREFIGHT (plan sec 3).
Adaptation, smallest: reuse the existing change-colour row mechanism, one RGB row per team (2 rows) + FFA rows by slot (OpenCE profile palette; count from `player_profile_number_of_available_primary_colors`, not read yet, H). Resident cost: 2-8 rows x 12 B = under 0.1 KB; VRAM 0 (colour is a vertex/uniform tint, no new texture); AICA 0. Humans too: the player body is first person, so the colour shows on bots, on the HUD name colour, and on a future scoreboard.
Verdict: PASS as a plan, P0 code owed. Red/blue values: read `global_real_rgb_red / blue` constants before coding (not read, my grep of math/*.c found no definition).

### A3. Cloak vs AI perception (note 14)
OpenCE (C): eyes: `ai/actor_perception.c:4066` prop->active_camouflage = unit camo > 0.5; `:4183` invisible when prop->enemy. Climb/fall `units/units.c:5657-5706`: camo climbs +1/120 a tick while the camouflaged bit is set, falls 1/120 after. IN A GAME ENGINE (`:5625-5652`): when the cause is "shot fired" the step is the current weapon's `active_camo_regrowth_rate` (`items/weapon_definitions.h:220`) if non-zero, else 1/120. So firing changes the camo faster than 1/120 per tick, and in MP the powerup does not make you a ghost while shooting.
Port campaign path (C): `gameplay.c:1509` player invisible to hostile actors at camo <= 0.5; `:4059-4064` climb/fall 1/120; `:1086` damage lowers camo (`units.c:7086`). MISSING: the shot-fired DING. CORRECTION 11-03 (read again): the mechanism is `weapons.c:2814` (item belongs to player AND game_engine_running) -> `game_engine.c:5512-5553 game_engine_weapon_fired`: each shot lowers the unit's camo by 0.1 (`active_camouflage_decrease`), 0 when the weapon is a stealth weapon (flag does_not_depower_active_camo, `:5394`), or the weapon's own `active_camo_ding` when non-zero (`:5404`); floor 0.05, and it sets cause_for_camo_regrowth = 1 so the regrowth step is the weapon's `active_camo_regrowth_rate` (units.c:5661-5688). Campaign has none (game_engine NULL): MP only, as Lead ruled. Weapon fields need a bake: 2 floats x about 14 weapons = 112 B.
Port MP bots (C): `mp_bot.h:156` skips a target whose `body[j].camo` is set. I did NOT find a writer of that field in level.c / mp_level.h / mp_bot_fill.h / mp_bot_gun.h by grep (H, Senior to trace: if nothing fills `body.camo` from gameplay `player.camo > 0.5`, bots see a cloaked player always = her note).
UPDATE 11-03 (Senior's uncommitted level.c diff, mp_level_bodies): `b->camo = gameplay.player.camo > 0.5f` for the human is now written. That was cause (1). RULE CORRECTION (read again): `actor_perception.c:4181-4184`: with prop->active_camouflage, invisible = prop->enemy || (prop->player && prop->distance > 4.0f), so a camo'd human is also hidden from non-enemy props beyond 4 wu; for an enemy bot it is invisible at ANY distance. The earlier ":4183 invisible when enemy" was the right outcome for enemies, short of the 4 wu term. Not booted.
Three causes, ranked (all H): (1) bot body.camo never wired (now wired, see UPDATE); (2) the 0.5 threshold: from pickup it takes 60 ticks (2 s) to cross, OpenCE the same; (3) bots that already track you keep acting on the last seen point (OpenCE same, prop memory). Campaign: checked path above reads the same state, so campaign is OK by source; her "maybe campaign too" is not supported by gameplay.c:1509 (not boot-checked).
Radar stays (C: `interface/motion_sensor.c:1037`, camo does not hide a blip in a game engine); do not "fix" that.
UPDATE 11-05 (Lead order, F15.camo): a BOT body now wears the camouflage too: a bot that touches the camouflage spot takes it (players.c:3919-3946, :3985, units.c:5648-5706, 45 s), dings per shot, clears at death; level.c mp_bots_camo_tick, mp_player_camo feeds mp_level_bodies b->camo and the names. Rows in FEATURE_GAPS F15.camo.
Verdict: PASS the plan; code owed: wire body.camo, add the shot-fired step in MP only. a10 identical (campaign hash recheck if the shot-fired step is shared; keep it behind the MP hook).

### A4. Pause in MP (note 7)
OpenCE (C): `interface/ui_widget.c:8379-8392` network game: START opens the pause menu for that controller only when `game_engine_allow_pause()` (`game_engine.c:7359-7363`: postgame state active). `game/player_control.c:611-626` + `:655-659`: the menu's controller drives the menu and the unit input is zeroed ("a network game's pause menu, which pauses nothing"). The single-player path pauses time (`ui_widget.c:3856-3869 pause_game_time`, `game_time_set_paused`). I did not trace which widget flag a network pause menu clears (H that it is pause_game_time = FALSE; the port comment says "pauses nothing").
Port: FIREFIGHT overlay already does this (plan sec 3). Pause is also the only way to quit; so overlay rows = RESUME, CARNAGE REPORT (note 6), OPTIONS, QUIT.
Requirement: player input zeroed while overlay is up (the player stands still and can die, as OpenCE); bots, timers, respawn keep running. Verdict: PASS, P0 code owed.

### A5. Weapon switch rules (note 15)
OpenCE (C): `units/units.c:1943-1981 unit_approve_weapon_swap` (refuse a pickup of a weapon definition already in inventory unless it is the current slot with age rules), `:7696 unit_inventory_next_weapon`, `:7639 unit_ready_desired_weapon`, `:8491 player_control_set_desired_weapon`, `game/player_control.c` desired weapon; MAXIMUM_WEAPONS_PER_UNIT slots (2 in CE multiplayer + equipment). Y/swap button cycles `unit_inventory_next_weapon`.
Her bug "cannot switch back to the assault rifle after the pistol": port-side (not OpenCE); cause unknown (H: MP loadout puts AR and pistol in slots through a path that does not set the inventory the swap reads, or the swap input is eaten in MP). Needs Senior's trace in level.c MP loadout; add a host test that two-slot cycle returns to slot 0. RAM/VRAM/AICA 0.
Verdict: bug, not parity gap; MP side fixes with a test.

### A6. Bot hearing (Lead ask 11-03; OpenCE actor audibility, bots stay a DEPARTURE)
OpenCE rule (C, read 11-03):
- A gunshot calls `weapons.c:2870 ai_handle_unit_effect(shooting, firing_noise)` (volume 0 = silent, nothing; volumes `actors.c:407-412`: silent 0, medium 1, loud 2, shout 3, quiet 4) -> `ai.c:1433-1491` -> `actors.c:4041-4131 actors_handle_unit_effect`. Only an actor passes both gates: (1) its cluster is within a sound path of the shooter's cluster: `encoded_sound_distance * 2.015748 < 40` wu (`actors.c:4085-4086`, from the BSP's cluster sound-distance table); (2) `actor_audibility_at_point` >= loud twice (`actors.c:4105-4121`).
- `actor_perception.c:2602-2704 actor_audibility_at_point`: max distance = the actor's `perception.hearing_distance` (actor_definitions.h:95, an actv tag value) x 0.8 if the source is behind it, x 0.7 (combat status 2) or x 0.4 (status 1), x volume factor (quiet 0.2, medium 0.45, shout 0.7, loud 1.0), x 0.25 in a deafening location, x 0.7 when line of sight is not clear/occluded. Heard when the straight distance < max AND `max(2 * path_distance, straight) < max` (the cluster path, :2673-2685).
- A heard shot makes the shooter an UNMISTAKABLE prop for 30 ticks: `actors.c:3489-3510` (audibility = shout, perception unmistakable, `unit_effect_decay_ticks` 30), `actor_perception.c:4243-4247`, and its position is kept (`:4293-4297`), knowledge is definite (`:1313-1319`). So an OpenCE actor that hears a shot knows WHERE the shooter is, through walls, inside min(40 wu of cluster path, hearing_distance x factors).
Port adaptation for bots (H): `hear_range = min(40, hearing_distance x volume_factor x (0.7 if no clear line))` per firing weapon. The BSP cluster sound-distance table is not in the MP bake, so the path term is replaced by the straight distance (looser through walls than OpenCE; the 40 wu cap bounds it). `hearing_distance` is in the marine_armored actv the bake already copies for aim/burst/perception (MP_PORT_PLAN sec 5): read the same field, do not hand-pick. `firing_noise` is a trigger field per weapon: 1 byte x about 14 weapons bake. Senior's "heard only: known, no shot until the eyes find it" is STRICTER than OpenCE (an actor that hears fires its facing at the prop); keep it as a bot DEPARTURE (fairer, no wallhack), label it.
Verdict: enabling hearing is parity-correct; keep world.hear_range = 0 until the two bake fields exist.

## B. P2

### B1. Text chat (note 18)
OpenCE (C, grep of the whole source tree): NO typed text chat in `game/`, `interface/`, `networking/` of the Xbox/CE code. Only VOICE chat, and that is the port's (`port/linux/game/network_voice.c`; `game_engine.c:2379`, `interface/hud.c:1003-1015` talking icon, `main/main.c:3589`). Retail Xbox Halo CE had headset voice, no keyboard. So typed chat is not an OpenCE feature: DEPARTURE (addition) if built; Lead/her ask decides.
Cost if built: a line buffer + 8-line scroll = about 1 KB heap, text: reuse the Outpost name entry; text on screen = HUD font rows already there; net play does not exist (bots only), so chat has no human to read it. Bot chat (note 19) is just canned lines. Recommend: do not build typed chat; do bot moods as data lines (Scholar) behind the kill feed. Needs her/Lead yes + tracker row F15.x DEPARTURE.

### B2. Announcer events (note 16)
OpenCE (C): the sound table `game/game_engine_multiplayer_sounds.c:35-82` (43 ids), 5-deep queue `:86`, play rules `:112-131`; `game_engine.c:644-649` kill sounds. Slayer: `game_engine_slayer.c:251-252` plays "slayer" / "team slayer" at start; `game_engine.c:5855` game over; `game_engine.c:8750` kill-streak sound. In the port (C, mp_hud.h:172, :228-231): game over, double / triple / killtacular / running riot / killing spree are wired with MP_STR and MP_SND ids; respawn beeps per plan. Missing for Slayer (not read where triggered, H): "slayer" start line, team slayer start line, `one_minute_to_win` / `30_seconds_to_win` are Oddball in OpenCE (`game_engine_oddball.c:460`, `:476`), so NOT a Slayer announcer. The "leader" lines she may know are Halo 2/3, not CE. So CE Slayer = start line, kill sounds, game over, respawn countdown, teleporter activate (`_multiplayer_sound_teleporter_activate`). AICA: each line a stream/sample; MP HUD pin rows 29/31 already counted in the bake; extra slayer + team slayer lines = 2 samples, size owed from bake (H est 20-60 KB at ADPCM). Check AICA pool (1915 KB, base 0x21100).

### B3. Carnage report / scoreboard UI (note 6)
OpenCE (C): in game scoreboard `game_engine.c:2056 rasterize_scoreboard` (BACK button), score corner `:2508`, postgame report `:2671 game_engine_post_rasterize_post_game`. Port has `firefight_report.h` (plan sec 3). Gap: report reachable from the MP pause overlay as the first row (her ask) = ADAPT (OpenCE shows the scoreboard on BACK/Select and at postgame; a pause-menu row is the pad-friendly route on DC, which has no BACK button: START is pause, so the scoreboard needs a hold of a face/shoulder button too (H)). Rows: place, name, kills, deaths, score, per team subtotal when teams on. RAM about 0.5 KB, VRAM 0 (text), AICA 0.

### B4. Player colour / profile (note 10)
OpenCE (C): see A2; profile colour `player_ui.c:245` default NONE then server assigns `networking/network_server_manager.c:2691`; the profile screens `interface/ui_widget_event_handler_functions.c:2789`, `:3178-3211`. Name entry: Outpost name entry reuse. Male / Female Spartan: CE has none (Scholar). A Halo 2 model needs Cortana's asset; cost owed (tris, VRAM). HALOCFG v43 is 334 B: colour index = 1 byte, name = 12 B; could live in the existing block only if free bytes exist (not checked, H); else session-only. Do not touch the save format before Lead says so (versioned).

## C. Gap list: MP engine vs game_engine*.c

| # | Area | OpenCE | Port | Status |
|---|---|---|---|---|
| 1 | Variants | game_engine.c:6214 slayer, :6079 team slayer, :4148 options default | mp_engine.h mp_variant_slayer | ported (friendly fire ON, C) |
| 2 | Score / win | game_engine_slayer.c score rules, end game | mp_engine.h | ported; friendly kill scores nothing, betrayal respawn penalty game_engine.c:5212-5217 NOT ported (hypothesis 0) |
| 3 | Kill credit | units.c:6385 unit_record_damage, 180 ticks | raw damage rank | ADAPT (plan sec 10 #2) |
| 4 | Respawn | game_engine.c:5089, :9298 gate, beeps :9335-9356 | ported (plan) | ported |
| 5 | Spawn pick | players.c:1279, game_engine.c:7670-7720, :3472, :3510, :3569 | mp_engine.h | ported; shz_powf bonus ADAPT (<4 %) |
| 6 | Starting equipment | game_engine.c:9286 | S5 check | CHECK |
| 7 | Item respawn | game_engine.c:9058-9138 | mp_items.h | ported; 5+ players grenade 45 % kept (plan) |
| 8 | Equipment remap | game_engine.c:3094 | - | OWED |
| 9 | Vehicles place / respawn | object_types.c:1180-1240, game_engine.c:7819, :4722 | none | MISSING (A1) |
| 10 | Teleporters | game_engine.c:4502-4709 | level.c mp_level_teleport (F15.tele), mp_netgame.h pairs, mpnav.bin TELEPORT links | CODED 2026-11-04 (until then parser + nav edge only, nothing jumped); blocked test ADAPT (another live player on the target) |
| 11 | Team colour / armour | game_engine.c:7319 | none | MISSING (A2) |
| 12 | Camo vs AI | actor_perception.c:4066/4183, units.c:5657-5706 | gameplay.c:1509; MP bots unwired (H) | PARTLY (A3) |
| 13 | Pause | ui_widget.c:8379, game_engine.c:7359 | overlay | ported for FIREFIGHT; MP check |
| 14 | HUD score, messages | game_engine.c:2561, :3846 | mp_hud.h | ported |
| 15 | Scoreboard / carnage | game_engine.c:2056, :2671 | firefight_report.h | PARTLY (B3) |
| 16 | Announcer | multiplayer_sounds.c | mp_hud.h | PARTLY (B2) |
| 17 | Motion sensor | motion_sensor.c:1011, :436, :1037 | mp_bot.h radar | ported for bots; player's tracker: campaign HUD |
| 18 | Weapon swap | units.c:1943 | MP bug | BUG (A5) |
| 19 | Bots | none in OpenCE | mp_bot.h | DEPARTURE (her ask) |
| 20 | Typed chat | none in OpenCE | none | DEPARTURE if built (B1) |
| 21 | Network / split screen | network_*.c | none | out of scope (one human + bots), DEPARTURE |
| 22 | Other game types | ctf, king, oddball, race | none | out of scope v1 (data carries flags) |
| 23 | Game variant menus | ui_* | MP page | PARTLY |
| 24 | Objects: crates / scenery | scenario placements | campaign path | CHECK per map |

## D. Tracker rows (F15.x) proposed, for FEATURE_GAPS.md
F15.v vehicles + respawn (A1) OPEN. F15.c team colour (A2) OPEN. F15.k camo wiring (A3) OPEN. F15.p MP pause (A4) CODED? check. F15.w weapon swap bug (A5) OPEN. F15.t chat (B1) DEPARTURE proposed, no code. F15.a announcer (B2) PARTLY. F15.r carnage / scoreboard (B3) PARTLY. F15.n profile colour / name / sex (B4) OPEN. F15.g this list. Each: gate = no resident growth without offset, end-load heap >= 2 MB on BG / HEH / Midship, UPFAIL 0, VRAM >= 448 KB.

## E. arch_exec hop: do my conditions still hold? (her ruling: MULTIPLAYER live in the regular build)
Her ruling reverses the v1 route in MP_PORT_PLAN sec 12 (Lead 11-03 "no arch_exec hop in v1" because the campaign ELF menu.o / main.o must stay byte-identical until b1 is boot-approved). So the hop is a NEW image after the b1 boot gate. My conditions, as I hold them from sec 12 (the numbered list of 5 is in my earlier message; here is my restatement, check against it):
1. Camo/AI rule (A3): holds, unrelated to exec.
2. Before `arch_exec`: stop EVERY thread of ours (music stream, loaders, sfx), PVR render done, VMU writes finished, CD streams closed, call from the main thread only, log `MP EXEC: <n> B, heap free <m> KB` (sec 12, still true; `exec.c`, `init.c:328 arch_shutdown`). HOLDS.
3. PARITYTEST switch `MP_EXEC_FORCE_SWAP=1` (single image treats disc as swapped), round trip campaign -> MP -> campaign TWICE. HOLDS; in a SINGLE IMAGE release (GDemu / emulator) the swap prompt is off already (`disc_single_image()` = 1).
4. Boot numbers: MP NAV rows, A* ms, actor slots, UPFAIL 0, BG end-load heap >= 2 MB. HOLDS, plus new: heap at MULTIPLAYER row time must be >= 2.03 MB + margin for the `memalign(32, 2.03 MB)` read buffer (sec 12; H: a few MB at menu time, the row proves it). If the menu heap is under 2.1 MB: BACK.
5. (my restatement) Campaign resident text measured on the SH-4 object, <= +1 KB (row, prompt, exec stub), campaign gameplay objects (level.o, gameplay.o) byte-identical; menu.o / main.o only change by the hop. HOLDS as a gate, and the +1 KB goes into the same Tier-2 offset budget as the +13.5 KB (H) Tier-2 running text.
New facts since sec 12 that she should know:
- Disc 1 (CD-R, gdrom) gains HALO.BIN 1,039 sectors: 15.5 % free -> 15.2 % (sec 12); disc 2 was already OVER the CD-R limit on the mid-bake stage (424,434 sectors, flagged to Lead). The hop does not touch disc 2.
- Real hardware: unknown whether `arch_auto_shutdown` leaves the GD drive in a state the new `cdrom_init` accepts (H, UNPROVEN). Flycast single image proves only logic. Her real DC / GDemu is the proof; put it on the boot sheet as P0 for the hop image.
- arch_exec resets everything: the music stream restarts, settings reload from the VMU (HALOCFG), the MP video profile (note 2) is fixed in the MP ELF, so no new bytes.
- A second ELF means two builds per image (make mp-elf) and the campaign ELF must be built without DCE_MULTIPLAYER (no MP code resident). Verify by `nm` on the campaign ELF: no mp_ symbol (add to the stager as a check).
Verdict: conditions 1-5 HOLD, hop is a post-b1 image; no objection.
